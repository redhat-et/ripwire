#!/usr/bin/env bash
# readnudgecheck.sh — §READRANGE of hooks/ripwire-nudge.sh (lane READ-RANGE-HOOK, 2026-12-01): on the FIRST whole-file Read
# (no offset, no limit) of a file that an earlier ripwire answer in the same session ranged on its act line
# (<act read="P:L-E,…"/>), the PreToolUse hook says which lines, as one additionalContext; everything else stays silent.
# Recorded hook JSON + synthetic transcripts (the hook's only source of ranges is transcript_path).
#
#   (N1) NUDGE: a whole-file Read after a ranged --for answer gets one additionalContext naming offset=L-3 limit=E-L+7 for that
#        file's act range, nothing else in hookSpecificOutput (no permissionDecision, no updatedInput), rc 0
#   (N2) SIZE: the nudge text is <= 40 tokens (4 B/token) — it rides the session's context
#   (N3) MCP: an act range from a ripwire MCP `for` result (content as a text-block array) nudges the same way
#   (S1) a RANGED Read (offset or limit) is silent        (S2) an UNRELATED file is silent
#   (S3) a file Read earlier in the session is silent     (S4) a file EDITED earlier is silent
#   (S5) the same file a second time in one session is silent (marker)
#   (S6) a --grep answer (literal hits, no act line) is silent: never a function-span hint after a literal hit
#   (S7) RIPWIRE_READ_NUDGE=0 is silent
#   (F1) a missing transcript, (F2) no jq on PATH, (F3) malformed JSON input: no stdout, rc 0
# Red on the hook before this section (origin/main bac0afa49): (N1) and (N3) get no output.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
HOOK="${1:-$ROOT/hooks/ripwire-nudge.sh}"
[ "${HOOK#/}" = "$HOOK" ] && HOOK="$ROOT/$HOOK"
[ -f "$HOOK" ] || { echo "readnudgecheck: no hook at $HOOK"; exit 2; }
command -v jq >/dev/null 2>&1 || { echo "readnudgecheck: jq required"; exit 2; }
echo "readnudgecheck: HOOK=$HOOK"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export RIPWIRE_HOME="$TMP/home"; mkdir -p "$RIPWIRE_HOME"
export RIPWIRE_METER_LOG="$RIPWIRE_HOME/substitution.jsonl" RIPWIRE_METER_FIXTURE=1
unset RIPWIRE_READ_NUDGE RIPWIRE_FIRST_EDIT
REPO="$TMP/repo"; mkdir -p "$REPO/src"; git -C "$REPO" init -q
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

# ── transcripts: one JSONL line per message, the shape Claude Code writes
tu(){ jq -cn --arg id "$1" --arg n "$2" --argjson in "$3" '{type:"assistant",message:{role:"assistant",content:[{type:"tool_use",id:$id,name:$n,input:$in}]}}'; }
tres(){ jq -cn --arg id "$1" --argjson c "$2" '{type:"user",message:{role:"user",content:[{type:"tool_result",tool_use_id:$id,content:$c}]}}'; }
FOR_ANSWER='<ctx task="how does the cache evict" root="." schema="ripwire.for/v1"><sigs><![CDATA[src/cache.cpp:120-160 evictCacheEntry]]></sigs><act read="src/cache.cpp:120-160,src/other.py:5-9"/></ctx>'
GREP_ANSWER='<ctx schema="ripwire.grep/v1"><hit p="src/lit.cpp" l="40">evict</hit></ctx>'
{ tu A1 Bash '{"command":"ripwire . --for=\"how does the cache evict\""}'; tres A1 "$( jq -cn --arg t "$FOR_ANSWER" '$t' )"
  tu A2 Bash '{"command":"ripwire . --grep=evict"}'; tres A2 "$( jq -cn --arg t "$GREP_ANSWER" '$t' )"
  tu A3 Read "$( jq -cn --arg f "$REPO/src/seen.cpp" '{file_path:$f}' )"
  tu A4 Edit "$( jq -cn --arg f "$REPO/src/edited.cpp" '{file_path:$f,old_string:"a",new_string:"b"}' )"
  tu A5 mcp__ripwire__for '{"task":"x"}'; tres A5 "$( jq -cn --arg t '<ctx><act read="src/mcp.go:30-40"/></ctx>' '[{type:"text",text:$t}]' )"
} >"$TMP/t1.jsonl"
# seen.cpp and edited.cpp are ranged too, so (S3)/(S4) are silent BECAUSE of the earlier Read / Edit, not for want of a range
sed -i.bak 's#src/cache.cpp:120-160,src/other.py:5-9#src/cache.cpp:120-160,src/other.py:5-9,src/seen.cpp:10-20,src/edited.cpp:10-20#' "$TMP/t1.jsonl"

