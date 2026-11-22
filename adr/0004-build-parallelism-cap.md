# 0004. Cap build parallelism at 4 jobs
- Status: accepted
- Date: 2026-11-22
## Context
Unbounded parallel builds froze the developer's 8-core PC.
## Decision
All builds go through `scripts/build.mjs`, which uses `-j${BH_JOBS:-4}` (never above 5).
## Consequences
Slightly slower builds; machine stays responsive.
