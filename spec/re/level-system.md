# Level System, Grammar, Activation & Win/Lose Flow (`BH2.exe`)
- Card: RD-11, RD-12, RD-18   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x429201`, `0x4050F1`, `0x4021C4`, `0x429058`, `0x4291B5`, `0x4154B7`; `spec/game/spawning.md`, `spec/re/behaviour-damage.md`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## 1. Level File Loading & Loop (`0x429201`, `static-only`)
- Formats filename `Level_0%d` (if `current_level_number < 10`) or `Level_%d` (`>= 10`) into `0x476C60`.
- When `current_level_number >= 100`, `level_start_loader` (`0x429201`) wraps by loading `Level_%d` with `(current_level_number % 10) + 91` (`Level_91..Level_100`, matching `spec/game/spawning.md`).
- Resets entity slots (`0..7`, `0x14..0x217` active = `0`), resets all 12 sprite pools (`0x4046EB`), resets `daytime_flag = 0`, `crosshair_flag = 0`, `altgun_mode = 0`, `enemy_remaining = 0.0`, `player_shield = 100`.

## 2. `Level_NN` Keyword Grammar (`0x429201`, `static-only`)
Supports `//` line comments and `/* ... */` block comments.
- `Ammo bullets shells missiles flares`: sets starting `ammo_bullets`, `ammo_shells`, `ammo_missiles`, `ammo_flares`.
- `Aggression a b c d`: sets 4 aggression parameters.
- `Daytime`: sets `daytime_flag = 1`.
- `Spotlight`: activates light slot `1` if `daytime_flag == 0`.
- `Crosshair`: sets `crosshair_flag = 1`.
- `AltGun` / `AltGun2`: sets `altgun_mode` (`0` = Twin alternating left/right barrels `0x15/0x16`; `1` = `AltGun` single `M60` barrel; `2` = `AltGun2` single `Mortor` barrel).
- `Bombers`: enables bomber support (`key B`).
- `Object <KIND>` / `ObjectInc`: selects entity slot range (`TANK` `0x25..0x30`, `APC1` `0x49..0x4C`, `APC2` `0x4D..0x50`, `APC3` `0x51..0x54`, `JET` `0x75..0x84`, `BOMBER` `0x85..0x8D`, `COBRA` `0x8E..0x99`, `CH53` `0xB2..0xB9`, `C130` `0xD2..0xD9`). `ObjectInc` advances to the next slot.
- `Delay n`: sets `State[slot].delay (+0x74) = n` (ticks).
- `North` / `South` / `East` / `West`: sets spawn side/ring code for the current object.
- `passes n`, `troops1 n`, `troops2 n`, `alternate`, `far`, `hdrop`, `adrop`, `pdrop`, `mdrop`: configures `c130_drop_records_8x15B` (`0x478F00`, 8 entries x 15 bytes) for `C130` slots `0xD2..0xD9`.
- `End`: finishes parsing, calls `apply_day_night_lighting_and_tints` (`0x40327F`).

## 3. Activation Routine (`0x4050F1`) & `Delay` Semantics
Runs once per tick at the end of the `WinMain` tick chain (`0x40206B`):
- Visits slot ranges `0x25..0x30` (Tank), `0x49..0x54` (APC1/2/3), `0x75..0x84` (Jet), `0x8E..0x99` (Cobra), `0xB2..0xB9` (CH53), `0xD2..0xD9` (C130).
- Decrements `delay (+0x74)` by 1 each tick on every inactive slot (`Delay 0` decrements to `-1` and never spawns); when `delay == 0`, sets `active = 1` and `state = 1` (child parts are activated by `0x4051C8` `state 1`). Thus **1 `Delay` unit = 1 game tick**.

## 4. `ENEMY` Threat Formula (`enemy_remaining`, `0x429201` + `0x4154B7` + `0x4051C8`)
- `Tank`, `Jet`, `Cobra`: **+10.0** each on load, **-10.0** on kill.
- `APC1`: **+6.0** on load; **-6.0** on kill only while soldiers are still aboard.
- `APC2`, `APC3`: **+11.0** on load; **-5.0** always on kill, plus **-6.0** if killed before deploying soldiers.
- `Bomber`: **0.0** (does not count toward `enemy_remaining`).
- `CH53`: **+6.0** on load. Killed while `state < 8` (before releasing 6 soldiers in state 7): subtracts **6.0** (`0x4154B7`). Once released, each soldier subtracts **1.0** on death.
- `C130`: adds `troops1 + troops2` on load. Crash (`0x4051C8`) or bullet/cannon/missile kill subtracts remaining `troops1 + troops2`; each dropped soldier or hanging paratrooper carrier (`0x126..0x165`) hit subtracts **1.0** (crate parachute carriers, children of `0x1C6..0x1D4`, do not subtract `1.0` in `0x4154B7`).

## 5. Win / Lose & Menu Hand-off (`0x4021C4`, `0x429058`, `0x4291B5`)
- `player_shield < 1`: sets `player_shield = 0` and `level_over_input_freeze_flag = 1`, decrements `message_and_countdown_timer` (`0x447D24`), and sets `run_state_3run_1quit_0died = 0` + calls `write_exit_file` (`0x4291B5`) only once `message_and_countdown_timer == 0`.
- `enemy_remaining < 0.0001`: decrements the shared `message_and_countdown_timer` (`0x447D24`, reset at level load and crate pickup), then increments `current_level_number` and reloads via `0x429201`.
- `Esc` key (`0x4016CF`): sets `run_state_3run_1quit_0died = 1` (quit to menu).
- On exit, `write_exit_file` (`0x4291B5`) writes `run_state` and `current_level_number` (format `"%d\n%d\n"`, `BH2.exe @ 0x43B588`: run_state first, then level) to `BeachheadOut` for `bh2.ews` (`0x409420`).
