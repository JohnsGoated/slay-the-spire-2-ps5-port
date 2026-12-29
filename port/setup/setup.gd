extends Control
# Shown when the app finds no game files: says what goes where, watches the folders, and starts the game once everything is there.

const APP := "/app0"
const LIBS := ["libspine_godot.windows.template_release.x86_64.dll", "libGodotFmod.windows.template_release.x86_64.dll", "fmod.dll", "fmodstudio.dll"] # run from the player's copy
const RESTART := 77 # the app starts itself again when it ends with this
var home := "/data/homebrew/PPSA57202"
var game_state: RichTextLabel
var mods_state: RichTextLabel
var saves_state: RichTextLabel
var footer: Label
var last_sizes := {}
var steady := 0.0
var leaving := false
var ready_to_go := false

func _ready() -> void:
	var margin := MarginContainer.new()
	margin.set_anchors_preset(PRESET_FULL_RECT)
	for side in ["left", "right"]:
		margin.add_theme_constant_override("margin_" + side, 150)
	margin.add_theme_constant_override("margin_top", 56)
	margin.add_theme_constant_override("margin_bottom", 40)
	add_child(margin)
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 22)
	margin.add_child(box)
	box.add_child(_label("Slay the Spire 2 for PS5", 64, Color(1.0, 0.83, 0.36)))
	box.add_child(_label("Copy your own files into the app's folder, with a file manager or over FTP. You need the Windows version from Steam.", 30, Color(0.8, 0.85, 0.92)))
	game_state = _card(box, "1.  Game (needed)", "game", "Everything inside the PC folder  Steam/steamapps/common/Slay the Spire 2")
	mods_state = _card(box, "2.  Mods (optional)", "mods", "Workshop mods:  Steam/steamapps/workshop/content/2868840.  Others come along with the game")
	saves_state = _card(box, "3.  Saves (optional)", "saves", "The PC folder  %APPDATA%\\SlayTheSpire2\\steam  or the numbered folder in it")
	footer = _label("", 28, Color(0.8, 0.85, 0.92))
	box.add_child(footer)
	box.add_child(_label("Unofficial fan port, not affiliated with Mega Crit or Sony. Made with Godot Engine.", 20, Color(0.5, 0.56, 0.65)))
	var timer := Timer.new()
	timer.wait_time = 2.0
	timer.timeout.connect(check)
	add_child(timer)
	timer.start()
	check()

func _label(text: String, size: int, color: Color) -> Label:
	var l := Label.new()
	l.text = text
	l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	l.add_theme_font_size_override("font_size", size)
	l.add_theme_color_override("font_color", color)
	return l

func _card(box: Control, title: String, folder: String, what: String) -> RichTextLabel:
	var panel := PanelContainer.new()
	var style := StyleBoxFlat.new()
	style.bg_color = Color(0.11, 0.15, 0.21)
	style.set_corner_radius_all(14)
	style.set_content_margin_all(18)
	panel.add_theme_stylebox_override("panel", style)
	box.add_child(panel)
	var v := VBoxContainer.new()
	v.add_theme_constant_override("separation", 6)
	panel.add_child(v)
	v.add_child(_label(title, 34, Color.WHITE))
	v.add_child(_label(what, 27, Color(0.75, 0.8, 0.88)))
	v.add_child(_label("into   " + home + "/" + folder, 27, Color(0.55, 0.8, 1.0)))
	var s := RichTextLabel.new()
	s.bbcode_enabled = true
	s.fit_content = true
	s.add_theme_font_size_override("normal_font_size", 29)
	v.add_child(s)
	return s

func _input(event: InputEvent) -> void:
	if ready_to_go and not leaving and event is InputEventJoypadButton and event.pressed and event.button_index == JOY_BUTTON_A:
		leaving = true
		footer.text = "Starting..."
		get_tree().create_timer(0.3).timeout.connect(func(): get_tree().quit(RESTART))

