"""Presses buttons in the running game (test route, not a real controller), then takes a picture. usage: keys.py <picture name> <button>[:frames down[:frames after]] ..."""
import ps5, sys, io, time, subprocess, os
B = dict(cross=0x4000, circle=0x2000, square=0x8000, triangle=0x1000, up=0x10, right=0x20, down=0x40, left=0x80, options=8, l1=0x400, r1=0x800, touch=0x100000, wait=0); o = []; n = 0
for a in sys.argv[2:]: k, *t = a.split(":"); d = int(t[0]) if t else 6; u = int(t[1]) if len(t) > 1 else 24; o.append("%x %d %d" % (B[k], d, u)); n += d + u
ps5.ftp().storbinary("STOR /data/homebrew/PPSA57202/user/keys", io.BytesIO(("\n".join(o) + "\n").encode())); time.sleep(n / 60 + 1.2)
subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "shot.py"), sys.argv[1]])
