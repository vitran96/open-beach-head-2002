# BH2.exe subsystem map (P1-15)
- Card: P1-15   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2Game/BH2.exe` (REA / Ghidra 12.2, addresses are virtual addresses, image base 0x400000); `bh2.ews` strings
- Status: draft (updated incrementally; see "Revision log")

Read `exe-overview.md` first. **Key discovery for loaders: `Geometry.3D`, `ShapeData` and every `Level_NN` file are plain text, parsed with `fscanf`-style keyword + numbers reading** (not binary). `BeachheadIn`/`BeachheadOut` are text too. Only the textures (`.t24`/`.r24`), heightmaps (`.hmap`/`.mmap`) and `.wav` are binary.

## Architecture in one paragraph
Single-threaded Win32 program. `WinMain` (0x40101D) creates a window, initialises DirectDraw 7 + Direct3D 7 + DirectSound, loads everything from the text/binary files once, then runs a message-pump loop: each iteration handles one pending keyboard message, polls the mouse, then (if the frame limiter says a tick passed, at least 29 ms, about 34 ticks per second) runs one **game tick = input -> world update -> render -> HUD -> flip**. All motion constants are per tick (no delta-time), so a reimplementation must run the simulation at a fixed tick rate to match (34.5 Hz under Wine, 32 Hz on Windows; ours is 32, SPEC-GAME-049). State lives in fixed-size global tables (no malloc per entity): one big entity table plus several small pools (bullets, shells, tracers, smoke, debris).

## Subsystem table
| Subsystem | Address(es) | Description (own words) | Covered by |
|---|---|---|---|
| CRT entry | 0x430C30 | MSVC start-up, calls WinMain | - |
| WinMain / main loop | 0x40101D | window + class, init sequence, key handling, mouse-look, per-tick call chain, shutdown | this file, `behaviour-player.md` |
| Config read (`BeachheadIn`) | 0x429058 | opens the file, reads six integers, derives three option flags and the screen-size-dependent centre/height values | `fmt-misc.md` |
| Result write (`BeachheadOut`) | 0x4291B5 | writes two integers on exit | `fmt-misc.md` |
| Memory pools alloc, DirectDraw/D3D init | 0x42A62D | allocates six big work buffers (128 KB x2, 2 MB, 1 MB, 576 KB x2), creates DDraw7/D3D7 HAL device, primary + back + Z surfaces, viewport, render states, camera clip values | `exe-overview.md` |
| Sound loader + DirectSound init | 0x42AC3C | creates DirectSound, loads each named `.wav` into one or more secondary buffers (several copies for fast-fire sounds) | `fmt-audio.md` |
| **Heightmap / material map loader + Geometry.3D parser** | 0x425391 | one function ~14 KB: shows "LOADING", reads `HMap1501x1501.hmap` and `MMap1501x1501.mmap`, then parses `Geometry.3D` (text) into display objects, textures (via `TextureMap` lines -> `.t24`/`.r24` loads + RGB conversion), lights, animation films | `fmt-terrain-maps.md`, `fmt-t24.md`, (model/3D-text spec of P1-12/13) |
| **ShapeData (collision shapes) parser** | 0x428DC3 | text parse of `ShapeData`: per object type a list of named parts, each a list of convex polygons `P n` + `n` XYZ lines; builds the polygon tables used by the hit test. Also supports `Scale` and `Translate` lines | `fmt-misc.md` |
| **Level loader** | 0x429201 | resets all game state, builds the level file name, parses the `Level_NN` text, fills entity slots, counts enemy "strength" | `fmt-level.md` (model/level loader agent) |
| Hit test: segment vs shape polygons | 0x423D9D | transforms a bullet segment into an object's local space and tests it against that object's shape polygons; returns the index of the part that was hit (or -1) and the hit distance | `behaviour-weapons.md` |
| Spawn explosion / debris | 0x4232FA | spawns N debris/fire sprites at a position when something dies | `behaviour-enemies.md` |
| Per-tick calls (called from WinMain in this order) | 0x403CA9, 0x403D26, **0x4051C8**, **0x4154B7**, **0x4021C4**, 0x402A1C, then (sound flag) 0x424AEF, then 0x4050F1 | 0x4051C8 (about 64 KB) = enemy AI, spawning, movement and enemy fire; 0x4154B7 (about 33 KB) = player shots, projectile motion, hit tests, kills, prizes; 0x4021C4 = scene draw call setup, HUD meters, win/lose detection and level advance; 0x402A1C = HUD text; 0x4050F1 = counters | `behaviour-*.md` |
| HUD text | 0x402A1C | GDI text on the back buffer: `SHIELD n`, `ENEMY n`, `AMMO n`, `Level n`, `FLARES n` (flares only at night) | `behaviour-player.md` |
| Entity orientation helpers | 0x403EC6, 0x404511, 0x4045AF, 0x40464D | reset an entity's rotation matrix to identity; rotate it around X / Y / Z by its stored angle | - |
| Math wrappers | 0x430384 (sin), 0x430434 (cos), 0x4305E4 (asin), 0x4306B4 (acos), 0x430784 (sqrt), 0x430130 (fabs), 0x430230 (random int) | C-runtime math and PRNG (`rand`-style, 15 bits) | - |
| CRT file I/O helpers | 0x430B30 (fopen), 0x430920 (fscanf-like), 0x430940 (fclose), 0x4309C0 (fread), 0x430B90 (calloc), 0x4302D0 (sprintf) | used by every text parser | - |
| 24-bit pixel converters | 0x42FEBA (to RGB555), 0x42FEFF (to RGB565), 0x42FF44 (to 8-bit grey), 0x42FE95 (copy) | texture upload helpers | `fmt-t24.md` |
| Renderer | D3D7 calls through COM vtables inside 0x4021C4 / 0x4051C8 / 0x4050F1 and the 0x42F0E1..0x42FFC0 helpers | immediate-mode draw of objects, terrain, particles; camera clip start/end values come from 0x42A62D | follow-up cards |
| Input | in 0x40101D | keys: see below; mouse delta from cursor position, clamped to +-320 x +-240 around centre | `behaviour-player.md` |
| Save/load, score table | **not in BH2.exe** | handled by `bh2.ews` (menu) through `.\SAVE\*.sav` and `BH2002.ini` | `menu-flow.md` |
| Menu/state machine | **not in BH2.exe** | in `bh2.ews`; BH2.exe only has a tiny run-state (value 3 = running; ESC sets 1 = quit) | `menu-flow.md` |

### Asset loader address per format (acceptance list)
| Format | Loader | Notes |
|---|---|---|
| `Geometry.3D` text scene | 0x425391 | keywords listed below |
| `ShapeData` text | 0x428DC3 | |
| `Level_NN` text | 0x429201 | |
| `BeachheadIn` / `BeachheadOut` | 0x429058 / 0x4291B5 | |
| `.hmap` heightmap (1501x1501, 1 byte per sample) | 0x425391 (first part) | terrain height lookup at runtime: index = x + z * 1501 (0x5DD) |
| `.mmap` material/colour map | 0x425391 | |
| `.t24`, `.r24` textures | 0x425391 via `TextureMap` | converted to 16-bit surfaces by 0x42FEBA / 0x42FEFF |
| `.wav` | 0x42AC3C | |
| `.3DB` models (`vehicles/`) | **not in BH2.exe** (menu only) | game uses the text `Geometry.3D` meshes |
| `.tga`, `.xm`, `sonidos.dat`, `.ini`, `.sav` | **not in BH2.exe** | `bh2.ews` |

### Keyword grammar seen by the parsers (names only; field details belong to the format specs)
- `Geometry.3D` first token `POLY`; keywords: `Object n`, `ObjectInc`, `ObjectEnd`, `End`, `Polygon n`, `PolyType` (Smooth, SmoothL, Textured, TexturedL, Reflected, ReflectedL, TxtrAlpha, SortTxtr, ConvertTexturedL), `BoundingVol`, `Vertices`, `Color r g b`, `SetTexture a b c`, `SetTextureInc`, `DisableTexture`, `RenderState` (`ZBufferOn/Off`, `ZBufferWritesOn/Off`), lights (`LightDistant`, `LightPoint`, `LightSpot`, `LightMask`), transforms (`Rotate`, `Translate`, `RotateInc`, `Scale`), `Visible`, `TxtrAdjust`, `TextureScale`, `Backup`, `Instance`, `InstanceBackup`, `Copy`, `Link`, `TextureMap file idx bpp w h`, `Animated`, `Film`, `ColorKeyed`.
- `ShapeData`: `Object`, `Part name`, `P n` + n vertex lines, `ObjectEnd`, `End`, `Scale`, `Translate`.
- `Level_NN`: `//` and `/* */` comments, `Ammo a b c d`, `Aggression a b c d`, `Daytime`, `Spotlight`, `Crosshair`, `AltGun`, `AltGun2`, `Bombers`, `Object TANK|APC1|APC2|APC3|JET|BOMBER|COBRA|CH53|C130`, `ObjectInc`, `Delay n`, `passes`, `alternate`, `far`, `troops1`, `troops2`, `hdrop`, `adrop`, `pdrop`, `mdrop`, `North|South|East|West`, `End`. (`AltCannon`/`Artillery` appear only in comments.)

