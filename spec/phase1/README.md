# Phase 1 task cards

Rules for every card: read `CLAUDE.md`, ADR-0002/0005/0006/0007 and `spec/re/README.md` first. Raw output only under `out/re/<card-id>/`; committed findings only in `spec/re/` (own words). Probe scripts: `scripts/re/*.mjs`, built-ins only (ADR-0007), run `node scripts/re/x.mjs <args>`. No installs. When a card is done, append one line to `out/session/STATE.md` ("P1-NN done: <result file>").

Inputs: `out/assets/` = extracted ISO (created by P1-01). Paths below are relative to it unless they start with `spec/`, `out/` or `scripts/`.

| ID | Card | Tier | Depends | Parallel | File |
|----|------|------|---------|----------|------|
| P1-01 | Extract ISO | G | - | - | 01-setup.md |
| P1-02 | File inventory | G | 01 | `||` | 01-setup.md |
| P1-03 | Installer layout | E | 01 | `||` | 01-setup.md |
| P1-04 | t24/r24 raw images | G | 01 | `||` | 02-images-terrain.md |
| P1-05 | TGA/PCX/GIF catalogue | G | 01 | `||` | 02-images-terrain.md |
| P1-06 | hmap/mmap terrain | G | 01 | `||` | 02-images-terrain.md |
| P1-07 | `.3DB` vehicle models | E | 01 | `||` | 03-models.md |
| P1-08 | `Geometry.3D` | E | 01, (07 helps) | `||` | 03-models.md |
| P1-09 | `ShapeData` | E | 01 | `||` | 03-models.md |
| P1-10 | `Level_NN` files | E | 01 | `||` | 04-levels-misc.md |
| P1-11 | Small config/text files | G (one per file) | 01 | `||` | 04-levels-misc.md |
| P1-12 | WAV + XM check | G | 01 | `||` | 05-audio.md |
| P1-13 | `sonidos.dat` | E | 01 | `||` | 05-audio.md |
| P1-14 | Exe triage (all PEs) | E | 01 | `||` | 06-exe.md |
| P1-15 | BH2.exe subsystem map | E | 14 | - | 06-exe.md |
| P1-16 | Gameplay/behaviour notes | E | 15 | `||` with 17 | 06-exe.md |
| P1-17 | Menu flow | E | 05, 15 | `||` with 16 | 06-exe.md |
| P1-18 | Synthesis -> Phase 2 specs | P (review) + E (write) | all | - | 07-synthesis.md |

Dispatch order: P1-01 -> fan out 02..14 at once (cap concurrent agents by the limit watch) -> 15 -> 16 + 17 -> 18.
Format cards that hit a binary format they cannot crack after two tries: write what is known + open questions into the spec/re file and escalate; P1-15 can then find the loader function in BH2.exe (the loader code is the definitive spec).
