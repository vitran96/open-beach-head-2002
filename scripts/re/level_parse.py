#!/usr/bin/env python3
"""Parse BH2Game/Level_NN exactly like BH2.exe's loader (spec/re/fmt-level.md).
usage: level_parse.py [BH2Game dir] [out.tsv]   -- exits non-zero on any unexplained token.
The engine reads whitespace-separated tokens; a token matching no keyword is silently
skipped, which is how '//' comments work. We emulate that, then audit what was skipped."""
import glob, os, re, sys

# slot ranges (first, count) per object kind, from the loader
KINDS = {'TANK': (0x25, 12), 'APC1': (0x49, 4), 'APC2': (0x4d, 4), 'APC3': (0x51, 4),
         'JET': (0x75, 16), 'BOMBER': (0x85, 9), 'COBRA': (0x8e, 12), 'CH53': (0xb2, 8), 'C130': (0xd2, 8)}
# direction-group ranges (lo, hi inclusive): APC1/2/3 share one group
GROUPS = [('TANK', 0x25, 0x30), ('APC', 0x49, 0x54), ('JET', 0x75, 0x84), ('BOMBER', 0x85, 0x8d),
          ('COBRA', 0x8e, 0x99), ('CH53', 0xb2, 0xb9), ('C130', 0xd2, 0xd9)]
DIRS = {'North': 1, 'South': 2, 'East': 3, 'West': 4}
C130_INTS = {'passes': 'passes', 'troops1': 'troops1', 'troops2': 'troops2',
             'hdrop': 'hdrop', 'adrop': 'adrop', 'pdrop': 'pdrop', 'mdrop': 'mdrop'}
C130_CAP = {'troops1': 16, 'troops2': 16, 'hdrop': 4, 'adrop': 4, 'pdrop': 4, 'mdrop': 4}
# tokens the engine ignores although they look intentional (typos / unknown names in data)
IGNORED_OK = {'Nightime', 'Far', 'pasess', 'troops', 'troops3', 'troops4', 'troops5'}

def parse(path):
    text = open(path, 'rb').read().decode('ascii')   # ascii-only is part of the format
    assert '\r\n' in text and '\n' not in text.replace('\r\n', ''), 'expected CRLF'
    toks = []                                         # (token, is_comment_line)
    for line in text.split('\r\n'):
        ws = line.split()
        c = bool(ws) and ws[0].startswith(('//', '/*'))
        toks += [(t, c) for t in ws]
    L = dict(ammo=None, aggr=None, daytime=0, spotlight=0, crosshair=0, bombers=0, altgun=0,
             units={}, dirs={}, c130={}, ignored=[], warn=[])
    cur = None; grp = None; cls = 0; last = 0; i = 0; end = False
    def num():
        nonlocal i
        if i < len(toks) and re.fullmatch(r'[+-]?\d+', toks[i][0]):
            i += 1; return int(toks[i - 1][0]), True
        return last, False                            # scanf %d fails: value stays stale
    while i < len(toks) and not end:
        t, com = toks[i]; i += 1
        if t == 'Object':
            k = toks[i][0]; i += 1
            assert k in KINDS, (path, 'unknown object', k)
            cur = KINDS[k][0]; grp = 0 if k == 'C130' else grp
            cls = 8 if cur >= 0x8e else 4 if cur >= 0x75 else 0
            L['units'][cur] = [1, 0]                  # [active, delay]
        elif t == 'ObjectInc':
            assert cur is not None
            cur += 1; grp = None if grp is None else grp + 1
            L['units'][cur] = [1, 0]
        elif t == 'Delay':
            v, ok = num(); last = v
            L['units'].setdefault(cur, [1, 0])[1] = v; L['units'][cur][0] = 0
            if not ok: L['warn'].append('Delay without number')
        elif t in C130_INTS:
            v, ok = num()
            if ok: last = v
            else: L['warn'].append('%s without number (stale value used)' % t)
            if grp is None: L['warn'].append('%s before Object C130' % t); continue
            if t == 'passes': v = 1 if v == 0 else min(v, 127)
            else: v = min(v, C130_CAP[t])
            L['c130'].setdefault(grp, {})[t] = v
        elif t == 'alternate' or t == 'far':
            if grp is None: L['warn'].append(t + ' before Object C130'); continue
            L['c130'].setdefault(grp, {})['alternate_off' if t == 'alternate' else 'far'] = 1
        elif t == 'Ammo':
            L['ammo'] = []
            for _ in range(4):
                v, ok = num(); assert ok, (path, 'Ammo needs 4 ints'); L['ammo'].append(v)
        elif t == 'Aggression':
            L['aggr'] = []
            for _ in range(4):
                v, ok = num(); assert ok, (path, 'Aggression needs 4 ints'); L['aggr'].append(v)
        elif t == 'Bombers': L['bombers'] = 1
        elif t == 'Daytime': L['daytime'] = 1
        elif t == 'Spotlight':
            if not L['daytime']: L['spotlight'] = 1   # order dependent: only if Daytime not yet seen
        elif t == 'Crosshair': L['crosshair'] = 1
        elif t == 'AltGun': L['altgun'] = 1
        elif t == 'AltGun2': L['altgun'] = 2
        elif t == 'End': end = True
        elif t in DIRS:
            for g, lo, hi in GROUPS:
                if cur is not None and lo <= cur <= hi: L['dirs'][g] = DIRS[t]
        elif com: pass
        elif t in IGNORED_OK: L['ignored'].append(t)
        elif re.fullmatch(r'[+-]?\d+', t): pass       # number whose keyword was commented out: harmless
        else: raise AssertionError('%s: unknown token %r' % (path, t))
    assert end, path + ': no End token'
    assert ''.join(t for t, _ in toks[i:]) == '', path + ': tokens after End'
    # ObjectInc is unbounded in the engine: runs past a kind's last slot into unused/foreign slots
    stray = sorted(u for u in L['units'] if not any(lo <= u < lo + n for lo, n in KINDS.values()))
    if stray: L['warn'].append('slots outside any kind: ' + ','.join(hex(u) for u in stray))
    assert all(u < 0x28a for u in L['units']), path   # 0x28a = engine unit-table size
    assert L['ammo'] and L['aggr'], path + ': missing Ammo/Aggression'
    return L

