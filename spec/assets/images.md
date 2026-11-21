# Raw images and maps (.t24 .r24 .hmap .mmap)
- Status: draft   - Source: spec/re/fmt-t24.md, spec/re/fmt-terrain-maps.md   - Code: src/assets/formats.c, rl.c

Requirement IDs are stable. "Verify" names the check (T = unit test in tests/assets/test_assets.c, S = smoke test `obh-view --check` over real assets).

| ID | Requirement | Verify |
|----|-------------|--------|
| SPEC-ASSET-010 | Dimensions come from the LAST `<W>x<H>` in the file base name (an optional `.` before the `x` is accepted, so `Boxes128.x128.t24` is 128x128); directory names are ignored. | T |
| SPEC-ASSET-011 | `.t24`/`.r24` are headerless top-row-first R,G,B bytes. With no dimensions in the name the size is 256x256. A file whose size is not W*H*3 is rejected. | T, S |
| SPEC-ASSET-012 | The loader output converts to a raylib `Image` of `PIXELFORMAT_UNCOMPRESSED_R8G8B8` with no pixel changes (no flip). | T |
| SPEC-ASSET-013 | An optional helper turns pure black into alpha 0 (colour key / luma key); which textures use it is decided by the caller (Geometry.3D `ColorKeyed`). | T |
| SPEC-ASSET-014 | `.hmap`/`.mmap` are `W*H` bytes, row-major, dimensions required in the name (`1501x1501`); wrong size or no dimensions is an error. | T, S |
| SPEC-ASSET-015 | Maps convert to a raylib GRAYSCALE `Image`; interpretation (world scale, mmap value to texture) is left to the engine (open in spec/re). | T |
