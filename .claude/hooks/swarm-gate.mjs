#!/usr/bin/env node
// Claude Code hook (project-only): route all subagent work through the swarm.
import { readFileSync } from 'node:fs';

const GENERIC = new Set(['general-purpose', 'Plan', 'claude']);
const ALLOWED = new Set(['re-goldfish', 'Explore', 'web-fetch', 'claude-code-guide', 'statusline-setup']);
const ALLOWED_LIST = 'global-* (e.g. global-planner, global-elephant, global-goldfish), re-goldfish, Explore, web-fetch, claude-code-guide, statusline-setup';

let payload;
try {
  payload = JSON.parse(readFileSync(0, 'utf8'));
} catch {
  process.exit(0); // fail open on bad or empty stdin
}

const event = payload?.hook_event_name;
if (event === 'PreToolUse' && payload?.tool_name === 'Agent') {
  const t = payload.tool_input?.subagent_type;
  const allowed = typeof t === 'string' && t !== '' && !GENERIC.has(t)
    && (/(^|:)global-/.test(t) || ALLOWED.has(t));
  if (!allowed) {
    process.stderr.write(`swarm-gate: subagent_type ${JSON.stringify(t ?? null)} is not allowed here. Route work through the swarm. Allowed: ${ALLOWED_LIST}.\n`);
    process.exit(2);
  }
} else if (event === 'UserPromptSubmit' && /\bplan\b/i.test(payload?.prompt ?? '')) {
  process.stdout.write(JSON.stringify({
    hookSpecificOutput: {
      hookEventName: 'UserPromptSubmit',
      additionalContext: 'Reminder: ALL planning goes through the global-planner subagent. When it returns, ask the user with AskUserQuestion: (1) split the plan to global-elephant/global-goldfish and apply, (2) save to out/session/PLAN-<topic>-<n>.md for later, (3) continue planning.',
    },
  }));
}
process.exit(0);
