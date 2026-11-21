#!/usr/bin/env python3
"""Probe a Wise installer overlay: walk back-to-back raw-deflate streams (each followed by a 4-byte CRC).
python3 -I wise_scan.py <setup.exe> <start_offset> <outdir>  -> writes outdir/NNNN.bin + prints index.
shortcut: assumes streams are contiguous with a 4-byte trailer; stops at the first offset that is not a deflate stream."""
import sys, zlib
d = open(sys.argv[1], "rb").read(); off = int(sys.argv[2]); out = sys.argv[3]
n = 0
while off < len(d):
    o = zlib.decompressobj(-15)
    try:
        r = o.decompress(d[off:]); 
    except Exception as e:
        print("stop at", off, e); break
    if not o.eof: print("incomplete at", off); break
    used = len(d) - off - len(o.unused_data)
    open(f"{out}/{n:04d}.bin", "wb").write(r)
    print(n, off, used, len(r), r[:8].hex(), zlib.crc32(r) == int.from_bytes(d[off+used:off+used+4], "little"))
    off += used + 4; n += 1
