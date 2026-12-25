import json
import tempfile
import unittest
from pathlib import Path
from tools.content_loader import load_content

class ContentLoaderTests(unittest.TestCase):
    def test_graph(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            def write(name, **fields):
                (root/name).write_text(json.dumps(dict(schema_version=1, **fields)))
            write("content.json",includes=["a.json","b.json"])
            write("a.json",includes=["b.json"])
            write("b.json",type="character",data={"id":"saber"})
            self.assertEqual(len(load_content(root)),1)
            write("b.json",includes=["a.json"])
            with self.assertRaisesRegex(ValueError,"cycle"): load_content(root)
            write("b.json",includes=["../outside.json"])
            with self.assertRaisesRegex(ValueError,"path"): load_content(root)
            write("b.json",type="character",data={"id":"saber"})
            write("a.json",type="character",data={"id":"saber"})
            with self.assertRaisesRegex(ValueError,"duplicate record"): load_content(root)
            with self.assertRaisesRegex(ValueError,"file budget"): load_content(root,max_files=1)

if __name__=="__main__":
    unittest.main()
