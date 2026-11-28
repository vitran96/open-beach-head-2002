# Screenshot Pairs Analysis (T3: VIS-*, UI-*, NGT-05..08)

Captured with `tools/trace/shotpair.mjs` (`orig` via `tools/bh2-probe/run.mjs` under Wine/Xvfb with `BH_PROBE_SHOT_TICK`; `ours` via `out/build/obh` over `--control`). All PNGs, logs, and `meta.json` stay under `out/trace/shot-*` (gitignored, ADR-0017).

**Front-end boundary:** `tools/bh2-probe` only hooks `BH2.exe` (in-game runtime), while front-end menus live in `BH2002.exe`. Consequently `shotpair.mjs --ui <screen>` captures `ours` only (`orig: null`, `comparison: null`) unless an existing original capture is supplied with `--orig-png` (done below for `title` using `out/ref/menu-original-640x480.png`).

## Captured pairs and `pngDiff` scores

`pngDiff` (`scripts/png.mjs`) reports the fraction of pixels where any RGB channel differs by more than `24` (or `1.0` on size mismatch).

| Pair | Exact command | Output PNGs (`out/...`) | Size | `diff` | `diffPct` |
|---|---|---|---|---:|---:|
| Day L1 (t60) | `node tools/trace/shotpair.mjs --level 1 --seed 1 --tick 60 --size 800x600 --out out/trace/shot-day-l1` | `out/trace/shot-day-l1/orig.png`, `out/trace/shot-day-l1/ours.png` | `800x600` | `0.8488` | `84.88%` |
| Day L1 cam aim (t120) | `node tools/trace/shotpair.mjs --level 1 --seed 1 --tick 120 --size 800x600 --dx 0 --dy -50 --aim-ticks 20 --out out/trace/shot-cam-l1` | `out/trace/shot-cam-l1/orig.png`, `out/trace/shot-cam-l1/ours.png` | `800x600` | `0.8487` | `84.87%` |
| Day L4 HUD / tanks (800) | `node tools/trace/shotpair.mjs --level 4 --seed 1 --tick 120 --size 800x600 --out out/trace/shot-hud-l4-800` | `out/trace/shot-hud-l4-800/orig.png`, `out/trace/shot-hud-l4-800/ours.png` | `800x600` | `0.8491` | `84.91%` |
| Day L4 HUD / cam (1024) | `node tools/trace/shotpair.mjs --level 4 --seed 1 --tick 120 --size 1024x768 --dx 30 --dy -20 --aim-ticks 30 --out out/trace/shot-hud-l4-1024` | `out/trace/shot-hud-l4-1024/orig.png`, `out/trace/shot-hud-l4-1024/ours.png` | `1024x768` | `0.8961` | `89.61%` |
| Night L22 (t120) | `node tools/trace/shotpair.mjs --level 22 --seed 1 --tick 120 --size 800x600 --out out/trace/shot-night-l22` | `out/trace/shot-night-l22/orig.png`, `out/trace/shot-night-l22/ours.png` | `800x600` | `0.0102` | `1.02%` |
| Night L24 spotlight (t60) | `node tools/trace/shotpair.mjs --level 24 --seed 1 --tick 60 --size 800x600 --out out/trace/shot-night-l24` | `out/trace/shot-night-l24/orig.png`, `out/trace/shot-night-l24/ours.png` | `800x600` | `0.0075` | `0.75%` |
| UI Title (vs ref capture) | `node tools/trace/shotpair.mjs --ui title --size 640x480 --orig-png out/ref/menu-original-640x480.png --out out/trace/shot-ui-title-640` | `out/trace/shot-ui-title-640/orig.png`, `out/trace/shot-ui-title-640/ours.png` | `640x480` | `0.0654` | `6.54%` |
| UI Main (ours only) | `node tools/trace/shotpair.mjs --ui main --size 800x600 --out out/trace/shot-ui-main` | `out/trace/shot-ui-main/ours.png` (`orig: null`) | `800x600` | — | — |
| UI Options (ours only) | `node tools/trace/shotpair.mjs --ui options --size 800x600 --out out/trace/shot-ui-options` | `out/trace/shot-ui-options/ours.png` (`orig: null`) | `800x600` | — | — |
| UI Weapons (ours only) | `node tools/trace/shotpair.mjs --ui weapons --size 800x600 --out out/trace/shot-ui-weapons` | `out/trace/shot-ui-weapons/ours.png` (`orig: null`) | `800x600` | — | — |
| UI Overview (ours only) | `node tools/trace/shotpair.mjs --ui overview --size 800x600 --out out/trace/shot-ui-overview` | `out/trace/shot-ui-overview/ours.png` (`orig: null`) | `800x600` | — | — |

