extends Control
# The only executable launched is the trusted, player-configured engine host.
# Mod data is passed as JSON, never evaluated as GDScript, shell, or resources.
const BG = Color("#111724")
const PANEL = Color("#202b3b")
const ACCENT = Color("#c9868c")
const LIGHT = Color("#f0e9eb")
const MUTED = Color("#aab5c7")
var engine_path: String
var library: String
var status: Label
var page: VBoxContainer
var header: HBoxContainer
var worker: Thread
var done_callback: Callable
var busy := false
var root_text: TextEdit
var registry_repo: LineEdit
var installed_list: ItemList
var remote_list: ItemList
var loadout_list: ItemList
var saves_list: ItemList
var installed := []
var remote := []
var loadouts := []
var saves := []
var visible_saves := []
var campaign_id := ""
var campaign_only := false
var autosave_enabled := true
var scenario: LineEdit
var scenario_options: OptionButton
var preview_status: Label
var demo_root := "sample.social"
var contact_filter := ""
var seed_field: LineEdit
var confirm: ConfirmationDialog
var confirm_action: Callable
var pick: FileDialog
var pick_action: Callable
var command_queue: Array = []
var base_slot := ""
var base_digest := ""
var profile := ""
var live_pipe: Dictionary = {}
var live_session := false
var journal_count := 0
var vault_folder := ""
var vault_enabled := false
var vault_dirty := false
var cinematic := true
var text_size := 22
var decoder_path := ""
var audio: AudioStreamPlayer
var ambience_key := ""
var asset_cache: Dictionary = {}
var cache_order: Array[String] = []
var cache_bytes := 0
var current_view: Dictionary = {}
var trusted_images := false # opt-in bounded decoding, not an OS sandbox
var stage_bg: TextureRect
var portrait: TextureRect
var smoke := false
var integration_smoke := false
var systems_smoke := false
var pending_images: Array = []
var log_path: String

func _ready() -> void:
	var default_exe := "dating_manager.exe" if OS.get_name() == "Windows" else "dating_manager"
	engine_path = ProjectSettings.globalize_path("res://../build/Debug/" + default_exe).simplify_path()
	if not FileAccess.file_exists(engine_path):
		engine_path = ProjectSettings.globalize_path("res://../build/" + default_exe).simplify_path()
	library = ProjectSettings.globalize_path("user://native-library")
	var args := OS.get_cmdline_user_args()
	for i in range(args.size()):
		if args[i] == "--manager" and i+1 < args.size():
			engine_path = args[i+1]
		if args[i] == "--library" and i+1 < args.size():
			library = args[i+1]
		if args[i] == "--smoke":
			smoke = true
		if args[i] == "--integration-smoke":
			integration_smoke = true
		if args[i] == "--systems-smoke":
			integration_smoke = true
			systems_smoke = true
	log_path = ProjectSettings.globalize_path("user://ui-debug.log")
	decoder_path=engine_path.get_base_dir().path_join("dating_decode.exe" if OS.get_name()=="Windows" else "dating_decode")
	audio=AudioStreamPlayer.new()
	audio.volume_db=-18
	add_child(audio)
	var t := Theme.new()
	t.default_font_size = 16
	for kind in ["Button","Label","LineEdit","TextEdit","ItemList","CheckButton"]:
		t.set_color("font_color",kind,LIGHT)
	t.set_color("font_hover_color","Button",LIGHT)
	var normal := StyleBoxFlat.new()
	normal.bg_color = PANEL
	normal.set_corner_radius_all(8)
	normal.content_margin_left=10
	normal.content_margin_right=10
	normal.content_margin_top=8
	normal.content_margin_bottom=8
	t.set_stylebox("normal","Button",normal)
	var hover := normal.duplicate() as StyleBoxFlat
	hover.bg_color=Color("#394458")
	t.set_stylebox("hover","Button",hover)
	var pressed := normal.duplicate() as StyleBoxFlat
	pressed.bg_color=Color("#784e64")
	t.set_stylebox("pressed","Button",pressed)
	theme=t
	var backdrop:=ColorRect.new()
	backdrop.color=BG
	backdrop.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	backdrop.mouse_filter=Control.MOUSE_FILTER_IGNORE
	add_child(backdrop)
	var margin:=MarginContainer.new()
	margin.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	for side in ["left","right","top","bottom"]:
		margin.add_theme_constant_override("margin_"+side,22)
	add_child(margin)
	var shell:=VBoxContainer.new()
	shell.add_theme_constant_override("separation",14)
	margin.add_child(shell)
	header=HBoxContainer.new()
	shell.add_child(header)
	var logo:=label("Dating Sim Engine",26)
	logo.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	header.add_child(logo)
	btn(header,"Mod library",func(): leave_game(func(): show_library();refresh_library()))
	btn(header,"Play",func():
		if live_session: render_game()
		else: start_active()
	)
	btn(header,"Debug logs",open_logs)
	btn(header,"Settings",func(): leave_game(settings))
	var scroll:=ScrollContainer.new()
	scroll.size_flags_vertical=Control.SIZE_EXPAND_FILL
	scroll.horizontal_scroll_mode=ScrollContainer.SCROLL_MODE_DISABLED
	shell.add_child(scroll)
	page=VBoxContainer.new()
	page.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	page.add_theme_constant_override("separation",12)
	scroll.add_child(page)
	status=label("Choose mods to begin.",15,MUTED)
	status.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	shell.add_child(status)
	confirm=ConfirmationDialog.new()
	add_child(confirm)
	confirm.confirmed.connect(func(): if confirm_action.is_valid(): confirm_action.call())
	pick=FileDialog.new()
	pick.access=FileDialog.ACCESS_FILESYSTEM
	pick.use_native_dialog=true
	add_child(pick)
	pick.file_selected.connect(func(p): if pick_action.is_valid(): pick_action.call(p))
	pick.dir_selected.connect(func(p): if pick_action.is_valid(): pick_action.call(p))
	get_tree().set_auto_accept_quit(false)
	show_library()
	if smoke:
		# This proves the Godot control tree builds, independently of native binaries.
		assert(is_instance_valid(installed_list) and is_instance_valid(remote_list))
		var decoded:=decode_resource("png",{"kind":"rgba8","width":1,"height":1,"data":"/////w=="})
		assert(decoded.bytes==4)
		cache_resource("smoke",decoded)
		assert(asset_cache["smoke"].resource==decoded.resource)
		assert(cache_bytes==4)
		assert(decode_resource("png",{"kind":"rgba8","width":2,"height":1,"data":"/////w=="}).is_empty())
		for i in range(128): cache_resource("test-"+str(i),decoded)
		assert(not asset_cache.has("smoke") and cache_order.size()==128 and cache_bytes==512)
		asset_cache.clear();cache_order.clear();cache_bytes=0
		print("Dating frontend smoke: opening library and decoded asset cache passed")
		get_tree().quit(0)
	elif integration_smoke:
		integration_install.call_deferred()
	else:
		refresh_library()

