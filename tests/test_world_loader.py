import json, tempfile, unittest
from pathlib import Path
from tools.world_loader import load_definition, load_directory, load_pack
from tools.pack import pack

class LoaderTests(unittest.TestCase):
    def test_shared_include_and_pack_equivalence(self):
        entries = {
            "world.json": b'{"includes":["a.json","b.json"]}',
            "a.json": b'{"includes":["data/locations.json"]}',
            "b.json": b'{"includes":["data/locations.json"],"rules":[{"id":"fixture.rule"}]}',
            "data/locations.json": b'{"locations":[{"id":"fixture.school"}]}'
        }
        with tempfile.TemporaryDirectory() as d:
            root = Path(d) / "source"
            for name,data in entries.items():
                p = root / name
                p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(data)
            expected = load_directory(root)
            self.assertEqual(len(expected["locations"]), 1)
            mod = Path(d) / "fixture.dsmod"
            pack(entries, mod, "mod")
            self.assertEqual(load_pack(mod), expected)
            profile = Path(d) / "profile.dspack"
            pack({"mods/fixture/"+name: data for name,data in entries.items()}, profile)
            self.assertEqual(load_pack(profile, prefix="mods/fixture/"), expected)

    def test_cycle(self):
        entries = {"world.json": b'{"includes":["a.json"]}', "a.json": b'{"includes":["world.json"]}'}
        with self.assertRaisesRegex(ValueError, "cyclic"):
            load_definition(entries.__getitem__)

    def test_unsafe_and_duplicate(self):
        for data in [b'{"includes":["../world.json"]}', b'{"rules":[],"rules":[]}']:
            with self.assertRaises(ValueError):
                load_definition(lambda _: data)

    def test_packed_world_runs_same_scenario(self):
        from tools.world import World
        from tools.activities import Activity
        from tools.world_demo import demo
        fixture = Path(__file__).resolve().parents[1] / "docs/scripting/examples/world"
        entries = {p.name:p.read_bytes() for p in fixture.glob("*.json")}
        with tempfile.TemporaryDirectory() as d:
            profile = Path(d) / "test.dspack"
            packed = {}
            for owner in ("city", "people", "social"):
                permitted = [owner + ".json"]
                if owner == "social": permitted.append("social_rules.json")
                packed.update({"mods/"+owner+"/"+p:entries[p] for p in permitted})
            pack(packed, profile)
            defs = {owner:load_pack(profile, owner+".json", "mods/"+owner+"/") for owner in ("city", "people", "social")}
            world = World(defs, seed=1,
                tag_permissions=[("social","people.bea","ANGRY")],
                action_permissions=[("social","people.bea","social.slap")],
                interruption_permissions=[("social","people.bea","confrontation")])
            world.advance(480)
            world.start(Activity("talk","conversation",("people.player","people.alma")), ["FLIRTING"])
            trace = world.dispatch("conversation.choice", {"player":"people.player","activity":"talk"})
            self.assertEqual({"positions":world.positions,"trace":trace,
                              "suspended":sorted(world.activities.suspended)}, demo())
