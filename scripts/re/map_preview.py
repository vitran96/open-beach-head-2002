#!/usr/bin/env python3
"""python3 -I map_preview.py <file> <w> <h> <outdir>  -> <outdir>/<stem>.png (gray), <stem>_color.png (false colour), <stem>_hist.tsv"""
import collections, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pnglib import write_png
f, w, h, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
d = open(f, "rb").read()
assert len(d) == w * h, (len(d), w * h)
stem = os.path.splitext(os.path.basename(f))[0]
write_png(f"{out}/{stem}.png", w, h, d, 1)
pal = bytes(b for v in range(256) for b in ((v * 97) & 255 | 64, (v * 57 + 80) & 255, (v * 151 + 30) & 255))
write_png(f"{out}/{stem}_color.png", w, h, b"".join(pal[v * 3:v * 3 + 3] for v in d), 3)
c = collections.Counter(d)
open(f"{out}/{stem}_hist.tsv", "w").write("value\tcount\n" + "".join(f"{k}\t{c[k]}\n" for k in sorted(c)))
print(stem, "distinct", len(c), "min", min(c), "max", max(c))
