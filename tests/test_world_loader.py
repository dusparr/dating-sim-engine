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
