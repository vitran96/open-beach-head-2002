# Behaviour: level flow and game loop timing
- Card: P1-16   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2.exe` 0x40101D, 0x429201, 0x4021C4; `Level_NN`
- Status: draft. `static-only`.

## Per-tick order (one game tick)
1. Read the pending keyboard message and the mouse position; update weapon state, camera yaw/pitch.
2. Wait until at least 29 ms since the last tick when the frame limiter flag is on (it is on by default: Wine measured about 34.5 ticks/s, Windows 32 ticks/s, ours 32, SPEC-GAME-049). With the limiter off the game runs as fast as the machine allows (speeds are per tick, so the game would run too fast).
3. Clear the back buffer and Z-buffer; update the camera and entities (`0x403CA9`, `0x403D26`), enemy AI and movement (`0x4051C8`), projectiles, collisions and kills (`0x4154B7`), draw scene and meters (`0x4021C4`), draw HUD text (`0x402A1C`), flip to the primary surface.
4. Advance fixed animation counters (cycles of 2..6 ticks and four rotation phases at 4.1, 6.0, 9.5, 12.2 degrees per tick used for rotors/props) and run end-of-tick housekeeping (`0x4050F1`).

## Level start (`0x429201`)
Reset all entities and pools; shield 100; pistol clip 15; message timer 150; read `Level_NN`; apply `Ammo`, `Aggression`, `Daytime` (otherwise night with spotlight), `Crosshair`, `AltGun`/`AltGun2`, `Bombers`; compute the ENEMY total. Weapon at start: machine gun; if the level gives 0 bullets the pistol (mode 2) is selected and the HUD shows its clip.
Night levels: dark sky, searchlight, flares available.

## Transitions
Playing -> level complete (ENEMY 0) -> 150 ticks -> next level. Playing -> shield 0 -> 150-tick countdown (world keeps running, GAME OVER picture, input frozen) -> run-state 0, `BeachheadOut` written, process exits (confirmed, 0x4021C4/0x4291B5). Esc -> run-state 1 at once -> same exit path. P pauses the whole tick. See `behaviour-damage.md` section 8.

## Open questions
- Whether the first tick of a level has any intro (the `LOADING` text is drawn while assets load).
