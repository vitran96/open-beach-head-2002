# 0003. Spec-driven development with a Planner/Elephant/Goldfish agent swarm
- Status: accepted (partly superseded by ADR-0024: agents are now global)
- Date: 2026-11-22
## Context
Large RE task; needs quality planning but cheap bulk execution, and the work must survive limit exhaustion or a crash.
## Decision
Opus 5.5 `planner` for critical decisions, Sonnet 5.5 `elephant` for package ownership, Haiku 5.5 `goldfish` for tiny parallel tasks. `spec/` is the source of truth (requirement IDs, acceptance checks). Limit watchdog in `scripts/statusline.mjs` writes resume files to `out/session/` at 10% (5h) / 5% (weekly) remaining.
## Consequences
More up-front planning; cheaper, parallel execution; resumable sessions.
