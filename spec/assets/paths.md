# Asset path resolver
- Status: draft   - Source: spec/re/install-layout.md, ADR-0006   - Code: src/assets/path.c

Requirement IDs are stable. "Verify" names the check (T = unit test in tests/assets/test_assets.c, S = smoke test `obh-view --check` over real assets).

| ID | Requirement | Verify |
|----|-------------|--------|
| SPEC-ASSET-001 | The asset root is `$BH_ASSET_DIR` when set and non-empty, otherwise `out/assets`. It holds `BH2Game/`, `Fichas/` (and `vehicles/`) side by side. | T |
| SPEC-ASSET-002 | Lookup is case-insensitive per path component (`/` or `\` separators); an exact-case match wins. | T |
| SPEC-ASSET-003 | `obh_asset_find(rel)` tries `rel`, then `BH2Game/rel`, then `Fichas/rel`; not found returns an error with the name in `obh_err()`. Whole-file reads return a NUL-terminated copy. | T |
