// Layout of the two global tables in BH2.exe, used to read per-tick traces (FT-04).
// Addresses are virtual (image base 0x400000). Confidence tags: confirmed (read from the
// code and checked), likely (spec or usage, not fully checked), guess, unresolved (no name yet).
// Evidence: spec/re/exe-map.md "Probe hook points (FT-02)" and "Table layouts (FT-04)".

export const ENTITY_BASE = 0x44abe0;   // entity table, 650 records
export const ENTITY_COUNT = 650;
export const ENTITY_STRIDE = 132;      // 0x84: imul ..,0x84 at 0x401182 and 0x405163 (verified)
export const STATE_BASE = 0x463160;    // game-state table, 650 records
export const STATE_COUNT = 650;
export const STATE_STRIDE = 124;       // 0x7C: imul ..,0x7c at 0x405175 and 0x429307 (verified, matches spec)

export const TRACE_MAGIC = 'BH2T';
export const TRACE_VERSION = 2;       // written by probe.c (its TRACE_VERSION define); v1 = no rand-caller block
export const TRACE_VERSIONS = [1, 2];  // versions decode.mjs reads
export const TRACE_HEADER_SIZE = 28;   // as tools/bh2-probe/probe.c writes it: magic, u32 version, entity stride, entity count, state stride, state count, rand seed (cursor x+y); the tick count follows from the file size
export const TICK_PREFIX_SIZE = 8;     // u32 tick, u32 rand_state
export const TICK_RECORD_SIZE = TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + STATE_COUNT * STATE_STRIDE;   // v1 record
// v2 appends u32 call count, then RAND_CALLER_SLOTS u32 return addresses of the rand() calls since the previous tick record, in call order (RAND_SLOTS in probe.c; calls beyond the slots are counted, not stored).
export const RAND_CALLER_SLOTS = 128;
export const CALLER_BLOCK_SIZE = 4 * (1 + RAND_CALLER_SLOTS);
export const tickRecordSize = (version) => TICK_RECORD_SIZE + (version >= 2 ? CALLER_BLOCK_SIZE : 0);

// Slot ranges, inclusive. First match wins. Source: exe-map.md slot table, the activation
// routine 0x4050F1 (visits 0x25..0x30, 0x49..0x54, 0x75..0x84, 0x8E..0x99, 0xB2..0xB9, 0xD2..0xD9)
// and behaviour-enemies.md (ARamp 0x55..0x60). 0x166..0x1C5 follows the later correction
// (infantry sprites) in exe-map.md, not the older "debris" label.
export const SLOT_RANGES = [
  { lo: 0x00, hi: 0x07, kind: 'light' },
  { lo: 0x15, hi: 0x16, kind: 'gun_barrel' },
  { lo: 0x1d, hi: 0x24, kind: 'small_mover' },
  { lo: 0x25, hi: 0x30, kind: 'tank' },
  { lo: 0x31, hi: 0x3c, kind: 'tank_turret' },   // tank slot + 0x0C
  { lo: 0x3d, hi: 0x48, kind: 'tank_gun' },      // tank slot + 0x18
  { lo: 0x49, hi: 0x4c, kind: 'apc1' },
  { lo: 0x4d, hi: 0x50, kind: 'apc2' },
  { lo: 0x51, hi: 0x54, kind: 'apc3' },
  { lo: 0x55, hi: 0x60, kind: 'apc_ramp' },
  { lo: 0x69, hi: 0x70, kind: 'apc_turret' },
  { lo: 0x75, hi: 0x84, kind: 'jet' },
  { lo: 0x85, hi: 0x8d, kind: 'bomber' },
  { lo: 0x8e, hi: 0x99, kind: 'cobra' },
  { lo: 0xb2, hi: 0xb9, kind: 'ch53' },
  { lo: 0xd2, hi: 0xd9, kind: 'c130' },
  { lo: 0xfa, hi: 0x125, kind: 'ground_shadow' },
  { lo: 0x126, hi: 0x165, kind: 'shot' },
  { lo: 0x166, hi: 0x1c5, kind: 'infantry' },
  { lo: 0x1c6, hi: 0x1d5, kind: 'prize' },
  { lo: 0x1d6, hi: 0x1df, kind: 'missile_flare' },
  { lo: 0x1e0, hi: 0x207, kind: 'effect' },
  { lo: 0x218, hi: 0x288, kind: 'misc_effect' },
];

// Returns the kind key of a slot, or null when no range covers it.
export function kindOf(slot) {
  const r = SLOT_RANGES.find((x) => slot >= x.lo && slot <= x.hi);
  return r ? r.kind : null;
}

// All slots of one kind key, in order.
export function slotsOfKind(kind) {
  const out = [];
  for (const r of SLOT_RANGES) if (r.kind === kind) for (let s = r.lo; s <= r.hi; s++) out.push(s);
  return out;
}

