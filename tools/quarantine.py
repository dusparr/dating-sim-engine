"""Local-only quarantine prototype. Never activates packages."""
import hashlib
import json
import os
import shutil
import tempfile
import zipfile
from pathlib import Path
from tools.package_check import inspect_package
from tools.plan import validate

def quarantine(source, digest, cache, max_total=256*1024*1024):
    cache=Path(cache)
    cache.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        archive=Path(tmp)/"package.zip"
        count=0
        with open(source,"rb") as src, archive.open("xb") as dst:
            while chunk:=src.read(65536):
                count+=len(chunk)
                if count>max_total: raise ValueError("archive budget")
                dst.write(chunk)
        inspect_package(archive,digest,max_total)
        total=0
        with zipfile.ZipFile(archive) as z:
            entries={i.filename.rstrip("/").lower():i for i in z.infolist()}
            for name in entries:
                parts=name.split("/")
                for i in range(1,len(parts)):
                    parent=entries.get("/".join(parts[:i]))
                    if parent and not parent.is_dir(): raise ValueError("file/directory collision")
            manifest=entries.get("manifest.json")
            if manifest is None or manifest.is_dir() or manifest.file_size>1024*1024: raise ValueError("manifest")
            for info in entries.values():
                if info.is_dir(): continue
                size=0
                with z.open(info) as stream:
                    while chunk:=stream.read(65536):
                        size+=len(chunk);total+=len(chunk)
                        if size>64*1024*1024 or total>max_total or size>info.file_size: raise ValueError("actual expansion budget")
                if size!=info.file_size: raise ValueError("size mismatch")
            with z.open(manifest) as stream:
                raw=stream.read(1024*1024+1)
            if len(raw)>1024*1024: raise ValueError("manifest budget")
            m=validate(json.loads(raw))
        target=cache/(digest+".zip")
        # Atomic publication; no extraction or activation. Cache must be private to engine.
        os.replace(archive,target)
        return {"id":m["id"],"version":m["version"],"sha256":digest}
