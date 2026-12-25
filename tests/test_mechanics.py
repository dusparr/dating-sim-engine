import unittest
from tools.mechanics import run_event
class MechanicsTests(unittest.TestCase):
    def test_relationship(self):
        state={"npc.affection":4}
        result=run_event(state,[{"op":"add","key":"npc.affection","value":2},{"op":"if_ge","key":"npc.affection","value":5,"then":[{"op":"set","key":"npc.route","value":1}],"else":[]}])
        self.assertEqual(result,{"npc.affection":6,"npc.route":1})
        self.assertEqual(state,{"npc.affection":4})
    def test_rollback(self):
        state={"npc.affection":4}
        with self.assertRaises(ValueError): run_event(state,[{"op":"add","key":"npc.affection","value":2},{"op":"shell","key":"npc.affection","value":0}])
        self.assertEqual(state,{"npc.affection":4})
    def test_budget(self):
        with self.assertRaises(ValueError): run_event({},[{"op":"set","key":"x","value":1}]*3,2)
