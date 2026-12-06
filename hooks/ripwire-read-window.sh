#!/usr/bin/env bash
# hooks/ripwire-read-window.sh — Claude Code PreToolUse hook (lane READ-WINDOW-NUDGE, 2026-12-05), registered by default with the
# workflow hook. When the agent is about to read a window of a code file much wider than the function it lands in, it says so
# at the call, in one line:
#   ripwire: lines 100-400 (301 lines) are 9x the function they sit in, fn=parseArgs 210-243; read 210-243 unless you need the rest.
# The read still runs exactly as asked: this hook never blocks, denies, approves or rewrites a tool call, and says nothing when
# the window fits. It costs bytes only when it fires (stage 0: 10.8 % of replayed code reads, about 150 B each).
#
# WHAT IT LOOKS AT (the shapes READ-CENSUS counted; everything else is silent before any subprocess):
#   Read with offset and/or limit              -> lines offset .. offset+limit-1 (limit defaults to 2000, as in Claude Code)
#   Bash  sed -n 'A,Bp' FILE                    -> A..B
#         head -n N FILE / head -N FILE         -> 1..N
#         cat -n FILE | sed -n 'A,Bp'  (or nl)  -> A..B
#   each optionally after `cd DIR &&`. A whole-file Read or cat has no window to judge and is left alone.
# THE DECISION is the binary's, one place: `ripwire ROOT --at=FILE:A-B` (src/readwindow.h) prints the line or nothing. This
# script only parses the call, skips windows under 41 lines (they can never be 40 lines wider than a function) and files
# whose extension is not code, and finds the git root.
#
# TIME BOUND. The answer must arrive before the read: the binary gets RIPWIRE_READ_WINDOW_MS (default 2500) milliseconds. A
# slower run (a cold index) is left to finish in the background, which warms the index for the next read, and this call
# stays silent; one such run per root at a time (a lock directory under $TMPDIR, stale after 2 minutes).
#
# PROMPT-INJECTION POSTURE. The line is built by the binary from the index (function names and line numbers) and the
# window the caller asked for; nothing from the file's text reaches it except a function's indexed name.
#
# OFF SWITCH. RIPWIRE_READ_WINDOW=0 (or off) silences it; unset, on or 1 speaks; any other value, the empty one included, is
# read as off. The installer skips it with --no-hook-read-window or RIPWIRE_NO_READ_WINDOW_HOOK=1. Silent too without jq,
# without ripwire on PATH, outside a git work tree. Writes nothing but its own temp files.
#
# Contract (code.claude.com/docs/en/hooks): PreToolUse JSON on stdin; context = exit 0 plus
#   {"hookSpecificOutput":{"hookEventName":"PreToolUse","additionalContext":"..."}}
# Every path exits 0. Gate: test/readwindowcheck.sh.
set -u

case "${RIPWIRE_READ_WINDOW-on}" in   # `-`, not `:-`: only UNSET defaults to on; a set-but-empty value is off
    on|1) ;;
    *) exit 0 ;;
esac
command -v jq >/dev/null 2>&1 || exit 0
input="$( cat 2>/dev/null )" || exit 0
case "$input" in                                          # fast bail before jq: neither a Read nor a sed/head/nl read
    *'"Read"'*|*sed*|*head*|*nl*) ;;
    *) exit 0 ;;
esac

