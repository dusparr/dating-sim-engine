"""Data-only dialogue choices over integer state."""
from tools.mechanics import KEY,integer,validate_actions,run_event
import copy
class Dialogue:
    def __init__(self,nodes):
        if not isinstance(nodes,list) or len(nodes)>256: raise ValueError("node budget")
        self.nodes={}
        for n in nodes:
            if set(n)!={"id","text","choices"} or not KEY.fullmatch(n["id"]) or n["id"] in self.nodes: raise ValueError("node")
            if not isinstance(n["text"],str) or len(n["text"])>4096: raise ValueError("text")
            if not isinstance(n["choices"],list) or len(n["choices"])>16: raise ValueError("choices")
            ids=set()
            for c in n["choices"]:
                if set(c)!={"id","text","requires","actions","next"} or not KEY.fullmatch(c["id"]) or c["id"] in ids: raise ValueError("choice")
                ids.add(c["id"])
                if not isinstance(c["text"],str) or len(c["text"])>512: raise ValueError("choice text")
                if not isinstance(c["requires"],list) or len(c["requires"])>16: raise ValueError("conditions")
                for r in c["requires"]:
                    if set(r)!={"key","min"} or not KEY.fullmatch(r["key"]): raise ValueError("condition")
                    integer(r["min"])
                validate_actions(c["actions"])
            self.nodes[n["id"]]=copy.deepcopy(n)
        for n in self.nodes.values():
            for c in n["choices"]:
                if c["next"] is not None and c["next"] not in self.nodes: raise ValueError("missing destination")
    def available(self,node,state):
        return [copy.deepcopy(c) for c in self.nodes[node]["choices"] if all(state.get(r["key"],0)>=r["min"] for r in c["requires"])]
    def choose(self,node,choice,state):
        for c in self.available(node,state):
            if c["id"]==choice: return c["next"],run_event(state,c["actions"])
        raise ValueError("unavailable choice")
