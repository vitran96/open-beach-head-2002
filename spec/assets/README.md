# spec/assets

Requirements for the C asset loaders (`src/assets/`, `include/obh/assets*.h`, ADR-0006). Behaviour comes from `spec/re/fmt-*.md`; these files only state what the loaders must do and how it is checked.

| File | IDs | Area |
|---|---|---|
| paths.md | 001-003 | resolver |
| images.md | 010-015 | t24/r24, hmap/mmap |
| models.md | 020-030 | Geometry.3D, ShapeData |
| levels.md | 040-049 | Level_NN |
| audio-misc.md | 050-060 | sonidos.dat, WAV, BeachheadIn/Out |
| viewer.md | 070-072 | obh-view, tests |

Not covered (not loaded by the game or deferred): `.3DB` (authoring source only), INI/save files, TGA/PCX/GIF (raylib), XM playback (audio phase).
