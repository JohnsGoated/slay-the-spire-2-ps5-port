"""One picture from several. usage: sheet.py <name> <name>..."""
import sys, os; from PIL import Image
d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out", "shots"); a = [Image.open(os.path.join(d, n + ".jpg")).resize((960, 540)) for n in sys.argv[1:]]
s = Image.new("RGB", (960 * (2 if len(a) > 3 else 1), 540 * (len(a) + 1 >> 1 if len(a) > 3 else len(a))))
for i, x in enumerate(a): s.paste(x, ((i & 1) * 960, (i >> 1) * 540) if len(a) > 3 else (0, 540 * i))
s.save(os.path.join(d, "sheet.jpg"))
