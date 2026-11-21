# Audio data and exchange files
- Status: draft   - Source: spec/re/fmt-audio.md, fmt-sonidos.md, fmt-misc.md   - Code: src/assets/formats.c, rl.c

Requirement IDs are stable. "Verify" names the check (T = unit test in tests/assets/test_assets.c, S = smoke test `obh-view --check` over real assets).

| ID | Requirement | Verify |
|----|-------------|--------|
| SPEC-ASSET-050 | `sonidos.dat`: offset table (N = first offset/4), entries of 24-byte header (`bytes`, rate at +12, bits at +16) plus PCM; sizes must account for the whole file, otherwise error. bits 16 = signed 16-bit mono, bits 0 = signed 8-bit mono (likely). | T, S |
| SPEC-ASSET-051 | A sonidos entry converts to a raylib `Wave` (mono, data copied; 8-bit converted signed to unsigned). | T |
| SPEC-ASSET-052 | Standard WAV (8-bit mono PCM, 11025/22050 Hz) and XM go through raylib (`LoadWave`, music streams) after resolver lookup; all shipped WAVs load. | S |
| SPEC-ASSET-060 | `BeachheadIn` (6 ints) and `BeachheadOut` (2 ints) are whitespace-separated integers (CRLF); the reader returns however many ints it found, up to the maximum. Field meaning is unknown (guess in spec/re/fmt-misc.md). | T, S |
