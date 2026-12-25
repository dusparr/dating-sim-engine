import unittest
from tools.events import EventRegistry
def event(id,priority,actions):
    return dict(id=id,trigger="social.gift",priority=priority,actions=actions)
class EventTests(unittest.TestCase):
    def test_order(self):
        registry=EventRegistry([event("b",0,[dict(op="add",key="social.affection",value=2)]),event("a",1,[dict(op="set",key="social.affection",value=3)])])
        self.assertEqual(registry.dispatch("social.gift",{})["social.affection"],5)
    def test_atomic(self):
        registry=EventRegistry([event("a",1,[dict(op="set",key="x",value=1000000000)]),event("b",0,[dict(op="add",key="x",value=1)])])
        state={"x":0}
        with self.assertRaises(ValueError): registry.dispatch("social.gift",state)
        self.assertEqual(state,{"x":0})
    def test_duplicate(self):
        with self.assertRaises(ValueError): EventRegistry([event("a",0,[]),event("a",0,[])])
