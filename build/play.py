"""Installs and tests this port's app on the PS5. usage: play.py state | install | eboot clr|game | launch | close | press <btn>[,..] [ms] | log [lines] | wait <seconds> <text>
Refuses to start anything while the console is in use, or while the other chat's song converter is sending files to it."""
import sys, json, time, subprocess, urllib.request, urllib.error
import ps5
A, P, T = "http://127.0.0.1:19113", ps5.HOST, "PPSA57202"; R, S = "/data/homebrew/" + T, "/data/sts2port/staging/game"
def post(u, d):
    r = urllib.request.Request(A + u, json.dumps(d).encode(), {"Content-Type": "application/json"})
    try: return urllib.request.urlopen(r, timeout=40).read().decode()[:600]
    except urllib.error.HTTPError as e: return "HTTP %d %s" % (e.code, e.read().decode()[:400])
def state(): d = json.loads(urllib.request.urlopen(A + "/api/ps5/ui/state?addr=" + P, timeout=15).read()); return {k: d.get(k) for k in ("home_screen", "running_game", "focus")}
def busy(): return "ESTABLISHED" in "".join(l for l in subprocess.run(["netstat", "-n"], capture_output=True, text=True).stdout.splitlines() if P + ":2121" in l)
def free():
    s = state(); print(s)
    if s["running_game"] or not s["home_screen"]: sys.exit("NOT DONE: the console is in use")
    if busy() and "--while-converting" not in sys.argv: sys.exit("NOT DONE: something else is sending files to the console")
def log():
    try: return ps5.get(R + "/log.txt").decode("utf8", "replace").split("\n")
    except Exception as e: return ["no log: %s" % e]
if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf8", errors="replace"); c, a = sys.argv[1], [x for x in sys.argv[2:] if x[:2] != "--"]
    if c == "state": print(state(), "files being sent:", busy())
    elif c == "install":   # the finished folder moves into place in one step, so ShadowMount+ never sees half of it
        free(); f = ps5.ftp(); assert T not in (ps5.ls(f, "/data/homebrew") or {}), "already there"; f.rename(S, R); print(sorted(ps5.ls(f, R)))
    elif c == "eboot":
        import os; e = {"clr": "clrtest", "game": "game"}[a[0]]; os.environ["MSYS_NO_PATHCONV"] = "1"
        l = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out", e + ".bin"); subprocess.run(["wsl.exe", "-d", os.environ.get("PORT_WSL", "playden-build"), "--", "cp", "/root/sts2/out/app/%s.bin" % e, "/mnt/" + os.path.abspath(l)[0].lower() + os.path.abspath(l)[2:].replace("\\", "/")], check=True); ps5.put(l, R + "/eboot.bin")
    elif c == "launch": free(); print(post("/api/ps5/app/launch", {"addr": P, "title_id": T}))
    elif c == "close": f = state()["focus"] or {}; assert f.get("title_id") == T, f; print(post("/api/ps5/app/lifecycle", {"addr": P, "action": "kill", "app_id": f["app_id"]}))
    elif c == "press": print(post("/api/ps5/pad/press", {"addr": P, "buttons": a[0].split(","), "duration_ms": int(a[1]) if len(a) > 1 else 200, "bind": True, "keep_s": 60}))
    elif c == "log": x = log(); print(len(x), "lines"); print("\n".join(l[:240] for l in x[-int(a[0] if a else 60):]))
    elif c == "wait":
        end = time.time() + float(a[0]); x = []
        while time.time() < end and not any(a[1] in l for l in x): time.sleep(3); x = log()
        print(len(x), "lines"); print("\n".join(l[:240] for l in x[-60:]))
