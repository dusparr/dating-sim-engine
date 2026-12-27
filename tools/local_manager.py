"""Trusted local installation and activation of data-only DSPACK01 mods.
No extraction, code execution, network calls or mod-supplied filesystem paths.
"""
import hashlib,json,os,tempfile,re
from pathlib import Path
from tools.pack import Pack,MAX_DATA,MAX_INDEX,HEADER
from tools.plan import validate,ID
from tools.resolve import resolve,version
from tools.compile_profile import compile_profile,pack_directory,COMPILER
from tools.world_loader import load_pack,unique
from tools.life_data import GROUPS,asset_path
from tools.life import Game
from tools.profiles import write_profile

def hash_file(path):
    h=hashlib.sha256();size=0
    with open(path,"rb") as f:
        while chunk:=f.read(65536):
            size+=len(chunk)
            if size>MAX_DATA+MAX_INDEX+HEADER.size:raise ValueError("package size")
            h.update(chunk)
    return h.hexdigest()
def manifest(p,prefix=""):
    key=prefix+"manifest.json"
    if p.entries[key][1]>1024*1024:raise ValueError("manifest size")
    return validate(json.loads(p.read(key),object_pairs_hook=unique))
def atomic_json(path,obj):
    fd,tmp=tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd,"w",encoding="utf-8") as f:json.dump(obj,f,sort_keys=True);f.flush();os.fsync(f.fileno())
        os.replace(tmp,path)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
class Manager:
    def __init__(self,directory):
        self.root=Path(directory);self.cache=self.root/"packages";self.profiles=self.root/"compiled"
        self.cache.mkdir(parents=True,exist_ok=True);self.profiles.mkdir(parents=True,exist_ok=True)
    def install(self,path):
        # Copy through a bounded stream into private staging before inspection.
        fd,tmp=tempfile.mkstemp(dir=self.cache)
        try:
            h=hashlib.sha256();size=0
            with os.fdopen(fd,"wb") as out, open(path,"rb") as src:
                while chunk:=src.read(65536):
                    size+=len(chunk)
                    if size>MAX_DATA+MAX_INDEX+HEADER.size:raise ValueError("package budget")
                    h.update(chunk);out.write(chunk)
                out.flush();os.fsync(out.fileno())
            with Pack(tmp) as p:
                if p.kind!="mod":raise ValueError("not a mod")
                p.verify();m=manifest(p)
            digest=h.hexdigest();os.replace(tmp,self.cache/(digest+".dsmod"))
            return dict(id=m["id"],version=m["version"],sha256=digest)
        finally:
            if os.path.exists(tmp):os.unlink(tmp)
    def install_directory(self,path):
        with tempfile.TemporaryDirectory(dir=self.root) as d:
            out=Path(d)/"source.dsmod";pack_directory(path,out)
            return self.install(out)
    def installed(self):
        results=[]
        for p in sorted(self.cache.glob("*.dsmod")):
            if len(results)>=512:raise ValueError("installed mod budget")
            digest=hash_file(p)
            if p.stem!=digest:raise ValueError("cache digest")
            with Pack(p) as source:
                if source.kind!="mod":raise ValueError("cache kind")
                results.append((manifest(source),digest))
        return results
    def activate(self,roots,start,seed=0):
        items=self.installed();index={}
        for m,h in items:
            key=m["id"],m["version"]
            if key in index and index[key]!=h:raise ValueError("ambiguous package identity")
            index[key]=h
        selected=resolve([m for m,_ in items],roots)
        packages=[dict(id=k,version=m["version"],sha256=index[k,m["version"]]) for k,m in sorted(selected.items())]
        with tempfile.TemporaryDirectory(dir=self.root) as d:
            lock=write_profile(d,"candidate",packages)
            candidate=Path(d)/"profile.dspack";compile_profile(lock,self.cache,candidate)
            digest=hash_file(candidate)
            game=game_from_pack(candidate,start,seed)
            target=self.profiles/(digest+".dspack")
            os.replace(candidate,target)
            # Publish one pointer only after complete game construction succeeds.
            atomic_json(self.root/"active.json",{"sha256":digest,"start":start,"seed":seed})
        return game
    def active(self):
        with (self.root/"active.json").open("rb") as f:raw=f.read(65537)
        if len(raw)>65536:raise ValueError("active pointer size")
        obj=json.loads(raw,object_pairs_hook=unique)
        if set(obj)!={"sha256","start","seed"} or not re.fullmatch("[a-f0-9]{64}",obj["sha256"]):raise ValueError("active pointer")
        path=self.profiles/(obj["sha256"]+".dspack")
        if hash_file(path)!=obj["sha256"]:raise ValueError("active profile changed")
        return path,obj
    def load(self):
        p,obj=self.active();return game_from_pack(p,obj["start"],obj["seed"])

def game_from_pack(path,start,seed=0):
    definitions={};documents={}
    with Pack(path) as p:
        if p.kind!="profile":raise ValueError("not a profile")
        p.verify()
        if p.entries["profile.json"][1]>1024*1024:raise ValueError("profile size")
        data=json.loads(p.read("profile.json"),object_pairs_hook=unique)
        if not isinstance(data,dict) or set(data)!={"compiler","lock"} or data["compiler"]!=COMPILER:raise ValueError("profile format")
        lock=data["lock"]
        if not isinstance(lock,dict) or set(lock)!={"schema_version","packages"} or type(lock["schema_version"]) is not int or lock["schema_version"]!=1:raise ValueError("profile lock")
        locked=lock["packages"];seen=set();manifests=[]
        if not isinstance(locked,list) or len(locked)>128:raise ValueError("profile budget")
        for item in locked:
            if not isinstance(item,dict) or set(item)!={"id","version","sha256"} or not isinstance(item["id"],str) or not ID.fullmatch(item["id"]) or not isinstance(item["sha256"],str) or not re.fullmatch("[a-f0-9]{64}",item["sha256"]):raise ValueError("profile entry")
            version(item["version"])
            mod=item["id"]
            if mod in seen:raise ValueError("duplicate profile mod")
            seen.add(mod);prefix="mods/"+mod+"/"
            m=manifest(p,prefix)
            if (m["id"],m["version"])!=(mod,item["version"]):raise ValueError("profile identity")
            manifests.append(m)
            definitions[mod]=load_pack(path,prefix=prefix) if prefix+"world.json" in p.entries else {"locations":[],"characters":[],"rules":[]}
            documents[mod]=load_pack(path,entry="life.json",prefix=prefix,groups=GROUPS) if prefix+"life.json" in p.entries else {k:[] for k in GROUPS}
            for presentation in documents[mod]["presentation"]:
                for name in [presentation[k] for k in ("portrait","background") if k in presentation]+list(presentation.get("expressions",{}).values()):
                    asset_path(name)
                    if prefix+name not in p.entries:raise ValueError("missing presentation image")
                if "ambience" in presentation:
                    name=asset_path(presentation["ambience"],".wav")
                    if prefix+name not in p.entries:raise ValueError("missing presentation audio")
        resolved=resolve(manifests,{m["id"]:m["version"] for m in manifests})
        if set(resolved)!=seen:raise ValueError("profile dependencies")
    # All loaded mods share validated game-state permissions. External storage is disabled until authorized by the host.
    return Game(definitions,documents,start,seed=seed,profile_identity=hash_file(path),
        dependencies={m["id"]:[d["id"] for d in m["dependencies"]] for m in manifests})
