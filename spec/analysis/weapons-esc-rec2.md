# Weapons, muzzle flash and Esc / game over: what rec2 shows
- Card: FX-16 (weapons, Esc parts)   - Author tier: elephant   - Date: 2026-11-24
- Sources: rec2 scratch findings `out/analysis/rec2/weapons.md`, `out/analysis/rec2/esc.md`; recordings (under `out/ref/`): weapons `vid-2026-11-23T18-45-48-201Z` (level 1, 800x600, 28 fps), esc-play `vid-2026-11-23T19-01-44-029Z` (level 3), esc-gameover `vid-2026-11-23T19-06-43-133Z` (level 10). Status: findings, first pass. Event marks lead or lag the video by 60-170 ms; frame gaps are about 37 ms, so durations under ~80 ms are rough.
- Tick = about 29.4 ms (34 Hz, `T_TICK_HZ 34`). Ms = recording clock; frame = index in `frames/NNNNNN.png`.

## Matches
- **Pistol: one shot per press, ammo -1 per shot.** One flash (frames 826-829, 34617-34742 ms), no repeat in 6 s of hold. AMMO 15 at 34305 -> 14 at 34942 ms. (`weapons`, pistol-burst 34479). Spec: `spec/re/behaviour-weapons.md` pistol row.
- **Cannon flash length.** 3-4 frames, 100-115 ms (W2 frames 186-189 from the 10091 ms burst). Spec: 5 ticks, about 145 ms, SPEC-ENGINE-072. Within the frame-gap tolerance.
- **Missile: one launch, one ammo decrement.** AMMO 14 at 42417 -> 13 at 43017 ms (missile-burst 42614, frames 1053-1252). Spec `SPEC-GAME-032` says "needs missiles > 0" but does not write the decrement: add it there.
- **Missile exhaust trail.** Visible 42305-42792 ms (frames 1040-1064); spec SPEC-GAME-032 and SPEC-ENGINE-040 (SMOKEWHITE row, one puff per tick).
- **Esc in play: no dialog.** Frames 163-164 (6116, 6150 ms) show plain gameplay after the key at 6112 ms; no pause dialog, no menu (esc-play). Matches SPEC-GAME-061 and ADR-0014 (no pause dialog).
- **Esc in play: the run ends at once.** Picture goes black at frame 165, 6202 ms, 91 ms after the key (esc-play, key at 6111-6112 ms). Matches SPEC-GAME-061 ("Esc ends the run at once").
- **Game over: the world keeps running behind the banner.** GAME OVER banner first at frame 1246, 46074 ms; game keeps running at frames 1247 (46108), 1289 (47625), 1380 (51108), 1394 (51625) (esc-gameover). Matches SPEC-UI-088 (150-tick countdown, world runs).

