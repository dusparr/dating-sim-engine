"""Bounded event registry for the integer mechanics prototype."""
from tools.mechanics import KEY,validate_actions,run_event
from tools.safe_script import validate_script, run_script, Fuel
import copy
class EventRegistry:
    def __init__(self, definitions, *, owner_of=None):
        self._owner_of = owner_of
        if not isinstance(definitions,list) or len(definitions)>256: raise ValueError("event count")
        self._events={}
        for item in definitions:
            if not isinstance(item,dict) or not {"id","trigger","priority","actions"}<=set(item)<= {"id","trigger","priority","actions","script"}: raise ValueError("event fields")
            for k in ("id","trigger"):
                if not isinstance(item[k],str) or not KEY.fullmatch(item[k]): raise ValueError("event identifier")
            if type(item["priority"]) is not int or not -1000<=item["priority"]<=1000: raise ValueError("priority")
            if item["id"] in self._events: raise ValueError("duplicate event")
            validate_actions(item["actions"])
            if "script" in item: validate_script(item["script"])
            self._events[item["id"]]=copy.deepcopy(item)
    def dispatch(self,trigger,state):
        if not isinstance(trigger,str) or not KEY.fullmatch(trigger): raise ValueError("trigger")
        handlers=sorted((e for e in self._events.values() if e["trigger"]==trigger),key=lambda e:(-e["priority"],e["id"]))
        actions=[a for e in handlers for a in e["actions"]]
        validate_actions(actions)
        working = dict(state)
        fuel = Fuel()
        for handler in handlers:
            owner = self._owner_of(handler["id"]) if self._owner_of else None
            if self._owner_of:
                def check_writes(nodes):
                    for a in nodes:
                        if a["op"] in ("set","add") and (owner is None or self._owner_of(a["key"]) != owner):
                            raise ValueError("event state write denied")
                        if a["op"] == "if_ge":
                            check_writes(a["then"]);check_writes(a["else"])
                check_writes(handler["actions"])
            working = run_event(working,handler["actions"])
            if "script" in handler:
                working = run_script(handler["script"],working,fuel=fuel,
                    can_write=lambda key: owner is not None and self._owner_of(key)==owner)
        return run_event(working,[])
