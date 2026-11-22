# Known gaps and guesses

Everything below is invented, unverified, or unimplemented. No runtime reference captures exist (ADR-0008: Wine could not get a GL context), so all fidelity is from static reading of `BH2.exe`. Tunables live in `src/engine/tune.h`.

## Assets
- SPEC-ASSET-023 / `src/assets/geom.c`: `ConvertTexturedL` u/v ignore `TxtrAdjust` (formula unknown); `Animated`/`Film` slot arithmetic only recorded.
- SPEC-ASSET-060: `BeachheadIn`/`Out` field meanings partly unknown (MouseInvert/MouseMode vs A/R keys may be swapped).
- sonidos.dat entry 4 assumed signed 8-bit; entry-to-UI-sound mapping guessed (SPEC-UI-051).
- Negative level numbers clamp to 0 (assumption); `.sav` original format unknown (ours: SPEC-UI-032).
- `obh-view` GUI never run in the sandbox; models viewed with vertex colours only.

## Engine / rendering
- SPEC-ENGINE-004 FOV decoded; SPEC-ENGINE-005/007: sky, fog, lighting, per-class night look and texture blend-mode overrides are guesses (`gfx.c` tex_mode, `tune.h`).
- SPEC-ENGINE-012: mmap class -> terrain texture is a guess; SPEC-ENGINE-013: tile LOD unknown.
- SPEC-ENGINE-015 / SPEC-ENGINE-001: terrain row 0 = min Z and handedness are inferred; back-face culling off (winding unknown).
- Explosion sizes/kinds per unit, soldier frame mapping, rotor/turret yaw2, crate/missile/rocket/bomb model slots (`events.c`), HUD missile pips fine positions.
- SPEC-GAME-047: gun barrels in view not placed; crosshair is a guess.
- Performance not measured on real GPU (software GL ~9 FPS).

## Game logic
- SPEC-GAME-013/014/015/017..020/023/024/026/027/029: marked "likely"; tank/jet/cobra state bodies, state numbering, rocket guidance, flares, cannon splash not decoded.
- Invented values (`src/game/ai.c`, `game.c`): jet/cobra bullet jitter and fire gating, rifle spread, soldier aimed shot damage, missile homing 4-8 deg/tick and "any hit kills", flare decoy, bomber drop radius, APC weight merge, CH53/APC deliver once then despawn, C130 drop arena radius 9000.
- Jets skip random course events and terrain probe; pitch/roll of units ignored in model transform.
- Decompiler artifacts to verify at runtime: jets/cobras clearing own active flag at spawn, C130 acceptance box vs radius, raw-coordinate map indexing, Space weapon-skip rule.

## Audio
- SPEC-ENGINE-034: one-shot sample picks (Soldead variant, AltGun sample) partly guessed. Loops are gapless and the module is `src/audio` (SPEC-AUDIO-001..012); XM music via raylib's decoder is not compared with the original.

## UI
- SPEC-UI-060 closed the main button and pull-down rectangles. Still guesses: rectangles of the option pages, level grid, save/load slots, confirm and pause dialogs, name entry, pull-down label-sheet position, which OPTIONS/HELP row opens which page; intro timing (2.5 s) and music assumptions.
- No sliding doors / frame border art (puerta*/borde* TGAs not drawn); vehicle viewer (SPEC-UI-061) is vertex-textured only, no lighting, no vehicle list/highlight frames (art missing from disc); `Texturas` has no UI row (SPEC-UI-062).

## Platform / process
- SPEC-PLAT-001..006: Windows (MinGW/MSVC) and macOS never built by hand; MSVC unsupported; mingw cross compile untested; FetchContent path and CI untested.
- `src/assets/path.c` uses `sys/stat.h` (fine on MinGW).
- No fidelity comparison against original; v1.0 not tagged.

## Planned revisit: Wine / reference captures
We will try Wine (or XP-machine captures) again later; see ADR-0008. When that works, verify every item above marked guess/static-only against the running original.
