"""Load bounded declarative content from a trusted, immutable extracted directory.
Not an archive extraction or filesystem sandbox."""
import json
import re
from pathlib import Path

def load_content(root, entry="content.json", max_files=4096, max_depth=32,
                 max_bytes=32*1024*1024, max_file_bytes=1024*1024):
    root=Path(root).resolve(strict=True)
    active=set()
    seen=set()
    records={}
    total=0
    def unique(pairs):
        result={}
        for k,v in pairs:
            if k in result: raise ValueError("duplicate JSON key")
            result[k]=v
        return result
    def reject_constant(value):
        raise ValueError("nonfinite JSON constant")
    def visit(name, depth):
        nonlocal total
        if depth>max_depth: raise ValueError("include depth")
        if not isinstance(name,str) or len(name)>240 or not name.endswith(".json") or any(
            not re.fullmatch(r"[A-Za-z0-9_.-]+",p) or p in (".","..") for p in name.split("/")):
            raise ValueError("invalid include path")
        path=root
        for part in name.split("/"):
            path=path/part
            if path.is_symlink(): raise ValueError("symlink")
        path=path.resolve(strict=True)
        if not path.is_relative_to(root): raise ValueError("outside root")
        if path in active: raise ValueError("include cycle")
        if path in seen: return
        if len(seen)+len(active)>=max_files: raise ValueError("file budget")
        active.add(path)
        with path.open("rb") as f:
            raw=f.read(min(max_file_bytes,max_bytes-total)+1)
        total+=len(raw)
        if len(raw)>max_file_bytes or total>max_bytes: raise ValueError("byte budget")
        doc=json.loads(raw,object_pairs_hook=unique,parse_constant=reject_constant)
        if not isinstance(doc,dict) or type(doc.get("schema_version")) is not int or doc["schema_version"]!=1:
            raise ValueError("schema version")
        if set(doc)-{"schema_version","includes","type","data"}: raise ValueError("unknown field")
        if "type" in doc or "data" in doc:
            kind=doc.get("type")
            data=doc.get("data")
            if kind not in ("character","main_location","location","conversation","date") or not isinstance(data,dict):
                raise ValueError("invalid record")
            ident=data.get("id")
            if not isinstance(ident,str) or not re.fullmatch(r"[a-z][a-z0-9_.-]{0,127}",ident):
                raise ValueError("invalid id")
            key=(kind,ident)
            if key in records: raise ValueError("duplicate record")
            records[key]=data
        includes=doc.get("includes",[])
        if not isinstance(includes,list) or len(includes)>max_files: raise ValueError("invalid includes")
        for child in includes: visit(child,depth+1)
        active.remove(path)
        seen.add(path)
    visit(entry,0)
    return records
