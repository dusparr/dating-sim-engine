import unittest,tempfile,json,hashlib
from pathlib import Path
from tools.compile_profile import pack_directory,compile_profile
from tools.pack import Pack
class CompileTests(unittest.TestCase):
    def test_roundtrip(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);src=root/"src";src.mkdir()
            manifest=dict(id="fixture.core",version="1.0.0",engine="*",dependencies=[],conflicts=[],provides=[])
            (src/"manifest.json").write_text(json.dumps(manifest))
            (src/"dialogue.json").write_text("[]")
            mod=root/"source.dsmod";pack_directory(src,mod)
            sha=hashlib.sha256(mod.read_bytes()).hexdigest()
            mod.rename(root/(sha+".dsmod"))
            lock=root/"lock.json";lock.write_text(json.dumps(dict(schema_version=1,packages=[dict(id="fixture.core",version="1.0.0",sha256=sha)])))
            out=root/"profile.dspack";compile_profile(lock,root,out)
            with Pack(out) as p:
                self.assertEqual(p.kind,"profile")
                self.assertEqual(p.read("mods/fixture.core/dialogue.json"),b"[]")
