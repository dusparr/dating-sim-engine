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
    def _dispatch_one(self,trigger,context,authorize):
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
        return {"reactions":selected,"interruption":accepted,
                "replacement":next((r.replacement.id for r in requests if r.id==accepted),None)}
    def dispatch_chain(self,trigger,context,authorize):
        working=deepcopy(self);queue=[(trigger,dict(context))];trace=[]
        while queue:
            if len(trace)>=32:raise ValueError("event cascade budget")
            event,ctx=queue.pop(0)
            result=working._dispatch_one(event,ctx,authorize)
            trace.append(dict(result,event=event))
            if result["interruption"]:
                queue.append(("activity.interrupted",dict(ctx,previous_activity=ctx["activity"],activity=result["replacement"])))
        self.state=working.state;self.activities=working.activities;self.sequence=working.sequence
        return trace
    def dispatch(self,trigger,context,authorize):
        first=self.dispatch_chain(trigger,context,authorize)[0]
        return {k:first[k] for k in ("reactions","interruption")}

