"""Targeted native systems and authoring regression (no network or runner)."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from tools.conversation_editor import Document
from tools.local_manager import game_from_pack
from tools.native_parity import snapshot

FIXTURES=Path(__file__).resolve().parents[1]/"examples"/"life"


def run_checks(engine,root):
    engine=Path(engine).resolve();root=Path(root);root.mkdir(parents=True,exist_ok=True);lib=root/"library"
    checks=0
    def expect(ok,why):
        nonlocal checks
        checks+=1
        if not ok:raise AssertionError(why)
    def call(cmd,*args,payload=None,ok=True):
        p=subprocess.run([str(engine),str(lib),cmd,*map(str,args)],input=json.dumps(payload) if payload is not None else "",
                         encoding="utf-8",capture_output=True,timeout=120)
        expect((p.returncode==0)==ok,f"{cmd}: {p.stderr}")
        return json.loads(p.stdout) if ok else None
    # Graph model: create loop and conditional end, round-trip, reject orphaned links.
    graph=Document()
    graph.add_dialogue("test.dialogue");graph.add_node("test.dialogue","again")
    row={"id":"continue","text":"Continue","requires":[],"actions":[{"op":"add","key":"test.counter","value":1}],"next":"again",
         "branches":[{"condition":{"op":"state_ge","key":"test.counter","value":2},"next":None}]}
    graph.put_choice("test.dialogue","start",row)
    graph.put_choice("test.dialogue","again",{"id":"back","text":"Back","requires":[],"actions":[],"next":"start"})
    expect(len(graph.graph("test.dialogue")[1])==3,"visual graph edges")
    graph.data["activities"]=[{"id":"test.activity","dialogue":"test.dialogue"}]
    graph.add_relationship_effect("test.dialogue","start","continue","test.activity","sample.social.affection",4)
    expect(graph.data["activities"][0]["choice_effects"]["start.continue"][0]["value"]==4,"guided relationship choice effect")
    try:graph.remove_node("test.dialogue","again")
    except ValueError:pass
    else:raise AssertionError("dangling node deletion accepted")
    expect("again" in graph.graph("test.dialogue")[0],"graph edit rolled back")
    copy=root/"graph.json";graph.save_copy(copy)
    expect(Document.load(copy).data==graph.data,"graph round trip")
    try:graph.save_copy(copy)
    except FileExistsError:pass
    else:raise AssertionError("editor overwrote source")
    for folder in ("town","people","social","guest","systems"):call("pack-install",FIXTURES/folder)
    active=call("activate","sample.people.harbor",0,payload={"sample.systems":"*"})
    reference=game_from_pack(lib/"compiled"/(active["sha256"]+".dspack"),"sample.people.harbor",0)
    pipe=subprocess.Popen([str(engine),str(lib),"session"],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding="utf-8")
    def req(body,ok=True):
        pipe.stdin.write(json.dumps(body)+"\n");pipe.stdin.flush();response=json.loads(pipe.stdout.readline())
        expect(response["ok"]==ok,repr(response));return response.get("data")
    commands=[]
    def command(c,ok=True):
        data=req({"op":"command","command":c},ok)
        if ok:
            reference.command(c["op"],**{k:v for k,v in c.items() if k!="op"});commands.append(c)
            expect(data["view"]["state"]==snapshot(reference),f"snapshot parity for {c}: {data['view']['state']} vs {snapshot(reference)}")
            expect(data["view"]["panels"]==reference.journal_view()["panels"],"panel parity")
        return data
    def panel(id,**value):return {"op":"panel","panel":"sample.systems.club_board","control":id,**value}
    def affection(view):
        return next(e["value"] for e in view["network"] if e["actor"]=="sample.guest.mira" and e["target"]=="sample.people.alma")
    try:
        initial=req({"op":"open","campaign":"test-one","autosave":True})["view"]
        expect(affection(initial)==8,"seeded NPC relation")
        reverse=next(e for e in initial["network"] if e["actor"]=="sample.people.alma" and e["target"]=="sample.guest.mira")
        expect(reverse["value"]==15,"separate directed reverse relationship")
        rivalry=next(e for e in initial["network"] if e["dimension"]=="sample.systems.rivalry")
        tags=req({"op":"inspect","entity":rivalry["entity"]})["tag_info"]["tags"]
        expect(rivalry["value"]==35 and any(t["tag"]=="RIVAL" for t in tags),"separate rivalry dimension and tags")
        expect("script" not in initial["panels"][0]["controls"][0],"no executable UI source in view")
        command(panel("practice"),False)
        command(panel("notice",input=99),False)
        command(panel("preference",input="bad"),False)
        command(panel("notes",input="x"*33),False)
        command(panel("notice",input=1))
        command(panel("preference",input="Tea"))
        command(panel("notes",input="γεια"))
        result=command(panel("practice"))
        expect(result["view"]["state"]["state"]["sample.systems.notes"]==4,"typed text accepted")
        command({"op":"travel","route":"sample.town.station_campus"})
        view=req({"op":"view"})["view"]
        expect(affection(view)==11 and len(view["encounters"])==1,"NPC encounter updated directed relationship")
        expect(next(e["value"] for e in view["network"] if e["dimension"]=="sample.systems.rivalry" and e["actor"]=="sample.guest.mira" and e["target"]=="sample.people.alma")==32,"rivalry reduced by NPC encounter")
        command({"op":"wait","minutes":5})
        expect(affection(req({"op":"view"})["view"])==11,"cooldown prevents repeat")
        data=command({"op":"start","activity":"sample.social.chat","partner":"sample.people.alma"})
        expect(len(data["view"]["state"]["suspended"])==1,"conversation interruption")
        expect(data["view"]["encounters"][-1]["id"]=="sample.systems.disagreement","reaction encounter")
        command(panel("notice",input=2),False)
        command({"op":"resolve"})
        command({"op":"choose","choice":"kind"})
        data=command({"op":"choose","choice":"leave"})
        expect(data.get("autosaved",{}).get("name")=="campaign_test-one_auto0","rotating autosave")
        quick=req({"op":"quicksave"})["saved"]
        expect(quick["name"]=="campaign_test-one_quick","campaign quicksave")
        req({"op":"rollback","keep":2,"expected_count":9,"backup":"wrong"},False)
        req({"op":"rollback","keep":2,"expected_count":10,"backup":"campaign_test-one_quick"},False)
        rolled=req({"op":"rollback","keep":2,"expected_count":10,"backup":"campaign_test-one_backup"})
        expect(rolled["journal_count"]==2,"rollback journal prefix")
        expect(rolled["view"]["state"]["state"]["sample.systems.notice"]==1,"rollback restored prior state")
        expect(affection(rolled["view"])==8,"rollback restored seeded relationship")
        expect("sample.systems.notes" not in rolled["view"]["state"]["state"],"rollback removed later writes")
        req({"op":"close"})
    finally:
        pipe.stdin.close();pipe.wait(timeout=10);pipe.stdout.close();pipe.stderr.close()
    expect(len(call("export-save","campaign_test-one_backup")["journal"])==10,"backup preserved complete branch")
    expect(len(call("saves"))==3,"autosave, quicksave, backup only")
    # Separate campaign cannot overwrite existing story accidentally; rotation stays bounded.
    pipe=subprocess.Popen([str(engine),str(lib),"session"],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding="utf-8")
    try:
        req({"op":"open","campaign":"test-one","autosave":True},False)
        req({"op":"open","campaign":"rotating","autosave":True})
        for i in range(40):req({"op":"command","command":{"op":"wait","minutes":1}})
        req({"op":"close"})
    finally:
        pipe.stdin.close();pipe.wait(timeout=10);pipe.stdout.close();pipe.stderr.close()
    expect(len(call("export-save","campaign_rotating_auto0")["journal"])==40,"oldest autosave rotated")
    expect(len(call("export-save","campaign_rotating_auto1")["journal"])==20,"second auto checkpoint")
    expect(len(call("export-save","campaign_rotating_auto2")["journal"])==30,"third auto checkpoint")
    vault=root/"vault";vault.mkdir()
    pipe=subprocess.Popen([str(engine),str(lib),"session"],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding="utf-8")
    try:
        req({"op":"open","vault_folder":str(vault)})
        req({"op":"command","command":{"op":"wait","minutes":1}})
        req({"op":"rollback","keep":0,"expected_count":1,"backup":"not-created"},False)
        req({"op":"close"})
    finally:
        pipe.stdin.close();pipe.wait(timeout=10);pipe.stdout.close();pipe.stderr.close()
    expect(len(call("saves"))==6,"vault rollback did not publish backup")
    # Invalid panel script and duplicate relationship seed may be packed but never activated.
    invalid=root/"invalid";shutil.copytree(FIXTURES/"systems",invalid)
    mf=invalid/"manifest.json";manifest=json.loads(mf.read_text());manifest["version"]="1.1.0";mf.write_text(json.dumps(manifest))
    lf=invalid/"life.json";life=json.loads(lf.read_text());life["panels"][0]["controls"][0]["script"]="open('example.txt')";lf.write_text(json.dumps(life))
    call("pack-install",invalid)
    expect(not call("preview",payload={"roots":{"sample.systems":"1.1.0"},"start":"sample.people.harbor"})["ok"],"unsafe script rejected")
    expect(call("active")["sha256"]==active["sha256"],"invalid preview preserved active")
    invalid2=root/"invalid2";shutil.copytree(FIXTURES/"systems",invalid2)
    mf=invalid2/"manifest.json";manifest["version"]="1.2.0";mf.write_text(json.dumps(manifest))
    lf=invalid2/"life.json";life=json.loads(lf.read_text());life["relationship_seeds"].append(dict(life["relationship_seeds"][0],id="sample.systems.duplicate"));lf.write_text(json.dumps(life))
    call("pack-install",invalid2)
    expect(not call("preview",payload={"roots":{"sample.systems":"1.2.0"},"start":"sample.people.harbor"})["ok"],"duplicate directed seed rejected")
    print(f"Systems acceptance: {checks} checks passed",flush=True)
    return checks


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("--engine",required=True,type=Path);args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="dating-systems-") as root:run_checks(args.engine,root)
