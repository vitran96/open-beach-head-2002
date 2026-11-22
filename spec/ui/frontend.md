# UI: front-end flow (Phase 6)
- Sources: `spec/re/menu-flow.md`, `fmt-ui-images.md`, `fmt-sonidos.md`, `behaviour-scoring.md`, `fmt-misc.md` (BH2002.ini), `spec/platform/platform.md`.
- Original button rectangles were NOT recovered (menu-flow.md FU-9). Every rectangle below is a **guess** derived from the art; the table lives in code (`ui_buttons()` in `src/ui/ui_flow.c`) so it can be corrected in one place.
- Acceptance checks are headless tests in `tests/ui/test_ui.c` unless marked (visual).

## Canvas and pages
- SPEC-UI-001 All screens draw on a fixed 640x480 virtual canvas, scaled uniformly (letterboxed, 4:3) to the window; mouse positions are mapped back to canvas coordinates. (visual)
- SPEC-UI-002 A "page" is the tiled screen `<dir>/<name>01..04.tga` assembled as: tile1 top-left, tile2 top-right, tile3 below tile1, tile4 below tile2; page size = (w1+w2, h1+h3): 512x384 is stretched to the canvas (x1.25); 512x512 pages have 16 black rows top and bottom, so rows 16..495 are stretched (x1.25) -- 4:3 UI cropped from a square texture. Tiles are resolved through the asset resolver (`Fichas/` prefix). (visual)
- SPEC-UI-003 Missing optional art never aborts: a missing tile draws nothing and logs once.

## Flow (state machine, `UiFlow`)
- SPEC-UI-010 Screens: INTRO, MAIN, LEVEL (level select), SAVE, LOAD, OPT_AUDIO, OPT_VIDEO, OPT_CONTROLS, SLIDES (page decks), SCORES, NAME (high-score name entry), CONFIRM_QUIT, END (game finished), PAUSE (in game), PLAYING (hand-off to the game).
- SPEC-UI-011 INTRO shows four cards (disclaimer, Infogrames, Digital Fusion, title) 2.5 s each; any key or click skips one card; after the last it goes to MAIN. Music `preludio.xm` during the intro (assumption from menu-flow S1).
- SPEC-UI-012 MAIN buttons: FILE, OPTIONS, CREDITS, HELP, QUIT, PLAY, WEAPONS CHART, SCORE CHART. FILE/OPTIONS/HELP open a pull-down (menu1/menu2/menu3 art); a second click on the same button, a click elsewhere, or Esc closes it. Esc with no pull-down asks to quit.
- SPEC-UI-013 FILE pull-down: Save game, Load game, Continue game, New game, Exit game. Continue = start the current progress level; New game = reset progress to level 1 and start it; Exit = CONFIRM_QUIT.
- SPEC-UI-014 OPTIONS pull-down: Video settings, Audio settings, Game controls (the three option screens). HELP pull-down: Game controls, Game overview, Game interface (slide decks). PLAY opens LEVEL. WEAPONS CHART opens the weapons + vehicle-data deck. SCORE CHART opens SCORES. CREDITS opens the credits deck.
- SPEC-UI-015 SLIDES: Left click on the left third / Left key = previous page, right two thirds / Right key / Enter / Space = next; Esc, or going past the last page = back to MAIN. Decks: overview(overview, tips), controls(key, rat, joy), interface(interface, gamescreen), weapons(weapons1..3, nine vehicle data pages), credits(credA..E).
- SPEC-UI-016 LEVEL: grid of levels 1..99; levels `<= progress` are selectable, others locked. Selecting starts that level. Esc = MAIN. Progress is "highest level reached" (SPEC-UI-040).
- SPEC-UI-017 QUIT/CONFIRM_QUIT: Yes ends the program, No/Esc returns to MAIN.
- SPEC-UI-018 After a run: death or quit with level L -> score L is offered to the table; if it qualifies go NAME then SCORES then MAIN, else MAIN. Winning a level advances progress and continues with the next level without leaving the game; clearing the last level (99) shows END then NAME/SCORES/MAIN with score 100. (Original has no points; spec/re/behaviour-scoring.md.)
- SPEC-UI-019 PAUSE: Esc in game opens PAUSE (game frozen, cursor shown): Resume / Quit to menu. Esc again resumes. Quit to menu counts as "quit" (SPEC-UI-018).

## Settings
- SPEC-UI-020 Settings mirror `BH2002.ini [SETTINGS]`: Resolution 0/1/2 = 640x480 / 800x600 / 1024x768 window, Music 0/1, Fx 0/1, MouseMode 0/1, MouseInvert 0/1, Texturas 0/1 (stored, no effect yet).
- SPEC-UI-021 Option screens use the label sheets (`menuaudio`: music on/off, sound on/off; `menucontrols`: mouse normal/reverse/loose/tight; `menu2video`: three resolutions). Clicking a row sets that value at once; the active rows are highlighted. Esc/Back returns to MAIN.
- SPEC-UI-022 Mapping to the game: Fx -> sound on; MouseMode and MouseInvert: see SPEC-UI-023. Settings are applied at each level start.
- SPEC-UI-023 The original writes MouseInvert/MouseMode to the game in swapped order (menu-flow.md, likely). We keep the user-visible meaning: "mouse reverse" sets the game's vertical invert, "mouse loose" sets its loose flag. Defaults follow the shipped ini (MouseInvert=1, MouseMode=0): invert on, tight.

