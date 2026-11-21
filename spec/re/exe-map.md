# BH2.exe subsystem map (P1-15)
- Card: P1-15   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2Game/BH2.exe` (REA / Ghidra 12.2, addresses are virtual addresses, image base 0x400000); `bh2.ews` strings
- Status: draft (updated incrementally; see "Revision log")

Read `exe-overview.md` first. **Key discovery for loaders: `Geometry.3D`, `ShapeData` and every `Level_NN` file are plain text, parsed with `fscanf`-style keyword + numbers reading** (not binary). `BeachheadIn`/`BeachheadOut` are text too. Only the textures (`.t24`/`.r24`), heightmaps (`.hmap`/`.mmap`) and `.wav` are binary.

## Architecture in one paragraph
Single-threaded Win32 program. `WinMain` (0x40101D) creates a window, initialises DirectDraw 7 + Direct3D 7 + DirectSound, loads everything from the text/binary files once, then runs a message-pump loop: each iteration handles one pending keyboard message, polls the mouse, then (if the frame limiter says a tick passed, at least 29 ms, about 34 ticks per second) runs one **game tick = input -> world update -> render -> HUD -> flip**. All motion constants are per tick (no delta-time), so a reimplementation must run the simulation at a fixed tick rate of about 34-35 Hz to match. State lives in fixed-size global tables (no malloc per entity): one big entity table plus several small pools (bullets, shells, tracers, smoke, debris).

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
| 0x1D-0x22, 0x23-0x24 | soldier/trooper sprites, other small movers | 6 + 2 |
| 0x25-0x30 | TANK | 12 |
| 0x31-0x3C | TANK turret (child of tank slot - 0x0C) | 12 |
| 0x3D-0x48 | TANK gun / barrel children | 12 |
| 0x49-0x4C / 0x4D-0x50 / 0x51-0x54 | APC1 (basic) / APC2 (gun turret) / APC3 (missile turret) | 4 each |
| 0x69-0x6C, 0x6D-0x70 | APC turret parts | 4 + 4 |
| 0x75-0x84 | JET (fighter) | 16 |
| 0x85-0x8D | BOMBER | 9 |
| 0x8E-0x99 | COBRA attack helicopter | 12 |
| 0xB2-0xB9 | CH53 transport helicopter | 8 |
| 0xD2-0xD9 | C130 transport plane | 8 |
| 0x126-0x165 | enemy shots / rockets / bombs | 64 |
| 0x166-0x1C5 | debris / wreck parts | 96 |
| 0x1C6-0x1D5 | prizes (four kinds x four) | 16 |
| 0x1D6-0x1DF | enemy missiles and flares | 10 |
| 0x1E0-0x207 | smoke, fire, hit sprites | 40 |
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
FU-5 closed -> `spec/game/spawning.md`; FU-4 -> `spec/game/enemy-ai.md` (state numbering uncertain); FU-6 -> `spec/game/camera-input.md`; FU-3 -> `spec/engine/terrain.md` (partial); FU-7 -> `spec/engine/audio.md` (partial); FU-2 -> `spec/engine/renderer.md` (least complete). Correction to the slot table above: slots 0x166-0x1C5 are the 96 infantry sprites, 0xFA-0x125 are ground shadows, 0x126-0x165 carry shots/rockets and C130 drop carriers.

## Open questions
- `BeachheadIn`: resolved, see `menu-flow.md` (level, width, MouseInvert, MouseMode, Fx, 16). BH2.exe reads the 3rd and 4th as the `A`-key and `R`-key variables (possible swap vs the menu names).
- Score: BH2.exe has no points counter; the score is the level reached (`behaviour-scoring.md`).
- Purpose of the 28 call sites in the Geometry parser that Ghidra could not resolve (indirect calls: D3D COM vtable).

## Revision log
- 2026-11-22: v0 (WinMain, loaders, slot map).
- 2026-11-22: v1 (BeachheadIn/Out mapping, enemy AI function 0x4051C8 identified, game-end logic in 0x4021C4, behaviour-*.md written).
