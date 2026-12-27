"""Trusted desktop authoring wizard; creates JSON only, never runs mod code."""
import argparse
import json
import re
from pathlib import Path
from tools.tags import identifier, tag_name
from tools.life_data import text


def scaffold(output, mod_id, character, location, dialogue, choice, tag="CAFE",
             activity="Get to know each other", world="harbor",
             dependency="sample.social", anchor="sample.town.station",
             appearance="location"):
    """Generate a new mod directory. All fields are literal data, not templates of code."""
    identifier(mod_id)
    identifier(dependency)
    identifier(anchor)
    identifier(world)
    if not re.fullmatch(r"[a-z][a-z0-9]*(?:\.[a-z][a-z0-9]*)*",mod_id) or len(mod_id)>100 or mod_id.split(".")[0] in ("runtime","static","host") or mod_id == dependency:
        raise ValueError("Choose a distinct author-owned mod namespace")
    for suffix in ("character", "location", "met", "dialogue", "activity", "quest", "panel", "view_character", "view_location"):
        identifier(mod_id+"."+suffix)
    for name in (character, location, choice, activity): text(name)
    text(dialogue,4096)
    tag_name(tag)
    unique=mod_id+":GUEST"
    tag_name(unique)
    if appearance not in ("location","tag"): raise ValueError("Appearance mode")
    loc=mod_id+".location";person=mod_id+".character";met=mod_id+".met"
    selector={"location":loc} if appearance=="location" else {"all_tags":[tag]}
    manifest={"id":mod_id,"version":"1.0.0","engine":">=0.1.0 <1.0.0",
              "dependencies":[{"id":dependency,"constraint":"*"}],"conflicts":[],"provides":[]}
    world_doc={"locations":[{"id":loc,"world":world,"tags":[tag],"allow_ambient":True,"capacity":20,
                            "required_character_tags":[],"excluded_character_tags":[]}],
               "characters":[{"id":person,"world":world,"tags":["ADULT",unique],
                              "schedule":[{"start":0,"end":1440,"priority":10,"selector":selector}]}],"rules":[]}
    condition={"op":"state_ge","key":met,"value":1}
    life={"presentation":[{"id":mod_id+".view_character","entity":person,"name":character},
                          {"id":mod_id+".view_location","entity":loc,"name":location}],
          "routes":[{"id":mod_id+".arrive","from":anchor,"to":loc,"minutes":10},
                    {"id":mod_id+".leave","from":loc,"to":anchor,"minutes":10}],
          "activities":[{"id":mod_id+".activity","name":activity,"minutes":15,"location":selector,
                         "partner_tags":[unique],"requires":[],"effects":[],"dialogue":mod_id+".dialogue",
                         "appointment_only":False,"tags":["SOCIAL"]}],
          "dialogues":[{"id":mod_id+".dialogue","start":"hello","nodes":[
              {"id":"hello","text":dialogue,"choices":[
                  {"id":"accept","text":choice,"requires":[],"actions":[{"op":"set","key":met,"value":1}],"next":None},
                  {"id":"repeat","text":"Let's talk a little more.","requires":[],"actions":[],"next":"hello"}]}]}],
          "quests":[{"id":mod_id+".quest","name":"A new acquaintance","description":"Get to know "+character,
                     "objectives":[{"text":"Finish the introductory conversation","condition":condition}]}],
          "panels":[{"id":mod_id+".panel","name":character,"rows":[{"label":"Introduction completed","kind":"state","key":met}]}]}
    output=Path(output).expanduser().absolute()
    # mkdir must succeed exclusively; never edit or overwrite someone else's source.
    output.mkdir()
    for filename,document in (("manifest.json",manifest),("world.json",world_doc),("life.json",life)):
        with (output/filename).open("x",encoding="utf-8") as f:
            json.dump(document,f,ensure_ascii=False,indent=2);f.write("\n")
    return output


def gui():
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
    root=tk.Tk();root.title("Dating Sim — mod creation wizard")
    frame=ttk.Frame(root,padding=16);frame.grid(sticky="nsew")
    root.columnconfigure(0,weight=1);frame.columnconfigure(1,weight=1)
    entries={}
    fields=[("output","New output directory",""),("mod_id","Unique mod ID","author.new_guest"),
            ("character","Adult character name","Robin Vale"),("location","Location name","Garden café"),
            ("dialogue","Opening dialogue","I was hoping we could spend some time together."),
            ("choice","Player's choice","I'd like that."),("activity","Activity name","Share a conversation"),
            ("tag","Location tag","CAFE"),("world","World ID","harbor"),
            ("dependency","Required base mod","sample.social"),("anchor","Existing route anchor","sample.town.station")]
    for i,(key,label,default) in enumerate(fields):
        ttk.Label(frame,text=label).grid(row=i,column=0,sticky="w",pady=3)
        var=tk.StringVar(value=default);entries[key]=var
        ttk.Entry(frame,textvariable=var,width=58).grid(row=i,column=1,sticky="ew",pady=3)
    def browse():
        parent=filedialog.askdirectory()
        if parent:entries["output"].set(str(Path(parent)/entries["mod_id"].get()))
    ttk.Button(frame,text="Choose parent",command=browse).grid(row=0,column=2)
    appearance=tk.StringVar(value="location")
    ttk.Label(frame,text="Character placement").grid(row=len(fields),column=0,sticky="w")
    ttk.Combobox(frame,textvariable=appearance,values=["location","tag"],state="readonly").grid(row=len(fields),column=1,sticky="ew")
    def generate():
        try:
            args={k:v.get() for k,v in entries.items()}
            if not args["output"].strip():raise ValueError("Choose a new output directory")
            target=scaffold(**args,appearance=appearance.get())
            messagebox.showinfo("Created",f"{target}\nValidate with tools.mod_check; import via Pack source folder.")
        except (ValueError,OSError) as exc:messagebox.showerror("Cannot create mod",str(exc))
    ttk.Button(frame,text="Create JSON mod",command=generate).grid(row=len(fields)+1,column=1,sticky="ew",pady=12)
    root.mainloop()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gui",action="store_true")
    for key in ("output","mod-id","character","location","dialogue","choice"):
        parser.add_argument("--"+key)
    for key,default in (("activity","Get to know each other"),("tag","CAFE"),("world","harbor"),
                        ("dependency","sample.social"),("anchor","sample.town.station"),("appearance","location")):
        parser.add_argument("--"+key,default=default)
    args=vars(parser.parse_args())
    if args.pop("gui") or not any(args[k] for k in ("output","mod_id","character","location","dialogue","choice")):
        gui();return
    if not all(args[k] for k in ("output","mod_id","character","location","dialogue","choice")):
        parser.error("All six authoring fields required")
    print(scaffold(**args))


if __name__=="__main__": main()
