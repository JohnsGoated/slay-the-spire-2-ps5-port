"""Talks to the PS5 for this port. Only ever writes below /data/sts2port, /data/homebrew/<this port's app> and that app's menu pictures in /user/appmeta and /user/app.
usage: ps5.py put <local folder or file> <remote>   copy what is missing or changed, each file checked by size
       ps5.py run <payload.elf> [seconds]          send a payload to elfldr and show its log (port 5100)
       ps5.py get <remote> <local>   |   ps5.py ls <remote>"""
import ftplib, hashlib, io, json, os, posixpath, socket, sys, time
from concurrent.futures import ThreadPoolExecutor
HOST = os.environ["PS5_HOST"]; OK = ("/data/sts2port", "/data/homebrew/PPSA57202", "/user/appmeta/PPSA57202/", "/user/app/PPSA57202/sce_sys/")   # the last two: this app's own menu pictures
def ftp():
    f = ftplib.FTP(); f.connect(HOST, 2121, timeout=60); f.login(); f.voidcmd("TYPE I")
    r = f.sendcmd("SELF")          # the server otherwise shows program files unpacked, with another size
    if "disabled" not in r: r = f.sendcmd("SELF")
    assert "disabled" in r, r; return f
def ls(f, p):
    out = []
    try: f.retrlines("LIST " + p, out.append)
    except ftplib.all_errors: return None
    return {x[8]: (x[0][0] == "d", int(x[4])) for x in (l.split(None, 8) for l in out) if len(x) == 9 and x[8] not in (".", "..")}
def mkdirs(f, p):
    at = ""
    for part in p.strip("/").split("/"):
        up, at = at or "/", at + "/" + part
        if part not in (ls(f, up) or {}): f.mkd(at)
def put(local, remote):
    assert remote.startswith(OK), "outside this port's folders: " + remote
    note = os.path.join(os.path.dirname(os.path.abspath(__file__)), "uploaded.json"); seen = json.load(open(note)) if os.path.exists(note) else {}
    files = [(local, remote)] if os.path.isfile(local) else [(os.path.join(r, n), posixpath.join(remote, os.path.relpath(os.path.join(r, n), local).replace(os.sep, "/"))) for r, _, fs in os.walk(local) for n in fs]
    f = ftp(); have = {}; todo = []
    for d in sorted({posixpath.dirname(r) for _, r in files}):
        have[d] = ls(f, d)
        if not have[d]: mkdirs(f, d); have[d] = {}
    for l, r in files:
        h = hashlib.md5(open(l, "rb").read()).hexdigest() if os.path.getsize(l) < 1 << 28 else str((os.path.getsize(l), os.path.getmtime(l))); e = have[posixpath.dirname(r)].get(posixpath.basename(r))
        if not (e and e[1] == os.path.getsize(l) and seen.get(r) == h): todo.append((l, r, h))
    f.quit(); t = time.time(); total = sum(os.path.getsize(l) for l, _, _ in todo)
    def work(part):
        c = ftp(); done = {}
        for l, r, h in part:
            with open(l, "rb") as s: c.storbinary("STOR " + r, s, 1 << 20)
            got = (ls(c, posixpath.dirname(r)) or {}).get(posixpath.basename(r)); assert got and got[1] == os.path.getsize(l), (r, got); done[r] = h
        c.quit(); return done
    parts = [todo[i::4] for i in range(4) if todo[i::4]]
    with ThreadPoolExecutor(4) as ex:
        for d in ex.map(work, parts): seen.update(d)
    json.dump(seen, open(note, "w"), indent=0); print(f"{remote}: {len(todo)} sent, {len(files) - len(todo)} already there, {total / 1e6:.0f} MB in {time.time() - t:.0f} s")
def text(remote, s):
    assert remote.startswith(OK); f = ftp(); mkdirs(f, posixpath.dirname(remote)); f.storbinary("STOR " + remote, io.BytesIO(s.encode())); f.quit()
def get(remote):
    f = ftp(); b = io.BytesIO(); f.retrbinary("RETR " + remote, b.write, 1 << 20); f.quit(); return b.getvalue()
def run(elf, seconds=60, port=5100):
    with socket.create_connection((HOST, 9021), timeout=15) as s: s.sendall(open(elf, "rb").read()); s.shutdown(socket.SHUT_WR)
    end = time.time() + seconds; c = None
    while c is None and time.time() < end:
        try: c = socket.create_connection((HOST, port), timeout=2)
        except OSError: time.sleep(.3)
    if not c: return print("no log connection")
    while time.time() < end:
        c.settimeout(max(.1, end - time.time()))
        try: b = c.recv(65536)
        except OSError as e: print("\n[stopped:", type(e).__name__ + "]"); return
        if not b: print("[program ended]"); return
        sys.stdout.write(b.decode("utf8", "replace")); sys.stdout.flush()
if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf8", errors="replace"); c, a = sys.argv[1], sys.argv[2:]
    if c == "put": put(*a)
    elif c == "run": run(a[0], float(a[1]) if len(a) > 1 else 60)
    elif c == "get": open(a[1], "wb").write(get(a[0]))
    elif c == "ls":
        for n, (d, s) in sorted((ls(ftp(), a[0]) or {}).items()): print("dir " if d else f"{s:>12}", n)
