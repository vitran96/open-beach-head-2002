# Shadows: what rec1 shows (frame-observable part of F-C2)
- Card: F-C2 (recording half; REA half owned by the REA elephant)   - Author tier: elephant   - Date: 2026-11-23
- Sources: rec1 f00064, f00087, f00108, f00296, f00369, f00386, f00420 (sheet `out/ref/sxs-aircraft-shadow.png`), ours L01-t0300, L01-t0900, L02-t0300 (`out/analysis/ours/`). Status: findings. The goldfish `shadows` column said "none" everywhere; it was wrong, re-checked by eye.

## Observed in the original
- **Cobra gunship**: a dark, translucent, slightly brown **flattened silhouette on the ground**, same heading as the helicopter, drawn on the terrain below and slightly offset from it by perspective (rec1 f00064: next to the muzzle flash at about (440,300) in 640-scale; f00296: small dark helicopter shape on the grass at about (765,335) in the 640-scale tile, under the helicopter in the sky). It is **smaller than the aircraft** on screen (it is further away on the ground). Only clearly visible when the helicopter is low enough that terrain is behind it; high helicopters over sky show no shadow in view.
- **C130, jet**: shadow not located (f00369: aircraft high, ground in view shows no shadow patch; probably out of the drawn range or too faint).
- **APC and soldiers**: **no rectangular shadow quad**. Under the APC at f00420 only the natural dark underside of the model and wheel contact are visible; soldiers have no shadow.
- **Parachutists** (f00386): no shadow seen under the soldier parachutes (distance too great to judge).

## Verdict on SPEC-ENGINE-073
- **Superseded by the REA pass 2 section below and SPEC-ENGINE-073**: helicopters (cobra, CH53) and ground vehicles (tank, APC) have draped multiply shadows; jets, bombers, C130, soldiers none. Original reading: shadow = flattened silhouette, same yaw, translucent dark, at the terrain below. Our build's shadows for aircraft were not seen in the three ours shots (no aircraft in view); needs a control-channel shot with a cobra overhead.
- **Ours draws a large black quad under ground units** (ours L01-t0900: black rectangle under and behind the APC, ours L02-t0300: black rectangle behind the APC at the horizon, ours L01-t0900 right edge). The original has none. The "wrong shadow" the maintainer saw is almost certainly this quad (S2).

## Differences
| Original | Ours | Sev | Spec |
|---|---|---|---|
| Aircraft: translucent flattened silhouette on the terrain | not visible in ours shots without an aircraft; unverified | S2 | SPEC-ENGINE-073 (keep) |
| Ground units: no shadow quad | big black quad under APC and soldiers | S2 | SPEC-ENGINE-073: replace the quad by the vehicle's own draped shadow mesh (not removed) |

## Open
- Y offset, alpha value, scale for the silhouette (REA `0x4051C8` shadow loop).
- Shadows for C130/CH53/jet/parachutist.

## REA pass 2 (2026-11-23): shadows
Code and Geometry.3D data (`spec/re/behaviour-damage.md` section 7) agree with REA pass 1: shadow meshes exist only for tank, APC, cobra and CH53 (Geometry.3D objects 250..293); jets, bombers, C130, parachutists and soldiers have none. The recording does not contradict this: the only aircraft shadow actually located was the cobra's; "aircraft have a shadow" in `recording-review.md` row 3 means helicopters. The draped mesh uses a multiply blend (ground x texture colour, texture 15 `VehicleShadow64x64` for ground vehicles about 0.33 mean, texture 16 `HeliShadows128x128` for helicopters about 0.44 mean), 12 units above the terrain, X/Z and yaw of the unit, no altitude scaling, no sun offset. Open items from this file are closed except a possible depth bias.