// Entity record fields. off = byte offset inside the 132-byte record.
// type: i32 | u32 | f32. Matrix is 3x3 column-basis (Col 0 = +X, Col 1 = +Y, Col 2 = +Z = -forward), not 4x4.
export const ENTITY_FIELDS = [
  { off: 0x00, type: 'i32', name: 'active', conf: 'confirmed', note: '> 0 live and drawn, 0 skipped, < 0 end-of-list marker (WinMain sets all -1; 0x425391 sets 0x08..0x13 >= 0; loader clears 0..7 and 0x14..0x217); read as active > 0' },
  { off: 0x04, type: 'i32', name: 'mesh_ptr', conf: 'confirmed', note: 'display-list opcode stream pointer (0x423D23 tints, 0x42FC81 submits to renderer)' },
  { off: 0x08, type: 'i32', name: 'field08', conf: 'confirmed', note: 'load-time-only in geometry3d_and_terrain_load (0x427225..0x427D2A)' },
  { off: 0x0c, type: 'i32', name: 'parent', conf: 'confirmed', note: 'slot index of the parent, -1 = none (reset writes -1; tested against -1)' },
  { off: 0x10, type: 'i32', name: 'link10', conf: 'confirmed', note: 'C130 drop link written in c130_state_* (0x409D51..0x40A17C) and read in 0x4154B7 on carrier hits' },
  { off: 0x14, type: 'f32', name: 'm00', conf: 'confirmed', note: '3x3 column-basis M: row 0, Col 0 (+X/right X) (0x403F76, 0x423D9D, 0x404511/45AF/464D)' },
  { off: 0x18, type: 'f32', name: 'm01', conf: 'confirmed', note: '3x3 column-basis M: row 0, Col 1 (+Y/up X)' },
  { off: 0x1c, type: 'f32', name: 'm02', conf: 'confirmed', note: '3x3 column-basis M: row 0, Col 2 (+Z/-forward X)' },
  { off: 0x20, type: 'f32', name: 'm10', conf: 'confirmed', note: '3x3 column-basis M: row 1, Col 0 (+X/right Y)' },
  { off: 0x24, type: 'f32', name: 'm11', conf: 'confirmed', note: '3x3 column-basis M: row 1, Col 1 (+Y/up Y)' },
  { off: 0x28, type: 'f32', name: 'm12', conf: 'confirmed', note: '3x3 column-basis M: row 1, Col 2 (+Z/-forward Y)' },
  { off: 0x2c, type: 'f32', name: 'm20', conf: 'confirmed', note: '3x3 column-basis M: row 2, Col 0 (+X/right Z)' },
  { off: 0x30, type: 'f32', name: 'm21', conf: 'confirmed', note: '3x3 column-basis M: row 2, Col 1 (+Y/up Z)' },
  { off: 0x34, type: 'f32', name: 'm22', conf: 'confirmed', note: '3x3 column-basis M: row 2, Col 2 (+Z/-forward Z)' },
  { off: 0x38, type: 'f32', name: 'render_pos_x', conf: 'confirmed', note: 'view/render X (0x40347E copies pos_x, applies parent/camera transform for 0x42FC81)' },
  { off: 0x3c, type: 'f32', name: 'render_pos_y', conf: 'confirmed', note: 'view/render Y (see render_pos_x)' },
  { off: 0x40, type: 'f32', name: 'render_pos_z', conf: 'confirmed', note: 'view/render Z (see render_pos_x)' },
  { off: 0x44, type: 'f32', name: 'pitch_deg', conf: 'confirmed', note: 'X-axis rotation in degrees, applied second (Z -> X -> Y, 0x40347E)' },
  { off: 0x48, type: 'f32', name: 'yaw_deg', conf: 'confirmed', note: 'Y-axis heading in degrees, applied third (Z -> X -> Y, 0x40347E)' },
  { off: 0x4c, type: 'f32', name: 'roll_deg', conf: 'confirmed', note: 'Z-axis roll in degrees, applied first (Z -> X -> Y, 0x40347E)' },
  { off: 0x5c, type: 'f32', name: 'pos_x', conf: 'confirmed', note: 'current world/local X (copied to render_pos_x in 0x40347E)' },
  { off: 0x60, type: 'f32', name: 'pos_y', conf: 'confirmed', note: 'current world/local Y' },
  { off: 0x64, type: 'f32', name: 'pos_z', conf: 'confirmed', note: 'current world/local Z' },
  { off: 0x68, type: 'f32', name: 'pitch_rate', conf: 'confirmed', note: 'deg/tick added to pitch_deg in 0x40347E' },
  { off: 0x6c, type: 'f32', name: 'yaw_rate', conf: 'confirmed', note: 'deg/tick added to yaw_deg in 0x40347E' },
  { off: 0x70, type: 'f32', name: 'roll_rate', conf: 'confirmed', note: 'deg/tick added to roll_deg in 0x40347E' },
  { off: 0x74, type: 'f32', name: 'f74', conf: 'confirmed', note: 'load-time-only in geometry3d_and_terrain_load (0x427405..0x4276DD)' },
  { off: 0x78, type: 'f32', name: 'f78', conf: 'confirmed', note: 'load-time-only in geometry3d_and_terrain_load (0x427405..0x4276DD)' },
  { off: 0x7c, type: 'f32', name: 'f7c', conf: 'confirmed', note: 'load-time-only in geometry3d_and_terrain_load (0x427405..0x4276DD)' },
  { off: 0x80, type: 'u32', name: 'light_mask', conf: 'confirmed', note: 'bit set per active light (flares) that reaches this object (behaviour-enemies.md)' },
];

