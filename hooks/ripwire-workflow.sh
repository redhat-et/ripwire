#!/usr/bin/env bash
# hooks/ripwire-workflow.sh — Claude Code SessionStart hook, registered by default (lane WORKFLOW-DEFAULT, 2026-12-02). Gives the agent the ripwire workflow text at the start of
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
# blurb. This text is one fixed file for every session, measured as its own delivery, and installs without the meter: a Claude
# skills install and --hook register it by default (--no-hook-workflow skips it); --hook-workflow registers it alone.
#
# PROMPT-INJECTION POSTURE. The injected text is that file, read as is (or its lines the CLAUDE.md block does not repeat, below). Nothing from the payload reaches it: the cwd is only
# handed to `git -C` to ask whether it is a work tree.
#
# OFF SWITCH. RIPWIRE_WORKFLOW_HOOK=0 (or off) silences it; unset, on or 1 speaks; any other value, the empty one included, is
# read as off. Silent too
# outside a git work tree, inside .git, and with no ripwire on PATH (the text tells the agent to run it). Writes no file.
#
# Contract (code.claude.com/docs/en/hooks): SessionStart JSON on stdin; context = exit 0 plus
#   {"hookSpecificOutput":{"hookEventName":"SessionStart","additionalContext":"..."}}
# Every path exits 0. Install: skills/install.sh (default) or --hook-workflow alone. Gate: test/workflowhookcheck.sh.
set -u

case "${RIPWIRE_WORKFLOW_HOOK-on}" in   # `-`, not `:-`: only UNSET defaults to on; a set-but-empty value is off
    on|1) ;;
    *) exit 0 ;;
esac
input="$( cat 2>/dev/null )" || exit 0

# json_unescape BODY — the bytes of a JSON string's BODY (the quotes already stripped). Decodes every escape a JSON
# encoder produces for a filesystem path: \" \\ \/ \b \f \n \r \t, and \u00XX below 0x80. Prints NOTHING when it meets
# any other \uXXXX: a path we cannot decode faithfully is never half-decoded and then tested against the filesystem —
# the caller's `[ -n "$dir" ] || dir="$PWD"` fallback takes over instead. A body with no backslash is returned as it is.
json_unescape()
{
    _s="$1"
    case "$_s" in *\\*) ;; *) printf '%s' "$_s"; return 0 ;; esac
    _o=""
    while [ -n "$_s" ]
    do
        case "$_s" in
            \\*)
                _e="${_s:1:1}"; _s="${_s:2}"
                case "$_e" in
                    '"') _o="$_o\"" ;;
                    '\') _o="$_o\\" ;;
                    '/') _o="$_o/" ;;
                    b) _o="$_o"$'\b' ;;
                    f) _o="$_o"$'\f' ;;
                    n) _o="$_o"$'\n' ;;
                    r) _o="$_o"$'\r' ;;
                    t) _o="$_o"$'\t' ;;
                    u) case "${_s:0:4}" in
                           000[1-9A-Fa-f]|00[1-7][0-9A-Fa-f]) printf -v _c '\x'"${_s:2:2}"; _o="$_o$_c"; _s="${_s:4}" ;;
                           *) return 0 ;;
                       esac ;;
                    *) return 0 ;;
                esac ;;
            *) _o="$_o${_s:0:1}"; _s="${_s:1}" ;;
        esac
    done
    printf '%s' "$_o"
}

# field NAME — a top-level string field of the payload: jq when present, else the flat grep the nudge falls back to.
# The no-jq token match allows an escaped quote and an escaped backslash INSIDE the string — ([^"\\]|\\.)* rather than
# [^"]* — because a value is cut at its first \" otherwise, and a cwd holding a quote then reaches `git -C` truncated and
# still escaped: the repository is eligible, the hook says nothing, and nothing discloses why. json_unescape finishes the job.
field()
{
    if command -v jq >/dev/null 2>&1
    then
        printf '%s' "$input" | jq -r --arg k "$1" '.[$k] // empty' 2>/dev/null
        return 0
    fi
    _tok="$( printf '%s' "$input" | tr '\n' ' ' \
        | grep -Eo "\"$1\"[[:space:]]*:[[:space:]]*\"([^\"\\\\]|\\\\.)*\"" | head -n1 )"
    [ -n "$_tok" ] || return 0
    _tok="${_tok#*:}"; _tok="${_tok#*\"}"; _tok="${_tok%\"}"
    json_unescape "$_tok"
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

# NO SECOND COPY (lane WORKFLOW-TEXT-DIET, 2026-12-06). A Claude install also puts the `ripwire wrap claude` block in CLAUDE.md, and
# 8 of this text's lines repeat a block line (the same verb for the same question, the ranged Read, "stop there", subagents).
# L4-BASE-071 (48 sessions) measured both copies in every session and no effect of the second: the 0.7.0 arm, with
# the block alone, ran the same verbs at the same rates. So when a memory file Claude Code loads holds this version's block word
# for word (claudeMdHoldsBlurb, the check the --session-start primer makes), those lines are left out; the rest (the PATH claim,
# the run-first rule, `ripwire .`, the feature line, --grep, --dead-code, zsh quoting, the done step) is still sent. The done step
# stays on purpose: with it left out too, the WORKFLOW-TEXT-DIET L4 slice saw multi-file sessions run --quality-delta in 4-5 of
# 12, against 11 of 12 with both copies (owner 12-06: send it). Any doubt keeps the full
# text: no ripwire wrap output, no shared check file, a settings key that may stop CLAUDE.md loading, an edited block.
# test/workflowhookcheck.sh (D) pins that every prefix below starts exactly one line of the text, and both deliveries.
kRepeatsBlock=( "- how does X work" "- where is X defined" "- who calls X" "- what breaks if I change X"
                "- after changing a function's signature" "If the answer already holds" "Read only the lines you need"
                "Subagents: start each prompt" )
# The block is cut out of `ripwire wrap claude` with parameter expansion, not sed: a SessionStart hook has a 5 s budget, and on a
# loaded machine each process it starts costs a few hundred ms (L4 slice smoke, 12-06: the hook timed out at load average 15).
blurb=""
wrapped="$( ripwire wrap claude 2>/dev/null )"
if [[ "$wrapped" == *$'\n# --- paste into '*$'\n# --- end paste ---'* ]]
then
    blurb="${wrapped#*$'\n# --- paste into '}"
    blurb="${blurb#*$'\n'}"
    blurb="${blurb%%$'\n# --- end paste ---'*}"
    while [[ "$blurb" == *$'\n' ]]
    do
        blurb="${blurb%$'\n'}"
    done
fi
if [ -n "$blurb" ] &&. "$here/ripwire-claudemd.sh" 2>/dev/null && claudeMdHoldsBlurb "$dir" "$blurb"
then
    kept=""
    while IFS= read -r line
    do
        for p in "${kRepeatsBlock[@]}"
        do
            [[ "$line" == "$p"* ]] && continue 2
        done
        kept+="${kept:+$'\n'}$line"
    done <<<"$text"
    text="$kept"
fi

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
