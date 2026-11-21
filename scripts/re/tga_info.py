#!/usr/bin/env python3
"""python3 -I tga_info.py <root...>  -> TSV: path,w,h,bpp,type,origin,alpha_bits,footer
   python3 -I tga_info.py --png <in.tga> <out.png>  (uncompressed/RLE 24/32 bpp -> PNG)"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pnglib import write_png

def hdr(b):
    idl, cmt, typ, cmo, cml, cmd, xo, yo, w, h, bpp, desc = struct.unpack("<BBBHHBHHHHBB", b[:18])
    return dict(idlen=idl, cmap=cmt, type=typ, cmlen=cml, cmbits=cmd, w=w, h=h, bpp=bpp,
                alpha=desc & 15, top=bool(desc & 32), footer=b[-18:] == b"TRUEVISION-XFILE.\0" if len(b) > 44 else False)

def decode(b):
    """-> (w,h,ch,raw RGB(A) top-down). Only types 2/10 with 24/32 bpp; shortcut: no colour-mapped/gray TGAs."""
    t = hdr(b); w, h, n = t["w"], t["h"], t["bpp"] // 8
    assert t["type"] in (2, 10) and n in (3, 4), t
    p = 18 + t["idlen"] + t["cmlen"] * ((t["cmbits"] + 7) // 8)
    if t["type"] == 2:
        px = b[p:p + w * h * n]
    else:
        out = bytearray()
        while len(out) < w * h * n:
            c = b[p]; p += 1
            if c & 128: out += b[p:p + n] * ((c & 127) + 1); p += n
            else: out += b[p:p + n * (c + 1)]; p += n * (c + 1)
        px = bytes(out[:w * h * n])
    px = bytearray(px); px[0::n], px[2::n] = px[2::n], px[0::n]  # BGR -> RGB
    if not t["top"]:
        px = b"".join(bytes(px[y * w * n:(y + 1) * w * n]) for y in reversed(range(h)))
    return w, h, n, bytes(px)

if __name__ == "__main__":
    if sys.argv[1] == "--png":
        w, h, n, px = decode(open(sys.argv[2], "rb").read()); write_png(sys.argv[3], w, h, px, n)
    else:
        print("path\tw\th\tbpp\ttype\torigin\talpha_bits\tfooter")
        for r in sys.argv[1:]:
            for d, _, fs in sorted(os.walk(r)):
                for f in sorted(fs):
                    p = os.path.join(d, f)
                    if f.lower().endswith((".tga",)):
                        t = hdr(open(p, "rb").read())
                        print(p, t["w"], t["h"], t["bpp"], t["type"], "top" if t["top"] else "bottom", t["alpha"], t["footer"], sep="\t")
