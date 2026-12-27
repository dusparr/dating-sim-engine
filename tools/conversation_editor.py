"""Trusted local visual dialogue graph editor. Reads/writes data-only life JSON."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
from tools.dialogue import Dialogue
from tools.tags import identifier, tag_name
from tools.conditions import validate_condition
from tools.life_data import text, number
from tools.world_loader import unique

MAX_FILE=1024*1024
END="(end)"


class Document:
    def __init__(self, data=None):
        self.data=deepcopy(data if data is not None else {"dialogues":[]})
        if not isinstance(self.data,dict):raise ValueError("Expected life JSON object")
        self.data.setdefault("dialogues",[])
        self.validate()
    @classmethod
    def load(cls,path):
        with Path(path).open("rb") as f:raw=f.read(MAX_FILE+1)
        if len(raw)>MAX_FILE:raise ValueError("Editor input exceeds 1 MiB")
        return cls(json.loads(raw,object_pairs_hook=unique))
    @property
    def dialogues(self):return self.data["dialogues"]
    def validate(self):
        if not isinstance(self.dialogues,list) or len(self.dialogues)>256:raise ValueError("Dialogue count")
        ids=set()
        for d in self.dialogues:
            if not isinstance(d,dict) or set(d)!={"id","start","nodes"}:raise ValueError("Dialogue fields")
            identifier(d["id"])
            if d["id"] in ids:raise ValueError("Duplicate dialogue ID")
            ids.add(d["id"]);parsed=Dialogue(d["nodes"])
            if d["start"] not in parsed.nodes:raise ValueError("Missing start node")
            for n in d["nodes"]:
                text(n["text"],4096)
                for c in n["choices"]:text(c["text"])
        # Preserve other life data; the native author check validates cross-file references.
        activities=self.data.get("activities",[])
        if not isinstance(activities,list):raise ValueError("Activities must be an array")
        for a in activities:
            if not isinstance(a,dict):raise ValueError("Invalid activity record")
            if a.get("dialogue") not in ids:continue
            d=next(d for d in self.dialogues if d["id"]==a["dialogue"])
            valid={n["id"]+"."+c["id"] for n in d["nodes"] for c in n["choices"]}
            for field in ("choice_effects","choice_scripts"):
                if set(a.get(field,{}))-valid:raise ValueError(f"Activity {a['id']} has dangling {field}")
    def dialogue(self,did):
        return next(d for d in self.dialogues if d["id"]==did)
    def node(self,did,nid):
        return next(n for n in self.dialogue(did)["nodes"] if n["id"]==nid)
    def transaction(self,edit):
        original=deepcopy(self.data)
        try:edit();self.validate()
        except Exception:
            self.data=original;raise
    def add_dialogue(self,did):
        identifier(did)
        self.transaction(lambda:self.dialogues.append({"id":did,"start":"start","nodes":[{"id":"start","text":"New conversation.","choices":[]}]}))
    def add_node(self,did,nid):
        identifier(nid)
        self.transaction(lambda:self.dialogue(did)["nodes"].append({"id":nid,"text":"New dialogue node.","choices":[]}))
    def set_start(self,did,nid):
        self.transaction(lambda:self.dialogue(did).__setitem__("start",nid))
    def set_text(self,did,nid,value):
        self.transaction(lambda:self.node(did,nid).__setitem__("text",value))
    def put_choice(self,did,nid,record,old_id=None):
        def edit():
            choices=self.node(did,nid)["choices"]
            if old_id is None:choices.append(deepcopy(record))
            else:
                if record["id"]!=old_id:raise ValueError("Existing choice ID cannot be renamed; create a new choice")
                choices[next(i for i,c in enumerate(choices) if c["id"]==old_id)]=deepcopy(record)
        self.transaction(edit)
    def remove_choice(self,did,nid,cid):
        self.transaction(lambda:self.node(did,nid).__setitem__("choices",[c for c in self.node(did,nid)["choices"] if c["id"]!=cid]))
    def remove_node(self,did,nid):
        self.transaction(lambda:self.dialogue(did).__setitem__("nodes",[n for n in self.dialogue(did)["nodes"] if n["id"]!=nid]))
    def add_relationship_effect(self,did,nid,cid,activity,dimension,delta,toward_player=True):
        identifier(dimension);number(delta,-10**9,10**9)
        if not any(c["id"]==cid for c in self.node(did,nid)["choices"]):raise ValueError("Apply the choice first")
        a=next((a for a in self.data.get("activities",[]) if a.get("id")==activity and a.get("dialogue")==did),None)
        if a is None:raise ValueError("Activity using this dialogue must be in the opened document")
        def edit():
            effects=a.setdefault("choice_effects",{}).setdefault(nid+"."+cid,[])
            if len(effects)>=16:raise ValueError("Choice effect budget")
            effects.append({"kind":"relationship","id":dimension,"actor":"partner" if toward_player else "player","target":"player" if toward_player else "partner","op":"add","value":delta})
        self.transaction(edit)
    def graph(self,did):
        d=self.dialogue(did);edges=[]
        for n in d["nodes"]:
            for c in n["choices"]:
                edges.append((n["id"],c["next"],c["id"],False))
                edges.extend((n["id"],b["next"],c["id"],True) for b in c.get("branches",[]))
        return [n["id"] for n in d["nodes"]],edges
    def save_copy(self,path):
        self.validate()
        raw=(json.dumps(self.data,ensure_ascii=False,indent=2)+"\n").encode()
        if len(raw)>MAX_FILE:raise ValueError("Output exceeds editor 1 MiB budget")
        with Path(path).open("xb") as f:f.write(raw)


def gui(initial=None):
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox, simpledialog
    root=tk.Tk();root.title("Dating Sim — Conversation Graph Editor");root.geometry("1250x820")
    doc=Document.load(initial) if initial else Document()
    did=tk.StringVar();nid=None;old_id=None
    toolbar=ttk.Frame(root,padding=8);toolbar.pack(fill="x")
    status=tk.StringVar(value="Open a life JSON document or create a dialogue. Save a new copy, then validate its full mod profile.")
    def show_error(exc):messagebox.showerror("Cannot apply change",str(exc))
    def guarded(fn):
        def wrapper(*args):
            try:return fn(*args)
            except (ValueError,KeyError,TypeError,StopIteration,OSError) as exc:show_error(exc)
        return wrapper
    def open_file():
        nonlocal doc,nid,old_id
        path=filedialog.askopenfilename(filetypes=[("JSON documents","*.json")])
        if path:doc=Document.load(path);nid=old_id=None;refresh_dialogues();status.set("Loaded "+path)
    def save_file():
        path=filedialog.asksaveasfilename(defaultextension=".json",filetypes=[("JSON documents","*.json")],title="Save new copy (existing files are not overwritten)")
        if path:doc.save_copy(path);status.set("Saved "+path+" — validate with tools.mod_check")
    ttk.Button(toolbar,text="Open life JSON",command=guarded(open_file)).pack(side="left")
    ttk.Button(toolbar,text="Save copy",command=guarded(save_file)).pack(side="left",padx=6)
    ttk.Label(toolbar,text="Dialogue").pack(side="left",padx=8)
    dialog_picker=ttk.Combobox(toolbar,textvariable=did,state="readonly",width=35);dialog_picker.pack(side="left")
    pane=ttk.Panedwindow(root,orient="horizontal");pane.pack(fill="both",expand=True,padx=8,pady=8)
    canvas_frame=ttk.Frame(pane);pane.add(canvas_frame,weight=3)
    canvas=tk.Canvas(canvas_frame,background="#1b2534",highlightthickness=0)
    canvas.grid(row=0,column=0,sticky="nsew")
    sy=ttk.Scrollbar(canvas_frame,orient="vertical",command=canvas.yview);sy.grid(row=0,column=1,sticky="ns")
    sx=ttk.Scrollbar(canvas_frame,orient="horizontal",command=canvas.xview);sx.grid(row=1,column=0,sticky="ew")
    canvas.configure(xscrollcommand=sx.set,yscrollcommand=sy.set)
    canvas_frame.columnconfigure(0,weight=1);canvas_frame.rowconfigure(0,weight=1)
    editor=ttk.Frame(pane,padding=8);pane.add(editor,weight=2);editor.columnconfigure(1,weight=1)
    node_name=tk.StringVar(value="Select a node")
    ttk.Label(editor,textvariable=node_name).grid(row=0,column=0,columnspan=2,sticky="w")
    prose=tk.Text(editor,height=6,width=45,wrap="word");prose.grid(row=1,column=0,columnspan=2,sticky="ew")
    def apply_text():
        if nid:doc.set_text(did.get(),nid,prose.get("1.0","end-1c"));draw()
    ttk.Button(editor,text="Apply node text",command=guarded(apply_text)).grid(row=2,column=0,sticky="w")
    def make_start():
        if nid:doc.set_start(did.get(),nid);draw()
    ttk.Button(editor,text="Make starting node",command=guarded(make_start)).grid(row=2,column=1,sticky="e")
    choices=tk.Listbox(editor,height=5,exportselection=False);choices.grid(row=3,column=0,columnspan=2,sticky="ew",pady=5)
    cid=tk.StringVar();caption=tk.StringVar();next_node=tk.StringVar(value=END)
    ttk.Label(editor,text="Choice ID").grid(row=4,column=0,sticky="w");ttk.Entry(editor,textvariable=cid).grid(row=4,column=1,sticky="ew")
    ttk.Label(editor,text="Choice text").grid(row=5,column=0,sticky="w");ttk.Entry(editor,textvariable=caption).grid(row=5,column=1,sticky="ew")
    ttk.Label(editor,text="Next node").grid(row=6,column=0,sticky="w")
    destination=ttk.Combobox(editor,textvariable=next_node,state="readonly");destination.grid(row=6,column=1,sticky="ew")
    ttk.Label(editor,text="Requirements, actions, condition, branches, Safe Script").grid(row=7,column=0,columnspan=2,sticky="w",pady=4)
    advanced=tk.Text(editor,height=11,width=45,wrap="none");advanced.grid(row=8,column=0,columnspan=2,sticky="nsew")
    editor.rowconfigure(8,weight=1)
    def extra():
        x=json.loads(advanced.get("1.0","end-1c"),object_pairs_hook=unique)
        if not isinstance(x,dict) or set(x)-{"requires","actions","condition","branches","script"}:raise ValueError("Advanced fields")
        return x
    def set_extra(x):
        advanced.delete("1.0","end");advanced.insert("1.0",json.dumps(x,ensure_ascii=False,indent=2))
    def clear_choice():
        nonlocal old_id
        old_id=None;cid.set("");caption.set("");next_node.set(END);set_extra({"requires":[],"actions":[]})
    def pick_choice(_=None):
        nonlocal old_id
        selected=choices.curselection()
        if nid is None or not selected:return
        c=doc.node(did.get(),nid)["choices"][selected[0]]
        old_id=c["id"];cid.set(old_id);caption.set(c["text"]);next_node.set(c["next"] if c["next"] is not None else END)
        set_extra({k:v for k,v in c.items() if k not in ("id","text","next")})
    choices.bind("<<ListboxSelect>>",guarded(pick_choice))
    def apply_choice():
        if not nid:raise ValueError("Select a node")
        x=extra();x.setdefault("requires",[]);x.setdefault("actions",[])
        doc.put_choice(did.get(),nid,dict(x,id=cid.get(),text=caption.get(),next=None if next_node.get()==END else next_node.get()),old_id)
        select_node(nid)
    def remove_choice():
        if nid and old_id and messagebox.askyesno("Delete choice","Delete this choice?"):
            doc.remove_choice(did.get(),nid,old_id);select_node(nid)
    buttons=ttk.Frame(editor);buttons.grid(row=9,column=0,columnspan=2,sticky="ew",pady=5)
    for title,fn in (("New choice",clear_choice),("Apply choice",apply_choice),("Delete choice",remove_choice)):
        ttk.Button(buttons,text=title,command=guarded(fn)).pack(side="left",padx=2)
    def state_prompt(title):
        key=simpledialog.askstring(title,"Namespaced integer state key",parent=root)
        if key is None:return None
        identifier(key);value=simpledialog.askinteger(title,"Value",minvalue=-10**9,maxvalue=10**9,parent=root)
        return None if value is None else (key,value)
    def add_requirement():
        pair=state_prompt("Requirement: minimum")
        if pair is not None:
            x=extra();x.setdefault("requires",[]).append({"key":pair[0],"min":pair[1]});set_extra(x)
    def add_action():
        pair=state_prompt("State effect")
        if pair is not None:
            add=messagebox.askyesno("Effect operation","Add value? Choose No to set the value.")
            x=extra();x.setdefault("actions",[]).append({"op":"add" if add else "set","key":pair[0],"value":pair[1]});set_extra(x)
    def add_branch():
        pair=state_prompt("Conditional branch: minimum")
        if pair is not None:
            to=simpledialog.askstring("Conditional branch","Destination node ID (blank = end)",parent=root)
            if to is None:return
            if to and to not in doc.graph(did.get())[0]:raise ValueError("Unknown destination")
            x=extra();x.setdefault("branches",[]).append({"condition":{"op":"state_ge","key":pair[0],"value":pair[1]},"next":to or None});set_extra(x)
    def tag_condition():
        entity=simpledialog.askstring("Tag condition","Entity ID or $player / $partner",parent=root)
        if entity is None:return
        tags=simpledialog.askstring("Tag condition","Required tags (comma separated)",parent=root)
        if tags is None:return
        values=[t.strip() for t in tags.split(",") if t.strip()]
        for tag in values:tag_name(tag)
        condition={"op":"tags","entity":entity,"all_tags":values}
        validate_condition(condition)
        x=extra();x["condition"]=condition;set_extra(x)
    def relationship_effect():
        if not nid or old_id is None:raise ValueError("Apply and select the choice first")
        activities=[a["id"] for a in doc.data.get("activities",[]) if a.get("dialogue")==did.get()]
        if not activities:raise ValueError("No activity using this dialogue in this document; add its choice_effects in the corresponding life file")
        activity=simpledialog.askstring("Relationship effect","Activity ID:\n"+"\n".join(activities),initialvalue=activities[0],parent=root)
        if activity is None:return
        dimension=simpledialog.askstring("Relationship effect","Dimension ID",parent=root)
        if dimension is None:return
        delta=simpledialog.askinteger("Relationship effect","Signed change",minvalue=-10**9,maxvalue=10**9,parent=root)
        if delta is None:return
        toward=messagebox.askyesno("Direction","Change partner → player? Choose No for player → partner.")
        doc.add_relationship_effect(did.get(),nid,old_id,activity,dimension,delta,toward)
        status.set("Added relationship choice effect to "+activity+"; validate full profile before packaging.")
    tools=ttk.Frame(editor);tools.grid(row=10,column=0,columnspan=2,sticky="ew")
    for title,fn in (("+ Requirement",add_requirement),("+ Effect",add_action),("+ Branch",add_branch),("Tag condition",tag_condition)):
        ttk.Button(tools,text=title,command=guarded(fn)).pack(side="left",padx=2)
    ttk.Button(editor,text="+ Directed relationship effect",command=guarded(relationship_effect)).grid(row=11,column=0,columnspan=2,sticky="ew",pady=3)
    def select_node(node_id):
        nonlocal nid
        nid=node_id;node=doc.node(did.get(),nid);node_name.set("Node: "+nid)
        prose.delete("1.0","end");prose.insert("1.0",node["text"])
        choices.delete(0,"end")
        for c in node["choices"]:choices.insert("end",c["id"]+" — "+c["text"])
        destination["values"]=[END]+doc.graph(did.get())[0]
        clear_choice();draw()
    def draw():
        canvas.delete("all")
        if not did.get():return
        nodes,edges=doc.graph(did.get());d=doc.dialogue(did.get());positions={}
        for i,n in enumerate(nodes+[END]):
            positions[n]=(40+(i%3)*225,40+(i//3)*155)
        for a,b,label,conditional in edges:
            x,y=positions[a];u,v=positions[b if b is not None else END]
            color="#e6b47f" if conditional else "#8fb7d5"
            if (x,y)==(u,v):
                canvas.create_line(x+150,y+20,x+200,y-20,x+80,y-20,x+80,y,arrow="last",smooth=True,fill=color,width=2,dash=(4,3) if conditional else ())
            else:
                canvas.create_line(x+80,y+70,u+80,v,arrow="last",fill=color,width=2,dash=(4,3) if conditional else ())
            # Detailed captions remain in the choice inspector to avoid graph clutter.
        for node,(x,y) in positions.items():
            tag="node:"+node
            canvas.create_rectangle(x,y,x+178,y+70,fill="#485973" if node==nid else "#304056",outline="#a6dbb7" if node==d["start"] else "#6c829b",width=2,tags=(tag,))
            if node==END:body="End conversation"
            else:body=node+("  • start" if node==d["start"] else "")+"\n"+doc.node(did.get(),node)["text"][:53]
            canvas.create_text(x+9,y+8,anchor="nw",text=body,width=160,fill="#edf4fa",tags=(tag,))
            if node!=END:canvas.tag_bind(tag,"<Button-1>",lambda _,n=node:select_node(n))
        canvas.configure(scrollregion=canvas.bbox("all"))
    def refresh_dialogues():
        nonlocal nid
        ids=[d["id"] for d in doc.dialogues];dialog_picker["values"]=ids
        if not ids:
            did.set("");nid=None;canvas.delete("all");choices.delete(0,"end");prose.delete("1.0","end");clear_choice();return
        if did.get() not in ids:did.set(ids[0])
        select_node(doc.dialogue(did.get())["start"])
    def add_dialogue():
        key=simpledialog.askstring("New dialogue","Namespaced dialogue ID",parent=root)
        if key:doc.add_dialogue(key);did.set(key);refresh_dialogues()
    def add_node():
        if not did.get():return
        key=simpledialog.askstring("New node","Node ID",parent=root)
        if key:doc.add_node(did.get(),key);select_node(key)
    def delete_node():
        if nid and messagebox.askyesno("Delete node","Delete this node? Existing inbound links must be removed first."):
            doc.remove_node(did.get(),nid);select_node(doc.dialogue(did.get())["start"])
    dialog_picker.bind("<<ComboboxSelected>>",lambda _:refresh_dialogues())
    for title,fn in (("+ Dialogue",add_dialogue),("+ Node",add_node),("Delete node",delete_node)):
        ttk.Button(toolbar,text=title,command=guarded(fn)).pack(side="left",padx=3)
    ttk.Label(root,text="Solid edge: fallback  •  Dashed edge: conditional branch  •  Green outline: start").pack(anchor="w",padx=12)
    ttk.Label(root,textvariable=status).pack(anchor="w",padx=12,pady=5)
    refresh_dialogues();root.mainloop()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("document",nargs="?",type=Path)
    args=parser.parse_args();gui(args.document)


if __name__=="__main__":main()
