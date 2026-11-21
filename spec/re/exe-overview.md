# Executable overview (P1-14)
- Card: P1-14   - Author tier: elephant   - Date: 2026-11-22
- Sources: `out/assets/BH2Game/BH2.exe`, `BH2002.exe`, `bh2.ews`, `Autorun.exe` (PE headers, import tables, string scans, REA/Ghidra 12.2). Raw dumps are in `out/re/P1-14/` (not committed).
- Status: draft

Summary of the answer to the card: **BH2.exe is a DirectX 7 program (DirectDraw 7 + Direct3D 7 + DirectSound 7), 16-bit colour, no DirectInput, no music, no Direct3D import (D3D7 is reached through COM on the DirectDraw object).** Every asset file name that BH2.exe references is listed at the end.

## Process architecture (confirmed from strings + imports)
`BH2002.exe` (launcher) -> `bh2.ews` (menu front-end, Exelweiss engine) -> `BH2Game/BH2.exe` (the 3D game) -> back to `bh2.ews`. State is passed by the two tiny text files `BH2Game/BeachheadIn` and `BH2Game/BeachheadOut` (see `fmt-misc.md`). Settings and high scores live in `BH2002.ini`.

## BH2.exe (the game)
| Fact | Value | Confidence |
|---|---|---|
| Format | PE32, i386, Windows GUI subsystem, 251,392 bytes | confirmed |
| Toolchain | Microsoft linker 5.0 / Visual C++ 6 era statically linked CRT (heap, lowio, stdio, `_matherr` messages); link timestamp 2001-10 | confirmed |
| Packer | none (plain sections) | confirmed |
| Image base / entry | 0x00400000 / 0x00430C30 (CRT start-up, which calls the real WinMain at 0x0040101D) | confirmed |
| Sections | `.text` VA 0x401000 (0x38546 bytes, file off 0x400); `.rdata` 0x43A000 (0xAF7); `.data` 0x43B000 (virtual 0x3F174, only 0x3800 in file, rest zero-init); `.idata` 0x47B000. File offset of a `.data` address = VA - 0x43B000 + 0x39600 | confirmed |
| Functions found | about 235 local functions after auto-analysis; large stretches of `.text` are single huge functions (the Geometry.3D parser, the per-frame entity update) | confirmed |
| Window | class name `Beachhead2`, title `3D Viewer`, popup window, created 1024x768 then the real mode is set through DirectDraw | confirmed |
| Stack reserve | 1 MB | confirmed |

### Imports
- KERNEL32: file I/O (CreateFileA, ReadFile, WriteFile, SetFilePointer), heap/virtual memory, GetTickCount (frame pacing), LoadLibraryA/GetProcAddress (only CRT use), env/codepage helpers.
- USER32: RegisterClassA, CreateWindowExA, ShowWindow, UpdateWindow, PeekMessageA/GetMessageA/TranslateMessage/DefWindowProcA, GetCursorPos, SetCursorPos, ShowCursor, LoadCursorA, GetDC. **No DispatchMessage**: the window procedure is only a stub; input is read from the message queue directly and from the cursor position.
- GDI32: SetBkMode, SetTextColor, TextOutA, GetStockObject. Used only to draw the HUD text over the back buffer.
- DDRAW.dll: `DirectDrawCreateEx` (so DirectDraw **7**).
- DSOUND.dll: one import by ordinal 1 (= `DirectSoundCreate`).
- No DINPUT, no WINMM, no D3DIM/D3D8 import.

### DirectX version evidence
- The GUID passed to `DirectDrawCreateEx` is `IID_IDirectDraw7` (15E65EC0-3B9C-11D2-B92F-00609797EA5B).
- The game then asks the DirectDraw7 object (QueryInterface) for `IID_IDirect3D7` (F5049E77-4861-11D2-A407-00A0C90629A8) and creates a device with the hardware HAL device GUID (84E63DE0-46AA-11CF-816F-0000C020156E, "HAL"). All 3D is therefore **Direct3D 7 hardware (HAL) device, immediate mode**; there is no software rasteriser path.
- Surfaces created: primary (front) surface; a 3D-capable back buffer of the screen size; a 16-bit Z-buffer (video memory) attached to it. Viewport is the full screen. Render states set once at start: Z-enable on, plus two more state values (numbers 0x88 and 0x89, set to 0; meaning not identified).
- Display modes supported: 640x480, 800x600, 1024x768 all at 16 bpp, full-screen exclusive (or windowed "normal" cooperative level when full-screen is off). A frame-rate limiter (one tick every 28 ms or more) can be turned on by a data flag.
- Colour conversion helpers in the binary convert 24-bit RGB texel data to RGB555 / RGB565 / 8-bit grey, i.e. textures are stored as raw 24-bit (`.t24` / `.r24`) and converted at load time to the surface format (see `fmt-t24.md`).

