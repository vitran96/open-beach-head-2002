# Small config and text files
- Card: P1-11   - Author tier: elephant   - Date: 2026-11-22
- Sources: files under `out/assets/` (root and `BH2Game/`), `file(1)`, byte/strings scans of `BH2002.exe`, `BH2Game/BH2.exe`, `bh2.ews`
- Status: draft

Process architecture learned along the way (likely; from strings, to be confirmed by P1-14/15): `BH2002.exe` (28 KB) is only a launcher: it starts `BH2.EWS` (a PE: the menu/interface front-end, window title "INTERFACE BEACH HEAD 2002", source file `Menu.cpp`) and, depending on the menu status it gets back, starts `./bh2game/bh2.exe` (the 3D game). The two exchange state through the tiny files `BeachheadIn` and `BeachheadOut`. The front-end reads `BH2002.ini` and the `Fichas/` art, music and `sonidos.DAT`; the game reads `HMap1501x1501.hmap`, `MMap1501x1501.mmap`, `Geometry.3D`, `ShapeData`, `Level_NN`, `BeachheadIn`.

## BH2002.ini
- Purpose: user settings and high-score table, INI format, read by the front-end (`bh2.ews`, path `./BH2002.ini`; key names found in its strings).
- Format: text, sections `[SCREEN]` (`ResX=640`, `ResY=480`), `[SETTINGS]` (`Resolution`, `Music`, `Fx`, `MouseMode`, `MouseInvert`, `Texturas` = 0/1 flags; texturas = Spanish for textures), `[NAMESCORES]` (`Name01..10`, default `BEACH HEAD`), `[SCORES]` (`Score01..10`, defaults 50, 30, 25, 20, 15, ... 5). The file also holds the original's default state, so a reimplementation can write its own with the same keys.
- Relevant to reimplementation: yes (settings + high scores; keep key names for compatibility).
- Confidence: confirmed (file) / likely (reader).

## BeachheadIn
- Purpose: front-end -> game hand-off. 
- Format: text, CRLF, six integers one per line (`%d%d%d%d%d%d` pattern in `BH2.exe`): shipped values 1, 800, 1, 0, 1, 16. Meaning not established. guess: first = level number, second = screen width/resolution hint, others = sound/music/mouse flags and a colour depth (16).
- Relevant to reimplementation: yes, only as a hint of the options the game needs (level, resolution, flags); we will pass these in-process, not through files.
- Confidence: likely (format), guess (field meaning).

## BeachheadOut
- Purpose: game -> front-end result.
- Format: text, CRLF, two integers (`1`, `1`). guess: game status/exit reason and the level or score outcome the menu uses to decide the next screen.
- Relevant: yes, as a note that the game reports status to the menu; contents to be resolved in P1-15/P1-17.
- Confidence: guess.

## DATA.TAG
- Purpose: InstallShield disc tag (company, application, version).
- Format: INI `[TagInfo]`: `Company=Infogrames`, `Application=BeachHead 2002`, `Version=1.00.000`.
- Relevant: no (installer).  Confidence: confirmed.

## SETUP.INI
- Purpose: InstallShield setup settings read by `Setup.exe`.
- Format: INI `[Startup]` (`AppName=BeachHead 2002`, `FreeDiskSpace=506`, `EnableLangDlg=Y`), `[ISUPDATE]` (`UpdateURL=` empty).
- Relevant: no (installer).  Confidence: confirmed.

## lang.dat
- Purpose: InstallShield "choose setup language" dialog strings for ~10 languages (`[0x0409]` English, `[0x0407]` German, `[0x040c]` French, `[0x0410]` Italian, `[0x040a]` Spanish, ...).
- Format: INI-style text, Windows-1252, keys `TITLE`, `DESCRIPTION`, `OK`, `Cancel`.
- Relevant: no.  Confidence: confirmed.

## os.dat
- Purpose: InstallShield platform table mapping OS names to bit flags (Windows 3.1, 95, 98, NT 3.51/4.0 on Intel/Alpha/MIPS).
- Format: INI-style text `[Info] Name=PLATFORM`, then `[0x0009]` with `<OS name>=0x<16 hex digits>`.
- Relevant: no.  Confidence: confirmed.

## layout.bin
- Purpose: InstallShield installer layout: a 609-byte binary list of the setup files on the disc (`Setup.exe`, `_sys1.cab`, `data1.cab`, `setup.ins`, ...).
- Format: binary, small header followed by NUL-terminated file names; no game content.
- Relevant: no.  Confidence: likely (names read from strings; header not decoded).

## bh2.ews
- Purpose: not a data file: a 172 KB Windows PE (32-bit GUI executable) that is the **menu/interface program** launched by `BH2002.exe`. It uses DirectDraw (window title and errors such as "can't create primary surface"), plays `Fichas/SFX/MENU.XM` and `preludio.xm` (the music), loads every `Fichas/**.tga` menu page with the `%s%02u.tga` naming (page name + tile number 01..04), `sonidos.DAT`, and reads/writes `BH2002.ini`.
- Format: PE32; analysed as an executable in P1-14 (`.ews` = extension probably chosen by the developer to avoid it being treated as the main exe).
- Relevant: yes, as the source for the menu flow and UI asset list (P1-17).
- Confidence: likely (strings); needs Ghidra confirmation.

## Fichas/saveload/FINDER.DAT
- Purpose: Macintosh Finder desktop database fragment (HFS creator/type records such as `TPIC`/`ogle` for `LOAD01.TGA` ... `SAVE04.TGA`), an artefact of the disc being mastered from a Mac-formatted volume.
- Format: binary, 736 bytes, repeated records of (file name, type/creator codes, 8.3 name).
- Relevant: no.  Confidence: likely.

## autorun.inf
- Purpose: CD autorun: `open=Autorun.exe`.
- Format: INI `[autorun]`.
- Relevant: no.  Confidence: confirmed.

## Visit Infogrames.url
- Purpose: Windows internet shortcut to the publisher site.
- Format: INI `[InternetShortcut]` `URL=...`.
- Relevant: no.  Confidence: confirmed.

## lbl
- Purpose: 6-byte text file containing the string `BH2002` without a line terminator; a label/identifier, probably read by the autorun/launcher to recognise the disc. guess.
- Format: ASCII, no newline.
- Relevant: no.  Confidence: likely (content), guess (reader).

## README.TXT
- Purpose: release notes for the original game: system requirements and the control scheme (gameplay facts below, own words).
- Format: ASCII text.
- Controls (confirmed by the document): mouse aims, left button fires the selected weapon; Space cycles weapons; `A` toggles mouse sensitivity tight/loose; `R` or `I` inverts vertical mouse; `M` fires a missile; `F` fires flares; `B` calls a bomber air strike (defensive); `G` switches to the handgun; `S` toggles sound; `Esc` returns to the menu/quits; `1` = unlimited-ammo cheat, `2` = unlimited-health cheat.
- Also states: enemies and individual weapons get smarter as levels advance; each wave/level uses a different mix/order/number of enemies; players should prioritise targets and ration ammunition.
- Relevant: yes (input map and design intent).  Confidence: confirmed.

## Open questions
- Meaning of each field in `BeachheadIn`/`BeachheadOut` (P1-15).
- Exact launch protocol between `BH2002.exe`, `BH2.EWS` and `BH2.exe` (P1-14/15).