### Dominant driver of the ~85% day diff scores

The large day `diffPct` (~84.9%) is dominated by a vertical camera pitch offset (`VIS-15`): `ours` starts at `T_START_PITCH` (`-12` degrees, `src/game/game.c:6, 275`), whereas `orig` starts pitched near `0` degrees (horizon near mid-screen), shifting every sky/terrain row vertically. Two additional capture/control observations:
- `shot-hud-l4-1024/ours.png` has a black right/top border outside the bottom-left `800x600` region because `src/main.c:276` only calls `eng_set_output(size_w, size_h)` when `--shot` is set, not under `--control --hidden`, clipping the top HUD (`SHIELD`, `Level 4`, `ENEMY`) in `ours` at `1024x768`.
- `--dx`/`--dy` aim input in `shot-cam-l1` and `shot-hud-l4-1024` did not visibly move the camera in either `orig` or `ours` (both `shot-cam-l1` and `shot-day-l1` keep the same view angle).

## Row-by-row breakdown

### Visuals (`VIS-*`)

| Row | Status in pairs | What matches | What differs visually |
|---|---|---|---|
| `VIS-01` | Observed (`800x600`, `1024x768`) | At `800x600`, `SHIELD` (top-left), `Level N` (top-centre), `ENEMY` (top-right), `AMMO N` (bottom-left), and weapon strip (bottom-centre) sit in the same screen corners and box sizes (`shot-day-l1`, `shot-hud-l4-800`, `shot-night-l22`, `shot-night-l24`). | At `1024x768` (`shot-hud-l4-1024`), `orig` draws unscaled HUD boxes in all four corners; `ours` renders only into the bottom-left `800x600` sub-rectangle (`src/main.c:276` skips `eng_set_output` under `--control`), clipping the top boxes. |
| `VIS-02` | Observed (HUD panels) | `SHIELD` green (`100`), `ENEMY` orange-red, `AMMO 400` green (`80 px`) match in all `800x600` pairs (`shot-day-l1`, `shot-night-l22`, `shot-night-l24`, `shot-hud-l4-800`). | `FLARES 5` on Level 24 (`shot-night-l24`): `orig` renders a **red** bar (`<= 25`), whereas `ours` renders a fixed **amber** colour `(255, 200, 80)` (`src/engine/hud.c:54`) instead of `bar_color()`. |
| `VIS-03` | Observed (HUD text) | Label placement and light-grey caps size (~10 px) match (`SHIELD`, `ENEMY`, `AMMO 400`, `Level N`). | No bitmap font exists in `out/assets/` (`BH2.exe @ 0x402a1c..0x402c99` draws HUD labels with the stock Win32 GDI font via `TextOutA`); `ours` uses `GetFontDefault()` (`src/engine/hud.c:24`). |
| `VIS-04` | Observed (crosshair) | Reddish ring with four ticks in the centre of view (`shot-day-l1`, `shot-night-l22`, `shot-night-l24`); blend mode `RL_ONE, RL_ONE_MINUS_SRC_COLOR` (`src/engine/hud.c:44`) matches `BH2.exe @ 0x42dae6..0x42dbe6` (`SRCALPHA=1.0`, `INVSRCCOLOR`). | None (`shot-day-l1` looked paler in `orig` only because `pitch=0` placed the crosshair on bright sky while old `-12` pitch placed `ours` on dark terrain; see `shot-night-l22`/`l24`). |
| `VIS-05` | Not observable | — | No weapon fire in these static-tick pairs (muzzle flash not triggered). |
| `VIS-06` | Not observable | — | No weapon fire in these pairs (no brass casings). |
| `VIS-07` | Not observable | — | Cobra in `shot-cam-l1` is too distant in the sky to inspect its ground shadow. |
| `VIS-08` | Observed (`shot-hud-l4-800`, `shot-cam-l1`) | Both `orig` and `ours` show the two Level 4 tanks and Level 1 APC1 at matching horizontal positions. | In `shot-hud-l4-800/ours.png`, dark shadow quads are visible around/under the distant tanks; in `orig.png`, no distinct dark shadow halo is visible at that distance. |
| `VIS-09`..`13` | Not observable | — | No soldiers, ramp open, explosions, or shatter occur at ticks 60–120 in these pairs. |
| `VIS-14` | Observed (`shot-day-l1`, `shot-cam-l1`, `shot-hud-l4-800`) | Distant cobra (`shot-day-l1`, `shot-cam-l1`), distant APC1 (`shot-cam-l1`), and distant tanks (`shot-hud-l4-800`) are drawn without distance culling in both. | Vertical screen position differs due to camera pitch (`VIS-15`). |
| `VIS-15` | Observed (all gameplay pairs) | Horizontal FOV, eye origin, and gun-to-camera alignment match (`shot-day-l1`, `shot-night-l24`). | **Start pitch mismatch:** `orig` starts near pitch `0` (horizon and crosshair near vertical mid-screen; sky covers ~45% of day frame), whereas `ours` starts at `-12` deg (`T_START_PITCH`, `src/game/game.c:6, 275`), tilting the view downward so sky covers ~28% and foreground hills/bushes dominate. |
| `VIS-16` | Observed (`shot-day-l1`, `shot-hud-l4-800`) | Height map contour, grass/soil terrain texture, left mountain ridge, and right sea strip match in geometry and colouring. | Terrain in `ours` sits higher on screen due to `VIS-15` pitch. |
| `VIS-17` | Observed (gun & units) | In-view MG (`shot-day-l1`, `shot-night-l22`), `AltGun2` twin barrels (`shot-night-l24`), Level 1 APC1 + cobra (`shot-cam-l1`), and Level 4 tanks (`shot-hud-l4-800`) match model shapes, orientation, and proportions. | In-view gun sits lower in `ours` frames due to `VIS-15` camera pitch; `shot-hud-l4-800` distant tanks are too small to verify turret/gun child articulation detail. |
| `VIS-18` | Observed (`shot-day-l1`, `shot-hud-l4-800`) | Day sky dome (clouds/horizon gradient), distant lighting brightness, and bush/rock placement on the foreground hill match closely. | Cloud deck sits higher in `orig` because of `VIS-15` pitch; night foliage handling differs (`NGT-06`). |
| `VIS-19` | Observed (`shot-day-l1`, `shot-night-l22`) | Both `orig` and `ours` render bright white specular/reflected strips along the top of the MG receiver (`shot-day-l1`, `shot-night-l22`). | `orig` receiver top has slightly softer grey/silver gradation around the white strips than `ours`. |
| `VIS-20`..`22` | Not observable | — | No shots fired, hits taken, or end-of-level banners at ticks 60–120. |
| `VIS-23` | Observed (weapon strip) | Missile box `M` + two loaded missiles at bottom-centre and all remaining pip counts match `orig` across every pair (`BH2.exe @ 0x4026fd..0x40288d` vs `src/engine/hud.c:59-62`): **8** pips on Levels 1, 4, 22 (`10 - 2`) and **18** pips on Level 24 (`20 - 2`). | None (earlier table text miscounted `7` and `14`). |
| `VIS-24` | Not observable | — | Static single-frame captures cannot measure animated textures; no texture glitch observed on the captured terrain/sea/sky. |

