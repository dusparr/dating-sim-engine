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

    def test_followup_uses_exact_accepted_replacement(self):
        rule = dict(id="social.anger", trigger="conversation.choice", priority=100,
                    condition={"op":"tags","entity":"$nearby","all_tags":["ANGRY"]},
                    kind="confrontation",policy="suspend")
        follow = dict(id="social.followup", trigger="activity.interrupted", priority=0,
                      condition={"op":"tags","entity":"$activity","all_tags":["EXPECTED"]},
                      actions=[{"op":"set","key":"social.followed","value":1}])
        s = Simulation([follow], [rule])
        s.tags.register("reaction.0.0"); s.tags.grant("reaction.0.0","EXPECTED","fixture")
        s.tags.register("npc.rin"); s.tags.grant("npc.rin","ANGRY","mood")
        s.activities.start(Activity("reaction.0.99","unrelated",("npc.unrelated",)))
        s.activities.start(Activity("talk","conversation",("player","npc.other")))
        trace = s.dispatch_chain("conversation.choice",
                                  {"nearby":"npc.rin","player":"player","activity":"talk"},
                                  lambda *_: True)
        self.assertEqual(trace[0]["replacement"], "reaction.0.0")
        self.assertEqual(trace[1]["event"], "activity.interrupted")
        self.assertIn("reaction.0.99", s.activities.active)
        self.assertEqual(s.state["social.followed"], 1)
