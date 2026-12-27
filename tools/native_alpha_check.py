"""Targeted local playable-alpha test; run with a trusted built native host."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import time
from tools.mod_check import check_profile

FIXTURES=Path(__file__).resolve().parents[1]/"examples"/"life"

def run_checks(engine, root, scale=True):
    checks=0
    def check(value,message):
        nonlocal checks
        checks+=1
        if not value:raise AssertionError(message)
    def call(command,*args,payload=None,ok=True):
        p=subprocess.run([str(engine),str(root),command,*map(str,args)],
            input=json.dumps(payload) if payload is not None else "",encoding="utf-8",
            capture_output=True,timeout=120)
        check((p.returncode==0)==ok,f"{command}: {p.stderr}")
        return json.loads(p.stdout) if ok else None
    sources=[FIXTURES/m for m in ["town","people","social","guest"]]
    roots={"sample.guest":"*"}
    # Author check isolates its test library and exposes missing dependencies.
    missing=check_profile(engine,[sources[-1]],roots)
    check(not missing["ok"] and missing["phase"]=="resolve","dependency report")
    check(any(h["id"]=="sample.social" for h in missing["hints"]),"missing dependency hint")
    valid=check_profile(engine,sources,roots,"sample.people.harbor")
    check(valid["ok"] and len(valid["packages"])==4 and valid["checked_start"]=="sample.people.harbor","author validation")
    for folder in sources:call("pack-install",folder)
    pre=call("preview",payload={"roots":roots})
    check(pre["ok"] and pre["scenarios"][0]["id"]=="sample.people.harbor","scenario discovery")
    check(len(pre["dependencies"])==4,"dependency graph")
    call("active",ok=False)
    broken=call("preview",payload={"roots":roots,"start":"sample.people.missing"})
    check(not broken["ok"] and broken["phase"]=="scenario initialization","wrong start preview")
    call("active",ok=False)
    active=call("activate","sample.people.harbor",0,payload=roots)
    # Preview a different selection without replacing active, then test the
    # cross-mod character, tag-selected placement, two-way relationship view and date.
    call("preview",payload={"roots":{"sample.social":"*"}})
    check(call("active")==active,"preview must never replace active")
    commands=[]
    def play(*extra):
        commands.extend(extra)
        return call("play",payload={"profile":active["sha256"],"commands":commands})["view"]
    player="sample.people.player";guest="sample.guest.mira";dimension="sample.social.affection"
    view=play({"op":"travel","route":"sample.town.station_campus"})
    check(any(c["id"]==guest and c["nearby"] for c in view["contacts"]),"guest on cross-mod SCHOOL")
    check(any(a["command"].get("activity")=="sample.social.chat" and a["command"].get("partner")==guest for a in view["actions"]),"other mod generic activity")
    view=play({"op":"start","activity":"sample.guest.archives","partner":guest},{"op":"choose","choice":"offer"},{"op":"choose","choice":"again"},{"op":"choose","choice":"offer"},{"op":"choose","choice":"leave"})
    contact=next(c for c in view["contacts"] if c["id"]==guest)
    relation=next(r for r in contact["relationships"] if r["id"]==dimension)
    check(relation["toward_player"]==10 and relation["from_player"]==0,"directed relationship display")
    book=next(a["command"] for a in view["actions"] if a["command"].get("activity")=="sample.guest.tea" and a["command"]["op"]=="book")
    view=play(book,{"op":"travel","route":"sample.town.campus_cafe"})
    check(view["appointments"][0]["partner_name"]=="Mira Vale" and view["appointments"][0]["status"]=="upcoming","calendar presentation")
    wait=book["tick"]-view["state"]["tick"]
    view=play({"op":"wait","minutes":wait})
    check(any(c["id"]==guest and c["nearby"] for c in view["contacts"]),"guest on cross-mod CAFE")
    view=play({"op":"start","activity":"sample.guest.tea","partner":guest},{"op":"choose","choice":"listen"})
    check(view["appointments"][0]["status"]=="completed","guest date completed")
    relation=next(r for c in view["contacts"] if c["id"]==guest for r in c["relationships"] if r["id"]==dimension)
    check(relation["toward_player"]==13,"date effects cross mod")
    saved=call("play",payload={"commands":commands,"save_as":"guest_date"})
    restored=call("play",payload={"commands":[],"base_slot":"guest_date","base_digest":saved["saved"]["sha256"]})
    check(restored["view"]==saved["view"],"cross-mod save restore")
    if scale:
        # 96 independent tiny data-only mods + the four playable modules.
        # 16 add scheduled characters (not a large asset benchmark).
        folders=root.parent/"scale-source"
        folders.mkdir()
        start=time.perf_counter()
        for i in range(96):
            identity=f"scale.mod{i:03}"
            folder=folders/identity
            folder.mkdir()
            (folder/"manifest.json").write_text(json.dumps({"id":identity,"version":"1.0.0","engine":"*","dependencies":[],"conflicts":[],"provides":[]}),encoding="utf-8")
            if i<16:
                (folder/"world.json").write_text(json.dumps({"locations":[],"rules":[],"characters":[{"id":identity+".npc","world":"harbor","tags":["ADULT"],"schedule":[{"start":480,"end":720,"priority":1,"selector":{"all_tags":["PARK"]}}]}]}),encoding="utf-8")
            call("pack-install",folder)
        install=time.perf_counter()-start
        selected={**roots,**{f"scale.mod{i:03}":"*" for i in range(96)}}
        start=time.perf_counter()
        report=call("preview",payload={"roots":selected,"start":"sample.people.harbor"})
        elapsed=time.perf_counter()-start
        check(report["ok"] and len(report["packages"])==100,"100-package semantic preview")
        check(call("active")==active,"scale preview nonpublishing")
        print(f"Scale fixture: 100 selected packages, 16 extra characters; 96 imports {install:.3f}s, semantic preview {elapsed:.3f}s",flush=True)
    print(f"{checks} native alpha/authoring assertions passed",flush=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine",type=Path,required=True)
    parser.add_argument("--no-scale",action="store_true")
    args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="dating-alpha-") as directory:
        run_checks(args.engine.resolve(strict=True),Path(directory)/"library",not args.no_scale)

if __name__=="__main__":main()