### Entity table (what later cards need to know)
The game keeps one table of 650 (0x28A) entities, 132 bytes each (base 0x44ABE0: active flag, parent link, 3x3 orientation, previous and current position, angles), and a parallel table of 124-byte "game state" records (base 0x463160: state/animation counter, hit points, delay, velocity). Slot ranges are fixed by type (hex index, inclusive-exclusive):

| Slots | Meaning | Count |
|---|---|---|
| 0x00-0x07 | lights (scene lights) | 8 |
| 0x15-0x16 | player gun barrels (left/right) | 2 |
| 0x1D-0x22, 0x23-0x24 | brass `Shell..Shell8` casings (MG `0x1D-0x22`, pistol `0x23-0x24`) | 6 + 2 |
| 0x25-0x30 | TANK | 12 |
| 0x31-0x3C | TANK turret (child of tank slot - 0x0C) | 12 |
| 0x3D-0x48 | TANK gun / barrel children | 12 |
| 0x49-0x4C / 0x4D-0x50 / 0x51-0x54 | APC1 (basic) / APC2 (gun turret) / APC3 (missile turret) | 4 each |
| 0x55-0x60 | `ARamp` (APC rear ramps) | 12 |
| 0x61-0x68, 0x69-0x6C, 0x6D-0x70 | APC turret parts (bases, APC2 guns, APC3 pods) | 8 + 4 + 4 |
| 0x71-0x74 | `Radar` (APC radar) | 4 |
| 0x75-0x84 | JET (fighter) | 16 |
| 0x85-0x8D | BOMBER | 9 |
| 0x8E-0x99 | COBRA attack helicopter | 12 |
| 0xB2-0xB9 | CH53 transport helicopter | 8 |
| 0xD2-0xD9 | C130 transport plane | 8 |
| 0xFA-0x125 | ground shadows | 44 |
| 0x126-0x165 | `Parachute` / `Parachutes` carriers (C130 paratrooper & crate drop carriers) | 64 |
| 0x166-0x1C5 | infantry sprites (96 soldier slots) | 96 |
| 0x1C6-0x1D5 | prizes (`0x1C6-0x1D4` crates; `0x1D5` unused) | 16 |
| 0x1D6-0x1DF | player missiles (`0x1D6-0x1D7`) and APC3 rockets (`0x1D8-0x1DF`) | 10 |
| 0x1E0-0x207 | Cobra `ROCKETS` (`0x1E0-0x1EF`) and Jet/Bomber `BOMBS` (`0x1F0-0x207`) | 40 |
| 0x218-0x288 | misc effect sprites | 113 |
The slot ranges come from the level loader's `Object` handling and the 0x4154B7 loops (confidence: likely; the roles of 0x1D-0x24, 0x69-0x70, 0x1D6-0x207, 0x218+ are inferred from usage, not names).

