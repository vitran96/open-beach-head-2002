# Soldiers, APC ramp and CH53 offload: what rec2 shows (frame-observable part of FX-25)
- Card: FX-25   - Author tier: elephant   - Date: 2026-11-24
- Sources: rec2 recordings `vid-2026-11-23T18-16-09-068Z` (APC, level 4), `vid-2026-11-23T18-24-33-171Z` (CH53, level 11, night), `vid-2026-11-23T18-29-40-067Z` (soldiers, level 6); findings `out/analysis/rec2/apc.md`, `ch53.md`, `soldiers.md`, `ch53-work/sky_stat.tsv`. Spec text: `spec/game/enemy-ai.md` SPEC-GAME-080..085, `spec/engine/renderer.md` SPEC-ENGINE-075/076. Status: **mostly not observable**. The recordings cannot answer the FX-25 questions: units are 50-70 px wide at 800x600 at the recorded distances, soldiers are under ~4 px, the camera turns during the shots, level 11 is night with no CH53 seen, and level 6 shows no identifiable infantry.

Evidence format: `<recording folder> f<frame> <ms>`. Frame and ms come from each recording's `frames.tsv`.

## Matches
- **Soldier cluster beside the APC.** About 4-6 figures stay at the APC's near side from f1054 (37999 ms) to f1072 (38666 ms) in `vid-2026-11-23T18-16-09-068Z`. This fits six exit soldiers that stay near the hull (SPEC-GAME-080). Only the count is compared; spacing and positions are not measured.
- **Grenade arc is ballistic.** In `vid-2026-11-23T18-29-40-067Z` a grenade-like dark object enters at the top right at f1759 (63828 ms), descends from right to left, and leaves at the bottom left at f1771 (64262 ms). That is about 12 frames (0.43 s) of flight. The falling arc fits the gravity-driven projectile of SPEC-GAME-085. Launch point and speed are not compared.

## Differs
- None established. No observation contradicts SPEC-GAME-080..085 or SPEC-ENGINE-075/076. The findings measured no value that the spec fixes precisely enough to show a difference.

## Not observable
- **APC ramp angle and sign** (SPEC-ENGINE-075, ours RotateX(+a)). The rear face is never on screen in `vid-2026-11-23T18-16-09-068Z` (f988-1120, 35.4-39.2 s). The ramp is under 15 px, and the camera yaws (dx=45 turns). Start/end angle and swing direction are unknown.
- **Exit spacing** (SPEC-GAME-080: 10 +-1 ticks, about 290 ms at the Wine rate of ~34.5 ticks/s; ours runs 32/s, SPEC-GAME-049). The first exit happens off-screen to the right while the camera yaws, so no two exits are measured.
- **Where soldiers appear against the hull** (SPEC-GAME-080 offsets 110 to -190). Soldiers are first seen at f1048 (37782 ms) already grouped beside the APC. The exits before that are out of view.
- **Run versus strafe look** (SPEC-GAME-084: 8.0 and 4.0 per tick). Soldiers in `vid-2026-11-23T18-29-40-067Z` are under ~4 px. No walking figure was identified.
- **Settling radius ~700** (SPEC-GAME-083). Same cause as above: no soldier was resolved, so no approach or stop point was seen.
- **Grenade terrain end** (SPEC-GAME-085, OPEN). The grenade leaves the frame at the bottom left at f1771. Frames after that were not checked at full resolution, so ground impact is not confirmed.
- **Paratrooper behaviour** (SPEC-GAME-082). No paratrooper is identified in `vid-2026-11-23T18-29-40-067Z`. Small dark shapes under helicopters at f700-1007 (25.4-36.7 s) have unresolved pose, and may be aircraft.
- **CH53 offload and ramp** (SPEC-GAME-081, SPEC-ENGINE-075 CH53 0..35). `vid-2026-11-23T18-24-33-171Z` is night. No CH53 appears in any sampled frame (every 20 frames over 0-300, every 38 and 114 over the whole clip). The sky-strip brightness scan is now complete (1816 rows, `ch53-work/sky_stat.tsv`): mean luma 0.022-0.099, bright fraction 0.012-0.142 across the clip. No sighting is confirmed from it. Its spikes were not mapped to events. The 6 s camera turns may bring the sky into view later; not verified.

## Open
- **Crate drops** under parachutes at f1488-1583 (53.98-57.35 s) in `vid-2026-11-23T18-29-40-067Z`. They look like cargo, not troops. No spec text was compared, so this is left open. It may be a prize drop (SPEC-GAME-018 parent link), not a soldier drop.
- **Grenade ground end** (see Not observable). Needs frames after f1771 at full resolution.
- **Sky-scan spikes** in `ch53-work/sky_stat.tsv`: find which frames match the sky/CH53 and check whether they are aircraft or flashes.
- **Recapture recommendation** (for the FX-25 questions):
  1. Record at a fixed camera with no turning. The turns break every comparison.
  2. Place the player close to the APC or CH53, or take a zoom crop at native resolution, so the units are more than 50-70 px.
  3. Use a dedicated level or scenario where the APC stops in front of the camera, so the rear ramp is visible. Not seen from behind in this recording.
  4. Capture a night flare in the level 11 scene, to check whether the CH53 is visible at night.
- "Compare with OUR game" was **not** done here. It is carried by the new card **FX-27** (recapture plus side-by-side comparison).