payload(){   # payload SESSION FILE TOOL_INPUT_EXTRA TRANSCRIPT
    jq -cn --arg s "$1" --arg f "$2" --argjson x "$3" --arg t "$4" --arg cwd "$REPO" \
        '{session_id:$s,hook_event_name:"PreToolUse",cwd:$cwd,transcript_path:$t,tool_name:"Read",tool_use_id:"R-now",tool_input:({file_path:$f}+$x)}'
}
run(){ printf '%s' "$1" | ( cd "$REPO" && if [ -n "${2:-}" ]; then PATH="$2"; fi; TMPDIR="$TMP" "$BASH" "$HOOK" ); }

out="$( run "$( payload s1 "$REPO/src/cache.cpp" '{}' "$TMP/t1.jsonl" )" )"; rc=$?
ctx="$( printf '%s' "$out" | jq -r '.hookSpecificOutput.additionalContext // empty' 2>/dev/null )"
keys="$( printf '%s' "$out" | jq -c '[.hookSpecificOutput|keys[]] , (keys)' 2>/dev/null | tr -d '\n' )"
if [ "$rc" = 0 ] && printf '%s' "$ctx" | grep -q 'offset=117 limit=47 (lines 120-160)' && [ "$keys" = '["additionalContext","hookEventName"]["hookSpecificOutput"]' ]
then ok "(N1) whole-file Read of a ranged file: '$ctx'"; else no "(N1) whole-file Read of a ranged file: rc=$rc out='$out'"; fi
n="$( printf '%s' "$ctx" | wc -c | tr -d ' ' )"
if [ -n "$ctx" ] && [ "$n" -le 160 ]; then ok "(N2) nudge is $n B (<= 40 tokens at 4 B/token)"; else no "(N2) nudge is $n B (want 1..160)"; fi
out="$( run "$( payload s1 "$REPO/src/mcp.go" '{}' "$TMP/t1.jsonl" )" )"
if printf '%s' "$out" | jq -r '.hookSpecificOutput.additionalContext // empty' 2>/dev/null | grep -q 'offset=27 limit=17 (lines 30-40)'
then ok "(N3) a ripwire MCP result's act range nudges"; else no "(N3) MCP act range: '$out'"; fi

# (N4) the 2 LATEST distinct ranges: three answers range multi.cpp 30-40, 900-910, 120-160 (offsets sort 117 < 27 < 897 as text),
# then 900-910 again; the nudge names 120-160 and 900-910 in answer order, never the oldest 30-40
{ for r in 30-40 900-910 120-160 900-910; do
    tu "M$r" Bash '{"command":"ripwire . --for=multi"}'; tres "M$r" "$( jq -cn --arg t "<ctx><act read=\"src/multi.cpp:$r\"/></ctx>" '$t' )"
  done; } >"$TMP/t3.jsonl"
ctx="$( run "$( payload s9 "$REPO/src/multi.cpp" '{}' "$TMP/t3.jsonl" )" | jq -r '.hookSpecificOutput.additionalContext // empty' 2>/dev/null )"
if printf '%s' "$ctx" | grep -qF 'Read offset=117 limit=47 (lines 120-160) or offset=897 limit=17 (lines 900-910), not' && ! printf '%s' "$ctx" | grep -q 'lines 30-40'
then ok "(N4) the 2 latest distinct ranges, in answer order: '$ctx'"; else no "(N4) latest ranges: got '$ctx'"; fi

