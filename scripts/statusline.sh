#!/usr/bin/env bash
# Status line + limit watchdog. Reads Claude Code status JSON on stdin.
# Writes out/session/limits.json; at <=10% left (5h) or <=5% left (weekly) writes a RESUME file.
set -u
root="$(cd "$(dirname "$0")/.." && pwd)"; dir="$root/out/session"; mkdir -p "$dir"
in="$(cat)"
read -r h5 d7 sid < <(printf '%s' "$in" | python3 -c '
import json,sys
try: d=json.load(sys.stdin)
except Exception: d={}
r=d.get("rate_limits") or {}
g=lambda k:(r.get(k) or {}).get("used_percentage")
print(g("five_hour") if g("five_hour") is not None else "-", g("seven_day") if g("seven_day") is not None else "-", d.get("session_id","?"))')
printf '{"ts":"%s","session":"%s","five_hour_used":"%s","weekly_used":"%s"}\n' "$(date -Is)" "$sid" "$h5" "$d7" > "$dir/limits.json"
low=""
[ "$h5" != "-" ] && awk "BEGIN{exit !($h5>=90)}" && low="5h window at ${h5}% used (<=10% left)"
[ "$d7" != "-" ] && awk "BEGIN{exit !($d7>=95)}" && low="${low:+$low; }weekly at ${d7}% used (<=5% left)"
if [ -n "$low" ] && [ ! -f "$dir/.alerted-$(date +%Y%m%d%H)" ]; then
  touch "$dir/.alerted-$(date +%Y%m%d%H)"
  f="$dir/RESUME-$(date +%Y%m%d-%H%M%S).md"
  {
    echo "# RESUME — $(date -Is)"; echo; echo "Trigger: $low"; echo "Session: $sid"; echo
    echo "## How to resume"
    echo "1. Open Claude Code in $root. 2. Read CLAUDE.md, out/session/STATE.md, spec/ROADMAP.md."
    echo "3. Continue the first unchecked task in STATE.md. Limits reset; check out/session/limits.json."; echo
    echo "## VCS state (jj)"; (cd "$root" && jj st 2>&1 | head -30; jj log -n 5 2>&1 | head -20); echo
    echo "## STATE.md"; cat "$dir/STATE.md" 2>/dev/null || echo "(none yet)"
  } > "$f"; cp "$f" "$dir/RESUME-LATEST.md"
fi
echo "5h:${h5}% wk:${d7}%${low:+ ⚠ LIMIT LOW}"
