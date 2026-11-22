# Audio cards

## P1-12 WAV + XM check  (G)
- Goal: confirm all audio except `sonidos.dat` is standard and loadable by raylib.
- Inputs: `BH2Game/*.wav`, `Fichas/sfx/*.xm`.
- Do: parse RIFF headers (`scripts/re/wav_info.mjs`: format tag, channels, rate, bits, duration); for XM print module name, channels, patterns, instruments.
- Output: `spec/re/fmt-audio.md` table: file -> format, rate, bits, channels, length; grouping notes (distance variants `ExClose/ExFar/ExMuffle/ExBig/ExHit`, `CannonClose/Far`, `Ricocht1..4`, `Soldead1..4`).
- Acceptance: every WAV is PCM (format tag 1) or flagged; both XM files parse.

## P1-13 `sonidos.dat` sound bank  (E)
- Goal: layout of the menu sound bank.
- Inputs: `Fichas/sfx/sonidos.dat`.
- Do: look for embedded `RIFF` signatures or a header table; if raw PCM, find offsets/lengths/rate by listening (write WAVs to `out/re/P1-13/`).
- Output: `spec/re/fmt-sonidos.md`: header/table layout, entry count, per-entry audio format, which entry is which UI sound (if determinable).
- Acceptance: extracted entries cover the whole file; each WAV plays as clean audio (elephant listens or checks for sane waveform stats).
