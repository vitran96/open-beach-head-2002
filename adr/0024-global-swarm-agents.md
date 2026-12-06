# 0024. Global swarm agents
- Status: accepted
- Date: 2026-12-06
## Context
The swarm agents (planner, elephant, goldfish) were copy-pasted into each project, and the swarm gate was global. Generic agents belong to the user, not to one repo: copies drift apart, and the gate should not force a shape onto every project.
## Decision
Generic agents (planner, elephant, goldfish, verifier, proofreader, spec-maintainer, spec-verifier) live globally at `~/.claude/agents/global-*.md`. The `global-` prefix avoids name collisions (Claude resolves project > user > plugin) and is never used for project agents. The swarm gate is per project: `.claude/hooks/swarm-gate.mjs`, registered in `.claude/settings.json`. The global gate copy is removed; only the template ships with the spec-driven-swarm-init skill. A project keeps only genuinely project-specific agents (for example `re-goldfish`). Packaging as a plugin is deferred until the global setup works. Antigravity mirrors the agents under `~/.gemini/config/agents/`. An Antigravity gate equivalent (PreToolUse matcher `invoke_subagent`, argument shape UNVERIFIED) is future work.
## Consequences
One copy to maintain. Projects depend on the global agents existing, and agents load at session start, so restart Claude Code after changes. The gate regex must allow `global-*` and `re-goldfish`. This supersedes the agent-location part of ADR-0003.
