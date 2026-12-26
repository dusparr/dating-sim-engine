import unittest
from tools.safe_script import run_script, validate_script, Fuel
from tools.events import EventRegistry
from tools.dialogue import Dialogue
from tools.activities import Activity
from tools.world_demo import make_world

def run(source, state=None, **kw):
    return run_script(source, state or {}, can_write=lambda k:k.startswith("mine."), **kw)

class ScriptTests(unittest.TestCase):
    def test_functions_arithmetic_and_loop(self):
        code = """
def score(x):
    if x % 2 == 0:
        return x * 2
    return 0
total = 0
for i in range(8):
    total += score(i)
add_state("mine.score", total)
"""
        self.assertEqual(run(code), {"mine.score":24})

    def test_while_break_continue(self):
        self.assertEqual(run("""
i = 0
while True:
    i += 1
    if i == 3:
        continue
    add_state("mine.score", i)
    if i == 5:
        break
"""), {"mine.score":12})

    def test_collections_and_membership(self):
        self.assertEqual(run("""
items = ["one", "two"]
items = append(items, "three")
scores = {"one": 2, "two": 3}
scores = put(scores, "three", 9)
for item in items:
    if item in scores:
        add_state("mine.score", scores[item])
"""), {"mine.score":14})

    def test_function_scope_and_recursion(self):
        self.assertEqual(run("""
def fact(n):
    if n == 0:
        return 1
    return n * fact(n - 1)
set_state("mine.score", fact(5))
"""), {"mine.score":120})

    def test_deny_native_and_os_constructs(self):
        for source in [
            "import os", "from pathlib import Path", 'open("file")',
            'eval("1")', 'exec("pass")', '__import__("os")',
            'x = (1).__class__', 'x = [1][0].__class__',
            'x = getattr(1, "x")', 'x = lambda: 1',
            'x = [i for i in range(10)]', 'x = f"{1}"',
            'try:\n    pass\nexcept:\n    pass',
            '@evil\ndef f():\n    pass', 'def f(x=open("file")):\n    pass',
            'if False:\n    import os', 'x = range(1, 3, step=1)',
            'x = 1 ** 2', 'x = 1.0', 'x = b"bytes"',
            'set_state = 4', 'def len(x):\n    pass',
            'x = {"a": 1, **{"b": 2}}'
        ]:
            with self.subTest(source=source), self.assertRaises(ValueError):
                validate_script(source)

    def test_runtime_limits(self):
        for source in [
            'while True:\n    pass',
            'def f():\n    return f()\nf()',
            'x = range(1000000000)', 'x = range(0, 1, 0)',
            'x = 1000000000 * 2', 'x = 1 // 0',
            'x = [[1]]', 'x = [1][-2]',
            'x = {"map": {"nested": 1}}',
            'x = missing', 'x = [1]\nx = x * 1000000000',
            'x = "'+'a'*1025+'"',
        ]:
            with self.subTest(source=source), self.assertRaises(ValueError):
                run(source)

    def test_transaction_rolls_back(self):
        state = {"mine.score":3}
        with self.assertRaises(ValueError):
            run('add_state("mine.score", 2)\nwhile True:\n    pass', state)
        self.assertEqual(state, {"mine.score":3})

    def test_cross_owner_denied_and_default_read_only(self):
        with self.assertRaisesRegex(ValueError,"denied"):
            run('k = "other." + "secret"\nset_state(k, 1)')
        with self.assertRaisesRegex(ValueError,"denied"):
            run_script('set_state("mine.score", 2)', {})
        self.assertEqual(run_script('x = get("mine.score")', {"mine.score":2}), {"mine.score":2})

    def test_shared_fuel(self):
        fuel = Fuel(20)
        run('for i in range(2):\n    pass', fuel=fuel)
        with self.assertRaises(ValueError):
            run('for i in range(4):\n    pass', fuel=fuel)

    def test_dialogue_loop_and_world_context(self):
        w = make_world();w.advance(480)
        def c(id, dest, script="pass"):
            return {"id":id,"text":id,"requires":[],"actions":[],"next":dest,"script":script}
        nodes = [{"id":"hub","text":"Hub","choices":[c("talk","topic",
                    'if has_tag(context("activity"), "TALKING"):\n    add_state("people.visits", 1)'),c("end",None)]},
                 {"id":"topic","text":"Topic","choices":[c("back","hub")]}]
        w.start_conversation(Activity("talk","conversation",("people.player","people.alma")),
                             "people",nodes,"hub","people.player",["TALKING"])
        for choice in ("talk","back","talk","back","end"):
            w.choose("talk",choice)
        self.assertEqual(w.state["people.visits"],2)
        self.assertNotIn("talk",w.conversations)

    def test_world_script_failure_preserves_currency_and_cursor(self):
        w=make_world();w.advance(480)
        nodes=[{"id":"start","text":"Hello","choices":[{"id":"bad","text":"Bad","requires":[],
            "actions":[{"op":"set","key":"people.score","value":2}],
            "script":'set_state("people.score", 3)\nset_state("city.bad", 1)',"next":None}]}]
        w.start_conversation(Activity("talk","conversation",("people.player","people.alma")),
                             "people",nodes,"start","people.player")
        with self.assertRaisesRegex(ValueError,"denied"):w.choose("talk","bad")
        self.assertEqual(w.state,{})
        self.assertEqual(w.conversations["talk"]["node"],"start")

    def test_world_rule_script_and_cascade_rollback(self):
        from tools.world import World
        defs = {"mine":{"locations":[],"characters":[],"rules":[{
            "id":"mine.rule","trigger":"day","priority":0,"scope":"context",
            "condition":{"op":"state_ge","key":"mine.score","value":0},
            "effects":[],"script":'add_state("mine.score", 4)'}]}}
        w=World(defs)
        trace=w.dispatch("day",{})
        self.assertEqual(w.state,{"mine.score":4})
        self.assertEqual(trace[0]["scripts"],["mine.rule"])
        defs["mine"]["rules"][0]["script"]='add_state("mine.score", 1)\nwhile True:\n    pass'
        w=World(defs)
        with self.assertRaises(ValueError):w.dispatch("day",{})
        self.assertEqual(w.state,{})
    def test_branch_uses_updated_state_and_default(self):
        w=make_world();w.advance(480)
        def c(id,dest,**kw):
            return dict(id=id,text=id,requires=[],actions=[],next=dest,**kw)
        nodes=[dict(id="start",text="Hi",choices=[c("try","start",
            script='add_state("people.count", 1)',
            branches=[{"condition":{"op":"state_ge","key":"people.count","value":2},"next":"end"}])]),
            dict(id="end",text="Done",choices=[c("leave",None)])]
        w.start_conversation(Activity("talk","conversation",("people.player","people.alma")),
            "people",nodes,"start","people.player")
        self.assertEqual(w.choose("talk","try")["next"],"start")
        self.assertEqual(w.choose("talk","try")["next"],"end")
        w.choose("talk","leave")
    def test_event_handlers_run_in_priority_order(self):
        events=EventRegistry([
            {"id":"mine.lower","trigger":"day","priority":0,"actions":[],
             "script":'add_state("mine.score", get("mine.score"))'},
            {"id":"mine.higher","trigger":"day","priority":1,"actions":[],
             "script":'set_state("mine.score", 3)'}],
            owner_of=lambda k:k.split(".")[0])
        self.assertEqual(events.dispatch("day",{}),{"mine.score":6})

    def test_event_denies_other_owner(self):
        events=EventRegistry([{"id":"mine.bad","trigger":"day","priority":0,"actions":[],
            "script":'set_state("other.score", 10)'}],owner_of=lambda k:k.split(".")[0])
        with self.assertRaisesRegex(ValueError,"denied"):events.dispatch("day",{})

if __name__ == "__main__": unittest.main()
