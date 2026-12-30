"""Menu pictures. art.py mine: from the user's own Steam artwork (only for their PS5). art.py release: drawn here from nothing, for the package."""
import sys, os, glob, numpy as np; from PIL import Image, ImageDraw, ImageFilter, ImageFont
W, H = 3840, 2160; O = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out", "art")
def logo(im, l, w, at):
    l = l.resize((w, round(l.height * w / l.width)), Image.LANCZOS); im = im.convert("RGBA"); s = Image.new("RGBA", im.size); s.paste((0, 0, 0, 210), at, l.split()[3])
    im = Image.alpha_composite(im, s.filter(ImageFilter.GaussianBlur(w // 45))); im.alpha_composite(l, at); return im.convert("RGB")
def mine():
    h = Image.open(O + "/hero2x.jpg").convert("RGB"); k = 1.42; h = h.resize((round(3840 * k), round(1240 * k)), Image.LANCZOS); x = 560
    top = h.crop((x, 0, x + W, h.height)); n = H - h.height; im = Image.new("RGB", (W, H)); im.paste(top, (0, 0))
    low = top.crop((0, h.height - n, W, h.height)).transpose(Image.FLIP_TOP_BOTTOM).filter(ImageFilter.GaussianBlur(60)); im.paste(low, (0, h.height))
    m = np.zeros((H, W), np.float32); y = np.arange(H)[:, None]; m[:] = np.clip((y - 1250) / (h.height - 1250), 0, 1) ** 1.3   # fades into the dark where the picture ends
    a = np.asarray(im, np.float32); a = a * (1 - m[..., None]) + np.array([13, 9, 20], np.float32) * m[..., None]; im = Image.fromarray(a.clip(0, 255).astype("uint8"))
    im.save(O + "/mine/pic0.png"); sys.path.insert(0, os.path.dirname(__file__))
    l = Image.open(glob.glob(r"C:\Program Files (x86)\Steam\appcache\librarycache\2868840\logo.png")[0]); from ctex import load
    b = load("main_menu_logo.png"); l = l.crop(l.getbbox()); logo(im, l, 1500, (190, 1270)).save(O + "/mine/pic1.png")
def noise(w, h, sx, sy, seed):   # soft clouds: several sizes of smoothed noise added up
    r = np.random.default_rng(seed); t = np.zeros((h, w), np.float32); f = 1.0; tot = 0
    for o in range(7):
        g = r.random((max(2, int(sy * 2 ** o) + 2), max(2, int(sx * 2 ** o) + 2)), np.float32); t += f * np.asarray(Image.fromarray(g).resize((w, h), Image.BICUBIC)); tot += f; f *= .55
    return t / tot
def scene(w, h, cx, seed=7):
    """An evening sky, a glow behind a tall tower, hills. Drawn at any size; cx is where the tower stands (0..1)."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32); u = x / h; v = y / h; c = cx * w / h; gy = .30
    n = noise(w, h, 3 * w / h, 5, seed); n2 = noise(w, h, 5 * w / h, 12, seed + 1); d = np.sqrt((u - c) ** 2 + ((v - gy) * 1.25) ** 2) + (n - .5) * .35
    stops = [(0, (255, 214, 130)), (.13, (246, 150, 74)), (.30, (190, 74, 70)), (.55, (92, 40, 88)), (.9, (38, 26, 66)), (1.6, (14, 12, 32))]
    p = [s for s, _ in stops]; a = np.stack([np.interp(d, p, [k[i] for _, k in stops]) for i in range(3)], -1)
    b = np.clip((n2 - .5) * 5 + .45, 0, 1)[..., None] * np.clip(d * 1.6, .1, .8)[..., None]; a = a * (1 - b * .55)
    im = Image.fromarray(a.clip(0, 255).astype("uint8")).convert("RGBA"); S = 2 if h < 1000 else 1; L = Image.new("RGBA", (w * S, h * S)); g = ImageDraw.Draw(L); q = h * S; C = cx * w * S; r = np.random.default_rng(3)
    for j, (base, amp, col) in enumerate([(.80, .10, (58, 32, 66, 255)), (.88, .08, (32, 19, 44, 255)), (.96, .05, (14, 9, 22, 255))]):
        hl = noise(w * S, 2, 4 * w / h, 0, 20 + j)[0]; pts = [(k, q * (base - amp * (hl[k] - .5) * 3)) for k in range(0, w * S, 4)]
        if j == 1:   # the tower stands between the hills
            half = lambda t: .012 + .062 * t ** 1.15; T, B = .13, .93; lv = 9
            for s_, col2 in ((-1, (22, 14, 34, 255)), (1, (40, 24, 50, 255))): g.polygon([(C, q * T)] + [(C + s_ * q * half(k / 40), q * (T + .07 + (B - T - .07) * k / 40)) for k in range(41)] + [(C, q * B)], fill=col2)
            for k in range(lv):
                t = (k / lv) ** .85; yy = T + .07 + (B - T - .07) * t; hw = half(t) * 1.22; th = .007 + .006 * t
                g.polygon([(C - q * hw, q * yy), (C + q * hw, q * yy), (C + q * hw * .86, q * (yy + th * 1.8)), (C - q * hw * .86, q * (yy + th * 1.8))], fill=(16, 10, 26, 255)); g.line([(C, q * yy), (C + q * hw, q * yy)], fill=(214, 120, 74, 255), width=max(1, int(q * .0018)))
                for m in range(2 + k // 2):
                    wx = C + q * half(t) * r.uniform(-.75, .75); wy = q * (yy + r.uniform(.03, .062)); ww = q * (.0028 + .0022 * t); g.rounded_rectangle((wx - ww, wy - ww * 2, wx + ww, wy + ww * 1.6), ww, fill=(255, 206, 110, 255))
        g.polygon([(0, q)] + pts + [(w * S, q)], fill=col)
    L = L.resize((w, h), Image.LANCZOS); glow = L.filter(ImageFilter.GaussianBlur(h / 260)); im = Image.alpha_composite(Image.alpha_composite(im, glow), L)
    e = ImageDraw.Draw(im, "RGBA")   # loose cards in the wind
    for px, py, s, an in ((-.44, .30, .030, 25), (-.30, .52, .038, -35), (.27, .22, .026, 50), (.40, .46, .042, -18), (-.21, .15, .020, 70), (.19, .62, .024, 12)):
        t = np.radians(an); q2 = [(-.7, -1), (.7, -1), (.7, 1), (-.7, 1)]; f = lambda z: [((C / S) + (px + s * z * (i * np.cos(t) - j * np.sin(t))) * h, (py + s * z * (i * np.sin(t) + j * np.cos(t)) * .8) * h) for i, j in q2]
        e.polygon(f(1), fill=(28, 17, 38, 255)); e.polygon(f(.84), fill=(226, 158, 88, 255)); e.polygon(f(.62), fill=(120, 52, 74, 255))
    a = np.asarray(im.convert("RGB"), np.float32); a += np.random.default_rng(1).normal(0, 1.6, a.shape[:2])[..., None]; return Image.fromarray(a.clip(0, 255).astype("uint8"))
def text(im, lines, size, x, y, mid=False):
    f = ImageFont.truetype("C:/Windows/Fonts/georgiab.ttf", size); s = Image.new("RGBA", im.size); g = ImageDraw.Draw(s); im = im.convert("RGBA")
    for off, col, blur in (((size * .04, size * .06), (0, 0, 0, 230), size / 14), ((0, 0), (255, 209, 102, 255), 0)):
        s = Image.new("RGBA", im.size); g = ImageDraw.Draw(s)
        for i, t in enumerate(lines): g.text((x + off[0], y + off[1] + i * size * 1.08), t, font=f, fill=col, anchor="ma" if mid else "la")
        im = Image.alpha_composite(im, s.filter(ImageFilter.GaussianBlur(blur)) if blur else s)
    return im.convert("RGB")
def dds(folder):
    """pic0.dds and pic1.dds beside the PNGs: BC7, no mipmaps. The PS5 menu only lists a background when it finds pic0.dds at install."""
    import etcpak, struct
    for n in ("pic0", "pic1"):
        im = Image.open(f"{folder}/{n}.png").convert("RGBA"); w, h = im.size; b = etcpak.compress_bc7(im.tobytes(), w, h); assert len(b) == w * h
        head = b"DDS " + struct.pack("<7I", 124, 0xA1007, h, w, w * h, 1, 1) + bytes(44) + struct.pack("<2I4s5I", 32, 4, b"DX10", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0) + struct.pack("<5I", 98, 3, 0, 1, 0)
        assert len(head) == 148; open(f"{folder}/{n}.dds", "wb").write(head + b)
def release():
    b = scene(W, H, .70); b.save(O + "/release/pic0.png"); text(b, ["Slay the", "Spire 2"], 330, 260, 1130).save(O + "/release/pic1.png")
    text(scene(1024, 1024, .5), ["Slay the Spire 2"], 112, 512, 850, True).resize((512, 512), Image.LANCZOS).save(O + "/release/icon0.png"); text(scene(1200, 1800, .5), ["Slay the", "Spire 2"], 210, 600, 1290, True).resize((600, 900), Image.LANCZOS).save(O + "/release/cover.png")
if __name__ == "__main__": globals()[sys.argv[1]](*sys.argv[2:])
