# Raw 24-bit images (`.t24`, `.r24`)
- Card: P1-04   - Author tier: elephant   - Date: 2026-11-22
- Sources: `scripts/re/raw24_to_png.mjs` (`--check`), comparison of `BH2Game/Jets.t24` against `vehicles/Jets.tga`
- Status: draft

## Layout (confirmed)
| Offset | Size | Type | Meaning |
|--------|------|------|---------|
| 0 | W*H*3 | u8[] | pixels, tightly packed, no header, no padding, no footer |

- Channel order: **R, G, B** per pixel (byte 0 = red). confirmed: `Jets.t24` equals the decoded `Jets.tga` with 0 differing bytes.
- Row order: **top row first** (the TGA is bottom-origin; after flipping it to top-down it matches the t24 exactly). confirmed.
- Dimensions are NOT in the file. Rule: the last `<W>x<H>` in the file name (`Fire64x2432` = 64 x 2432); otherwise 256 x 256. One name is irregular: `Boxes128.x128.t24` = 128 x 128 (49152 bytes). confirmed: with this rule file size == W*H*3 for all 73 files (script prints 0 mismatches).
- `.r24`: same layout as `.t24` (3 files, all 256x256). No structural difference found; the different extension probably marks "reflection/environment" textures (GunMetal, Brass, WindowGlass: dark metallic/glass looks). guess.
- Tall names (`Soldiers128x14256`, `Fire64x2432`, `Explode*`, `Blood`, `DirtHit`) are vertical sprite strips: frames stacked vertically; frame size/count is not in the file (see P1-09/P1-15). likely.

## Transparency (likely)
No alpha channel in any file. Files whose art is isolated on pure black (`Trees256x256`, `GroundCover`, `CrosshairAlpha64x64`, `Flare`) use black (0,0,0) as the "empty" colour: either a colour key (trees, sprites) or additive/luma blending (crosshair, flare, fire, explosions: smooth black falloff). "Alpha" in `CrosshairAlpha` therefore means brightness-as-alpha, not a separate file. Exact blend mode per texture: open question for P1-15. `Prop64x64`, `Jets` etc. use white/grey backgrounds on UV sheets and are opaque.

## Loader sketch for src/assets
`LoadImage`-equivalent: read file, derive W,H by the name rule, build an `Image` of `PIXELFORMAT_UNCOMPRESSED_R8G8B8` directly from the bytes (no flip). Optionally convert black to alpha 0 when the texture is flagged colour-keyed.

## Files by size
| W x H | Count | Files |
|-------|-------|-------|
| 32 x 32 | 2 | NullTexture32x32.t24, Tracer32x32.t24 |
| 64 x 64 | 6 | CrosshairAlpha64x64.t24, Grenade64x64.t24, Prop64x64.t24, Rotor64x64.t24, SmokeW64x64.t24, VehicleShadow64x64.t24 |
| 64 x 640 | 2 | Blood64x640.t24, DirtHit64x640.t24 |
| 64 x 2432 | 1 | Fire64x2432.t24 |
| 128 x 128 | 4 | Boxes128.x128.t24, Flare128x128.t24, HeliShadows128x128.t24, Icons128x128.t24 |
| 128 x 1536 | 1 | ExplodeVShape128x1536.t24 |
| 128 x 2048 | 1 | ExplodeF128x2048.t24 |
| 128 x 4096 | 1 | ExplodeA128x4096.t24 |
| 128 x 14256 | 1 | Soldiers128x14256.t24 |
| 128 x 29808 | 1 | Soldiers128x29808.t24 |
| 256 x 256 | 53 | APC.t24, Brass.r24, C130.t24, Concrete256x256.t24, GroundCover256x256.t24, GunMetal.r24, Helicopters.t24, Jets.t24, MBT70.t24, Sky1.t24, Sky2.t24, Sky3.t24, Sky4.t24, Sky5.t24, Sky6.t24, Sky7.t24, Sky8.t24, Sky9.t24, SkyCylinder1.t24, SkyCylinder2.t24, SkyCylinder3.t24, SkyCylinderN1.t24, SkyCylinderN2.t24, SkyN1.t24, SkyN2.t24, SkyN3.t24, Stars.t24, TerrainClose01.t24, TerrainClose02.t24, TerrainClose03.t24, TerrainClose04.t24, TerrainClose05.t24, TerrainClose06.t24, TerrainClose07.t24, TerrainClose08.t24, TerrainClose09.t24, TerrainClose10.t24, TerrainClose11.t24, TerrainClose12.t24, TerrainClose13.t24, TerrainClose14.t24, TerrainClose15.t24, TerrainClose16.t24, TerrainFar1.t24, TerrainFar2.t24, TerrainFar3.t24, TerrainFar4.t24, TerrainFar6.t24, TerrainFar7.t24, TerrainFar8.t24, TerrainFar9.t24, Trees256x256.t24, WindowGlass.r24 |

## Open questions
- Per-texture blend mode (colour key vs additive).
- Frame counts of sprite strips.
