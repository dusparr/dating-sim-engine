import tempfile,unittest,shutil,json
from pathlib import Path
from tools.life import Game
from tools.life_demo import reference,ROOT,START
from tools.life_data import GROUPS
from tools.local_manager import Manager,game_from_pack
from tools.life_save import save,restore
from tools.world_loader import load_directory
from tools.safe_script import validate_script,validate_export,run_script,invoke_export,Fuel

P="sample.people.player";A="sample.people.alma";B="sample.people.bea"
PLAY="sample.social.play_rings";GIFT="sample.social.gift_token"
ITEM="sample.social.practice_token";AFF="sample.social.affection";MONEY="sample.social.money"
ENERGY="sample.social.energy";CHAT="sample.social.chat";EXPORT="sample.people.ring_points"
DEPS={"sample.social":["sample.town","sample.people"],"sample.people":[],"sample.town":[]}
def content():
    ds={};ls={}
    for name in ("town","people","social"):
        owner="sample."+name;ds[owner]=load_directory(ROOT/name);ls[owner]=load_directory(ROOT/name,"life.json",GROUPS)
    return ds,ls
def find(ls,kind,id):
    return next(r for r in ls["sample.social"][kind] if r["id"]==id)
def campus(g):
    g.command("travel",route="sample.town.station_campus")
    return g
def at_campus(ds,ls,**kw):
    return campus(Game(ds,ls,START,**kw))

