# Open Beach Head 2002

Clean-room-style reverse-engineering and reimplementation of *Beach Head 2002* in **C + raylib**, built with **CMake + Ninja**. Reverse engineering uses the REA MCP (`rea`, Ghidra) — see `.claude/skills/reverse-engineer-anything`.

## Start here (fresh session or new agent in this folder)
Read in this order, then continue the top item of `TODO.md`: (1) this file and `TODO.md` (the task list), (2) `out/session/STATE.md` (current state, commands, gotchas), (3) `out/rea/CONTEXT.md` before any REA/Ghidra call, (4) `spec/ROADMAP-FIDELITY.md` (fidelity plan) and `spec/KNOWN-GAPS.md` (open gaps), (5) `jj log -n 20` and `jj st` (uncommitted work), (6) `docs/lessons.md` (mistakes made before and the rule that prevents each; read it, do not repeat them). `out/session/RESUME-LATEST.md` is only written by the limit watcher; if it is older than STATE.md, ignore it. The newest `out/session/HANDOFF-*.md` (if any) is the long-form briefing for a new agent. Update `STATE.md` and `TODO.md` at the end of every task so the next session starts from them; new open work goes into `TODO.md`, not into STATE.

## Hard rules
1. **VCS = `jj`** (not git unless jj cannot do it). 
2. **NO game assets or extracted binaries are ever committed** (guard: `scripts/check-no-assets.mjs`, ADR-0017). Everything extracted/derived from the ISO/game goes to `out/` (gitignored). Build outputs (packages, web builds) may bundle assets from `out/assets` (`--with-assets`, ADR-0017). Only our own code, specs, ADRs and scripts are committed. Specs describe behaviour in our own words — no pasted decompiled code dumps, no copyrighted text/data tables beyond what is needed for interop facts.
3. Assets are produced by `scripts/extract-assets.mjs` (ISO/game folder -> `out/assets/`). The game reads assets from a runtime path (`BH_ASSET_DIR`, default `out/assets`). Never hardcode copying assets into `src/`; packaging copies them at build time only. Every build output carries `LICENSE` + `THIRD-PARTY-LICENSES.txt` (ADR-0016).
4. **Build with at most 4 jobs** (`-j4` / `CMAKE_BUILD_PARALLEL_LEVEL=4`). Use `scripts/build.mjs`, never bare `ninja`/`make -j`/`cmake --build -j` without a cap.
5. **Tooling**: ask-free to add for this project only via `mise use --pin` (in `mise.toml`) or `flake.nix`. Nothing global. Record notable choices in `adr/`.
6. Cross-platform is a goal (Linux/Windows/macOS via CMake toolchains); for now only build/test the host OS (Fedora Linux). No platform-specific code outside `src/platform/`.
7. **All agents (`global-*` and project agents) use the `ponytail:ponytail` skill at level `full`** for every coding/spec task, and use `ponytail:ponytail-review` to review changes before they are committed.
8. Update `.gitignore` before a build introduces new artifacts.

## Workflow: spec-driven
`spec/` is the source of truth. Flow: **RE finding -> spec -> task -> code -> verify against spec**. No code without a spec item (`spec/<area>/*.md`, each requirement has an ID like `SPEC-AUDIO-003`). Open tasks live in `TODO.md`, the plan in `spec/ROADMAP.md`; layout in `spec/README.md`. Decisions go in `adr/NNNN-title.md` (template `adr/0000-template.md`).

