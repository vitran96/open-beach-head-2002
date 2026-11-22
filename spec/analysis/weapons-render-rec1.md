# Player weapons, muzzle flash, tracers: what rec1 shows (frame-observable part of F-C1)
- Card: F-C1 (recording half; REA half owned by the REA elephant)   - Author tier: elephant   - Date: 2026-11-23
- Sources: rec1 game frames (1024x768), `out/analysis/rec1/timeline.tsv`, sheets `out/ref/sxs-flash-gameover.png`, `sxs-weapons-seen.png`. Status: findings. Frames are 442 ms apart: **durations under ~1 s cannot be measured**.

## What can be concluded
- **Two weapon views.** (a) the black machine gun at lower right (barrel tip about (637,460)), AMMO in the hundreds (start 400, refill to 400/500 at level start and after a prize at f388); (b) a **launcher tube seen from behind, centred, filling the lower middle** with AMMO 3..5 and a red AMMO box (f29, f37, f120-156, f361, f382). **Correction (planner 2026-11-23): the tube is the cannon** (Level_01 Ammo gives 5 shells; AMMO shows shells; the Cannon model of SPEC-GAME-047), so the APC kills at f34, f50, f361 were cannon shells. The weapon strip at the bottom keeps the same eight small icons and the red/blue `M` badge in both views, so the strip is not a selection indicator for the view.
- **Muzzle flash on the machine gun**: an opaque-looking yellow-white core about 105-130 px wide x 110-140 px high (14-18 % of screen height at 768) with a larger soft yellow glow out to about 200 px; centred around (580,480) at 1024x768, i.e. just in front of and a little below the barrel tip (the tip of the gun sits on the right edge of the flash). It does not wash the scene out: sky and ground stay readable around it. Seen in 76 of 466 frames, in runs while firing (f13-26, f44-45, f59-69, f246-254, f389-426). **The brass cases fly out to the right** (a golden cylinder at about (590,260) in f20 and f389, moving across frames).
- **Flash on the launcher**: a bigger white/pale burst at the muzzle plus an impact explosion down range (f249 about 250x200 px, white-cyan).
- **No hit-flash / screen shake visible** in any frame, no vignette; red tint none.
- **Recoil**: no gun displacement could be told apart in f00020 vs f00100 (gun silhouette identical). Not observable at 442 ms.
- **Tracers**: none seen. Bullets are either not drawn or live under ~0.4 s. (The 8 weak "tracer" notes in `timeline.tsv` are small orange/grey dots near the crosshair, treated as impact sparks.)
- **Crosshair** is a thin reddish ring with four ticks, alpha-blended (pink over sky, orange over ground), about 60 px across at 1024x768 centre (512,385); it turns more saturated red over explosions.
- **Impact sparks** near the crosshair (49 frames) and smoke columns/fire after kills (83/24 frames).

## Verdict on SPEC-ENGINE-072 (flash size, alpha, duration)
- Size: the playtest fallback of <= 5 % of screen height is **about 3x too small**; the original flash core is 14-18 % of height. The maintainer's complaint about "full-screen flash" was probably our old build (a full-screen washout); the original flash is a compact bright sprite near the muzzle tip, with brass ejection. Alpha/blend: very bright core suggests additive blending (core saturates to white, edges soft); exact blend and duration need REA (`0x4154B7`).
- Proposal for SPEC-ENGINE-072 (until REA settles values): sprite about 12 % of screen height core with a soft halo, anchored at the barrel tip pushed ahead along the barrel and slightly down, additive, visible only while firing, plus a brass case flying right.

## Differences to ours
| Original | Ours | Sev | Spec |
|---|---|---|---|
| Large compact flash + glow at the barrel, brass ejection | small fallback flash (<= 5 %), no brass seen | S2 | SPEC-ENGINE-072 amend |
| Launcher tube view when the missile weapon is selected, ammo box red when low | exists? (ours L01 shots show only the gun view; not checked in action) | S2 | check in control-channel shots |
| No visible tracers | ours: not checked in action | S3 | SPEC-ENGINE-072/074 |

## Open
- Flash duration and exact placement per weapon (REA).
- Whether the M60/AA gun models exist in rec1: none seen (only MG and tube).

## REA pass 2 (2026-11-23): the flash size conflict is resolved
Both observations are true; details and the recipe are in `spec/re/behaviour-damage.md` section 6. In short: the REA value (scale 0.15 on a 200-unit template = a 30 x 30 world-unit billboard) is right, and the recording (core 14-18 % of the screen height, glow about 200 px, centred 68 px right of and 96 px below the crosshair at 1024 x 768) is right, because the flash is spawned **80 units ahead of the gun mount** for the `AltGun` weapon of level 1 (220 ahead for the twin guns) and the projection has focal length = window width: 30 units at depth 80..120 is 255..380 px on the quad, of which the first five frames of the `ExplodeF` strip fill 60..90 % as glow and 28..47 % as bright core (measured on the texture), giving about 110..180 px core and 200..340 px glow. Blend = screen (material mode 5), white tint, no fade, 5 ticks, plus brass casings (speed 6, gravity 1, spin) for the AltGun/AltGun2 paths only. My proposal above ("about 12 % of screen height core ... additive") is replaced by that recipe; the "<= 5 % of height" fallback is wrong by about 3x.
- Still open: z-order between the flash and the gun model; launcher flash (not re-read).
