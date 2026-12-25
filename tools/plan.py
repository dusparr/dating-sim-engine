"""Read-only installation planning prototype; never downloads executable packages."""
import argparse
import hashlib
import json
import sqlite3
from tools.discover import get, REPO, PATH
from tools.resolve import resolve, version, matches, ResolutionError
import re
from collections import deque

ID = re.compile(r"[a-z0-9]+(?:[.-][a-z0-9]+)+")
def valid_path(p):
    return isinstance(p,str) and len(p)<=240 and PATH.fullmatch(p) and all(x not in (".","..") for x in p.split("/"))
def valid_repo(p):
    return isinstance(p,str) and len(p)<=200 and REPO.fullmatch(p) and all(x not in (".","..") for x in p.split("/"))
def validate(m):
    if not isinstance(m,dict) or set(m)!={"id","version","engine","dependencies","conflicts","provides"}: raise ValueError("manifest fields")
    def ident(x): return isinstance(x,str) and len(x)<=128 and ID.fullmatch(x)
    if not ident(m["id"]): raise ValueError("mod id")
    version(m["version"])
    def constraint(c):
        if not isinstance(c,str) or not c.strip() or len(c)>128: raise ValueError("constraint")
        if c=="*": return
        for term in c.split():
            matches("0.0.0",term)
    constraint(m["engine"])
    for k in ("dependencies","conflicts","provides"):
        if not isinstance(m[k],list) or len(m[k])>128: raise ValueError(k)
    for d in m["dependencies"]:
        if not isinstance(d,dict) or set(d)!={"id","constraint"} or not ident(d["id"]): raise ValueError("dependency")
        constraint(d["constraint"])
    if not all(ident(x) for x in m["conflicts"]+m["provides"]): raise ValueError("invalid identifiers")
    return m
def index(root,db,fetch=get,budget=180):
    snapshots={}; visited=set(); manifests={}; edges=set(); calls=0
    def request(url):
        nonlocal calls
        calls+=1
        if calls>budget: raise ValueError("request budget")
        return fetch(url)
    def snapshot(repo):
        if not valid_repo(repo): raise ValueError("repository")
        alias=repo.lower()
        if alias not in snapshots:
            meta=request("https://api.github.com/repos/"+repo)
            name=meta["full_name"]
            if not valid_repo(name): raise ValueError("canonical repository")
            from urllib.parse import quote
            sha=request("https://api.github.com/repos/"+name+"/commits/"+quote(meta["default_branch"],safe=""))["sha"]
            if not re.fullmatch("[a-f0-9]{40}",sha): raise ValueError("commit")
            snapshots[alias]=snapshots.setdefault(name.lower(),(str(meta["id"]),name,sha))
        return snapshots[alias]
    def read(s,path):
        if not valid_path(path): raise ValueError("manifest path")
        return request("https://raw.githubusercontent.com/"+s[1]+"/"+s[2]+"/"+path)
    queue=deque([(root,"catalog.json",None,0)])
    while queue:
        repo,path,parent,depth=queue.popleft()
        if depth>16: raise ValueError("depth budget")
        s=snapshot(repo); key=(s[0],s[2],path)
        if parent: edges.add((parent,key))
        if key in visited: continue
        if len(visited)>=256: raise ValueError("catalog budget")
        visited.add(key)
        c=read(s,path)
        if c["schema_version"]!=1 or not isinstance(c["sources"],list) or not isinstance(c["mods"],list) or len(c["sources"])>256 or len(c["mods"])>1000: raise ValueError("catalog")
        for child in c["sources"]:
            if child["type"]!="catalog" or "ref" in child: raise ValueError("unsupported source")
            queue.append((child["repository"],child["path"],key,depth+1))
        for entry in c["mods"]:
            ms=snapshot(entry["repository"]); mp=entry["manifest"]
            mk=(ms[0],ms[2],mp)
            if mk not in manifests:
                m=validate(read(ms,mp))
                manifests[mk]=m
            if manifests[mk]["id"]!=entry["id"]: raise ValueError("advertised id mismatch")
    with db:
        db.execute("CREATE TABLE IF NOT EXISTS plan_manifests(repo_id TEXT,sha TEXT,path TEXT,mod_id TEXT,version TEXT,body TEXT,PRIMARY KEY(repo_id,sha,path))")
        db.execute("CREATE TABLE IF NOT EXISTS plan_edges(parent TEXT,child TEXT,PRIMARY KEY(parent,child))")
        db.execute("DELETE FROM plan_manifests")
        db.execute("DELETE FROM plan_edges")
        db.executemany("INSERT INTO plan_manifests VALUES (?,?,?,?,?,?)", [(*k,m["id"],m["version"],json.dumps(m,sort_keys=True)) for k,m in manifests.items()])
        db.executemany("INSERT INTO plan_edges VALUES (?,?)",[(json.dumps(a),json.dumps(b)) for a,b in edges])
    return len(visited)
def plan(db,roots):
    rows=db.execute("SELECT repo_id,sha,path,body FROM plan_manifests").fetchall()
    candidates={}
    for repo,sha,path,body in rows:
        m=json.loads(body); key=(m["id"],m["version"])
        if key in candidates and candidates[key][0]!=(repo,sha,path): raise ResolutionError("ambiguous origin")
        candidates[key]=((repo,sha,path),m)
    selected=resolve([v[1] for v in candidates.values()],roots)
    return [{"id":k,"version":m["version"],"source":candidates[(k,m["version"])][0]} for k,m in sorted(selected.items())]
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("repository"); p.add_argument("mods",nargs="+"); p.add_argument("--db",default="registry.sqlite")
    a=p.parse_args()
    with sqlite3.connect(a.db) as db:
        index(a.repository,db)
        print(json.dumps(plan(db,{k:"*" for k in a.mods}),indent=2))
