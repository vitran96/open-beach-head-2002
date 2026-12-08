# Behaviour: player turret, input, damage
- Card: P1-16   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2.exe` WinMain 0x40101D (input/camera), 0x402A1C (HUD), 0x4021C4 (meters, end conditions), 0x429201 (level reset), 0x4154B7 (damage); `README.TXT`
- Status: draft. All rules are `static-only` (read from code, not yet observed running; ADR-0008) unless tagged otherwise.

Units: positions are in game units; the world is roughly +-16000 units wide (heightmap 1501 x 1501 samples); the player sits at a fixed point, effectively (0, 800, 0): enemy hit tests use the sphere centred there. The simulation advances in **ticks** (about 34 per second, see `exe-map.md`); every value below is per tick unless stated.

## Controls (confirmed by README + key handler)
| Key / input | Effect |
|---|---|
| Mouse move | aim (see below) |
| Left mouse button | fire current weapon |
| Space | next weapon: gun -> cannon always; cannon -> gun if bullets > 0, else pistol if the clip > 0, else gun; pistol -> cannon always; shells are never tested (SPEC-GAME-137) |
| `M` | launch a missile (needs missile count > 0; only when a launcher slot is free, two launchers shown on the HUD) |
| `F` | fire a flare (night levels only; needs flares > 0) |
| `B` | call the bomber air strike (one per level, only if the level file has `Bombers`; then disabled) |
| `G` | switch to the pistol |
| `A` | toggle mouse response tight (linear) / loose (accelerating) |
| `R` or `I` | invert mouse up/down |
| `S` | sound on/off |
| `1` | cheat toggle: unlimited ammo |
| `2` | cheat toggle: unlimited health (shield refilled to 100 every tick) |
| `P` | pause (a bit flag in the weapon-mode word; no pause text seen) |
| `=` | clear the ENEMY counter value to 0 (hidden cheat; level then completes) |
| Esc | quit to the menu (run-state 1) |
Confidence: confirmed (keys), likely (effects).

## Aim model
- Yaw (turn) is **rate controlled by the mouse X offset from the screen centre**: offset is clamped to +-320 (+-0x140) horizontally and +-240 vertically; each tick yaw changes by `-offset_x * 0.02` degrees (tight mode) up to about 6.4 deg per tick. Loose mode scales that by `|offset_x| / 20 * 0.1` on top (quadratic feel). Yaw wraps 0..360; initial yaw 180 deg. (likely)
- Pitch uses the **mouse Y change since the previous tick**: `pitch -= dy * 0.2` degrees (sign flipped when invert is on), clamped to **-25 .. +80 degrees**. (likely)
- The cursor is re-centred with `SetCursorPos` at start (screen centre depends on the mode: 320x240, 400x300 or 512x384). (likely)

## Meters (HUD, `0x402A1C` and `0x4021C4`)
- On screen the labels are `SHIELD` and `ENEMY` without numbers and `AMMO n` with one (observed, SPEC-ENGINE-006).
- `SHIELD n`: player health, integer, **starts at 100 at every level start, capped at 100**. Bar width = value (0..100 px), colour green above 50, amber 26..50, red 25 and below. At 25 and below the night spotlight is also switched off. (confirmed)
- `ENEMY n`: remaining enemy strength; bar = remaining / level total * 100. (confirmed)
- `AMMO n` for the current weapon (machine gun: bullets, cannon: shells, pistol: clip), plus a bar scaled to 500 / 20 / 15 respectively. `FLARES n` only at night when flares > 0. `Level n` in red.
- Missile icons and the bomber icon are drawn next to the bottom centre; "level complete" and "game over" pictures appear mid-screen.

## Damage to the player
| Source | Shield loss | Notes |
|---|---|---|
| Any bullet of pool 0x462260 entering the 300-unit sphere around the player (confirmed) | 1 | bullet pool of 80, gravity -0.16 / tick on the vertical speed; also used by the player's own bullets, which leave the sphere before they are tested |
| Tank shell (gun-shell pool) passing within 250 | 5 | shake 2.0 |
| Rocket or bomb reaching the terrain within 300 (horizontal) of the player | 5 | shake 2.0 |
| Soldier rifle roll (26.75 %), aimed shot / grenade within 200 | 1 / 5 | SPEC-GAME-021b |
Only the shell, rocket and bomb hits set the shake; no screen flash was found (none seen in rec1). There is no armour, no regeneration, no repair kit other than the shield prize (+15, see `behaviour-scoring.md`). (static-only)

## End conditions
- **Level won:** ENEMY remaining reaches 0 (value is clamped at 0). A 150-tick (about 4.3 s) countdown runs, then the level number is increased by one, the next level file is loaded and play continues in the same process (shield back to 100, ammo from the new level file).
- **Level lost:** SHIELD below 1. After the same 150-tick countdown the program writes `BeachheadOut` and exits (state 0).
- **Out of ammo lose:** if bullets, cannon shells, missiles and pistol clip are all 0 and ENEMY is still above 0, the countdown runs and when it reaches 90 the shield is forced to 0 (about 60 ticks, 1.7 s of grace). Flares do not count. (likely)
- Esc exits with state 1 immediately, also while paused or during the countdown (confirmed, 0x40101D; see `behaviour-damage.md` section 8, which also lists the exact key set: there is no Backspace recentre); `BeachheadOut` = `<state> <level number>` (state 0 died, 1 quit).

## Open questions
- Exact pistol clip refill rules (clip starts at 15 at each level start; refills not found).
- Whether the shield prize and kills in the same tick interact with the 100 cap in the middle of a tick.
