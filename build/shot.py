"""Takes a picture of the running game. usage: shot.py [name] ; result: out/shots/<name>.jpg"""
import ps5, sys, time, os
D = "/data/homebrew/PPSA57202/user"; o = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out", "shots"); os.makedirs(o, exist_ok=True); n = os.path.join(o, (sys.argv[1] if len(sys.argv) > 1 else "shot") + ".jpg")
f = ps5.ftp(); import io
def names(): return ps5.ls(f, D)
if "shot.jpg" in names(): f.voidcmd("DELE " + D + "/shot.jpg")
f.storbinary("STOR " + D + "/shot", io.BytesIO(b""))
for _ in range(20):
    time.sleep(.5)
    if "shot.jpg" in names(): open(n, "wb").write(ps5.get(D + "/shot.jpg")); print(n, os.path.getsize(n)); break
else: sys.exit("no picture")
