#!/usr/bin/env bash
# hooks/ripwire-codex-legend-seen.sh — the Codex adapter for hooks/ripwire-legend-seen.sh (lane LS1).
# The shared hook keeps the per-session FILE of legend-entry hashes and decides every rewrite; this wrapper only puts
# Codex's payload in front of it and Codex's output shape behind it, as ripwire-codex-nudge.sh does for the nudge.
#   PreToolUse   (Bash)  -> updatedInput with --legend-seen=FILE after the binary word, or nothing
#   PostToolUse  (Bash)  -> records the entry hashes of the stdout Codex received
#   SessionStart (startup|resume|clear|compact) -> forgets the FILE (Codex has no PreCompact; its compact source is it)
# Codex's own state dir keeps its sessions apart from Claude Code's: ${RIPWIRE_LEGEND_STATE:-${RIPWIRE_HOME:-~/.ripwire}/legend-seen-codex}.
# Codex applies updatedInput only when permissionDecision:"allow" accompanies it, so this adapter adds that field only
# when the whole command is one simple ripwire command and the shared hook rewrites it. A command holding shell control
# or expansion characters is left untouched, because allowing a compound command would approve what follows ripwire too.
# It is not an approval bypass: Codex still runs the rewritten call through its normal approval policy after applying
# the input. Any output without updatedInput has any permission field removed. Any surprise -> silence, exit 0.
set -u

dir="$( cd "$( dirname "$0" )" && pwd )"
[ "${RIPWIRE_LEGEND_SEEN:-1}" = 0 ] && exit 0
command -v jq >/dev/null 2>&1 || exit 0
input="$( cat )" || exit 0
export RIPWIRE_LEGEND_STATE="${RIPWIRE_LEGEND_STATE:-${RIPWIRE_HOME:-${HOME:+$HOME/.ripwire}}/legend-seen-codex}"
# Codex may hand the tool result as a string or as an object with an output field; the shared hook reads stdout.
input="$( printf '%s' "$input" | jq -c 'if (.tool_response | type) == "string" then .tool_response = { stdout: .tool_response }
                                        elif (.tool_response | type) == "object" and (.tool_response.stdout | not) and (.tool_response.output | type) == "string"
                                        then .tool_response.stdout = .tool_response.output else . end' 2>/dev/null )" || exit 0
# A PreToolUse allow must cover one simple command only. Reject every character that can separate, redirect or expand
# into another command before asking the shared hook for a rewrite; PostToolUse and SessionStart still run normally.
ev="$( printf '%s' "$input" | jq -r '.hook_event_name // ""' 2>/dev/null )" || exit 0
if [ "$ev" = "PreToolUse" ]; then
    cmd="$( printf '%s' "$input" | jq -r '.tool_input.command // "" | tostring' 2>/dev/null )" || exit 0
    case "$cmd" in
        *';'*|*'&'*|*'|'*|*'<'*|*'>'*|*'$'*|*'`'*|*$'\n'*|*$'\r'*) exit 0 ;;
    esac
fi
out="$( printf '%s' "$input" | "$dir/ripwire-legend-seen.sh" )" || exit 0
[ -n "$out" ] || exit 0
# The shared hook never sets permissionDecision. Add Codex's required envelope only for its updatedInput, and strip any
# stray permission field otherwise so a future shared-hook change cannot widen permissions without a rewrite.
printf '%s\n' "$out" | jq -c --arg ev "$ev" '
    if $ev == "PreToolUse"
       and (.hookSpecificOutput | type) == "object"
       and (.hookSpecificOutput | has("updatedInput"))
       and (.hookSpecificOutput.updatedInput | type) == "object"
    then .hookSpecificOutput.permissionDecision = "allow"
    else del(.hookSpecificOutput.permissionDecision)
    end' 2>/dev/null || exit 0
