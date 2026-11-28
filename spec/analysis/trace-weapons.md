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

## 4. Row 22 (night, tank-heavy levels): port side vs original (`KNOWN-GAPS 22`, 2026-11-26)
- Method: original = `out/trace/n3-lvl22` / `n3-lvl24` (`BH2.exe`, decoded with `tools/trace/layout.mjs`, ticks 0..299); ours = `tools/trace/ours.mjs` `recordOurs` (seed 42, 300 ticks, paused + `step`) and a `state` read at ticks 0/1/299 (`spotlight`, `daytime`). Both runs read `Level_22` / `Level_24` from the same asset set (`ours.json` sha recorded by `recordOurs`). Heads-up: the AI is under concurrent edit, so the per-kind rows below are a snapshot.
- **Daytime flag and spotlight: match (`confirmed` both sides).** Level 22: original `daytime_flag = 0`, `Entity[1]` inactive; ours `daytime=false`, `spotlight=false` at ticks 0, 1 and 299. Level 24: original `daytime_flag = 0`, `Entity[1]` active; ours `daytime=false`, `spotlight=true`.
- **Light masks: not comparable (`unresolved` on the port side).** Original level 22: no light entity active and every entity `light_mask = 0`; level 24: only light `1` active and only `jet` slots carry mask `2` (the spotlight bit). The port keeps no per-entity mask (lights are computed in the renderer's `set_lights`) and `state` does not expose one, so only "no flares/lights at night start" is shown, not the mask values.
- **Unit counts and spawn ticks: match (`confirmed`).** Level 22: tank group appears at tick 100 (3 active at 200 and 299), APC2 at 190 (2), APC1 at 200 (1 at 200, 3 at 299). Level 24: jets 1 at 0, 5 at 100, 6 at 200 and 299 in both.
- **State timelines: not directly comparable (correction of a first reading).** The port numbers its ground states differently from the original (`ai.c`: `2` drive, `3` brake, `4` aim, `5` fire/wait; the original uses `2` silent start, `3` drive, `6..0xA` wander/brake/aim/fire, `0x11` APC halt), so "first tick state N is seen" cannot be diffed one to one. Level 22 first-seen ticks, original / ours:
  - tank: orig `2`@100, `3`@101, `6`@158, `7`@232, `8`@272, `9`@283, `10`@286; ours `2`@100, `3`@238, `4`@278, `5`@288. Brake/aim/fire map plausibly to orig `7/8/9`: offsets 6, 6, 5 ticks (`likely`, not proven).
  - apc2: orig `3`@191, `6`@204 (no aim state in 300 ticks); ours brakes/aims at `3`@222, `4`@250, `5`@256 (`open`: ours aims inside the window, the original does not).
  - apc1: orig leaves drive at `0x11`@271, `6`@282; ours stays in `2` for the whole window (`open`: our APC1 halt/deploy cycle starts later or never inside 300 ticks).
  - Ours also shows `ebullet` rows from tick 296 (level 22) and 184 (level 24); no matching `shot` rows were seen in the original level-22 window.
  - Level 24 jets (the jet state numbers are shared): orig `{2,3,4,6,7,8,9,12,13,14}` first seen at `127,0,1,231,230,278,144,155,198,204`; ours `{1,2,3,4,5,6,7,8,9,12,13,14}` at `0,127,1,2,280,210,209,230,144,155,182,192` (an extra spawn state `1` at tick 0 and `5`@280; `2`, `9`, `12` line up exactly, `6/7/13/14` are 12..24 ticks earlier or later: `confirmed` difference, cause open).
- Conclusion: the port matches the original's night/spotlight flags, unit counts and spawn ticks on levels 22 and 24, but APC1/APC2 timing and several jet state ticks differ (`confirmed` by this run; ground state numbers differ so they were not diffed one to one); the lockstep tool (`tools/trace/report.mjs`) is the place to localise it. Whether the original's `3 -> 6` jump (1 tick after spawn, then 57 ticks to `6`) is a numbering difference or an AI timing difference was not resolved here.

## 5. Wave B2: `n2-burst` Lockstep & Gun Models (`WPN-02, 03, 04, VIS-05`, 2026-11-28)
- **99-level gun-model inventory (`out/assets/BH2Game/Level_01..99`, uncommented directives):**
  - `AltGun`: **75 levels** (`1..13, 15..23, 26..29, 31..37, 39, 41..44, 46..52, 54, 56, 59, 61, 62, 65..70, 74, 76..78, 80..82, 84, 85, 87..91, 93..95, 98, 99`).
  - `AltGun2`: **17 levels** (`25, 30, 38, 40, 45, 55, 60, 63, 64, 71, 72, 73, 75, 83, 86, 92, 96`).
  - `default` (twin gun, neither flag): **7 levels** (`14, 24, 53, 57, 58, 79, 97`).
- **`n2-burst` (`Level_01`, `AltGun`, seed `42`, `100` ticks, `out/trace/burst.json` `lbutton=1` ticks `50..79`):**
  - Original: `out/trace/n2-burst/extra.bin` (`altgun_mode = 1`). Port: `recordOurs` (`out/trace/n2-burst-ours/ours.json`, using `ensureAssetDir()`).
  - Shot ticks & `bullets`: **exact match** on all 10 shots (`51, 54, 57, 60, 63, 66, 69, 72, 75, 78`; `ammo_bullets`: `400 -> 390` on both sides).
  - Muzzle flash (`VIS-05`): original `POOL_FLASH[8..15]` activates on each shot tick (`t=51` slot `8`, `t=54` slot `9`, ...) at `(-8, 810, 81)` with scale `(0.15, 0.15)` and stays `active = 1` for **4 ticks** (`t=51..54`, deactivating at `t=55`). Port emits `fx_muzzle` on the exact same 10 ticks at `(-8, 810, 110)` (`src/engine/events.c:90` spawns `FX_EXPLODE_F` with `frames = 4`).
  - `fx_muzzle` / bullet anchor (`WPN-04`): original spawns bullet at `(-8, 800, 81)` and flash at `(-8, 810, 81)`; port spawns `fx_muzzle` `+30` further ahead at `(-8, 810, 110)` (`src/game/game.c:348`, intentional per comment) plus `fx_brass` at `(0, 810, 45)` and `snd_mg`.
- **Short 100-tick burst comparison across all three gun models (seed `42`, `burst.json` / `burst.bh2i`):**

| Mode (Level) | `altgun_mode` | Orig shot ticks (`end bullets`) | Ours shot ticks (`end bullets`) | Orig muzzle / bullet pos (`t=first`) | Ours `fx_muzzle` pos (`t=first`) | Flash active ticks | Orig / Ours `rand()` steps per shot |
|---|---|---|---|---|---|---|---|
| `AltGun` (`Level_01`) | `1` | `51,54,57,60,63,66,69,72,75,78` (`390`) | `51,54,57,60,63,66,69,72,75,78` (`390`) | bullet `(-8,800,81)`, flash `(-8,810,81)` | `(-8,810,110)`, `fx_brass` | `4` (`51..54`) | `4` (brass `0x1D..0x22`) / `0` |
| `AltGun2` (`Level_25`) | `2` | `51,54,57,60,63,66,69,72,75,78` (`290`) | `51,54,57,60,63,66,69,72,75,78` (`290`) | bullet `(-8,800,81)`, flash `(-8,810,81)` | `(-8,810,110)`, `fx_brass` | `4` (`51..54`) | `4` (`0x41f768, 0x41f8b6, 0x41f8e1, 0x41f90b`) / `3` (`0.02f` spread) |
| `default` (`Level_14`) | `0` | `52,56,59,63,66,70,73,77` (`392`) | `52,56,59,63,66,70,73,77,80` (`391`) | alternating `(-30,800,221)` / `(30,800,221)` | alternating `(-30,800,250)` / `(30,800,250)`, no `fx_brass` | `4` (`52..55`) | `0` / `0` |

- **Findings from the 3-mode comparison (`confirmed`):**
  1. `WPN-02` (`AltGun` 3-tick period): confirmed **exact match** on both `AltGun` (`Level_01`) and `AltGun2` (`Level_25`).
  2. `WPN-03` (`default` twin gun 2 shots per 7 ticks): original `Level_14` fires on `+4, +3` cadence (`52, 56, 59, 63, 66, 70, 73, 77`), matching `ours` phases (`0, 3` mod 7). The extra `t=80` shot in `ours` (`9` vs `8`) is an input-harness offset: `probe.c` holds `lbutton=1` on `t=50..79`, whereas `tools/trace/ours.mjs:41-43` injects `duration=30` starting at `t=51` (`t=51..80`), hitting one extra phase-3 tick at `t=80`.
  3. `WPN-04` / `AltGun2` RNG & spread (`BH2.exe @ 0x41f6da..0x41f959`): in `Level_25` (`AltGun2`), all 10 shots spawn with identical velocity `(-0.000012, -0, 500)` (**zero random bullet spread**), and the 4 `rand()` calls (`0x41f763`, `0x41f8b1`, `0x41f8dc`, `0x41f906`) write the `0x1D..0x22` brass casing velocity/spin (`0x44ac48..0x44ac50`). In `ours` (`src/game/game.c:401`), `AltGun2` instead consumes `3` sim `rnd(g)` calls per shot for `0.02f` bullet spread and uses raylib `GetRandomValue` for brass spin.
