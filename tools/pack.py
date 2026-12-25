"""Version 1 indexed data container. No executable payloads or extraction."""
import hashlib,json,struct,os,tempfile,re
from pathlib import Path
MAGIC=b"DSPACK01"
HEADER=struct.Struct("<8sQ")
MAX_INDEX=8*1024*1024
MAX_DATA=512*1024*1024
MAX_FILES=20000
NAME=re.compile(r"[a-zA-Z0-9_.-]+(?:/[a-zA-Z0-9_.-]+)*")
SUFFIX={".json",".png",".jpg",".jpeg",".webp",".ogg",".wav",".txt"}
def valid_name(name):
    return isinstance(name,str) and len(name)<=512 and NAME.fullmatch(name) and all(p not in (".","..") for p in name.split("/")) and Path(name).suffix.lower() in SUFFIX
def digest(data): return hashlib.sha256(data).hexdigest()
def pack(entries,target,kind="profile"):
    if kind not in ("mod","profile") or len(entries)>MAX_FILES: raise ValueError("pack limits")
    records={};blobs={};total=0;names=set()
    for name,data in sorted(entries.items()):
        if not valid_name(name) or name.lower() in names or not isinstance(data,bytes): raise ValueError("entry")
        names.add(name.lower())
        h=digest(data)
        if h not in blobs:
            if total+len(data)>MAX_DATA: raise ValueError("data budget")
            blobs[h]=(total,data);total+=len(data)
        records[name]=[blobs[h][0],len(data),h]
    index=json.dumps({"kind":kind,"entries":records},sort_keys=True,separators=(",",":")).encode()
    if len(index)>MAX_INDEX: raise ValueError("index budget")
    target=Path(target);target.parent.mkdir(parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(dir=target.parent)
    try:
        with os.fdopen(fd,"wb") as f:
            f.write(HEADER.pack(MAGIC,len(index)));f.write(index)
            for offset,data in blobs.values(): f.write(data)
            f.flush();os.fsync(f.fileno())
        with Pack(tmp) as p: p.verify()
        os.replace(tmp,target)
    finally:
        if os.path.exists(tmp): os.unlink(tmp)
class Pack:
    def __init__(self,path):
        self.f=open(path,"rb")
        try:
            raw=self.f.read(HEADER.size)
            if len(raw)!=HEADER.size: raise ValueError("header")
            magic,n=HEADER.unpack(raw)
            if magic!=MAGIC or n>MAX_INDEX: raise ValueError("format")
            def unique(pairs):
                result={}
                for k,v in pairs:
                    if k in result: raise ValueError("duplicate key")
                    result[k]=v
                return result
            index=json.loads(self.f.read(n),object_pairs_hook=unique)
            self.base=HEADER.size+n
            size=os.fstat(self.f.fileno()).st_size-self.base
            if not 0<=size<=MAX_DATA or set(index)!={"kind","entries"} or index["kind"] not in ("mod","profile"): raise ValueError("index")
            self.entries=index["entries"];self.kind=index["kind"]
            if not isinstance(self.entries,dict) or len(self.entries)>MAX_FILES: raise ValueError("entries")
            names=set()
            for name,r in self.entries.items():
                if not valid_name(name) or name.lower() in names or not isinstance(r,list) or len(r)!=3: raise ValueError("entry")
                names.add(name.lower());o,l,h=r
                if type(o) is not int or type(l) is not int or min(o,l)<0 or o+l>size or not isinstance(h,str) or not re.fullmatch("[0-9a-f]{64}",h): raise ValueError("bounds")
        except BaseException:
            self.f.close();raise
    def read(self,name):
        o,l,h=self.entries[name];self.f.seek(self.base+o);data=self.f.read(l)
        if len(data)!=l or digest(data)!=h: raise ValueError("integrity")
        return data
    def verify(self):
        seen=set();total=0
        for name,r in self.entries.items():
            key=tuple(r)
            if key not in seen:
                total+=r[1]
                if total>MAX_DATA: raise ValueError("verification budget")
                self.read(name);seen.add(key)
    def __enter__(self): return self
    def __exit__(self,*args): self.f.close()
