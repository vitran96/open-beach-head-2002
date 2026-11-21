# `Geometry.3D` scene/geometry script
- Card: P1-08   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2Game/Geometry.3D` (4,481,880 bytes); loader in `BH2.exe` init routine `0x00425391` (name string `0x0043b144`; keyword strings `0x0043b150..0x0043b4ec`; token reader `FUN_00430920` is scanf-like); `scripts/re/geom3d_dump.py`
- Status: draft

## What it is
A **text** file (CRLF), not a binary container: a script that the game reads once at start-up (right after the heightmap/minimap are loaded, while "LOADING" is drawn) and compiles into an in-memory display list per object. It is **not** the same format as `.3DB`; it holds the same vehicle meshes (bboxes match exactly: `Jet` = F104.3DB, `Tank1` hull + `Turret` = MBT70.3DB, `Cobra Rotor`, `C130`, `CH53`, `Bomber`...), plus buildings/boxes/props, sky, terrain tile meshes, soldiers, projectiles, effects and the texture slot table. ADR-0006: load at runtime with a text tokenizer; no conversion needed.

## Tokenisation rules (confirmed by code reading + whole-file parse)
- Whitespace separated words (`%s`); line breaks carry no meaning. Words not in the keyword table are skipped (this is how `/*** Name ***/` and `//...` comments work: their words are harmless unknown tokens). Our tool strips comments first; equivalent because no comment word collides with a keyword.
- Numbers are parsed with `%f`/`%d` from the following words. Numeric words that follow a keyword which does not consume them are also just skipped (the 2nd number in `TextureScale 127 127` is ignored; only the first is used - 2 places in the file).
- File starts with the word `POLY` (ignored) and ends with `End`.
- Whole-file check: 852,232 tokens, 0 unexplained, 536 `Object`/`ObjectInc` matched by 536 `ObjectEnd`, one `End`.

## Keywords (args after the keyword)
| keyword | args | meaning | conf |
|---|---|---|---|
| `Object n` | int | start object slot n (absolute); resets scale to 1, transforms to identity, visible=1 | confirmed |
| `ObjectInc` | - | start next slot (n+1) | confirmed |
| `ObjectEnd` | - | ends the object's display list | confirmed |
| `Visible v` | 0/1 | initial visibility flag (only slots 1..7 set 0 in the file) | confirmed |
| `Translate x y z` | 3 f | object position/pivot offset (78 uses; terrain, mounts, props) | confirmed |
| `Rotate x y z`, `RotateInc x y z` | 3 f | initial / per-step rotation (loader supports; unused in shipped file) | confirmed (code) |
| `Link k` | int | parent object slot (k<0: relative to current slot, e.g. `-1` = previous slot) | confirmed |
| `Instance k` | int | reuse another object's geometry and transform fields (k<0 relative); 317 uses (e.g. `Shell2..8`, `Turret` copies 2..12) | confirmed |
| `Copy k` | int | splice another object's display list into this one (k<0 relative); 40 uses (shadows, `Tank Shadow`) | confirmed |
| `Backup`, `InstanceBackup n` | -, int | save-pointer helpers; **not used** in the file | confirmed (code) |
| `Color r g b` | 3 int 0..255 | set current colour | confirmed |
| `PolyType name` | word | selects the vertex layout of following `Polygon` blocks (table below) | confirmed |
| `Polygon n` | int, then n vertex lines | one convex polygon (quads 3..4 mostly, "Polygon 4" 26k times) | confirmed |
| `SetTexture a b c`, `SetTextureInc b c` | ints | select texture slot a (Inc: previous slot+1); b,c are flags/mode (typically `0 1` or `0 4`) | a: confirmed; b,c: likely |
| `DisableTexture` | - | turn texturing off | confirmed |
| `TextureScale s` | 1 int | divisor for u,v (usually 255, soldiers 127) | confirmed |
| `TxtrAdjust a b c` | 3 f | extra u/v offset+divisor used by `ConvertTexturedL` only (5 uses) | likely |
| `RenderState v`, `ZBufferOn/Off`, `ZBufferWritesOn/Off` | - | D3D-style state changes (ZBuffer* 3 uses each) | confirmed |
| `LightDistant i dx dy dz ? r g b` | int + 7 | directional light in slot i (1 use: `0 -1 2 1 300 255 255 255`) | partly guessed |
| `LightPoint i x y z ? range r g b` | int + 8 | point lights (objects 2..7: all zero pos, range 600, white) | partly guessed |
| `LightSpot i x y z dx dy dz cosCone ? range r g b` | int + 12 | spot light (1 use) | partly guessed |
| `LightMask m` | int | per-object light bitmask (loader supports; unused) | confirmed (code) |
| `TextureMap file slot bpp w h` | word + 4 int | load texture file (from the BH2Game dir) into texture slot; bpp is 24 for every entry | confirmed |
| `ColorKeyed file slot bpp w h` | same | like TextureMap with colour-key transparency (Grenade, Trees, GroundCover) | confirmed |
| `Animated id file frames bpp w h` | int word 4 int | frame strip split into `frames` surfaces; strip height = frames * h (`ExplodeVshape128x1536.t24 12 24 128 128`, Fire 38 frames of 64x64) | confirmed |
| `Film id file frames bpp w h` | same | like Animated but each frame has **16 extra padding rows**: frame stride = `w*(h+16)*3` bytes (so `Soldiers128x29808.t24` = 207 frames of 128x144, `...x14256` = 99) | confirmed (code + file sizes) |
| `End` | - | stop | confirmed |

