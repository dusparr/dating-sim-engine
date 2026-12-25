import unittest,tempfile,zipfile,json,hashlib
from pathlib import Path
from tools.quarantine import quarantine
from tools.profiles import write_profile
class QuarantineTests(unittest.TestCase):
    def test_valid(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"source.zip"
            m=dict(id="test.core",version="1.0.0",engine="*",dependencies=[],conflicts=[],provides=[])
            with zipfile.ZipFile(p,"w") as z: z.writestr("manifest.json",json.dumps(m))
            sha=hashlib.sha256(p.read_bytes()).hexdigest()
            item=quarantine(p,sha,Path(d)/"cache")
            self.assertEqual(item["id"],"test.core")
            self.assertTrue(write_profile(Path(d)/"profiles","default",[item]).exists())
            with self.assertRaises(ValueError): quarantine(p,"0"*64,Path(d)/"cache")
    def test_collision(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"source.zip"
            with zipfile.ZipFile(p,"w") as z:
                z.writestr("manifest.json","{}")
                z.writestr("a.json","{}")
                z.writestr("a.json/b.json","{}")
            with self.assertRaises(ValueError): quarantine(p,hashlib.sha256(p.read_bytes()).hexdigest(),Path(d)/"cache")