func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		if busy:
			status.text="An engine operation is running. Wait for it to finish before closing."
		else:
			stop_live()
			get_tree().quit()

func label(text: String, size: int=16, color: Color=LIGHT) -> Label:
	var l:=Label.new()
	l.text=text
	l.add_theme_font_size_override("font_size",size)
	l.add_theme_color_override("font_color",color)
	l.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	return l

func btn(parent: Node, text: String, action: Callable) -> Button:
	var b:=Button.new()
	b.text=text
	b.pressed.connect(func(): if not busy: action.call())
	parent.add_child(b)
	return b

func clear_page() -> void:
	for child in page.get_children():
		page.remove_child(child)
		child.queue_free()

func hrow(parent: Node) -> HBoxContainer:
	var row:=HBoxContainer.new()
	row.add_theme_constant_override("separation",8)
	parent.add_child(row)
	return row

func section(parent: Node,title: String) -> VBoxContainer:
	var panel:=PanelContainer.new()
	var style:=StyleBoxFlat.new()
	style.bg_color=Color("#192233")
	style.set_corner_radius_all(12)
	style.content_margin_left=14
	style.content_margin_right=14
	style.content_margin_top=12
	style.content_margin_bottom=12
	panel.add_theme_stylebox_override("panel",style)
	panel.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	parent.add_child(panel)
	var box:=VBoxContainer.new()
	box.add_theme_constant_override("separation",8)
	panel.add_child(box)
	box.add_child(label(title,20))
	return box

func line(parent: Node,value: String,placeholder: String) -> LineEdit:
	var input:=LineEdit.new()
	input.text=value
	input.placeholder_text=placeholder
	input.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	parent.add_child(input)
	return input

func ui_log(operation: String, result: String) -> void:
	var f:=FileAccess.open(log_path,FileAccess.READ_WRITE if FileAccess.file_exists(log_path) else FileAccess.WRITE)
	if f:
		if f.get_length()>1024*1024:
			f.close()
			f=FileAccess.open(log_path,FileAccess.WRITE)
		if f:
			f.seek_end()
			f.store_line(JSON.stringify({"unix":int(Time.get_unix_time_from_system()),"operation":operation,"result":result.left(300)}))

# JSON parser numbers are doubles in Godot; engine protocol allows integers only.
func integral(v: Variant) -> Variant:
	if v is float and v==floor(v) and abs(v)<9007199254740992:
		return int(v)
	if v is Array:
		var out:= []
		for a in v: out.append(integral(a))
		return out
	if v is Dictionary:
		var out:= {}
		for k in v: out[k]=integral(v[k])
		return out
	return v

func invoke(cmd: String, args: Array=[], payload: Variant=null, callback: Callable=Callable()) -> void:
	if busy: return
	if not FileAccess.file_exists(engine_path):
		status.text="Build dating_manager locally, then choose its path under Settings."
		ui_log(cmd,"native executable not found")
		if integration_smoke: get_tree().quit(1)
		return
	busy=true
	status.text="Working: "+cmd+"…"
	ui_log(cmd,"begin")
	done_callback=callback
	var argv:=PackedStringArray([library,cmd])
	for arg in args: argv.append(str(arg))
	var request_path:=""
	if payload!=null:
		request_path=ProjectSettings.globalize_path("user://request-"+str(OS.get_process_id())+".json")
		var f:=FileAccess.open(request_path,FileAccess.WRITE)
		if not f:
			busy=false
			status.text="Unable to create local engine request."
			ui_log(cmd,"request file failure")
			if integration_smoke: get_tree().quit(1)
			return
		f.store_string(JSON.stringify(integral(payload)))
		f.close()
		argv.append("--input-file")
		argv.append(request_path)
	worker=Thread.new()
	var err:=worker.start(_run_host.bind(engine_path,argv,request_path,cmd))
	if err!=OK:
		busy=false
		if not request_path.is_empty(): DirAccess.remove_absolute(request_path)
		status.text="Could not start engine worker."
		ui_log(cmd,"worker start failure")
		if integration_smoke: get_tree().quit(1)

func _run_host(executable: String, argv: PackedStringArray, request_path: String, cmd: String) -> void:
	var output: Array=[]
	var code:=OS.execute(executable,argv,output,true,false)
	if not request_path.is_empty(): DirAccess.remove_absolute(request_path)
	var body:=""
	for part in output: body+=str(part)
	_host_finished.call_deferred(cmd,code,body)

func _host_finished(cmd: String,code: int,body: String) -> void:
	worker.wait_to_finish()
	worker=null
	busy=false
	if code!=0:
		status.text=("Engine rejected "+cmd+": "+body.strip_edges()).left(600)
		ui_log(cmd,"exit "+str(code)+": "+body.left(250))
		command_queue.clear()
		pending_images.clear()
		if cmd=="session": stop_live()
		if integration_smoke: get_tree().quit(1)
		return
	var data: Variant=JSON.parse_string(body)
	if data==null:
		status.text="Invalid response from native engine."
		ui_log(cmd,"invalid response")
		if cmd=="session": stop_live()
		if integration_smoke: get_tree().quit(1)
		return
	status.text=cmd+" completed."
	ui_log(cmd,"ok")
	if done_callback.is_valid():
		var cb:=done_callback
		done_callback=Callable()
		cb.call(data)

func ask(title: String,body: String,action: Callable) -> void:
	confirm.title=title
	confirm.dialog_text=body
	confirm_action=action
	confirm.popup_centered(Vector2i(540,240))

func choose_file(directory: bool,action: Callable) -> void:
	pick_action=action
	pick.file_mode=FileDialog.FILE_MODE_OPEN_DIR if directory else FileDialog.FILE_MODE_OPEN_FILE
	pick.filters=[] if directory else PackedStringArray(["*.dsmod ; data-only mod package","* ; All files"])
	pick.popup_centered_ratio(0.75)