The texture lines (73 of them) sit in a block after the last `ObjectEnd` (offset 4,478,731 to end). The `//a-b` comments after `Animated`/`Film` give the texture slot ranges those strips occupy (slot arithmetic of the loader not yet derived, open question).

## `PolyType` and vertex line layout
Each vertex line has k numbers; colour/intensity value is 0..255 and divided by 255, u/v divided by `TextureScale`. Positions are multiplied by the current scale (1.0 in the shipped file). Normals in the `L` variants are renormalised by the loader (spot-checked). Counts are of vertex lines in the file.
| PolyType | k | line | loader code | lines in file |
|---|---|---|---|---|
| `BoundingVol` | 3 | x y z | 0x10 | 128 |
| `Smooth` | 4 | x y z intensity | 0x14 | 1,611 |
| `SmoothL` | 6 | x y z nx ny nz | 0x18 | 1,094 |
| `Vertices` | 3 | x y z | 0x1c | 48 |
| `Textured` | 6 | x y z intensity u v | 0x20 | 968 |
| `TxtrAlpha` | 6 | same layout as Textured, alpha blended | 0x20010000 | 0 |
| `SortTxtr` | 6 | x y z intensity u v | 0x28 | 2,423 |
| `TexturedL` | 8 | x y z nx ny nz u v | 0x24 | 85,775 |
| `ConvertTexturedL` | 8 | x y z nx ny nz u v (u/v adjusted by `TxtrAdjust`, emitted as 0x24) | 0x90 | 3,918 |
| `Reflected` | 6 | x y z nx ny nz (environment-mapped; normal scaled by 0.5/len) | 0x2c | 7,176 |
| `ReflectedL` | 6 | x y z nx ny nz | 0x30 | 0 |
Total 103,141 vertex lines in 26,239 polygons: matches the probe. A polygon block is stored as one record `[header word][vertex floats][per-vertex colour/uv/normal floats]` (header packs type, vertex count and word length). Only `Textured*`/`Reflected*` types reference the active texture.

## Entry table (object slots, 0..535)
The file is a sequence of objects; offset ranges are in `out/re/P1-08/entries.tsv` (regenerate with the probe; 536 rows with byte offset of `Object`/`ObjectInc` and of `ObjectEnd`, polygon/vertex counts, link/instance/copy). By section banner (comment `/*** Name ***/` before the first slot; ranges are slot numbers):
- 0 lights (slot 0 `LightDistant`; 1 `LightSpot`; 2..7 `LightPoint`, all invisible)
- 8 SkyDay, 9 SkyNight, 10..18 Terrain1..9 (terrain tile meshes), 19 Mount, 20 AAMount, 21/22 LeftGun/RightGun, 23 M60, 24 Cannon, 25 Mortor, 26 Pistol, 27 Bolt, 28 Flaregun, 29..36 Shell..Shell8
- 37..48 Tank1..Tank12 (hull variants), 49..60 Turret, 61..72 TMount
- 73..84 APC, 85..96 ARamp, 97..112 APC turrets/guns/launcher (AGunTurret, ATurret x2 sets, AMissileTurret, APCGun, Launcher), 113..116 Radar
- 117..132 Jet, 133..141 Bomber, 142..153 Cobra1..12, 154..165 Cobra Rotor, 166..177 Cobra Prop
- 178..185 CH53, 186..193 Ramp, 194..201 CH53 Rotor, 202..209 CH53 Prop
- 210..217 C130, 218..249 PropLL/LM/RM/RR
- 250..293 shadows (Tank, APC, Cobra, CH53; mostly `Copy -1` of the body)
- 294..357 Parachute(s), 358..453 Soldiers (96 sprite quads), 454..469 Health/Ammo/Projectile/Missile boxes
- 470..519 MISSILE, ROCKETS, BOMBS; 520..524 TRACERS, PROJECTILES, FLARES, SMOKEWHITE, SMOKEBLACK
- 525..530 ExplodeV/F/A, Fire, DirtHit, Blood (effect quads using the `Animated` strips); 531 Grenades, 532 SandBags, 533/534 Foliage Day/Night, 535 Crosshair
The "x12/x8/x16" groups are repeated slots of the same model (instances with different translate/link or per-state variants such as the 12 Turret slots); what each repeat means (rotation step, damage state or LOD) is **open**.
Every byte of the file is accounted for: header `POLY` + objects (offsets 7..4,478,716 + `ObjectEnd`) + texture block (4,478,731..EOF) + whitespace/comments.

## Verification
`python3 -I scripts/re/geom3d_dump.py out/assets/BH2Game/Geometry.3D` prints `tokens=852232 objects=536 texture-decls=73 unexplained=0`, writes `out/re/P1-08/entries.tsv`, `texmaps.tsv` and one OBJ per slot that has own polygons. Cross-check vs `.3DB` (bbox min/max) done for Jet, Tank1, Turret, Cobra Rotor, CH53, C130, Bomber.

## Open questions
- Slot arithmetic of `Animated`/`Film` ids vs `SetTexture` numbers (SetTexture uses up to ~232).
- Exact meaning of the `SetTexture` 2nd/3rd args, of `LightPoint`/`LightSpot` extra floats.
- Meaning of the x12 repeats; whether `Instance`d slots are driven by game code by index (needs P1-15/16 exe map).
- Whether the shipped binary honours `Scale` (the loader keeps a scale variable reset to 1; no keyword sets it in this file).