### Night (`NGT-05..08` + `NGT-09`)

| Row | Status in pairs | What matches | What differs visually |
|---|---|---|---|
| `NGT-05` | Queued (`b5-night-soldiers`) | — | Queued in `scripts/trace/shot-pairs.json` (L23 s1 t900 + flare + `dy=90`). |
| `NGT-06` | Observed (`shot-night-l22`, `shot-night-l24`, re-shot `1.02%` / `0.75%`) | Night sea sheen on the right horizon, star field, moonlit cloud patch at top-right, and dark foreground `FoliageNight` silhouettes all match `orig`. | None beyond minor HUD font glyph shape (`VIS-03`). |
| `NGT-07` | Observed (`shot-night-l24`, re-shot `0.75%`) | Central spotlight cone brightness, Half-Lambert `(N.L + 1) * 0.5` terrain illumination, no `(1 - l/30000)` range fade, and crisp `cos 0.98` cone edge match `orig`. | None (`0.75%` full-frame diff dominated by HUD font). |
| `NGT-08` | Observed (`shot-night-l22`, `shot-night-l24`, re-shot `1.02%` / `0.75%`) | Non-spotlight terrain and foliage are black in both `orig` and `ours`; in-view gun models remain shaded identically in both. | None. |
| `NGT-09` (bonus) | Observed (`shot-night-l22`, `shot-night-l24`) | `FLARES 10` (`40 px` amber `[160,144,0]`) on Level 22 and `FLARES 5` (`20 px` red `[255,0,0]`) on Level 24 match `orig`. | None (`hud.c` uses `bar_color()`). |

