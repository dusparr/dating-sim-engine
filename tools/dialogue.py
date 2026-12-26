"""Data-only dialogue choices over integer state."""
from tools.mechanics import KEY,integer,validate_actions,run_event
import copy
from tools.conditions import evaluate, validate_condition
from tools.safe_script import validate_script, run_script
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
                if not isinstance(c,dict) or not {"id","text","requires","actions","next"}<=set(c) or not set(c)<={"id","text","requires","actions","next","condition","script","branches"} or not KEY.fullmatch(c["id"]) or c["id"] in ids: raise ValueError("choice")
                ids.add(c["id"])
                if not isinstance(c["text"],str) or len(c["text"])>512: raise ValueError("choice text")
                if not isinstance(c["requires"],list) or len(c["requires"])>16: raise ValueError("conditions")
                for r in c["requires"]:
                    if set(r)!={"key","min"} or not KEY.fullmatch(r["key"]): raise ValueError("condition")
                    integer(r["min"])
                validate_actions(c["actions"])
                if "script" in c: validate_script(c["script"])
                if "condition" in c: validate_condition(c["condition"])
                if "branches" in c:
                    if not isinstance(c["branches"],list) or len(c["branches"])>16: raise ValueError("branch budget")
                    for branch in c["branches"]:
                        if not isinstance(branch,dict) or set(branch)!={"condition","next"}: raise ValueError("branch")
                        validate_condition(branch["condition"])
            self.nodes[n["id"]]=copy.deepcopy(n)
        for n in self.nodes.values():
            for c in n["choices"]:
                for dest in [c["next"]]+[b["next"] for b in c.get("branches",[])]:
                    if dest is not None and (not isinstance(dest,str) or dest not in self.nodes): raise ValueError("missing destination")
    def available(self,node,state,tags=None,context=None):
        return [copy.deepcopy(c) for c in self.nodes[node]["choices"]
                if all(state.get(r["key"],0)>=r["min"] for r in c["requires"])
                and ("condition" not in c or (tags is not None and evaluate(c["condition"],tags,state,context or {})))]
    def choose(self,node,choice,state,tags=None,context=None,*,can_write=None):
        for c in self.available(node,state,tags,context):
            if c["id"]==choice:
                working = run_event(state,c["actions"])
                if "script" in c:
                    working = run_script(c["script"],working,can_write=can_write,tags=tags,context=context)
                for branch in c.get("branches",[]):
                    if tags is None: raise ValueError("branch requires host tag store")
                    if evaluate(branch["condition"],tags,working,context or {}):
                        return branch["next"],working
                return c["next"],working
        raise ValueError("unavailable choice")
