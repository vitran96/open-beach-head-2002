# Renderer, Display Lists & Particle Pools (`BH2.exe`)
- Card: RD-16, RD-29   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x42A62D`, `0x42D3BD`, `0x42D5E8`, `0x42FC81`, `0x4046EB`, `0x4154B7`, `0x4232FA`; `out/re/P1-08/texmaps.tsv`, `out/re/P1-08/entries.tsv`, `spec/re/fmt-geometry3d.md`
- Status: proofread (Pass-4 SOUND, 2026-11-25; normative requirements remain in `spec/engine/renderer.md`)

## 1. DirectDraw 7 / Direct3D 7 Initialization (`0x42A62D`, `static-only`)
- Allocates 6 work buffers (two 128 KB, one 2 MB, one 1 MB, two 576 KB).
- Creates `DirectDrawCreateEx`, sets 16-bit display mode (`640x480`, `800x600`, or `1024x768`), primary + back + 16-bit Z-buffer surfaces, D3D7 HAL device (`0x463148`).
- Initial render states: `D3DRENDERSTATE_ZENABLE = 1` (7), `D3DRENDERSTATE_LIGHTING = 0` (137); camera clip near/far `10.0` (`0x41200000`) / `32700.0` (`0x46FF7800`).

## 2. Display-List Dispatch (`0x42D3BD`, `0x42D5E8`, `0x42FC81`, `static-only`)
- `render_scene_begin` (`0x42D3BD`) initializes the 32-entry opcode jump table at `0x43E670` and starts walking `Entity[0..]` via `render_next_entity_or_flush_sorted` (`0x42FC81`).
- `render_next_entity_or_flush_sorted` stops at `active < 0` (`-1`), skips `active == 0`, loads the entity's 3x3 rotation + camera-relative position and `mesh_ptr` (`entity + 0x04`), and dispatches on `*(byte *)(mesh_ptr + 3)` via `0x42D5E8`.
- After all entities are processed, if sorted/transparent polygons were queued (`0x477E38 != 0`), disables Z-writes (`D3DRENDERSTATE_ZWRITEENABLE = 0`) and flushes the `0x2000` back-to-front sorted polygon buckets, then re-enables Z-writes.

## 3. Animated Sprite Strips (`Geometry.3D` `Animated 0..5` vs `Film 0..1`)
`Geometry.3D` (`0x425391`) loads 6 `Animated` effect strips (`0x462200`, `effect_frame_to_texture_table`, `0x44AAA0`, `0x4780A0`, `0x463080`, `0x463120`) and 2 `Film` soldier pose sheets (`0x476FA0`, `0x4772DC`, 16-row stride padding; note `spec/engine/renderer.md` describes `0x476FA0` as `"unrelated to frames"`, contradicting `0x425391`/`0x4154B7`):
- **`Animated 0` (`0x462200`)**: `ExplodeVshape128x1536.t24`, 12 frames (`0..11`), used by `0x4783E0` (`pool_ground_impact_sprites_8x40B`).
- **`Animated 1` (`effect_frame_to_texture_table`)**: `ExplodeF128x2048.t24`, 16 frames (`0..15`), used by `0x477740` (`pool_flash_and_spark_sprites_32x40B`; sparks `0..15`, flashes `0..3` drawn (frame 4 is assigned on the clearing tick, before render)).
- **`Animated 2` (`0x44AAA0`)**: `ExplodeA128x4096.t24`, 32 frames (`0..31`), explosion fireball (`0x477C60`). (`spawn_unit_shatter_40` `0x4232FA` and `spawn_unit_shatter_20` `0x4237F2` clear `0x218..0x289`, spawn debris into `0x218..`, and also spawn a fireball into `0x477C60`.)
- **`Animated 3` (`0x4780A0`)**: `Fire64x2432.t24`, 38 frames (`0..37`), looping, used by `0x477560` (12 slots).
- **`Animated 4` (`0x463080`)**: `DirtHit64x640.t24`, 10 frames (`0..9`), used by `0x4495A0` (impact dirt).
- **`Animated 5` (`0x463120`)**: `Blood64x640.t24`, 10 frames (`0..9`), used by `0x478F80` (blood).
- **`Film 0..1` (`0x476FA0`, `0x4772DC`)**: `Soldiers128x29808.t24` (207f) and `Soldiers128x14256.t24` (99f) for soldiers `0x166..0x1C5`.

## 4. Twelve 40-Byte Sprite/Particle Pools (`0x4046EB`, `0x4154B7`)
| Pool Base | Count | Purpose | Lifetime / Update Rule |
|---|---|---|---|
| `0x462260` | 80 | Player & enemy bullets | Moves by `(vx, vy, vz)` per tick with Y gravity `-0.16`/tick (`0x4154B7`); deactivated on hit or terrain/range |
| `0x476E00` | 6 | Gun/cannon shells | Player cannon `400.0` speed, enemy Tank `500.0` speed; Y gravity `-0.16`/tick |
| `0x477480` | 4 | Flares | Ascends, decelerates `vy -= 2.0`, hangs at `vy = -7.5` (`-20.0` >4000) with light `i+2` |
| `0x449700` | 120 | Missile smoke | `y -= 2.0`, `scale += 0.015`, `alpha -= 0.016` (day) / `0.004` (night), 60 ticks |
| `0x447D40` | 156 | Effects (smoke/fire) | `0..119`: `scale += 0.015`, `alpha -= 0.016`, 60 ticks; `120..155`: `pos_y += vel_y + 3.0`, `vel *= (0.75, 0.85, 0.75)`, `alpha -= 0.02`, 51 ticks |
| `0x4783E0` | 8 | Ground impact | `Animated 0`, 12 frames (`0..11`), deactivates |
| `0x477740` | 32 | Flash & spark | `0..7` sparks (`Animated 1`, 16f); `8..15` muzzle flash (frames `0..3` drawn, 4 active ticks, then deactivates); `16..31` looping (`0..4`, resets to `0`) |
| `0x477C60` | 8 | Explosion fireball (`ExplodeA`) | `Animated 2`, 32 frames (`0..31`), deactivates |
| `0x477560` | 12 | Looping fire/effect sprites | `Animated 3`, 38 frames (`0..37`), loops |
| `0x462EE0` | 8 | Thrown grenades | Soldier `0x23` (`40.0` speed) and `0x29` (`20.0 + (rand >> 11)` = `20..35` speed) |
| `0x4495A0` | 8 | Impact dirt | `Animated 4`, 10 frames (`0..9`), deactivates |
| `0x478F80` | 4 | Blood splatter | `Animated 5`, 10 frames (`0..9`), deactivates |
