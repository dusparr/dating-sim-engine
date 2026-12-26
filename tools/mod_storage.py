"""Player-selected, engine-managed data vault. Scripts receive no path or file handle."""
import json,os,stat,tempfile,secrets
from contextlib import contextmanager
from pathlib import Path
from tools.safe_script import key,data_value
from tools.world_loader import unique

FORMAT="dating-sim-vault-1"
FILENAME=".dating-sim-mod-data.json"
MAX_BYTES=256*1024
MAX_KEYS=256
MAX_VALUE_BYTES=16*1024

def stored_value(value):
    # JSON load provides lists; the VM represents flat lists as tuples.
    if type(value) is list:value=tuple(value)
    v=data_value(value)
    if len(json.dumps(v,ensure_ascii=True,separators=(",",":")).encode())>MAX_VALUE_BYTES:
        raise ValueError("vault value budget")
    return v

def snapshot(data):
    if type(data) is not dict or len(data)>MAX_KEYS:raise ValueError("vault key budget")
    clean={key(k):stored_value(v) for k,v in data.items()}
    if len(_encode(clean))>MAX_BYTES:raise ValueError("vault byte budget")
    return clean

def _encode(data):
    return json.dumps({"format":FORMAT,"data":data},sort_keys=True,ensure_ascii=True,separators=(",",":")).encode()

def same_snapshot(a,b):
    return _encode(snapshot(a))==_encode(snapshot(b))

class DataVault:
    """Called only by trusted player-facing UI/host, never by the script VM."""
    def __init__(self,folder):
        self.folder=Path(folder).resolve(strict=True)
        info=self.folder.stat()
        if not stat.S_ISDIR(info.st_mode):raise ValueError("mod data folder must be a directory")
        self.identity=(info.st_dev,info.st_ino)

    def _check_folder(self,info):
        if not stat.S_ISDIR(info.st_mode) or (info.st_dev,info.st_ino)!=self.identity:
            raise ValueError("authorized folder was replaced; authorize it again")

    @contextmanager
    def _directory(self):
        # Directory-relative I/O pins the chosen directory on platforms that support it.
        # Fallback has identity checks, but is not an independently hardened platform sandbox.
        if os.open in os.supports_dir_fd and os.rename in os.supports_dir_fd and hasattr(os,"O_DIRECTORY"):
            fd=os.open(self.folder,os.O_RDONLY|os.O_DIRECTORY|getattr(os,"O_NOFOLLOW",0))
            try:
                self._check_folder(os.fstat(fd))
                yield fd
            finally:os.close(fd)
        else:
            self._check_folder(self.folder.lstat())
            yield None

    def _open(self,name,flags,dirfd,mode=0o600):
        if dirfd is not None:return os.open(name,flags,mode,dir_fd=dirfd)
        self._check_folder(self.folder.lstat())
        return os.open(self.folder/name,flags,mode)

    def _read(self,dirfd):
        path=self.folder/FILENAME
        if dirfd is None and path.is_symlink():raise ValueError("symlink vault denied")
        flags=os.O_RDONLY|getattr(os,"O_NOFOLLOW",0)|getattr(os,"O_NONBLOCK",0)|getattr(os,"O_BINARY",0)
        try:fd=self._open(FILENAME,flags,dirfd)
        except FileNotFoundError:return {}
        try:
            info=os.fstat(fd)
            if not stat.S_ISREG(info.st_mode) or info.st_nlink!=1 or info.st_size>MAX_BYTES:
                raise ValueError("vault file type or size")
            with os.fdopen(fd,"rb",closefd=False) as f:raw=f.read(MAX_BYTES+1)
        finally:os.close(fd)
        if len(raw)>MAX_BYTES:raise ValueError("vault byte budget")
        d=json.loads(raw,object_pairs_hook=unique)
        if type(d) is not dict or set(d)!={"format","data"} or d["format"]!=FORMAT:raise ValueError("unrecognized vault file")
        return snapshot(d["data"])

    def read(self):
        with self._directory() as fd:return self._read(fd)

    def write(self,data,*,expected):
        # Refuse stale snapshots; not a cross-process locking protocol.
        clean=snapshot(data);raw=_encode(clean)
        with self._directory() as dirfd:
            if not same_snapshot(self._read(dirfd),expected):raise ValueError("vault changed on disk; start a fresh session")
            if dirfd is not None:
                tmp=".dating-sim-vault-"+secrets.token_hex(16)
                fd=self._open(tmp,os.O_WRONLY|os.O_CREAT|os.O_EXCL,dirfd)
                try:
                    with os.fdopen(fd,"wb") as f:f.write(raw);f.flush();os.fsync(f.fileno())
                    os.replace(tmp,FILENAME,src_dir_fd=dirfd,dst_dir_fd=dirfd)
                finally:
                    try:os.unlink(tmp,dir_fd=dirfd)
                    except FileNotFoundError:pass
            else:
                fd,tmp=tempfile.mkstemp(prefix=".dating-sim-vault-",dir=self.folder)
                try:
                    with os.fdopen(fd,"wb") as f:f.write(raw);f.flush();os.fsync(f.fileno())
                    self._check_folder(self.folder.lstat())
                    os.replace(tmp,self.folder/FILENAME)
                finally:
                    if os.path.exists(tmp):os.unlink(tmp)
        return clean
