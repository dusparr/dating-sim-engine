import unittest
from tools.mechanics import run_event,validate_actions
class ValidationTests(unittest.TestCase):
    def test_inactive_branch(self):
        with self.assertRaises(ValueError):
            run_event({},[{"op":"if_ge","key":"x","value":1,"then":[{"op":"shell","key":"x","value":0}],"else":[]}])
    def test_static_budget(self):
        with self.assertRaises(ValueError):
            validate_actions([{"op":"if_ge","key":"x","value":1,"then":[{"op":"set","key":"x","value":0}],"else":[{"op":"set","key":"x","value":1}]}],2)