### Front-end UI (`UI-*`)

| Row | Status in pairs | What matches | What differs visually |
|---|---|---|---|
| `UI-02` | Observed (`shot-ui-title-640`, `6.54%` diff) | `ini01..04` trench/mountain background, centre MG overlay, and placement of all five buttons (`EXIT`, `HELP`, `PLAY`, `OPTIONS`, `CREDITS`) match `out/ref/menu-original-640x480.png` closely (`6.54%` pixel diff). | **Button label tint/opacity:** `orig` draws the five unhovered labels as dark translucent stencil text blended into the trench art; `ours` draws all five labels in solid opaque `WHITE` (`src/ui/ui.c:316`). Minor vertical texture seam visible at mid-screen in `ours` (`ini01`/`ini02`). |
| `UI-04` | `ours` only (`shot-ui-main`) | Camo metal frame, top bar (`FILE`, `OPTIONS`, `CREDITS`, `HELP`, `QUIT`), and bottom bar (`WEAPONS CHART`, `PLAY`, `SCORE CHART`) captured cleanly (`out/trace/shot-ui-main/ours.png`). | No `orig` pair (`BH2002.exe` outside `bh2-probe`); horizontal seam line visible across upper camo door panel in `ours`. |
| `UI-08` | `ours` only (`shot-ui-options`) | `VIDEO SETTINGS`, `AUDIO SETTINGS`, `GAME CONTROLS` rows centred inside the camo frame (`out/trace/shot-ui-options/ours.png`). | No `orig` pair (`BH2002.exe`). |
| `UI-11` | `ours` only (`shot-ui-overview`) | `OVERVIEW` header and body text layout inside the camo frame with `EXIT` bottom-right (`out/trace/shot-ui-overview/ours.png`). | No `orig` pair (`BH2002.exe`). |
| `UI-13` | `ours` only (`shot-ui-weapons`) | 3x3 vehicle thumbnail grid (`APC1..3`, `Tank`, `Bomber`, `Jet`, `CH53`, `C130`, `Cobra`) + `EXIT` rendered (`out/trace/shot-ui-weapons/ours.png`). | No `orig` pair (`BH2002.exe`). |
| `UI-16` | Observed boundary | `ours` scales its `640x480` UI canvas cleanly to `800x600` (`shot-ui-main`, `options`, `weapons`, `overview`) and `640x480` (`shot-ui-title-640`). | Deliberate difference (`ADR-0011`): original `BH2002.exe` is fixed `640x480`. |
| `UI-01`, `03`, `05`..`07`, `09`..`10`, `12`, `14`..`15`, `17` | Not observable | — | Not captured in these static `--ui` jumps (transitions, intro/final fade, save/load, high-score entry, credits, Esc path, and `BH2002.exe` comparison require live Wine `BH2002.exe` captures). |

## Wave B5 batch list (`scripts/trace/shot-pairs.json`, queued)

`tools/trace/shotpair.mjs` now supports `--input <file.json>` (shared `compileInputSchedule` with `tools/trace/input.mjs`) and `--batch <list.json>`. The 14-pair B5 list in `scripts/trace/shot-pairs.json` covers `VIS-05..13, 16, 18, 19, 21, 22, 24, NGT-05` (command queued in `out/session/RUN-QUEUE.md` because unsandboxed `obh`/`wine` runs are blocked by the 60s permission prompt):

```sh
node tools/trace/shotpair.mjs --batch scripts/trace/shot-pairs.json --out out/trace/shot-b5-summary.json
```

