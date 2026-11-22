# 0006. Load the original asset formats at runtime; converters are dev-only
- Status: accepted
- Date: 2026-11-22
## Context
Assets ship as raw headerless images (`.t24`, `.r24`), heightmaps (`.hmap`/`.mmap`), custom models (`.3D`, `.3DB`), level files, a sound bank (`sonidos.dat`) plus standard TGA/WAV/XM/PCX/GIF. Option A: convert everything to modern formats in `extract-assets.mjs`. Option B: game reads the originals directly.
## Decision
Option B. `src/assets/` contains C loaders for each original format, decoding into raylib types (`Image`, `Mesh`, `Wave`). Standard formats (TGA, WAV, XM) go through raylib's own loaders. Converters to PNG/OBJ/WAV under `scripts/re/` exist only to inspect data during RE and write to `out/re/`.
## Consequences
Users only extract (no conversion step); one source of truth for each format (the C loader + its spec). Loader specs must be exact enough to implement without the converter scripts.