def present(L, lo, n):  # engine counts a slot if active flag==1 or delay>0
    return [(s, L['units'][s][1]) for s in range(lo, lo + n) if s in L['units'] and (L['units'][s][0] == 1 or L['units'][s][1] > 0)]

def summarize(L):
    row = dict(ammo=L['ammo'], aggr=L['aggr'], day=L['daytime'], spot=L['spotlight'], cross=L['crosshair'],
               bombers=L['bombers'], altgun=L['altgun'])
    tot = 0
    for k, (lo, n) in KINDS.items():
        if k == 'BOMBER': continue
        u = present(L, lo, n); row['n_' + k] = len(u); row['d_' + k] = ','.join(str(d) for _, d in u)
        w = {'TANK': 10, 'APC1': 6, 'APC2': 11, 'APC3': 11, 'JET': 10, 'COBRA': 10, 'CH53': 6}.get(k)
        if w: tot += w * len(u)
        else:  # C130: sum of troops1+troops2 per present slot
            for s, _ in u:
                c = L['c130'].get(s - lo, {}); tot += c.get('troops1', 0) + c.get('troops2', 0)
    row['threat'] = tot
    row['dirs'] = ','.join('%s=%d' % kv for kv in sorted(L['dirs'].items()))
    row['c130'] = ';'.join('%d:%s' % (g, ','.join('%s=%d' % kv for kv in sorted(c.items()))) for g, c in sorted(L['c130'].items()))
    row['ignored'] = ','.join(L['ignored']); row['warn'] = ';'.join(L['warn'])
    return row

if __name__ == '__main__':
    d = sys.argv[1] if len(sys.argv) > 1 else 'out/assets/BH2Game'
    outp = sys.argv[2] if len(sys.argv) > 2 else 'out/re/P1-10/levels.tsv'
    files = sorted(glob.glob(os.path.join(d, 'Level_[0-9][0-9]')))
    assert len(files) == 99, len(files)
    rows = [(os.path.basename(f), summarize(parse(f))) for f in files]
    cols = list(rows[0][1])
    with open(outp, 'w') as o:
        o.write('level\t' + '\t'.join(cols) + '\n')
        for n, r in rows:
            o.write(n + '\t' + '\t'.join(str(r[c]).replace(' ', '') for c in cols) + '\n')
    print('OK: parsed %d levels -> %s' % (len(rows), outp))