| Pair | Rows | Level / Seed / Tick | Input summary | Output (`out/trace/...`) |
|---|---|---|---|---|
| `b5-fire-altgun` | `VIS-05, 06, 19, 24` | L1 s1 t14 | `lbutton=1` t10..14 | `out/trace/shot-b5-fire-altgun` |
| `b5-fire-altgun2` | `VIS-05, 06, 19` | L25 s1 t14 | `lbutton=1` t10..14 | `out/trace/shot-b5-fire-altgun2` |
| `b5-heli-shadow` | `VIS-07` | L11 s1 t180 | `dy=50` t120..180 | `out/trace/shot-b5-heli-shadow` |
| `b5-ground-shadow` | `VIS-08, 16, 18` | L4 s1 t120 | static | `out/trace/shot-b5-ground-shadow` |
| `b5-day-sea` | `VIS-16, 18` | L1 s1 t60 | `dx=-150` t1..40 | `out/trace/shot-b5-day-sea` |
| `b5-soldiers` | `VIS-09, 10` | L3 s2 t1600 | `dy=110` t1580..1600 | `out/trace/shot-b5-soldiers` |
| `b5-ramp` | `VIS-11` | L3 s2 t475 | `dx=30, dy=85` t445..469, `dy=85` t470..475 | `out/trace/shot-b5-ramp` |
| `b5-explosion` | `VIS-12, 24` | L1 s1 t26 | `Space` t12, `dy=70, lbutton=1` t16..18 | `out/trace/shot-b5-explosion` |
| `b5-anim-tex` | `VIS-24` | L1 s1 t30 | `Space` t12, `dy=70, lbutton=1` t16..18 | `out/trace/shot-b5-anim-tex` |
| `b5-shatter` | `VIS-13, 12` | L1 s1 t125 | `b` t80 (bomber) | `out/trace/shot-b5-shatter` |
| `b5-hit-taken` | `VIS-21` | L4 s1 t325 | static (`player_shield` drops 5 at t324) | `out/trace/shot-b5-hit-taken` |
| `b5-banner-gameover` | `VIS-22` | L13 s2 t1560 | static (`shield<=0` at t1528) | `out/trace/shot-b5-banner-gameover` |
| `b5-banner-nextlevel` | `VIS-22` | L1 s1 t30 | `=` t10 (`ENEMY:=0`) | `out/trace/shot-b5-banner-nextlevel` |
| `b5-night-soldiers` | `NGT-05` | L23 s1 t900 | `f` t880, `dy=90` t885..900 | `out/trace/shot-b5-night-soldiers` |

## Wave B6 front-end `BH2002.exe` pairs & audio note (queued)

- **Capture tools inspected:** `tools/wine-ref/shot.mjs` (`niri msg --json windows` / `grim` single PNG) and `tools/wine-ref/record.mjs` (polls `niri` windows matching `/bh2/i`, saves deduplicated PNGs + silent `ffmpeg` MP4). Neither captures audio.
- **`AUD-01, 02, 13, 14` (`BH2002.exe` / `bh2.ews` audio):** Not captured by `record.mjs` or `bh2-probe` (which hooks `BH2.exe` only). Static RE of `bh2.ews` (`spec/ui/frontend.md` `SPEC-UI-050`, `051`) and `C7` (`d7abdac6`, `Menu.xm` seek to order 12 row 31 + fade out) document `preludio.xm`, `Menu.xm`, `sonidos.dat` entries `2/0/3`, and `final.tga` 3 s fade; live Wine audio capture on `bh2.ews` remains unrecorded.
- **Scripted `640x480` capture & pairing (queued in `out/session/RUN-QUEUE.md`):** `tools/wine-ref/menu-shots.mjs` launches `BH2002.exe` (copy under `out/trace/menu-copy`) in `640x480` Xvfb and steps `MENU_STEPS` with `xdotool` to capture 13 screens (`title`, `file`, `main`, `options`, `video`, `audio`, `controls`, `help`, `overview`, `weapons`, `scores`, `credits`, `final`) into `out/ref/menu-shots/`. `scripts/trace/ui-pairs.json` pairs all 13 with `shotpair.mjs --ui <screen> --size 640x480`:

```sh
node tools/wine-ref/menu-shots.mjs --out out/ref/menu-shots
node tools/trace/shotpair.mjs --batch scripts/trace/ui-pairs.json --out out/trace/shot-b6-summary.json
```
