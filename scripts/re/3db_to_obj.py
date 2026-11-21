#!/usr/bin/env python3
"""Parse .3DB vehicle models (spec/re/fmt-3db.md) and write OBJ previews.
Usage: 3db_to_obj.py [-o OUTDIR] FILE.3DB...   (stdlib only; ADR-0007)
Exit 1 if any file leaves unconsumed bytes."""
import struct, sys, os, argparse, zlib

class R:
    def __init__(s, d): s.d, s.p = d, 0
    def u32(s):
        v = struct.unpack_from('<I', s.d, s.p)[0]; s.p += 4; return v
    def f32(s, n=1):
        v = struct.unpack_from('<%df' % n, s.d, s.p); s.p += 4 * n; return v if n > 1 else v[0]
    def cstr(s):
        e = s.d.index(b'\0', s.p); v = s.d[s.p:e].decode('latin1'); s.p = e + 1; return v
    def peek_one(s):  # next 4 bytes are float 1.0 (layer marker)
        return s.d[s.p:s.p + 4] == b'\x00\x00\x80\x3f'

def parse(d):
    r = R(d)
    assert r.d[:4] == b'3DBF', 'bad magic'; r.p = 4
    mats = []
    for _ in range(r.u32()):
        m = {'name': r.cstr(), 'floats': r.f32(18), 'flags': r.u32(), 'alpha': r.f32(), 'tex': [r.cstr()]}
        while r.peek_one():  # extra texture layers: float 1.0 + name
            r.p += 4; m['tex'].append(r.cstr())
        mats.append(m)
    def node(root=False):
        n = {'name': r.cstr()}
        if root:
            n['pad'] = r.u32()
        else:
            n['nv'], n['nr'], n['nf'] = r.u32(), r.u32(), r.u32()
            n['bbox'] = r.f32(6)
        n['xform'] = r.f32(24)
        if not root:
            n['pos'] = [r.f32(3) for _ in range(n['nv'])]
            n['rec'] = [(r.u32(), r.f32(3), r.f32(2)) for _ in range(n['nr'])]
            n['groups'] = []
            tot = 0
            while tot < n['nf']:
                z, cnt, mat = r.u32(), r.u32(), r.u32()
                tris = [r.u32() for _ in range(3 * cnt)]
                n['groups'].append((z, mat, tris)); tot += cnt
            assert tot == n['nf']
        n['kids'] = [node() for _ in range(r.u32())]
        return n
    root = node(True)
    return mats, root, r.p

def walk(n, depth=0):
    yield n, depth
    for k in n['kids']: yield from walk(k, depth + 1)

def write_obj(path, mats, root):
    with open(path, 'w') as o:
        base = 1; nb = 1
        for n, _ in walk(root):
            if 'pos' not in n: continue
            o.write('o %s\n' % n['name'])
            for x, y, z in n['pos']: o.write('v %g %g %g\n' % (x, y, z))
            for _, nm, uv in n['rec']: o.write('vn %g %g %g\n' % nm)
            for _, _, uv in n['rec']: o.write('vt %g %g\n' % uv)
            for _, mat, tris in n['groups']:
                o.write('usemtl %s\n' % mats[mat]['name'] if mat < len(mats) else '')
                for i in range(0, len(tris), 3):
                    c = []
                    for t in tris[i:i + 3]:
                        pi = n['rec'][t][0]
                        c.append('%d/%d/%d' % (base + pi, nb + t, nb + t))
                    o.write('f %s\n' % ' '.join(c))
            base += len(n['pos']); nb += len(n['rec'])

def write_png(path, root, W=480, H=360):
    """Wireframe preview, side (z,y) and top (x,z) views, children offset by their pivot."""
    img = bytearray(b'\xff' * (W * H * 3 * 1)); segs = []
    def line(a, b, ox, oy, sc):
        (x0, y0), (x1, y1) = a, b
        for i in range(61):
            t = i / 60; x = int(ox + (x0 + (x1 - x0) * t) * sc); y = int(oy - (y0 + (y1 - y0) * t) * sc)
            if 0 <= x < W and 0 <= y < H: img[(y * W + x) * 3:(y * W + x) * 3 + 3] = b'\x00\x00\x00'
    pts = []
    for n, _ in walk(root):
        if 'pos' not in n: continue
        t = n['xform'][9:12]; pos = [(p[0] + t[0], p[1] + t[1], p[2] + t[2]) for p in n['pos']]
        pts += pos; segs.append((n, pos))
    ext = max(max(abs(c) for p in pts for c in p), 1); sc = (min(W // 2, H) / 2 - 4) / ext
    for n, pos in segs:
        for _, _, tris in n['groups']:
            for i in range(0, len(tris), 3):
                v = [pos[n['rec'][t][0]] for t in tris[i:i + 3]]
                for a, b in ((0, 1), (1, 2), (2, 0)):
                    line((v[a][2], v[a][1]), (v[b][2], v[b][1]), W * .25, H * .5, sc)
                    line((v[a][0], v[a][2]), (v[b][0], v[b][2]), W * .75, H * .5, sc)
    raw = b''.join(b'\0' + bytes(img[y * W * 3:(y + 1) * W * 3]) for y in range(H))
    ch = lambda k, b: struct.pack('>I', len(b)) + k + b + struct.pack('>I', zlib.crc32(k + b))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('-o', default='out/re/P1-07'); ap.add_argument('files', nargs='+')
    a = ap.parse_args(); os.makedirs(a.o, exist_ok=True); bad = 0
    for f in a.files:
        d = open(f, 'rb').read(); mats, root, used = parse(d)
        nodes = [n for n, _ in walk(root)]
        print('%s: size=%d consumed=%d mats=%d nodes=%d verts=%d tris=%d %s' % (
            os.path.basename(f), len(d), used, len(mats), len(nodes) - 1,
            sum(len(n.get('pos', [])) for n in nodes), sum(n.get('nf', 0) for n in nodes),
            'OK' if used == len(d) else 'LEFTOVER'))
        bad += used != len(d)
        b = os.path.join(a.o, os.path.splitext(os.path.basename(f))[0])
        write_obj(b + '.obj', mats, root); write_png(b + '.png', root)
    sys.exit(1 if bad else 0)

if __name__ == '__main__': main()