## Agent swarm
Generic agents are global in `~/.claude/agents/` (global-planner, global-elephant, global-goldfish, global-verifier, global-proofreader, global-spec-maintainer, global-spec-verifier); the gate `.claude/hooks/swarm-gate.mjs` blocks non-swarm subagent types.
The only project agent is `re-goldfish` (haiku: REA checkpoint check, `out/rea/CONTEXT.md` update, `spec/re/exe-names.tsv`).
After a plan, ask the 3-way question: (1) split to global-elephant/global-goldfish and apply, (2) save to `out/session/PLAN-<topic>-<n>.md`, (3) continue planning.
**Always break work into small tasks**; escalate to global-planner when architectural/ambiguous or an agent failed twice (see ADR-0024).
Lanes (one agent per lane at a time unless marked parallel): RUN (the only lane that starts Wine or the game outside short ours-only checks, always under the lock), SRC (`src/`, `include/`, `tests/*.c`), TOOL (`tools/`, `scripts/`, `tests/play/`), REA (`re-goldfish`), SPEC (`global-spec-maintainer`), RO (reviews, parallel). Agents never commit. The main agent commits each card by path after the agent's report and checks, never another agent's half-done files. Every dispatch prompt names the lane, the paths it may write, a time cap, and what to report. An agent blocked on the lock, a permission or a silent helper reports what it has instead of waiting.

## Verification sources
Order: (1) `objdump -d -M intel` on `out/wine/game/BH2Game/BH2.exe` (read only) and REA; (2) `out/trace/`, control-channel runs, recordings under `out/`; (3) `src/` at the cited line.
- One game/Wine instance at a time; use the CPU renderers (`SOFT_GPU` in `scripts/lib.mjs`). Every command that starts our game, Wine, a trace/capture tool or `tests/play` runs under `flock -w 900 /tmp/obh-run.lock ...` (`.claude/hooks/bash-guard.mjs` denies it otherwise). An unlocked run spoils lockstep results that run at the same time (L103). Never queue on the lock for more than 15 minutes, and never leave a queued `flock` behind. A full lockstep chain holds the lock for hours, so plan Wine sessions around it.
- Scripts answer `--help` without side effects (`helpOnly` in `scripts/lib.mjs`); if a script has no `--help`, read its header instead of trying it (a missing `--help` once started a Wine run).
- Agent shells: `rm` may be aliased to a missing `safe-rm`, so use `/bin/rm`. `wineserver -k` needs the absolute prefix (`WINEPREFIX=$PWD/out/wine/prefix`, inside `nix develop`). `pkill -f`/`pgrep -f` with a pattern from your own command line kills your shell; use `ps aux | grep '[p]attern'`.
- The original game folder `out/wine/game` is read-only for tools: scenario levels go to copies. Never write through a symlink into it (L56, L101); restore from `out/assets` and check sha256 if it changes.
- ADR-0005 (no pasted decompiler text) and ADR-0023 apply.

## REA / Ghidra: checkpoint and resume context
- Ghidra runs in checkpoint mode: the local `rea` MCP registration sets `REA_GHIDRA_CHECKPOINT_DIR=out/rea/ghidra-checkpoint` (absolute path, private, gitignored). Names and comments you add survive `close_binary` / new sessions only in that mode; `binary_session` must report checkpoints enabled (if it says ephemeral, stop and ask the user to restart the MCP server). Never switch provider or target mid-session. Names that matter also go to `spec/re/exe-names.tsv` (our own record).
- **Before any `mcp__rea__*` call, read `out/rea/CONTEXT.md` if it exists** (setup, targets, where knowledge lives, session log, open questions). **Every time you open or close a binary and after each batch of names/comments, update it** (one line in the session log, open questions kept current), and `export_evidence_bundle` to `out/rea/evidence-<topic>.json` when the Evidence is worth keeping. It is temporary and gitignored: it only exists so a new session does not lose the thread.
- Use the best Ghidra practice the tools allow: name functions and globals as you learn them (`annotate_native_function`, `set_addresses_names`), set comments, prefer `analyze_function` / `procedure_pseudo_code` plus `procedure_assembly` to cross-check, and verify any address with `objdump -d -M intel` before writing it into a spec (proof-read rule).