silent(){   # silent LABEL OUTPUT
    if [ -z "$2" ]; then ok "$1"; else no "$1: got '$2'"; fi
}
silent "(S1) ranged Read (offset/limit) is silent" "$( run "$( payload s2 "$REPO/src/cache.cpp" '{"offset":100,"limit":80}' "$TMP/t1.jsonl" )" )"
silent "(S1) limit alone is silent" "$( run "$( payload s2 "$REPO/src/cache.cpp" '{"limit":2000}' "$TMP/t1.jsonl" )" )"
silent "(S2) an unrelated file is silent" "$( run "$( payload s3 "$REPO/src/unrelated.cpp" '{}' "$TMP/t1.jsonl" )" )"
silent "(S3) a file Read earlier in the session is silent" "$( run "$( payload s4 "$REPO/src/seen.cpp" '{}' "$TMP/t1.jsonl" )" )"
silent "(S4) a file edited earlier is silent" "$( run "$( payload s4 "$REPO/src/edited.cpp" '{}' "$TMP/t1.jsonl" )" )"
grep -v '"id":"A3"' "$TMP/t1.jsonl" | grep -v '"id":"A4"' >"$TMP/t2.jsonl"   # premise: without the earlier Read/Edit both nudge
if [ -n "$( run "$( payload s4b "$REPO/src/seen.cpp" '{}' "$TMP/t2.jsonl" )" )" ] && [ -n "$( run "$( payload s4b "$REPO/src/edited.cpp" '{}' "$TMP/t2.jsonl" )" )" ]
then ok "(S3/S4) premise: without the earlier Read / Edit rows both files nudge"; else no "(S3/S4) premise: seen.cpp / edited.cpp do not nudge without the earlier rows"; fi
silent "(S5) the same file again in session s1 is silent" "$( run "$( payload s1 "$REPO/src/cache.cpp" '{}' "$TMP/t1.jsonl" )" )"
silent "(S6) a --grep literal hit (no act line) is silent" "$( run "$( payload s5 "$REPO/src/lit.cpp" '{}' "$TMP/t1.jsonl" )" )"
silent "(S7) RIPWIRE_READ_NUDGE=0 is silent" "$( RIPWIRE_READ_NUDGE=0 run "$( payload s6 "$REPO/src/cache.cpp" '{}' "$TMP/t1.jsonl" )" )"
# negative-arm premise (COMPARE_LOOP_LESSONS 11-11): the very file S7 silenced nudges in a fresh session without the switch
if [ -n "$( run "$( payload s6b "$REPO/src/cache.cpp" '{}' "$TMP/t1.jsonl" )" )" ]; then ok "(S7) premise: the same call nudges with the switch unset"
else no "(S7) premise: the same call does not nudge with the switch unset"; fi

out="$( run "$( payload s7 "$REPO/src/cache.cpp" '{}' "$TMP/none.jsonl" )" )"; rc=$?
if [ -z "$out" ] && [ "$rc" = 0 ]; then ok "(F1) missing transcript: silent, rc 0"; else no "(F1) missing transcript: rc=$rc out='$out'"; fi
NOJQ="$TMP/nojq"; mkdir -p "$NOJQ"; for b in bash sh cat grep sed tr cksum mkdir head awk dirname git wc date cut printf env uname basename; do
    p="$( command -v "$b" 2>/dev/null )" && ln -sf "$p" "$NOJQ/$b"; done
out="$( run "$( payload s8 "$REPO/src/cache.cpp" '{}' "$TMP/t1.jsonl" )" "$NOJQ" )"; rc=$?
if [ -z "$out" ] && [ "$rc" = 0 ]; then ok "(F2) no jq on PATH: silent, rc 0"; else no "(F2) no jq: rc=$rc out='$out'"; fi
out="$( run '{"tool_name":"Read","tool_input":{"file_path":' )"; rc=$?
if [ -z "$out" ] && [ "$rc" = 0 ]; then ok "(F3) malformed JSON input: silent, rc 0"; else no "(F3) malformed input: rc=$rc out='$out'"; fi

if [ "$fail" -eq 0 ]; then echo "readnudgecheck: all arms PASS"; else echo "readnudgecheck: FAILED"; fi
exit "$fail"
