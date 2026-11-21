# Open Beach Head 2002

Clean-room-style reverse-engineering and reimplementation of *Beach Head 2002* in **C + raylib**, built with **CMake + Ninja**. Reverse engineering uses the REA MCP (`rea`, Ghidra) — see `.claude/skills/reverse-engineer-anything`.

## Hard rules
1. **VCS = `jj`** (not git unless jj cannot do it). 
2. **NO game assets or extracted binaries in the repo.** Everything extracted/derived from the ISO/game goes to `out/` (gitignored). Only our own code, specs, ADRs and scripts are committed. Specs describe behaviour in our own words — no pasted decompiled code dumps, no copyrighted text/data tables beyond what is needed for interop facts.
3. Assets are produced by `scripts/extract-assets.sh` (ISO/game folder -> `out/assets/`). The game reads assets from a runtime path (`BH_ASSET_DIR`, default `out/assets`). Never hardcode copying assets into `src/`.
4. **Build with at most 4 jobs** (`-j4` / `CMAKE_BUILD_PARALLEL_LEVEL=4`). Use `scripts/build.sh`, never bare `ninja`/`make -j`/`cmake --build -j` without a cap.
5. **Tooling**: ask-free to add for this project only via `mise use --pin` (in `mise.toml`) or `flake.nix`. Nothing global. Record notable choices in `adr/`.
6. Cross-platform is a goal (Linux/Windows/macOS via CMake toolchains); for now only build/test the host OS (Fedora Linux). No platform-specific code outside `src/platform/`.
7. **ALL agents (planner/elephant/goldfish) use the `ponytail:ponytail` skill at level `full`** for every coding/spec task, and use `ponytail:ponytail-review` to review changes before they are committed.
8. Update `.gitignore` before a build introduces new artifacts.

## Workflow: spec-driven
`spec/` is the source of truth. Flow: **RE finding -> spec -> task -> code -> verify against spec**. No code without a spec item (`spec/<area>/*.md`, each requirement has an ID like `SPEC-AUDIO-003`). Plan lives in `spec/ROADMAP.md`; layout in `spec/README.md`. Decisions go in `adr/NNNN-title.md` (template `adr/0000-template.md`).

## Agent swarm (Planner / Elephant / Goldfish)
Defined in `.claude/agents/`:
- **planner** (Opus 5.5): critical thinking only — roadmap, architecture, spec design, ADRs, decomposition, reviewing hard results. Does not do bulk work.
- **elephant** (Sonnet 5.5): non-critical but non-trivial work — implementing modules, medium RE analysis, writing specs from findings, integrating/reviewing goldfish output. Owns memory of a work package.
- **goldfish** (Haiku 5.5): tiny, self-contained, stateless tasks (one function, one file, one lookup, one table). Give every goldfish a complete prompt; they remember nothing. Fan out many in parallel.

Rule: **always break work into small tasks**. Planner decomposes -> Elephants own packages -> Elephants fan out Goldfish. Escalate to Planner when a decision is architectural, ambiguous, or a goldfish/elephant failed twice. Goldfish never decide; they execute.

## Limit watch & resume (PC may die)
`scripts/statusline.sh` (wired in `.claude/settings.json`) records rate limits to `out/session/limits.json` and, when **5h window <= 10% left** or **weekly <= 5% left**, writes `out/session/RESUME-<timestamp>.md` and `out/session/RESUME-LATEST.md`.
Agents must also keep `out/session/STATE.md` current (current phase/task, done, next steps, open questions, commands to resume) after each completed task. On session start, read `out/session/STATE.md` and `RESUME-LATEST.md` if present. If a limit is close, stop spawning new work, finish the current task, update STATE.md.

## Layout
`src/` game code · `include/` headers · `cmake/` toolchains/modules · `scripts/` extract/build/tools · `spec/` specs · `adr/` decisions · `out/` ALL temp/extracted/build output (ignored).
