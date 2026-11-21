#!/usr/bin/env python3
"""python3 -I wav_info.py <wav-dir> <xm-dir> -> TSV for WAVs (fmt tag, ch, rate, bits, secs) and XMs (name, channels, patterns, instruments)."""
import os, struct, sys
def wav(p):
    b = open(p, "rb").read()
    assert b[:4] == b"RIFF" and b[8:12] == b"WAVE", "not RIFF/WAVE"
    i, fmt, data = 12, None, None
    while i + 8 <= len(b):
        cid, sz = b[i:i + 4], struct.unpack("<I", b[i + 4:i + 8])[0]
        if cid == b"fmt ": fmt = struct.unpack("<HHIIHH", b[i + 8:i + 24])
        if cid == b"data": data = sz
        i += 8 + sz + (sz & 1)
    tag, ch, rate, brate, align, bits = fmt
    return tag, ch, rate, bits, data, data / brate
def xm(p):
    b = open(p, "rb").read()
    assert b[:17] == b"Extended Module: "
    name = b[17:37].rstrip(b"\0 ").decode("latin1")
    ver, hsz, songlen, restart, chans, pats, inst, flags, tempo, bpm = struct.unpack("<HIHHHHHHHH", b[58:80])
    return name, ver, chans, pats, inst, songlen
if __name__ == "__main__":
    print("file\ttag\tch\trate\tbits\tdata_bytes\tsecs")
    for f in sorted(os.listdir(sys.argv[1])):
        if f.lower().endswith(".wav"):
            t = wav(os.path.join(sys.argv[1], f)); print(f, *t[:5], "%.2f" % t[5], sep="\t")
    for f in sorted(os.listdir(sys.argv[2])):
        if f.lower().endswith(".xm"):
            print(f, *xm(os.path.join(sys.argv[2], f)), sep="\t")
