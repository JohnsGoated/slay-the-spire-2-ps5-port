"""Test mode on the PS5: probe.py on [seed] [ENV=value]... puts the frame probe in; saves go to /app0/test, never the player's. probe.py off takes it out again."""
import ps5, sys, os, io, time
H = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out"); A = "/data/homebrew/PPSA57202"; f = ps5.ftp(); args = open(os.path.join(H, "app-game", "args.txt")).read()
if sys.argv[1] == "on":
    ps5.put(os.path.join(H, "probe"), A + "/mods/PerfProbe"); V = time.strftime("%H%M%S"); args += "PS5_TEST_PROFILE=%s\n" % V + ("AUTOSLAY=%s\n" % sys.argv[2] if len(sys.argv) > 2 else "") + "".join(x + "\n" for x in sys.argv[3:])
    ps5.put(os.path.join(H, "settings-now.save"), A + "/test/%s/saves/settings.save" % V)
elif "PerfProbe" in ps5.ls(f, A + "/mods"): f.rename(A + "/mods/PerfProbe", "/data/sts2port/test/PerfProbe%d" % len(ps5.ls(f, "/data/sts2port/test")))
f.storbinary("STOR " + A + "/args.txt", io.BytesIO(args.encode())); print(args.split("\n"))
