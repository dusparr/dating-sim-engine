"""Bounded development dependency solver for stable numeric versions."""
import re
class ResolutionError(ValueError): pass
def version(s):
    if not isinstance(s,str) or len(s)>64 or not re.fullmatch(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)",s):
        raise ResolutionError("invalid version")
    return tuple(map(int,s.split(".")))
def matches(v, constraint):
    v=version(v)
    if constraint=="*": return True
    if not constraint or len(constraint)>128: raise ResolutionError("invalid constraint")
    for term in constraint.split():
        m=re.fullmatch(r"(>=|<=|>|<|=)?(.+)",term)
        op=m[1] or "="
        rhs=version(m[2])
        if not {"=":v==rhs,">=":v>=rhs,"<=":v<=rhs,">":v>rhs,"<":v<rhs}[op]: return False
    return True
def resolve(manifests, roots, engine="0.1.0", budget=10000):
    index={}
    for m in manifests:
        key=m["id"]
        versions=index.setdefault(key,{})
        v=version(m["version"])
        if v in versions and versions[v]!=m: raise ResolutionError("ambiguous version: "+key)
        versions[v]=m
    attempts=0
    def search(chosen, required):
        nonlocal attempts
        attempts+=1
        if attempts>budget or len(chosen)>128: raise ResolutionError("resolution budget exceeded")
        for key, constraints in required.items():
            if key in chosen and not all(matches(chosen[key]["version"],c) for c in constraints): return None
        missing=sorted(set(required)-set(chosen))
        if not missing: return chosen
        key=missing[0]
        for _,m in sorted(index.get(key,{}).items(),reverse=True):
            if not matches(engine,m["engine"]) or not all(matches(m["version"],c) for c in required[key]): continue
            if key in m["conflicts"] or any(other in m["conflicts"] or key in n["conflicts"] for other,n in chosen.items()): continue
            req={k:list(v) for k,v in required.items()}
            for dep in m["dependencies"]: req.setdefault(dep["id"],[]).append(dep["constraint"])
            result=search({**chosen,key:m},req)
            if result is not None: return result
        return None
    result=search({}, {k:[v] for k,v in roots.items()})
    if result is None: raise ResolutionError("no compatible configuration")
    return result