### Follow-up deep-dive cards (Phase 1.5 / 2)
1. **FU-1** Geometry.3D grammar, exact field order per keyword (0x425391, 0x42540B..0x428A7E): needed by the model loader.
2. **FU-2** Renderer: which D3D7 calls per frame, vertex format, texture formats, fog/lighting states (0x4021C4, 0x4051C8, 0x4050F1, 0x42F0E1..0x42FFC0). Question: can we reproduce it with raylib's fixed-function-style rlgl.
3. **FU-3** Terrain draw: how the 1501x1501 height map and `TerrainClose/Far` textures are tiled and which LOD distance is used (0x4051C8 region).
4. **FU-4** Enemy AI per type (0x4154B7 loops at 2978-3190 lines of the decompile: jets, cobras, CH53, C130, APC, tanks): fire timing.
5. **FU-5** Level `Delay`/`ObjectInc` semantics: how Delay values schedule spawns (0x429201 + the per-type loops).
6. **FU-6** Camera/crosshair math: mouse sensitivity formula and `A` key tight/loose (0x40101D).
7. **FU-7** Sound mapping: which event triggers which `.wav`, volume/pan rules (0x42AC3C + SFX calls in 0x4154B7).
8. **FU-8** `bh2.ews` exit-code protocol and save format (`.sav`).

