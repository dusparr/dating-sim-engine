"""Host-side activity lifecycle and deterministic interruption arbitration."""
from dataclasses import dataclass
from tools.tags import identifier
@dataclass(frozen=True)
class Activity:
    id:str
    kind:str
    participants:tuple
    interruptible:bool=True
@dataclass(frozen=True)
class Request:
    id:str
    actor:str
    target:str
    priority:int
    replacement:Activity
    policy:str="suspend"
class Activities:
    def __init__(self):
        self.active={}
        self.suspended={}
    def _validate(self,a):
        identifier(a.id);identifier(a.kind)
        if not isinstance(a.participants,tuple) or not 1<=len(a.participants)<=32 or len(set(a.participants))!=len(a.participants):raise ValueError("participants")
        for p in a.participants:identifier(p)
        if type(a.interruptible) is not bool:raise ValueError("interruptible")
    def start(self,a):
        self._validate(a)
        if len(self.active)+len(self.suspended)>=1024 or a.id in self.active or a.id in self.suspended:raise ValueError("activity identity or budget")
        if any(set(a.participants)&set(b.participants) for b in self.active.values()):raise ValueError("busy participant")
        self.active[a.id]=a
    def arbitrate(self,requests,authorize):
        if len(requests)>128:raise ValueError("request budget")
        ids=set()
        for r in requests:
            for v in (r.id,r.actor,r.target):identifier(v)
            self._validate(r.replacement)
            if r.id in ids or type(r.priority) is not int or not -1000<=r.priority<=1000 or r.policy not in ("suspend","replace"):raise ValueError("request")
            ids.add(r.id)
        for r in sorted(requests,key=lambda r:(-r.priority,r.id)):
            old=self.active.get(r.target)
            if old is None or not old.interruptible or r.actor not in r.replacement.participants or not set(old.participants)&set(r.replacement.participants):continue
            if not authorize(r,old):continue
            if r.replacement.id in self.active or r.replacement.id in self.suspended:continue
            if any(set(r.replacement.participants)&set(b.participants) for k,b in self.active.items() if k!=old.id):continue
            if r.policy=="suspend" and len(self.active)+len(self.suspended)>=1024:continue
            del self.active[old.id]
            if r.policy=="suspend":self.suspended[old.id]=old
            self.active[r.replacement.id]=r.replacement
            return r.id
        return None
    def finish(self,id):
        return self.active.pop(id)
    def resume(self,id):
        a=self.suspended[id]
        if any(set(a.participants)&set(b.participants) for b in self.active.values()):raise ValueError("busy participant")
        del self.suspended[id];self.active[id]=a