func _find(dir: String, depth: int) -> Dictionary:
	var d := DirAccess.open(dir)
	var found := {}
	if d == null:
		return found
	if FileAccess.file_exists(dir + "/SlayTheSpire2.pck"):
		found["pack"] = dir + "/SlayTheSpire2.pck"
		for l in LIBS:
			if FileAccess.file_exists(dir + "/" + l):
				found[l] = dir + "/" + l
	for n in d.get_directories():
		if n.begins_with("data_sts2_"):
			if FileAccess.file_exists(dir + "/" + n + "/sts2.dll"):
				found["code"] = dir + "/" + n + "/sts2.dll"
	if found.is_empty() and depth < 2:
		for n in d.get_directories():
			found = _find(dir + "/" + n, depth + 1)
			if not found.is_empty():
				break
	return found

func _size(path: String) -> int:
	var f := FileAccess.open(path, FileAccess.READ)
	return f.get_length() if f else 0

# The pack says which engine it was made with; this port has 4.5.
func _engine(path: String) -> String:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null or f.get_length() < 100 or f.get_32() != 0x43504447:
		return "?"
	f.get_32()
	return "%d.%d" % [f.get_32(), f.get_32()]

func check() -> void:
	if leaving:
		return
	var g := _find(APP + "/game", 0)
	var sizes := {}
	for k in g:
		sizes[k] = _size(g[k])
	ready_to_go = false
	steady = steady + 2.0 if sizes == last_sizes and not sizes.is_empty() else 0.0
	last_sizes = sizes
	var missing := LIBS.filter(func(l): return not g.has(l))
	if g.has("pack") and g.has("code") and not missing.is_empty():
		game_state.text = "[color=#ffd45c]Still missing: %s. The Windows version of the game is needed.[/color]" % ", ".join(missing)
	elif g.has("pack") and g.has("code"):
		var e := _engine(g["pack"])
		if steady < 6.0:
			game_state.text = "[color=#ffd45c]Found, checking that copying has finished...  (%d MB)[/color]" % (int(sizes["pack"]) / 1000000)
		elif e != "4.5":
			game_state.text = "[color=#ff7d7d]This version of the game uses engine %s. This port needs a version made with 4.5.[/color]" % e
		else:
			game_state.text = "[color=#7ee08a]Found.[/color]"
			ready_to_go = true
	elif g.has("pack"):
		game_state.text = "[color=#ffd45c]SlayTheSpire2.pck is there. The folder data_sts2_windows_x86_64 is still missing.[/color]"
	elif g.has("code"):
		game_state.text = "[color=#ffd45c]The data folder is there. SlayTheSpire2.pck is still missing.[/color]"
	else:
		game_state.text = "[color=#ff7d7d]Not found yet[/color]"
	var mods := 0
	var m := DirAccess.open(APP + "/mods")
	if m:
		mods = m.get_directories().size()
	mods_state.text = "[color=#7ee08a]%d found[/color]" % mods if mods else "[color=#9aa7b8]None yet, you can add them later too[/color]"
	saves_state.text = "[color=#7ee08a]Found[/color]" if _has_saves(APP + "/saves", 0) else "[color=#9aa7b8]None yet. Without them you start a new profile[/color]"
	var ips := []
	for a in IP.get_local_addresses():
		if a.count(".") == 3 and not a.begins_with("127.") and not a.begins_with("0.") and not a.begins_with("169.254."):
			ips.append(a)
	footer.text = ("This PS5: " + ", ".join(ips) + ".   " if ips.size() else "") + ("Press  X  (cross)  to start the game. Copy mods and saves first if you want them now." if ready_to_go else "Waiting for the game's files.")
	footer.add_theme_color_override("font_color", Color(0.49, 0.88, 0.54) if ready_to_go else Color(0.8, 0.85, 0.92))

func _has_saves(dir: String, depth: int) -> bool:
	var d := DirAccess.open(dir)
	if d == null:
		return false
	for n in d.get_directories():
		if n.begins_with("profile") or (depth < 3 and _has_saves(dir + "/" + n, depth + 1)):
			return true
	return false
