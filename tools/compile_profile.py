"""Local profile container builder; not semantic compilation or activation."""
import argparse,hashlib,json,os,re
from pathlib import Path
from tools.pack import Pack,pack,MAX_DATA,MAX_FILES
from tools.plan import validate
COMPILER="container-v1"
def compile_profile(lockfile,cache,output):
    raw=Path(lockfile).read_bytes()
    if len(raw)>1024*1024: raise ValueError("lockfile budget")
    lock=json.loads(raw)
    if set(lock)!={"schema_version","packages"} or lock["schema_version"]!=1: raise ValueError("lockfile")
    packages=lock["packages"]
    if not isinstance(packages,list) or len(packages)>128: raise ValueError("package count")
    entries={};ids=set();total=0
    for p in packages:
        if set(p)!={"id","version","sha256"} or not re.fullmatch("[a-z0-9][a-z0-9_.-]{0,127}",p["id"]) or not re.fullmatch("[a-f0-9]{64}",p["sha256"]) or p["id"] in ids: raise ValueError("identity")
        ids.add(p["id"])
        path=Path(cache)/(p["sha256"]+".dsmod")
        # Private immutable cache required.
        h=hashlib.sha256()
        with path.open("rb") as f:
            while chunk:=f.read(65536): h.update(chunk)
        if h.hexdigest()!=p["sha256"]: raise ValueError("source digest")
        with Pack(path) as source:
            if source.kind!="mod": raise ValueError("source kind")
            manifest=json.loads(source.read("manifest.json"))
            validate(manifest)
            if manifest["id"]!=p["id"] or manifest["version"]!=p["version"]: raise ValueError("manifest identity")
            for name,r in source.entries.items():
                total+=r[1]
                if total>MAX_DATA or len(entries)>=MAX_FILES-1: raise ValueError("compile budget")
                entries["mods/"+p["id"]+"/"+name]=source.read(name)
    entries["profile.json"]=json.dumps({"compiler":COMPILER,"lock":lock},sort_keys=True,separators=(",",":")).encode()
    pack(entries,output,"profile")
def pack_directory(directory,output):
    root=Path(directory);entries={};total=0
    for base,dirs,files in os.walk(root,followlinks=False):
        if any((Path(base)/d).is_symlink() for d in dirs): raise ValueError("symlink")
        for name in files:
            p=Path(base)/name
            if p.is_symlink() or not p.is_file(): raise ValueError("special file")
            if len(entries)>=MAX_FILES: raise ValueError("file count")
            with p.open("rb") as f: data=f.read(MAX_DATA-total+1)
            total+=len(data)
            if total>MAX_DATA: raise ValueError("input budget")
            entries[p.relative_to(root).as_posix()]=data
    validate(json.loads(entries["manifest.json"]))
    pack(entries,output,"mod")
if __name__=="__main__":
    parser=argparse.ArgumentParser()
    sub=parser.add_subparsers(dest="command",required=True)
    p=sub.add_parser("pack");p.add_argument("directory");p.add_argument("output")
    p=sub.add_parser("compile");p.add_argument("lockfile");p.add_argument("cache");p.add_argument("output")
    a=parser.parse_args()
    if a.command=="pack": pack_directory(a.directory,a.output)
    else: compile_profile(a.lockfile,a.cache,a.output)
