# 0002. No game assets or extracted data in the repository
- Status: accepted
- Date: 2026-11-22
## Context
The repo will be public; shipping copyrighted assets risks takedown.
## Decision
All extracted/derived data lives in `out/` (gitignored, plus extension-based ignores). `scripts/extract-assets.mjs` builds `out/assets/` from the user's own ISO or game folder. The game loads assets at runtime from `BH_ASSET_DIR`. Specs are written in our own words; no decompiled code dumps committed.
## Consequences
Users must supply their own copy of the game. CI cannot run asset-dependent tests.
