"""Bounded event registry for the integer mechanics prototype."""
from tools.mechanics import KEY,validate_actions,run_event
import copy
class EventRegistry:
    def __init__(self, definitions):
        if not isinstance(definitions,list) or len(definitions)>256: raise ValueError("event count")
        self._events={}
        for item in definitions:
            if not isinstance(item,dict) or set(item)!={"id","trigger","priority","actions"}: raise ValueError("event fields")
            for k in ("id","trigger"):
                if not isinstance(item[k],str) or not KEY.fullmatch(item[k]): raise ValueError("event identifier")
            if type(item["priority"]) is not int or not -1000<=item["priority"]<=1000: raise ValueError("priority")
            if item["id"] in self._events: raise ValueError("duplicate event")
            validate_actions(item["actions"])
            self._events[item["id"]]=copy.deepcopy(item)
    def dispatch(self,trigger,state):
        if not isinstance(trigger,str) or not KEY.fullmatch(trigger): raise ValueError("trigger")
        handlers=sorted((e for e in self._events.values() if e["trigger"]==trigger),key=lambda e:(-e["priority"],e["id"]))
        actions=[a for e in handlers for a in e["actions"]]
        return run_event(state,actions)
