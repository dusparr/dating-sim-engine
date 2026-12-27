"""Playable life-session host. All authored logic is bounded data."""
from copy import deepcopy
import hashlib,json
from tools.world import World
from tools.activities import Activity
from tools.life_data import read_content,value,number
from tools.placement import candidates
from tools.life_api import LifeAPI
from tools.safe_script import Fuel,run_script,validate_export
from tools.mod_storage import snapshot
from tools.conditions import evaluate

class Game:
    MAX_COMMANDS=1024
    def __init__(self, definitions, documents, start, *, seed=0, profile_identity="", dependencies=None, **permissions):
        self.world=World(definitions,seed=seed,shared_writes=True,**permissions)
        self.data,self.owners=read_content(self.world,documents)
        deps=dependencies or {}
        if set(deps)-self.world.mod_ids or any(set(v)-self.world.mod_ids for v in deps.values()):raise ValueError("dependency identity")
        self.dependencies={k:frozenset(v) for k,v in deps.items()}
        self.export_programs={k:validate_export(e["source"]) for k,e in self.data["exports"].items()}
        self.start_id=start
        self.seed=seed
        documents={owner:{k:v for k,v in doc.items() if k not in ("quests","panels","relationship_seeds","encounters") or v} for owner,doc in documents.items()}
        self.fingerprint=hashlib.sha256(json.dumps(["shared-game-writes-v1",definitions,documents,seed,profile_identity,{k:sorted(v) for k,v in permissions.items()},{k:sorted(v) for k,v in self.dependencies.items()}],sort_keys=True,separators=(",",":")).encode()).hexdigest()
        spec=self.data["starts"][start]
        self.player=spec["player"]
        self.values={}; self.relations={};self.items={};self.appointments={};self.session=None;self.last_minigame=None
        self.serial=0;self.journal=[];self.last_trace=[];self.vault_initial=None;self.vault_data=None
        self.history=[];self.quest_visible=set();self.quest_progress=set();self.encounter_due={};self.encounter_log=[]
        self.world.positions[self.player]=spec["location"]
        self.world.advance(spec["tick"],[self.player])
        if not self._can_enter(spec["location"]):raise ValueError("ineligible starting location")
        for _,r in sorted(self.data["relationship_seeds"].items()):
            a,b,d=r["actor"],r["target"],r["dimension"]
            self.relations[a,b,d]=r["value"];self._relation_tags(a,b,d)
        self._update_quests()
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
    def enable_vault(self,data):
        # Trusted host only, before any replay/game commands; no path is passed into Game.
        if self.journal or self.vault_initial is not None:raise ValueError("vault authorization belongs to a fresh session")
        self.vault_initial=snapshot(data);self.vault_data=deepcopy(self.vault_initial)
    def item_count(self,actor,item):
        return self.items.get((actor,item),0)
    def _set_item(self,actor,item,count):
        count=number(count,0,self.data["items"][item]["max_stack"])
        if count:
            if len(self.items)>=20000 and (actor,item) not in self.items:raise ValueError("inventory storage")
            self.items[actor,item]=count
        else:self.items.pop((actor,item),None)
        return count
    def _script(self,source,session,**context):
        if source is None:return
        owner=self.owners[session["activity"]]
        api=LifeAPI(self,owner,session)
        ctx=dict(self._bindings(session["partner"]),activity=session["id"],**context)
        self.world.state=run_script(source,self.world.state,can_write=lambda k:self.world.can_write_state(k,owner),
            tags=self.world.tags,context=ctx,fuel=self._script_fuel,capabilities=api.capabilities())
        api.flush()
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
        return self.item_count(actor,e["id"]) if e["kind"]=="item" else self.stat(actor,e["id"]) if target is None else self.relation(actor,target,e["id"])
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
            if e["kind"]=="item":self._set_item(actor,d,new)
            elif target is None:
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
    def _condition(self,cond):
        return evaluate(cond,self.world.tags,self.world.state,{"player":self.player})
    def _update_quests(self):
        for key,q in self.data["quests"].items():
            if key not in self.quest_visible and ("visible_if" not in q or self._condition(q["visible_if"])):
                self.quest_visible.add(key)
            if key in self.quest_visible:
                for index,o in enumerate(q["objectives"]):
                    if (key,index) not in self.quest_progress and self._condition(o["condition"]):
                        self.quest_progress.add((key,index))
    def _history_line(self,kind,speaker,text):
        if text:
            self.history.append(dict(kind=kind,speaker=speaker,text=text,tick=self.tick))
            self.history=self.history[-64:]
    def journal_view(self):
        quests=[]
        for key,q in sorted(self.data["quests"].items()):
            if key in self.quest_visible:
                objectives=[dict(text=o["text"],completed=(key,i) in self.quest_progress) for i,o in enumerate(q["objectives"])]
                quests.append(dict(id=key,name=q["name"],description=q["description"],objectives=objectives,
                                   completed=all(o["completed"] for o in objectives)))
        panels=[]
        for key,p in sorted(self.data["panels"].items()):
            if "visible_if" in p and not self._condition(p["visible_if"]):continue
            rows=[]
            for r in p["rows"]:
                kind=r["kind"]
                val=r["value"] if kind=="text" else self.world.state.get(r["key"],0) if kind=="state" else self.stat(self.player,r["id"]) if kind=="stat" else self.item_count(self.player,r["id"])
                rows.append(dict(label=r["label"],value=val))
            panel=dict(id=key,name=p["name"],rows=rows)
            if "controls" in p:
                panel["controls"]=[dict({k:v for k,v in c.items() if k not in ("script","enabled_if")},
                    enabled=not self._busy() and ("enabled_if" not in c or self._condition(c["enabled_if"]))) for c in p["controls"]]
            panels.append(panel)
        return dict(history=[dict(h,speaker=self.name(h["speaker"])) for h in self.history],quests=quests,panels=panels)
    def _panel(self,panel,control,**args):
        if self._busy() or set(args)-{"input"}:raise ValueError("panel unavailable")
        p=self.data["panels"][panel]
        if "visible_if" in p and not self._condition(p["visible_if"]):raise ValueError("panel not visible")
        c=next((c for c in p.get("controls",[]) if c["id"]==control),None)
        if c is None or ("enabled_if" in c and not self._condition(c["enabled_if"])):raise ValueError("control disabled or missing")
        k=c["kind"];v=args.get("input",False)
        if k=="button":
            if "input" in args:raise ValueError("unexpected panel input")
        elif "input" not in args:raise ValueError("missing panel input")
        elif k=="int":number(v,c["min"],c["max"])
        elif k=="select":
            if not isinstance(v,str) or v not in c["options"]:raise ValueError("invalid panel selection")
        elif not isinstance(v,str) or len(v)>c["max_length"]:raise ValueError("panel input length")
        ctx=dict(player=self.player,panel=panel,control=control,input=v)
        self.world.state=run_script(c["script"],self.world.state,can_write=lambda k:self.world.can_write_state(k,self.owners[panel]),
            tags=self.world.tags,context=ctx,fuel=self._script_fuel)
        del ctx["input"];self.last_trace+=self.world.dispatch("panel.action",ctx)
    def _encounters(self,op,previous_tick):
        remaining=8192;fired=0
        def busy(actor):return any(actor in a.participants for a in self.world.activities.active.values())
        for key,s in sorted(self.data["encounters"].items()):
            if fired>=8 or remaining==0:break
            conversation=s["trigger"]=="conversation"
            if conversation:
                if not self.session or self.session["id"] not in self.world.conversations or self.session["id"] not in self.world.activities.active or op not in ("start","choose"):continue
            elif self.tick<=previous_tick:continue
            if self.tick<self.encounter_due.get(key,0):continue
            selector=s["location"];matched=False;positions=sorted(self.world.positions.items())
            for actor,loc in positions:
                if remaining==0 or matched:break
                if not loc or busy(actor) or not self.world.tags.matches(actor,all_tags=s["actor_tags"]) or ("location" in selector and loc!=selector["location"]) or not self.world.tags.matches(loc,**{k:selector[k] for k in ("all_tags","any_tags","exclude_tags") if k in selector}):continue
                if conversation and (actor in (self.player,self.session["partner"]) or loc!=self.location):continue
                for target,target_loc in positions:
                    if remaining==0:break
                    remaining-=1
                    if actor==target or target_loc!=loc or not self.world.tags.matches(target,all_tags=s["target_tags"]):continue
                    if conversation:
                        if target not in (self.player,self.session["partner"]):continue
                    elif busy(target):continue
                    ctx=dict(player=self.player,actor=actor,target=target,location=loc,encounter=key,relationship=self.relation_entity(actor,target))
                    if conversation:ctx.update(activity=self.session["id"],partner=self.session["partner"])
                    if "condition" in s and not evaluate(s["condition"],self.world.tags,self.world.state,ctx):continue
                    self.encounter_due[key]=self.tick+s["cooldown"];fired+=1;matched=True
                    for e in s["relationship_effects"]:
                        d=e["id"];spec=self.data["relationships"][d];old=self.relation(actor,target,d)
                        v=max(spec["min"],min(spec["max"],old+e["delta"]))
                        if (actor,target,d) not in self.relations and len(self.relations)>=20000:raise ValueError("relationship storage")
                        self.relations[actor,target,d]=v;entity=self._relation_tags(actor,target,d)
                        if v!=old:self.last_trace+=self.world.dispatch("relationship.changed",dict(ctx,dimension=d,entity=entity))
                    if "script" in s:self.world.state=run_script(s["script"],self.world.state,can_write=lambda k:self.world.can_write_state(k,self.owners[key]),tags=self.world.tags,context=ctx,fuel=self._script_fuel)
                    self.last_trace+=self.world.dispatch("encounter.occurred",ctx)
                    self.encounter_log.append(dict(id=key,name=s["name"],actor=actor,target=target,location=loc,tick=self.tick));self.encounter_log=self.encounter_log[-32:]
                    if self.session and self.session["id"] not in self.world.activities.active and self.session["id"] not in self.world.activities.suspended:self.session=None
                    break
    def command(self,op,**args):
        # Only explicitly registered host commands may enter the replay journal.
        if len(self.journal)>=self.MAX_COMMANDS:raise ValueError("session journal full")
        methods={"travel":self._travel,"wait":self._wait,"book":self._book,"start":self._start,"choose":self._choose,"resolve":self._resolve,"panel":self._panel}
        if op not in methods:raise ValueError("unknown command")
        working=deepcopy(self);working.last_trace=[];working._script_fuel=Fuel()
        if op=="choose" and working.session:
            choice=args.get("choice")
            caption=next((c["text"] for c in working.choices() if c["id"]==choice),choice)
            working._history_line("choice",working.player,caption)
        getattr(working,methods[op].__name__)(**args)
        working._encounters(op,self.tick)
        if working.session and op in ("start","choose"):
            working._history_line("line",working.session["partner"],working.dialogue_text())
        working._update_quests()
        del working._script_fuel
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
        if "minigame" in a:
            mini=self.data["minigames"][a["minigame"]]
            self.session["mini"]={"round":0,"vars":deepcopy(mini["variables"]),"result":None}
            self.world.start(Activity(sid,"minigame",(self.player,partner)),a["tags"])
        elif a["dialogue"] is None:
            self.world.start(Activity(sid,"activity",(self.player,partner)),a["tags"])
        else:
            d=self.data["dialogues"][a["dialogue"]]
            self.world.start_conversation(Activity(sid,"conversation",(self.player,partner)),self.owners[d["id"]],d["nodes"],d["start"],self.player,a["tags"],context=self._bindings(partner))
        self._script(a.get("on_start"),self.session)
        if "mini" in self.session and self.session["mini"]["result"] is not None:self._complete()
        elif "minigame" not in a and a["dialogue"] is None:self._complete()
        elif sid not in self.world.activities.active and sid not in self.world.activities.suspended:self.session=None
    def choices(self):
        if self.session is None:return []
        if "mini" in self.session:
            if self.session["id"] not in self.world.activities.active:return []
            a=self.data["activities"][self.session["activity"]]
            return [{"id":c["id"],"text":c["text"]} for c in self.data["minigames"][a["minigame"]]["choices"]]
        return self.world.choices(self.session["id"])
    def dialogue_text(self):
        if self.session is None:return ""
        if "mini" in self.session:
            a=self.data["activities"][self.session["activity"]]
            return self.data["minigames"][a["minigame"]]["prompt"]
        s=self.world.conversations.get(self.session["id"])
        return "" if not s or s["node"] is None else s["dialogue"].nodes[s["node"]]["text"]
    def _choose(self,choice):
        if self.session is None:raise ValueError("no conversation")
        s=self.session;sid=s["id"];a=self.data["activities"][s["activity"]]
        if choice not in {c["id"] for c in self.choices()}:raise ValueError("choice unavailable")
        if "mini" in s:
            mini=s["mini"];spec=self.data["minigames"][a["minigame"]]
            selected=next(c for c in spec["choices"] if c["id"]==choice)
            mini["round"]+=1
            self._script(selected["script"],s,round=mini["round"],choice=choice)
            if mini["result"] is None and mini["round"]>=spec["rounds"]:mini["result"]="timeout"
            if mini["result"] is not None:self._complete()
            elif sid not in self.world.activities.active and sid not in self.world.activities.suspended:self.session=None
            return
        node=self.world.conversations[sid]["node"]
        result=self.world.choose(sid,choice)
        self.last_trace+=result["trace"]
        self._effects(a.get("choice_effects",{}).get(node+"."+choice,[]),s["partner"])
        self._script(a.get("choice_scripts",{}).get(node+"."+choice),s,node=node,choice=choice)
        if result["next"] is None:
            self._complete()
        elif sid not in self.world.conversations:
            self.session=None
    def _complete(self):
        s=self.session;a=self.data["activities"][s["activity"]];partner=s["partner"]
        mini=s.get("mini")
        ctx={"result":mini["result"],"round":mini["round"]} if mini else {}
        self._effects(a["effects"],partner)
        self._script(a.get("on_complete"),s,**ctx)
        if mini:self.last_minigame={"id":a["minigame"],"result":mini["result"],"round":mini["round"],"vars":deepcopy(mini["vars"])}
        if s["id"] in self.world.activities.active or s["id"] in self.world.activities.suspended:self.world.finish(s["id"])
        if s["booking"] is not None:self.appointments[s["booking"]]["used"]=True
        self.session=None
        self._advance(a["minutes"])
        if mini:self.last_trace+=self.world.dispatch("minigame.completed",{"player":self.player,"partner":partner,"activity":a["id"],"minigame":a["minigame"],"result":mini["result"],"round":mini["round"]})
        self.last_trace+=self.world.dispatch("activity.completed",{"player":self.player,"partner":partner,"activity":a["id"]})
    def _resolve(self):
        active=[a.id for a in self.world.activities.active.values() if self.player in a.participants and a.id.startswith("runtime.activity.")]
        if len(active)!=1:raise ValueError("no interruption")
        self.world.finish(active[0])
        if self.session is not None and self.session["id"] in self.world.activities.suspended:self.world.resume(self.session["id"])
