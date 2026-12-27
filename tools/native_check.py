"""Local-only native build and cross-language regression checks.

The compiler is invoked by a trusted developer, not by mod content.
No network, runners, artifacts or persistent build outputs.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from tools.life_demo import ROOT, START, reference
from tools.life_data import GROUPS
from tools.local_manager import Manager
from tools.pack import Pack, HEADER
from tools.schedule import assignments
from tools.world import World
from tools.world_loader import load_pack

REPO = Path(__file__).resolve().parents[1]


def run(*args, **kwargs):
    return subprocess.run([str(a) for a in args], check=True, encoding="utf-8", **kwargs)


def expect(condition, message):
    if not condition:
        raise AssertionError(message)


def inspect(exe, *args):
    return json.loads(run(exe, *args, capture_output=True).stdout)


def compare(exe, manager, ticks, seeds):
    path, _ = manager.active()
    with Pack(path) as p:
        lock = json.loads(p.read("profile.json"))["lock"]["packages"]
        mods = {m["id"]: m["version"] for m in lock}
        counts = dict.fromkeys(GROUPS, 0)
        definitions = {}
        for mod in mods:
            prefix = f"mods/{mod}/"
            definitions[mod] = load_pack(path, prefix=prefix) if prefix+"world.json" in p.entries else {
                "locations": [], "characters": [], "rules": []}
            if prefix+"life.json" in p.entries:
                for group, entries in load_pack(path, "life.json", prefix, GROUPS).items():
                    counts[group] += len(entries)
        for package in sorted(manager.cache.glob("*.dsmod")):
            with Pack(package) as p:
                expect(inspect(exe, "--verify", package) == {"kind": "mod", "entries": len(p.entries)}, "mod verification")
    world = World(definitions)
    for tick in ticks:
        for seed in seeds:
            expected = {
                "mods": mods, "life_counts": counts, "characters": len(world.characters),
                "locations": len(world.locations), "positions": assignments(
                    world.tags, world.locations, world.characters, {}, set(), tick, seed),
            }
            actual = inspect(exe, path, tick, seed)
            expect(actual == expected, f"parity at tick={tick}, seed={seed}: {actual} != {expected}")
    return len(ticks)*len(seeds)


def malformed(exe, directory, original):
    raw = original.read_bytes()
    digest = hashlib.sha256(b"x").hexdigest()
    record = [0, 1, digest]
    def indexed(entries, data=b"x"):
        index = json.dumps({"kind": "mod", "entries": entries}).encode()
        return HEADER.pack(b"DSPACK01", len(index)) + index + data
    duplicate = b'{"kind":"mod","entries":{},"entries":{}}'
    cases = [
        raw[:-1], raw[:8], raw[:-1] + bytes([raw[-1] ^ 1]),
        HEADER.pack(b"DSPACK01", 2**64-1),
        HEADER.pack(b"DSPACK01", len(duplicate))+duplicate,
        indexed({"../escape.json": record}),
        indexed({"payload.exe": record}),
        indexed({"x.json": record, "X.JSON": record}),
        indexed({"x.json": [2**63-1, 1, digest]}),
        indexed({"x.json": [0, 2, digest]}),
        indexed({"x.json": [0, 1, "0"*64]}),
        indexed({"x.json": [-1, 1, digest]}),
        indexed({"x.json": [False, 1, digest]}),
        indexed({"x.json": [0, 1, digest]}, b"y"),
    ]
    for i, payload in enumerate(cases):
        bad = directory / f"bad-{i}.dsmod"
        bad.write_bytes(payload)
        result = subprocess.run([str(exe), "--verify", str(bad)], capture_output=True, encoding="utf-8")
        expect(result.returncode == 1, f"malformed pack {i} not cleanly rejected: {result.returncode}")
    return len(cases)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "g++"))
    parser.add_argument("--sqlite-include", type=Path, help="alternate local SQLite development header directory")
    parser.add_argument("--sqlite-library", type=Path, help="alternate local SQLite library file")
    parser.add_argument("--sanitize", action="store_true", help="enable UBSan in direct compiler mode")
    parser.add_argument("--build-dir", type=Path, help="use locally built CMake executables rather than invoking a compiler")
    parser.add_argument("--config", default="Debug", help="CMake configuration (default: Debug)")
    parser.add_argument("--godot", type=Path, help="optional local Godot executable for native frontend integration smoke")
    parser.add_argument("--temp-root", type=Path, help="existing local directory for temporary fixtures")
    args = parser.parse_args()
    if args.build_dir and (args.sqlite_include or args.sqlite_library):
        parser.error("SQLite include/library options are only for direct compiler mode")
    if args.build_dir and args.sanitize:
        parser.error("--sanitize is only supported in direct compiler mode")
    if os.name == "nt" and not args.build_dir:
        parser.error("on Windows, first build with CMake/MSVC, then pass --build-dir; see docs/native-port.md")
    with tempfile.TemporaryDirectory(prefix="dating-native-", dir=args.temp_root) as tmp:
        tmp = Path(tmp).absolute()
        names = ("native_core_test", "discovery_test", "dating_inspect", "native_game_test", "native_script_driver", "dating_replay", "dating_manager", "native_save_host_test", "native_registry_host_test", "dating_decode")
        if args.build_dir:
            base = args.build_dir.resolve()
            suffix = ".exe" if os.name == "nt" else ""
            def find(name):
                for directory in (base/args.config, base):
                    path = directory/(name+suffix)
                    if path.is_file():
                        return path
                raise FileNotFoundError(f"missing CMake executable {name+suffix} in {base/args.config} or {base}")
            test, discovery, exe, game, script, replay, native_manager, save_host, registry_host, decoder = map(find, names)
        else:
            flags = ["-std=c++20", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                     "-I", REPO/"include", "-g", "-O1"]
            if args.sqlite_include:
                flags += ["-I", args.sqlite_include.resolve()]
            sqlite_link = [args.sqlite_library.resolve()] if args.sqlite_library else ["-lsqlite3"]
            if args.sanitize:
                flags += ["-fsanitize=undefined", "-fno-sanitize-recover=all"]
            sources = sorted(s for s in (REPO/"src").glob("*.cpp") if s.name not in ("native_inspect.cpp", "native_replay.cpp", "native_manager.cpp", "manager.cpp", "manager_files.cpp", "registry.cpp", "native_decode.cpp"))
            run(args.cxx, *flags, "-c", *sources, cwd=tmp)
            objects = sorted(tmp.glob("*.o"))
            test, discovery, exe, game, script, replay, native_manager, save_host, registry_host, decoder = (tmp/name for name in names)
            for source, target in [(REPO/"tests/native_core.cpp", test), (REPO/"src/native_inspect.cpp", exe), (REPO/"tests/native_game.cpp", game), (REPO/"tests/native_script_driver.cpp", script), (REPO/"src/native_replay.cpp", replay)]:
                run(args.cxx, *flags, source, *objects, "-lcrypto", "-o", target)
            run(args.cxx, *flags, "-c", REPO/"src/manager.cpp", REPO/"src/manager_files.cpp", REPO/"src/registry.cpp", cwd=tmp)
            management = [tmp/"manager.o", tmp/"manager_files.o", tmp/"registry.o"]
            run(args.cxx, *flags, REPO/"src/native_manager.cpp", *management, *objects, "-lcrypto", "-lcurl", *sqlite_link, "-o", native_manager)
            run(args.cxx, *flags, REPO/"tests/native_save_host.cpp", *management, *objects, "-lcrypto", "-lcurl", *sqlite_link, "-o", save_host)
            run(args.cxx, *flags, REPO/"tests/native_registry_host.cpp", *management, *objects, "-lcrypto", "-lcurl", *sqlite_link, "-o", registry_host)
            run(args.cxx, *flags, REPO/"tests/discovery.cpp", "-o", discovery)
            run(args.cxx, *flags, REPO/"src/native_decode.cpp", tmp/"json.o", "-lcrypto", "-lz", "-o", decoder)
        run(test)
        run(discovery)
        print("Existing C++ discovery test passed", flush=True)
        manager = Manager(tmp/"reference")
        reference(manager)
        # Cross-language vault format and explicit native host flush (POSIX and Windows).
        if os.name in ("posix", "nt"):
            from tools.mod_storage import DataVault
            vault_dir = tmp/"approved-vault"
            vault_dir.mkdir()
            vault = DataVault(vault_dir)
            initial = {"mine.initial": 3, "mine.unicode": "é"}
            vault.write(initial, expected={})
            run(game, manager.active()[0], vault_dir)
            expect(vault.read() == dict(initial, **{"mine.native": 7, "sample.social.festival_wins": 1}),
                   "native-written vault did not match Python reader")
            print("Python/native approved vault file interoperability passed", flush=True)
        else:
            run(game, manager.active()[0])
        from tools.native_parity import script_parity, game_parity
        script_parity(script)
        game_parity(replay, manager.active()[0], tmp)
        from tools.native_manager_check import manager_parity
        manager_parity(native_manager, tmp, manager)
        approved = tmp/"save-host-vault"
        approved.mkdir()
        run(save_host, tmp/"native-manager-日本語", approved)
        run(registry_host, tmp/"registry-host", ROOT)
        from tools.native_session_check import run_checks
        run_checks(native_manager, decoder, tmp/"live-session-host", ROOT)
        from tools.native_alpha_check import run_checks as alpha_checks
        alpha_checks(native_manager,tmp/"alpha-host")
        from tools.native_authoring_check import run_checks as authoring_checks
        authoring_checks(native_manager,tmp/"authoring-host")
        from tools.native_systems_check import run_checks as systems_checks
        systems_checks(native_manager,tmp/"systems-host")
        if args.godot:
            run(args.godot.resolve(), "--headless", "--path", REPO/"presentation", "--", "--manager", native_manager, "--library", tmp/"godot-ui-library", "--integration-smoke", timeout=120)
            run(args.godot.resolve(), "--headless", "--path", REPO/"presentation", "--", "--manager", native_manager, "--library", tmp/"godot-systems-library", "--systems-smoke", timeout=120)
        ticks = [0, 479, 480, 719, 720, 735, 1079, 1080, 5*1440+480, 6*1440+480, 7*1440+480]
        seeds = [0, 1, 999]
        count = compare(exe, manager, ticks, seeds)
        print(f"{count} reference profile parity snapshots passed", flush=True)
        # Add a second SCHOOL in a different mod to exercise cross-mod placement,
        # hash-based selection, capacity and admission constraints.
        src = tmp/"extended"
        shutil.copytree(ROOT, src)
        file = src/"social"/"world.json"
        doc = json.loads(file.read_text(encoding="utf-8"))
        campus = json.loads((src/"town"/"world.json").read_text(encoding="utf-8"))["locations"][1]
        for name, world, required, excluded in [
            ("second_school", "harbor", ["STUDENT"], []),
            ("restricted_school", "harbor", [], ["STUDENT"]),
            ("other_world_school", "elsewhere", [], []),
        ]:
            doc["locations"].append(dict(campus, id="sample.social."+name, world=world,
                                         capacity=1, required_character_tags=required,
                                         excluded_character_tags=excluded))
        file.write_text(json.dumps(doc), encoding="utf-8")
        alt = Manager(tmp/"extended-cache")
        for mod in ("town", "people", "social"):
            alt.install_directory(src/mod)
        alt.activate({"sample.social": "*"}, START)
        count = compare(exe, alt, ticks, seeds)
        print(f"{count} extended cross-mod profile parity snapshots passed", flush=True)
        rejected = malformed(exe, tmp, manager.active()[0])
        print(f"{rejected} malformed/corrupt packages rejected", flush=True)


if __name__ == "__main__":
    main()
