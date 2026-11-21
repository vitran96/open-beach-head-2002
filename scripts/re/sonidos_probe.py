#!/usr/bin/env python3
"""Parse Fichas/sfx/sonidos.dat (spec/re/fmt-sonidos.md); write WAVs to out/re/P1-13/.
usage: sonidos_probe.py [sonidos.dat] [outdir]"""
import array, struct, sys, wave

def parse(d):
    first = struct.unpack_from('<I', d, 0)[0]
    assert first % 4 == 0 and first >= 4, "bad first offset"
    n = first // 4
    offs = list(struct.unpack_from('<%dI' % n, d, 0)) + [len(d)]
    out = []
    for i in range(n):
        o, end = offs[i], offs[i + 1]
        assert o < end <= len(d)
        size, z1, z2, rate, bits, junk = struct.unpack_from('<6I', d, o)
        assert z1 == z2 == 0 and size == end - o - 24, "entry %d layout mismatch" % i
        out.append(dict(off=o, size=size, rate=rate, bits=bits, junk=junk, pcm=d[o + 24:end]))
    return out

def peak_rms(e):
    if e['bits'] == 16:
        a = array.array('h'); a.frombytes(e['pcm'])
    else:  # bits==0 => signed 8-bit (likely)
        a = [b - 256 if b > 127 else b for b in e['pcm']]
    return max(map(abs, a)), (sum(x * x for x in a) / len(a)) ** .5, len(a)

def main():
    src = sys.argv[1] if len(sys.argv) > 1 else 'out/assets/Fichas/sfx/sonidos.dat'
    od = sys.argv[2] if len(sys.argv) > 2 else 'out/re/P1-13'
    d = open(src, 'rb').read()
    es = parse(d)
    assert 4 * len(es) + sum(24 + e['size'] for e in es) == len(d), "coverage gap"
    for i, e in enumerate(es):
        pk, rms, ns = peak_rms(e)
        print("entry %d off=%d bytes=%d rate=%d bits=%d samples=%d dur=%.2fs peak=%d rms=%.0f"
              % (i, e['off'], e['size'], e['rate'], e['bits'], ns, ns / e['rate'], pk, rms))
        w = wave.open('%s/sonido_%d.wav' % (od, i), 'wb')
        w.setnchannels(1); w.setframerate(e['rate'])
        if e['bits'] == 16:
            w.setsampwidth(2); w.writeframes(e['pcm'])
        else:
            w.setsampwidth(1); w.writeframes(bytes((b + 128) & 255 for b in e['pcm']))
        w.close()
    print("OK: %d entries cover %d bytes" % (len(es), len(d)))

if __name__ == '__main__':
    main()
