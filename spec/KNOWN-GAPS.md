# Known gaps and guesses

Everything below is invented, unverified, or unimplemented. No runtime reference captures exist (ADR-0008: Wine GL now works with host Mesa, but BH2.exe has not been captured), so all fidelity is from static reading of `BH2.exe`. Tunables live in `src/engine/tune.h`.

## Assets
- SPEC-ASSET-023 / `src/assets/geom.c`: `ConvertTexturedL` u/v ignore `TxtrAdjust` (formula unknown); `Animated`/`Film` slot arithmetic only recorded.
- SPEC-ASSET-060: closed (round 3): BeachheadIn order level, width, MouseInvert (= loose flag), MouseMode (= pitch invert), Fx, 16 (SPEC-UI-023); the game's pitch/yaw code confirms it.
- sonidos.dat entry 4 signedness unverified (never played by the menu); UI sound mapping closed (SPEC-UI-051). Negative level numbers clamp to 0 (assumption). `.sav` original format implemented (SPEC-UI-084).
- `obh-view` GUI never run in the sandbox; models viewed with vertex colours only.

## Engine / rendering
- Closed by static RE (round 2, specs updated): FOV (SPEC-ENGINE-004), lighting/fog (SPEC-ENGINE-007: software per-vertex lights, no fog; night = searchlight + flares), per-texture blend modes (SPEC-ENGINE-009: mode is the 3rd `SetTexture` argument), terrain texture mapping and tile LOD (SPEC-ENGINE-012/013: baked into the nine tiles, material map unused for drawing), effect kinds/sizes/frame rate (SPEC-ENGINE-040), tracer sizes, in-view gun models (SPEC-GAME-047).
- Closed (round 3): `Reflected` guns are unlit sphere-mapped (SPEC-ENGINE-042; gun now draws dark GunMetal with highlights), polygon shatter of destroyed units (SPEC-ENGINE-041, 40 pieces / 20 for APC), crosshair size/colour/offset (W/14 px, SPEC-GAME-047), crate/missile/rocket/bomb/soldier model slots (entity index = Geometry object, SPEC-GAME-035).
- Still open: exact term order of the spot cone/range products (port: `N.l x cone x range`); soldier sprite frame mapping (soldier entities draw Soldiers objects 358..453 but the state -> object/frame table at 0x476FA0 is not decoded; the port keeps the approximate `eng_soldier_frame`); rotor/turret yaw2 phase mapping; model pitch/roll of flying shots and pitch/roll of units (EngModel has yaw only); HUD missile pip fine positions.
- SPEC-ENGINE-015 / SPEC-ENGINE-001: row 0 = min Z is verified against the tile meshes, handedness inferred; back-face culling off (winding unknown).
- Performance: measured on an Intel Iris Xe (~900 FPS, 40-50k tris, <100 draws; spec/engine/perf.md, `obh --perf`). Not measured on other GPUs or with very busy late-game scenes; the lighting shader and the unit-yaw handling were compiled and unit-tested only where possible (no display in the sandbox).

## Game logic
- Closed (round 2): player missile (280/tick, life 130, guidance 5 deg/tick cone cos 0.8, kill radii), flares (lights only, no decoy), cobra/jet gunfire jitter and bursts, enemy rocket speed/life (SPEC-GAME-031..034 in `spec/game/player-weapons.md`).
- State numbering is now exact for tank, APC, C130, jet, bomber, cobra and CH53 (`spec/game/states.md`, jump tables read from the exe; names in `spec/re/exe-names.tsv`). Jet ordnance is dead code in the original (SPEC-GAME-053) and bomber ordnance is implemented (SPEC-GAME-054: 18000 acquire, 4 ballistic bombs 8 ticks apart, soldiers within 500). Still "likely": the per-state bodies not re-read this round (tank/APC steering and goal logic, CH53 landing, soldier switch 0x11..0x4A, CH53/APC deliver-once-then-despawn simplification), cannon splash, APC weight merge, rifle aimed-shot damage, jet terrain probe (port: fixed 500 clearance), jet/cobra yaw-rate smoothing (port: direct rate).
- Replaced by exe values (round 3): bomber radius (18000 + 4 drops), APC aim tolerance (dot >= 0.9996, shots along the gun axis), C130 drop trigger (acceptance box 5000/9000, no outer radius), launcher anchors (+-100), cobra rocket run (R in [50,50+a], outside 10000, 4 rockets 8 ticks apart), jet destination (none: straight heading; return goal (0,800,0)), jet fire every 2nd tick. Remaining invented: cobra turn-back-to-arena rule (state 3/4 analogue), jet climb altitude choice in state 7, bomb/rocket victim lists beyond soldiers (vehicles are never hit by ordnance in the code read).
- Jets now run the dice events (SPEC-GAME-053) but skip the terrain probe; pitch/roll of units ignored in model transform.
- Decompiler artifacts to verify at runtime: jets/cobras clearing own active flag at spawn, C130 acceptance box vs radius, raw-coordinate map indexing, Space weapon-skip rule.

