#!/usr/bin/env python3
"""python3 -I raw24_to_png.py <in> <w> <h> <out.png> [--order rgb|bgr] [--flip]
   python3 -I raw24_to_png.py --check <dir>   # verify size == W*H*3 for every t24/r24 (name rule, else 256x256)"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pnglib import write_png

def dims(name):
    ms = re.findall(r"(\d+)\.?[xX](\d+)", name)  # "Boxes128.x128" is a typo-name for 128x128
    return (int(ms[-1][0]), int(ms[-1][1])) if ms else (256, 256)

if sys.argv[1] == "--check":
    bad = 0
    for f in sorted(os.listdir(sys.argv[2])):
        if f.lower().endswith((".t24", ".r24")):
            w, h = dims(f); sz = os.path.getsize(os.path.join(sys.argv[2], f))
            ok = sz == w * h * 3
            bad += not ok
            print(f, w, h, sz, "OK" if ok else "MISMATCH %.3f" % (sz / 3.0 / w))
    print("mismatches:", bad)
    sys.exit()
a = [x for x in sys.argv[1:] if not x.startswith("--")]
src, w, h, out = a[0], int(a[1]), int(a[2]), a[3]
order = sys.argv[sys.argv.index("--order") + 1] if "--order" in sys.argv else "rgb"
d = bytearray(open(src, "rb").read()[:w * h * 3])
if order == "bgr":
    d[0::3], d[2::3] = d[2::3], d[0::3]
if "--flip" in sys.argv:
    d = b"".join(bytes(d[y * w * 3:(y + 1) * w * 3]) for y in reversed(range(h)))
write_png(out, w, h, bytes(d), 3)
