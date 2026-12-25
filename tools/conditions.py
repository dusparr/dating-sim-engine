"""Shared bounded condition evaluator; context supplied by trusted host."""
from tools.tags import identifier,tag_name
from tools.mechanics import integer
import re
BIND=re.compile(r"\$[a-z][a-z0-9_]{0,63}")
def validate_condition(node):
    count=0
    def walk(n,depth):
        nonlocal count
        count+=1
        if count>256 or depth>12 or not isinstance(n,dict):raise ValueError("condition budget")
        op=n.get("op")
        if op in ("all","any"):
            if set(n)!={"op","conditions"} or not isinstance(n["conditions"],list) or not 1<=len(n["conditions"])<=32:raise ValueError("group")
            for c in n["conditions"]:walk(c,depth+1)
        elif op=="tags":
            if not {"op","entity"}<=set(n) or not set(n)<={"op","entity","all_tags","any_tags","exclude_tags"}:raise ValueError("tag fields")
            ref=n["entity"]
            if not isinstance(ref,str):raise ValueError("entity")
            if not BIND.fullmatch(ref):identifier(ref)
            if not any(n.get(k) for k in ("all_tags","any_tags","exclude_tags")):raise ValueError("empty predicate")
            for k in ("all_tags","any_tags","exclude_tags"):
                group=n.get(k,[])
                if not isinstance(group,list) or len(group)>64:raise ValueError("tag group")
                for t in group:tag_name(t)
        elif op=="state_ge":
            if set(n)!={"op","key","value"}:raise ValueError("state fields")
            identifier(n["key"]);integer(n["value"])
        else:raise ValueError("condition opcode")
    walk(node,0)
def evaluate(node,tags,state,context):
    validate_condition(node)
    def test(n):
        op=n["op"]
        if op=="all":return all(test(c) for c in n["conditions"])
        if op=="any":return any(test(c) for c in n["conditions"])
        if op=="state_ge":return integer(state.get(n["key"],0))>=n["value"]
        ref=n["entity"]
        entity=context.get(ref[1:]) if ref.startswith("$") else ref
        if entity is None:return False
        identifier(entity)
        return tags.matches(entity,**{k:n[k] for k in ("all_tags","any_tags","exclude_tags") if k in n})
    return test(node)
