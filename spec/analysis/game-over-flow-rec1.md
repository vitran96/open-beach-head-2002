# Game-over flow seen in rec1 (frame-observable part of F-D1, F-D2)
- Cards: F-D1 (recording half; REA half is owned by the REA elephant), F-D2   - Author tier: elephant   - Date: 2026-11-23
- Sources: rec1 `events.log`, game frames f00456..f00465, menu frames f00000..f00013, `out/wine/game/BH2Game/BeachheadIn/Out`, `BH2002.ini`. Status: findings.

## Timeline (ms since recording start)
| ms | event |
|---|---|
| 201594 | f456: shield bar empty, **GAME OVER** banner drawn (black rounded box, white bold text, centre, on top of the live view) |
| 201594..205741 | f456..f465: the 3D view keeps running behind the banner: soldiers keep advancing and one fires (muzzle flash on a soldier f457). The player gun is still drawn; crosshair still drawn. |
| 205903 | menu window `bh2.ews` opens (black, 640x480) |
| 207175 | game window `bh2.exe` closes (1272 ms after the menu appeared) |
| 207370 | menu f01: camo frame with **no buttons and a narrow video panel** (mountain scene) in the middle: the panel closes (f02 shows only a thin vertical line, 358 ms later). This is the "frame slides in / door" animation. |
| 208086 | menu f03: buttons FILE OPTIONS CREDITS HELP QUIT and WEAPONS CHART, PLAY, SCORE CHART are there; **FILE pull-down open**, five rows SAVE GAME, LOAD GAME, CONTINUE GAME, NEW GAME, EXIT GAME, text faded in (about half alpha at f03-f04, full at f05-f07), nothing highlighted at first. No intro cards. |
| 208445..209519 | cursor moved onto EXIT GAME (highlight bar on that row appears f07 at the latest) |
| 211623.. | pull-down closed, closing video (Digital Fusion / FUSIONGAMES.com) in a panel that widens, then fills the window (f10..f13) |
| 216676 | menu, launcher both close; recording ends |

## Verdicts
- **Lose countdown ~ 150 ticks confirmed.** From the banner (201594) to the menu start (205903) is 4309 ms, the same as `behaviour-player.md` (150 ticks, about 4.3 s, implies about 35 ticks/s). So the menu is launched exactly when the countdown ends, and the game process then needs ~1.3 s to shut down: this **explains the 1.3 s overlap** of the two windows. (Confirms SPEC-UI-088 timing; amend its wording, see next.)
- **SPEC-UI-088 amend**: the playtest text says the simulation, rendering and input stop at death. In the original, world, enemies and rendering **keep running with the GAME OVER banner for the whole countdown** (our `GS_LOST_COUNT` does the same); only after the countdown does the game leave for the front-end. Proposed wording: "banner + world keep running for 150 ticks, then exit to the front-end". Input during the countdown: not observable.
- **FILE pull-down open by default after a game: confirmed** (menu f03-f06, no item highlighted until the cursor arrives, frame slides in, no intro). SPEC-UI-086/088 stand. The list **fades in** (about 0.7 s) after the door animation, which our spec does not mention (S3, add to SPEC-UI-088 wording). The first menu frame is black (f00, 205999) and the door animation starts only after the game window closed (207175).
- **Score chart entry**: died on level 2, lowest table entry 5 (ini), the ini after the run still holds the shipped defaults and the menu opened the main screen, not the score chart. Consistent with SPEC-UI-086's strict rule (level reached must beat the lowest score, 2 < 5). Not a test of the positive case.
- **Music/sound** on game over: not observable (no audio in rec1).
- **Menu after game starts without the title/intro**: confirmed (f01 is already the frame).

## Run files (F-D2; `out/analysis/rec1/files.txt` has the long form)
- `BeachheadIn` = `1, 1024, 1, 0, 1, 16`: level 1, width 1024, MouseInvert 1 (third), MouseMode 0 (fourth), Fx 1, colour depth 16. Matches the ini (Resolution=2, MouseMode=0, MouseInvert=1, Fx=1) and the order in `spec/re/menu-flow.md`.
- `BeachheadOut` = `0, 2`: end state 0 (died), level 2. Level 1 was completed (rec1 f326 NEXT LEVEL, f331 Level 2).
- `BH2002.ini` after the run: scores and names unchanged (defaults).

## Differences to our build
| Original | Ours | Sev | Spec |
|---|---|---|---|
| World runs on during GAME OVER countdown, then exit | `GS_LOST_COUNT` runs on; playtest item 1 text says stops | S3 (wording) | SPEC-UI-088 |
| Closing video after EXIT GAME, widening panel then fullscreen (>= 5 s) | not specified; `ui_flow` has END screen only | S3 | propose SPEC-UI-091 |
| Menu window is up ~1.3 s before the game window closes (not user-visible except as black) | n/a (single process) | none | note only |

## Open
- What the click on EXIT GAME writes/returns (exit code 0 = quit everything per SPEC-UI-001) is REA territory.
- Whether PLAY/NEW GAME immediately after the game restarts at level 2 (continue) or 1: not in rec1.
