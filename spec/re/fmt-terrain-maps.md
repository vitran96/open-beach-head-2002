# Terrain height map and material map (`.hmap`, `.mmap`)
- Card: P1-06   - Author tier: elephant   - Date: 2026-11-22
- Sources: `scripts/re/map_preview.mjs` over `BH2Game/HMap1501x1501.hmap` and `MMap1501x1501.mmap`; previews and histograms in `out/re/P1-06/` (not committed)
- Status: draft

## Layout (confirmed)
| Offset | Size | Type | Meaning |
|--------|------|------|---------|
| 0 | 1501*1501 = 2,253,001 | u8[] | one byte per grid vertex, no header, row-major (W = H = 1501) |

Both files have exactly that size. 1501 = 1500 cells + 1 vertex (fence-post), so there are 1500 x 1500 terrain cells. Dimensions come from the file name, not from the file. Row direction (north-up or south-up) is not determinable from the data alone: guess top row = first row; settle in P1-15.

## Height map
- Value range 8..238 (231 distinct values, none above 238), so it is a plain 8-bit height with a floor at 8. likely.
- Smooth, coherent relief: a low, flat basin in the middle (most common values 13, 14, 15), hills inside it, high ridges along all four edges (the playfield is surrounded by mountains). The preview is not noise. confirmed.
- World scale per cell and height-per-unit are not in the data: open question for P1-15.

## Material map
- 16 distinct values: 0, 15, 31, 47, 63, 79, 95, 111, 127, 143, 159, 175, 191, 207, 223, 239. Pattern: 0 and then 16*k-1 for k = 1..15. Counts range from 7,623 (239) to 532,143 (0).
- Strong relation to the height map: for values 63..239 each value is exactly a 15-high band of terrain height (63 = heights 61..75, 79 = 76..90, ..., 239 = 226..238). The material is therefore mostly "height band", i.e. elevation-dependent ground colour. confirmed (mean height per value rises monotonically).
- Exceptions: value 0 (heights 8..67, mean 15; the low basin floor / water-level style tiles) and value 47 (heights 8..131 across the whole range, mean 44) do not follow the bands and look like overrides (a distinct surface such as roads/paths/sand placed independent of height). value 15 = heights 16..30, 31 = heights 30..46. likely.
- Hypothesis (guess): the 16 classes index the 16 textures `TerrainClose01..16` (and `TerrainFar*` for distance), class order = class value order. P1-15 must confirm how the value turns into a texture index (likely `value >> 4`, with 0 -> index 0; note 0 and 15 would then share index 0, which contradicts 16 distinct classes, so the real mapping may be a lookup of 16 entries).

## Open questions
- ~~World size per cell, height scale, row direction (P1-15).~~ Answered (`derived-2026-11-26.md` D1, confirmed): origin -15000, 20 units per cell (`*0.05`), height = byte * 8, index `x + z*1501` (rows along +Z), bilinear for vehicles, nearest cell for soldiers/projectiles/shadows, no clamping.
- Exact mmap value -> texture mapping and the meaning of 0 and 47.
- Whether the Level_NN files place objects in map-cell or world coordinates (P1-10).
