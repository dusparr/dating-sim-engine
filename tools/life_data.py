"""Closed-schema records for the playable, data-only life prototype."""
from copy import deepcopy
from tools.tags import identifier,tag_name
from tools.schedule import validate_selector
from tools.dialogue import Dialogue
from tools.conditions import validate_condition
from tools.world_loader import safe_name
from tools.safe_script import validate_script,validate_export,atom,name

GROUPS=("stats","relationships","routes","activities","presentation","starts","dialogues","items","exports","minigames","quests","panels","relationship_seeds","encounters")
def fields(obj,keys,optional=()):
    if not isinstance(obj,dict) or not set(keys)<=set(obj) or not set(obj)<=set(keys)|set(optional):
        raise ValueError("record fields")
def number(x,lo,hi):
    if type(x) is not int or not lo<=x<=hi: raise ValueError("integer range")
    return x
def text(x,limit=512):
    if not isinstance(x,str) or not 1<=len(x)<=limit: raise ValueError("text")
    return x
def group(x,limit=128):
    if not isinstance(x,list) or len(x)>limit: raise ValueError("list budget")
    return x
def value(spec,x):
    t=spec["type"]
    if t=="int": return number(x,spec["min"],spec["max"])
    if t=="bool" and type(x) is bool:return x
    if t=="enum" and isinstance(x,str) and x in spec["values"]:return x
    if t=="string" and isinstance(x,str) and len(x)<=256:return x
    raise ValueError("stat value type")

