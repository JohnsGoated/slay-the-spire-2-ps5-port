"""Takes a picture out of the player's own game (.pck): ctex.py <part of the name> <out.png>"""
import pickle, struct, sys, io; from PIL import Image
def load(name):
    p, base, fl, L = pickle.load(open('out/art/pck.pkl', 'rb')); z, s, o, g = next(e for e in L if e[1].startswith('.godot/imported/' + name))
    f = open(p, 'rb'); f.seek(o + (base if fl & 2 else 0)); b = f.read(z); assert b[:4] == b'GST2', b[:8]
    fmt, w, h, mips, pix = struct.unpack('<IHHII', b[36:52]); 
    if fmt: n, = struct.unpack('<I', b[52:56]); return Image.open(io.BytesIO(b[56:56 + n])).convert('RGBA')
    cc = {17: b'DXT1', 19: b'DXT5', 22: None}[pix]; size = ((w + 3) // 4) * ((h + 3) // 4) * (8 if pix == 17 else 16)
    hd = b'DDS ' + struct.pack('<7I44x', 124, 0x81007, h, w, size, 0, 1) + struct.pack('<2I4s5I', 32, 4, cc or b'DX10', 0, 0, 0, 0, 0) + struct.pack('<5I', 0x1000, 0, 0, 0, 0)
    if not cc: hd += struct.pack('<5I', 98, 3, 0, 1, 0)
    return Image.open(io.BytesIO(hd + b[52:52 + size])).convert('RGBA')
if __name__ == '__main__': i = load(sys.argv[1]); print(i.size); i.save(sys.argv[2])
