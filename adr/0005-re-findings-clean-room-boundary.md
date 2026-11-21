# 0005. How RE findings are recorded (clean-room boundary)
- Status: accepted
- Date: 2026-11-22
## Context
We analyse a copyrighted binary and data files. The repo is public. Implementers (elephant/goldfish) must work from descriptions, not from decompiled code.
## Decision
Two zones:
- `out/re/` (ignored): raw material — Ghidra projects, decompiler output, hex dumps, string dumps, converted previews, scratch notes. Never committed.
- `spec/re/` (committed): findings rewritten in our own words — file layouts as field tables (offset, size, type, meaning), behaviour as prose/pseudocode we wrote, numeric constants only when needed for interop/fidelity (e.g. a header magic, a speed value), with a confidence tag and evidence pointer (function address or file offset, not code).
Implementers of `src/` read `spec/` only, never `out/re/` decompiler output.
## Consequences
Slight overhead of rewriting; keeps the repo shareable and the reimplementation independent.
