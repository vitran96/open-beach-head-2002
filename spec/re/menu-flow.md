# Menu flow (front-end `bh2.ews`)
- Card: P1-17   - Author tier: elephant   - Date: 2026-11-22
- Sources: `bh2.ews` (REA/Ghidra 12.2: PE headers, string xrefs, functions 0x409390 / 0x409420 / 0x409460 and the asset-load routines at 0x403B72-0x4050D8, 0x401401-0x401FC6); `BH2002.ini`; file lists of `Fichas/`, `vehicles/`
- Status: draft. Screen list and asset assignment are from strings + file names (`likely`); **hit rectangles and the exact transition table were not recovered** (they live in a large Exelweiss-engine event table; see open questions).

## What the front-end is
`bh2.ews` is the menu program, built on Exelweiss' "Exelib 0.8.0" (source file `Menu.cpp`, window title `INTERFACE BEACH HEAD 2002`). It uses DirectDraw (mode taken from `BH2002.ini [SCREEN] ResX/ResY`, default 640x480), DirectSound, DirectInput, WinMM (tracker music from `Fichas/sfx/*.xm` and sound effects from `Fichas/sfx/sonidos.dat`), AVIFIL32, and COM.
Everything on screen is a quad textured from the `Fichas/**` TGAs: each full page is **four tiles `NAME01..NAME04`** (see `fmt-ui-images.md`), loaded by the pattern `<folder>/<name><NN>.tga`.

## Settings round trip (confirmed from code)
1. Startup: read `BH2002.ini` section `[SETTINGS]` keys `Resolution` (0 = 640, 1 = 800, 2 = 1024 pixels wide), `Music`, `Fx`, `MouseMode`, `MouseInvert`, `Texturas` (all clamped to 0/1 except Resolution); `[SCREEN]` `ResX`/`ResY`; `[NAMESCORES]` `Name01..10` and `[SCORES]` `Score01..10` through the pattern `%s%02u`.
2. Starting a game writes `.\Bh2Game\BeachheadIn` as six decimal integers separated by CRLF, in this order: **level number, screen width (640/800/1024), MouseInvert, MouseMode, Fx (sound effects), a constant 16** (the colour depth). Verified against the shipped file `1 800 1 0 1 16` and the ini defaults. BH2.exe reads the same six numbers as: level, width, then three flags that it stores as "mouse tight/loose" (the `A` key variable), "mouse invert" (the `R/I` key variable) and "sound on"; the sixth number is read and ignored. So the third and fourth flags are used by the game in the opposite order to how the menu writes MouseInvert and MouseMode (original quirk or naming mismatch; `likely`).
3. The game writes `.\Bh2Game\BeachheadOut` with two integers: **end state (0 = player died, 1 = quit with Esc) and the level reached**. The menu reads it back with `%d %d` after the game exits (0x409420).
4. Before writing, the menu clears the read-only attributes of both files.
5. Save games: `.\SAVE\00000001.sav` .. `00000020.sav` (20 slots; search pattern `.\SAVE\*.sav`); the save format is not analysed (open question). `Fichas/saveload/FINDER.DAT` is a Mac/OS file-index junk file (strings `load01.tga`, `TPICogle`), not read by code.

## Screens (states) and the TGAs each uses
| State | Purpose | Assets | Confidence |
|---|---|---|---|
| S0 Boot / error | create window, DirectDraw; on failure show message box (`DirectX Error`) and exit | - | confirmed |
| S1 Intro | music `FICHAS/SFX/preludio.xm`; legal and logos | `TEXMENU/Disclaimer.tga`, `infogrames.tga`, `beachhead titulo.tga`, `ini01..04.tga` (intro art, 4 tiles), `digital.tga` | likely |
| S2 Main menu | the hub; menu music `FICHAS/SFX/MENU.XM`; frame and sliding doors | frame `bordeizq/bordeder/bordesup1/2/bordeinf1/2.tga`, doors `puertaizq/puertader.tga`, backgrounds `fondo01..04.tga` (4 tiles), buttons `botones.tga`, `botones interior ALPHA.tga`, `cuadrados.tga`, pointer arrows `flecha.tga`, `flechita.tga`, shine `espejito.tga`, decorations `radio.tga`, `metralletita.tga`; button captions `play.tga`, `load game.tga`, `help.tga`, `credits.tga`, `exit.tga`, `final.tga` | likely |
| S3 Pull-down menus | three drop-down panels: file, options, help | `menu1 file.tga`, `menu2 opciones.tga`, `menu3 help.tga` | likely |
| S4 Options | three tabs | tab art `menucontrols.tga`, `menuaudio.tga`, `menu2video.tga`; pages `Options/Audio01..04`, `Controls01..04`, `Video01..04` | likely |
| S5 Overview / help | game description and tips | `OVERVIEW/overview01..04`, `tips01..04`, `weapons101..104`, `weapons201..204`, `weapons301..304` | likely |
| S6 Controls help | keyboard / mouse / joystick explanation | `CONTROLS/gamescreen01..04`, `interface01..04`, `key01..04`, `joy01..04`, `rat01..04` (rat = mouse) | likely |
| S7 Data (vehicle encyclopedia) | list on `listavehiculos01.tga`, a rotating 3D model from `vehicles/*.3DB` (Cobra, C130, CH53, F104, B58, Mbt70, apc1, apc2, apc3) and a data page per vehicle | `DATA/APC101..04, APC201..04, APC301..04, B5801..04, C13001..04, CH5301..04, Cobra01..04, F10401..04, MBT7001..04`; screenshot frames `cuadro de screenshots.tga`, `cuadro de screenshots highlighted.tga`, `highlight azul.tga` (named in the code but **missing from the disc**) | likely |
| S8 Save / Load | slot lists | `SAVELOAD/save01..04`, `load01..04`; slot files `SAVE\*.sav` | likely |
| S9 Credits | five pages | `CREDITOS/credA01..04` .. `credE01..04` | likely |
| S10 High scores | table of 10 names and scores | `SCORES/score01..04` over `fondo%02u` | likely |
| S11 Game | hand-off: menu writes `BeachheadIn`, the launcher runs `bh2game/bh2.exe`, then control returns and `BeachheadOut` is read | - | confirmed |
| S12 End / quit | `exit.tga` confirmation, ending art | `TEXMENU/fin01..04`, `final.tga` | guess |
Not on disc although named in code: `puertafrescader.tga`, `puertafrescaizq.tga`, the three screenshot-frame TGAs above. The PCX/GIF leftovers `metralletaon.pcx`, `metralletaoff.pcx`, `metralletaa.gif` are named in the code but the loader appears to use `metralletita.tga` instead.