func settings() -> void:
	clear_page()
	var box:=section(page,"Trusted host settings")
	box.add_child(label("Native engine executable",14,MUTED))
	var exe:=line(box,engine_path,"Build output path")
	box.add_child(label("Private library directory",14,MUTED))
	var lib:=line(box,library,"Dedicated local folder")
	var row:=hrow(box)
	btn(row,"Apply",func():
		engine_path=exe.text
		library=lib.text
		asset_cache.clear();cache_order.clear();cache_bytes=0;audio.stop();ambience_key=""
		decoder_path=engine_path.get_base_dir().path_join("dating_decode.exe" if OS.get_name()=="Windows" else "dating_decode")
		show_library()
		refresh_library()
	)
	var images:=CheckButton.new()
	images.text="Enable bounded PNG and WAV asset decoding"
	images.button_pressed=trusted_images
	images.toggled.connect(func(value):
		trusted_images=value
		if not value: asset_cache.clear();cache_order.clear();cache_bytes=0;audio.stop();ambience_key=""
	)
	box.add_child(images)
	box.add_child(label("Assets are decoded by a separate bounded worker; this is not a full OS sandbox. Off by default.",14,MUTED))
	var layout:=CheckButton.new()
	layout.text="Cinematic scene layout"
	layout.button_pressed=cinematic
	layout.toggled.connect(func(value): cinematic=value)
	box.add_child(layout)
	var font:=OptionButton.new()
	for size in [18,22,26,30]: font.add_item(str(size),size)
	font.select([18,22,26,30].find(text_size))
	font.item_selected.connect(func(index): text_size=font.get_item_id(index))
	box.add_child(label("Dialogue font size",14,MUTED))
	box.add_child(font)
	box.add_child(label("Mod data folder (optional)",18,ACCENT))
	box.add_child(label("One fresh grant for the next session. All mods share one bounded JSON data file; nothing is written until you approve Write mod data.",14,MUTED))
	var grant_label:=label(vault_folder if not vault_folder.is_empty() else "No folder approved",14)
	box.add_child(grant_label)
	btn(box,"Allow data folder",func(): choose_file(true,func(path):
		ask("Authorize shared mod storage","Allow every enabled mod to stage data in this dedicated folder? The grant is consumed when opening a session.",func():
			vault_folder=path
			grant_label.text=path
		)
	))
	btn(box,"Clear next-session grant",func(): vault_folder="";grant_label.text="No folder approved")
	box.add_child(label("Native log: "+library.path_join("logs/engine-debug.jsonl"),14,MUTED))
	box.add_child(label("UI log: "+log_path,14,MUTED))
	btn(box,"Open UI log folder",func(): OS.shell_open(log_path.get_base_dir()))

func open_logs() -> void:
	var dir:=library.path_join("logs")
	if DirAccess.dir_exists_absolute(dir):
		OS.shell_open(dir)
	else:
		OS.shell_open(log_path.get_base_dir())
	status.text="Share engine-debug.jsonl, engine-debug.previous.jsonl and ui-debug.log after reviewing them."