## Audio
- SPEC-ENGINE-034: one-shot sample picks (Soldead variant, AltGun sample) partly guessed. Loops are gapless and the module is `src/audio` (SPEC-AUDIO-001..012); XM music via raylib's decoder is not compared with the original.

## UI
- Round 3 closed by static RE of bh2.ews: all page/option/slot/vehicle/icon rectangles, pull-down label sheet position, HELP/OPTIONS row mapping, doors and frame art, intro order and timing, title screen, sound mapping, exit-code protocol, original .sav, BeachheadIn order, Texturas (dead in the original), score semantics (SPEC-UI-001..090). The original has no level grid and no quit dialog; we dropped both.
- Still open: vehicle data tabs SCHEMATIC / TESTIMONIALS / DATA and the screenshot-frame art (absent from disc); what the original shows after level 99 (our END screen is invented); our pause dialog; `Menu.xm` order-range loop (12..31) not reproduced; door/frame timing assumes 60 fps; hover bar and bullet art choices (flechita as bullet, cuadrados arrow as cursor) inferred from sprite sheets; title hover extras positions from decompiled constants never seen on screen; music fade during the final card; the yaw polarity/loose-tight label swap is an original quirk we deliberately do not copy.
- Vehicle viewer (SPEC-UI-061) is vertex-textured only, no lighting.

## Platform / process
- SPEC-PLAT-001..009: MinGW cross build works and passes 7/7 ctest + headless render under Wine (round 3). Still unverified: native Windows, macOS (toolchain only read), MSVC (flags guarded, never compiled), CI itself, Wine's input/audio devices. The Linux package links the dev raylib dynamically (not portable).
- `src/assets/path.c` uses `sys/stat.h` (fine on MinGW).
- No fidelity comparison against original; v1.0 not tagged.

## Planned revisit: Wine / reference captures
We will try Wine (or XP-machine captures) again later; see ADR-0008. When that works, verify every item above marked guess/static-only against the running original.

## Wine findings (original BH2.exe observed, round 4)
The original game runs visibly under nix Wine (ADR-0008 d). Frames of levels 1, 3, 9 are in `out/ref/` (ignored). Observations below are `confidence: observed` unless noted; initial view yaw drifts with the (unscripted) mouse, so only gross look is compared. Handedness is consistent (hill left, sea/valley right in level 3, same as ours).
- **Pitch / horizon**: the original horizon sits at about 25-30% of the screen height (camera looks roughly 8-10 degrees down) in every frame; ours sits at about 53% (pitch 0). Check the initial pitch (and pitch the mouse start position implies) in `src/game`/`camera`.
- **Sky**: original sky is paler, hazy toward the horizon, clouds thinner and more spread; ours is a deeper saturated blue with large clouds. Compare SkyN/Sky texture choice, tint and the mapping scale/offset.
- **Far terrain**: original shows textured mountain ridges (red, purple, scrub, a waterfall) as a wall along the horizon; ours shows a flat plain and a sea strip. Check far-tile (TerrainFarN) placement, height scale and fog/haze.
- **Near terrain**: original foreground is yellow-brown and smooth (bilinear, blurry), mid-field green; ours is greener and sharper. Check TerrainClose texture tint/filtering and class-to-texture mapping.
- **HUD**: original bars are labelled `SHIELD`, `ENEMY`, `AMMO 400` (shield and enemy show no number; only ammo does), larger pixel font; bars are flat dark with a green/orange fill; `Level N` is red on navy. Ours prints `SHIELD 82`, `ENEMY 60` in a tiny font. Original shows a jet icon plus a `B` badge left of the weapon `M` icon in level 9 (jet/bomber group); ours draws a white blob there.
- **Gun / crosshair**: M60 position, size and the red circular crosshair at screen centre match ours closely (good).
- **Window**: BeachheadIn 2nd int = 800 gives an 800x600 window (not 640x480); ours defaults to 1024x768.
- **Not done**: bh2.ews menu (launcher files not in the copied game dir), enemy action frames (no input injection: no xdotool/ydotool on the host), frame timing (no counter captured), lighting at night levels (level 3 is not night in the original frames), explosions.
