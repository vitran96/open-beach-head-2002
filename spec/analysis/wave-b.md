# Wave B7: Player Damage per Hit (`AI-26`)
- Card: `B7` (`AI-26`)   - Author tier: execution worker   - Date: 2026-11-28
- Sources: `out/trace/lvl-{1,2,4}-s3/extra.bin` and `ticks.bin` (`BH2.exe` seed 3), `out/trace/b7-lvl-{1,2,4}-s3/ours.json` (`recordOurs` seed 3), `spec/analysis/yt-behaviour.md`
- Status: confirmed (`0` per-tick `player_shield` differences across all `6,191` ticks on Levels 1, 2, 4 seed 3)

## Per-Tick `player_shield` Comparison (`extra.bin` vs `ours`)

| Level (seed 3) | Ticks | `shield == 0` tick (orig / ours) | `shieldDiffTicks` | Per-tick shield deltas (orig == ours) | Observed hit sources (`extra.bin` + `ticks.bin`) |
|---|---|---|---|---|---|
| `Level_01` | `2621` | `2471` / `2471` | `0` | `-1` x 81, `-5` x 3, `-2` x 2 | `-1`: enemy bullets (`t=483, 487, 718` `bulGone=1`) + rifles; `-5`: grenades (`t=1092, 1120`), cobra rocket (`t=1141` `effGone=[0x1e4]`); `-2`: bullet + rifle (`t=1637, 1641`) |
| `Level_02` | `2101` | `1951` / `1951` | `0` | `-1` x 67, `-5` x 5, `-6` x 1, `-2` x 1 | `-1`: APC2 bullets (`t=766, 768, 940` `bulGone=1`) + rifles; `-5`: soldier grenades (`t=1295, 1506, 1625, 1630, 1684`); `-6`: grenade + rifle (`t=1709`); `-2`: 2 rifles (`t=1855`) |
| `Level_04` | `1469` | `1319` / `1319` | `0` | `-5` x 12, `-1` x 28, `-6` x 2 | `-5`: tank shells (`t=283, 293, 411, 474, 543, 682, 751, 896, 1089, 1202, 1213` `shlGone=1`) + grenade (`t=1261`); `-1`: soldier rifles (`t=849`) + APC2 bullets (`t=950` `bulGone=1`); `-6`: shell + bullet (`t=1105, 1319`) |

## Verdict vs `spec/analysis/yt-behaviour.md`
- `yt-behaviour.md` (`Y03 L10`, `Y01 L4`): shell/cobra ~`5` points (`8 px`), rifle `1..2` points (`2..3 px`), and `~9` in one video sample inferred as multiple hits within one sample.
- **Confirmed:** tank shell, cobra rocket, and soldier grenade hits deal **`5`** shield damage per hit; soldier rifle and APC2/cobra bullet hits deal **`1`** shield damage per hit. Simultaneous hits sum cleanly on the same tick (`-2`, `-6`). Both `BH2.exe` and `ours` match identically across all `6,191` ticks.
