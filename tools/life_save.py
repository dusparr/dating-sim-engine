"""Versioned deterministic save journal. No pickle or executable deserialization."""
import json,os,tempfile
from pathlib import Path
from tools.world_loader import unique
MAX_SAVE=1024*1024
def save(game,path):
    raw=json.dumps({"schema":2,"fingerprint":game.fingerprint,"start":game.start_id,"seed":game.seed,"journal":game.journal,"vault_initial":game.vault_initial},sort_keys=True,separators=(",",":")).encode()
    if len(raw)>MAX_SAVE:raise ValueError("save budget")
    p=Path(path);p.parent.mkdir(parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(dir=p.parent)
    try:
        with os.fdopen(fd,"wb") as f:f.write(raw);f.flush();os.fsync(f.fileno())
        os.replace(tmp,p)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
def restore(path,factory,*,allow_vault=False):
    with open(path,"rb") as f:raw=f.read(MAX_SAVE+1)
    if len(raw)>MAX_SAVE:raise ValueError("save budget")
    data=json.loads(raw,object_pairs_hook=unique)
    if not isinstance(data,dict) or set(data)!={"schema","fingerprint","start","seed","journal","vault_initial"} or type(data["schema"]) is not int or data["schema"]!=2:raise ValueError("save schema")
    if data["vault_initial"] is not None and allow_vault is not True:
        raise ValueError("save requires player authorization of a mod data folder")
    game=factory(data["start"],data["seed"])
    if game.fingerprint!=data["fingerprint"]:raise ValueError("save profile changed")
    if data["vault_initial"] is not None:game.enable_vault(data["vault_initial"])
    journal=data["journal"]
    if not isinstance(journal,list) or len(journal)>game.MAX_COMMANDS:raise ValueError("save journal")
    for record in journal:
        if not isinstance(record,dict) or set(record)!={"op","args"} or not isinstance(record["args"],dict):raise ValueError("save command")
        game.command(record["op"],**record["args"])
    return game
