import json,tempfile,unittest
from pathlib import Path
from tools.local_manager import Manager,game_from_pack
from tools.life_demo import reference,START,ROOT
from tools.life_save import save,restore
from tools.life import Game
from tools.media import png_bytes
from tools.pack import pack

P="sample.people.player";A="sample.people.alma";B="sample.people.bea"
AFF="sample.social.affection";MONEY="sample.social.money"
STATION="sample.town.station";CAMPUS="sample.town.campus";CAFE="sample.town.cafe"
CHAT="sample.social.chat";COFFEE="sample.social.coffee"
class LifeTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name);self.manager=Manager(self.root/"data");self.g=reference(self.manager)
    def travel(self):
        self.g.command("travel",route="sample.town.station_campus")
    def chat(self):
        self.travel();self.g.command("start",activity=CHAT,partner=A)
        self.g.command("choose",choice="kind");self.g.command("choose",choice="leave")
    def test_one_way_relationship_and_tags(self):
        self.chat();g=self.g
        self.assertEqual(g.relation(A,P,AFF),5);self.assertEqual(g.relation(P,A,AFF),0)
        self.assertTrue(g.world.tags.matches(g.relation_entity(A,P),["FRIENDLY"]))
        self.assertEqual(g.stat(P,"sample.social.met"),True)
        self.assertEqual(g.stat(P,"sample.social.mood"),"happy")
        self.assertEqual(g.tick,510)
    def test_booking_and_date(self):
        self.chat();g=self.g
        g.command("book",activity=COFFEE,partner=A,location=CAFE,tick=735)
        self.assertEqual(g.calendar()[0]["status"],"upcoming")
        g.command("travel",route="sample.town.campus_cafe");g.command("wait",minutes=215)
        self.assertEqual(g.tick,735);self.assertEqual(g.calendar()[0]["status"],"due")
        self.assertIn(COFFEE,{a["id"] for a in g.available(A)})
        g.command("start",activity=COFFEE,partner=A);g.command("choose",choice="sweet")
        self.assertEqual(g.tick,780);self.assertEqual(g.stat(P,MONEY),25);self.assertEqual(g.relation(A,P,AFF),15)
        self.assertTrue(g.world.tags.matches(g.relation_entity(A,P),["ROMANTIC_INTEREST"]))
        self.assertEqual(g.calendar()[0]["status"],"completed")
    def test_packed_reference_loop_and_script_persist(self):
        self.travel();g=self.g
        g.command("start",activity=CHAT,partner=A)
        for c in ("kind","back","kind","leave"):
            g.command("choose",choice=c)
        self.assertEqual(g.world.state["sample.social.kind_words"],2)
        self.assertEqual(g.relation(A,P,AFF),10)
        p=self.root/"save.json";save(g,p)
        source,_=self.manager.active()
        other=restore(p,lambda start,seed:game_from_pack(source,start,seed))
        self.assertEqual(other.world.state,g.world.state)
    def test_weekly_schedule(self):
        g=self.g
        self.assertEqual(g.world.positions[A],CAMPUS)
        g.command("wait",minutes=5*1440)
        self.assertEqual(g.world.positions[A],"sample.town.park")
        self.assertEqual(g.location,STATION)
    def test_travel_rejects_wrong_route_without_time_change(self):
        with self.assertRaises(ValueError):self.g.command("travel",route="sample.town.cafe_park")
        self.assertEqual(self.g.tick,480);self.assertEqual(self.g.journal,[])
    def test_cannot_book_before_requirements(self):
        with self.assertRaises(ValueError):self.g.command("book",activity=COFFEE,partner=A,location=CAFE,tick=735)
        self.assertEqual(self.g.appointments,{})
    def test_missed_and_overlapping_appointment(self):
        self.chat();g=self.g
        g.command("book",activity=COFFEE,partner=A,location=CAFE,tick=735)
        with self.assertRaises(ValueError):g.command("book",activity=COFFEE,partner=A,location=CAFE,tick=740)
        g.command("wait",minutes=270)
        self.assertEqual(g.calendar()[0]["status"],"missed")
    def test_mid_conversation_save(self):
        self.travel();g=self.g
        g.command("start",activity=CHAT,partner=A);g.command("choose",choice="kind")
        p=self.root/"save.json";save(g,p)
        source,_=self.manager.active()
        other=restore(p,lambda start,seed:game_from_pack(source,start,seed))
        self.assertEqual(other.dialogue_text(),g.dialogue_text())
        self.assertEqual(other.relation(A,P,AFF),5)
        other.command("choose",choice="leave");self.assertEqual(other.tick,510)
    def test_tampered_save_command(self):
        p=self.root/"save.json";save(self.g,p);data=json.loads(p.read_text())
        data["journal"]=[{"op":"__dict__","args":{}}];p.write_text(json.dumps(data))
        source,_=self.manager.active()
        with self.assertRaises(ValueError):restore(p,lambda start,seed:game_from_pack(source,start,seed))
    def test_save_profile_mismatch(self):
        p=self.root/"save.json";save(self.g,p);data=json.loads(p.read_text());data["fingerprint"]="0"*64;p.write_text(json.dumps(data))
        source,_=self.manager.active()
        with self.assertRaisesRegex(ValueError,"profile changed"):restore(p,lambda start,seed:game_from_pack(source,start,seed))
    def test_profile_atomic_rollback(self):
        before=self.manager.active()
        with self.assertRaises(KeyError):self.manager.activate({"sample.social":"*"},"missing.start")
        self.assertEqual(self.manager.active(),before)
    def test_manifest_dependency_and_approved_kind(self):
        self.assertEqual(len(self.manager.installed()),3)
        p,_=self.manager.active()
        with self.assertRaises(ValueError):self.manager.install(p)
    def test_corrupt_pack_rejected(self):
        p=self.root/"bad.dsmod";p.write_bytes(b"invalid")
        with self.assertRaises(ValueError):self.manager.install(p)
        self.assertEqual(len(self.manager.installed()),3)
    def test_image_limits(self):
        p=self.root/"art.dspack"
        raw=b"\x89PNG\r\n\x1a\n"+b"\x00\x00\x00\rIHDR"+(4096).to_bytes(4,"big")+(4096).to_bytes(4,"big")+b"\0"*12
        pack({"mods/sample.people/assets/test.png":raw},p)
        with self.assertRaisesRegex(ValueError,"dimensions"):png_bytes(p,"sample.people","assets/test.png")
    def test_cross_mod_effect_allowed(self):
        from tools.world_loader import load_directory
        from tools.life_data import GROUPS
        ds={};ls={}
        for name in ("town","people","social"):
            owner="sample."+name;ds[owner]=load_directory(ROOT/name);ls[owner]=load_directory(ROOT/name,"life.json",GROUPS)
        ls["sample.people"]["stats"].append(dict(id="sample.people.protected",name="Protected",type="int",default=0,min=0,max=100))
        ls["sample.social"]["activities"][0]["effects"].append(dict(kind="stat",id="sample.people.protected",actor="player",op="set",value=10))
        g=Game(ds,ls,START)
        g.command("travel",route="sample.town.station_campus");g.command("start",activity=CHAT,partner=A)
        g.command("choose",choice="kind");g.command("choose",choice="leave")
        self.assertEqual(g.stat(P,"sample.people.protected"),10)
