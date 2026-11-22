# sonidos.dat menu sound bank (Fichas/sfx/sonidos.dat)
- Card: P1-13   - Author tier: elephant   - Date: 2026-11-22
- Sources: file bytes; `scripts/re/sonidos_probe.mjs` (parses, asserts full coverage, writes WAVs to `out/re/P1-13/`)
- Status: draft

All integers little-endian u32. File = offset table, then entries back to back; the last entry runs to end of file. 187958 bytes, 5 entries, no gaps (script asserts it).

## Layout (confirmed: sizes sum to the file length exactly)
| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 4*N | `offsets[N]` | Absolute file offset of each entry. `offsets[0]` is also the table size, so N = offsets[0]/4 (here 20/4 = 5). |
| entry+0 | 4 | `data_bytes` | PCM byte count; equals next offset minus entry offset minus 24 (last: file size). |
| entry+4 | 8 | zero | Always 0 (two u32). |
| entry+12 | 4 | `rate` | Sample rate in Hz. |
| entry+16 | 4 | `bits` | 16, or 0 (see below). |
| entry+20 | 4 | junk | Looks like a runtime pointer saved by the original tool; ignore (guess). |
| entry+24 | data_bytes | PCM | Mono, raw, no RIFF. |

## Entries
| # | offset | bytes | rate | bits | duration | notes |
|---|---|---|---|---|---|---|
| 0 | 20 | 30366 | 44100 | 16 | 0.34 s | signed 16-bit mono |
| 1 | 30410 | 33818 | 44100 | 16 | 0.38 s | same |
| 2 | 64252 | 59682 | 44100 | 16 | 0.68 s | same |
| 3 | 123958 | 23278 | 44100 | 16 | 0.26 s | same, louder (rms 9300 vs ~1000-1800) |
| 4 | 147260 | 40674 | 8000 | 0 | 5.08 s | `bits`=0 treated as signed 8-bit mono (likely): lag-1 autocorrelation 0.74 as signed, ~0 as unsigned. Looks like a recording (speech/jingle), unclear. |

Confidence: layout confirmed; 16-bit mono confirmed by waveform stats (adjacent-sample correlation 0.74-0.94, peaks 19k-23k, no clipping); entry 4 format likely. Entries start with a few zero samples.

## Which UI sound is which
Not determined (guess: entries 0-3 are short button/click effects, 4 a longer voice/stinger). Find via the menu code xrefs to the bank loader in `BH2002.exe` (not `BH2.exe`; the menu is the launcher); left to the exe-map card.

## Reimplementation
Parse table, wrap each entry in a `Wave`/RIFF header at load (raylib `LoadWaveFromMemory` on a synthesised header, or fill a `Wave` struct directly with sampleRate/sampleSize/channels=1). Entry 4: convert signed->unsigned 8-bit (+128) first.

## Open questions
- UI mapping of entries; whether entry 4 is 8-bit as guessed (listening check needed by a human).