### Follow-up status (WP-F, 2026-11-22)
FU-5 closed -> `spec/game/spawning.md`; FU-4 -> `spec/game/enemy-ai.md` (state numbering uncertain); FU-6 -> `spec/game/camera-input.md`; FU-3 -> `spec/engine/terrain.md` (partial); FU-7 -> `spec/engine/audio.md` (partial); FU-2 -> `spec/engine/renderer.md` (least complete). Slot table above updated: slots `0x166-0x1C5` are the 96 infantry sprites, `0xFA-0x125` are ground shadows, and `0x126-0x165` are `Parachute`/`Parachutes` carriers (C130 paratrooper & crate drop carriers).

## Open questions
- `BeachheadIn`: resolved, see `menu-flow.md` (level, width, MouseInvert, MouseMode, Fx, 16). BH2.exe reads the 3rd and 4th as the `A`-key and `R`-key variables (possible swap vs the menu names).
- Score: BH2.exe has no points counter; the score is the level reached (`behaviour-scoring.md`).
- Purpose of the 28 call sites in the Geometry parser that Ghidra could not resolve (indirect calls: D3D COM vtable).

## Revision log
- 2026-11-22: v0 (WinMain, loaders, slot map).
- 2026-11-22: v1 (BeachheadIn/Out mapping, enemy AI function 0x4051C8 identified, game-end logic in 0x4021C4, behaviour-*.md written).

## Probe hook points (FT-02)
Probed in REA (Ghidra 12.2, sha256 0860509c...8768, x86 PE). All addresses are virtual, image base 0x400000. "xref" = REA `xrefs` result; "asm" = `procedure_assembly` of WinMain 0x40101D.

