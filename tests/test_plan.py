import sqlite3
import unittest
from tools.plan import index,plan
from tools.resolve import ResolutionError
class PlanTests(unittest.TestCase):
    def test_pipeline(self):
        sha="a"*40
        def fetch(url):
            if url.endswith("/repos/test/root"): return {"id":1,"full_name":"test/root","default_branch":"main"}
            if url.endswith("/commits/main"): return {"sha":sha}
            if url.endswith("/catalog.json"): return {"schema_version":1,"sources":[{"type":"catalog","repository":"test/root","path":"catalog.json"}],"mods":[{"id":"test.core","repository":"test/root","manifest":"core.json"},{"id":"test.ext","repository":"test/root","manifest":"ext.json"}]}
            ext=url.endswith("/ext.json")
            return {"id":"test.ext" if ext else "test.core","version":"1.0.0","engine":"*","dependencies":[{"id":"test.core","constraint":"*"}] if ext else [],"conflicts":[],"provides":[]}
        with sqlite3.connect(":memory:") as db:
            self.assertEqual(index("test/root",db,fetch),1)
            self.assertEqual(len(plan(db,{"test.ext":"*"})),2)
            self.assertEqual(db.execute("SELECT count(*) FROM plan_edges").fetchone()[0],1)
            with self.assertRaises(ResolutionError): plan(db,{"test.missing":"*"})
