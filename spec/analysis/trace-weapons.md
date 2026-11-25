# Trace Analysis: Weapons, Muzzle Flash & Night Level 24 (`N3-1..3`)

- Card: `FT-20`, `FT-27`, `FT-28`, `N3-1..3`   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe` traces `out/trace/n2-burst` (Level 1, 100 ticks, seed 42, `lbutton=1` at ticks `50..79`), `out/trace/n3-lvl24` (Level 24 night, 600 ticks, seed 42); `BH2.exe @ 0x4154B7`, `0x4051C8`, `0x402A1C`
- Status: confirmed (empirical `bh2-probe` traces `n2-burst`, `n3-lvl24`, `level24-2026-11-25T09-05-06-833Z` + `0x402A1C`/`0x4154B7` disassembly; video-only step rate `likely`)

## 1. Bullet AMMO Decrement During Burst (`KNOWN-GAPS 38`, `N3-1`)
- Trace `n2-burst` (`Level_01`, `AltGun` mode) holds `lbutton = 1` for ticks `50..79`:
  - `ammo_bullets` (`0x46224C`) starts at `400` and decrements by **1 per shot** on every 3rd tick (`t=51`: `399`, `t=54`: `398`, ..., `t=78`: `390`), matching `bullets_active` (`0 -> 10`).
  - `hud_text` (`BH2.exe @ 0x402A1C`) formats `ammo_bullets` directly via `TextOutA` with no latch, counter, or timer gate.
  - **Conclusion (`confirmed` for `BH2.exe`, `likely` for video):** `BH2.exe` decrements `ammo_bullets` by `1` per shot (`BH2.exe @ 0x41EF50`, gated by the WORD at 0x4478F4 at 0x41EF45) and prints it on the HUD (`BH2.exe @ 0x402B96`, only when the WORD at 0x4478F0 is 0); the port (`SPEC-GAME-044`) already matches. Why `yt-behaviour.md` / `weapons-esc-rec2.md` showed 10..12 steps every ~2 s (`likely` capture-rate / different build) is not reproduced in this binary.

## 2. Muzzle Flash Lifetime (`0x477740[8..15]`, `KNOWN-GAPS 39`, `N3-2`)
- Trace `n2-burst` records `pool_flash_and_spark_sprites_32x40B[8..15]` (`0x477740`):
  - Shot 1 spawns in slot `8` at `t=51` at `(-8.0, 810.0, 81.0)` with scale `(0.15, 0.15)` (`30.0 x 30.0` world units).
  - Slot `8` remains `active = 1` for **4 ticks** (`t=51, 52, 53, 54`) and deactivates (`active = 0`) at `t=55`.
  - **Disassembly explanation (`BH2.exe @ 0x4154B7`):** The muzzle flash age loop (rows `8..15`, `BH2.exe @ 0x422195..0x42222D`, counter incremented at 0x4221EF, `cmp 4; jle` at 0x42220F, `active = 0` at 0x42221A) runs in the same routine on the **same tick** the flash spawns (`frame = 0`), assigns `effect_frame_to_texture_table[frame]`, increments `frame++`, and sets `active = 0` once the counter exceeds 4. Thus `frame = 0..4` spans 5 loop iterations, but on the 5th tick (`t=55`, `frame: 4 -> 5`) it deactivates `active = 0` inside `0x4154B7` before rendering, leaving **4 active post-tick frames** (`~116 ms` at ~34.5 Hz).
  - **Conclusion (`confirmed`):** `4` active post-tick iterations (`0x4154B7`) at `0.15` scale explain why 30 fps video misses most flashes.

## 3. Night `Level_24` Jets & Smoke Trails (`KNOWN-GAPS 40`, `N3-3`)
- Trace `n3-lvl24` (`Level_24`, night `daytime_flag = 0`, `Entity[1]` Spotlight active, `0x216` `FoliageNight` active) runs 600 ticks with Jets `0x75..0x7D` and C130 `0xD2`:
  - Jet states observed: `0x2..0x9`, `0xC..0xE`. Jets **never** enter `0xA` or `0xB` (`+0x6C` remains unset).
  - Projectiles observed: `maxBullets = 4` (from Jet `0xC..0xD` gun passes), `maxShells = 0`, `maxFlares = 0`, **`maxSmoke = 0`**, and **0** active slots in `0x1D8..0x207` (rockets/bombs).
  - **Conclusion (`confirmed`):** Jets fire bullets only (never bombs/rockets) and emit no smoke trails in normal flight (the crash state `0x10` does spawn `0x447D40` smoke, `object-jet.md`; no crash occurs in this trace).
- Trace `level24-2026-11-25T09-05-06-833Z` (`Level_24`, 120 ticks, seed 42, `m` pressed at `t=30` and `t=35` via `tools/trace/input.mjs`):
  - Before `t=31`: `0` active rows in `0x449700`.
  - After missile 1 (`t=30`, `ammo_missiles: 20 -> 19`): `0x449700` activates at `t=31` (`(100, 798, 0)` on the `+100` rail) and grows `+1` row/tick (`t=31..35`: `1, 2, 3, 4, 5`).
  - After missile 2 (`t=35`, `ammo_missiles: 19 -> 18`): `0x449700` grows `+2` rows/tick (`t=36..40`: `7, 9, 11, 13, 15`), peaking at `maxSmoke = 119` rows.
  - **Conclusion (`confirmed`):** Smoke-trailed projectiles in `0x449700` on `Level_24` come directly from player missiles (`0x1D6..0x1D7`); statically, the only store that activates a `0x449700` row is `BH2.exe @ 0x419C65`, inside the missile loop `0x419BF1..0x419C65`.
