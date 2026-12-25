import unittest
from tools.tags import Tags
from tools.conditions import evaluate
from tools.reactions import Reactions
class ReactionTests(unittest.TestCase):
    def test_context(self):
        t=Tags();t.register("npc.rin");t.register("talk.one")
        t.grant("npc.rin","ANGRY","mood");t.grant("talk.one","FLIRTING","social")
        condition={"op":"all","conditions":[{"op":"tags","entity":"$nearby","all_tags":["ANGRY"]},{"op":"tags","entity":"$conversation","all_tags":["FLIRTING"]}]}
        r=Reactions([dict(id="social.interrupt",trigger="conversation.choice",priority=1,condition=condition,actions=[dict(op="set",key="social.interrupt_requested",value=1)])])
        self.assertEqual(r.dispatch("conversation.choice",t,{},{"nearby":"npc.rin","conversation":"talk.one"}),({"social.interrupt_requested":1},["social.interrupt"]))
        self.assertEqual(r.dispatch("conversation.choice",t,{},{}),({},[]))
    def test_missing_negative(self):
        self.assertFalse(evaluate({"op":"tags","entity":"$actor","exclude_tags":["ANGRY"]},Tags(),{},{}))
