"""Host-side reaction selection, not effect execution."""
from tools.conditions import evaluate,validate_condition
from tools.tags import identifier
from tools.mechanics import validate_actions,run_event
import copy
class Reactions:
    def __init__(self,rules):
        if not isinstance(rules,list) or len(rules)>256:raise ValueError("rule count")
        self.rules=[];ids=set()
        for r in rules:
            if not isinstance(r,dict) or set(r)!={"id","trigger","priority","condition","actions"}:raise ValueError("rule")
            identifier(r["id"]);identifier(r["trigger"])
            if r["id"] in ids or type(r["priority"]) is not int or not -1000<=r["priority"]<=1000:raise ValueError("rule identity")
            ids.add(r["id"]);validate_condition(r["condition"]);validate_actions(r["actions"])
            self.rules.append(copy.deepcopy(r))
        self.rules.sort(key=lambda r:(-r["priority"],r["id"]))
    def dispatch(self,trigger,tags,state,context):
        identifier(trigger)
        # All conditions observe the same pre-dispatch state.
        selected=[r for r in self.rules if r["trigger"]==trigger and evaluate(r["condition"],tags,state,context)]
        actions=[a for r in selected for a in r["actions"]]
        return run_event(state,actions),[r["id"] for r in selected]
