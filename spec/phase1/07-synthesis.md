# Synthesis

## P1-18 Phase 1 synthesis -> Phase 2 specs  (P review, E write)
- Goal: turn `spec/re/*` findings into requirement specs Phase 2 can implement.
- Inputs: all `spec/re/*.md`.
- Do (E): write `spec/assets/<format>.md` per format with requirements `SPEC-ASSET-NNN` (what the loader must accept, produce, reject), each with an acceptance check runnable without game data (synthetic fixture) plus one optional check against `out/assets`. Draft the loader API (`include/assets.h` signatures as prose, not code).
- Do (P): review completeness and API; decide open questions; write ADRs for any design choice; mark Phase 1 done in ROADMAP and STATE.
- Output: `spec/assets/*.md`, updated `spec/ROADMAP.md`, `out/session/STATE.md`.
- Acceptance: each format in `spec/re/inventory.md` has a `spec/assets/` file; planner sign-off line added to STATE.md.
