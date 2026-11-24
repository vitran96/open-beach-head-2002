# 0021. Scripted play of the original (xdotool in the private display)
- Status: accepted
- Date: 2026-11-24
## Context
ADR-0020 records the original in a private Xvfb display, but a person still had to play it (FX-16, FX-27, FX-28 wait for the maintainer; Wine capture could not inject input). Weapons bursts, Esc paths and soldier close-ups are repeatable, so a script can do them.

## Decision
- `flake.nix` adds `xdotool` (project-local). `tools/wine-ref/play.mjs SCENARIO [LEVEL]` starts `video.mjs original`, then injects mouse and keys through XTEST into that display. Every action is logged into the recording's `events.log` on the same clock as `frames.tsv`, so effects can be timed against the inputs. `play.mjs list` shows the scenarios (night, tanks, weapons, esc-play, esc-gameover, apc, ch53, squad, soldiers, jets, jets24).
- Control model used by the scripts is `spec/game/camera-input.md`: yaw is a rate from the offset to (320,240), pitch is a delta, left button fires. Scenarios turn on the shield cheat (`2`) unless the point is to die.
- `BH2.exe` starts straight from `BeachheadIn`, so no launcher or menu is clicked. `scripts/wine-play.mjs [LEVEL]` does the same for a human on the desktop.
- `tools/wine-ref/watch.mjs LEVEL...` records a person playing on the real desktop with wf-recorder, one folder per level (the human fallback).
- `frames.mjs stat` adds mean luma and bright fraction of a crop per frame (flash and light timing).
- `yt-dlp` was in `flake.nix` for a while and was removed again 2026-11-24 (the videos are supplied by the maintainer, nothing downloads them).
## Consequences
- FX-16/27/28 no longer need a human for input; they still need an analysis pass of the recordings. Recordings stay under `out/ref/` (ADR-0002: never committed).
- Timing is still bounded by the original's render rate under Wine (about 11 fps, ADR-0020); the game logic is wall-clock, so ms values hold.
- Scripted mouse timing is open loop (`sleep`), so yaw angles are approximate; use `events.log` marks, not the commanded values, as truth.