| Address | What | How found |
|---|---|---|
| 0x47B218 | IAT slot of `GetTickCount` (KERNEL32) | Import directory row gives IAT RVA 0x7B218; `read_bytes` at the slot returns 0x0007B2A8, the matching hint/name RVA. Single xref, from 0x401E2D. |
| 0x47B288 | IAT slot of `GetCursorPos` (USER32) | Import directory IAT RVA 0x7B288; xrefs from 0x401149 (init) and 0x4018B4 (per-tick input). Both are `CALL [0x47B288]` in asm. |
| 0x47B27C | IAT slot of `PeekMessageA` (USER32) | Import directory IAT RVA 0x7B27C; single xref, from 0x401387 (message pump top). The call is `PeekMessageA(&msg 0x476DE0, 0,0,0, PM_REMOVE)` and its return value is not tested. For `WM_KEYDOWN` (0x100) the pump calls TranslateMessage (IAT 0x47B278) at 0x4013A2 and then **GetMessageA** (IAT 0x47B274) at 0x4013B3; the key switch at 0x4013B9 reads the low byte of wParam of that second message, so the game sees the translated character (`'p'` 0x70, Esc 0x1B), not the virtual key. The mouse button is latched from `msg.message` 0x201/0x202 into 0x4478DC (0x4018BA..0x4018DB). A probe that fakes input must handle GetMessageA too (proof-read 2026-11-24). |
| 0x401E2D | The only `GetTickCount` call site, in WinMain 0x40101D | asm: `CALL dword ptr [0x0047b218]` at 0x401E2D, result stored at 0x44AB20. Function = WinMain. |
| 0x401E17-0x401E64 | Per-tick frame wait (the only wait in the loop) | asm. Runs only when the limiter word at 0x43B074 equals 1; that word is `01 00` in the data section and nothing in the code ever writes it (its only reference is this read at 0x401E17), so the wait is always on. Loop at 0x401E2D: read time, subtract last-accepted time 0x44AB24, if the difference is above 0x1C (28) ms, store the new time as last, set the flag 0x4630AC and exit; otherwise repeat. |
| 0x401878 | Pause gate for the whole tick block | asm: word 0x4478F0 compared with 3; `JG 0x402070` skips the tick when it is above 3. The key character `'p'` (0x70, not a virtual key) toggles it with XOR 4, so values 4-7 are paused. Keys 0x1B (Esc) set 0x462230 instead, which is the run-loop variable. |
| 0x401E66-0x40206B | Once-per-tick call chain | asm, straight-line, no backward jumps: 0x403CA9, 0x403D26, 0x4051C8, 0x4154B7, 0x4021C4, 0x402A1C, optional 0x424AEF (flag 0x43B07C), counters, then 0x4050F1. |
| **0x40206B** | **Best once-per-tick hook: `CALL 0x4050F1` (last call of the chain)** | asm. Reached only by fall-through from an unpaused tick. Put the hook immediately before this call. |
| 0x402070 | Return address of the 0x4050F1 call | asm. Not exclusive to unpaused ticks: the pause gate at 0x401878 also jumps here. Do not hook here for once-per-tick. |
| 0x430220 | Seeder (C `srand`-like): stores its argument in 0x43B924 | Pseudocode. Only xref: 0x40115C in WinMain, which passes `GetCursorPos` x + y (cursor pixel sum, from 0x401149). It is not time-based. |
| 0x430230 | `rand` (C-runtime, returns 0..0x7FFF) | Pseudocode: `seed = seed * 0x343FD + 0x269EC3; return (seed >> 16) & 0x7FFF`, the usual MSVC LCG. Called at 0x401680 for the `B` key path. |
| 0x43B924 | RNG state (32-bit global) | xrefs: 0x430224 (store in the seeder), 0x430230-0x43024C (read-modify-write in `rand`). Only the seeder and `rand` touch it. |
| 0x44ABE0 | Entity table base: 650 (0x28A) entries, stride 0x84 (132) bytes | Stride from the index math in the WinMain reset loop (0x401176-0x4011A5, `IMUL ..., 0x84`). Active flag at entry +0 (WinMain sets every slot to -1; see the field table: -1 is an end-of-list marker, not just 'inactive'). 38 xrefs; the level loader 0x429201 writes it (xref 0x4293EA). |
| 0x463160 | State record table base: 650 entries, 124 bytes each (stride verified in FT-04: imul 0x7C at 0x405175 and 0x429307) | 12 xrefs, including 0x42930A inside the level loader 0x429201. The 124-byte stride is verified (`imul ,0x7c` at 0x429307 inside a 650-slot loop, and at 0x405175). |
| 0x429201 | Level loader: resets game state, fills entity slots | Holds the writes to both tables above (0x42930A, 0x4293EA). Already in the subsystem map. |

**Answer to 2 (catch-up?):** no catch-up. The wait compares against the last accepted time and then stores the current time (not last + 29 ms), so a late tick is not made up. The loop runs one tick per outer message-pump iteration, and the next wait starts from the current time. Evidence: 0x401E2D-0x401E64 sets `0x44AB24 = now` when it passes.

**Rand seeding:** the only seed is `srand(GetCursorPos.x + GetCursorPos.y)` at 0x40115C, once at start-up, before the level load. The seed is the mouse cursor position, not `time`. There is no reseed per level or per tick.