# One jq pass: tool name, cwd, and the Read fields (empty strings when absent). NUL-separated so any path survives.
{ IFS= read -r -d '' tool; IFS= read -r -d '' cwd; IFS= read -r -d '' rfile; IFS= read -r -d '' roff; IFS= read -r -d '' rlim
  IFS= read -r -d '' cmd; } < <( printf '%s' "$input" | jq -j '
    [ .tool_name, .cwd, (.tool_input.file_path? // ""), (.tool_input.offset? // ""), (.tool_input.limit? // ""),
      (.tool_input.command? // "") ] | map((. // "" | tostring) + "\u0000") | add' 2>/dev/null ) || exit 0
[ -n "${tool:-}" ] || exit 0
dir="${cwd:-$PWD}"

file=""; first=0; last=0
if [ "$tool" = Read ]
then
    [ -n "$roff$rlim" ] || exit 0                       # a whole-file Read: no window to judge
    [[ "${roff:-1}" =~ ^[0-9]+$ && "${rlim:-2000}" =~ ^[0-9]+$ ]] || exit 0
    first=$(( 10#${roff:-1} )); [ "$first" -ge 1 ] || first=1
    last=$(( first + 10#${rlim:-2000} - 1 ))
    file="$rfile"
elif [ "$tool" = Bash ]
then
    c="$cmd"
    q="[\"']?"
    if [[ "$c" =~ ^[[:space:]]*cd[[:space:]]+([^\;\&\|[:space:]]+)[[:space:]]*\&\&[[:space:]]*(.*)$ ]]
    then
        d="${BASH_REMATCH[1]}"; c="${BASH_REMATCH[2]}"
        d="${d#\"}"; d="${d%\"}"; d="${d#\'}"; d="${d%\'}"
        case "$d" in /*) dir="$d" ;; *) dir="$dir/$d" ;; esac
    fi
    if [[ "$c" =~ ^[[:space:]]*sed[[:space:]]+-n[[:space:]]+${q}([0-9]+),([0-9]+)p${q}[[:space:]]+([^\;\&\|[:space:]]+)[[:space:]]*$ ]]
    then
        first="${BASH_REMATCH[1]}"; last="${BASH_REMATCH[2]}"; file="${BASH_REMATCH[3]}"
    elif [[ "$c" =~ ^[[:space:]]*head[[:space:]]+(-n[[:space:]]*)?-?([0-9]+)[[:space:]]+([^\;\&\|[:space:]]+)[[:space:]]*$ ]]
    then
        first=1; last="${BASH_REMATCH[2]}"; file="${BASH_REMATCH[3]}"
    elif [[ "$c" =~ ^[[:space:]]*(cat[[:space:]]+-n|nl[[:space:]]+(-ba[[:space:]]+)?)[[:space:]]*([^\;\&\|[:space:]]+)[[:space:]]*\|[[:space:]]*sed[[:space:]]+-n[[:space:]]+${q}([0-9]+),([0-9]+)p${q}[[:space:]]*$ ]]
    then
        file="${BASH_REMATCH[3]}"; first="${BASH_REMATCH[4]}"; last="${BASH_REMATCH[5]}"
    else
        exit 0
    fi
    file="${file#\"}"; file="${file%\"}"; file="${file#\'}"; file="${file%\'}"
    first=$(( 10#$first )); last=$(( 10#$last ))
else
    exit 0
fi
[ -n "$file" ] && [ "$first" -ge 1 ] && [ "$last" -ge "$first" ] || exit 0
[ $(( last - first + 1 )) -ge 41 ] || exit 0              # under 41 lines a window can never be 40 lines wider than a function

case "${file##*.}" in
    c|cc|cpp|cxx|c++|h|hh|hpp|hxx|h++|ipp|inl|cu|cuh|m|mm|py|pyi|js|jsx|mjs|cjs|ts|tsx|mts|cts|rs|go|java|kt|kts|scala|swift|\
    rb|cs|php|lua|sh|bash|zsh|zig|dart|ex|exs|erl|hs|ml|mli|clj|groovy|gd|sol|vue|svelte|r|R|jl|nim|v|sv|vhd|vhdl|proto) ;;
    *) exit 0 ;;
esac
case "$file" in /*) ;; *) file="$dir/$file" ;; esac
[ -f "$file" ] || exit 0
command -v ripwire >/dev/null 2>&1 || exit 0
fdir="$( cd "$( dirname "$file" )" 2>/dev/null && pwd -P )" || exit 0
root="$( git -C "$fdir" rev-parse --show-toplevel 2>/dev/null )" || exit 0
[ -n "$root" ] || exit 0
root="$( cd "$root" 2>/dev/null && pwd -P )" || exit 0
rel="$fdir/${file##*/}"; rel="${rel#"$root"/}"
[ "$rel" != "$fdir/${file##*/}" ] || exit 0              # the file is not under its own git root (a symlink out): silent

tmpd="${TMPDIR:-/tmp}"; tmpd="${tmpd%/}"
key="$( printf '%s' "$root" | cksum | tr -c '0-9\n' '_' )"; key="${key%%_*}"
lock="$tmpd/ripwire-read-window.busy.$key"
find "$lock" -maxdepth 0 -mmin +2 -exec rmdir {} \; 2>/dev/null
mkdir "$lock" 2>/dev/null || exit 0                       # another read's answer for this root is still being computed
out="$tmpd/ripwire-read-window.$$.$key"
{ ripwire "$root" --at="$rel:$first-$last" > "$out.part" 2>/dev/null; mv -f "$out.part" "$out" 2>/dev/null; rmdir "$lock" 2>/dev/null
  sleep 5; rm -f "$out" 2>/dev/null; } < /dev/null > /dev/null 2>&1 &
budget="${RIPWIRE_READ_WINDOW_MS:-2500}"; [[ "$budget" =~ ^[0-9]+$ ]] || budget=2500
waited=0
while [ ! -f "$out" ] && [ "$waited" -lt "$budget" ]
do
    sleep 0.05; waited=$(( waited + 50 ))
done
[ -f "$out" ] || exit 0                                   # too slow this time: the run finishes in the background, silent here
text="$( head -n 1 "$out" 2>/dev/null )"
rm -f "$out" 2>/dev/null
case "$text" in "ripwire: lines "*) ;; *) exit 0 ;; esac
jq -cn --arg m "$text" '{hookSpecificOutput:{hookEventName:"PreToolUse",additionalContext:$m}}' 2>/dev/null
exit 0