## Limit watch & resume (PC may die)
`scripts/statusline.mjs` (wired in `.claude/settings.json`) records rate limits to `out/session/limits.json` and, when **5h window <= 10% left** or **weekly <= 5% left**, writes `out/session/RESUME-<timestamp>.md` and `out/session/RESUME-LATEST.md`.
Agents must also keep `out/session/STATE.md` current (current phase/task, done, next steps, open questions, commands to resume) after each completed task. On session start, read `out/session/STATE.md` and `RESUME-LATEST.md` if present. If a limit is close, stop spawning new work, finish the current task, update STATE.md.

## Commits (jj)
Commit early and often: after every completed task card, passing build, or meaningful spec/ADR update (a backup of the work), via `jj commit -m ...` (never leave good progress uncommitted; run `ponytail:ponytail-review` first). Keep commits small and single-purpose; never commit anything under `out/` or game data.
Format (Conventional Commits, imperative, subject <= 72 chars, no trailing period):
```
<type>(<scope>): <subject>

<body: what and why, wrap at 72; reference task card / spec IDs / ADRs>

Refs: P1-05, SPEC-AUDIO-003, ADR-0006
```
Types: `feat` `fix` `spec` `re` (RE findings in spec/re) `adr` `build` `chore` `docs` `test` `refactor`. Scopes: `audio` `gfx` `terrain` `models` `levels` `ui` `engine` `platform` `scripts` `swarm` etc.
Examples: `spec(audio): document XM music and WAV sfx loading` · `feat(gfx): load .t24 raw 24-bit images` · `re(exe): map BH2.exe level-loading subsystem`.

## Builds, licenses, tests
- Builds are all local (no CI): `scripts/build.mjs [--win|--msvc|--linux|--web|--web-static|--all-web]`, packaging `scripts/package.mjs`. Builds may bundle assets (`--with-assets`, default; `--no-assets` to skip); the source never does (`scripts/check-no-assets.mjs`, ctest `no_assets`, ADR-0017). Source license MIT (`LICENSE`); every build includes `LICENSE` + `THIRD-PARTY-LICENSES.txt` (`scripts/licenses.mjs`, ADR-0016).
- **Windows releases MUST be the MSVC build** (`node scripts/build.mjs --msvc`: clang-cl + Windows SDK, `out/build-msvc/obh.exe`). The MinGW build (`--win`) is for dev and Wine tests only; never ship or publish it.
- **Linux releases MUST be the portable build** (`node scripts/build.mjs --linux`: zig cc from `mise.toml`, ADR-0025); `out/build/obh` is a nix binary that only runs here.
- Tests: sim/unit in ctest; real-game play tests drive the control channel from Node (`tests/play/`, `node:test`, one game per test, serial, SPEC-DEBUG-076..079); web: `node scripts/test-web.mjs` (Playwright). Dev menu: Ctrl+Shift+D in dev builds. Scripts are Node `.mjs`, built-ins only.

## Other AI agents
Claude format is the source of truth; Codex, Gemini CLI and Antigravity only get pointer files (`AGENTS.md`, `GEMINI.md`, `.agents/skills/`, `.agents/agents/`, `.codex/agents/`). Never copy rules into them; run `ai-agnostic-sync` after editing `CLAUDE.md` or `.claude/`.

## Lessons
When a mistake is caught (by you, a verifier, a test, the maintainer), append an entry to `docs/lessons.md` (what went wrong, how it was caught, prevention) in the same commit as the fix; prefer a mechanical check (test/script) over a written rule. **Before saying a card is done, run ctest AND `flock /tmp/obh-run.lock node --test --test-concurrency=1 tests/play/` and report both**; ctest alone has missed regressions. After a CMake or link change, also build the release configuration once (`BUILD_TYPE=Release OBH_DEV=OFF node scripts/build.mjs`, with `--msvc` for Windows, `--linux` for Linux): dev-only links hid a release break (L105). A counter that stays constant in a trace proves nothing until you check the input that would change it, and the code (L102).

## Layout
`src/` game code · `include/` headers · `cmake/` toolchains/modules · `scripts/` extract/build/tools · `spec/` specs · `adr/` decisions · `docs/` process notes (`lessons.md`) · `out/` ALL temp/extracted/build output (ignored).
