# Known gaps and guesses

Everything below is invented, unverified, or unimplemented. No runtime reference captures exist (ADR-0008: Wine GL now works with host Mesa, but BH2.exe has not been captured), so all fidelity is from static reading of `BH2.exe`. Tunables live in `src/engine/tune.h`.

## Assets
- SPEC-ASSET-023 / `src/assets/geom.c`: `ConvertTexturedL` u/v ignore `TxtrAdjust` (formula unknown); `Animated`/`Film` slot arithmetic only recorded.
- SPEC-ASSET-060: `BeachheadIn`/`Out` field meanings partly unknown (MouseInvert/MouseMode vs A/R keys may be swapped).
- sonidos.dat entry 4 assumed signed 8-bit; entry-to-UI-sound mapping guessed (SPEC-UI-051).
- Negative level numbers clamp to 0 (assumption); `.sav` original format unknown (ours: SPEC-UI-032).
- `obh-view` GUI never run in the sandbox; models viewed with vertex colours only.

## Engine / rendering
- Closed by static RE (round 2, specs updated): FOV (SPEC-ENGINE-004), lighting/fog (SPEC-ENGINE-007: software per-vertex lights, no fog; night = searchlight + flares), per-texture blend modes (SPEC-ENGINE-009: mode is the 3rd `SetTexture` argument), terrain texture mapping and tile LOD (SPEC-ENGINE-012/013: baked into the nine tiles, material map unused for drawing), effect kinds/sizes/frame rate (SPEC-ENGINE-040), tracer sizes, in-view gun models (SPEC-GAME-047).
- Still open: `Reflected` (environment-mapped) vertex lighting is drawn flat-lit by the distant-light formula; exact term order of the spot cone/range products; unit polygon shatter on destruction is replaced by a dust cloud (SPEC-ENGINE-041); crosshair size/position is only derived from the Crosshair quad; soldier frame mapping, rotor/turret yaw2, crate/missile/rocket/bomb model slots (`events.c`), HUD missile pips fine positions.
- SPEC-ENGINE-015 / SPEC-ENGINE-001: row 0 = min Z is verified against the tile meshes, handedness inferred; back-face culling off (winding unknown).
- Performance: measured on an Intel Iris Xe (~900 FPS, 40-50k tris, <100 draws; spec/engine/perf.md, `obh --perf`). Not measured on other GPUs or with very busy late-game scenes; the lighting shader and the unit-yaw handling were compiled and unit-tested only where possible (no display in the sandbox).

## Game logic
- Closed (round 2): player missile (280/tick, life 130, guidance 5 deg/tick cone cos 0.8, kill radii), flares (lights only, no decoy), cobra/jet gunfire jitter and bursts, enemy rocket speed/life (SPEC-GAME-031..034 in `spec/game/player-weapons.md`).
- Still "likely": SPEC-GAME-013/014/015/017..020/023/024/026/027/029; tank/jet/cobra state bodies and state numbering (Ghidra lost the case labels), jet/bomber ordnance (0x1F0-0x207, not modelled), cannon splash, bomber drop radius, APC weight merge, CH53/APC deliver-once-then-despawn, C130 drop arena radius 9000, rifle aimed-shot damage.
- Remaining invented values (`src/game/ai.c`, `game.c`): bomber drop radius (600), APC1/APC2 aim tolerance (+-100), cobra rocket-run trigger (simplified), jet destination point, C130 drop radius 9000, launcher anchor offsets of the player missile (+-40).
- Jets skip random course events and terrain probe; pitch/roll of units ignored in model transform.
- Decompiler artifacts to verify at runtime: jets/cobras clearing own active flag at spawn, C130 acceptance box vs radius, raw-coordinate map indexing, Space weapon-skip rule.

## Audio
- SPEC-ENGINE-034: one-shot sample picks (Soldead variant, AltGun sample) partly guessed. Loops are gapless and the module is `src/audio` (SPEC-AUDIO-001..012); XM music via raylib's decoder is not compared with the original.

## UI
- SPEC-UI-060 closed the main button and pull-down rectangles. Still guesses: rectangles of the option pages, level grid, save/load slots, confirm and pause dialogs, name entry, pull-down label-sheet position, which OPTIONS/HELP row opens which page; intro timing (2.5 s) and music assumptions.
- No sliding doors / frame border art (puerta*/borde* TGAs not drawn); vehicle viewer (SPEC-UI-061) is vertex-textured only, no lighting, no vehicle list/highlight frames (art missing from disc); `Texturas` has no UI row (SPEC-UI-062).

## Platform / process
- SPEC-PLAT-001..009: MinGW cross build works and passes 7/7 ctest + headless render under Wine (round 3). Still unverified: native Windows, macOS (toolchain only read), MSVC (flags guarded, never compiled), CI itself, Wine's input/audio devices. The Linux package links the dev raylib dynamically (not portable).
- `src/assets/path.c` uses `sys/stat.h` (fine on MinGW).
- No fidelity comparison against original; v1.0 not tagged.

## Planned revisit: Wine / reference captures
We will try Wine (or XP-machine captures) again later; see ADR-0008. When that works, verify every item above marked guess/static-only against the running original.