func show_library() -> void:
	clear_page()
	var top:=hrow(page)
	top.add_child(label("Mod library",32))
	btn(top,"Refresh",refresh_library)
	btn(top,"Install demo",install_demo)
	btn(top,"Install expanded demo",func(): demo_root="sample.guest";command_queue=["town","people","social","guest"];install_demo_next())
	btn(top,"Install systems demo",func(): demo_root="sample.systems";command_queue=["town","people","social","guest","systems"];install_demo_next())
	btn(top,"Import package",func(): choose_file(false,func(p): invoke("install",[p],null,func(_v): refresh_library())))
	btn(top,"Pack source folder",func(): choose_file(true,func(p): invoke("pack-install",[p],null,func(_v): refresh_library())))
	var columns:=hrow(page)
	var left:=section(columns,"Installed")
	installed_list=ItemList.new()
	installed_list.custom_minimum_size=Vector2(440,210)
	installed_list.select_mode=ItemList.SELECT_MULTI
	left.add_child(installed_list)
	var controls:=hrow(left)
	btn(controls,"Select as roots",local_roots)
	btn(controls,"Remove selected",remove_selected)
	var right:=section(columns,"GitHub registry")
	registry_repo=line(right,"dusparr/dating-sim-github-locations","owner/repository")
	btn(right,"Discover",func(): invoke("registry-refresh",[registry_repo.text],null,func(_v): fetch_registry()))
	remote_list=ItemList.new()
	remote_list.custom_minimum_size=Vector2(440,165)
	remote_list.select_mode=ItemList.SELECT_MULTI
	right.add_child(remote_list)
	btn(right,"Select as roots",remote_roots)
	var root_panel:=section(page,"Compatibility and activation")
	root_text=TextEdit.new()
	root_text.custom_minimum_size.y=70
	root_text.text='{"sample.social":"*"}'
	root_panel.add_child(root_text)
	var action_row:=hrow(root_panel)
	btn(action_row,"Inspect profile",inspect_profile)
	btn(action_row,"Review remote downloads",review_download)
	scenario=line(root_panel,"sample.people.harbor","Starting scenario ID")
	scenario_options=OptionButton.new()
	scenario_options.add_item("Inspect profile to find scenarios")
	root_panel.add_child(scenario_options)
	scenario_options.item_selected.connect(func(index):
		var id: Variant=scenario_options.get_item_metadata(index)
		if id is String: scenario.text=id
	)
	preview_status=label("Inspect profile before activating unfamiliar mods.",14,MUTED)
	root_panel.add_child(preview_status)
	root_text.text_changed.connect(func():
		scenario_options.clear()
		scenario_options.add_item("Profile changed; inspect again")
		preview_status.text="Selection changed; inspect again."
	)
	seed_field=line(root_panel,"0","Seed")
	btn(root_panel,"Activate and play",activate_selected)
	var providers:=section(page,"Other mod providers")
	var provrow:=hrow(providers)
	var game:=line(provrow,"dating-sim","Nexus game")
	var mod:=line(provrow,"","Mod ID")
	btn(provrow,"Open Nexus files",func(): invoke("provider-link",[],{"provider":"nexus","game":game.text,"mod_id":mod.text},open_provider))
	var llrow:=hrow(providers)
	var file:=line(llrow,"","LoversLab file ID or ID-slug")
	btn(llrow,"Open LoversLab file",func(): invoke("provider-link",[],{"provider":"loverslab","file":file.text},open_provider))
	providers.add_child(label("Use the provider's account/download flow, then import the downloaded .dsmod or a trusted data-only source folder.",14,MUTED))
	var bottom:=hrow(page)
	var loads:=section(bottom,"Named loadouts")
	loadout_list=ItemList.new()
	loadout_list.custom_minimum_size=Vector2(440,110)
	loads.add_child(loadout_list)
	var lname:=line(loads,"","Loadout name")
	btn(loads,"Remember active",func(): invoke("remember",[lname.text],null,func(_v): refresh_lists()))
	btn(loads,"Activate selected",func(): var idx=loadout_list.get_selected_items();if not idx.is_empty(): invoke("use-loadout",[loadouts[idx[0]].name],null,func(_v): start_active()))
	btn(loads,"Forget selected",func(): var idx=loadout_list.get_selected_items();if not idx.is_empty(): ask("Forget loadout","Remove this saved configuration?",func(): invoke("forget-loadout",[loadouts[idx[0]].name],null,func(_v): refresh_lists())))
	var storage:=section(bottom,"Saves and cache")
	var campaign_field:=line(storage,campaign_id,"Campaign ID (optional)")
	campaign_field.max_length=24
	campaign_field.text_changed.connect(func(v): campaign_id=v;populate_lists())
	var autosave_toggle:=CheckButton.new()
	autosave_toggle.text="Autosave every 10 commands in named campaign"
	autosave_toggle.button_pressed=autosave_enabled
	autosave_toggle.toggled.connect(func(value): autosave_enabled=value)
	storage.add_child(autosave_toggle)
	var campaign_filter:=CheckButton.new()
	campaign_filter.text="Show only this campaign"
	campaign_filter.button_pressed=campaign_only
	campaign_filter.toggled.connect(func(value): campaign_only=value;populate_lists())
	storage.add_child(campaign_filter)
	saves_list=ItemList.new()
	saves_list.custom_minimum_size=Vector2(440,110)
	storage.add_child(saves_list)
	btn(storage,"Restore selected",restore_selected)
	btn(storage,"Restore campaign quicksave",func():
		for m in saves:
			if str(m.name)=="campaign_"+campaign_id+"_quick":
				open_session({"op":"open","slot":m.name,"digest":m.sha256})
				return
		status.text="No quicksave for this campaign."
	)
	var migration_slot:=line(storage,"","New migration save slot")
	btn(storage,"Review migration to active profile",func():
		var idx:=saves_list.get_selected_items()
		if idx.is_empty() or migration_slot.text.is_empty(): return
		var source: String=visible_saves[idx[0]].name
		var destination:=migration_slot.text
		invoke("migration-preview",[source],null,func(report):
			if not report.ok:
				show_detail("Migration blocked",JSON.stringify(report,"  "))
				return
			var details:="Replay "+str(report.commands)+" commands under the active profile. Original save will be kept. Changed state fields: "+", ".join(report.changed_fields)+". Outcomes may differ even if the replay succeeds."
			ask("Create migrated save: "+destination,details,func(): invoke("migrate-save",[source,destination],{"token":report.token},func(_v): refresh_lists()))
		)
	)
	btn(storage,"Forget selected",func(): var idx=saves_list.get_selected_items();if not idx.is_empty(): ask("Forget save","Remove the selected save slot? Its blob can be cleaned later.",func(): invoke("forget-save",[visible_saves[idx[0]].name],null,func(_v): refresh_lists())))
	btn(storage,"Review cache cleanup",func(): invoke("cleanup-preview",[],null,func(data): ask("Remove unused cached data",str(data.files.size())+" unreferenced files, "+str(data.bytes)+" bytes. Active and saved profiles are retained.",func(): invoke("cleanup",[],null,func(_v): refresh_lists()))))
	populate_lists()

func populate_lists() -> void:
	if not is_instance_valid(installed_list): return
	installed_list.clear()
	for m in installed: installed_list.add_item(m.id+"  ·  "+m.version)
	remote_list.clear()
	for m in remote: remote_list.add_item(m.manifest.id+"  ·  "+m.manifest.version+"  ·  "+m.repository)
	loadout_list.clear()
	for m in loadouts: loadout_list.add_item(m.name+"  ·  "+m.start)
	saves_list.clear()
	visible_saves=[]
	for m in saves:
		if campaign_only and (campaign_id.is_empty() or not str(m.name).begins_with("campaign_"+campaign_id+"_")): continue
		visible_saves.append(m)
		saves_list.add_item(m.name+"  ·  "+m.profile_sha256.substr(0,8))

func refresh_library() -> void:
	invoke("list",[],null,func(data): installed=data;populate_lists();fetch_registry())

func fetch_registry() -> void:
	invoke("registry",[],null,func(data): remote=data.mods;populate_lists();refresh_lists())

func refresh_lists() -> void:
	invoke("loadouts",[],null,func(data): loadouts=data;populate_lists();invoke("saves",[],null,func(v): saves=v;populate_lists()))

func local_roots() -> void:
	var roots:={}
	for idx in installed_list.get_selected_items(): roots[installed[idx].id]=installed[idx].version
	root_text.text=JSON.stringify(roots)

func remote_roots() -> void:
	var roots:={}
	for idx in remote_list.get_selected_items(): roots[remote[idx].manifest.id]=remote[idx].manifest.version
	root_text.text=JSON.stringify(roots)

func read_roots() -> Variant:
	var data: Variant=JSON.parse_string(root_text.text)
	if not data is Dictionary or data.is_empty():
		status.text="Enter a JSON object of mod IDs to version constraints."
		return null
	return data

func inspect_profile() -> void:
	var roots: Variant=read_roots()
	if roots==null: return
	invoke("preview",[],{"roots":roots},func(report):
		scenario_options.clear()
		if not report.ok:
			preview_status.text="Profile rejected at "+str(report.get("phase","validation"))+": "+str(report.get("error","Unknown problem"))
			var hints: PackedStringArray=[]
			for hint in report.get("hints",[]): hints.append(str(hint["from"])+" needs "+str(hint.id)+" "+str(hint.constraint)+": "+str(hint.reason))
			if not hints.is_empty(): preview_status.text+="\n"+"\n".join(hints)
			scenario_options.add_item("No validated scenarios")
			return
		var packages: PackedStringArray=[]
		for mod in report.packages: packages.append(str(mod.id)+" "+str(mod.version))
		preview_status.text="Validated "+str(report.packages.size())+" selected packages: "+", ".join(packages)+"\n"+str(report.scenarios.size())+" starting scenarios. Activation checks the selected start."
		for entry in report.scenarios:
			scenario_options.add_item(str(entry.name))
			scenario_options.set_item_metadata(scenario_options.item_count-1,entry.id)
		if scenario_options.item_count>0: scenario.text=str(scenario_options.get_item_metadata(0))
		else: scenario_options.add_item("No playable scenario in selection")
	)

