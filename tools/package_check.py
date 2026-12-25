"""Inspect untrusted ZIP packages without extracting or executing them."""
import hashlib
import re
import stat
import zipfile
from pathlib import Path
ALLOWED={".json",".png",".jpg",".jpeg",".webp",".ogg",".wav",".txt"}
def inspect_package(path, expected_sha256, max_total=256*1024*1024):
    if not re.fullmatch("[a-f0-9]{64}",expected_sha256): raise ValueError("invalid digest")
    with open(path,"rb") as stream:
        if Path(path).stat().st_size>max_total: raise ValueError("archive size")
        digest=hashlib.sha256()
        while chunk:=stream.read(65536): digest.update(chunk)
        if digest.hexdigest()!=expected_sha256: raise ValueError("digest mismatch")
        stream.seek(0)
        with zipfile.ZipFile(stream) as z:
            entries=z.infolist()
            if len(entries)>4096: raise ValueError("entry budget")
            names=set(); total=0
            for info in entries:
                name=info.filename
                parts=name.rstrip("/").split("/")
                if len(name)>240 or any(not re.fullmatch("[A-Za-z0-9_.-]+",p) or p in (".","..") or p.endswith(".") or p.split(".")[0].upper() in {"CON","PRN","AUX","NUL",*("COM"+str(i) for i in range(1,10)),*("LPT"+str(i) for i in range(1,10))} for p in parts): raise ValueError("unsafe path")
                key=name.rstrip("/").lower()
                if key in names: raise ValueError("duplicate path")
                names.add(key)
                mode=stat.S_IFMT(info.external_attr>>16)
                if mode not in (0,stat.S_IFREG,stat.S_IFDIR): raise ValueError("special file")
                if info.flag_bits&1: raise ValueError("encrypted entry")
                if info.compress_type not in (zipfile.ZIP_STORED,zipfile.ZIP_DEFLATED): raise ValueError("compression")
                if info.is_dir(): continue
                if Path(name).suffix.lower() not in ALLOWED: raise ValueError("unsupported file")
                total+=info.file_size
                if total>max_total or info.file_size>64*1024*1024 or info.file_size>max(1,info.compress_size)*200: raise ValueError("expansion budget")
            if "manifest.json" not in names: raise ValueError("missing manifest")
            return {"entries":len(entries),"declared_bytes":total,"sha256":expected_sha256}
