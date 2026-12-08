# Verify ours against the original values (FX-15)
Method: `node scripts/run.mjs --control --hidden --level 1 --seed 42`, driven over the control socket (`spec/debug/control-channel.md`), screenshots in `out/verify/FX-15/` (800x600 hidden window, so HUD boxes sit at their 640x480 layout plus dX = 160, dY = 120). Bar widths are pixel counts on a row of the screenshot that avoids the label text. Date 2026-11-23.

| # | Check | Original value (source) | Ours | Result |
|---|---|---|---|---|
| 1 | ENEMY total on level 1 | 38 (SPEC-GAME-008, rec1 `hud-bars.tsv`) | `state`: enemy 38, enemy_total 38 | pass |
| 2 | ENEMY bar steps | 100 * ENEMY / TOTAL px; weights tank 10, APC1 6, cobra 10 (rec1: -15.8 % for an APC1) | spawn + `kill_next`: 38 -> 28 -> 22 -> 12 -> 2, bar 73 / 57 / 31 / 5 px, equal to floor(100 * ENEMY / 38) each time | pass |
| 3 | Ammo bar, machine gun | rounds / 5 px, green (SPEC-ENGINE-006) | 400 rounds -> 80 px, 380 after a burst -> 76 px. The earlier "68 px" reading (KNOWN-GAPS 18) was a row through the label text, not a bug | pass |
| 4 | Cannon view and AMMO = shells | cannon tube view, AMMO shows shells, 5 px per shell, red at or below 25 (rec1 f29) | Space selects the cannon; label `AMMO 5`; bar 25 px, red; one shell lost per shot | pass |
| 5 | Space cycle | gun -> cannon always; cannon -> gun if bullets > 0, else pistol if clip > 0, else gun; pistol -> cannon always; shells never tested (SPEC-GAME-137; original traces wpn-cycle, wpn-noammo) | with ammo in all three the index runs 0,1,0,1,... (pistol only with bullets == 0 or key G); the 2026-12-05 expectation 0,1,2,0,1,2 is superseded; lockstep wpn-cycle and wpn-noammo seeds 1, 2 match 260/260 | pass |
| 6 | Tracers and muzzle events | player flash 5 ticks, brass for AltGun, soldier tracer flash (SPEC-ENGINE-072, SPEC-GAME-021b); not measurable in rec1 below 440 ms | `events` while firing: `fx_muzzle`, `fx_brass`, `snd_mg`; cannon adds `snd_cannon`, `fx_explosion`, `fx_smoke`; soldiers emit `snd_rifle` + tracer `fx_muzzle` | pass (events only) |
| 7 | Hit feedback | impact dust/explosion on ground and armour, no extra hit flash seen in rec1 | `fx_dust`, `fx_explosion`, `snd_exmuffle` after the bursts | pass (events only) |
| 8 | Esc in play -> front-end with FILE pull-down | Esc ends the run, FILE pull-down open (SPEC-GAME-061, SPEC-UI-088) | `key ESCAPE press` -> `screen` menu within 5 frames; after the doors open the FILE rows SAVE / LOAD / CONTINUE / NEW / EXIT GAME are shown (`file2.png`) | pass |
| 9 | EXIT GAME card sequence | doors/frame close, `final.tga` for 3 s, then exit (rec1 menu f10-f13, SPEC-UI-084a) | click on EXIT GAME: doors closing at 0.6 s (`exit_607.png`), Digital Fusion card at 2.2 s (`exit_2196.png`), process gone after the card | pass |
| 10 | HUD label font | light-grey caps about 10 px, centred (rec1 f100) | caps 10 px high, SHIELD 50 px wide vs 48 px, colour (232,228,232) (FX-12) | pass within 2 px |
| 11 | Control `ui` command while playing | n/a (tooling) | `ui {screen:"file"}` during play is ignored (screen stays `play`); Esc is the way into the front-end | tooling gap, KNOWN-GAPS 24 (fixed in DBG-12: `ui` now ends the run first) |
| 12 | `kill_*` cheats on level units | n/a (tooling) | act on spawned units only (`killed 0` for the level's own units), so ENEMY steps were checked with spawned units | tooling gap, KNOWN-GAPS 25 |

No game-fidelity mismatch was found. The two tooling rows are dev-only limits.

## Shadows (SPEC-ENGINE-073), 2026-11-23
Method: `node scripts/run.mjs --control --hidden --level 9 --seed 5 --dev`, units spawned with `cheat spawn`, camera via `free_fly`/`fly_to`, A/B with `hide_shadows`. Shots in `out/verify/shadows/` (`<kind>-on.png`, `<kind>-off.png`, `cobra-gun-*.png`). Reference: rec1 `bh2.exe-13` f64 and f296 (cobra over level 1).
| Kind | Result |
|---|---|
| Cobra | Draped helicopter silhouette (fuselage, rotor disc, tail) on the ground below the unit, same look as rec1 f64/f296. Darkening ratio on the ground: ours 0.39 (53/136 on the green channel), rec1 about 0.38-0.41 (f296 41/107, 60/146). Pass |
| CH53 | Large silhouette with the rotor blades on the ground, no slab, no z-fighting. No rec1 frame shows a CH53 shadow. Pass (visual only) |
| Tank, APC1 | Thin dark contact shadow under and beside the hull, follows the terrain. No rec1 frame has one. Pass (visual only) |
Nothing needed fixing. Tooling note: `fly_to` shows an APC only after it is within the draw distance; the first test spawn at z=5000 was not drawn.

## Soldier blast frames (SPEC-ENGINE-010a, states 0x46..0x4A), 2026-11-23
Missile ground impact near 12 spawned soldiers (control channel, level 9 seed 5, `out/verify/FX-09b/blast-{1,3,6,12}.png`): the soldier in range becomes `SO_BLAST` (state 8), flies up and away (y 328 -> 585 over 13 ticks, x drift +9 per tick) and shows the thrown pose from the second strip; unit tests `test_soldier_blast` and the frame check in `tests/engine/test_input.c`. Not measurable in rec1 (440 ms frames). Gap: a player shell's ground impact does not blast soldiers (the original has four blast sites; ours has bomb, rocket and missile).
