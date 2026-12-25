"""Transactional host-side simulation bridge."""
from copy import deepcopy
from tools.activities import Activities,Activity,Request
from tools.tags import Tags,identifier
from tools.reactions import Reactions
from tools.conditions import validate_condition,evaluate
class Simulation:
    def __init__(self,reactions,interruptions):
        self.tags=Tags();self.activities=Activities();self.state={}
        self.reactions=Reactions(reactions)
        if not isinstance(interruptions,list) or len(interruptions)>128:raise ValueError("interruptions")
        self.interruptions=deepcopy(interruptions);ids=set()
        for r in self.interruptions:
            if set(r)!={"id","trigger","priority","condition","kind","policy"}:raise ValueError("rule")
            for k in ("id","trigger","kind"):identifier(r[k])
            if r["id"] in ids or type(r["priority"]) is not int or not -1000<=r["priority"]<=1000 or r["policy"] not in ("suspend","replace"):raise ValueError("rule")
            ids.add(r["id"]);validate_condition(r["condition"])
        self.sequence=0
    def dispatch(self,trigger,context,authorize):
        # Context and authorization are trusted host inputs.
        identifier(trigger)
        state,selected=self.reactions.dispatch(trigger,self.tags,self.state,context)
        activities=deepcopy(self.activities)
        requests=[]
        actor=context.get("nearby");target=context.get("activity");player=context.get("player")
        if actor and target and player and actor!=player:
            for i,r in enumerate(self.interruptions):
                if r["trigger"]==trigger and evaluate(r["condition"],self.tags,self.state,context):
                    requests.append(Request(r["id"],actor,target,r["priority"],Activity(f"reaction.{self.sequence}.{i}",r["kind"],(actor,player)),r["policy"]))
        accepted=activities.arbitrate(requests,authorize)
        self.state=state;self.activities=activities;self.sequence+=1
        return {"reactions":selected,"interruption":accepted}