class LifeAPITests(unittest.TestCase):
    def setUp(self):
        d=tempfile.TemporaryDirectory();self.addCleanup(d.cleanup);self.root=Path(d.name)
    def test_packed_minigame_inventory_and_cross_mod_export(self):
        g=campus(reference(Manager(self.root/"data")))
        self.assertNotIn(GIFT,{a["id"] for a in g.available(A)})
        g.command("start",activity=PLAY,partner=A)
        self.assertEqual(g.world.state["sample.social.nearby_count"],1)
        for _ in range(3):g.command("choose",choice="steady")
        self.assertEqual(g.last_minigame["result"],"win")
        self.assertEqual(g.last_minigame["vars"]["score"],6)
        self.assertEqual(g.item_count(P,ITEM),1);self.assertEqual(g.stat(P,ENERGY),95)
        self.assertEqual(g.relation(A,P,AFF),3)
        self.assertIn("minigame.completed",[r["event"] for r in g.last_trace])
        self.assertIn(GIFT,{a["id"] for a in g.available(A)})
        g.command("start",activity=GIFT,partner=A)
        self.assertEqual(g.item_count(P,ITEM),0);self.assertEqual(g.item_count(A,ITEM),1)
        self.assertEqual(g.relation(A,P,AFF),5)
        self.assertTrue(g.world.tags.matches(g.relation_entity(A,P),["FRIENDLY"]))
        self.assertIsNone(g.session)
    def test_seeded_random_mid_minigame_save(self):
        mgr=Manager(self.root/"data");g=campus(reference(mgr))
        g.command("start",activity=PLAY,partner=A);g.command("choose",choice="bold")
        if g.session is None:
            # Seed 0's first throw can be a win; use a deterministic partial session.
            g.command("start",activity=PLAY,partner=A);g.command("choose",choice="steady")
        path=self.root/"save.json";save(g,path);source,_=mgr.active()
        other=restore(path,lambda start,seed:game_from_pack(source,start,seed))
        self.assertEqual(other.session,g.session)
        for _ in range(3):
            if g.session is None:break
            g.command("choose",choice="bold");other.command("choose",choice="bold")
        self.assertEqual(other.last_minigame,g.last_minigame);self.assertEqual(other.items,g.items);self.assertEqual(other.relations,g.relations)
    def test_quit_and_timeout(self):
        ds,ls=content()
        game=find(ls,"minigames","sample.social.ring_toss")
        game["choices"][0]["script"]='game_set("score", 1)'
        g=at_campus(ds,ls,dependencies=DEPS);g.command("start",activity=PLAY,partner=A)
        for _ in range(3):g.command("choose",choice="steady")
        self.assertEqual(g.last_minigame["result"],"timeout");self.assertEqual(g.item_count(P,ITEM),0)
        self.assertEqual(g.choices(),[])
        g.command("start",activity=PLAY,partner=A);g.command("choose",choice="end")
        self.assertEqual(g.last_minigame["result"],"quit");self.assertEqual(g.last_minigame["round"],1)
    def test_foreign_export_requires_direct_dependency(self):
        ds,ls=content();g=at_campus(ds,ls)
        g.command("start",activity=PLAY,partner=A)
        with self.assertRaisesRegex(ValueError,"dependency denied"):g.command("choose",choice="steady")
        self.assertEqual(g.session["mini"]["round"],0);self.assertEqual(g.item_count(P,ITEM),0)
    def test_export_only_pure_and_bounded(self):
        for source in ('def exported():\n    return get("foreign.secret")','def exported():\n    return call_export("other.foo")','def exported():\n    return context("player")','def exported():\n    return set_state("foreign.secret", 1)','def exported():\n    return random_int(1,2)','x=1\ndef exported():\n    return 1'):
            with self.subTest(source=source),self.assertRaises(ValueError):validate_export(source)
        p=validate_export('def exported(x):\n    return append(x, 2)')
        self.assertEqual(invoke_export(p,[(1,)],Fuel(),0),(1,2))
        p=validate_export('def exported():\n    while True:\n        pass')
        with self.assertRaisesRegex(ValueError,"budget"):invoke_export(p,[],Fuel(50),0)
    def test_typed_script_rollback(self):
        ds,ls=content();a=find(ls,"activities",CHAT)
        a["choice_scripts"]={"hello.kind":f'add_stat("{P}", "{MONEY}", 10)\nadd_item("{P}", "{ITEM}", 1)\nset_stat("{P}", "sample.social.met", 1)'}
        g=at_campus(ds,ls,dependencies=DEPS);g.command("start",activity=CHAT,partner=A)
        before=list(g.journal)
        with self.assertRaises(ValueError):g.command("choose",choice="kind")
        self.assertEqual(g.stat(P,MONEY),30);self.assertEqual(g.item_count(P,ITEM),0)
        self.assertEqual(g.relation(A,P,AFF),0);self.assertEqual(g.journal,before)
        self.assertEqual(g.choices()[0]["id"],"kind")
    def test_typed_stat_query_and_choice_script(self):
        ds,ls=content();a=find(ls,"activities",CHAT)
        a["choice_scripts"]={"hello.kind":f'if get_stat("{P}", "{MONEY}") == 30:\n    add_stat("{P}", "{MONEY}", -2)\n    set_stat("{P}", "sample.social.met", True)\n    set_stat("{P}", "sample.social.mood", "happy")\n    add_relation("{A}", "{P}", "{AFF}", 2)'}
        g=at_campus(ds,ls,dependencies=DEPS);g.command("start",activity=CHAT,partner=A);g.command("choose",choice="kind")
        self.assertEqual(g.stat(P,MONEY),28);self.assertIs(g.stat(P,"sample.social.met"),True)
        self.assertEqual(g.relation(A,P,AFF),7)
    def test_foreign_dimension_and_nonparticipant_allowed(self):
        ds,ls=content();ls["sample.people"]["stats"].append(dict(id="sample.people.secret",name="Secret",type="int",default=0,min=0,max=20))
        find(ls,"activities",CHAT)["on_start"]=f'set_stat("{B}", "{MONEY}", 1)\nset_stat("{P}", "sample.people.secret", 1)'
        g=at_campus(ds,ls,dependencies=DEPS)
        g.command("start",activity=CHAT,partner=A)
        self.assertEqual(g.stat(B,MONEY),1);self.assertEqual(g.stat(P,"sample.people.secret"),1)
    def test_reserved_state_and_unknown_character_denied(self):
        for source in ('set_state("host.secret", 1)', 'set_state("unloaded.mod.secret", 1)',f'set_stat("missing.character", "{MONEY}", 1)'):
            ds,ls=content();find(ls,"activities",CHAT)["on_start"]=source
            g=at_campus(ds,ls,dependencies=DEPS)
            with self.assertRaises(ValueError):g.command("start",activity=CHAT,partner=A)
            self.assertIsNone(g.session);self.assertEqual(g.world.state,{})
    def test_transfer_overflow_rollback(self):
        ds,ls=content();find(ls,"items",ITEM)["max_stack"]=1
        a=find(ls,"activities",CHAT)
        a["on_start"]=f'add_item("{P}", "{ITEM}", 1)\nadd_item("{A}", "{ITEM}", 1)'
        g=at_campus(ds,ls,dependencies=DEPS);g.command("start",activity=CHAT,partner=A)
        g.command("choose",choice="kind");g.command("choose",choice="leave")
        with self.assertRaises(ValueError):g.command("start",activity=GIFT,partner=A)
        self.assertEqual(g.item_count(P,ITEM),1);self.assertEqual(g.item_count(A,ITEM),1);self.assertIsNone(g.session)
    def test_life_builtins_not_in_world_or_plain_script(self):
        with self.assertRaises(ValueError):validate_script('get_stat("people.a","social.money")')
        with self.assertRaises(ValueError):run_script('call_export("mine.foo")',{})
        with self.assertRaises(ValueError):run_script('open("bad")',{},capabilities={"open":lambda *a:0})
    def test_invalid_minigame_definition(self):
        ds,ls=content();find(ls,"minigames","sample.social.ring_toss")["rounds"]=33
        with self.assertRaises(ValueError):Game(ds,ls,START,dependencies=DEPS)
    def test_read_only_cross_mod_query(self):
        ds,ls=content();find(ls,"activities",CHAT)["on_start"]='adults = find_characters("ADULT")\nset_state("sample.social.adults", len(adults))\nset_state("sample.social.minute", game_tick())'
        g=at_campus(ds,ls,dependencies=DEPS);g.command("start",activity=CHAT,partner=A)
        self.assertEqual(g.world.state["sample.social.adults"],2);self.assertEqual(g.world.state["sample.social.minute"],495)
    def test_script_budget_rollback_on_game_round(self):
        ds,ls=content();find(ls,"minigames","sample.social.ring_toss")["choices"][0]["script"]='game_set("score", 5)\nwhile True:\n    pass'
        g=at_campus(ds,ls,dependencies=DEPS);g.command("start",activity=PLAY,partner=A)
        with self.assertRaisesRegex(ValueError,"budget"):g.command("choose",choice="steady")
        self.assertEqual(g.session["mini"]["round"],0);self.assertEqual(g.session["mini"]["vars"]["score"],0)
    def test_package_cannot_call_unlisted_provider(self):
        mgr=Manager(self.root/"data")
        for mod in ("town","people","social"):
            path=self.root/mod;shutil.copytree(ROOT/mod,path)
            if mod=="social":
                manifest=path/"manifest.json";m=json.loads(manifest.read_text())
                m["dependencies"]=[d for d in m["dependencies"] if d["id"]!="sample.people"]
                manifest.write_text(json.dumps(m))
            mgr.install_directory(path)
        g=campus(mgr.activate({"sample.social":"*","sample.people":"*"},START))
        g.command("start",activity=PLAY,partner=A)
        with self.assertRaisesRegex(ValueError,"dependency denied"):g.command("choose",choice="steady")
        self.assertEqual(g.session["mini"]["round"],0)
    def test_interrupted_minigame_resumes(self):
        ds,ls=content()
        bea=next(c for c in ds["sample.people"]["characters"] if c["id"]==B)
        bea["schedule"]=[{"start":480,"end":720,"priority":100,"selector":{"all_tags":["SCHOOL"]}}]
        ds["sample.people"]["rules"].append({"id":"sample.people.interrupt","trigger":"relationship.changed",
            "priority":10,"scope":"context","condition":{"op":"state_ge","key":"sample.people.flag","value":0},
            "effects":[{"op":"interrupt","actor":B,"target":P,"activity":"$activity","kind":"conversation","policy":"suspend"}]})
        mini=find(ls,"minigames","sample.social.ring_toss")
        mini["choices"][0]["script"]=f'game_set("score", game_get("score") + 1)\nadd_relation("{A}", "{P}", "{AFF}", 1)'
        g=at_campus(ds,ls,dependencies=DEPS,interruption_permissions=[("sample.people",B,"conversation")])
        g.command("start",activity=PLAY,partner=A);sid=g.session["id"]
        g.command("choose",choice="steady")
        self.assertIn(sid,g.world.activities.suspended);self.assertEqual(g.choices(),[])
        self.assertEqual(g.session["mini"]["vars"]["score"],1)
        g.command("resolve");self.assertIn(sid,g.world.activities.active)
        self.assertEqual(g.session["mini"]["round"],1);self.assertEqual(len(g.choices()),3)
    def test_inventory_query_and_declarative_item_effect(self):
        ds,ls=content();a=find(ls,"activities",CHAT)
        a["effects"].append({"kind":"item","id":ITEM,"actor":"player","op":"add","value":2})
        a["on_complete"]=f'items = inventory("{P}")\nset_state("sample.social.owned", items["{ITEM}"])'
        g=at_campus(ds,ls,dependencies=DEPS);g.command("start",activity=CHAT,partner=A)
        g.command("choose",choice="kind");g.command("choose",choice="leave")
        self.assertEqual(g.item_count(P,ITEM),2);self.assertEqual(g.world.state["sample.social.owned"],2)
    def test_shared_hook_budget(self):
        ds,ls=content();a=find(ls,"activities","sample.social.gift_token")
        a["requires"]=[]
        # Each hook is bounded individually, but together exhaust the command's fuel.
        source='i = 0\nwhile i < 600:\n    i += 1'
        a["on_start"]=source;a["on_complete"]=source
        g=at_campus(ds,ls,dependencies=DEPS)
        with self.assertRaisesRegex(ValueError,"budget"):g.command("start",activity=GIFT,partner=A)
        self.assertIsNone(g.session)
    def test_negative_item_count_rejected(self):
        ds,ls=content();find(ls,"activities",CHAT)["on_start"]=f'add_item("{P}", "{ITEM}", -1)'
        g=at_campus(ds,ls,dependencies=DEPS)
        with self.assertRaises(ValueError):g.command("start",activity=CHAT,partner=A)
        self.assertEqual(g.item_count(P,ITEM),0)
if __name__=="__main__":unittest.main()
