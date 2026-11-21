#!/usr/bin/env python3
"""Parse BH2Game/Geometry.3D (text scene script, spec/re/fmt-geometry3d.md).
Usage: geom3d_dump.py Geometry.3D [-o OUTDIR]   (stdlib only; ADR-0007)
Writes OUTDIR/entries.tsv and one OBJ per object that has polygons.
Exit 1 if any token is left unexplained."""
import re, sys, os, argparse, collections

VPT = {'BoundingVol': 3, 'Smooth': 4, 'SmoothL': 6, 'Vertices': 3, 'Textured': 6, 'TexturedL': 8,
       'Reflected': 6, 'ReflectedL': 6, 'TxtrAlpha': 6, 'SortTxtr': 6, 'ConvertTexturedL': 8}
# command -> list of argument kinds: n=number, s=string (a following number group is counted too)
ARGS = {'Color': 3, 'SetTexture': 3, 'SetTextureInc': 2, 'RenderState': 1, 'LightDistant': 8, 'LightPoint': 9,
        'LightSpot': 13, 'LightMask': 1, 'Object': 1, 'Rotate': 3, 'Translate': 3, 'RotateInc': 3, 'Visible': 1,
        'TxtrAdjust': 3, 'TextureScale': 1, 'Instance': 1, 'InstanceBackup': 1, 'Copy': 1, 'Link': 1,
        'PolyType': 1,  # arg is a word
        'TextureMap': 5, 'Animated': 6, 'Film': 6, 'ColorKeyed': 5}  # file name counts as one arg
NOARG = {'ObjectInc', 'ObjectEnd', 'DisableTexture', 'ZBufferOn', 'ZBufferOff', 'ZBufferWritesOn',
         'ZBufferWritesOff', 'Backup', 'End'}

def tokens(text):
    # comments are skipped like unknown words by the game; stripping them is equivalent
    text = re.sub(r'/\*.*?\*/', lambda m: ' ' * len(m.group()), text, flags=re.S)
    text = re.sub(r'//[^\n]*', lambda m: ' ' * len(m.group()), text)
    return [(m.start(), m.group()) for m in re.finditer(r'\S+', text)]

def parse(text):
    tk = tokens(text); i = 0; objs = {}; cur = None; polytype = None
    texmaps = []; stats = collections.Counter(); unknown = []
    sections = [(m.start(), m.group(1).strip()) for m in re.finditer(r'/\*\*\*(.*?)\*\*\*/', text)]
    sec = lambda off: next((n for o, n in reversed(sections) if o < off), '')
    idx = -1
    def rel(k): return idx + k if k < 0 else k
    while i < len(tk):
        off, w = tk[i]; i += 1
        if w == 'POLY' and i == 1: stats['header'] += 1; continue
        if w == 'End': stats['End'] += 1; break
        if w == 'Polygon':
            n = int(tk[i][1]); i += 1; k = VPT[polytype]
            vs = [[float(x[1]) for x in tk[i + j * k:i + (j + 1) * k]] for j in range(n)]; i += n * k
            cur['items'].append((polytype, vs)); stats['Polygon'] += 1; stats['vertex_lines'] += n; continue
        if w in ARGS:
            a = [x[1] for x in tk[i:i + ARGS[w]]]; i += ARGS[w]; stats[w] += 1
            if w == 'PolyType': polytype = a[0]; assert a[0] in VPT, a[0]
            elif w == 'Object': idx = int(a[0]); objs[idx] = cur = dict(idx=idx, off=off, section=sec(off), items=[], visible=1, link=None, inst=None, xl=(0, 0, 0), copies=[], lights=[])
            elif w == 'TextureScale':  # optional 2nd number exists in 2 spots; loader ignores it
                if re.fullmatch(r'-?\d+', tk[i][1]) and tk[i + 1][1] == 'Polygon': i += 1; stats['TextureScale2'] += 1
            elif w == 'Visible': cur['visible'] = int(a[0])
            elif w == 'Translate': cur['xl'] = tuple(map(float, a))
            elif w == 'Link': cur['link'] = rel(int(a[0]))
            elif w == 'Instance': cur['inst'] = rel(int(a[0])); cur['items'] = objs[cur['inst']]['items']
            elif w == 'Copy': k = rel(int(a[0])); cur['copies'].append(k); cur['items'] = cur['items'] + objs[k]['items']
            elif w.startswith('Light'): cur['lights'].append((w, a))
            elif w in ('TextureMap', 'Animated', 'Film', 'ColorKeyed'): texmaps.append((w, a))
            continue
        if w in NOARG:
            stats[w] += 1
            if w == 'ObjectInc':
                idx += 1; objs[idx] = cur = dict(idx=idx, off=off, section=sec(off), items=[], visible=1, link=None, inst=None, xl=(0, 0, 0), copies=[], lights=[])
            if w == 'ObjectEnd': cur['end'] = off
            continue
        unknown.append((off, w))
    return objs, texmaps, stats, unknown, len(tk)

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('file'); ap.add_argument('-o', default='out/re/P1-08')
    a = ap.parse_args(); os.makedirs(a.o, exist_ok=True)
    text = open(a.file, 'rb').read().decode('latin1')
    objs, texmaps, stats, unknown, ntok = parse(text)
    with open(os.path.join(a.o, 'entries.tsv'), 'w') as t:
        t.write('idx\tsection\toffset\tend\tvisible\tlink\tinstance_of\tcopies\tpolys\tverts\tlights\ttranslate\n')
        for k, o in sorted(objs.items()):
            nv = sum(len(v) for _, v in o['items'])
            t.write('%d\t%s\t%d\t%d\t%d\t%s\t%s\t%s\t%d\t%d\t%d\t%s\n' % (k, o['section'], o['off'], o.get('end', -1), o['visible'], o['link'], o['inst'], o['copies'], len(o['items']), nv, len(o['lights']), o['xl']))
            if o['items'] and o['inst'] is None:
                with open(os.path.join(a.o, 'obj%03d_%s.obj' % (k, re.sub(r'\W+', '_', o['section']))), 'w') as f:
                    b = 1
                    for pt, vs in o['items']:
                        for v in vs: f.write('v %g %g %g\n' % tuple(v[:3]))
                        f.write('f %s\n' % ' '.join(str(b + j) for j in range(len(vs)))); b += len(vs)
    with open(os.path.join(a.o, 'texmaps.tsv'), 'w') as t:
        for w, args in texmaps: t.write(w + '\t' + '\t'.join(args) + '\n')
    print('tokens=%d objects=%d texture-decls=%d unexplained=%d' % (ntok, len(objs), len(texmaps), len(unknown)))
    print(dict(stats))
    for u in unknown[:10]: print('UNEXPLAINED', u)
    sys.exit(1 if unknown else 0)

if __name__ == '__main__': main()
