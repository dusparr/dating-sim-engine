"""Trusted local integration tests for the native manager; no network or CI."""
import hashlib
import json
import os
import shutil
import sqlite3
import subprocess
from pathlib import Path

from tools.compile_profile import pack_directory
from tools.life_demo import ROOT, START
from tools.life_save import save as python_save
from tools.local_manager import game_from_pack
from tools.native_parity import snapshot
from tools.pack import Pack, pack


def manager_parity(exe, tmp, python_manager):
    root = tmp / "native-manager-日本語"
    checks = 0
    def expect(condition, message):
        nonlocal checks
        checks += 1
        if not condition:
            raise AssertionError(message)

    def command(*args, roots=None, failure=False, directory=root, raw_input=None):
        result = subprocess.run([str(exe), str(directory), *map(str, args)],
                                input=raw_input if raw_input is not None else (None if roots is None else json.dumps(roots)),
                                encoding="utf-8", capture_output=True)
        expected = 1 if failure else 0
        expect(result.returncode == expected,
               f"manager {args}: {result.returncode} != {expected}: {result.stderr}")
        return None if failure else json.loads(result.stdout)

    def digest(data):
        return hashlib.sha256(data).hexdigest()

    roots = {"sample.social": "*"}
    expect(command("list") == [], "initial catalog not empty")
    command("active", failure=True)
    command("plan", roots=roots, failure=True)
    installed = {}
    for name in ("social", "town", "people"):
        item = command("pack-install", ROOT / name)
        installed[item["id"]] = item
        blob = root / "packages" / (item["sha256"] + ".dsmod")
        python_blob = python_manager.cache / blob.name
        expect(python_blob.is_file() and blob.read_bytes() == python_blob.read_bytes(),
               f"native pack for {name} differs from Python")
    expect(command("list") == sorted(installed.values(), key=lambda row: row["id"]), "catalog ordering")
    expect(command("versions", "sample.social") == [installed["sample.social"]], "version query")
    expect([m["id"] for m in command("dependents", "sample.town")] == ["sample.people", "sample.social"],
           "reverse dependency index")
    expect(command("dependents", "sample.social") == [], "empty reverse dependency index")
    expect(command("plan", roots=roots) == sorted(installed.values(), key=lambda row: row["id"]),
           "transitive dependency selection")
    command("versions", "sample.town' OR 1=1--", failure=True)
    command("plan", roots={"sample.social": "99.0.0"}, failure=True)
    command("plan", roots={"sample.absent": "*"}, failure=True)
    # Import existing Python-written pack; repeated install must be idempotent.
    item = installed["sample.town"]
    expect(command("install", python_manager.cache / (item["sha256"] + ".dsmod")) == item, "repeat install")
    metadata = command("activate", START, 0, roots=roots)
    expected_path, expected_active = python_manager.active()
    actual_path = root / "compiled" / (metadata["sha256"] + ".dspack")
    expect(metadata == expected_active, "native and Python active metadata")
    expect(actual_path.read_bytes() == expected_path.read_bytes(), "byte-for-byte profile parity")
    expect(command("snapshot") == snapshot(game_from_pack(expected_path, START, 0)), "native active snapshot")
    expect(command("active") == metadata, "persisted active metadata")
    stat = actual_path.stat().st_mtime_ns
    expect(command("activate", START, 0, roots=roots) == metadata, "compiled profile reuse")
    expect(actual_path.stat().st_mtime_ns == stat, "reused profile was rewritten")
    seeded = command("activate", START, 19, roots=roots)
    expect(seeded["sha256"] == metadata["sha256"] and seeded["seed"] == 19, "seed-independent profile cache")
    expect(command("snapshot") == snapshot(game_from_pack(expected_path, START, 19)), "seeded snapshot")
    # Godot/player-facing host protocol uses a trusted request file and emits
    # labels plus engine-authorized actions, not arbitrary script commands.
    request_file=tmp/"ui-request.json"
    request_file.write_text(json.dumps({"profile":seeded["sha256"],"commands":[]}),encoding="utf-8")
    view=command("play","--input-file",request_file)
    expect(view["view"]["state"] == snapshot(game_from_pack(expected_path,START,19)), "UI host snapshot parity")
    expect(bool(view["view"]["actions"]) and "location" in view["view"], "UI host actions")
    command("play",roots={"profile":"0"*64,"commands":[]},failure=True)
    expect(command("provider-link",roots={"provider":"nexus","game":"dating-sim","mod_id":"123"})["mode"]=="browser-authorized-import", "provider handoff")
    events=[json.loads(line) for line in (root/"logs"/"engine-debug.jsonl").read_text(encoding="utf-8").splitlines()]
    expect(any(e["operation"]=="play" and e["status"]=="ok" for e in events) and any(e["operation"]=="play" and e["status"]=="error" for e in events),"debug operation results")
    expect(all("duration_ms" in e and "unix_ms" in e for e in events),"debug timestamps")
    command("activate", "sample.people.missing", 0, roots=roots, failure=True)
    command("activate", START, 0, roots={"sample.missing": "*"}, failure=True)
    expect(command("active") == seeded, "failed activation changed active")
    # Deleted compiled cache can be reproduced exactly from the selected packages.
    old = actual_path.read_bytes()
    actual_path.unlink()
    command("active", failure=True)
    expect(command("activate", START, 19, roots=roots) == seeded and actual_path.read_bytes() == old,
           "missing compiled blob regenerated")
    # Corrupt data, same name: do not read or silently replace it.
    actual_path.write_bytes(old[:-1] + bytes([old[-1] ^ 1]))
    command("active", failure=True)
    command("snapshot", failure=True)
    command("activate", START, 0, roots=roots, failure=True)
    actual_path.write_bytes(old)
    expect(command("active") == seeded, "corrupt profile changed pointer")
    source = root / "packages" / (installed["sample.town"]["sha256"] + ".dsmod")
    raw = source.read_bytes()
    source.write_bytes(raw[:-1] + bytes([raw[-1] ^ 1]))
    command("activate", START, 0, roots=roots, failure=True)
    command("refresh", failure=True)
    expect(command("list") == sorted(installed.values(), key=lambda row: row["id"]), "failed refresh changed catalog")
    expect(command("active") == seeded, "bad source changed active")
    source.write_bytes(raw)

    def fixture(name, *, version="1.0.0", deps=(), conflicts=(), engine="*", extra=None):
        path = tmp / (name + "-" + version + ".dsmod")
        manifest = dict(id=name, version=version, engine=engine,
                        dependencies=[dict(id=id, constraint=c) for id, c in deps],
                        conflicts=list(conflicts), provides=[])
        data = {"manifest.json": json.dumps(manifest).encode()}
        data.update(extra or {})
        pack(data, path, "mod")
        return path

    # Same id/version under a different digest must be rejected, even if the
    # manifest is unchanged. The original must remain selected.
    duplicate = tmp / "duplicate-town.dsmod"
    with Pack(source) as p:
        entries = {name: p.read(name) for name in p.entries}
    entries["duplicate.txt"] = b"different content"
    pack(entries, duplicate, "mod")
    command("install", duplicate, failure=True)
    expect(command("versions", "sample.town") == [installed["sample.town"]], "ambiguous overwrite")
    expect(not (root / "packages" / (digest(duplicate.read_bytes()) + ".dsmod")).exists(), "ambiguous blob published")
    truncated = tmp / "truncated.dsmod"
    truncated.write_bytes(raw[:-1])
    command("install", truncated, failure=True)
    command("install", actual_path, failure=True)

    # Installed candidates and dependency cycles are distinct from recursive
    # catalog traversal; the finite dependency graph selects each identity once.
    a1 = fixture("test.cycle.a", deps=[("test.cycle.b", "*")])
    a2 = fixture("test.cycle.a", version="10.0.0", deps=[("test.cycle.b", "*")])
    b = fixture("test.cycle.b", deps=[("test.cycle.a", "*")])
    bad_engine = fixture("test.cycle.a", version="20.0.0", engine=">=99.0.0")
    clash = fixture("test.clash", conflicts=["test.cycle.b"])
    for path in (a1, a2, b, bad_engine, clash):
        command("install", path)
    expect([m["version"] for m in command("versions", "test.cycle.a")] == ["20.0.0", "10.0.0", "1.0.0"],
           "numeric version ordering")
    selected = command("plan", roots={"test.cycle.a": "*"})
    expect([(m["id"],m["version"]) for m in selected] == [("test.cycle.a","10.0.0"),("test.cycle.b","1.0.0")],
           "cycle selection and engine compatibility")
    command("plan", roots={"test.cycle.a": "*", "test.clash": "*"}, failure=True)
    malformed = fixture("test.invalid.life", extra={"life.json": b'{"bad":true}'})
    command("install", malformed)
    command("activate", START, 0, roots={**roots, "test.invalid.life":"*"}, failure=True)
    expect(command("active") == seeded, "semantic failure changed active")
    # Legacy manifest grammar also admits hyphens, but playable owner/key
    # namespaces are more restrictive (in both Python and native gameplay).
    command("install", fixture("test.bad-owner"))
    command("activate", START, 0, roots={**roots, "test.bad-owner":"*"}, failure=True)
    expect(command("active") == seeded, "incompatible namespace changed active")

    # Rebuild index from a Python-compatible cache, importing an orphaned blob.
    orphan = fixture("test.orphan")
    orphan_bytes = orphan.read_bytes()
    orphan_digest = digest(orphan_bytes)
    orphan_cache = root / "packages" / (orphan_digest + ".dsmod")
    orphan_cache.write_bytes(orphan_bytes)
    expect(command("versions", "test.orphan") == [], "orphan indexed before refresh")
    rebuilt = command("refresh")
    expect(any(m["sha256"] == orphan_digest for m in rebuilt), "refresh did not index orphan")
    expect(command("active") == seeded, "refresh changed active")
    wrong = root / "packages" / ("0"*64 + ".dsmod")
    wrong.write_bytes(orphan_bytes)
    command("refresh", failure=True)
    expect(command("list") == rebuilt, "bad cache path changed index")
    wrong.unlink()
    # Missing indexed file can be removed from the index by an explicit refresh.
    orphan_cache.unlink()
    rebuilt = command("refresh")
    expect(command("versions", "test.orphan") == [], "removed blob persisted in catalog")
    # Verify actual SQLite persistence and index shape from another process.
    with sqlite3.connect(root / "manager.sqlite") as db:
        expect(db.execute("PRAGMA user_version").fetchone() == (3,), "manager schema")
        expect(db.execute("SELECT count(*) FROM packages").fetchone() == (len(rebuilt),), "SQLite catalog row count")
        expect(db.execute("SELECT count(*) FROM compiled").fetchone() == (1,), "SQLite compiled index")
        expect(db.execute("SELECT digest FROM active").fetchone() == (seeded["sha256"],), "SQLite active pointer")
    # A thousand small files collapse into one pack, repeated bytes deduplicated.
    author = tmp / "author with spaces 日本語"
    author.mkdir()
    manifest = dict(id="test.many.files",version="1.0.0",engine="*",dependencies=[],conflicts=[],provides=[])
    (author / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
    (author / "parts").mkdir()
    for i in range(1000):
        (author / "parts" / f"{i:04}.json").write_bytes(b'{"value":1}')
    many = command("pack-install", author)
    native_many = root / "packages" / (many["sha256"] + ".dsmod")
    py_many = tmp / "python-many.dsmod"
    pack_directory(author,py_many)
    expect(native_many.read_bytes() == py_many.read_bytes(), "1,001-entry pack parity")
    with Pack(native_many) as p:
        expect(len(p.entries) == 1001 and len(set(tuple(v) for v in p.entries.values())) == 2, "deduplication")
    (author / "invalid.exe").write_bytes(b"not executable, deliberately rejected extension")
    command("pack-install", author, failure=True)
    (author / "invalid.exe").unlink()
    os.link(author / "manifest.json", author / "hardlink.json")
    command("pack-install", author, failure=True)
    (author / "hardlink.json").unlink()
    try:
        (author / "symlink.json").symlink_to(author / "manifest.json")
    except OSError as exc:
        if os.name != "nt" or getattr(exc, "winerror", None) not in (5, 50, 1314):
            raise
        print("Windows manager symlink fixture skipped: creation not authorized", flush=True)
    else:
        command("pack-install", author, failure=True)
        (author / "symlink.json").unlink()
    command("pack-install", root, failure=True)
    # Save slots store v2 JSON and exact original compiled-profile identity,
    # independent of the active slot. Failed saves never replace an old slot.
    expect(command("saves") == [], "initial save slots")
    command("restore", "missing", failure=True)
    commands = [
        {"op":"travel","route":"sample.town.station_campus"},
        {"op":"start","activity":"sample.social.chat","partner":"sample.people.alma"},
        {"op":"choose","choice":"kind"},
        {"op":"choose","choice":"leave"},
    ]
    game = game_from_pack(expected_path, START, 19)
    for item in commands:
        game.command(item["op"], **{k:v for k,v in item.items() if k!="op"})
    path = tmp / "python-managed-save.json"
    python_save(game,path)
    python_bytes = path.read_bytes()
    saved = command("save", "date_1", roots=commands)
    expect(saved["profile_sha256"] == seeded["sha256"] and saved["name"] == "date_1", "save profile identity")
    blob = root/"saves"/(saved["sha256"]+".json")
    expect(blob.read_bytes() == python_bytes, "managed save byte parity")
    expect(command("saves") == [saved], "save slot listing")
    expect(command("export-save", "date_1") == json.loads(python_bytes), "managed save export")
    expect(command("restore", "date_1") == snapshot(game), "managed save restore")
    imported_save = command("import-save", "copy", seeded["sha256"], raw_input=python_bytes.decode("utf-8"))
    expect(imported_save["sha256"] == saved["sha256"], "managed import dedup")
    expect(len(list((root/"saves").glob("*.json"))) == 1, "save payload dedup")
    command("save", "../escape", roots=[], failure=True)
    command("save", "date_1", roots=[{"op":"unknown"}], failure=True)
    corrupted = dict(json.loads(python_bytes), fingerprint="0"*64)
    command("import-save", "date_1", seeded["sha256"], roots=corrupted, failure=True)
    command("import-save", "date_1", "0"*64, raw_input=python_bytes.decode("utf-8"), failure=True)
    unauthorized = dict(json.loads(python_bytes), vault_initial={})
    command("import-save", "date_1", seeded["sha256"], roots=unauthorized, failure=True)
    expect(command("restore", "date_1") == snapshot(game), "failed overwrite preserved slot")
    # Actual different compiled content (not just another seed or start).
    other = command("activate", START, 7, roots={**roots,"test.many.files":"*"})
    expect(other["sha256"] != seeded["sha256"], "different profile digest")
    expect(command("restore", "date_1") == snapshot(game), "old profile save after switching mods")
    expect(command("active") == other, "restore altered active profile")
    command("import-save", "date_1", other["sha256"], raw_input=python_bytes.decode("utf-8"), failure=True)
    # Data and profile integrity checked on every restore.
    blob.write_bytes(python_bytes+b" ")
    command("restore", "date_1", failure=True)
    command("export-save", "date_1", failure=True)
    blob.write_bytes(python_bytes)
    actual_path.write_bytes(old[:-1]+bytes([old[-1]^1]))
    command("restore", "date_1", failure=True)
    actual_path.write_bytes(old)
    expect(command("restore", "date_1") == snapshot(game), "repaired profile restore")
    replaced = command("save", "date_1", roots=[])
    expect(replaced["profile_sha256"] == other["sha256"] and replaced["sha256"] != saved["sha256"],
           "explicit slot overwrite")
    expect(command("restore", "copy") == snapshot(game), "other slot preserved")
    # Explicit migration of a Python cache by copying the content-addressed blobs
    # (no Python active pointer or remote registry state is automatically adopted).
    imported = tmp / "imported-library"
    (imported / "packages").mkdir(parents=True)
    for path in python_manager.cache.glob("*.dsmod"):
        shutil.copyfile(path, imported / "packages" / path.name)
    expect(len(command("refresh", directory=imported)) == 3, "Python cache import")
    expect(command("activate", START, 0, roots=roots, directory=imported) == metadata, "imported profile parity")
    # A schema-1 library migrates without losing installed/active metadata.
    with sqlite3.connect(imported / "manager.sqlite") as db:
        db.execute("DROP TABLE save_slots")
        db.execute("DROP TABLE remote_mods")
        db.execute("DROP TABLE registry_state")
        db.execute("DROP TABLE loadouts")
        db.execute("PRAGMA user_version=1")
    expect(command("saves", directory=imported) == [], "schema 1 -> 2 save migration")
    expect(command("active", directory=imported) == metadata, "schema migration preserved active")
    expect(len(command("list", directory=imported)) == 3, "schema migration preserved packages")
    # Forward-incompatible DB version fails closed.
    with sqlite3.connect(imported / "manager.sqlite") as db:
        db.execute("PRAGMA user_version=99")
    command("list", directory=imported, failure=True)
    print(f"{checks} native manager integration assertions passed; Python-byte-identical mods/profiles/saves and 1,001-entry deduplicated pack", flush=True)
