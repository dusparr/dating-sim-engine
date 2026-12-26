import json,os,tempfile,unittest
from pathlib import Path
from tools.mod_storage import DataVault,FILENAME,MAX_BYTES,snapshot
from tools.life_save import save,restore
from tools.life import Game
from tools.life_demo import START
from tools.safe_script import validate_script
from test_life_api import content,find,campus,DEPS,P,A,B,CHAT,GIFT,MONEY

class VaultTests(unittest.TestCase):
    def setUp(self):
        d=tempfile.TemporaryDirectory();self.addCleanup(d.cleanup)
        self.root=Path(d.name);self.folder=self.root/"allowed";self.folder.mkdir()
        self.vault=DataVault(self.folder)
    def game(self,source,*,data=None,hook="on_start"):
        ds,ls=content();find(ls,"activities",CHAT)[hook]=source
        def factory(start,seed):return Game(ds,ls,start,seed=seed,dependencies=DEPS)
        game=factory(START,0)
        if data is not None:game.enable_vault(data)
        campus(game)
        return game,factory
    def test_storage_default_denied(self):
        g,_=self.game('vault_write("mod.notes", "hello")')
        before=list(g.journal)
        with self.assertRaisesRegex(ValueError,"authorized"):g.command("start",activity=CHAT,partner=A)
        self.assertEqual(g.journal,before);self.assertIsNone(g.session)
        self.assertFalse((self.folder/FILENAME).exists())
    def test_optional_storage_check(self):
        g,_=self.game('if vault_enabled():\n    vault_write("mod.note", 1)\nelse:\n    set_state("sample.social.storage_disabled", 1)')
        g.command("start",activity=CHAT,partner=A)
        self.assertEqual(g.world.state["sample.social.storage_disabled"],1)
    def test_stage_flush_and_cross_mod_keys(self):
        original={"sample.people.shared":1}
        self.vault.write(original,expected={})
        g,_=self.game('n = vault_read("sample.people.shared", 0)\nvault_write("sample.people.shared", n + 2)\nvault_write("sample.town.settings", {"music": False})',data=self.vault.read())
        g.command("start",activity=CHAT,partner=A)
        self.assertEqual(g.vault_data,{"sample.people.shared":3,"sample.town.settings":{"music":False}})
        self.assertEqual(self.vault.read(),original)
        self.vault.write(g.vault_data,expected=original)
        self.assertEqual(self.vault.read(),g.vault_data)
        self.assertEqual([p.name for p in self.folder.iterdir()],[FILENAME])
    def test_path_traversal_denied_and_no_raw_fs(self):
        for key in ["../escape","C:/Windows/file","/etc/passwd","a/b","a\\b"]:
            g,_=self.game(f"vault_write({key!r}, 1)",data={})
            with self.subTest(key=key),self.assertRaises(ValueError):g.command("start",activity=CHAT,partner=A)
            self.assertEqual(g.vault_data,{})
        for source in ["open('file')","import os","read_file('data.json')"]:
            with self.assertRaises(ValueError):validate_script(source,life=True)
        self.assertFalse((self.root/"escape").exists())
    def test_failed_script_rolls_back_vault_and_game(self):
        g,_=self.game(f'vault_write("mod.notes", 2)\nadd_stat("{P}", "{MONEY}", 10)\nwhile True:\n    pass',data={"mod.notes":1})
        with self.assertRaisesRegex(ValueError,"budget"):g.command("start",activity=CHAT,partner=A)
        self.assertEqual(g.vault_data,{"mod.notes":1});self.assertEqual(g.stat(P,MONEY),30)
        self.assertIsNone(g.session);self.assertFalse((self.folder/FILENAME).exists())
    def test_delete_and_roundtrip_collections(self):
        g,_=self.game('vault_write("mod.list", [1, 2, "three"])\nvault_delete("mod.remove")',data={"mod.remove":True})
        g.command("start",activity=CHAT,partner=A)
        self.vault.write(g.vault_data,expected={})
        self.assertEqual(self.vault.read(),{"mod.list":(1,2,"three")})
    def test_save_replay_requires_fresh_opt_in_without_disk_write(self):
        data={"mod.counter":2};self.vault.write(data,expected={})
        g,factory=self.game('vault_write("mod.counter", vault_read("mod.counter", 0) + 1)',data=data)
        g.command("start",activity=CHAT,partner=A);path=self.root/"save.json";save(g,path)
        with self.assertRaisesRegex(ValueError,"authorization"):restore(path,factory)
        loaded=restore(path,factory,allow_vault=True)
        self.assertEqual(loaded.vault_initial,data);self.assertEqual(loaded.vault_data,{"mod.counter":3})
        self.assertEqual(self.vault.read(),data);self.assertEqual(loaded.journal,g.journal)
    def test_save_does_not_store_folder_path(self):
        g,_=self.game('pass',data={});path=self.root/"save.json";save(g,path)
        d=json.loads(path.read_text());self.assertEqual(d["vault_initial"],{})
        self.assertNotIn(str(self.folder),path.read_text())
    def test_late_grant_rejected(self):
        g,_=self.game('pass')
        with self.assertRaisesRegex(ValueError,"fresh"):g.enable_vault({})
    def test_stale_write_refused(self):
        self.vault.write({"mod.x":1},expected={})
        with self.assertRaisesRegex(ValueError,"changed"):self.vault.write({"mod.x":2},expected={})
        self.assertEqual(self.vault.read(),{"mod.x":1})
    def test_unknown_file_not_replaced(self):
        p=self.folder/FILENAME;p.write_text("other data")
        with self.assertRaises(ValueError):self.vault.write({"mod.notes":1},expected={})
        self.assertEqual(p.read_text(),"other data")
    def test_symlink_and_hardlink_rejected(self):
        target=self.root/"outside.json";target.write_text('{"format":"dating-sim-vault-1","data":{"mod.x":1}}')
        p=self.folder/FILENAME
        try:p.symlink_to(target)
        except (OSError,NotImplementedError):self.skipTest("symlinks unavailable")
        with self.assertRaises((OSError,ValueError)):self.vault.read()
        with self.assertRaises((OSError,ValueError)):self.vault.write({"mod.x":2},expected={})
        p.unlink();os.link(target,p)
        with self.assertRaises(ValueError):self.vault.read()
        self.assertEqual(json.loads(target.read_text())["data"],{"mod.x":1})
    def test_replaced_folder_denied(self):
        self.folder.rename(self.root/"old")
        self.folder.mkdir()
        with self.assertRaises(ValueError):self.vault.read()
    def test_conflict_detection_preserves_scalar_types(self):
        self.vault.write({"mod.x":True},expected={})
        with self.assertRaisesRegex(ValueError,"changed"):self.vault.write({"mod.x":2},expected={"mod.x":1})
        self.assertIs(self.vault.read()["mod.x"],True)
    def test_reference_pack_persists_optional_wins(self):
        from tools.life_demo import reference
        from tools.local_manager import Manager
        g=reference(Manager(self.root/"manager"));g.enable_vault(self.vault.read());campus(g)
        g.command("start",activity="sample.social.play_rings",partner=A)
        for _ in range(3):g.command("choose",choice="steady")
        self.assertEqual(g.vault_data,{"sample.social.festival_wins":1})
        self.assertFalse((self.folder/FILENAME).exists())
        self.vault.write(g.vault_data,expected={})
        self.assertEqual(self.vault.read(),{"sample.social.festival_wins":1})
    def test_budget_and_nested_data(self):
        for data in ({str("mod."+str(i)):i for i in range(257)},
                     {"mod.a":[[1]]},{"mod.a":["a"*1024]*17},
                     {"mod."+str(i):"a"*1024 for i in range(256)}):
            with self.subTest(data_size=len(data)),self.assertRaises(ValueError):snapshot(data)
        p=self.folder/FILENAME;p.write_bytes(b"x"*(MAX_BYTES+1))
        with self.assertRaises(ValueError):self.vault.read()
    def test_shared_world_rules_and_integer_state_without_author_grants(self):
        ds,ls=content()
        ds["sample.social"]["rules"].append({"id":"sample.social.shared_rule","trigger":"conversation.choice",
            "priority":10,"scope":"context","condition":{"op":"state_ge","key":"sample.people.signal","value":0},
            "script":'set_state("sample.people.signal", 4)',
            "effects":[{"op":"grant_tag","entity":A,"tag":"HAPPY","duration":None}]})
        g=campus(Game(ds,ls,START,dependencies=DEPS))
        g.command("start",activity=CHAT,partner=A);g.command("choose",choice="kind")
        self.assertEqual(g.world.state["sample.people.signal"],4)
        self.assertTrue(g.world.tags.matches(A,["HAPPY"]))

if __name__=="__main__":unittest.main()