def read_content(world,documents):
    if set(documents)-world.mod_ids: raise ValueError("unknown content owner")
    records={k:{} for k in GROUPS}
    owners={}
    for owner,doc in sorted(documents.items()):
        fields(doc,(),GROUPS)
        for kind in GROUPS:
            for row in group(doc.get(kind,[]),256):
                if not isinstance(row,dict):raise ValueError("record")
                rid=row.get("id");identifier(rid)
                if world._owner_of(rid)!=owner or rid in owners:raise ValueError("record namespace or duplicate")
                owners[rid]=owner;records[kind][rid]=deepcopy(row)
            if len(records[kind])>512:raise ValueError("profile records budget")
    stats=records["stats"];rels=records["relationships"]
    for spec in stats.values():
        fields(spec,("id","name","type","default"),("min","max","values"))
        text(spec["name"])
        if spec["type"]=="int":
            if set(spec)!={"id","name","type","default","min","max"}:raise ValueError("integer spec")
            number(spec["min"],-10**9,10**9);number(spec["max"],spec["min"],10**9)
        elif spec["type"]=="enum":
            if set(spec)!={"id","name","type","default","values"}:raise ValueError("enum spec")
            vals=group(spec["values"],64)
            if not vals or len(set(map(lambda s:text(s,64),vals)))!=len(vals):raise ValueError("enum values")
        elif spec["type"] in ("bool","string"):
            if set(spec)!={"id","name","type","default"}:raise ValueError("stat spec")
        else:raise ValueError("stat type")
        value(spec,spec["default"])
    for spec in rels.values():
        fields(spec,("id","name","min","max","default","tags"))
        text(spec["name"]);number(spec["min"],-10**9,10**9);number(spec["max"],spec["min"],10**9)
        number(spec["default"],spec["min"],spec["max"])
        for rule in group(spec["tags"],32):
            fields(rule,("min","tag"));number(rule["min"],spec["min"],spec["max"]);tag_name(rule["tag"])
    for item in records["items"].values():
        fields(item,("id","name","max_stack","tags"),("description",))
        text(item["name"]);number(item["max_stack"],1,10**9)
        for tag in group(item["tags"],64):tag_name(tag)
        if "description" in item:text(item["description"],4096)
    seeds=set()
    for row in records["relationship_seeds"].values():
        fields(row,("id","actor","target","dimension","value"))
        a,b,d=row["actor"],row["target"],row["dimension"]
        if a==b or a not in world.characters or b not in world.characters or d not in rels or (a,b,d) in seeds:raise ValueError("relationship seed references or duplicate")
        seeds.add((a,b,d));number(row["value"],rels[d]["min"],rels[d]["max"])
    if len(records["encounters"])>64:raise ValueError("encounter count budget")
    for row in records["encounters"].values():
        fields(row,("id","name","trigger","location","actor_tags","target_tags","cooldown","relationship_effects"),("condition","script"))
        text(row["name"]);validate_selector(row["location"])
        if row["trigger"] not in ("time","conversation"):raise ValueError("encounter trigger")
        for key in ("actor_tags","target_tags"):
            tags=group(row[key],64)
            if not tags:raise ValueError("encounter requires character tags")
            for tag in tags:tag_name(tag)
        number(row["cooldown"],1,10080)
        dims=set()
        for e in group(row["relationship_effects"],4):
            fields(e,("id","delta"));d=e["id"]
            if d not in rels or d in dims:raise ValueError("encounter dimension")
            dims.add(d);number(e["delta"],-10**9,10**9)
        if "condition" in row:validate_condition(row["condition"])
        if "script" in row:validate_script(row["script"])
    for kind in ("quests","panels"):
        if len(records[kind])>64:raise ValueError("journal/panel count budget")
        for row in records[kind].values():
            fields(row,("id","name","description","objectives") if kind=="quests" else ("id","name","rows"),("visible_if",) if kind=="quests" else ("visible_if","controls"))
            text(row["name"])
            if "visible_if" in row:validate_condition(row["visible_if"])
            if kind=="quests":
                text(row["description"],1024)
                objectives=group(row["objectives"],8)
                if not objectives:raise ValueError("empty quest")
                for obj in objectives:
                    fields(obj,("text","condition"));text(obj["text"]);validate_condition(obj["condition"])
            else:
                rows=group(row["rows"],12)
                controls=group(row.get("controls",[]),8)
                if not rows and not controls:raise ValueError("empty panel")
                ids=set()
                for c in controls:
                    k=c["kind"];extra={"button":(),"int":("min","max"),"select":("options",),"text":("max_length",)}
                    if k not in extra:raise ValueError("control kind")
                    fields(c,("id","label","kind","script")+extra[k],("enabled_if",))
                    identifier(c["id"]);text(c["label"])
                    if c["id"] in ids:raise ValueError("duplicate control")
                    ids.add(c["id"])
                    if k=="int":number(c["max"],number(c["min"],-10**9,10**9),10**9)
                    elif k=="select":
                        options=group(c["options"],16)
                        if not options or len(set(map(lambda v:text(v,128),options)))!=len(options):raise ValueError("control options")
                    elif k=="text":number(c["max_length"],1,256)
                    if "enabled_if" in c:validate_condition(c["enabled_if"])
                    validate_script(c["script"])
                for r in rows:
                    text(r["label"])
                    k=r["kind"]
                    if k=="text":fields(r,("label","kind","value"));text(r["value"],1024)
                    elif k=="state":
                        fields(r,("label","kind","key"))
                        if not world.can_write_state(r["key"],owners[row["id"]]):raise ValueError("unknown panel state namespace")
                    elif k in ("stat","item"):
                        fields(r,("label","kind","id"))
                        if r["id"] not in records["stats" if k=="stat" else "items"]:raise ValueError("unknown panel reference")
                    else:raise ValueError("panel row kind")
    for export in records["exports"].values():
        fields(export,("id","source"))
        validate_export(export["source"])
    for mini in records["minigames"].values():
        fields(mini,("id","name","prompt","rounds","variables","choices"))
        text(mini["name"]);text(mini["prompt"],4096);number(mini["rounds"],1,32)
        variables=mini["variables"]
        if not isinstance(variables,dict) or len(variables)>32:raise ValueError("minigame variables")
        for k,v in variables.items():name(k);atom(v)
        ids=set()
        for c in group(mini["choices"],16):
            fields(c,("id","text","script"))
            identifier(c["id"]);text(c["text"])
            if c["id"] in ids:raise ValueError("duplicate minigame choice")
            ids.add(c["id"]);validate_script(c["script"],life=True)
        if not ids:raise ValueError("minigame has no choices")
    for route in records["routes"].values():
        fields(route,("id","from","to","minutes"));number(route["minutes"],1,1440)
        a,b=route["from"],route["to"]
        if a not in world.locations or b not in world.locations or a==b or world.locations[a]["world"]!=world.locations[b]["world"]:raise ValueError("route")
    for d in records["dialogues"].values():
        fields(d,("id","start","nodes"))
        dialog=Dialogue(d["nodes"])
        if d["start"] not in dialog.nodes:raise ValueError("dialogue start")
        owner=owners[d["id"]]
        def own(acts):
            for a in acts:
                if a["op"] in ("set","add") and not world.can_write_state(a["key"],owner):raise ValueError("dialogue write owner")
                if a["op"]=="if_ge":own(a["then"]);own(a["else"])
        for node in d["nodes"]:
            for c in node["choices"]:own(c["actions"])
    for a in records["activities"].values():
        fields(a,("id","name","minutes","location","partner_tags","requires","effects","dialogue","appointment_only","tags"),("choice_effects","choice_scripts","on_start","on_complete","minigame"))
        text(a["name"]);number(a["minutes"],1,720);validate_selector(a["location"])
        if type(a["appointment_only"]) is not bool:raise ValueError("appointment_only")
        for t in group(a["partner_tags"],64)+group(a["tags"],64):tag_name(t)
        if a["dialogue"] is not None and (a["dialogue"] not in records["dialogues"] or owners[a["dialogue"]]!=owners[a["id"]]):raise ValueError("dialogue owner or missing")
        if "minigame" in a:
            mini=a["minigame"]
            if a["dialogue"] is not None or mini not in records["minigames"] or owners[mini]!=owners[a["id"]]:raise ValueError("minigame owner or dialogue conflict")
        for field in ("on_start","on_complete"):
            if field in a:validate_script(a[field],life=True)
        def check(e,requirement=False):
            if not isinstance(e,dict):raise ValueError("effect")
            kind=e.get("kind")
            specs=stats if kind=="stat" else rels if kind=="relationship" else records["items"] if kind=="item" else None
            if specs is None:raise ValueError("effect kind")
            fields(e,("kind","id","actor","op","value")+ (("target",) if kind=="relationship" else ()))
            if e["actor"] not in ("player","partner") or (kind=="relationship" and (e["target"] not in ("player","partner") or e["target"]==e["actor"])):raise ValueError("role")
            spec=specs[e["id"]]
            if not requirement and not world.shared_writes and owners[e["id"]]!=owners[a["id"]]:raise ValueError("effect namespace")
            if requirement:
                if e["op"] not in ("eq","ge","le"):raise ValueError("comparison")
                if e["op"]!="eq" and kind=="stat" and spec["type"]!="int":raise ValueError("numeric comparison")
            elif e["op"] not in ("add","set"):raise ValueError("effect op")
            if e["op"]=="add":
                if kind=="stat" and spec["type"]!="int":raise ValueError("numeric effect")
                number(e["value"],-10**9,10**9)
            elif kind=="stat":value(spec,e["value"])
            elif kind=="item":number(e["value"],0,spec["max_stack"])
            else:number(e["value"],spec["min"],spec["max"])
        for e in group(a["requires"],32):check(e,True)
        for e in group(a["effects"],32):check(e)
        choice_effects=a.get("choice_effects",{})
        if not isinstance(choice_effects,dict) or len(choice_effects)>128:raise ValueError("choice effects")
        dialog=records["dialogues"].get(a["dialogue"])
        pairs=[n["id"]+"."+c["id"] for n in dialog["nodes"] for c in n["choices"]] if dialog else []
        if len(set(pairs))!=len(pairs):raise ValueError("ambiguous dialogue choice key")
        allowed=set(pairs)
        if set(choice_effects)-allowed:raise ValueError("unknown dialogue choice")
        scripts=a.get("choice_scripts",{})
        if not isinstance(scripts,dict) or len(scripts)>128 or set(scripts)-allowed:raise ValueError("unknown dialogue choice script")
        for source in scripts.values():validate_script(source,life=True)
        for es in choice_effects.values():
            for e in group(es,16):check(e)
    for p in records["presentation"].values():
        fields(p,("id","entity","name"),("portrait","background","expressions","color","ambience"))
        if p["entity"] not in world.owners or world.owners[p["entity"]]!=owners[p["id"]]:raise ValueError("presentation owner")
        text(p["name"])
        for k in ("portrait","background"):
            if k in p:asset_path(p[k])
        if "ambience" in p:asset_path(p["ambience"],".wav")
        if "expressions" in p:
            if not isinstance(p["expressions"],dict) or len(p["expressions"])>32:raise ValueError("expressions")
            for key,path in p["expressions"].items():identifier(key);asset_path(path)
        if "color" in p:
            import re
            if not isinstance(p["color"],str) or not re.fullmatch(r"#[0-9a-fA-F]{6}",p["color"]):raise ValueError("color")
    if len({p["entity"] for p in records["presentation"].values()})!=len(records["presentation"]):raise ValueError("duplicate presentation")
    for start in records["starts"].values():
        fields(start,("id","name","player","location","tick"));text(start["name"])
        if start["player"] not in world.characters or start["location"] not in world.locations:raise ValueError("start references")
        if world.owners[start["player"]]!=owners[start["id"]] or world.characters[start["player"]]["world"]!=world.locations[start["location"]]["world"]:raise ValueError("start owner or world")
        number(start["tick"],0,10**9)
    return records,owners

def asset_path(p,suffix=".png"):
    if not isinstance(p,str) or not p.startswith("assets/") or not p.endswith(suffix):raise ValueError("presentation asset path")
    safe_name(p[:-4]+".json")
    return p