Resolved by the proof-read: the limiter word 0x43B074 has no writer, the wait is always on; the 124-byte state stride is verified. Open: the exact rule for what the CRT rand sees between the seeder (0x40115C) and tick 0 (no rand call found in the level-load code scanned; sound and DDraw init not scanned).

## Table layouts (FT-04)
Code: `tools/trace/layout.mjs` (offsets, kinds, tags) and `tools/trace/decode.mjs` (reads a per-tick `ticks.bin`). Sources: the instructions that index both tables, read with objdump (no REA session was opened).

- **Strides verified:** entity 132 bytes (`imul ,0x84` at 0x401182 in the WinMain reset loop and 0x405163 in the activation routine). State 124 bytes (`imul ,0x7c` at 0x405175 and 0x429307 in the level loader). Both match the spec; no other value is used.
- **Base addresses:** entity 0x44ABE0, state 0x463160, 650 records each. Reset values written by the level loader (0x429201) for every slot: state = 1, delay = 0, CMD = 0, life = 1, movement fields = 0.
- **Activation (0x4050F1, confirmed):** visits 0x25..0x30, 0x49..0x54, 0x75..0x84, 0x8E..0x99, 0xB2..0xB9, 0xD2..0xD9. For an inactive slot it subtracts 1 from the state's delay field (+0x74); at 0 it sets the entity active flag and state = 1.
- **Matrix is 3x3 column-basis, not 4x4 (`confirmed`, `0x403F76`, `0x423D9D`, `0x404511`, `0x4045AF`, `0x40464D`, `0x40347E`):** the reset writes identity at `+0x14`, `+0x24`, `+0x34` (9 floats from `+0x14` to `+0x34`). `0x403F76` (`entity_apply_parent_transform`) and `0x423D9D` transform column vectors `M * v_local`, where `Col 0 = [+0x14, +0x20, +0x2C] = +X/right`, `Col 1 = [+0x18, +0x24, +0x30] = +Y/up`, `Col 2 = [+0x1C, +0x28, +0x34] = +Z` (so **`+forward = -Col 2`**, matching `SPEC-ENGINE-001` at `yaw = +90°`). `0x404511` (`R_x * M`), `0x4045AF` (`R_y * M`), and `0x40464D` (`R_z * M`) left-multiply `M`, and `0x40347E` left-multiplies `Cam^T * M`.
- **Dump check (`N1-12` closed):** `tools/trace/layout.mjs` originally had 12 confirmed, 4 likely, 5 guess, 9 unresolved for the entity table. After resolving matrix order (`+0x14..+0x34`), `render_pos_x/y/z` (`+0x38..+0x40`), `pos_x/y/z` (`+0x5C..+0x64`), `pitch_rate/yaw_rate/roll_rate` (`+0x68..+0x70`), `link10` (`+0x10`), and load-time-only fields (`+0x08`, `+0x74..+0x7C`), all **30 named entity fields are `confirmed`** (zero `unresolved`, zero `guess`); state has 27 named fields (2 confirmed, 4 likely, 1 guess, 20 unresolved).
- **Slot kinds:** `kindOf(slot)` in `layout.mjs` lists the ranges from the table above, plus the activation ranges and ARamp 0x55..0x60. Later correction: 0x166..0x1C5 are infantry sprites, not debris.

