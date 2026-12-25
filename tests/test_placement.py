import unittest
from tools.tags import Tags
from tools.placement import candidates
class PlacementTests(unittest.TestCase):
    def test_admission(self):
        t=Tags()
        for e in ("npc.rin","city.school","magic.school"):t.register(e)
        for e in ("city.school","magic.school"):t.grant(e,"SCHOOL","world")
        locations={"city.school":{"allow_ambient":True},"magic.school":{"allow_ambient":True,"required_character_tags":["MAGE"]}}
        self.assertEqual(candidates(t,locations,"npc.rin",{"all_tags":["SCHOOL"]}),["city.school"])
        t.grant("npc.rin","MAGE","npc")
        self.assertEqual(candidates(t,locations,"npc.rin",{"all_tags":["SCHOOL"]}),["city.school","magic.school"])
        self.assertEqual(candidates(t,locations,"npc.rin",{"location":"missing.school"}),[])
