import unittest
from tools.dialogue import Dialogue
class DialogueTests(unittest.TestCase):
    def test_gate(self):
        d=Dialogue([dict(id="start",text="Hello",choices=[dict(id="date",text="Ask out",requires=[{"key":"trust","min":5}],actions=[{"op":"add","key":"affection","value":2}],next=None)])])
        self.assertEqual(d.available("start",{}),[])
        with self.assertRaises(ValueError): d.choose("start","date",{})
        self.assertEqual(d.choose("start","date",{"trust":5}),(None,{"trust":5,"affection":2}))
