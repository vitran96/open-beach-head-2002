"""Minimal stdlib PNG writer. write_png(path, w, h, rows_of_bytes, channels)  channels: 1 gray, 3 rgb, 4 rgba."""
import struct, zlib
def write_png(path, w, h, raw, ch):
    ct = {1: 0, 3: 2, 4: 6}[ch]
    rows = b"".join(b"\0" + raw[y * w * ch:(y + 1) * w * ch] for y in range(h))
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, ct, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