### Input
Mouse position through `GetCursorPos`, recentred with `SetCursorPos` to the screen centre; left button state read from the window messages; keyboard through `WM_KEYDOWN` characters. Key list and meanings in `behaviour-player.md`.

### Sound
DirectSound, one `IDirectSoundBuffer` per effect and several duplicated buffers per fast-firing effect (round-robin). Sources are the `*.wav` files listed below. There is no music in the game exe (music is in the front-end, `Fichas/sfx/*.xm`).

### Command line / registry / ini
BH2.exe takes no command line switches and uses no registry key (none of these strings or APIs are present). Configuration comes only from the file `BeachheadIn` in the working directory (read as six integers; first is the level number) and it writes `BeachheadOut` on exit.

### Asset file names referenced by BH2.exe (complete)
- Hard-coded: `HMap1501x1501.hmap`, `MMap1501x1501.mmap`, `Geometry.3D`, `ShapeData`, `BeachheadIn`, `BeachheadOut`.
- Printf-built level files: `Level_0N` for levels 1-9, `Level_NN` for 10-99; for level numbers 100 and above the loader loads `Level_(91 + level mod 10)` (so the last ten levels repeat; a result of 100 has no file on the disc, guess: unreachable).
- Sound effects (all `.wav` in `BH2Game/`): AntiAir, MachineGun, Tank, Truck, Jet, Bomber, Cobra, CH53, C130, Prize, Metalbig, Metalshort, Ricocht1, Ricocht2, Ricocht3 (listed twice, the fourth slot reuses it), Pistol, Rifle, Missile, CannonClose, CannonFar, ExClose, ExFar, ExMuffle, ExHit, ExBig, Soldead1..Soldead4. All of these exist on the disc. `Ricocht4.wav` and `HeliAttack.wav` exist on the disc but are never named by BH2.exe (the fourth ricochet slot loads `Ricocht3.wav` a second time: original quirk).
- **Textures (`*.t24`, `*.r24`) are not named in the exe**: they are named inside `Geometry.3D` by `TextureMap <file> <index> <bpp> <w> <h>` lines (70 entries). Terrain textures (`TerrainClose01..16`, `TerrainFar1..9`, `Sky*`) are also referenced from there or by the terrain code through indices, not by name in the exe (likely, see open questions).

## BH2002.exe (launcher)
Tiny 28 KB MSVC program (no packer).
1. Registers a window class and creates a window (title string `BeachHead 2000` is a leftover name).
2. Uses `ChangeDisplaySettingsA`, `SystemParametersInfoA`, `GetSystemMetrics`, `ShowCursor`.
3. Runs `BH2.EWS` (the menu) with `CreateProcessA`, waits for it (`GetExitCodeProcess`).
4. Looks at the exit code: if the menu asks for the game, runs `./bh2game/bh2.exe` the same way, then returns to step 3.
5. Error strings: "Can't execute th.ews", "Can't execute game".
Evidence: strings and imports only (the control flow of step 4 is inferred, `likely`).

## bh2.ews (front-end menu, "INTERFACE BEACH HEAD 2002")
- PE32, i386, 168 KB, built with the "Exelib 0.8.0" engine of Exelweiss (strings `Exelib 0.8.0`, `EXELWEISS GAME`); source path string `Menu.cpp`.
- Imports DDRAW, DSOUND, DINPUT, WINMM, AVIFIL32 (AVI), OLE32 (COM init), GDI32/USER32/KERNEL32.
- Reads `./BH2002.ini`, `Fichas/**` art, `FICHAS/SFX/MENU.XM` and `preludio.xm` (tracker music), `fichas/sfx/sonidos.DAT` (menu sound bank), `vehicles/*.3DB` (for the rotating vehicle viewer), `.\SAVE\NNNNNNNN.sav` (20 save slots, `00000001.sav` ... `00000020.sav`, glob `.\SAVE\*.sav`), and writes `.\Bh2Game\BeachheadIn` and reads `.\Bh2Game\BeachheadOut`. Details: `menu-flow.md`.
- Error strings: cannot create primary surface / cannot set graphics mode / cannot set exclusive mode / cannot init DirectDraw.

## Autorun.exe (disc autorun)
707 KB, packed with **ASPack** (section `.aspack`, Delphi-style `CODE/DATA/BSS` sections, resources 600 KB). It is the CD splash/autorun program (autorun.inf opens it), unrelated to game logic. Not analysed further (packed; a static look needs an unpacker, which we do not install). Irrelevant to the reimplementation.

## Open questions
- Exact mapping of the six `BeachheadIn` integers beyond the first (level). See `exe-map.md` (open questions).
- Whether `HeliAttack.wav` and `Ricocht4.wav` are used anywhere (not by name in BH2.exe).
- The exit-code protocol between `bh2.ews` and `BH2002.exe`.
