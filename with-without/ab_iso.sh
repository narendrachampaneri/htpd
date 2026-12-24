#!/bin/bash
# ab_iso.sh <prompt> <run> <document file or -> <plugin yes|no> <model>
# One fresh, separate Claude session. It has its own empty /tmp and cannot see /home/user (the repository with the answers) or my notes.
B=/root/abtest; L=/tmp/claude-0/s/757132536798/scratchpad/ab; p=$1; r=$2; doc=$3; plug=$4; model=${5:-claude-opus-5-6}
d=$B/run/$r; rm -rf "$d"; mkdir -p "$d"; [ "$doc" != - ] && cp "$B/doc/$doc" "$d/"
args=(--model "$model" --effort medium --setting-sources project --output-format stream-json --verbose)
if [ "$doc" = - ]; then args+=(--tools ""); else
  args+=(--disallowedTools "WebSearch WebFetch Task Agent Workflow SendMessage ListAgents")
  if [ "$plug" = yes ]; then args+=(--plugin-dir $B/plugin --allowedTools "Bash Read Write Edit ToolSearch Skill mcp__plugin_htpd_htpd"); else args+=(--allowedTools "Bash Read Write Edit ToolSearch"); fi
fi
exec 3< "$L/prompt/$p.txt" 4> "$L/log/$r.jsonl" 5> "$L/log/$r.err"
export -n CLAUDE_CODE_SESSION_ID; unset CLAUDE_CODE_SESSION_ID
unshare -m bash -c 'mount -t tmpfs tmpfs /tmp && mount -t tmpfs tmpfs /home/user && cd "$1" && shift && exec timeout 300 claude -p "$@"' _ "$d" "${args[@]}" <&3 >&4 2>&5
echo "$r exit $? $(date -u +%T)"
