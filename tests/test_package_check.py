import hashlib
import tempfile
import unittest
import zipfile
from pathlib import Path
from tools.package_check import inspect_package
class PackageTests(unittest.TestCase):
    def test_paths(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"test.zip"
            for name,valid in [("characters/a.json",True),("../evil.json",False),("evil.dll",False),("CON.json",False)]:
                with zipfile.ZipFile(p,"w") as z:
                    z.writestr("manifest.json","{}")
                    z.writestr(name,"{}")
                sha=hashlib.sha256(p.read_bytes()).hexdigest()
                if valid: self.assertEqual(inspect_package(p,sha)["entries"],2)
                else:
                    with self.assertRaises(ValueError): inspect_package(p,sha)