### Entity record (132 bytes, base 0x44ABE0 + 0x84 x slot)
| Off | Type | Name | Tag | Meaning (own words) |
|---|---|---|---|---|
| +0x00 | i32 | active | confirmed | above 0 = live and drawn, 0 = skipped, below 0 = end-of-list marker. WinMain sets every slot to -1; `0x425391` sets `0x08..0x13` (`Sky`, `Terrain`, `Mount`) `>= 0` (`0x40327F` toggles `8..9` between `1` and `0`); the level loader clears `0..7` and `0x14..0x217` to `0`, leaving `0x218..0x289` at `-1`. `0x40347E` stops only on `== -1` (0x403494) and updates only `active == 1` (0x4034AA); `0x42FC87` tests the signed low byte. Only `0`, `1` and `-1` are ever stored by immediates, so reading it as `active > 0` is equivalent in practice |
| +0x04 | i32 | mesh_ptr | confirmed (static-only: BH2.exe @ 0x423D23, 0x42FC81) | pointer to display-list opcode stream; 0x423D23 tints vertices, 0x42FC81 submits to renderer |
| +0x08 | i32 | field08 | confirmed (load-time-only: BH2.exe @ 0x425391) | referenced only during `geometry3d_and_terrain_load` (`0x427225..0x427D2A`); never read during simulation or render |
| +0x0C | i32 | parent | confirmed | parent slot index, -1 = none |
| +0x10 | i32 | link10 | confirmed (static-only: BH2.exe @ 0x409D51..0x40A17C, 0x4154B7) | written by `c130_state_*` on C130 drop spawn and read by `0x4154B7` on `0x126..0x165` carrier hits to deactivate the linked crate/soldier |
| +0x14..+0x34 | f32 x9 | m00..m22 | confirmed (BH2.exe @ 0x403F76, 0x423D9D, 0x404511/45AF/464D, 0x40347E) | 3x3 column-basis orientation (`Col 0 = +0x14,+0x20,+0x2C = +X/right`, `Col 1 = +0x18,+0x24,+0x30 = +Y/up`, `Col 2 = +0x1C,+0x28,+0x34 = +Z = -forward`) |
| +0x38, +0x3C, +0x40 | f32 x3 | render_pos_x/y/z | confirmed (BH2.exe @ 0x40347E, 0x42FC81) | world/view-space render position (`0x40347E` copies `pos_x/y/z`, applies parent transform, subtracts camera pos, and left-multiplies by `Cam^T` for `0x42FC81`) |
| +0x44 | f32 | pitch_deg | confirmed (static-only: BH2.exe @ 0x40347E) | X-axis rotation in degrees; applied second (`Z -> X -> Y`) |
| +0x48 | f32 | yaw_deg | confirmed (static-only: BH2.exe @ 0x40347E) | Y-axis heading in degrees; applied third (`Z -> X -> Y`) |
| +0x4C | f32 | roll_deg | confirmed (static-only: BH2.exe @ 0x40347E) | Z-axis roll in degrees; applied first (`Z -> X -> Y`) |
| +0x5C, +0x60, +0x64 | f32 x3 | pos_x/y/z | confirmed (BH2.exe @ 0x40347E) | current world/local position (copied to `+0x38..+0x40` every tick by `0x40347E`) |
| +0x68, +0x6C, +0x70 | f32 x3 | pitch_rate, yaw_rate, roll_rate | confirmed (BH2.exe @ 0x40347E, 0x41E842..0x41E89C) | per-tick angular velocities (deg/tick) added to `pitch_deg`, `yaw_deg`, `roll_deg` in `0x40347E` and wrapped to `[-360, 360]` |
| +0x74, +0x78, +0x7C | f32 x3 | f74, f78, f7c | confirmed (load-time-only: BH2.exe @ 0x427405..0x4276DD) | referenced only in `geometry3d_and_terrain_load`; never read during simulation or render |
| +0x80 | u32 | light_mask | confirmed | bit per light that reaches the object (behaviour-enemies.md) |

### State record (124 bytes, base 0x463160 + 0x7C x slot)
| Off | Type | Name | Tag | Meaning (own words) |
|---|---|---|---|---|
| +0x00 | i32 | state | confirmed | AI state number (reset 1), set by each kind's switch |
| +0x04 | i32 | countdown | likely | T04 from states.md; compared in shot code, decrement not located |
| +0x08 | i32 | g08 | unresolved | four references |
| +0x0C, +0x10, +0x14 | f32 | vel_or_goal_a, f10, f14 | unresolved | heavy float use; +0x0C/+0x14 are candidates for velocity, not confirmed |
| +0x18, +0x1C | f32 | f18, f1c | unresolved | zeroed at load |
| +0x20, +0x2C, +0x38, +0x40, +0x48, +0x4C, +0x50, +0x54, +0x58 | f32 | f20, f2c, f38, f40, f48, f4c, f50, f54, f58 | unresolved | float use, no names |
| +0x34, +0x3C | f32 | goal_a, goal_c | unresolved | float vector candidates (goal point); not confirmed |
| +0x44 | f32 | rate | guess | 24.0 written by the tank block; turn rate or speed |
| +0x60 | i32 | cmd | likely | command to the shot code (1 gun, 2 ordnance, 3 done); reset 0 |
| +0x64 | i32 | life | likely | spawn/lifetime counter; reset 1 |
| +0x68, +0x70, +0x78 | i32 | g68, g70, g78 | unresolved | few references |
| +0x6C | i32 | ammo | likely | per-unit counter; APC3 volley starts at 2, jets never write it |
| +0x74 | i32 | delay | confirmed | ticks until activation; the activation routine counts it down |