func show_plan(data: Variant) -> void:
	var lines: PackedStringArray=[]
	for row in data: lines.append(row.id+" "+row.version)
	ask("Compatible selection","\n".join(lines),func(): pass)

func review_download() -> void:
	var roots: Variant=read_roots()
	if roots==null: return
	invoke("remote-plan",[],roots,func(data):
		var lines: PackedStringArray=[]
		for row in data.packages:
			lines.append(row.id+" "+row.version+(" (installed)" if row.has("installed") else " — "+row.source.repository+" @ "+row.source.commit.substr(0,8)))
		ask("Approve exact download plan","\n".join(lines),func(): invoke("remote-install",[],{"roots":roots,"token":data.token},func(_v): refresh_library()))
	)

func open_provider(data: Dictionary) -> void:
	var url: String=data.url
	if url.begins_with("https://www.nexusmods.com/") or url.begins_with("https://www.loverslab.com/files/file/"):
		OS.shell_open(url)

func remove_selected() -> void:
	var indices:=installed_list.get_selected_items()
	if indices.size()!=1:
		status.text="Select one installed version to remove."
		return
	var m: Dictionary=installed[indices[0]]
	ask("Remove package",m.id+" "+m.version+"? Active profiles are protected.",func(): invoke("remove",[m.sha256],null,func(_v): refresh_library()))

func install_demo() -> void:
	demo_root="sample.social"
	command_queue=["town","people","social"]
	install_demo_next()

func install_demo_next() -> void:
	if command_queue.is_empty():
		var roots: Dictionary={}
		roots[demo_root]="*"
		invoke("activate",["sample.people.harbor","0"],roots,func(_v): start_active())
		return
	var mod: String=command_queue.pop_front()
	invoke("pack-install",[ProjectSettings.globalize_path("res://../examples/life/"+mod).simplify_path()],null,func(_v): install_demo_next())

func activate_selected() -> void:
	var roots: Variant=read_roots()
	if roots!=null:
		invoke("activate",[scenario.text,seed_field.text],roots,func(_v): start_active())

# One native process remains alive for the game. No journal is sent per action.
func stop_live() -> void:
	if not live_pipe.is_empty():
		var pid:int=live_pipe.pid
		if OS.is_process_running(pid): OS.kill(pid)
	live_pipe={}
	live_session=false
	vault_enabled=false
	vault_dirty=false
	audio.stop()
	ambience_key=""
	pending_images.clear()

func leave_game(next: Callable) -> void:
	if live_session:
		ask("Close live session","Save progress first if needed. Unwritten mod data and unsaved gameplay will be discarded.",func(): stop_live();next.call())
	else: next.call()

func session_request(request: Dictionary, callback: Callable) -> void:
	if busy: return
	if not FileAccess.file_exists(engine_path):
		status.text="Native host not found."
		return
	busy=true
	status.text="Game: "+str(request.op)
	ui_log("session-"+str(request.op),"begin")
	done_callback=callback
	worker=Thread.new()
	var err:=worker.start(_run_session.bind(request))
	if err!=OK:
		busy=false
		stop_live()
		status.text="Cannot start session worker."

func _run_session(request: Dictionary) -> void:
	if live_pipe.is_empty():
		live_pipe=OS.execute_with_pipe(engine_path,PackedStringArray([library,"session"]),true)
	if live_pipe.is_empty():
		_session_finished.call_deferred(request.op,"",true)
		return
	var pipe: FileAccess=live_pipe.stdio
	pipe.store_line(JSON.stringify(integral(request)))
	pipe.flush()
	var body:=pipe.get_line()
	_session_finished.call_deferred(request.op,body,body.is_empty() or body.length()>8*1024*1024)

func _session_finished(op: String, body: String, broken: bool) -> void:
	worker.wait_to_finish()
	worker=null
	busy=false
	var response: Variant=null if broken else JSON.parse_string(body)
	if not response is Dictionary or not response.has("ok"):
		stop_live()
		status.text="Native session disconnected. Reopen your most recent save."
		ui_log("session-"+op,"disconnected")
		if integration_smoke: get_tree().quit(1)
		return
	if not response.ok:
		status.text=str(response.get("error","Request rejected"))
		ui_log("session-"+op,"rejected; see engine log")
		if op=="open": stop_live()
		if integration_smoke: get_tree().quit(1)
		return
	var cb:=done_callback
	done_callback=Callable()
	ui_log("session-"+op,"ok")
	status.text="Game ready."
	if cb.is_valid(): cb.call(response.data)

func open_session(request: Dictionary) -> void:
	stop_live()
	if not campaign_id.is_empty():
		request.campaign=campaign_id
		request.autosave=autosave_enabled
	if not vault_folder.is_empty():
		request.vault_folder=vault_folder
		vault_folder="" # one-time player grant, not persisted by a mod or save
	session_request(request,accept_view)

func start_active() -> void:
	open_session({"op":"open"})

func restore_selected() -> void:
	var indices:=saves_list.get_selected_items()
	if indices.is_empty(): return
	var m: Dictionary=visible_saves[indices[0]]
	if str(m.name).begins_with("campaign_"):
		var components:=str(m.name).split("_")
		if components.size()>=3: campaign_id=components[1]
	open_session({"op":"open","slot":m.name,"digest":m.sha256})

func accept_view(data: Dictionary) -> void:
	live_session=true
	profile=data.profile
	current_view=data.view
	journal_count=int(data.journal_count)
	vault_enabled=data.vault_enabled
	vault_dirty=data.vault_dirty
	render_game()
	if data.get("autosave_failed",false): status.text="Autosave failed; gameplay retained. See engine log."
	elif data.has("autosaved"): status.text="Autosaved "+str(data.autosaved.name)
	elif data.has("backup"): status.text="Rolled back; prior branch saved as "+str(data.backup.name)
	elif data.has("saved"): status.text="Saved "+str(data.saved.name)

