# UI and vehicle images (TGA / PCX / GIF / BMP)
- Card: P1-05   - Author tier: elephant   - Date: 2026-11-22
- Sources: `scripts/re/tga_info.mjs` (header scan of all 175 TGAs; spot conversions in `out/re/P1-05/`), `file(1)` for PCX/GIF/BMP
- Status: draft

## Summary (confirmed)
- All 175 TGAs are **type 2 (uncompressed true-colour), bottom-left origin, 24 or 32 bpp** (129 are 24 bpp, 46 are 32 bpp with 8 alpha bits); every file has the TGA 2.0 footer. raylib `LoadImage` handles all of them natively. No RLE, no colour-mapped, no top-origin files.
- Dimensions are all powers of two (32..256), i.e. GPU-texture sized.
- The extensionless `menu1/menu2/menu3/load` files mentioned in the card do not exist on this ISO; the menu art is `Fichas/TEXMENU/menu1 file.tga`, `menu2 opciones.tga`, `menu3 help.tga`, `load game.tga` (all 256x256 / 128x64 as in the table).
- Other formats: `Fichas/TEXMENU/metralletaon.pcx`, `metralletaoff.pcx` = PCX v3, 256x256, 3 planes x 8 bit, RLE (raylib has no PCX loader: needs a small decoder or is a leftover); `metralletaa.gif` = GIF89a 256x256 (likely unused leftover); `BH2002.bmp` = 800x600 24-bit BMP (launcher art, not used by the game; raylib's default build has no BMP loader); `setup.bmp` installer art, ignore.

## Tiled full-screen pages (likely)
Files ending `01..04` form one screen split into four GPU textures. Sizes 256x256, 256x256, 256x128, 256x128 give a **512 x 384** image: 01 = top-left, 02 = top-right, 03 = bottom-left, 04 = bottom-right (order not verified visually; the 256x128 tiles can only be the bottom row). Groups with four 256x256 tiles (`Options/*`, `controls/interface`, `TEXMENU/fondo`, `TEXMENU/ini`) make 512 x 512 (likely the 4:3 UI is stretched or cropped to the 640x480 window). Single-tile files are menu widgets/borders.

## Table
Columns: dir | files (group) | W x H per file | bpp | alpha. Group meaning is by name (Spanish: fondo=background, borde=border, botones=buttons, puerta=door, listavehiculos=vehicle list, metralleta=machine gun).

| Dir | Files | W x H | bpp | Alpha |
|-----|-------|-------|-----|-------|
| `Fichas/Options/` | Audio01.tga, Audio02.tga, Audio03.tga, Audio04.tga | 256x256,256x256,256x256,256x256 | 24 | no |
| `Fichas/Options/` | Controls01.tga, Controls02.tga, Controls03.tga, Controls04.tga | 256x256,256x256,256x256,256x256 | 24 | no |
| `Fichas/Options/` | Video01.tga, Video02.tga, Video03.tga, Video04.tga | 256x256,256x256,256x256,256x256 | 24 | no |
| `Fichas/TEXMENU/` | Disclaimer.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | Fin01.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | beachhead titulo.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | bordeder.tga | 128x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | bordeinf1.tga | 256x128 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | bordeinf2.tga | 256x128 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | bordeizq.tga | 128x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | bordesup1.tga | 256x128 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | bordesup2.tga | 256x128 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | botones interior ALPHA.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | botones.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | credits.tga | 128x64 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | cuadrados.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | digital.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | espejito.tga | 64x128 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | exit.tga | 128x64 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | fin02.tga, fin03.tga, fin04.tga | 256x256,256x256,256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | final.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | flecha.tga | 32x32 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | flechita.tga | 32x32 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | fondo01.tga, fondo02.tga, fondo03.tga, fondo04.tga | 256x256,256x256,256x256,256x256 | 24 | no |
| `Fichas/TEXMENU/` | help.tga | 128x64 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | highlight azul.tga | 64x64 | 24 | no |
| `Fichas/TEXMENU/` | infogrames.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | ini01.tga, ini02.tga, ini03.tga, ini04.tga | 256x256,256x256,256x256,256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | listavehiculos01.tga | 256x256 | 24 | no |
| `Fichas/TEXMENU/` | load game.tga | 128x64 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | menu1 file.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | menu2 opciones.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | menu2video.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | menu3 help.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | menuaudio.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | menucontrols.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | metralletita.tga | 64x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | play.tga | 128x64 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | puertader.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | puertaizq.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/TEXMENU/` | radio.tga | 256x256 | 32 | yes (8-bit) |
| `Fichas/controls/` | gamescreen01.tga, gamescreen02.tga, gamescreen03.tga, gamescreen04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/controls/` | interface01.tga, interface02.tga, interface03.tga, interface04.tga | 256x256,256x256,256x256,256x256 | 32 | yes (8-bit) |
| `Fichas/controls/` | joy01.tga, joy02.tga, joy03.tga, joy04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/controls/` | key01.tga, key02.tga, key03.tga, key04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/controls/` | rat01.tga, rat02.tga, rat03.tga, rat04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/creditos/` | credA01.tga, credA02.tga, credA03.tga, credA04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/creditos/` | credB01.tga, credB02.tga, credB03.tga, credB04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/creditos/` | credC01.tga, credC02.tga, credC03.tga, credC04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/creditos/` | credD01.tga, credD02.tga, credD03.tga, credD04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/creditos/` | credE01.tga, credE02.tga, credE03.tga, credE04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | APC101.tga, APC102.tga, APC103.tga, APC104.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | APC201.tga, APC202.tga, APC203.tga, APC204.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | APC301.tga, APC302.tga, APC303.tga, APC304.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | B5801.tga, B5802.tga, B5803.tga, B5804.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | C13001.tga, C13002.tga, C13003.tga, C13004.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | CH5301.tga, CH5302.tga, CH5303.tga, CH5304.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | Cobra01.tga, Cobra02.tga, Cobra03.tga, Cobra04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | F10401.tga, F10402.tga, F10403.tga, F10404.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/data/` | MBT7001.tga, MBT7002.tga, MBT7003.tga, MBT7004.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/overview/` | overview01.tga, overview02.tga, overview03.tga, overview04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/overview/` | tips01.tga, tips02.tga, tips03.tga, tips04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/overview/` | weapons101.tga, weapons102.tga, weapons103.tga, weapons104.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/overview/` | weapons201.tga, weapons202.tga, weapons203.tga, weapons204.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/overview/` | weapons301.tga, weapons302.tga, weapons303.tga, weapons304.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/saveload/` | load01.tga, load02.tga, load03.tga, load04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/saveload/` | save01.tga, save02.tga, save03.tga, save04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `Fichas/scores/` | score01.tga, score02.tga, score03.tga, score04.tga | 256x256,256x256,256x128,256x128 | 24 | no |
| `vehicles/` | APC.tga | 256x256 | 24 | no |
| `vehicles/` | C130.tga | 256x256 | 24 | no |
| `vehicles/` | Helicopters.tga | 256x256 | 24 | no |
| `vehicles/` | Jets.tga | 256x256 | 24 | no |
| `vehicles/` | MBT70.tga | 256x256 | 24 | no |
| `vehicles/` | Prop64x64.tga | 64x64 | 32 | yes (8-bit) |
| `vehicles/` | Rotor64x64.tga | 64x64 | 32 | yes (8-bit) |
| `vehicles/` | Smoke64x64.tga | 64x64 | 24 | no |
| `vehicles/` | WindowGlass.tga | 256x256 | 24 | no |

Groups: `Fichas/data/<Vehicle>01..04` = vehicle data sheet screen (one per vehicle: APC1-3, B58, C130, CH53, Cobra, F104, MBT70); `Fichas/overview/*` = Overview/Tips/Weapons help pages; `Fichas/controls/*` = controls help (key, joy = joystick, rat = mouse, gamescreen, interface); `Fichas/creditos/credA..E` = credits pages; `Fichas/Options/*` = audio/controls/video option pages; `Fichas/saveload/*`; `Fichas/scores/score*`; `vehicles/*.tga` = 3D vehicle skins identical to the `BH2Game/*.t24` of the same name (see fmt-t24.md).

## Open questions
- Visual confirmation of tile order and how a 512-wide page maps onto 640x480.
- Which UI files the game actually loads (P1-15 string scan).