## Differs
- **Rifle-like gun fire rate: about 9.0-9.1 shots/s, not 9.8.** Period 111 ms (W1, frames 6-60, 2017-8017 ms) and 110 ms (W3, 18219 burst, frames 393-576). The spec is 2 shots per 7 ticks (about 103 ms, 9.8/s). Slower by about 8 %; identity of W1/W3 is unknown (AltGun would be 11.5/s). Amends the machine-gun row in `spec/re/behaviour-weapons.md` (no SPEC ID; propose one under SPEC-GAME-0xx).
- **Rifle flash duration: 40-70 ms (one bright frame, decay over ~2 frames), not 5 ticks (about 145 ms).** Evidence frames 6-60 (W1, 2017-8017 ms); W3 burst frames 393-576 (18219 ms). Amends SPEC-ENGINE-072 ("strip frames 0..4 on five consecutive ticks"). Caveat: at 28 fps a 4-5 frame flash should be visible, so the short duration is likely real; confirm at a higher capture rate.
- **Rifle flash size: about 60-80 px at 800x600 (10-13 % of height), not 14-23 %.** Evidence frames 60-65 (`_sheet-g1.png`, 4155-4292 ms). Measured with a white threshold on a fixed crop. Amends SPEC-ENGINE-072 size (core 14-23 % of height from rec1).
- **Cannon fire rate: about 1.0-1.1 s apart, not about 0.88 s.** W2 mean 1117 ms (shots 10155, 11155, 12242, 13367, 14542, 15742 ms); W4 mean 1010 ms (26405-31455 ms). Spec is a 30-tick cooldown (about 0.88 s). Amends the cannon row in `spec/re/behaviour-weapons.md` (no SPEC ID).
- **No travelling tracer for any weapon.** Rifle: yellow spark at the aim point, 250-350 ms (frames 5-13, 2092-2355 ms), then a grey dust column ~15 x 40 px (frames 15-25, 2442-2792 ms). Cannon: yellow dot 10292-10555 ms, then black smoke ~70-80 px (frames 202-206, 10692-10817 ms); W4 impact frames 600-613. Pistol: spark 34655-34742 ms. Amends the machine-gun note "tracer + smoke puff on ground hit" in `spec/re/behaviour-weapons.md` and the player-shot row of SPEC-ENGINE-040. Caveat: a 500-units-per-tick bullet may be too fast for 28 fps to show.
- **Ammo does not decrement for rifle or cannon bursts.** Rifle AMMO 400 at 2017 and 8517 ms (W1, about 54 shots); W3 400 at 18105 and 24805 ms. Cannon AMMO 5 at 10155 and 16655 ms (W2, 6 shots); W4 AMMO 5 at 26405 and 32942 ms (6 shots). Spec: -1 per shot in the ammo column of `spec/re/behaviour-weapons.md`. Possible cause: the HUD updates only on reload; not resolved.
- **Casings.** Rifle casings seen right-hand side: frames 61-65 (4155-4292 ms) and frames 420-425 (19105-19292 ms). Pistol casing: frames 830-831 (34767-34805 ms). Not seen for the cannon in 6 + 6 shots. Spec SPEC-ENGINE-072: brass only for AltGun / AltGun2, and the cannon has two. Pistol casing is a Differs (spec has none); the cannon result is a Differs unless the casing is too short-lived to catch (150-250 ms).
- **Game-over banner shown about 5.6 s, not the 150-tick (about 4.3 s) countdown.** Banner from 46074 ms (frame 1246) to the black at frame 1396, 51677 ms. rec1 measured banner-to-menu at 4309 ms (`spec/analysis/game-over-flow-rec1.md`). Amends SPEC-UI-088 ("150-tick countdown"). Caveat: one run only; the 5.6 s may include the death animation.

## Not observable
- **Recoil and camera shake:** not measured in rec2 (gun looks still by eye, no numbers). Spec SPEC-GAME-044 covers the shake; no check possible here.
- **Front-end after Esc (play) and after game over:** the private Xvfb run has no launcher or menu process, so black means the game window closed. No FILE pull-down, no entrance. SPEC-UI-088 and SPEC-UI-086 cannot be checked from this capture. Esc at 53629 ms in esc-gameover causes no visible change because the screen is already black.
- **Game process exit in play and game over:** black with the pointer stays from frame 166 (6219 ms) to record-stop (12641 ms) in esc-play; game.log has only X keymap warnings. Not known whether the process exits or only the window disappears.
- **Banner delay:** GAME OVER appears 759 ms after the shield empties (frame 1225, 45315 ms -> frame 1246, 46074 ms). Spec does not say when death starts; no spec value to compare.
- **Black screen at 51.7 s in esc-gameover (frames 1396-1397, 51677-51694 ms):** no menu first, cause not known (timer, window close or crash). The Esc at 53629 ms came 1.9 s later.
- **Missile flight speed:** first seen 42117 ms (frame 1045), impact 42792 ms (frame 1064), about 0.7 s. Spec 280 per tick (about 24 ticks = about 6,700 units if straight), but the target distance was not measured.

## Open
- **Rifle identity:** is W1/W3 the default twin gun (9.8/s spec) or AltGun (11.5/s spec)? Same model and ammo as each other; not resolved.
- **Ammo display:** does the AMMO counter update only at reload? Needs a longer capture with a reload.
- **Tracer and casing at a higher frame rate:** fast bullets and casings (150-250 ms) may be below 28 fps sampling.
- **Flash z-order against the gun model:** open (see `spec/re/behaviour-damage.md` section 6).
- **Second game-over recording:** needed to settle the banner length (5.6 s vs 4.3 s) and the 759 ms delay.
- **Pending capture:** night (Spotlight) level and tank level, to be added by someone else. Not in this card.
