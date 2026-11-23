# 0017. Build outputs may bundle assets; the repository never does
- Status: accepted (amends ADR-0002 and, for the web port, ADR-0015 item 1)
- Date: 2026-11-23
## Context
ADR-0002 keeps game data out of the repo. Users still want a package or a web build that runs without a manual extract step, and the maintainer builds and deploys everything locally.
## Decision
1. **Source repo**: no asset or extracted file is ever tracked. `.gitignore` stays; `scripts/check-no-assets.mjs` (ctest `no_assets`) fails when `jj file list` / `git ls-files` shows asset-like files (`.t24 .r24 .tga .wav .xm .3D .3DB .hmap .mmap`, `Geometry.3D`, `ShapeData`, `Level_NN`, `BeachheadIn/Out`, installer cabs and exes, and so on).
2. **Build outputs** may carry assets. The runtime set is `BH2Game/` and `Fichas/` of `BH_ASSET_DIR` (default `out/assets`; `scripts/lib.mjs` `RUNTIME_ASSET_DIRS`), without the original `BH2.exe`. `--with-assets` is the default for `package.mjs` and for the web builds; if the assets are missing the build continues without them and prints a warning; `--no-assets` skips them.
3. **Lookup**: `BH_ASSET_DIR` wins; otherwise `<exe dir>/assets` when it exists (packages, web `/assets`); otherwise `out/assets`.
4. Packages and web builds carry the asset-ownership notice from ADR-0016.
5. Distribution of a build that contains assets is the maintainer's responsibility and decision; nothing in the repo automates publishing.
## Consequences
Web builds without assets show an import screen (ADR-0018). ADR-0015's "assets never hosted" stays true for the repo only.
