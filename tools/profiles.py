"""Atomic metadata-only profile storage. Not an activation mechanism."""
import json
import os
import re
import tempfile
from pathlib import Path
from tools.resolve import version
from tools.plan import ID
def write_profile(directory,name,packages):
    if not re.fullmatch("[a-z0-9_-]{1,64}",name): raise ValueError("profile name")
    if len(packages)>128: raise ValueError("profile budget")
    ids=set()
    for p in packages:
        if set(p)!={"id","version","sha256"} or not ID.fullmatch(p["id"]) or p["id"] in ids or not re.fullmatch("[a-f0-9]{64}",p["sha256"]): raise ValueError("package identity")
        version(p["version"]);ids.add(p["id"])
    directory=Path(directory);directory.mkdir(parents=True,exist_ok=True)
    target=directory/(name+".json")
    fd,tmp=tempfile.mkstemp(dir=directory)
    try:
        with os.fdopen(fd,"w",encoding="utf-8") as f:
            json.dump({"schema_version":1,"packages":sorted(packages,key=lambda p:p["id"])},f,indent=2)
            f.flush();os.fsync(f.fileno())
        os.replace(tmp,target)
    finally:
        if os.path.exists(tmp): os.unlink(tmp)
    return target
