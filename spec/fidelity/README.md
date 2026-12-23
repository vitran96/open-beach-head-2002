# Fidelity score and the v1.0 definition of done
Maintainer decision 2026-11-27: **v1.0 = the port is at least 90% faithful to the original**, measured by the score below, not estimated. Score: `node scripts/fidelity-score.mjs`. Scorecard: `spec/fidelity/scorecard.tsv`.

## v1.0 definition of done
- **SPEC-FID-001** v1.0 is reached when all of these hold:
  1. `node scripts/fidelity-score.mjs --gate` exits 0: total score >= 90% and every area >= 75% (no area can be skipped to reach 90).
  2. ctest, `node --test --test-concurrency=1 tests/play/`, `node --test tools/trace/ scripts/` and `scripts/check-no-assets.mjs` pass.
  3. No open P0 or P1 from a verifier on the last wave; no known crash.
  4. A host build and package are produced with `LICENSE` and `THIRD-PARTY-LICENSES.txt` (ADR-0016).

## How the score is made
- **SPEC-FID-002** The scorecard lists observable behaviours of the original (one per row: `id, area, item, status, evidence`), grouped in areas. Each area has a fixed weight (`#weight` lines, sum 100). An area's weight is split evenly over its rows, so splitting a row into small ones does not raise the score.
- **SPEC-FID-003** Status and credit: `match` 1 (checked equal to the original), `partial` 0.5 (compared with the original and a known difference remains, named in evidence; or built from a byte reading pinned by a test but never compared at run time), `differ` 0, `unchecked` 0 (never compared with the original), `accepted` (the maintainer decided our behaviour is the right one; the row is left out of its area's item count, so it neither adds nor costs; needs evidence naming the decision and date). A number 0..1 is allowed where the check is a ratio, e.g. lockstep ticks matched / ticks run over seeds 1..5. Unchecked scores 0, so the score is a lower bound: it only rises with proof.
- **SPEC-FID-004** Evidence is required for every status except `unchecked`, and must be something another agent can re-run or re-read: a lockstep scenario and its numbers, a test name, a `BH2.exe @ 0x...` address with a spec item, a KNOWN-GAPS row, or a screenshot comparison under `spec/analysis/`. A plain claim is not evidence. The format is checked by ctest (`fidelity_card`).

## Process
- After each wave, the verifier re-checks the rows the wave touched and updates their status. The working agent may propose a status, but does not set it.
- The total and the per-area scores go into `out/session/STATE.md` after each wave. An append-only history of the score is kept at the end of this file.
- New behaviours found later (a gap row, a new scenario) become new rows, which lowers the score if they are not yet matched. That is intended.

## Score history
| date | total | note |
|---|---|---|
| 2026-11-27 | 41.4% | first card, 158 rows (112 checked), after proofread `out/verify/proof-scorecard.md`; every area below 75% |
| 2026-11-27 | 42.0% | PLAN-FIDELITY-1 C1 (LVL-20 differ -> match), F1-d (evidence moved to `spec/analysis/wave-s3.md`), F1-c re-run from the committed `compare.mjs` (same 669,1500x4) |
| 2026-11-27 | 48.4% | PLAN-FIDELITY-2 T1 level batch (15 level rows unchecked -> partial, LVL-25 match), T2 sound (AUD-07 match), T3 shot pairs + C2 night (NGT-02/03/06/09 partial, NGT-07/08 differ), AI-16 lockstep 1.0, VIS-15 differ (start pitch) |
| 2026-11-28 | 53.9% | PLAN-FIDELITY-3 wave A (A1..A9): VIS-15, AUD-11, NGT-06/07/08/09, VIS-23 match; AI-10, AI-23, AI-26, WPN-16, AUD-08 partial; verify-all full pass, 90/90 lockstep unchanged, level states 3/21 |
| 2026-11-29 | 66.5% | PLAN-FIDELITY-4 (A10..A12, C1..C9, B1..B7, Z) verified: full verify-all 90/90 + 2 gains, levels states 7/21, B3 lockstep 35 new rows, B4 sound batch; byte check fixed AUD-14 fade and the crate ring; AI area 79 % (first area over 75 %) |
| 2026-12-06 | 83.5% | UI-06 match (bh2.ews fade bytes), VIS-16 sprite point filter; UI-16 and RUL-18 `accepted` by the maintainer (left out of their area count) |
| 2026-12-13 | 90.1% | v1.0 gate PASS (SPEC-FID-001; ai 96.2%, weapons 87.5%, levels 96.0%, visuals 85.4%, ui 81.3%, audio 80.7%, rules 91.2%, night 94.4%; 161/161 checked); verify-all 8/8 PASS (ctest 26/26, play 80/80, trace 80/80, lockstep 135/135, levels 21/21), Release Linux/Windows packages and Playwright web smoke PASS |
| 2026-12-15 | 95.2% | Post-v1.0 batches V6..V8 (`aa304205`): `AI-21`, `LVL-22`, `VIS-17`, `RUL-13`, `WPN-18` promoted to `match` (162/162 checked) |
| 2026-12-23 | 98.7% | Close-out after W4-VERIFY (the 100.0% noted on 2026-12-16 was withdrawn: VIS-09, VIS-12, VIS-13 and UI-15 failed their own acceptance and are `partial`); `VIS-04`/`UI-20`/`UI-21` `accepted` per MD-1..MD-3; falling aircraft (SPEC-GAME-143) and sound levels (SPEC-AUDIO-017) fixed; ctest 26/26, play 80/80, web tests PASS |
