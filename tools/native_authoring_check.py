"""Focused authoring, journal, diagnostics and save migration acceptance tests."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from tools.mod_wizard import scaffold

FIXTURES=Path(__file__).resolve().parents[1]/"examples"/"life"


def run_checks(engine, root):
    engine=Path(engine).resolve()
    root=Path(root)
    root.mkdir(parents=True,exist_ok=True)
    lib=root/"library"
    checks=0
    def expect(value,why):
        nonlocal checks
        checks+=1
        if not value:raise AssertionError(why)
    def call(op,*args,payload=None,ok=True):
        result=subprocess.run([str(engine),str(lib),op,*map(str,args)],input=json.dumps(payload) if payload is not None else "",
                              encoding="utf-8",capture_output=True,timeout=120)
        expect((result.returncode==0)==ok,f"{op}: {result.stderr}")
        return json.loads(result.stdout) if ok else None
    source=scaffold(root/"guest","author.guest","Robin Vale","Garden café","Hello!","Nice to meet you.")
    try:
        scaffold(source,"author.guest","Robin Vale","Garden café","Hello!","Nice to meet you.")
    except FileExistsError:pass
    else:raise AssertionError("wizard overwrote folder")
    for folder in ("town","people","social"):call("pack-install",FIXTURES/folder)
    call("pack-install",source)
    roots={"author.guest":"1.0.0"}
    start="sample.people.harbor"
    active=call("activate",start,0,payload=roots)
    process=subprocess.Popen([str(engine),str(lib),"session"],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                             text=True,encoding="utf-8")
    def request(body,success=True):
        process.stdin.write(json.dumps(body)+"\n");process.stdin.flush()
        response=json.loads(process.stdout.readline())
        expect(response["ok"]==success,repr(response))
        return response.get("data")
    commands=[{"op":"travel","route":"author.guest.arrive"},{"op":"start","activity":"author.guest.activity","partner":"author.guest.character"},
              {"op":"choose","choice":"repeat"},{"op":"choose","choice":"accept"}]
    try:
        opened=request({"op":"open"})
        expect(not opened["view"]["quests"][0]["completed"],"quest initially incomplete")
        expect(opened["view"]["panels"][0]["rows"][0]["value"]==0,"initial panel")
        before=request({"op":"inspect","entity":"author.guest.character"})
        expect(before["owner"]=="author.guest","owner")
        expect(any(t["tag"]=="ADULT" for t in before["tag_info"]["tags"]),"tag grants")
        request({"op":"inspect","entity":"invalid.missing"},False)
        for command in commands: view=request({"op":"command","command":command})["view"]
        expect(view["quests"][0]["completed"],"quest completion")
        expect(view["panels"][0]["rows"][0]["value"]==1,"panel tracks state")
        expect([h["text"] for h in view["history"]]==["Hello!","Let's talk a little more.","Hello!","Nice to meet you."],"dialogue loop history")
        old=request({"op":"save","slot":"original"})
        expect(old["view"]["history"]==view["history"],"save view stable")
        request({"op":"close"})
    finally:
        process.stdin.close()
        process.wait(timeout=10)
        process.stdout.close();process.stderr.close()
    original=call("export-save","original")
    from tools.local_manager import game_from_pack
    reference=game_from_pack(lib/"compiled"/(active["sha256"]+".dspack"),start,0)
    for command in commands:reference.command(command["op"],**{k:v for k,v in command.items() if k!="op"})
    expect(reference.fingerprint==original["fingerprint"],"native/Python v2 fingerprint")
    expect(reference.journal_view()=={k:view[k] for k in ("quests","panels","history")},"native/Python journal parity")
    revised=root/"revised";shutil.copytree(source,revised)
    mf=revised/"manifest.json";manifest=json.loads(mf.read_text());manifest["version"]="1.1.0";mf.write_text(json.dumps(manifest))
    lf=revised/"life.json";life=json.loads(lf.read_text());life["dialogues"][0]["nodes"][0]["choices"][0]["actions"][0]["value"]=2;lf.write_text(json.dumps(life))
    call("pack-install",revised)
    new_active=call("activate",start,0,payload={"author.guest":"1.1.0"})
    expect(new_active["sha256"]!=active["sha256"],"new profile")
    preview=call("migration-preview","original")
    expect(preview["ok"] and preview["commands"]==4 and "state" in preview["changed_fields"],"migration reports changes")
    call("migrate-save","original","new",payload={"token":"0"*64},ok=False)
    call("migrate-save","original","original",payload={"token":preview["token"]},ok=False)
    call("migrate-save","original","new",payload={"token":preview["token"]})
    expect(call("export-save","original")==original,"source preserved")
    expect(call("restore","new")["state"]["author.guest.met"]==2,"migrated game")
    expect(call("restore","original")["state"]["author.guest.met"]==1,"original pinned")
    call("migrate-save","original","new",payload={"token":preview["token"]},ok=False)
    # Removing the replayed activity is incompatible but is allowed in a new standalone profile.
    call("activate",start,0,payload={"sample.social":"*"})
    failed=call("migration-preview","original")
    expect(not failed["ok"] and failed["phase"]=="replay" and failed["command"]==1,"incompatible migration")
    call("migrate-save","original","broken",payload={"token":preview["token"]},ok=False)
    expect(len(call("saves"))==2,"no new slot on failure")
    # Unknown panel kind never activates; arbitrary executable fields rejected.
    invalid=root/"invalid";shutil.copytree(source,invalid)
    mf=invalid/"manifest.json";manifest["version"]="1.2.0";mf.write_text(json.dumps(manifest))
    lf=invalid/"life.json";life["panels"][0]["rows"][0]={"label":"Bad","kind":"execute","value":"example.exe"};lf.write_text(json.dumps(life))
    call("pack-install",invalid)
    bad=call("preview",payload={"roots":{"author.guest":"1.2.0"},"start":start})
    expect(not bad["ok"],"reject executable panel type")
    print(f"Authoring acceptance: {checks} checks passed",flush=True)
    return checks


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--engine",required=True,type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory(prefix="dating-journal-") as d:run_checks(args.engine,Path(d))
