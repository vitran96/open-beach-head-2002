import fs from 'node:fs';
import { ENTITY_COUNT, ENTITY_STRIDE, STATE_STRIDE, TRACE_HEADER_SIZE, TICK_PREFIX_SIZE, tickRecordSize, slotsOfKind } from '../layout.mjs';
export function open(file) {
  const fd = fs.openSync(file, 'r'); const h = Buffer.alloc(28); fs.readSync(fd, h, 0, 28, 0);
  const version = h.readUInt32LE(4), rs = tickRecordSize(version), size = fs.fstatSync(fd).size, n = (size - 28) / rs;
  const rec = Buffer.alloc(rs);
  const T = { n, version, rs,
    tick(i) { fs.readSync(fd, rec, 0, rs, 28 + i * rs); return rec; },
    ent(r, s) { const b = TICK_PREFIX_SIZE + s * ENTITY_STRIDE; return { active: r.readInt32LE(b), parent: r.readInt32LE(b + 12), x: r.readFloatLE(b + 0x5c), y: r.readFloatLE(b + 0x60), z: r.readFloatLE(b + 0x64), yaw: r.readFloatLE(b + 0x48), light: r.readUInt32LE(b + 0x80) }; },
    st(r, s) { const b = TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + s * STATE_STRIDE; return { state: r.readInt32LE(b), cd: r.readInt32LE(b + 4), cmd: r.readInt32LE(b + 0x60), life: r.readInt32LE(b + 0x64) }; },
    close() { fs.closeSync(fd); } };
  return T;
}
export { slotsOfKind };
// extra.bin: 8-byte header "BH2X" + version. v1 record = 56 B globals + pools; v2 appends 8 grenade rows (40 B each, 0x462EE0).
const POOLS = (80 + 6 + 32 + 4 + 120) * 40;
const GREN_ROWS = 8, GREN_BYTES = GREN_ROWS * 40;
export function openExtra(file) {
  const fd = fs.openSync(file, 'r'), h = Buffer.alloc(8);
  fs.readSync(fd, h, 0, 8, 0);
  const version = h.readUInt32LE(4), v2 = version >= 2;
  const rs = 56 + POOLS + (v2 ? GREN_BYTES : 0), n = (fs.fstatSync(fd).size - 8) / rs, b = Buffer.alloc(rs);
  return {
    n, rs, version,
    rec(i) { fs.readSync(fd, b, 0, rs, 8 + i * rs); return b; },
    g(r) { return { tick: r.readUInt32LE(0), shield: r.readInt32LE(28), enemy: r.readFloatLE(32), day: r.readInt32LE(44), countdown: r.readInt32LE(52), ammo: [2,3,4,5].map(k=>r.readInt32LE(k*4)) }; },
    // grenade rows of one record (null for v1 files): slot k, active flag, pos [x,y,z], vel [vx,vy,vz]
    grenades(r) {
      if (!v2) return null;
      const out = [];
      for (let k = 0; k < GREN_ROWS; k++) {
        const o = 56 + POOLS + k * 40;
        out.push({ slot: k, active: r.readInt32LE(o) === 1, pos: [0x0C, 0x10, 0x14].map((d) => r.readFloatLE(o + d)), vel: [0x18, 0x1C, 0x20].map((d) => r.readFloatLE(o + d)) });
      }
      return out;
    },
    close() { fs.closeSync(fd); },
  };
}
