"""Explicit game capability adapter; never returns Game or Python objects to scripts."""
from hashlib import sha256
from tools.life_data import value,number
from tools.safe_script import ScriptError,invoke_export,scalar_int,atom,MAX_LIST
from tools.tags import identifier,tag_name
from tools.mod_storage import snapshot,stored_value
from tools.safe_script import key

class LifeAPI:
    def __init__(self, game, owner, session):
        self.g=game
        self.owner=owner
        self.s=session
        self.changed={}

    def capabilities(self):
        return {name:getattr(self,name) for name in (
            "get_stat","set_stat","add_stat","get_relation","set_relation","add_relation",
            "item_count","add_item","transfer_item","inventory","characters_at",
            "find_characters","location_of","game_tick","call_export","random_int",
            "game_get","game_set","game_finish","vault_enabled","vault_read","vault_write","vault_delete")}

    def character(self,c,write=False):
        identifier(c)
        if c not in self.g.world.characters:raise ScriptError("unknown character")
        if write and not self.g.world.shared_writes and c not in (self.g.player,self.s["partner"]):raise ScriptError("character write denied")
        return c

    def spec(self,kind,d,write=False):
        identifier(d)
        if d not in self.g.data[kind]:raise ScriptError("unknown definition")
        if write and not self.g.world.shared_writes and self.g.owners[d]!=self.owner:raise ScriptError("definition write denied")
        return self.g.data[kind][d]

    def get_stat(self,m,c,d):
        self.spec("stats",d);return self.g.stat(self.character(c),d)

    def set_stat(self,m,c,d,v):
        spec=self.spec("stats",d,True);self.character(c,True)
        v=value(spec,v)
        if (c,d) not in self.g.values and len(self.g.values)>=20000:raise ScriptError("stat storage")
        self.g.values[c,d]=v
        return v

    def add_stat(self,m,c,d,delta):
        if self.spec("stats",d,True)["type"]!="int":raise ScriptError("expected integer stat")
        return self.set_stat(m,c,d,self.get_stat(m,c,d)+scalar_int(delta))

    def get_relation(self,m,a,b,d):
        self.character(a);self.character(b);self.spec("relationships",d)
        if a==b:raise ScriptError("self relationship")
        return self.g.relation(a,b,d)

    def set_relation(self,m,a,b,d,v):
        self.character(a,True);self.character(b,True);spec=self.spec("relationships",d,True)
        if a==b:raise ScriptError("self relationship")
        v=max(spec["min"],min(spec["max"],scalar_int(v)))
        if (a,b,d) not in self.g.relations and len(self.g.relations)>=20000:raise ScriptError("relation storage")
        old=self.g.relation(a,b,d)
        self.g.relations[a,b,d]=v
        entity=self.g._relation_tags(a,b,d)
        if old!=v:
            if (a,b,d) not in self.changed and len(self.changed)>=32:raise ScriptError("relationship event budget")
            self.changed[a,b,d]=(entity, self.changed.get((a,b,d),(entity,old))[1])
        return v

    def add_relation(self,m,a,b,d,delta):
        v=self.get_relation(m,a,b,d)+scalar_int(delta)
        spec=self.spec("relationships",d,True)
        return self.set_relation(m,a,b,d,max(spec["min"],min(spec["max"],v)))

    def item_count(self,m,c,d):
        self.character(c);self.spec("items",d)
        return self.g.item_count(c,d)

    def add_item(self,m,c,d,delta):
        self.character(c,True);self.spec("items",d,True)
        return self.g._set_item(c,d,self.g.item_count(c,d)+scalar_int(delta))

    def transfer_item(self,m,source,target,d,count):
        self.character(source,True);self.character(target,True);self.spec("items",d,True)
        if source==target:raise ScriptError("self transfer")
        count=number(count,1,10**9)
        self.g._set_item(source,d,self.g.item_count(source,d)-count)
        return self.g._set_item(target,d,self.g.item_count(target,d)+count)

    def inventory(self,m,c):
        self.character(c)
        # Scan only this character's bounded item definitions, not entire inventory storage.
        m.fuel.spend(len(self.g.data["items"]))
        result={d:self.g.item_count(c,d) for d in sorted(self.g.data["items"]) if self.g.item_count(c,d)}
        if len(result)>MAX_LIST:raise ScriptError("inventory query result budget")
        return result

    def _query(self,m,location,tag,offset):
        tag_name(tag);offset=number(offset,0,512)
        m.fuel.spend(len(self.g.world.characters))
        result=sorted(c for c in self.g.world.characters if (location is None or self.g.world.positions.get(c)==location)
            and self.g.world.tags.matches(c,all_tags=[tag]))
        return tuple(result[offset:offset+MAX_LIST])

    def characters_at(self,m,location,tag,offset=0):
        identifier(location)
        if location not in self.g.world.locations:raise ScriptError("unknown location")
        return self._query(m,location,tag,offset)

    def find_characters(self,m,tag,offset=0):
        return self._query(m,None,tag,offset)

    def location_of(self,m,c):
        return self.g.world.positions.get(self.character(c)) or ""

    def game_tick(self,m):
        return scalar_int(self.g.tick)

    def call_export(self,m,export,*args):
        self.spec("exports",export)
        callee=self.g.owners[export]
        if callee!=self.owner and callee not in self.g.dependencies.get(self.owner,()):
            raise ScriptError("export dependency denied")
        return invoke_export(self.g.export_programs[export],args,m.fuel,m.depth)

    def random_int(self,m,lo,hi):
        lo=scalar_int(lo);hi=scalar_int(hi)
        if lo>hi:raise ScriptError("random bounds")
        n=self.s.get("draws",0)
        if n>=4096:raise ScriptError("session random budget")
        self.s["draws"]=n+1
        # Stable across processes, no global RNG, network, wall clock or system entropy.
        raw=f"{self.g.seed}|{self.s['id']}|{n}".encode()
        return lo+int.from_bytes(sha256(raw).digest(),"big")%(hi-lo+1)

    def _mini(self):
        if "mini" not in self.s:raise ScriptError("not a minigame")
        return self.s["mini"]

    def game_get(self,m,k):
        if type(k) is not str or k not in self._mini()["vars"]:raise ScriptError("unknown minigame variable")
        return self._mini()["vars"][k]

    def game_set(self,m,k,v):
        old=self.game_get(m,k)
        if type(old) is not type(v):raise ScriptError("minigame variable type")
        self._mini()["vars"][k]=atom(v)
        return v

    def game_finish(self,m,result):
        if type(result) is not str or not 1<=len(result)<=64:raise ScriptError("minigame result")
        mini=self._mini()
        if mini["result"] is not None:raise ScriptError("minigame already finished")
        mini["result"]=result
        return result

    def vault_enabled(self,m):
        return self.g.vault_data is not None

    def _vault(self):
        if self.g.vault_data is None:raise ScriptError("player has not authorized a mod data folder")
        return self.g.vault_data

    def vault_read(self,m,k,default=False):
        k=key(k);data=self._vault()
        return stored_value(data[k]) if k in data else stored_value(default)

    def vault_write(self,m,k,v):
        data=self._vault();k=key(k)
        candidate=dict(data)
        candidate[k]=stored_value(v)
        # Serialization work and total storage are bounded independently of script loops.
        m.fuel.spend(32+len(candidate))
        self.g.vault_data=snapshot(candidate)
        return stored_value(v)

    def vault_delete(self,m,k):
        data=self._vault();k=key(k)
        return data.pop(k,None) is not None

    def flush(self):
        for (a,b,d),(entity,old) in sorted(self.changed.items()):
            if self.g.relation(a,b,d)!=old:
                self.g.last_trace+=self.g.world.dispatch("relationship.changed",
                    dict(self.g._bindings(self.s["partner"]),activity=self.s["id"],actor=a,target=b,entity=entity,dimension=d))