### TGA assignment check
All 166 TGAs under `Fichas/` are assigned above (counting each `NAMEnn` group as used). Nothing found unused. `Fichas/saveload/FINDER.DAT` is the only non-image junk file.

## Transitions (likely, from the shape of the UI; not verified in code)
S0 -> S1 -> S2. From S2 (or its S3 drop-downs): Play (new game) -> S11 -> back to S2 or S10 (when the run ended with a high score; assumed); Load game -> S8 -> S11; Help -> S5 / S6 / S7; Options -> S4; Credits -> S9; High scores -> S10; Exit -> S12 -> quit. Each sub-screen returns to S2.

## Open questions / follow-up card FU-9
- Button hit rectangles, per-screen button lists, the transition table and the credit/intro timing are inside the engine's event tables; the string xrefs only show asset loading. Needs a dynamic run or a deeper read of the functions around 0x401F05 (intro), 0x404xxx and 0x408C4B-0x409C62 (save/load UI, uses font `Comic Sans MS`).
- Save-file format of `.sav` (what the game state includes: probably level number, score table and settings; the game itself holds no mid-level state, so a save can only hold the level number).
- Exit-code protocol between `bh2.ews` and `BH2002.exe`.
- Whether `Texturas` (texture quality) is passed to the game (it is not part of `BeachheadIn`).

## Update (UI round 2): recovered tables
Button table (0x404783..0x404b4f, constructor 0x401040, hit test 0x401880, pull-down hit test 0x4013e0) and transition state numbers are decoded: see `spec/ui/frontend.md` SPEC-UI-060..060c. FU-9 is closed for the main menu and pull-downs. Still open: rectangles of the option pages, level list, save/load slots, confirm dialogs and the vehicle list (other state handlers, not yet read).

## Update (UI round 3): full static read of the menu loop
Everything below is from `bh2.ews`, the main frame function at 0x402050 (state switch on menu+0x82c) and its callees; gaps listed above are closed. Names recorded here because the REA project could not be made persistent (see STATE.md): 0x402050 menu loop, 0x401666 main click handler, 0x4013e0 pull-down hit/jump table at 0x401648, 0x401130 main/pull-down draw, 0x4054c0 door/frame transition driver, 0x405440 doors, 0x405600 frame, 0x405ea0 `ini` backdrop, 0x405120 textured quad (x y w h u v u2 v2 as canvas fractions), 0x406d40 corner icon bars, 0x406450 page arrows, 0x408070/0x4082b0/0x4085a0 video/audio/controls pages, 0x408850 slot list, 0x407880 vehicle list, 0x409200 .sav load, 0x4090e0 .sav write, 0x409390 BeachheadIn writer, 0x409420 BeachheadOut reader, 0x409460 ini reader, 0x409720 score ini reader, 0x4099a0 score rank, 0x4099e0 score insert, 0x409980 qualifies test, 0x40e5d0 play bank sound, 0x40e600 load sonidos bank.
- Launcher (BH2002.exe, 0x401000): state variable 0 start (BH2.EWS with command line "intro"), 1 waiting for the menu, 2 waiting for the game, 3 error, 4 done. Menu exit code 0 ends, other codes run `./bh2game/bh2.exe` in `./bh2game/`; after the game it restarts BH2.EWS with no arguments.
- Menu exit codes: the loop returns 0 after the 3 s final card (quit) and 1 after the play fade (state 100 or the title's PLAY).
- Intro/title/transitions/geometry: see spec/ui/frontend.md SPEC-UI-071..090. Main loop state numbers: 0 intro (sub-stages 500 blank, infogrames, digital, title card, disclaimer, then 3 = title buttons), 1 entrance, 2 main, 10 save, 11 load, 20 video, 21 audio, 22 controls, 30 controls help, 31 overview deck, 32 interface help, 40 credits, 50 exit sequence, 60/61 vehicle list/data, 80 scores, 90 final card, 100 play fade, 110 title play.
- BeachheadOut is read with a four-int scanf of which only two are stored: end state, then level.
- Cards and decor assignments: [0x144 digital, 0x148 infogrames, 0x14c "beachhead titulo", 0x150 Disclaimer]; puerta*/borde* in the eight-texture loop; puertafresca* strings are copied but never loaded.
- Open (not RE-able statically): state 0x3d tab behaviour (SCHEMATIC/TESTIMONIALS/DATA), what the original does when the game completes level 99.
