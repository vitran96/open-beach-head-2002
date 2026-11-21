# `ShapeData` hit-shape file
- Card: P1-09   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2Game/ShapeData` (55,791 bytes); loader in `BH2.exe` (called from the init routine at `0x00428dc3`, file name string at `0x0043b4f4`); `scripts/re/shapedata_dump.py`
- Status: draft

## What it is
A plain **text** file (CRLF/LF mixed), not a binary record table. It describes 10 coarse polygon shapes, one per object type, in the same coordinate units/frame as the visible models. They are not sprite frame tables and not animation; the loader reads only positions (no texture, colour or normal data). Purpose (collision / hit volumes) is likely, not proven (`likely`): shapes' bounding boxes match the vehicle hulls (shape 0 = tank hull -119..119, 5..157, -188..288 vs `Tank1` in Geometry.3D; shape 2 = jet; shape 3 = bomber 566/1104, ...), and the data is plain convex-ish polygons with no render attributes. Behaviour of the consumers is to be confirmed under P1-15/ P1-16.

## Grammar (whitespace-separated tokens, line breaks irrelevant)
The loader reads words with a scanf-like `%s`; unrecognised words (including the words of `/*** ... ***/` comment banners and the part name's trailing text) are simply skipped.
| token | args | effect | conf |
|---|---|---|---|
| `Object` | none | starts a shape; resets scale=1 and translate=0; shapes are numbered in order | confirmed |
| `Part` | name word | starts a part (names seen: `body`, `tanks`, `engines,tank`, `engine`, `engine,tubes`, `body_primary`, `body_secondary`, `soldier`, `box`; comma = part of the same word). The loader only emits a part-start marker; the name is ignored | confirmed |
| `P` | n, then n lines `x y z` (floats) | one polygon with n vertices (3..~12 seen), stored as `v*scale + translate` | confirmed |
| `ObjectEnd` | none | ends the shape | confirmed |
| `Scale` | s | sets scale (supported by loader; unused in the shipped file) | confirmed (code) |
| `Translate` | x y z | sets offset (supported by loader; unused in the shipped file) | confirmed (code) |
| `End` | none | ends the file, loader stops | confirmed |

Internally the loader compiles this into a float buffer: `[n][xyz...]` per polygon, `2` before a part, `1` after an object, `0` at the end (markers are the float values 2.8e-45 / 1.4e-45 / 0 i.e. integers 2/1/0).

## Contents (from the probe)
| shape | banner | parts | polys | verts | bbox x | bbox y | bbox z |
|---|---|---|---|---|---|---|---|
| 0 | Tank | body | 232 | 919 | +-118.75 | 5..157.2 | -187.5..287.5 |
| 1 | APC | body | 99 | 460 | +-98 | 5.3..198.8 | -268..177 |
| 2 | Jet | tanks, body | 75 | 286 | +-245 | -38..187.3 | -670..427.3 |
| 3 | Bomber | engines,tank, body | 106 | 391 | +-566 | -144..454 | -1104..894 |
| 4 | Cobra | engine,tubes, body_primary, body_secondary | 56 | 236 | +-117 | -196..-26.6 | -286..589.5 |
| 5 | CH53 | engine, body_primary, body_secondary | 51 | 212 | -163..203 | -288..38 | -430..935 |
| 6 | C130 | engine, body_primary, body_secondary | 66 | 262 | +-1267 | -126..499.8 | -811..1100.8 |
| 7 | Parachute | soldier | 4 | 16 | +-40 | -300..-180 | +-40 |
| 8 | BoxAir | box | 4 | 16 | +-50 | -300..-200 | +-50 |
| 9 | BoxGround | box | 4 | 16 | +-50 | -50..50 | +-50 |
Banners are comments (`/*** Name ***/`) and only identify shapes; the game identifies them by index (order above). Helicopter shapes (4,5) have y negative: their model frame has the vehicle hanging below the origin (rotor pivot at the origin), same as their `Geometry.3D` objects (CH53 bbox y -338..46).

Totals: 10 shapes, 18 parts, 697 polygons, 2814 vertex lines, 9893 tokens, 0 unexplained.

## Answer to the "frame size" hint on this card
The sprite-strip arithmetic is unrelated to ShapeData. `Film` strips (`Soldiers128x29808.t24`, `...x14256.t24`) use a **stride of 144 rows per frame** (128 shown + 16 rows padding): 29808/144 = 207 and 14256/144 = 99 frames, matching the frame counts in the `Film` lines of Geometry.3D (see fmt-geometry3d.md); the loader computes frame bytes as `width*(height+16)*3`. `Animated` strips are `height/frame_h` frames (ExplodeVShape 1536/128=12, ExplodeF 2048/128=16, ExplodeA 4096/128=32, Fire 2432/64=38, Blood 640/64=10).

## Verification
`python3 -I scripts/re/shapedata_dump.py out/assets/BH2Game/ShapeData` -> 10 shapes, `unexplained=0`; OBJ per shape in `out/re/P1-09/`.

## Open questions
- Exact consumer and meaning (collision vs hit-test vs LOS); resolve via xrefs to the shape pointer table at `0x00463020` (10 entries) in the P1-15/P1-16 map.
- Why helicopter/jet shapes have negative or offset Y (pivot conventions).
