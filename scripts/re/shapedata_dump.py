#!/usr/bin/env python3
"""Parse BH2Game/ShapeData (text collision/hit shapes, spec/re/fmt-shapedata.md).
Usage: shapedata_dump.py ShapeData [-o OUTDIR]   (stdlib only; ADR-0007)
Prints a per-object summary, writes OUTDIR/shape<N>.obj. Exit 1 on unexplained tokens."""
import re, sys, os, argparse

def parse(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    tk = text.split(); i = 0; objs = []; scale = 1.0; tr = (0.0, 0.0, 0.0); unknown = []
    while i < len(tk):
        w = tk[i]; i += 1
        if w == 'End': break
        if w == 'Object': objs.append({'parts': []}); scale = 1.0; tr = (0.0, 0.0, 0.0)
        elif w == 'Part': objs[-1]['parts'].append({'name': tk[i], 'polys': []}); i += 1
        elif w == 'ObjectEnd': pass
        elif w == 'Scale': scale = float(tk[i]); i += 1
        elif w == 'Translate': tr = tuple(float(x) for x in tk[i:i + 3]); i += 3
        elif w == 'P':
            n = int(tk[i]); i += 1
            objs[-1]['parts'][-1]['polys'].append([tuple(float(tk[i + 3 * j + c]) * scale + tr[c] for c in range(3)) for j in range(n)]); i += 3 * n
        else: unknown.append(w)
    return objs, unknown, i == len(tk) or tk[i - 1] == 'End', len(tk)

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('file'); ap.add_argument('-o', default='out/re/P1-09')
    a = ap.parse_args(); os.makedirs(a.o, exist_ok=True)
    objs, unknown, _, ntok = parse(open(a.file, 'rb').read().decode('latin1'))
    for k, o in enumerate(objs):
        P = [v for p in o['parts'] for poly in p['polys'] for v in poly]
        print('shape %d: parts=%s polys=%d verts=%d bbox=%s' % (k, [p['name'] for p in o['parts']], sum(len(p['polys']) for p in o['parts']), len(P),
              [(min(v[c] for v in P), max(v[c] for v in P)) for c in range(3)]))
        with open(os.path.join(a.o, 'shape%d.obj' % k), 'w') as f:
            b = 1
            for p in o['parts']:
                f.write('g %s\n' % p['name'])
                for poly in p['polys']:
                    for v in poly: f.write('v %g %g %g\n' % v)
                    f.write('f %s\n' % ' '.join(str(b + j) for j in range(len(poly)))); b += len(poly)
    print('tokens=%d unexplained=%d' % (ntok, len(unknown)))
    sys.exit(1 if unknown else 0)

if __name__ == '__main__': main()
