import unittest
from tools.simulation import Simulation
from tools.activities import Activity
class SimulationTests(unittest.TestCase):
    def test_confrontation(self):
        condition={"op":"all","conditions":[{"op":"tags","entity":"$nearby","all_tags":["ANGRY"]},{"op":"tags","entity":"$activity","all_tags":["FLIRTING"]}]}
        s=Simulation([], [dict(id="social.anger",trigger="conversation.choice",priority=100,condition=condition,kind="confrontation",policy="suspend")])
        for e in ("npc.rin","player","talk"):s.tags.register(e)
        s.tags.grant("npc.rin","ANGRY","mood")
        s.tags.grant("talk","FLIRTING","social")
        s.activities.start(Activity("talk","conversation",("player","npc.other")))
        ctx={"nearby":"npc.rin","player":"player","activity":"talk"}
        self.assertIsNone(s.dispatch("conversation.choice",ctx,lambda *_:False)["interruption"])
        self.assertEqual(s.dispatch("conversation.choice",ctx,lambda *_:True)["interruption"],"social.anger")
        self.assertIn("talk",s.activities.suspended)
        self.assertEqual(next(iter(s.activities.active.values())).kind,"confrontation")
