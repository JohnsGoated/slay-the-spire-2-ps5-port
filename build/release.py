"""Puts the release together: out/release/PPSA57202 without any game files, checked for that, and the zip. usage: release.py <version>"""
import os, shutil, subprocess, sys, json, zipfile, hashlib
H = os.path.dirname(os.path.abspath(__file__)); R = os.path.normpath(os.path.join(H, "..")); A = os.path.join(R, "out", "app-game"); O = os.path.join(R, "out", "release"); T = os.path.join(O, "PPSA57202"); J = os.path.join; V = sys.argv[1]
if os.path.exists(O): shutil.rmtree(O)
os.makedirs(T); shutil.copy2(J(R, "out", "game.bin"), J(T, "eboot.bin"))
shutil.copytree(J(A, "clr", "shared"), J(T, "clr", "shared"), ignore=shutil.ignore_patterns("*.pdb", "*.xml")); shutil.copytree(J(A, "clr", "icu"), J(T, "clr", "icu")); shutil.copy2(J(A, "clr", "ps5host.conf"), J(T, "clr", "ps5host.conf"))
shutil.copy2(J(A, "clr", "trophy_relay.elf"), J(T, "clr", "trophy_relay.elf")); shutil.copytree(J(R, "port", "setup"), J(T, "setup"), ignore=shutil.ignore_patterns(".godot", "*.uid", "*.import")); shutil.copytree(J(A, "sce_module"), J(T, "sce_module"))
os.makedirs(J(T, "sce_sys")); p = json.load(open(J(A, "sce_sys", "param.json"))); p["downloadDataSize"] = 1024; json.dump(p, open(J(T, "sce_sys", "param.json"), "w", newline="\n"), indent=2); [shutil.copy2(J(R, "port", "release", n), J(T, "sce_sys", n)) for n in ("icon0.png", "pic0.png", "pic1.png")]   # drawn by build/art.py, not the game's art
sys.path.insert(0, H); import art; art.dds(J(T, "sce_sys"))   # the PS5 menu only takes a background in from pic0.dds, at install
for d, t in (("game", "Put your own copy of the game here: everything that is in Steam/steamapps/common/Slay the Spire 2 on your PC."), ("mods", "Put your mods here. Steam Workshop mods: everything that is in Steam/steamapps/workshop/content/2868840 on your PC. Mods in the game folder's own mods folder come along with the game."), ("saves", "Your saves. To bring your progress from the PC, put the folder %APPDATA%\\SlayTheSpire2\\steam here, or the numbered folder in it."), ("user", "The game keeps mod settings and statistics here.")):
    os.makedirs(J(T, d)); open(J(T, d, "readme.txt"), "w", newline="\r\n").write(t + "\n")
for f in ("README.md", "THIRD_PARTY.md", "LICENSE"):
    if os.path.exists(J(R, "port", "release", f)): shutil.copy2(J(R, "port", "release", f), J(O, f))
G = r"C:\Program Files (x86)\Steam\steamapps\common\Slay the Spire 2"; mine = {hashlib.sha256(open(J(d, f), "rb").read()).digest(): J(d, f) for d, _, fs in os.walk(G) for f in fs if os.path.getsize(J(d, f)) < 5e7}
for w in (b"Esoteric Software", b"spine::Skeleton", b"FMOD_Studio_System_Create\0FMOD"):       # neither library may be in the program
    if w in open(J(T, "eboot.bin"), "rb").read(): sys.exit("NOT DONE: %r is in the program" % w)
n = 0; bad = []
for d, _, fs in os.walk(O):
    for f in fs:
        n += os.path.getsize(J(d, f)); b = open(J(d, f), "rb").read(); h = hashlib.sha256(b).digest()
        if h in mine: bad.append((J(d, f), mine[h]))
print("%.0f MB, files that are also in the game: %s" % (n / 1e6, bad or "none")); z = J(R, "out", "Slay-the-Spire-2-PS5-%s.zip" % V)
with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as q:
    for d, _, fs in os.walk(O):
        for f in fs: q.write(J(d, f), os.path.relpath(J(d, f), O))
print(z, "%.0f MB" % (os.path.getsize(z) / 1e6))
