import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const HOOK = join(dirname(fileURLToPath(import.meta.url)), 'swarm-gate.mjs');

function run(payload, stdin = JSON.stringify(payload)) {
  return spawnSync(process.execPath, [HOOK], { input: stdin, encoding: 'utf8' });
}

const agent = (subagent_type) => ({
  hook_event_name: 'PreToolUse',
  tool_name: 'Agent',
  tool_input: { subagent_type, prompt: 'x' },
});
const prompt = (text) => run({ hook_event_name: 'UserPromptSubmit', prompt: text });

test('global-* and re-goldfish subagent types are allowed', () => {
  for (const t of ['global-planner', 'p:global-goldfish', 're-goldfish']) {
    assert.equal(run(agent(t)).status, 0, t);
  }
});

test('utility subagent types are allowed', () => {
  for (const t of ['Explore', 'web-fetch', 'claude-code-guide', 'statusline-setup']) {
    assert.equal(run(agent(t)).status, 0, t);
  }
});

test('generic and missing subagent types are blocked', () => {
  for (const t of ['general-purpose', 'Plan', 'claude', undefined, '']) {
    assert.equal(run(agent(t)).status, 2, String(t));
  }
});

test('old unprefixed swarm names are blocked', () => {
  assert.equal(run(agent('planner')).status, 2);
  assert.equal(run(agent('goldfish')).status, 2);
});

test('blocked call explains the swarm on stderr', () => {
  assert.match(run(agent('general-purpose')).stderr, /swarm-gate: .*global-planner/);
});

test('non-Agent tools are allowed', () => {
  const bash = { hook_event_name: 'PreToolUse', tool_name: 'Bash', tool_input: { command: 'ls' } };
  assert.equal(run(bash).status, 0);
});

test('prompt mentioning plan gets the reminder as additionalContext', () => {
  const r = prompt('make a plan for X');
  assert.equal(r.status, 0);
  const out = JSON.parse(r.stdout);
  assert.equal(out.hookSpecificOutput.hookEventName, 'UserPromptSubmit');
  assert.match(out.hookSpecificOutput.additionalContext, /global-planner/);
});

test('prompt without plan gets no output', () => {
  const r = prompt('explain this');
  assert.equal(r.status, 0);
  assert.equal(r.stdout, '');
});

test('garbage and empty stdin fail open', () => {
  assert.equal(run(null, 'not json {').status, 0);
  assert.equal(run(null, '').status, 0);
});