func show_detail(title: String,body: String) -> void:
	var dialog:=AcceptDialog.new()
	dialog.title=title
	dialog.min_size=Vector2i(620,420)
	var output:=TextEdit.new()
	output.editable=false
	output.wrap_mode=TextEdit.LINE_WRAPPING_BOUNDARY
	output.custom_minimum_size=Vector2(600,360)
	output.text=body
	dialog.add_child(output)
	add_child(dialog)
	dialog.confirmed.connect(dialog.queue_free)
	dialog.close_requested.connect(dialog.queue_free)
	dialog.popup_centered()

func show_history() -> void:
	var entries: PackedStringArray=[]
	for entry in current_view.get("history",[]):
		entries.append("["+str(int(entry.tick))+"] "+str(entry.speaker)+": "+str(entry.text))
	show_detail("Conversation history","\n\n".join(entries) if not entries.is_empty() else "No conversations yet.")

func panel_controls(parent: Node,panel: Dictionary) -> void:
	for spec in panel.get("controls",[]):
		var command: Dictionary={"op":"panel","panel":panel.id,"control":spec.id}
		var field: Control=null
		match str(spec.kind):
			"int":
				var spin:=SpinBox.new()
				spin.min_value=float(spec.min);spin.max_value=float(spec.max)
				spin.step=1;spin.value=clampf(0,spin.min_value,spin.max_value)
				spin.editable=spec.enabled
				field=spin
			"select":
				var options:=OptionButton.new()
				for option in spec.options: options.add_item(str(option))
				options.disabled=not spec.enabled
				field=options
			"text":
				var entry:=LineEdit.new()
				entry.max_length=int(spec.max_length)
				entry.editable=spec.enabled
				field=entry
		if field!=null: parent.add_child(field)
		var button:=btn(parent,str(spec.label),func():
			var request:=command.duplicate()
			if field is SpinBox: request.input=int(field.value)
			elif field is OptionButton: request.input=field.get_item_text(field.selected)
			elif field is LineEdit: request.input=field.text
			session_request({"op":"command","command":request},accept_view)
		)
		button.disabled=not spec.enabled

