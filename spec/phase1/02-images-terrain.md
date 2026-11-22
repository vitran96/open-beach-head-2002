# Image and terrain cards

## P1-04 `.t24` / `.r24` raw images  (G)
- Goal: confirm the headerless 24-bit hypothesis and channel order.
- Inputs: all `BH2Game/*.t24`, `BH2Game/*.r24`. Hypothesis: size == W*H*3, W x H from the name (`Fire64x2432`) else 256x256 (`NullTexture32x32` = 32x32, `CrosshairAlpha64x64` = 64x64).
- Do: write `scripts/re/raw24_to_png.mjs <in> <w> <h> <out.png>` (PNG via zlib/struct) supporting `--order rgb|bgr` and `--flip`. Convert `Sky1.t24`, `Trees256x256.t24`, `Icons128x128.t24`, `CrosshairAlpha64x64.t24`, `GunMetal.r24` both orders. Compare against `vehicles/Jets.tga` vs `BH2Game/Jets.t24` (same art, TGA is known-good) to settle order and row direction.
- Output: PNGs in `out/re/P1-04/`; `spec/re/fmt-t24.md` with: layout, channel order, row order, dimension rule, list of every t24/r24 file with its W x H, notes on files whose name says "Alpha" (how is transparency encoded: colour key? separate file?) and what `.r24` differs in (if anything).
- Acceptance: every t24/r24 file size equals W*H*3 under the stated rule (script prints 0 mismatches); Jets.t24 decoded matches Jets.tga pixel-for-pixel or the difference is explained.

## P1-05 TGA / PCX / GIF catalogue  (G)
- Goal: list every standard image with its real properties and what screen it belongs to.
- Inputs: `Fichas/**`, `vehicles/*.tga`, `BH2002.bmp`, extensionless files in `Fichas/TEXMENU/` (`menu1`, `menu2`, `menu3`, `load`).
- Do: script `scripts/re/tga_info.mjs` parsing the 18-byte TGA header (width, height, bpp, image type, origin bit, alpha bits) and detecting the 26-byte TGA 2.0 footer. Convert one of each size class to PNG in `out/re/P1-05/` for visual check. Check extensionless files are TGA.
- Output: `spec/re/fmt-ui-images.md`: table path -> W x H, bpp, origin, alpha yes/no, group (e.g. `credA01..04` = one screen in 4 tiles; say how tiles are arranged if visible from sizes: 256x256,256x256,256x128,256x128 -> 512x384?).
- Acceptance: every file under `Fichas/` and `vehicles/*.tga` appears in the table; all TGA types are ones raylib `LoadImage` supports (uncompressed/RLE, 24/32 bpp) or flagged.

## P1-06 Terrain height map + material map  (G)
- Goal: confirm `HMap1501x1501.hmap` / `MMap1501x1501.mmap` are 1501x1501 8-bit grids and describe value ranges.
- Inputs: both files.
- Do: `scripts/re/map_preview.mjs` -> grayscale PNG of each + histogram (value -> count) as TSV. For mmap list distinct values and their counts; render a false-colour PNG.
- Output: `out/re/P1-06/{hmap,mmap}.png`, `*_hist.tsv`; `spec/re/fmt-terrain-maps.md`: layout, row order guess, value ranges, distinct mmap values (likely index into `TerrainClose01..16` / `TerrainFar*`, or ground cover/trees mask; state as hypothesis), open questions for P1-15 (world scale per cell, height scale).
- Acceptance: size check 1501*1501 == file size for both; previews show coherent terrain (not noise); mmap value count <= 256 listed.
