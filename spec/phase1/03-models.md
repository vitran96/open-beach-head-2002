# Model cards

## P1-07 `.3DB` vehicle models  (E)
- Goal: full layout of the `.3DB` model format.
- Inputs: `vehicles/*.3DB` (apc1, Apc2, Apc3, B58, C130, Ch53, Cobra, F104, MBT70), matching textures `vehicles/*.tga`.
- Do: hex-study headers/strings (goldfish can do "find all ASCII strings + offsets" per file `||`), find counts (vertices, faces, UVs, materials, sub-objects such as rotor/turret), test hypotheses with `scripts/re/3db_to_obj.mjs` writing OBJ to `out/re/P1-07/`. If stuck, ask P1-15 for the loader function address and study it with REA.
- Output: `spec/re/fmt-3db.md`: field table, coordinate system/handedness, units, how textures are referenced, sub-object/hierarchy and pivot info (needed for rotors, turrets).
- Acceptance: all 9 files convert to OBJ without leftover/unexplained bytes (script reports bytes consumed == file size); one OBJ (MBT70) visually checked by the elephant in a viewer the user already has or by projecting vertices to a PNG.

## P1-08 `Geometry.3D`  (E)
- Goal: layout of the 4.4 MB geometry bank and its relation to `.3DB`.
- Inputs: `BH2Game/Geometry.3D`, `fmt-3db.md` from P1-07 if done.
- Do: find directory/table of contents, entry names, per-entry format (same as .3DB?). Check whether each vehicle in `vehicles/` also exists inside the bank. Converter `scripts/re/geom3d_dump.mjs` -> entry list + OBJs in `out/re/P1-08/`.
- Output: `spec/re/fmt-geometry3d.md`: container layout, entry table, per-entry format (or "same as fmt-3db with differences ..."), which entries are what (vehicles, buildings, bunkers, turret, terrain props).
- Acceptance: entry table accounts for the whole file size; every entry decodes or is listed as an open question with offset range.

## P1-09 `ShapeData`  (E)
- Goal: identify what `BH2Game/ShapeData` (55 KB) holds (collision shapes? sprite frame tables? animation?).
- Inputs: the file; `Soldiers128x*.t24`, `Explode*`, `Fire*` strips (frame counts from their sizes: e.g. 29808/128 = 232.875 -> frames are not 128 tall; work out frame size).
- Do: structure probe (repeating record size via autocorrelation, value ranges, strings); cross-check with sprite strip frame counts; confirm via P1-15 loader address if needed.
- Output: `spec/re/fmt-shapedata.md`.
- Acceptance: record size and count explain the file size; meaning of each field given with confidence tag.
