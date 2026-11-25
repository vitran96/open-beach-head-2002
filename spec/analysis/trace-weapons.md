# Trace Analysis: Weapons, Muzzle Flash & Night Level 24 (`N3-1..3`)

- Card: `FT-20`, `FT-27`, `FT-28`, `N3-1..3`   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe` traces `out/trace/n2-burst` (Level 1, 100 ticks, seed 42, `lbutton=1` at ticks `50..79`), `out/trace/n3-lvl24` (Level 24 night, 600 ticks, seed 42); `BH2.exe @ 0x4154B7`, `0x4051C8`, `0x402A1C`
- Status: confirmed (empirical `bh2-probe` trace)

## 1. Bullet AMMO Decrement During Burst (`KNOWN-GAPS 38`, `N3-1`)
- Trace `n2-burst` (`Level_01`, `AltGun` mode) holds `lbutton = 1` for ticks `50..79`:
  - `ammo_bullets` (`0x46224C`) starts at `400` and decrements by **1 per shot** on every 3rd tick (`t=51`: `399`, `t=54`: `398`, ..., `t=78`: `390`), matching `bullets_active` (`0 -> 10`).
  - **Conclusion:** `BH2.exe` decrements `ammo_bullets` by `1` per shot (`0x4154B7`) and `hud_text` (`0x402A1C`) prints the exact value; the port (`SPEC-GAME-044`) already matches. The static-looking AMMO in `yt-behaviour.md` / `weapons-esc-rec2.md` is a capture-rate / short-burst artefact.

## 2. Muzzle Flash Lifetime (`0x477740[8..15]`, `KNOWN-GAPS 39`, `N3-2`)
- Trace `n2-burst` records `pool_flash_and_spark_sprites_32x40B[8..15]` (`0x477740`):
  - Shot 1 spawns in slot `8` at `t=51` at `(-8.0, 810.0, 81.0)` with scale `(0.15, 0.15)` (`19.2 x 19.2` world units).
  - Slot `8` remains `active = 1` for **4 ticks** (`t=51, 52, 53, 54`) and deactivates (`active = 0`) at `t=55`.
  - **Conclusion:** `Animated 1` frames `0..4` result in **4 visible active ticks** (`~125 ms` at 32 Hz), which is brief enough (~3.75 frames at 30 fps) and small enough (`0.15` scale) to be missed in compressed 30 fps video.

## 3. Night `Level_24` Jets & Smoke Trails (`KNOWN-GAPS 40`, `N3-3`)
- Trace `n3-lvl24` (`Level_24`, night `daytime_flag = 0`, `Entity[1]` Spotlight active, `0x216` `FoliageNight` active) runs 600 ticks with Jets `0x75..0x7D` and C130 `0xD2`:
  - Jet states observed: `0x2..0x9`, `0xC..0xE`. Jets **never** enter `0xA` or `0xB` (`+0x6C` remains unset).
  - Projectiles observed: `maxBullets = 4` (from Jet `0xC..0xD` gun passes), `maxShells = 0`, `maxFlares = 0`, **`maxSmoke = 0`**, and **0** active slots in `0x1D8..0x207` (rockets/bombs).
  - **Conclusion:** Jets fire bullets only (never bombs/rockets) and emit no smoke trails. Smoke-trailed projectiles on `Level_24` in `yt-behaviour.md` come from player missiles (`0x1D6..0x1D7` -> `0x449700`), not Jets.