## Persistence
- SPEC-UI-030 Config file `<obh_platform_config_dir()>/obh.ini`, INI text, same section/key names as `BH2002.ini` plus `[PLAYER] Name=`, `Level=` (progress). Unknown keys ignored; out-of-range values clamped; missing file = defaults. Written on every setting change and after a run.
- SPEC-UI-031 High scores: ten `Name%02u` / `Score%02u` pairs, defaults copied from the shipped ini facts (BEACH HEAD, 50 30 25 20 15 13 11 9 7 5). Insert: a score qualifies if it is greater than the lowest entry; equal scores rank after existing ones; table stays sorted descending; names are truncated to 15 chars.
- SPEC-UI-032 Save slots: 20 slots, file `<obh_platform_save_dir()>/000000NN.sav` (NN = 01..20). Format is our own (original unknown): text, first line `OBHSAVE 1`, then `level=<n>` and `name=<text>`. Loading a slot sets progress to its level (it sets progress exactly, even lower) and starts it. Bad/missing file = empty slot.
- SPEC-UI-033 SAVE screen: click a slot, type a name (printable ASCII, 15 max, Backspace edits), Enter or click Save writes the slot with the current progress level. LOAD: click a used slot loads it. Layout: 2 columns x 10 rows over `saveload/save|load` pages.
- SPEC-UI-040 Progress: a win of level L sets progress = max(progress, L+1) (cap 99); death/quit does not change it.

## Audio
- SPEC-UI-050 Menu music: `Fichas/sfx/preludio.xm` (intro) and `Menu.xm` (all other front-end screens), looped, via raylib's XM decoder; stopped while the game runs; Music=0 mutes it.
- SPEC-UI-051 Click sounds: `sonidos.dat` entries (guess: 0 = button click, 1 = back/cancel, 2 = play/confirm); gated by Fx.

## Recovered geometry and viewer (round 2)
- SPEC-UI-060 (confirmed, static RE of `bh2.ews`) Main buttons come from an Exelib button table built at 0x404783..0x404b4f: each entry is (id, texture, screen rect x y w h, normal uv rect, hover uv rect) as fractions of 640x480 and of the 256x256 `botones.tga`; hit test is `x <= mx < x+w`, `y <= my < y+h`, first match. On the 640x480 canvas: top bar y=6, h=26: FILE x130 w71, OPTIONS x207 w70, CREDITS x284 w71, HELP x361 w71, QUIT x438 w71; bottom bar y=448: WEAPONS CHART x155 w128, PLAY x289 w66, SCORE CHART x361 w128. Art rects are in `ui_flow.c` `MAIN`; hover art is 78 px lower in the sheet (confirmed: uv 0.3046 vs 0).
- SPEC-UI-060b Pull-down rows (FILE 5, OPTIONS 3, HELP 3) are hit boxes x 174..463 (0.2718 and +0.4515 of 640), pitch 26 (0.0542), hit height 29 (0.0604, so rows overlap by 3 px and the first row wins), first row top y=172 (FILE) / 198 (OPTIONS, HELP). Label sheet drawing position is not in the table: we centre the 256 px sheet at x=192 and align its measured first row with the hit row (guess).
- SPEC-UI-060c Transition states (menu state variable, from the click handler at 0x40150c): main menu = 2; FILE rows -> 10, 11, 100 (continue), 100 with a "new game" flag, 50 (exit); OPTIONS rows -> 20, 21, 22; HELP rows -> 30, 31, 32; CREDITS -> 40; WEAPONS CHART -> 60/61 (list/data toggle); SCORE CHART -> 80; PLAY -> 100; QUIT -> 50. This matches our flow (SPEC-UI-012..016); which OPTIONS/HELP row opens which page is still our guess.
- SPEC-UI-061 The nine vehicle data pages (weapons deck pages 4..12) show a rotating 3D model inside the grey box (canvas 68,86 338x251): Geometry.3D hull slot (tank 0x25, APC1/2/3 0x49/0x4D/0x51, cobra 0x8E, CH53 0xB2, C130 0xD2, jet 0x75, bomber 0x85) plus linked children at their Translate, textured via the engine texture cache, spun about Y at 0.8 rad/s, flat shadow quads skipped. The original used `vehicles/*.3DB` and a highlight frame art that is not on the disc. If Geometry.3D is missing the page stays static. `src/ui/ui_vehicle.c`; screenshots `--ui-screen vehicle0..8`.
- SPEC-UI-062 `Texturas` (ini): 1 = bilinear model textures, 0 = nearest. `ui_textures()` is read by `main.c` at level start (`apply_textures`). Default is 1 (the shipped ini says 0 but its meaning is unknown). No UI row sets it (the original video sheet has resolution rows only); edit `obh.ini`.
