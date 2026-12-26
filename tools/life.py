"""Playable life-session host. All authored logic is bounded data."""
from copy import deepcopy
import hashlib,json
from tools.world import World
from tools.activities import Activity
from tools.life_data import read_content,value,number
from tools.placement import candidates

class Game:
    MAX_COMMANDS=1024
    def __init__(self, definitions, documents, start, *, seed=0, profile_identity="", **permissions):
        self.world=World(definitions,seed=seed,**permissions)
        self.data,self.owners=read_content(self.world,documents)
        self.start_id=start
        self.seed=seed
        self.fingerprint=hashlib.sha256(json.dumps([definitions,documents,seed,profile_identity,{k:sorted(v) for k,v in permissions.items()}],sort_keys=True,separators=(",",":")).encode()).hexdigest()
        spec=self.data["starts"][start]
        self.player=spec["player"]
        self.values={}; self.relations={};self.appointments={};self.session=None
        self.serial=0;self.journal=[];self.last_trace=[]
        self.world.positions[self.player]=spec["location"]
        self.world.advance(spec["tick"],[self.player])
        if not self._can_enter(spec["location"]):raise ValueError("ineligible starting location")
    @property
    def tick(self):return self.world.tags.now
    @property
    def location(self):return self.world.positions.get(self.player)
    def name(self,e):
        return next((p["name"] for p in self.data["presentation"].values() if p["entity"]==e),e)
    def presentation(self,e):return next((p for p in self.data["presentation"].values() if p["entity"]==e),{})
    def stat(self,entity,d):
        return self.values.get((entity,d),self.data["stats"][d]["default"])
    def relation(self,actor,target,d):
        return self.relations.get((actor,target,d),self.data["relationships"][d]["default"])
    def relation_entity(self,actor,target):
        return "runtime.relationship."+hashlib.sha256((actor+"|"+target).encode()).hexdigest()
    def _relation_tags(self,actor,target,d):
        eid=self.relation_entity(actor,target);tags=self.world.tags
        if eid not in tags._entities:tags.register(eid)
        source="host.rel."+hashlib.sha256(d.encode()).hexdigest()
        spec=self.data["relationships"][d]
        effective=self.relation(actor,target,d)
        desired={r["tag"] for r in spec["tags"] if effective>=r["min"]}
        declared={r["tag"] for r in spec["tags"]}
        for tag in sorted(declared):
            if tag in desired:tags.grant(eid,tag,source)
            else:tags.revoke(eid,tag,source)
        return eid
    def _bindings(self,partner):
        return {"player":self.player,"partner":partner,
                "relationship":self.relation_entity(partner,self.player)}
    def _roles(self,e,partner):
        roles={"player":self.player,"partner":partner}
        return roles[e["actor"]],roles[e["target"]] if "target" in e else None
    def _measure(self,e,partner):
        actor,target=self._roles(e,partner)
        return self.stat(actor,e["id"]) if target is None else self.relation(actor,target,e["id"])
    def _requirements(self,a,partner):
        for e in a["requires"]:
            current=self._measure(e,partner);threshold=e["value"]
            if e["op"]=="eq" and current!=threshold:return False
            if e["op"]=="ge" and current<threshold:return False
            if e["op"]=="le" and current>threshold:return False
        return True
    def _effects(self,effects,partner):
        for e in effects:
            actor,target=self._roles(e,partner);d=e["id"];old=self._measure(e,partner)
            new=old+e["value"] if e["op"]=="add" else e["value"]
            if target is None:
                if len(self.values)>=20000 and (actor,d) not in self.values:raise ValueError("stat storage")
                self.values[actor,d]=value(self.data["stats"][d],new)
            else:
                spec=self.data["relationships"][d]
                if len(self.relations)>=20000 and (actor,target,d) not in self.relations:raise ValueError("relationship storage")
                self.relations[actor,target,d]=max(spec["min"],min(spec["max"],new))
                entity=self._relation_tags(actor,target,d)
                self.last_trace+=self.world.dispatch("relationship.changed",dict(self._bindings(partner),actor=actor,target=target,entity=entity,dimension=d))
    def _can_enter(self,loc):
        return loc in candidates(self.world.tags,self.world.locations,self.player,{"location":loc}) and self.world.characters[self.player]["world"]==self.world.locations[loc]["world"] and sum(c!=self.player and p==loc for c,p in self.world.positions.items())<self.world.locations[loc]["capacity"]
    def neighbors(self):return self.world._nearby(self.player)
    def routes(self):
        return sorted((r for r in self.data["routes"].values() if r["from"]==self.location),key=lambda r:r["id"])
    def _busy(self):
        return self.session is not None or any(self.player in a.participants for a in self.world.activities.active.values())
    def _advance(self,minutes):
        number(minutes,1,10080)
        self.last_trace+=self.world.advance(self.tick+minutes,[self.player])
    def available(self,partner,*,location=None,booking=False):
        here=self.location if location is None else location
        if partner==self.player or partner not in self.world.characters:return []
        if not booking and (partner not in self.neighbors() or self._busy() or any(partner in a.participants for a in self.world.activities.active.values())):return []
        out=[]
        for a in self.data["activities"].values():
            if here not in candidates(self.world.tags,self.world.locations,self.player,a["location"]):continue
            if not self.world.tags.matches(partner,all_tags=a["partner_tags"]) or not self._requirements(a,partner):continue
            if a["appointment_only"] and not booking and not self._due(a["id"],partner):continue
            out.append(a)
        return sorted(out,key=lambda a:a["id"])
    def _due(self,activity,partner):
        return next((k for k,p in self.appointments.items() if p["activity"]==activity and p["partner"]==partner and p["location"]==self.location and p["tick"]<=self.tick<p["tick"]+30 and not p["used"]),None)
    def calendar(self):
        return [dict(p,id=k,status="completed" if p["used"] else "upcoming" if self.tick<p["tick"] else "due" if self.tick<p["tick"]+30 else "missed") for k,p in sorted(self.appointments.items())]
    def command(self,op,**args):
        # Only explicitly registered host commands may enter the replay journal.
        if len(self.journal)>=self.MAX_COMMANDS:raise ValueError("session journal full")
        methods={"travel":self._travel,"wait":self._wait,"book":self._book,"start":self._start,"choose":self._choose,"resolve":self._resolve}
        if op not in methods:raise ValueError("unknown command")
        working=deepcopy(self);working.last_trace=[]
        getattr(working,methods[op].__name__)(**args)
        working.journal.append({"op":op,"args":deepcopy(args)})
        self.__dict__.update(working.__dict__)
        return self.last_trace
    def _travel(self,route):
        if self._busy():raise ValueError("busy")
        r=self.data["routes"][route]
        if r["from"]!=self.location:raise ValueError("route not reachable")
        self.world.positions[self.player]=None
        self._advance(r["minutes"])
        if not self._can_enter(r["to"]):raise ValueError("destination unavailable")
        self.world.positions[self.player]=r["to"]
        self.last_trace+=self.world.dispatch("location.entered",{"player":self.player,"location":r["to"]})
    def _wait(self,minutes):
        if self._busy():raise ValueError("busy")
        self._advance(minutes)
    def _book(self,activity,partner,location,tick):
        number(tick,self.tick+1,self.tick+10080)
        if len(self.appointments)>=128 or self._busy():raise ValueError("booking unavailable")
        if not self._can_enter(location) or self.world.characters[partner]["world"]!=self.world.locations[location]["world"]:raise ValueError("appointment location")
        if activity not in {a["id"] for a in self.available(partner,location=location,booking=True)}:raise ValueError("appointment requirements")
        end=tick+self.data["activities"][activity]["minutes"]+30
        for p in self.appointments.values():
            if not p["used"] and tick<p["tick"]+self.data["activities"][p["activity"]]["minutes"]+30 and p["tick"]<end:raise ValueError("overlapping appointment")
        self.serial+=1;self.appointments[str(self.serial)]={"activity":activity,"partner":partner,"location":location,"tick":tick,"used":False}
    def _start(self,activity,partner):
        if activity not in {a["id"] for a in self.available(partner)}:raise ValueError("activity unavailable")
        a=self.data["activities"][activity];self.serial+=1;sid="life.session."+str(self.serial)
        self.session={"id":sid,"activity":activity,"partner":partner,"booking":self._due(activity,partner)}
        for d in self.data["relationships"]:self._relation_tags(partner,self.player,d);self._relation_tags(self.player,partner,d)
        if a["dialogue"] is None:
            self.world.start(Activity(sid,"activity",(self.player,partner)),a["tags"])
            self._complete()
        else:
            d=self.data["dialogues"][a["dialogue"]]
            self.world.start_conversation(Activity(sid,"conversation",(self.player,partner)),self.owners[d["id"]],d["nodes"],d["start"],self.player,a["tags"],context=self._bindings(partner))
    def choices(self):
        if self.session is None:return []
        return self.world.choices(self.session["id"])
    def dialogue_text(self):
        if self.session is None:return ""
        s=self.world.conversations.get(self.session["id"])
        return "" if not s or s["node"] is None else s["dialogue"].nodes[s["node"]]["text"]
    def _choose(self,choice):
        if self.session is None:raise ValueError("no conversation")
        s=self.session;sid=s["id"];a=self.data["activities"][s["activity"]]
        if choice not in {c["id"] for c in self.choices()}:raise ValueError("choice unavailable")
        node=self.world.conversations[sid]["node"]
        result=self.world.choose(sid,choice)
        self.last_trace+=result["trace"]
        self._effects(a.get("choice_effects",{}).get(node+"."+choice,[]),s["partner"])
        if result["next"] is None:
            self._complete()
        elif sid not in self.world.conversations:
            self.session=None
    def _complete(self):
        s=self.session;a=self.data["activities"][s["activity"]];partner=s["partner"]
        self._effects(a["effects"],partner)
        if s["id"] in self.world.activities.active:self.world.finish(s["id"])
        if s["booking"] is not None:self.appointments[s["booking"]]["used"]=True
        self.session=None
        self._advance(a["minutes"])
        self.last_trace+=self.world.dispatch("activity.completed",{"player":self.player,"partner":partner,"activity":a["id"]})
    def _resolve(self):
        active=[a.id for a in self.world.activities.active.values() if self.player in a.participants and a.id.startswith("runtime.activity.")]
        if len(active)!=1:raise ValueError("no interruption")
        self.world.finish(active[0])
        if self.session is not None and self.session["id"] in self.world.activities.suspended:self.world.resume(self.session["id"])
