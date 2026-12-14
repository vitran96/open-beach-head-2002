# Geometry.3D and ShapeData
- Status: draft   - Source: spec/re/fmt-geometry3d.md, spec/re/fmt-shapedata.md   - Code: src/assets/geom.c, shape.c, rl.c

Requirement IDs are stable. "Verify" names the check (T = unit test in tests/assets/test_assets.c, S = smoke test `obh-view --check` over real assets).

| ID | Requirement | Verify |
|----|-------------|--------|
| SPEC-ASSET-020 | Both files are whitespace-token scripts: line breaks are irrelevant and words that are not keywords (comments, spare numbers) are skipped. `End` stops parsing. | T |
| SPEC-ASSET-021 | `Object n` / `ObjectInc` start an object slot (absolute / previous+1); `ObjectEnd` closes it. Objects are stored by slot with `used`, `Visible`, `Translate`, `Rotate`. | T, S |
| SPEC-ASSET-022 | `Link`, `Instance`, `Copy` take a slot; a negative value is relative to the current slot. Stored as resolved absolute slots (-1 none). | T |
| SPEC-ASSET-023 | `PolyType` selects one of the 11 vertex layouts; `Polygon n` reads n vertices with that many numbers each. Unknown PolyType, a polygon outside an object or a malformed vertex is an error. u,v are divided by the current `TextureScale` (default 255), colour intensity by 255. | T, S |
| SPEC-ASSET-024 | Each polygon records the texture slot active when it was emitted (`SetTexture a`, `SetTextureInc` = previous+1, `DisableTexture` = -1) and the current `Color`. | T |
| SPEC-ASSET-025 | `TextureMap`, `ColorKeyed`, `Animated`, `Film` declarations are collected with file, slot or id, frame count, bpp, width, height. | T, S |
| SPEC-ASSET-026 | The real `Geometry.3D` parses to 536 objects, 26,239 polygons, 103,141 vertices and 73 texture declarations. | S |
| SPEC-ASSET-027 | `obh_geom_collect` returns an object's polygons following `Instance` (replaces) and `Copy` (appends), depth-limited; the raylib glue fan-triangulates them into a `Mesh` (positions, normals, uv, per-polygon colour), optionally filtered by texture slot. Lights and render states are ignored; `ConvertTexturedL` applies `TxtrAdjust` (u+a)/b, v/c. | T |
| SPEC-ASSET-030 | ShapeData: `Object` starts a shape, `Part <name>` a part (name ignored), `P n` + n xyz lines a polygon stored as `v*Scale+Translate`, `ObjectEnd` ends it. The real file parses to 10 shapes. | T, S |