func render_game() -> void:
	clear_page()
	var state: Dictionary=current_view.state
	var row:=hrow(page)
	var time:=int(state.tick)
	var location_title:=label(current_view.location,32)
	location_title.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	row.add_child(location_title)
	row.add_child(label("Day "+str(time/1440+1)+"  ·  %02d:%02d" % [int(time%1440/60),time%60],20,ACCENT))
	var panels: Container=VBoxContainer.new() if cinematic else HBoxContainer.new()
	page.add_child(panels)
	var main:=section(panels,"Scene")
	main.size_flags_stretch_ratio=3
	var stage:=ColorRect.new()
	stage.color=Color(current_view.color)
	stage.custom_minimum_size=Vector2(320,390 if cinematic else 260)
	main.add_child(stage)
	stage_bg=TextureRect.new()
	stage_bg.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	stage_bg.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	stage_bg.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_COVERED
	stage.add_child(stage_bg)
	portrait=TextureRect.new()
	portrait.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	portrait.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	portrait.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	stage.add_child(portrait)
	stage_bg.mouse_filter=Control.MOUSE_FILTER_IGNORE
	portrait.mouse_filter=Control.MOUSE_FILTER_IGNORE
	var dialogue_box:=section(main,current_view.speaker if not current_view.speaker.is_empty() else "Nearby: "+", ".join(current_view.people))
	dialogue_box.add_child(label(state.dialogue if not state.dialogue.is_empty() else "Choose what to do next.",text_size))
	dialogue_box.modulate.a=0.25
	create_tween().tween_property(dialogue_box,"modulate:a",1.0,0.15)
	if state.session!=null and state.session.has("mini"):
		main.add_child(label("Round "+str(int(state.session.mini.round)+1)+"  ·  "+JSON.stringify(state.session.mini.vars),16,MUTED))
	var movement:=section(main,"Explore")
	var social:=section(main,"People and activities")
	var selector:=OptionButton.new()
	selector.add_item("All nearby characters")
	selector.set_item_metadata(0,"")
	for contact in current_view.get("contacts",[]):
		selector.add_item(str(contact.name)+(" • nearby" if contact.nearby else ""))
		selector.set_item_metadata(selector.item_count-1,contact.id)
	social.add_child(selector)
	var social_buttons:=VBoxContainer.new()
	social.add_child(social_buttons)
	var add_action:=func(parent: Node,action: Dictionary):
		var c: Dictionary=action.command
		btn(parent,action.label,func():
			ui_log("game-action",str(c.get("op","unknown"))+" at tick "+str(time)+"; journal entry "+str(journal_count+1))
			session_request({"op":"command","command":c},accept_view)
		)
	for action in current_view.actions:
		var op: String=action.command.op
		if op in ["choose","resolve"]: add_action.call(dialogue_box,action)
		elif op in ["travel","wait"]: add_action.call(movement,action)
	for destination in current_view.get("destinations",[]):
		if not destination.available: movement.add_child(label(str(destination.name)+" (unavailable)",14,MUTED))
	var populate_social:=func(index: int):
		for child in social_buttons.get_children():
			social_buttons.remove_child(child)
			child.queue_free()
		var partner:String=str(selector.get_item_metadata(index))
		contact_filter=partner
		var count:=0
		for action in current_view.actions:
			if action.command.op in ["start","book"] and (partner.is_empty() or action.command.partner==partner):
				add_action.call(social_buttons,action)
				count+=1
		if count==0: social_buttons.add_child(label("No available activity here right now.",14,MUTED))
		for contact in current_view.get("contacts",[]):
			if contact.id==partner:
				for relation in contact.relationships:
					social_buttons.add_child(label(str(relation.name)+": "+str(relation.toward_player)+" toward you · "+str(relation.from_player)+" from you",14,MUTED))
	selector.item_selected.connect(populate_social)
	var selected_contact:=0
	for index in range(selector.item_count):
		if selector.get_item_metadata(index)==contact_filter: selected_contact=index
	selector.select(selected_contact)
	populate_social.call(selected_contact)
	if current_view.state.session!=null:
		movement.hide()
		social.hide()
	var side:=section(panels,"Status")
	for stat in current_view.stats: side.add_child(label(stat.name+": "+str(stat.value),16))
	btn(side,"Conversation history",show_history)
	var quests: Array=current_view.get("quests",[])
	if not quests.is_empty():
		btn(side,"Quest journal",func():
			var entries: PackedStringArray=[]
			for quest in quests:
				entries.append(str(quest.name)+(" (Completed)" if quest.completed else "")+"\n"+str(quest.description))
				for objective in quest.objectives: entries.append(("✓ " if objective.completed else "○ ")+str(objective.text))
				entries.append("")
			show_detail("Quest journal","\n".join(entries))
		)
	for panel_data in current_view.get("panels",[]):
		var panel:=section(side,str(panel_data.name))
		for field in panel_data.rows: panel.add_child(label(str(field.label)+": "+str(field.value),14))
		panel_controls(panel,panel_data)
	var network: Array=current_view.get("network",[])
	if not network.is_empty():
		btn(side,"Relationship network",func():
			var entries: PackedStringArray=[]
			for edge in network:
				entries.append(str(edge.actor_name)+" → "+str(edge.target_name)+" • "+str(edge.name)+": "+str(edge.value))
			show_detail("Relationship network", "\n".join(entries))
		)
	var encounters: Array=current_view.get("encounters",[])
	if not encounters.is_empty():
		btn(side,"World encounters",func():
			var entries: PackedStringArray=[]
			for event in encounters: entries.append(str(event.name)+" — "+str(event.actor_name)+" / "+str(event.target_name)+" at "+str(event.location_name)+" (tick "+str(int(event.tick))+")")
			show_detail("Encounter history","\n".join(entries))
		)
	var debug_entity:=line(side,str(state.player),"Entity ID")
	btn(side,"Inspect game state (developer)",func():
		session_request({"op":"inspect","entity":debug_entity.text},func(data): show_detail("Developer diagnostics",JSON.stringify(data,"  ")))
	)
	side.add_child(label("Appointments",18,ACCENT))
	var can_wait:=false
	for action in current_view.actions:
		if action.command.op=="wait": can_wait=true
	for a in current_view.get("appointments",[]):
		var tick:=int(a.tick)
		side.add_child(label(str(a.activity_name)+" — "+str(a.partner_name)+" at "+str(a.location_name)+" • Day "+str(tick/1440+1)+" %02d:%02d" % [int(tick%1440/60),tick%60]+" ("+str(a.status)+")",14,MUTED))
		if can_wait and a.status=="upcoming" and a.location==state.location and tick>time and tick-time<=10080:
			btn(side,"Wait until appointment",func(): session_request({"op":"command","command":{"op":"wait","minutes":tick-time}},accept_view))
	var events: PackedStringArray=[]
	for event in state.trace:
		if event is Dictionary and event.has("rules") and not event.rules.is_empty():
			events.append(str(event.event)+": "+", ".join(event.rules))
	if not events.is_empty():
		side.add_child(label("Recent events",18,ACCENT))
		side.add_child(label("\n".join(events.slice(0,12)),14,MUTED))
	var slot:=line(side,"","Save slot")
	btn(side,"Save progress",func():
		if not slot.text.is_empty():
			var save_name:=slot.text if campaign_id.is_empty() else "campaign_"+campaign_id+"_manual_"+slot.text
			session_request({"op":"save","slot":save_name},accept_view)
	)
	if not campaign_id.is_empty():
		side.add_child(label("Campaign: "+campaign_id,14,MUTED))
		btn(side,"Quick save",func(): session_request({"op":"quicksave"},accept_view))
	if not vault_enabled and journal_count>0:
		var keep:=SpinBox.new()
		keep.min_value=0;keep.max_value=journal_count-1;keep.value=maxi(0,journal_count-1)
		keep.step=1
		side.add_child(label("Rollback to command count",14,MUTED))
		side.add_child(keep)
		var backup_name:=line(side,("campaign_"+campaign_id+"_" if not campaign_id.is_empty() else "")+"backup_"+str(journal_count),"New backup slot")
		btn(side,"Review rollback",func():
			var target:=int(keep.value)
			var backup:=backup_name.text
			var previous:=journal_count
			ask("Rewind live game","Return to command "+str(target)+" and preserve all current progress in new save "+backup+"?",func():
				session_request({"op":"rollback","keep":target,"expected_count":previous,"backup":backup},accept_view)
			)
		)
	if vault_enabled:
		side.add_child(label("Shared mod data: "+("unwritten changes" if vault_dirty else "synchronized"),14,MUTED))
		btn(side,"Write mod data",func(): ask("Write shared mod data","Apply staged changes to the approved folder now?",func(): session_request({"op":"flush"},accept_view)))
		btn(side,"Revoke folder access",func(): leave_game(func(): show_library();refresh_library()))
	btn(side,"Return to library",func(): leave_game(func(): show_library();refresh_library()))
	if trusted_images:
		pending_images=[]
		if not current_view.background.is_empty(): pending_images.append([current_view.background,stage_bg,"png"])
		if not current_view.portrait.is_empty(): pending_images.append([current_view.portrait,portrait,"png"])
		var next_audio:String=current_view.get("ambience","")
		if ambience_key!=profile+":"+next_audio:
			audio.stop()
			ambience_key=""
			if not next_audio.is_empty(): pending_images.append([next_audio,audio,"wav"])
		load_next_image()

func decode_resource(kind: String,data: Dictionary) -> Dictionary:
	if not data.get("data") is String: return {}
	var raw:=Marshalls.base64_to_raw(str(data.data))
	if kind=="png" and data.get("kind")=="rgba8":
		var w:=int(data.get("width",0))
		var h:=int(data.get("height",0))
		if w<1 or w>2048 or h<1 or h>2048 or raw.size()!=w*h*4: return {}
		var image:=Image.create_from_data(w,h,false,Image.FORMAT_RGBA8,raw)
		return {"resource":ImageTexture.create_from_image(image),"bytes":raw.size()}
	elif kind=="wav" and data.get("kind")=="pcm16":
		var rate:=int(data.get("rate",0))
		var channels:=int(data.get("channels",0))
		if rate<8000 or rate>48000 or channels<1 or channels>2 or raw.size()==0 or raw.size()>4*1024*1024 or raw.size()%(channels*2)!=0 or raw.size()>rate*channels*2*60: return {}
		var sound:=AudioStreamWAV.new()
		sound.format=AudioStreamWAV.FORMAT_16_BITS
		sound.mix_rate=rate
		sound.stereo=channels==2
		sound.data=raw
		sound.loop_mode=AudioStreamWAV.LOOP_FORWARD
		sound.loop_end=int(raw.size()/(channels*2))
		return {"resource":sound,"bytes":raw.size()}
	return {}

