# `.3DB` vehicle model format
- Card: P1-07   - Author tier: elephant   - Date: 2026-11-22
- Sources: `vehicles/*.3DB` (9 files); `scripts/re/3db_to_obj.py`; cross-check against `Geometry.3D` bboxes (see fmt-geometry3d.md); `BH2.exe` string search (no 3DBF/.3DB/vehicles reference, see below)
- Status: draft

## Key finding
BH2.exe never opens `.3DB`, `vehicles/*.tga` or anything under `vehicles/` (no magic, extension or path string exists in the image). The files are the **authoring/export source** of the vehicle meshes that the game actually reads from `Geometry.3D` (text, see fmt-geometry3d.md). Bounding boxes agree exactly (F104 = `Jet` object; MBT70 hull = `Tank1`, MBT70 turret = `Turret`, Cobra rotor = `Cobra Rotor`). Layout was therefore cracked from data only, not from a loader. All 9 files parse with `consumed == file size`, every record/vertex is referenced, every bbox equals the min/max of its vertices, all normals are unit length, UVs lie in [0,1].

## Conventions
Little-endian, no alignment padding, strings are NUL-terminated Latin-1, floats are IEEE-754 f32. Coordinates: Y up, nose/barrel toward -Z (MBT70 gun points -Z), units = the same units `Geometry.3D` uses (tank hull about 238 wide, 485 long). Handedness: likely right-handed in file space; not confirmed (no rendered reference). Texture V orientation not confirmed.

## File layout
| offset | size | type | name | meaning | conf |
|---|---|---|---|---|---|
| 0 | 4 | char[4] | magic | `3DBF` | confirmed |
| 4 | 4 | u32 | nmat | material count | confirmed |
| 8 | var | Material[nmat] | materials | see below | confirmed |
| .. | var | Node | root | root node, no geometry (name `EXPORT3DB_ARREL`) | confirmed |

### Material (variable size)
| size | type | name | meaning | conf |
|---|---|---|---|---|
| var | cstr | name | `KENMAT_nnnn` (names may repeat; materials are referenced by **index**, not name) | confirmed |
| 72 | f32[18] | params | [0..2],[3..5],[6..8] = three RGB triples, equal in all samples (likely ambient/diffuse/specular colour, 0..1); [9..12] = 0 in all samples; [13]=0.25 and [14]=0.05 in all samples (likely shininess/specular level); [15]=1.0 (likely opacity); [16],[17]=0 | roles guess |
| 4 | u32 | flags | bit0 always set; 0x03 = textured; 0x201 = textured + bit9 (only `WindowGlass.TGA`, likely transparent); 0x43 = two extra texture layers (propeller/rotor discs, bit6) | likely |
| 4 | f32 | one | 1.0 in all samples | guess |
| 1 | cstr | tex0 | always the empty string (a single 0 byte) | confirmed |
| var | layer* | layers | repeat while the next 4 bytes are f32 1.0: `f32 1.0` then `cstr` texture file name (e.g. `Jets.TGA`, `Prop64x64.TGA`). 0 layers for untextured, 1 usual, 2 for props/rotors (same name twice) | confirmed |

The layer loop's terminator is unambiguous: the following byte is an ASCII name start (`K`/`E`), never `0x00`. Texture names refer to files in `vehicles/` (`.TGA` upper-case in the file; the extracted tree has lower-case `.tga`, so match case-insensitively). The game's own copies are `.t24`.

### Node (recursive)
| size | type | name | meaning | conf |
|---|---|---|---|---|
| var | cstr | name | root = `EXPORT3DB_ARREL`; others `OBJECT_nnnn` | confirmed |
| 4 | u32 | pad | **root only**, always 0 | confirmed |
| 4 | u32 | nv | **non-root**: vertex count | confirmed |
| 4 | u32 | nr | non-root: corner-record count | confirmed |
| 4 | u32 | nf | non-root: triangle count | confirmed |
| 24 | f32[6] | bbox | non-root: min xyz, max xyz of `pos` (before pivot translation) | confirmed |
| 96 | f32[24] | xform | [0..8] 3x3 matrix A (root: axis swap Y<->Z; main body: same with X negated; children: identity); [9..11] translation T = **pivot/offset of this node relative to its parent** (zero for body; turret/barrel/rotor/prop pivots otherwise, e.g. C130 props at x=+-300/+-610,y=93,z=-240; Ch53 tail rotor at 0..905); [12..20] 3x3 matrix B (identity in all samples); [21..23] translation T2 (0 in all samples) | A,T: likely; B,T2: guess |
| 12*nv | f32[3][nv] | pos | vertex positions (node-local, already Y-up; add T for parent space) | confirmed |
| 24*nr | Rec[nr] | rec | corner records, see below | confirmed |
| var | Group[] | groups | until the sum of group triangle counts == nf | confirmed |
| 4 | u32 | nchild | child node count | confirmed |
| var | Node[nchild] | children | depth-first, immediately after the parent | confirmed |

**Rec (24 bytes):** `u32 posIndex` (< nv), `f32 nx,ny,nz` (unit normal), `f32 u,v` (0..1). Records are per-corner (a position shared by faces with different normals/UVs has several records). The first `nv` records are 0..nv-1 in order in the samples.

**Group:** `u32 reserved` (always 0), `u32 ntri`, `u32 materialIndex` (into the material table), then `3*ntri` u32 indices into **rec** (not pos), triangle list. A node uses 1..4 groups.

## Hierarchy / pivots (needed for rotors, turrets)
Nodes are a tree under the root. Observed (file : children of the main `OBJECT_0000`): MBT70 gets `OBJECT_0002` (gun, T=(0,119,-110)) and `OBJECT_0001` (turret, T=0); Cobra has `OBJECT_0002` (tail rotor, T=(0,-52,538)) and a sibling `OBJECT_0001` (main rotor disc, 8 verts) under the root; Ch53 has three (main rotor disc `OBJECT_0002` at origin, tail rotor `OBJECT_0003`, ramp/prop `OBJECT_0001`); C130 has four prop discs. Pivot rotation axis is not stored; the game must choose it by object role (the rotor/prop textures `Rotor64x64`, `Prop64x64` are on those nodes' materials).

## Texture reference
By file name inside the material (`Helicopters.TGA`, `Jets.TGA`, `APC.TGA`, `C130.TGA`, `MBT70.TGA`, `WindowGlass.TGA`, `Prop64x64.TGA`, `Rotor64x64.TGA`). Sizes: 192 KB = 256x256x3 raw 24-bit (see fmt-t24).

## Verification
`python3 -I scripts/re/3db_to_obj.py out/assets/vehicles/*.3DB` -> prints size/consumed per file (all `OK`), writes `out/re/P1-07/<name>.obj` and a wireframe `.png`. MBT70 checked by eye in the PNG projection: hull, turret and a forward (-Z) gun are recognisable. OBJ writer maps corner records to `v/vt/vn`.

## Open questions
- Roles of params [9..17] and of the 0x201/0x43 flag bits (low value: the game does not load these files).
- Whether matrix A is meant to be applied (vertices look pre-baked); it only matters if we ever load `.3DB` directly. Recommended: do not ship a `.3DB` loader, use `Geometry.3D` (ADR-0006).
- Handedness and V flip vs the `.t24` textures (check when texturing).
