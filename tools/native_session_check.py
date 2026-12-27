"""Local native session/decoder integration, hostile input and performance tests."""
import base64
import binascii
import json
from pathlib import Path
import random
import shutil
import struct
import subprocess
import time
import zlib


def run_checks(manager, decoder, root, fixtures):
    checks = 0
    def check(value, message):
        nonlocal checks
        checks += 1
        if not value:
            raise AssertionError(message)

    def cli(*args, data=None):
        p = subprocess.run([str(manager), str(root), *map(str, args)],
                           input=json.dumps(data) if data is not None else None,
                           capture_output=True, encoding="utf-8", check=True, timeout=30)
        return json.loads(p.stdout)

    def chunk(name, data):
        return struct.pack(">I",len(data))+name+data+struct.pack(">I",binascii.crc32(name+data)&0xffffffff)
    signature=b"\x89PNG\r\n\x1a\n"
    def png(w=2,h=1,raw=b"\x00\x01\x02\x03\xff\x04\x05\x06\x80",extra=b""):
        return signature+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,6,0,0,0))+extra+chunk(b"IDAT",zlib.compress(raw))+chunk(b"IEND",b"")
    def wave(samples=b"\x00\x00"*8):
        fmt=struct.pack("<HHIIHH",1,1,8000,16000,2,16)
        body=b"WAVEfmt "+struct.pack("<I",len(fmt))+fmt+b"data"+struct.pack("<I",len(samples))+samples
        return b"RIFF"+struct.pack("<I",len(body))+body

    # Make synthetic, data-only PNG and silent PCM fixtures locally. No binaries
    # or artwork are checked into the repository.
    local_fixtures=root.parent/"asset-fixtures"
    shutil.copytree(fixtures,local_fixtures)
    assets=local_fixtures/"town"/"assets"
    assets.mkdir()
    (assets/"station.png").write_bytes(png())
    (assets/"station.wav").write_bytes(wave())
    life=local_fixtures/"town"/"life.json"
    doc=json.loads(life.read_text())
    doc["presentation"][0].update(background="assets/station.png",ambience="assets/station.wav")
    life.write_text(json.dumps(doc),encoding="utf-8")
    fixtures=local_fixtures
    for mod in ("town", "people", "social"):
        cli("pack-install", fixtures/mod)
    active = cli("activate", "sample.people.harbor", 0, data={"sample.social": "*"})
    vault = root.parent/"approved-session-日本語"
    vault.mkdir()
    file = vault/".dating-sim-mod-data.json"

    class Session:
        def __enter__(self):
            self.p = subprocess.Popen([str(manager), str(root), "session"], stdin=subprocess.PIPE,
                                      stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8")
            return self

        def __exit__(self, *_):
            self.p.stdin.close()
            try:
                self.p.wait(timeout=10)
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.p.wait()
            self.p.stdout.close()
            self.p.stderr.close()

        def send(self, op, ok=True, **kwargs):
            self.p.stdin.write(json.dumps({"op": op, **kwargs})+"\n")
            self.p.stdin.flush()
            line = self.p.stdout.readline()
            reply = json.loads(line)
            check(reply["ok"] == ok, f"session {op}: {reply.get('error')}")
            return reply.get("data")

        def command(self, **c):
            return self.send("command", command=c)

    with Session() as s:
        s.send("command", ok=False, command={"op":"wait","minutes":1})
        state = s.send("open")
        check(state["profile"]==active["sha256"] and not state["vault_enabled"], "session profile")
        check(state["journal_count"]==0, "empty journal")
        check(state["view"]["background"].endswith("/assets/station.png") and state["view"]["ambience"].endswith("/assets/station.wav"),"pinned presentation assets")
        for field,expected in [("background",png()),("ambience",wave())]:
            check(base64.b64decode(cli("asset-source",state["profile"],state["view"][field]))==expected,"asset source exact bytes")
        s.send("open", ok=False)
        s.send("flush", ok=False)
        for bad in [{"op":"execute","path":"anything.exe"},{"op":"wait","minutes":-1},
                    {"op":"wait","minutes":1,"extra":True},{"op":"vault_write","key":"a","value":4}]:
            s.send("command", ok=False, command=bad)
        check(s.send("view")==state,"malformed actions rolled back")
        s.command(op="travel", route="sample.town.station_campus")
        s.command(op="start", activity="sample.social.chat", partner="sample.people.alma")
        s.command(op="choose", choice="kind")
        saved=s.send("save",slot="live")
        check(saved["journal_count"]==3 and saved["view"]["state"]["session"] is not None,"saved dialogue")
        s.send("close")
    with Session() as s:
        s.send("open",ok=False,slot="live",digest="0"*64)
        restored=s.send("open",slot="live",digest=saved["saved"]["sha256"])
        check(restored["view"]==saved["view"],"restored live view")
        s.command(op="choose",choice="leave")
        s.send("close")
    with Session() as s:
        state=s.send("open",vault_folder=str(vault))
        check(state["vault_enabled"] and not state["vault_dirty"],"authorized vault")
        s.command(op="travel",route="sample.town.station_campus")
        s.command(op="start",activity="sample.social.play_rings",partner="sample.people.alma")
        for _ in range(3):
            state=s.command(op="choose",choice="steady")
        check(state["vault_dirty"] and not file.exists(),"stage no implicit write")
        saved=s.send("save",slot="vault_live")
        check(not file.exists(),"save no implicit write")
        s.send("flush")
        check(file.exists() and json.loads(file.read_text(encoding="utf-8"))["data"]["sample.social.festival_wins"]==1,"explicit flush")
        s.send("close")
    with Session() as s:
        s.send("open",ok=False,slot="vault_live",digest=saved["saved"]["sha256"])
        state=s.send("open",slot="vault_live",digest=saved["saved"]["sha256"],vault_folder=str(vault))
        check(not state["vault_dirty"],"restore synchronized vault")
        file.write_text('{"format":"dating-sim-vault-1","data":{"external.changed":1}}',encoding="utf-8")
        s.send("flush",ok=False)
        check(json.loads(file.read_text())["data"]=={"external.changed":1},"stale vault protection")
        s.send("close")
    with Session() as s:
        s.send("open",ok=False,slot="vault_live",digest=saved["saved"]["sha256"],vault_folder=str(vault))
        s.send("close")
    with Session() as s:
        s.send("open")
        start=time.perf_counter()
        for _ in range(100):
            state=s.command(op="wait",minutes=1)
        elapsed=time.perf_counter()-start
        check(state["journal_count"]==100,"100 actions in live process")
        s.send("close")
    print(f"Live session benchmark: 100 actions in {elapsed:.3f}s ({elapsed*10:.2f} ms/action), including JSON IPC",flush=True)

    def decode(kind,b,ok=True):
        p=subprocess.run([str(decoder)],input=json.dumps({"kind":kind,"data":base64.b64encode(b).decode()})+"\n",
                         capture_output=True,encoding="utf-8",timeout=10)
        check((p.returncode==0)==ok,f"decoder {kind}: {p.returncode}")
        if ok:return json.loads(p.stdout)
    valid=png()
    result=decode("png",valid)
    check(base64.b64decode(result["data"])==b"\x01\x02\x03\xff\x04\x05\x06\x80","RGBA round trip")
    result=decode("wav",wave())
    check(base64.b64decode(result["data"])==b"\0"*16 and result["rate"]==8000,"PCM round trip")
    for kind,b in [("png",valid[:-1]),("png",valid+b"x"),("png",png(w=2049)),("png",png(raw=b"\x05"+b"\0"*8)),
                   ("png",png(raw=b"\0"*100)),("png",png(extra=chunk(b"acTL",b"\0"*8))),
                   ("wav",wave()[:-1]),("wav",wave(b"x")),("wav",wave()+b"x"),("exe",b"MZ")]:
        decode(kind,b,False)
    # Fixed-seed mutation smoke: each single-bit flip must fail the PNG CRC or format checks.
    rng=random.Random(409)
    for _ in range(32):
        corrupt=bytearray(valid);i=rng.randrange(len(corrupt));corrupt[i]^=1<<rng.randrange(8)
        decode("png",bytes(corrupt),False)
    print(f"{checks} live session, vault, decoder and mutation assertions passed",flush=True)