func apply_resource(item: Array,data: Dictionary) -> void:
	if not is_instance_valid(item[1]) or not data.has("resource"): return
	if item[2]=="png":
		item[1].texture=data.resource
		item[1].modulate.a=0.0
		create_tween().tween_property(item[1],"modulate:a",1.0,0.20)
	elif item[2]=="wav":
		audio.stream=data.resource
		ambience_key=profile+":"+str(item[0])
		audio.play()

func cache_resource(key: String,data: Dictionary) -> void:
	var size:int=data.bytes
	if size>32*1024*1024: return
	if asset_cache.has(key):
		cache_bytes-=int(asset_cache[key].bytes)
		cache_order.erase(key)
	while not cache_order.is_empty() and (cache_bytes+size>32*1024*1024 or cache_order.size()>=128):
		var oldest:String=cache_order.pop_front()
		cache_bytes-=int(asset_cache[oldest].bytes)
		asset_cache.erase(oldest)
	asset_cache[key]=data
	cache_order.append(key)
	cache_bytes+=size

func load_next_image() -> void:
	if pending_images.is_empty(): return
	var item: Array=pending_images.pop_front()
	var key:=profile+":"+str(item[0])
	if asset_cache.has(key):
		cache_order.erase(key)
		cache_order.append(key)
		apply_resource(item,asset_cache[key])
		load_next_image()
		return
	if not FileAccess.file_exists(decoder_path):
		ui_log("asset-decode","worker not found")
		pending_images.clear()
		return
	invoke("asset-source",[profile,item[0]],null,func(data):
		busy=true
		worker=Thread.new()
		var err:=worker.start(_run_decoder.bind(item,key,str(data)))
		if err!=OK:
			busy=false
			ui_log("asset-decode","worker start failed")
			load_next_image()
	)

func _run_decoder(item: Array,key: String,encoded: String) -> void:
	var process:=OS.execute_with_pipe(decoder_path,PackedStringArray(),true)
	var body:=""
	if not process.is_empty():
		var pipe:FileAccess=process.stdio
		pipe.store_line(JSON.stringify({"kind":item[2],"data":encoded}))
		pipe.flush()
		body=pipe.get_line()
		if OS.is_process_running(process.pid): OS.kill(process.pid)
	_decode_finished.call_deferred(item,key,body)

func _decode_finished(item: Array,key: String,body: String) -> void:
	worker.wait_to_finish()
	worker=null
	busy=false
	var data:Variant=JSON.parse_string(body) if body.length()<=24*1024*1024 else null
	var decoded: Dictionary=decode_resource(item[2],data) if data is Dictionary else {}
	if not decoded.is_empty():
		cache_resource(key,decoded)
		apply_resource(item,decoded)
		ui_log("asset-decode","ok")
	else: ui_log("asset-decode","rejected or disconnected")
	load_next_image()

func integration_install() -> void:
	command_queue=["town","people","social","guest","systems"] if systems_smoke else ["town","people","social","guest"]
	integration_next()

func integration_next() -> void:
	if command_queue.is_empty():
		var roots: Dictionary={"sample.systems":"*"} if systems_smoke else {"sample.guest":"*"}
		invoke("preview",[],{"roots":roots,"start":"sample.people.harbor"},func(report):
			assert(report.ok and report.packages.size()==(5 if systems_smoke else 4) and report.scenarios.size()==1)
			invoke("activate",["sample.people.harbor","0"],roots,func(_v):
				var request: Dictionary={"op":"open"}
				if systems_smoke:
					campaign_id="ui-test"
					request.campaign=campaign_id
					request.autosave=true
				session_request(request,func(data):
					accept_view(data)
					assert(not current_view.location.is_empty())
					assert(current_view.actions.size()>0)
					if systems_smoke: integration_systems_test.call_deferred()
					else: integration_play()
				)
			)
		)
		return
	var mod: String=command_queue.pop_front()
	invoke("pack-install",[ProjectSettings.globalize_path("res://../examples/life/"+mod).simplify_path()],null,func(_v): integration_next())

func integration_play() -> void:
	var trace: Array=[
		{"op":"travel","route":"sample.town.station_campus"},
		{"op":"start","activity":"sample.guest.archives","partner":"sample.guest.mira"},
		{"op":"choose","choice":"offer"}
	]
	integration_step(trace,live_pipe.pid)

func integration_step(trace: Array,pid: int) -> void:
	if not trace.is_empty():
		var c:Dictionary=trace.pop_front()
		session_request({"op":"command","command":c},func(data):
			assert(live_pipe.pid==pid)
			accept_view(data)
			integration_step(trace,pid)
		)
		return
	assert(journal_count==3)
	assert(current_view.state.session!=null)
	assert(current_view.speaker=="Mira Vale")
	assert(not current_view.contacts.is_empty())
	session_request({"op":"save","slot":"ui_smoke"},func(data):
		var saved:Dictionary=data.saved
		var state:Dictionary=data.view.state
		stop_live()
		session_request({"op":"open","slot":saved.name,"digest":saved.sha256},func(restored):
			assert(restored.view.state==state)
			assert(restored.journal_count==3)
			stop_live()
			print("Dating frontend integration smoke: profile preview, four-mod dialogue, contacts, save and restore passed")
			get_tree().quit(0)
		)
	)

func find_button(parent: Node,caption: String) -> Button:
	if parent is Button and parent.text==caption: return parent
	for child in parent.get_children():
		var found:=find_button(child,caption)
		if found!=null: return found
	return null

func integration_systems_test() -> void:
	var notice:=find_button(page,"Set notice level")
	assert(notice!=null)
	var field:=notice.get_parent().get_child(notice.get_index()-1) as SpinBox
	assert(field!=null)
	field.value=1
	notice.pressed.emit()
	while busy: await get_tree().process_frame
	assert(journal_count==1 and int(current_view.state.state["sample.systems.notice"])==1)
	var practice:=find_button(page,"Practice cataloguing")
	assert(practice!=null and not practice.disabled)
	practice.pressed.emit()
	while busy: await get_tree().process_frame
	assert(journal_count==2 and int(current_view.state.state["sample.systems.practice"])==1)
	var network:=find_button(page,"Relationship network")
	assert(network!=null)
	var quick:=find_button(page,"Quick save")
	assert(quick!=null)
	quick.pressed.emit()
	while busy: await get_tree().process_frame
	assert(status.text.begins_with("Saved campaign_ui-test_quick"))
	stop_live()
	print("Dating frontend systems smoke: native integer panel, button, network and campaign quicksave passed")
	get_tree().quit(0)
