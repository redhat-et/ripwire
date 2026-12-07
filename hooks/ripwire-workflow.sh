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
# EXEC BUDGET (WORKFLOW-HOOK-TIMEOUT, 2026-12-07). Claude Code gives this hook 5 s, and it runs beside the two other SessionStart
# hooks. On a machine whose endpoint agent checks every exec, each external command costs 0.1-0.6 s under load, and in the
# 0.7.2 L4 study the hook timed out in 8 of 48 sessions (no workflow text at all). It started eleven: env, bash, cat, jq for
# each field, /usr/bin/git (the xcrun shim, which execs git again), dirname, ripwire, wc and jq again for the answer. Now it
# starts env, bash, ONE jq for both fields, the developer git directly, ripwire (beside jq and git, not after them) and wc:
# what bash can do (reading stdin, the hook's own directory, the JSON answer) it does. The text it sends is byte-identical;
# test/workflowhookcheck.sh (X) counts the commands.
input=""
IFS= read -r -d '' input 2>/dev/null   # no cat child; status 1 at end of input is expected
command -v ripwire >/dev/null 2>&1 || exit 0
# `ripwire wrap claude` (its CLAUDE.md block, for the NO SECOND COPY check below) starts NOW, beside the jq and git children,
# and is read at that check: the hook waits for the slowest of them, not for their sum. It reads nothing and writes no
# file; when the hook leaves early (another event, not a work tree) its output is dropped unread.
exec 3< <( ripwire wrap claude 2>/dev/null </dev/null )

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

# The two top-level string fields the hook reads, hook_event_name and cwd: ONE jq child for both when jq is present (each
# `$( … )` drops trailing newlines, as the per-field `jq -r` calls did), else bash's own regex match, the flat scan the
# nudge falls back to (newlines read as spaces, the first match taken). The no-jq token match allows an escaped quote and an
# escaped backslash INSIDE the string — ([^"\\]|\\.)* rather than [^"]* — because a value is cut at its first \" otherwise,
# and a cwd holding a quote then reaches `git -C` truncated and still escaped: the repository is eligible, the hook says
# nothing, and nothing discloses why. json_unescape finishes the job.
event=""; dir=""
if command -v jq >/dev/null 2>&1
then
    fields="$( printf '%s' "$input" | jq -r '"event=\( .hook_event_name // "" | tostring | @sh )\ndir=\( .cwd // "" | tostring | @sh )"' 2>/dev/null )"
    eval "$fields" 2>/dev/null || exit 0
    nl=$'\n'
    while [ "${event%"$nl"}" != "$event" ]; do event="${event%"$nl"}"; done
    while [ "${dir%"$nl"}" != "$dir" ]; do dir="${dir%"$nl"}"; done
else
    flat="${input//$'\n'/ }"
    re='"hook_event_name"[[:space:]]*:[[:space:]]*"(([^"\\]|\\.)*)"'
    [[ "$flat" =~ $re ]] && event="$( json_unescape "${BASH_REMATCH[1]}" )"
    re='"cwd"[[:space:]]*:[[:space:]]*"(([^"\\]|\\.)*)"'
    [[ "$flat" =~ $re ]] && dir="$( json_unescape "${BASH_REMATCH[1]}" )"
fi

[ "$event" = SessionStart ] || exit 0
[ -n "$dir" ] || dir="$PWD"
# THE GIT PROGRAM. On macOS /usr/bin/git is not git but Apple's xcrun shim, which looks up the active developer directory and
# execs <developer dir>/usr/bin/git: two execs and a lookup, 0.3-0.7 s on the L4 machine. When the git a shell would run IS
# /usr/bin/git, the hook runs that developer directory's git itself, found in xcrun's order with file tests only: DEVELOPER_DIR
# when set, else the /var/db/xcode_select_link symlink `xcode-select -s` writes (os::developer_git in src/infra/os.h, the
# same lookup). Any other PATH, no executable git there, and every other platform keep plain `git`, as before.
gitprog=git
case "${OSTYPE:-}" in
    darwin*)
        rest="${PATH-}:"   # bash's lookup order; an empty entry is the current directory
        first=""
        while [ -n "$rest" ]
        do
            d="${rest%%:*}"; rest="${rest#*:}"
            [ -n "$d" ] || d=.
            if [ -f "$d/git" ] && [ -x "$d/git" ]; then first="$d/git"; break; fi
        done
        if [ "$first" = /usr/bin/git ]
        then
            dev="${DEVELOPER_DIR:-/var/db/xcode_select_link}"
            case "$dev" in
                /*) [ -f "$dev/usr/bin/git" ] && [ -x "$dev/usr/bin/git" ] && gitprog="$dev/usr/bin/git" ;;
            esac
        fi ;;
esac
# `true`, not only exit 0: a bare repository or a cwd inside .git prints `false` with status 0.
[ "$( "$gitprog" -C "$dir" rev-parse --is-inside-work-tree 2>/dev/null )" = true ] || exit 0

# The hook's own directory, from its path with no dirname child (the path Claude Code runs is absolute).
here="${BASH_SOURCE[0]}"
case "$here" in
    */*) here="${here%/*}"; [ -n "$here" ] || here=/ ;;
    *)   here=. ;;
esac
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
wrapped=""
IFS= read -r -d '' wrapped <&3   # all of it (status 1 at its end); the markers below are matched as before
exec 3<&-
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

# The JSON answer is written by bash, not jq: the text holds no control byte but newline (workflowhookcheck (A)), so these
# three escapes are the whole JSON quoting, and the bytes are the ones `jq -c` printed (the (B) arms compare both).
esc="${text//\\/\\\\}"
esc="${esc//\"/\\\"}"
esc="${esc//$'\n'/\\n}"
printf '{"hookSpecificOutput":{"hookEventName":"SessionStart","additionalContext":"%s"}}\n' "$esc"
exit 0
