import unittest
from tools.activities import Activity
from tools.world import World
from tools.world_demo import make_world, demo

class WorldTests(unittest.TestCase):
    def begin(self):
        w = make_world()
        w.advance(480)
        w.start(Activity("talk", "conversation", ("people.player", "people.alma")), ["FLIRTING"])
        return w

    def test_crossover_chain(self):
        result = demo()
        self.assertEqual(set(result["positions"].values()), {"city.school"})
        self.assertEqual([r["event"] for r in result["trace"]],
                         ["conversation.choice", "tag.added", "activity.interrupted", "action.completed"])
        self.assertEqual(result["trace"][1]["interruption"], "social.interrupt")
        self.assertEqual(result["trace"][2]["actions"][0]["capability"], "social.slap")
        self.assertEqual(result["suspended"], ["talk"])

    def test_permission_denied(self):
        w = self.begin()
        w.tag_permissions = frozenset()
        trace = w.dispatch("conversation.choice", {"player": "people.player", "activity": "talk"})
        self.assertEqual(len(trace), 1)
        self.assertIn("talk", w.activities.active)
        self.assertFalse(w.tags.matches("people.bea", ["ANGRY"]))

    def test_schedule_and_expiry(self):
        w = self.begin()
        w.dispatch("conversation.choice", {"player": "people.player", "activity": "talk"})
        self.assertTrue(w.tags.matches("people.bea", ["ANGRY"]))
        self.assertEqual(w.advance(510)[0]["event"], "tag.removed")
        self.assertFalse(w.tags.matches("people.bea", ["ANGRY"]))
        replacement = next(iter(w.activities.active))
        w.finish(replacement)
        self.assertFalse(w.tags.matches(replacement))
        w.resume("talk")
        w.finish("talk")
        w.advance(900)
        self.assertEqual(set(w.positions.values()), {"city.cafe"})

    def test_transaction_budget(self):
        w = self.begin()
        w.MAX_EVENTS = 2
        with self.assertRaises(ValueError):
            w.dispatch("conversation.choice", {"player": "people.player", "activity": "talk"})
        self.assertIn("talk", w.activities.active)
        self.assertFalse(w.tags.matches("people.bea", ["ANGRY"]))
        self.assertEqual(w.serial, 0)

    def test_unregistered_capability_never_emitted(self):
        w = self.begin()
        w.action_permissions = frozenset()
        trace = w.dispatch("conversation.choice", {"player": "people.player", "activity": "talk"})
        self.assertEqual([r["event"] for r in trace], ["conversation.choice", "tag.added", "activity.interrupted"])
        self.assertEqual(trace[-1]["actions"], [])

    def test_busy_actor_retains_place(self):
        w = self.begin()
        w.advance(900)
        self.assertEqual(w.positions["people.player"], "city.school")
        self.assertEqual(w.positions["people.alma"], "city.school")
        self.assertEqual(w.positions["people.bea"], "city.cafe")
        trace = w.dispatch("conversation.choice", {"player": "people.player", "activity": "talk"})
        self.assertEqual(len(trace), 1)

    def test_capacity(self):
        w = make_world()
        w.locations["city.school"]["capacity"] = 1
        w.advance(480)
        self.assertEqual(list(w.positions.values()).count("city.school"), 1)
        self.assertEqual(list(w.positions.values()).count(None), 2)

    def test_dialogue_cursor_survives_interrupt(self):
        w = make_world()
        w.advance(480)
        nodes = [
            {"id": "start", "text": "Hello.", "choices": [
                {"id": "flirt", "text": "You look wonderful.", "requires": [],
                 "condition": {"op": "tags", "entity": "$activity", "all_tags": ["FLIRTING"]},
                 "actions": [{"op": "add", "key": "people.affection", "value": 2}], "next": "reply"}
            ]},
            {"id": "reply", "text": "Thank you.", "choices": [
                {"id": "bye", "text": "See you.", "requires": [], "actions": [], "next": None}
            ]}
        ]
        w.start_conversation(Activity("talk", "conversation", ("people.player", "people.alma")),
                             "people", nodes, "start", "people.player", ["FLIRTING"])
        self.assertEqual(w.choices("talk")[0]["id"], "flirt")
        result = w.choose("talk", "flirt")
        self.assertEqual(result["next"], "reply")
        self.assertEqual(w.state["people.affection"], 2)
        self.assertEqual(w.choices("talk"), [])
        w.finish(next(iter(w.activities.active)))
        w.resume("talk")
        self.assertEqual(w.choices("talk")[0]["id"], "bye")
        w.choose("talk", "bye")
        self.assertNotIn("talk", w.activities.active)
        self.assertNotIn("talk", w.conversations)

    def test_dialogue_rejects_cross_namespace_write(self):
        w = make_world()
        w.advance(480)
        nodes = [{"id": "start", "text": "Hi.", "choices": [
            {"id": "bad", "text": "Hi", "requires": [], "actions": [
                {"op": "set", "key": "other.secret", "value": 1}], "next": None}]}]
        with self.assertRaises(ValueError):
            w.start_conversation(Activity("talk", "conversation", ("people.player", "people.alma")),
                                 "people", nodes, "start", "people.player")

    def test_bad_rules(self):
        with self.assertRaises(ValueError):
            World({"bad": {"locations": [], "characters": [], "rules": [{
                "id": "bad.rule", "trigger": "test", "priority": 0, "scope": "context",
                "condition": {"op": "state_ge", "key": "x", "value": 0},
                "effects": [{"op": "shell"}]}]}})

if __name__ == "__main__": unittest.main()
