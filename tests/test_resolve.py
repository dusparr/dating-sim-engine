import unittest
from tools.resolve import resolve, ResolutionError
def mod(id,version="1.0.0",deps=(),conflicts=()):
    return dict(id=id,version=version,engine=">=0.1.0 <1.0.0",dependencies=[dict(id=k,constraint=c) for k,c in deps],conflicts=list(conflicts))
class ResolverTests(unittest.TestCase):
    def test_dependency(self):
        self.assertEqual(set(resolve([mod("core"),mod("ext",deps=[("core","*")])],{"ext":"*"})),{"core","ext"})
    def test_conflict(self):
        with self.assertRaises(ResolutionError): resolve([mod("core"),mod("bad",conflicts=["core"])],{"core":"*","bad":"*"})
    def test_backtrack(self):
        mods=[mod("core"),mod("core","2.0.0"),mod("ext",deps=[("core","<2.0.0")])]
        self.assertEqual(resolve(mods,{"core":"*","ext":"*"})["core"]["version"],"1.0.0")
    def test_cycle(self):
        self.assertEqual(len(resolve([mod("a",deps=[("b","*")]),mod("b",deps=[("a","*")])],{"a":"*"})),2)
    def test_missing(self):
        with self.assertRaises(ResolutionError): resolve([],{"missing":"*"})
if __name__=="__main__": unittest.main()
