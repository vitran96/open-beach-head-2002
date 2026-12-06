# Agent instructions (pointer)

The source of truth is Claude format. Read `CLAUDE.md` in full and follow it; also follow the matching file in `.claude/` (agents, skills).

- Do not copy rules here: edit `CLAUDE.md` / `.claude/` only.
- Skills: `.agents/skills/<name>/SKILL.md` are thin wrappers that point to `.claude/skills/<name>/SKILL.md`.
- Subagents: generic agents are global (`~/.claude/agents/global-*.md`); the project agent `re-goldfish` lives in `.claude/agents/re-goldfish.md`; `.agents/agents/` holds thin pointers.
- Re-sync after editing the Claude files: run the `ai-agnostic-sync` skill.