**Not resolved (FT-04):** hit points (jet HP 4 in states.md) and velocity: no store of 4 or of a speed was found on the state record. The HP field may sit in an entity field or be a state float; still open. Other tables seen in the same routines (0x45FBB0, 0x45FC74, 0x477xxx) are outside both record arrays and are not described here.

## Section map of mega-functions (RD-03)
- `BH2.exe @ 0x4051C8` (`enemy_ai_update`):
  - Tank (`0x25..0x30`, `tank_state_0..tank_state_b`): state entries starting at `0x405230`, with `tank_state_b` starting at `0x4061EE`.
  - APC1/2/3 (`0x49..0x54`, `apc_state_0..apc_state_12`): state entries starting at `0x406605` (note `apc_state_12` at `0x407C78` precedes `apc_state_11` at `0x407CEF`), followed by Tank/APC terrain-following and collision.
  - C130 (`0xD2..0xD9`, `c130_state_0..c130_state_6`): state entries starting at `0x409452`, last state entry at `0x40A392`.
  - Jet (`0x75..0x84`, `jet_state_0..jet_state_10`): state entries starting at `0x40AAA5`, last state entry at `0x40BDF2`.
  - Bomber (`0x85..0x8D`, `bomber_state_0..bomber_state_5`): state entries starting at `0x40C782`, last state entry at `0x40CA80`.
  - Cobra (`0x8E..0x99`, `cobra_state_0..cobra_state_f`): state entries starting at `0x40CDDB`, last state entry at `0x40E15E`.
  - CH53 (`0xB2..0xB9`, `ch53_state_0..ch53_state_e`): state entries starting at `0x40ECF8`, last state entry at `0x40FF43`.
  - Remaining phases: paratroop carriers (`0x126..0x165`), crates (`0x1C6..0x1D5`), Soldier (`0x166..0x1C5`), and ground shadows (`0xFA..0x125`) (note CH53's loop wraps around soldiers, Tank/APC terrain-following, and ground shadows).
- `BH2.exe @ 0x4154B7` (`projectile_and_hit_update`), phases in control-flow order:
  - Player barrel recoil & reload timers (`0x15..0x16`).
  - Player bullet pool (`0x462260`, 80x40B) vs terrain, CH53 (`0xB2..0xB9`), carriers/crates (`0x126..0x165`, `0x1C6..0x1D5`), soldiers (`0x166..0x1C5`), player, air units (`0x75..0x99`, `0xD2..0xD9`), Tanks (`0x25..0x30`), and APCs (`0x49..0x54`).
  - Player missiles (`0x1D6..0x1D7`), enemy rockets/bombs/grenades, and flare physics (`0x477480`).
  - Per-tick clamping & death cleanup across all enemy/crate slot ranges.
  - Night `light_mask` update (bits `2..5` for flares `2..5`, bit `1` for Spotlight `Entity[1]`).
  - Player weapon fire (`0x15..0x16`, cannon, pistol, missiles, flares) and enemy fire (`0x3D..0x48`, `0x69..0x70`, `0x75..0x99`, `0xB2..0xD9`, `0x166..0x1C5`).
  - Sprite/particle pool updates (effects, smoke, flares, debris, blood).
  - Cannon shell (`0x476E00`) hit loops (after the loop-limit `> 5` early return).
