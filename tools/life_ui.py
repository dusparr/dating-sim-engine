"""Tkinter desktop front end for the reference life simulator (trusted host GUI)."""
import argparse,base64
from pathlib import Path
import tkinter as tk
from tkinter import ttk,filedialog,messagebox,simpledialog
from tools.local_manager import Manager,game_from_pack
from tools.life_demo import reference,START
from tools.life_save import save,restore
from tools.media import png_bytes
from tools.mod_storage import DataVault,same_snapshot

BG="#182331";PANEL="#233344";TEXT="#f4f2ea";MUTED="#b8c7d4";ACCENT="#e5ad7c"

class App:
    def __init__(self,root,manager):
        self.root=root;self.manager=manager;self.game=None
        self.vault=None;self.game_vault=None;self.vault_expected=None
        root.title("Harbor Days • Dating Sim Engine");root.geometry("1080x740");root.minsize(860,620);root.configure(bg=BG)
        self.style=ttk.Style(root);self.style.theme_use("clam")
        self.style.configure("TButton",font=("TkDefaultFont",11),padding=8,background=PANEL,foreground=TEXT)
        self.style.map("TButton",background=[("active","#3b5365")])
        self.style.configure("TCheckbutton",background=BG,foreground=TEXT)
        self.images=tk.BooleanVar(value=False)
        self.header=tk.Frame(root,bg=BG,padx=24,pady=15);self.header.pack(fill="x")
        self.label(self.header,"HARBOR DAYS",size=21,bold=True).pack(side="left")
        ttk.Button(self.header,text="Mod library",command=lambda:self.guard(self.menu)).pack(side="right",padx=4)
        ttk.Button(self.header,text="Save",command=lambda:self.guard(self.save)).pack(side="right",padx=4)
        ttk.Button(self.header,text="Load",command=lambda:self.guard(self.load)).pack(side="right",padx=4)
        ttk.Button(self.header,text="Write mod data",command=lambda:self.guard(self.sync_vault)).pack(side="right",padx=4)
        self.body=tk.Frame(root,bg=BG,padx=24,pady=8);self.body.pack(fill="both",expand=True)
        self.status=tk.StringVar(value="Install the reference game or select a local mod collection.")
        self.label(root,textvariable=self.status,size=10,fg=MUTED).pack(fill="x",padx=24,pady=(3,12))
        self.menu()
    def label(self,parent,text="",size=12,bold=False,fg=TEXT,**kw):
        return tk.Label(parent,text=text,bg=parent.cget("bg"),fg=fg,font=("TkDefaultFont",size,"bold" if bold else "normal"),justify="left",**kw)
    def clear(self):
        for w in self.body.winfo_children():w.destroy()
    def guard(self,fn,refresh=False):
        try:
            fn()
            if refresh:self.render()
        except Exception as exc:self.status.set(str(exc)[:300]);messagebox.showerror("Unable to continue",str(exc)[:500])
    def menu(self):
        self.clear()
        self.label(self.body,"Choose your game",size=26,bold=True).pack(anchor="w",pady=(10,8))
        self.label(self.body,"Install and activate local data packages. No executable mods are supported.",fg=MUTED).pack(anchor="w")
        row=tk.Frame(self.body,bg=BG);row.pack(fill="x",pady=14)
        for text,cmd in [("Install reference game",self.install_reference),("Continue active profile",self.continue_profile),("Import .dsmod",self.import_mod),("Import source folder",self.import_dir)]:
            ttk.Button(row,text=text,command=lambda f=cmd:self.guard(f)).pack(side="left",padx=(0,8))
        storage=tk.Frame(self.body,bg=BG);storage.pack(fill="x",pady=(0,10))
        ttk.Button(storage,text="Allow data folder",command=lambda:self.guard(self.select_vault)).pack(side="left",padx=(0,8))
        ttk.Button(storage,text="Revoke folder access",command=lambda:self.guard(self.revoke_vault)).pack(side="left",padx=(0,8))
        self.label(storage,"Next session: "+(str(self.vault.folder) if self.vault else "storage disabled"),size=10,fg=MUTED,wraplength=440).pack(side="left")
        self.label(self.body,"Installed packages",size=15,bold=True).pack(anchor="w")
        items=self.manager.installed()
        self.mod_list=tk.Listbox(self.body,selectmode="multiple",bg=PANEL,fg=TEXT,height=10,selectbackground="#4d6a82",font=("TkDefaultFont",12),exportselection=False)
        self.mod_list.pack(fill="x",pady=8)
        self.mods=[]
        for m,_ in items:
            self.mods.append(m);self.mod_list.insert("end",m["id"]+"  "+m["version"])
        self.label(self.body,"Starting scenario ID",fg=MUTED).pack(anchor="w")
        self.start=tk.Entry(self.body,font=("TkDefaultFont",12),bg=PANEL,fg=TEXT,insertbackground=TEXT)
        self.start.insert(0,START);self.start.pack(fill="x",pady=5)
        ttk.Button(self.body,text="Activate selected collection",command=lambda:self.guard(self.activate)).pack(anchor="w",pady=5)
        if self.game is not None:ttk.Button(self.body,text="Return to current game",command=self.render).pack(anchor="w")
        ttk.Checkbutton(self.body,text="Decode trusted PNG portraits/backgrounds (optional; disabled for untrusted packs)",variable=self.images).pack(anchor="w",pady=10)
    def select_vault(self):
        folder=filedialog.askdirectory(title="Choose a dedicated mod data folder",mustexist=True)
        if not folder:return
        if not messagebox.askyesno("Allow shared mod storage",
            "All enabled mods can read and change the engine's shared data file in this folder. They cannot access other files. Use a dedicated folder; do not store secrets in mod data. Access applies to new sessions and authorized save loads. Allow?"):
            return
        selected=DataVault(folder);selected.read()
        self.vault=selected;self.menu()
    def revoke_vault(self):
        if self.game_vault is not None:
            if not messagebox.askyesno("Revoke folder access","End the current authorized session and discard unsaved progress? Save first if needed."):
                return
            self.game=None
        self.vault=None;self.game_vault=None;self.vault_expected=None
        self.menu()
    def begin(self,factory):
        expected=self.vault.read() if self.vault else None
        game=factory()
        if self.vault:game.enable_vault(expected)
        self.game=game;self.game_vault=self.vault;self.vault_expected=expected
        self.render()
    def sync_vault(self):
        if self.game is None or self.game_vault is None or self.game.vault_data is None:
            raise ValueError("no authorized mod data folder for this session")
        self.vault_expected=self.game_vault.write(self.game.vault_data,expected=self.vault_expected)
        self.status.set("Mod data written to the authorized folder.")
    def install_reference(self):self.begin(lambda:reference(self.manager))
    def continue_profile(self):self.begin(self.manager.load)
    def import_mod(self):
        path=filedialog.askopenfilename(filetypes=[("Dating sim mods","*.dsmod")])
        if path:self.manager.install(path);self.menu()
    def import_dir(self):
        path=filedialog.askdirectory()
        if path:self.manager.install_directory(path);self.menu()
    def activate(self):
        chosen=[self.mods[i] for i in self.mod_list.curselection()]
        roots={m["id"]:m["version"] for m in chosen}
        if len(roots)!=len(chosen) or not roots:raise ValueError("select one version per mod")
        self.begin(lambda:self.manager.activate(roots,self.start.get()))
    def save(self):
        if not self.game:raise ValueError("no game")
        p=filedialog.asksaveasfilename(defaultextension=".json",filetypes=[("Game save","*.json")])
        if p:save(self.game,p);self.status.set("Game saved.")
    def load(self):
        p=filedialog.askopenfilename(filetypes=[("Game save","*.json")])
        if p:
            source,_=self.manager.active()
            game=restore(p,lambda start,seed:game_from_pack(source,start,seed),allow_vault=self.vault is not None)
            selected=self.vault if game.vault_data is not None else None
            expected=selected.read() if selected else None
            if selected and not any(same_snapshot(expected,v) for v in (game.vault_initial,game.vault_data)):
                raise ValueError("selected vault differs from both the saved starting and resulting mod data")
            self.game=game;self.game_vault=selected;self.vault_expected=expected;self.render()
    def command(self,op,**args):self.guard(lambda:self.game.command(op,**args),True)
    def booking(self,activity,partner):
        g=self.game
        # Choose a tagged compatible location, then a future minute.
        options=[l for l in g.world.locations if activity in {a["id"] for a in g.available(partner,location=l,booking=True)}]
        if not options:raise ValueError("no suitable locations")
        dialog=tk.Toplevel(self.root);dialog.title("Schedule appointment");dialog.configure(bg=BG)
        self.label(dialog,"Choose a meeting place",bold=True).pack(padx=20,pady=10)
        selected=ttk.Combobox(dialog,state="readonly",values=[g.name(l) for l in options]);selected.current(0);selected.pack(padx=20,pady=5)
        minutes=tk.StringVar(value="240")
        self.label(dialog,"Minutes from now").pack(padx=20)
        ttk.Entry(dialog,textvariable=minutes).pack(padx=20,pady=5)
        def submit():
            try:
                g.command("book",activity=activity,partner=partner,location=options[selected.current()],tick=g.tick+int(minutes.get()))
                dialog.destroy();self.render()
            except Exception as exc:messagebox.showerror("Appointment",str(exc),parent=dialog)
        ttk.Button(dialog,text="Book appointment",command=submit).pack(pady=12)
    def image(self,frame,entity,role):
        g=self.game;p=g.presentation(entity);path=p.get(role)
        if role=="portrait":
            for flag in ("ANGRY","HAPPY","EMBARRASSED","TIRED"):
                if g.world.tags.matches(entity,[flag]) and flag.lower() in p.get("expressions",{}):
                    path=p["expressions"][flag.lower()];break
        if not self.images.get() or not path:return False
        try:
            source,_=self.manager.active()
            img=tk.PhotoImage(data=base64.b64encode(png_bytes(source,g.world.owners[entity],path)).decode("ascii"),format="png")
            scale=max(1,(max(img.width(),img.height())+419)//420)
            img=img.subsample(scale,scale)
            label=tk.Label(frame,image=img,bg=frame.cget("bg"));label.image=img;label.pack(pady=8);return True
        except Exception as exc:self.status.set("Image unavailable: "+str(exc)[:180]);return False
    def render(self):
        self.clear();g=self.game
        top=tk.Frame(self.body,bg=BG);top.pack(fill="x",pady=(0,10))
        day=("Monday","Tuesday","Wednesday","Thursday","Friday","Saturday","Sunday")[g.tick//1440%7]
        self.label(top,g.name(g.location),size=24,bold=True).pack(side="left")
        self.label(top,f"{day}  •  {g.tick%1440//60:02d}:{g.tick%60:02d}",fg=ACCENT,size=15).pack(side="right")
        columns=tk.Frame(self.body,bg=BG);columns.pack(fill="both",expand=True)
        left=tk.Frame(columns,bg=PANEL,padx=12,pady=12,width=220);left.pack(side="left",fill="y",padx=(0,10))
        self.label(left,"Explore",size=16,bold=True).pack(anchor="w")
        for r in g.routes():
            ttk.Button(left,text=f"{g.name(r['to'])}  ·  {r['minutes']}m",command=lambda r=r:self.command("travel",route=r["id"])).pack(fill="x",pady=3)
        ttk.Button(left,text="Wait 30 minutes",command=lambda:self.command("wait",minutes=30)).pack(fill="x",pady=8)
        center=tk.Frame(columns,bg=PANEL,padx=16,pady=12);center.pack(side="left",fill="both",expand=True)
        if not self.image(center,g.location,"background"):
            banner=tk.Frame(center,bg=g.presentation(g.location).get("color","#395063"),height=90);banner.pack(fill="x")
            self.label(banner,g.name(g.location),size=19,bold=True).pack(pady=28)
        if g.session:
            partner=g.session["partner"]
            self.label(center,g.name(partner),size=19,bold=True).pack(anchor="w",pady=8)
            self.image(center,partner,"portrait")
            self.label(center,g.dialogue_text(),wraplength=420,size=14).pack(anchor="w",pady=10)
            if "mini" in g.session:
                mini=g.session["mini"];spec=g.data["minigames"][g.data["activities"][g.session["activity"]]["minigame"]]
                self.label(center,f"{spec['name']}  ·  Round {mini['round']+1} / {spec['rounds']}",fg=ACCENT,bold=True).pack(anchor="w",pady=4)
                for k,v in mini["vars"].items():self.label(center,f"{k}: {v}",fg=MUTED,wraplength=420).pack(anchor="w")
            for c in g.choices():ttk.Button(center,text=c["text"],command=lambda c=c:self.command("choose",choice=c["id"])).pack(fill="x",pady=4)
        else:
            self.label(center,"People nearby",size=18,bold=True).pack(anchor="w",pady=10)
            for partner in g.neighbors():
                self.label(center,g.name(partner),bold=True,size=14).pack(anchor="w",pady=(8,2))
                for a in g.available(partner):
                    ttk.Button(center,text=f"{a['name']} · {a['minutes']}m",command=lambda a=a,p=partner:self.command("start",activity=a["id"],partner=p)).pack(fill="x",pady=2)
                for a in g.data["activities"].values():
                    if a["appointment_only"] and any(a["id"] in {x["id"] for x in g.available(partner,location=l,booking=True)} for l in g.world.locations):
                        ttk.Button(center,text="Book "+a["name"],command=lambda a=a,p=partner:self.guard(lambda:self.booking(a["id"],p))).pack(fill="x",pady=2)
        if any(g.player in a.participants and a.id.startswith("runtime.activity.") for a in g.world.activities.active.values()):
            ttk.Button(center,text="Resolve interruption",command=lambda:self.command("resolve")).pack(fill="x",pady=5)
        right=tk.Frame(columns,bg=PANEL,padx=12,pady=12,width=220);right.pack(side="right",fill="y",padx=(10,0))
        self.label(right,"Your status",size=16,bold=True).pack(anchor="w")
        for d,s in g.data["stats"].items():self.label(right,f"{s['name']}: {g.stat(g.player,d)}").pack(anchor="w",pady=2)
        owned=[(s["name"],g.item_count(g.player,d)) for d,s in g.data["items"].items() if g.item_count(g.player,d)]
        if owned:
            self.label(right,"Inventory",size=15,bold=True).pack(anchor="w",pady=(16,5))
            for n,count in owned[:8]:self.label(right,f"{n} × {count}",size=10).pack(anchor="w")
            if len(owned)>8:self.label(right,f"+ {len(owned)-8} more",size=10,fg=MUTED).pack(anchor="w")
        self.label(right,"Relationships",size=15,bold=True).pack(anchor="w",pady=(16,5))
        for c in g.world.characters:
            if c==g.player:continue
            for d,s in g.data["relationships"].items():self.label(right,f"{g.name(c)} · {s['name']}: {g.relation(c,g.player,d)}",size=10).pack(anchor="w")
        self.label(right,"Appointments",size=15,bold=True).pack(anchor="w",pady=(16,5))
        for p in g.calendar()[-6:]:
            self.label(right,f"{g.name(p['partner'])}: {p['status']}\nDay {p['tick']//1440+1}, {p['tick']%1440//60:02d}:{p['tick']%60:02d}",size=10,fg=MUTED).pack(anchor="w",pady=4)
        actions=[a["capability"] for e in g.last_trace for a in e["actions"]]
        result=g.last_minigame
        if result and not g.session and any(e["event"]=="minigame.completed" for e in g.last_trace):
            actions.append(f"{g.data['minigames'][result['id']]['name']}: {result['result']}")
        self.status.set(" · ".join(actions) if actions else ("Profile active • Mod data authorized" if self.game_vault else "Profile active • Mod data disabled"))
def main():
    parser=argparse.ArgumentParser();parser.add_argument("--data",default=str(Path.home()/".dating-sim-engine"));a=parser.parse_args()
    root=tk.Tk();App(root,Manager(a.data));root.mainloop()
if __name__=="__main__":main()
