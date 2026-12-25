import unittest
from tools.tags import Tags
class TagsTests(unittest.TestCase):
    def test_sources(self):
        t=Tags();t.register("npc.rin")
        self.assertTrue(t.grant("npc.rin","ANGRY","social",5))
        self.assertFalse(t.grant("npc.rin","ANGRY","curse",10))
        self.assertEqual(t.advance(5),[])
        self.assertTrue(t.matches("npc.rin",["ANGRY"]))
        self.assertEqual(t.advance(10),[("npc.rin","ANGRY")])
        self.assertFalse(t.matches("npc.rin",["ANGRY"]))
    def test_cross_mod(self):
        t=Tags()
        for e in ("city.school","magic.academy","city.library"):t.register(e)
        t.grant("city.school","SCHOOL","city")
        t.grant("magic.academy","SCHOOL","magic")
        t.grant("magic.academy","MAGICAL","magic")
        t.grant("city.library","LIBRARY","city")
        self.assertEqual(t.find(any_tags=["SCHOOL","LIBRARY"],exclude_tags=["MAGICAL"]),["city.library","city.school"])
        self.assertFalse(t.matches("missing",exclude_tags=["ANGRY"]))
        with self.assertRaises(ValueError):t.find()