// State record fields. off = byte offset inside the 124-byte record.
export const STATE_FIELDS = [
  { off: 0x00, type: 'i32', name: 'state', conf: 'confirmed', note: 'AI state number, reset to 1 at level load, set by per-kind switch' },
  { off: 0x04, type: 'i32', name: 'countdown', conf: 'likely', note: 'T04 in states.md; compared in shot code, decrement not located' },
  { off: 0x08, type: 'i32', name: 'g08', conf: 'unresolved', note: 'four references, no name' },
  { off: 0x0c, type: 'f32', name: 'vel_or_goal_a', conf: 'unresolved', note: 'heavy float use, candidate velocity; not confirmed' },
  { off: 0x10, type: 'f32', name: 'f10', conf: 'unresolved', note: 'float, no name' },
  { off: 0x14, type: 'f32', name: 'f14', conf: 'unresolved', note: 'heavy float use, candidate velocity; not confirmed' },
  { off: 0x18, type: 'f32', name: 'f18', conf: 'unresolved', note: 'zeroed by loader, float use' },
  { off: 0x1c, type: 'f32', name: 'f1c', conf: 'unresolved', note: 'zeroed by loader, float use' },
  { off: 0x20, type: 'f32', name: 'f20', conf: 'unresolved', note: 'compared against floats, no name' },
  { off: 0x2c, type: 'f32', name: 'f2c', conf: 'unresolved', note: 'subtracted twice, no name' },
  { off: 0x34, type: 'f32', name: 'goal_a', conf: 'unresolved', note: 'float vector candidate (goal point); not confirmed' },
  { off: 0x38, type: 'f32', name: 'f38', conf: 'unresolved', note: 'compared against floats, no name' },
  { off: 0x3c, type: 'f32', name: 'goal_c', conf: 'unresolved', note: 'float vector candidate (goal point); not confirmed' },
  { off: 0x40, type: 'f32', name: 'f40', conf: 'unresolved', note: 'zeroed by loader, float use' },
  { off: 0x44, type: 'f32', name: 'rate', conf: 'guess', note: 'written 24.0 in the tank block; probably a turn rate or speed' },
  { off: 0x48, type: 'f32', name: 'f48', conf: 'unresolved', note: 'zeroed by loader, float use' },
  { off: 0x4c, type: 'f32', name: 'f4c', conf: 'unresolved', note: 'zeroed by loader, float use' },
  { off: 0x50, type: 'f32', name: 'f50', conf: 'unresolved', note: 'zeroed by loader, float use' },
  { off: 0x54, type: 'f32', name: 'f54', conf: 'unresolved', note: 'zeroed by loader, float use' },
  { off: 0x58, type: 'f32', name: 'f58', conf: 'unresolved', note: 'float, no name' },
  { off: 0x60, type: 'i32', name: 'cmd', conf: 'likely', note: 'command to shot consumers (1 gun, 2 ordnance, 3 done); zeroed at reset' },
  { off: 0x64, type: 'i32', name: 'life', conf: 'likely', note: 'spawn/lifetime counter; reset writes 1' },
  { off: 0x68, type: 'i32', name: 'g68', conf: 'unresolved', note: 'few references, no name' },
  { off: 0x6c, type: 'i32', name: 'ammo', conf: 'likely', note: 'per-unit counter; APC3 volley count starts at 2, jets never write it' },
  { off: 0x70, type: 'i32', name: 'g70', conf: 'unresolved', note: 'six references, no name' },
  { off: 0x74, type: 'i32', name: 'delay', conf: 'confirmed', note: 'activation counter: 0x4050F1 subtracts 1 per tick, active and state 1 when it reaches 0' },
  { off: 0x78, type: 'i32', name: 'g78', conf: 'unresolved', note: 'two references, no name' },
];
