#!/usr/bin/env bash
# hooks/ripwire-workflow.sh — OPT-IN Claude Code SessionStart hook. Gives the agent the ripwire workflow text at the start of
# each new, cleared or compacted session: which command answers which kind of question, run before opening any file.
# The text is hooks/ripwire-workflow.md, the same bytes as the block README.md asks people to give their agent by hand;
# test/workflowhookcheck.sh (A) keeps the two byte-identical and (B) checks this hook delivers exactly that file.
#
# WHY (L4 waves 2a-2c, 2026-11-29/30, docs/EVALS.md "Session-start workflow text"). Delivered this way, the text raised the share
# of sessions whose first ripwire command fit the question, with success not lower. Its effect on session tokens was NOT
# resolved (inside the noise bound), so nothing here or in the README claims a token saving.
#
# WHY A HOOK OF ITS OWN, NOT THE --hook PRIMER (hooks/ripwire-nudge.sh --session-start). That primer injects the per-agent
# use-when blurb `ripwire wrap` prints, follows the meter's randomized arm and skips itself when CLAUDE.md already holds the
# blurb. This text is one fixed file for every session, measured as its own delivery, and installs without the meter:
# skills/install.sh --hook-workflow, never part of a plain install or of --hook.
#
# PROMPT-INJECTION POSTURE. The injected text is that file, read as is. Nothing from the payload reaches it: the cwd is only
# handed to `git -C` to ask whether it is a work tree.
#
# OFF SWITCH. RIPWIRE_WORKFLOW_HOOK=0 (or off) silences it; unset, on or 1 speaks; any other value is read as off. Silent too
# outside a git work tree, inside .git, and with no ripwire on PATH (the text tells the agent to run it). Writes no file.
#
# Contract (code.claude.com/docs/en/hooks): SessionStart JSON on stdin; context = exit 0 plus
#   {"hookSpecificOutput":{"hookEventName":"SessionStart","additionalContext":"..."}}
# Every path exits 0. Install: skills/install.sh --hook-workflow. Gate: test/workflowhookcheck.sh.
set -u

case "${RIPWIRE_WORKFLOW_HOOK:-on}" in
    on|1) ;;
    *) exit 0 ;;
esac
input="$( cat 2>/dev/null )" || exit 0

# field NAME — a top-level string field of the payload: jq when present, else the flat grep the nudge falls back to.
field()
{
    if command -v jq >/dev/null 2>&1
    then
        printf '%s' "$input" | jq -r --arg k "$1" '.[$k] // empty' 2>/dev/null
    else
        printf '%s' "$input" | tr '\n' ' ' | grep -o "\"$1\"[[:space:]]*:[[:space:]]*\"[^\"]*\"" | head -n1 \
            | sed -E 's/^[^:]*:[[:space:]]*"//; s/"$//'
    fi
}

[ "$( field hook_event_name )" = SessionStart ] || exit 0
command -v ripwire >/dev/null 2>&1 || exit 0
dir="$( field cwd )"
[ -n "$dir" ] || dir="$PWD"
# `true`, not only exit 0: a bare repository or a cwd inside .git prints `false` with status 0.
[ "$( git -C "$dir" rev-parse --is-inside-work-tree 2>/dev/null )" = true ] || exit 0

here="$( cd "$( dirname "${BASH_SOURCE[0]}" )" 2>/dev/null && pwd )" || exit 0
[ -f "$here/ripwire-workflow.md" ] || exit 0
text="$( < "$here/ripwire-workflow.md" )"   # the trailing newline is dropped, as in the measured delivery
[ -n "$text" ] || exit 0

if command -v jq >/dev/null 2>&1
then
    jq -cn --arg m "$text" '{hookSpecificOutput:{hookEventName:"SessionStart",additionalContext:$m}}'
else
    # The text holds no control byte but newline (workflowhookcheck (A)), so these three escapes are the whole JSON quoting.
    esc="${text//\\/\\\\}"
    esc="${esc//\"/\\\"}"
    esc="${esc//$'\n'/\\n}"
    printf '{"hookSpecificOutput":{"hookEventName":"SessionStart","additionalContext":"%s"}}\n' "$esc"
fi
exit 0
