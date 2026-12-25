import unittest,tempfile
from pathlib import Path
from tools.pack import pack,Pack
class PackTests(unittest.TestCase):
    def test_determinism(self):
        with tempfile.TemporaryDirectory() as d:
            a=Path(d)/"a";b=Path(d)/"b"
            entries={"a.json":b"{}","b.json":b"{}"}
            pack(entries,a);pack(dict(reversed(list(entries.items()))),b)
            self.assertEqual(a.read_bytes(),b.read_bytes())
            with Pack(a) as p:
                self.assertEqual(p.read("a.json"),b"{}")
                self.assertEqual(p.entries["a.json"],p.entries["b.json"])
            with a.open("r+b") as f:
                f.seek(-1,2);f.write(b"x")
            with Pack(a) as p:
                with self.assertRaises(ValueError): p.verify()
    def test_path(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(ValueError): pack({"../a.json":b"{}"},Path(d)/"a")
