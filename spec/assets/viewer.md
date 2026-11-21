# Dev viewer and smoke test
- Status: draft   - Source: spec/ROADMAP.md Phase 2   - Code: tools/obh-view

Requirement IDs are stable. "Verify" names the check (T = unit test in tests/assets/test_assets.c, S = smoke test `obh-view --check` over real assets).

| ID | Requirement | Verify |
|----|-------------|--------|
| SPEC-ASSET-070 | `obh-view` browses textures (t24/r24/tga), Geometry.3D objects (orbit, vertex colours, wireframe) and terrain (hmap, mmap classes, low-res 3D) from `BH_ASSET_DIR`. Needs a display. | manual |
| SPEC-ASSET-071 | `obh-view --check` loads every real t24/r24/tga/hmap/mmap/wav, Geometry.3D, ShapeData, Level 1..99, sonidos.dat, BeachheadIn/Out headless; exit 0 all ok, 1 on any failure, 77 (CTest skip) when no assets. | S |
| SPEC-ASSET-072 | Unit tests build all fixtures in memory or in a temp dir and need no game data. | T |
