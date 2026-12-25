import unittest
from tools.activities import Activity,Request,Activities
class ActivityTests(unittest.TestCase):
    def test_interrupt_resume(self):
        a=Activities();a.start(Activity("talk","conversation",("player","npc.a")))
        r=Request("anger","npc.b","talk",10,Activity("reaction","confrontation",("player","npc.b")))
        self.assertIsNone(a.arbitrate([r],lambda *_:False))
        self.assertEqual(a.arbitrate([r],lambda *_:True),"anger")
        self.assertIn("talk",a.suspended)
        with self.assertRaises(ValueError):a.resume("talk")
        a.finish("reaction");a.resume("talk")
        self.assertIn("talk",a.active)
    def test_priority(self):
        a=Activities();a.start(Activity("talk","conversation",("player",)))
        def req(id,p):return Request(id,"npc.b","talk",p,Activity(id,"reaction",("player","npc.b")))
        self.assertEqual(a.arbitrate([req("low",1),req("high",2)],lambda *_:True),"high")
