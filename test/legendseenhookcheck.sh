#!/usr/bin/env bash
# legendseenhookcheck.sh — gate for hooks/ripwire-legend-seen.sh, the Claude Code hook that keeps a session's
# --legend-seen=FILE: PostToolUse adds the entry hashes of the stdout the agent RECEIVED, PreToolUse names the file.
#
# What it must never do, and the arms that hold it:
#   (i) and the DEFAULT, owner ruling 111 (2026-11-20): a hook install REGISTERS it, --no-hook-legend-seen does not,
#       and a plain skills install still touches no settings file at all
#   (a) touch the session's first ripwire call (it holds nothing), or record output the agent did not receive whole
#       (over the display limit, interrupted, or cut by a pipe — a cut is harvested AFTER the pipe)
#   (b) rewrite anything but the binary word's tail: ` --legend-seen=FILE` right after it, every other byte and every
#       other tool_input field kept, and never a permissionDecision (the user's permission flow decides)
#   (c) keep a FILE across SessionStart (any source), PreCompact, or a compact_boundary it did not see
#   (d) hand a subagent its parent's FILE (same session_id, a different context)
#   (e) touch a command it must not: not ripwire, a posture or the dictionary itself, --json, a server, help, wrap
#   (f) act at all under RIPWIRE_LEGEND_SEEN=0
#   (g) name the flag to a binary too old to take it (rc 1 is the one failure a hook may never cause)
#   (j) treat `--legend=compact` as a posture: it is the default spelled out (our CLAUDE.md block and skills spell it on most
#       commands), so such a call is harvested and rewritten like a bare one, honestly; every other --legend=* is still skipped
# and (h) the rewritten call is the point: rc 0, a smaller answer, rows byte-identical to the untouched call.
#
# Usage: test/legendseenhookcheck.sh [PATH_TO_RIPWIRE]. Never touches the real ~/.claude or ~/.ripwire.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_LEGEND_SEEN RIPWIRE_LEGEND_STATE BASH_MAX_OUTPUT_LENGTH
HOOK="$ROOT/hooks/ripwire-legend-seen.sh"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$HOOK" ] || { echo "legendseenhookcheck: $HOOK missing or not executable"; exit 2; }
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "legendseenhookcheck: no ripwire binary at $BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" legendseenhookcheck   # a binary that cannot run fails every arm: stop before them
JQ="$( command -v jq )" || { echo "legendseenhookcheck: jq is required"; exit 2; }

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
PBIN="$TMP/pbin"; mkdir -p "$PBIN"; ln -s "$BIN" "$PBIN/ripwire"; ln -s "$JQ" "$PBIN/jq"
HPATH="$PBIN:/usr/bin:/bin"
STATE="$TMP/state"
TRANSCRIPT="$TMP/transcript.jsonl"; : >"$TRANSCRIPT"
REPO="$TMP/repo"; mkdir -p "$REPO"
cat >"$REPO/app.py" <<'SRC'
def helper(x):
    return x + 1

def caller_one():
    return helper(1)

def caller_two():
    return helper(2) + caller_one()

def top():
    return caller_two()
SRC

hook()
{
    _j="$1"; shift
    HOUT="$( printf '%s' "$_j" | env HOME="$TMP/home" PATH="$HPATH" RIPWIRE_LEGEND_STATE="$STATE" "$@" bash "$HOOK" )"
    printf '%s' "$?" >"$TMP/hrc"
    printf '%s' "$HOUT"
}
prejson()
{
    jq -cn --arg s "$1" --arg a "$2" --arg c "$3" --arg cwd "$REPO" --arg t "$TRANSCRIPT" \
        '{session_id:$s,transcript_path:$t,cwd:$cwd,hook_event_name:"PreToolUse",tool_name:"Bash",
          tool_input:{command:$c,description:"run ripwire",timeout:120000}} + (if $a=="" then {} else {agent_id:$a,agent_type:"Explore"} end)'
}
# postjson SESSION AGENT COMMAND STDOUTFILE [INTERRUPTED]
postjson()
{
    jq -cn --arg s "$1" --arg a "$2" --arg c "$3" --rawfile o "$4" --argjson i "${5:-false}" --arg cwd "$REPO" --arg t "$TRANSCRIPT" \
        '{session_id:$s,transcript_path:$t,cwd:$cwd,hook_event_name:"PostToolUse",tool_name:"Bash",
          tool_input:{command:$c,description:"run ripwire"},
          tool_response:{stdout:$o,stderr:"",interrupted:$i,isImage:false}} + (if $a=="" then {} else {agent_id:$a,agent_type:"Explore"} end)'
}
evjson(){ jq -cn --arg s "$1" --arg ev "$2" --arg src "${3:-}" --arg t "$TRANSCRIPT" '{session_id:$s,transcript_path:$t,cwd:"/",hook_event_name:$ev,source:$src,trigger:"auto"}'; }
# step SESSION AGENT COMMAND [VAR=VAL…] — PreToolUse, run the (possibly rewritten) command, PostToolUse
step()
{
    _s="$1"; _a="$2"; _c="$3"; shift 3
    PRE="$( hook "$( prejson "$_s" "$_a" "$_c" )" "$@" )"
    RUNCMD="$( printf '%s' "$PRE" | jq -r '.hookSpecificOutput.updatedInput.command // empty' 2>/dev/null )"
    [ -n "$RUNCMD" ] || RUNCMD="$_c"
    ( cd "$REPO" && env PATH="$HPATH" bash -c "$RUNCMD" ) >"$TMP/o" 2>"$TMP/e"; RC=$?
    OUTB="$( wc -c <"$TMP/o" | tr -d ' ' )"
    POST="$( hook "$( postjson "$_s" "$_a" "$RUNCMD" "$TMP/o" )" "$@" )"
}
injected(){ printf '%s' "$PRE" | jq -e '.hookSpecificOutput.updatedInput.command' >/dev/null 2>&1; }
seenfile(){ printf '%s/%s/%s/seen' "$STATE" "$1" "${2:-main}"; }
strip(){ python3 -c 'import re,sys; d=open(sys.argv[1]).read(); d=re.sub(r"<!--.*?-->","",d,flags=re.S); print(re.sub(r"est_tokens=\"\d+\"","",d))' "$1"; }

C1="ripwire . --callers=helper"
C2="ripwire . --impact=helper"

# ═══ (a) first call untouched; what it received is recorded ═══════════════════════════════════════════════════════
step S1 "" "$C1"
if [ -z "$PRE" ] && [ "$( cat "$TMP/hrc" )" -eq 0 ]; then ok "(a) first call: PreToolUse prints nothing"; else no "(a) first call touched: $PRE"; fi
if [ "$RC" -eq 0 ] && [ -s "$( seenfile S1 )" ]; then ok "(a) PostToolUse recorded $( wc -l <"$( seenfile S1 )" | tr -d ' ' ) entry hash(es) from the received answer"
else no "(a) no FILE after the first call (rc=$RC)"; fi
"$BIN" --legend-dict=seen <"$TMP/o" >"$TMP/want.seen"
if cmp -s "$TMP/want.seen" "$( seenfile S1 )"; then ok "(a) FILE is exactly --legend-dict=seen of the received stdout"; else no "(a) FILE differs from the binary's own scan"; fi

# ═══ (b)(h) the second call names FILE; the answer shrinks and its rows do not move ═══════════════════════════════
cp "$TMP/o" "$TMP/plain1"
step S1 "" "$C1"
WANT="ripwire --legend-seen=$( seenfile S1 ) . --callers=helper"
if [ "$RUNCMD" = "$WANT" ]; then ok "(b) second call rewritten to: ripwire --legend-seen=<state>/S1/main/seen . --callers=helper"; else no "(b) want [$WANT] got [$RUNCMD]"; fi
if printf '%s' "$PRE" | jq -e '(.hookSpecificOutput | has("permissionDecision") | not) and .hookSpecificOutput.updatedInput.description=="run ripwire" and .hookSpecificOutput.updatedInput.timeout==120000' >/dev/null 2>&1; then
    ok "(b) no permissionDecision; updatedInput keeps every other tool_input field"
else no "(b) permission or tool_input contract broken: $PRE"; fi
if [ "$RC" -eq 0 ] && [ "$OUTB" -gt 0 ] && [ "$OUTB" -lt "$( wc -c <"$TMP/plain1" | tr -d ' ' )" ] && [ "$( strip "$TMP/o" )" = "$( strip "$TMP/plain1" )" ]; then
    ok "(h) rewritten call: rc 0, $OUTB B against $( wc -c <"$TMP/plain1" | tr -d ' ' ) B, rows byte-identical"
else no "(h) rewritten call rc=$RC bytes=$OUTB"; fi
step S1 "" "$C2"
if injected && [ "$RC" -eq 0 ] && [ "$OUTB" -gt 0 ]; then ok "(b)(h) a different verb is rewritten too (no tiers: per definition), rc 0"; else no "(b) --impact: [$RUNCMD] rc=$RC"; fi
# quoting: everything after the binary word passes through byte for byte
for tail in " . --callers=helper | head -c 100000" " . --callers='helper' && echo done" ' . --grep="return x" | wc -c'; do
    PRE="$( hook "$( prejson S1 "" "ripwire$tail" )" )"
    got="$( printf '%s' "$PRE" | jq -r '.hookSpecificOutput.updatedInput.command // empty' )"
    if [ "$got" = "ripwire --legend-seen=$( seenfile S1 )$tail" ]; then ok "(b) passes through byte for byte:$tail"; else no "(b) mangled: [$got]"; fi
done

# ═══ (c) forgetting ═══════════════════════════════════════════════════════════════════════════════════════════════
for ev in "SessionStart startup" "SessionStart compact" "SessionStart resume" "SessionStart clear" "PreCompact "; do
    set -- $ev
    step S1 "" "$C1"; injected || no "(c) precondition: not injecting before $ev"
    hook "$( evjson S1 "$1" "${2:-}" )" >/dev/null
    if [ ! -e "$( seenfile S1 )" ]; then ok "(c) $ev forgets FILE"; else no "(c) $ev left FILE behind"; fi
    step S1 "" "$C1"
    if ! injected; then ok "(c) after $ev: the next call is untouched"; else no "(c) after $ev: [$RUNCMD]"; fi
done
step S1 "" "$C1"; injected || no "(c) precondition: not injecting before the transcript arm"
printf '%s\n' '{"type":"system","subtype":"compact_boundary","content":"Conversation compacted"}' >>"$TRANSCRIPT"
step S1 "" "$C1"
if ! injected; then ok "(c) a compact_boundary in transcript_path alone forgets FILE"; else no "(c) transcript compaction ignored"; fi
step S1 "" "$C1"
if injected; then ok "(c) ... and the next received answer starts a new FILE"; else no "(c) never resumed after the transcript compaction"; fi

# ═══ (d) a subagent has its own context ═══════════════════════════════════════════════════════════════════════════
step S1 "agent-7" "$C1"
if ! injected && [ -s "$( seenfile S1 agent-7 )" ]; then ok "(d) subagent: untouched first call, its own FILE"; else no "(d) subagent inherited the parent's FILE: [$RUNCMD]"; fi

# ═══ (e) commands it must not touch ═══════════════════════════════════════════════════════════════════════════════
for c in "echo ripwire . --callers=helper" "ripwire . --callers=helper --json" "ripwire . --callers=helper --legend=full" \
         "ripwire --legend-dict=seen" "ripwire . --mcp" "cd . && ripwire . --callers=helper" "env X=1 ripwire . --callers=helper" \
         "ripwire --help" "ripwire --version" "ripwire wrap claude" "ripwire"; do
    PRE="$( hook "$( prejson S1 "" "$c" )" )"
    if [ -z "$PRE" ]; then ok "(e) untouched: $c"; else no "(e) touched: $c -> $PRE"; fi
done

# ═══ (j) --legend=compact is no posture: harvested, rewritten, smaller, every definition still held ════════════════
#     PROOF DIRECTION: tightened (a call the pre-LEGEND-SEEN-COMPACT hook skipped must now be harvested and rewritten), so
#     it carries the red-on-the-unfixed-tree proof, measured: on 657cf6078's hook the first step records no FILE and the
#     second is untouched. The quoted `--legend=full` arms are tightened too: 657cf6078's hook saw only up to the first
#     quote, rewrote `ripwire . --grep="x" --legend=full`, and the binary refused the call (rc 1).
cat >"$TMP/cover.py" <<'PY'
import re, sys
def fnv(s):
    h = 14695981039346656037
    for b in s.encode():
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h
dic = {fnv(l + "\n"): l for l in open(sys.argv[1], encoding="utf-8").read().split("\n")[1:] if l}
def comments(doc): return re.findall(r"<!--.*?-->", re.sub(r"<!\[CDATA\[.*?\]\]>", "", doc, flags=re.S), re.S)
def names(text): return set(re.findall(r"([A-Za-z_][A-Za-z0-9_]*)=", text))
plain, red = open(sys.argv[2]).read(), open(sys.argv[3]).read()
held = " ".join(dic.get(h, "") for h in open(sys.argv[4]).read().split()) if sys.argv[4] != "-" else ""
need = names(" ".join(comments(plain)))
miss = sorted(need - names(" ".join(comments(red)) + " " + held))
print(len(need), len(miss), " ".join(miss[:8]))
PY
"$BIN" --legend-dict >"$TMP/dict" 2>/dev/null
cover(){ python3 "$TMP/cover.py" "$TMP/dict" "$@"; }
LC1="ripwire . --callers=helper --legend=compact"
( cd "$REPO" && env PATH="$HPATH" ripwire . --callers=helper --legend=compact ) >"$TMP/cplain1" 2>/dev/null
( cd "$REPO" && env PATH="$HPATH" ripwire . --impact=helper --legend=compact ) >"$TMP/cplain2" 2>/dev/null
step S6 "" "$LC1"
if [ -z "$PRE" ] && [ "$RC" -eq 0 ] && [ -s "$( seenfile S6 )" ]; then
    ok "(j) a first --legend=compact call: untouched, and its answer harvested ($( wc -l <"$( seenfile S6 )" | tr -d ' ' ) entry hashes)"
else no "(j) a first --legend=compact call: pre=[$PRE] rc=$RC FILE $( [ -s "$( seenfile S6 )" ] && echo held || echo empty ) — skipped as a posture"; fi
"$BIN" --legend-dict=seen <"$TMP/cplain1" >"$TMP/cwant"
if [ -s "$TMP/cwant" ] && cmp -s "$TMP/cwant" "$( seenfile S6 )"; then ok "(j) FILE is exactly --legend-dict=seen of that answer"; else no "(j) FILE differs from the binary's own scan of the received answer"; fi
# callers again (it holds this verb's entries: smaller), impact once (a new verb: rewritten, never larger), impact again (smaller)
for vs in "callers lt" "impact le" "impact lt"; do
    set -- $vs; v="$1"; want="$2"
    cp "$( seenfile S6 )" "$TMP/held.$v"
    step S6 "" "ripwire . --$v=helper --legend=compact"
    case "$v" in callers) P="$TMP/cplain1" ;; *) P="$TMP/cplain2" ;; esac
    PB="$( wc -c <"$P" | tr -d ' ' )"
    if [ "$RUNCMD" = "ripwire --legend-seen=$( seenfile S6 ) . --$v=helper --legend=compact" ]; then ok "(j) --$v --legend=compact rewritten: --legend-seen= after the binary word, the posture kept"
    else no "(j) --$v --legend=compact: want the flag after the binary word, got [$RUNCMD]"; fi
    if [ "$RC" -eq 0 ] && [ "$OUTB" -gt 0 ] && [ "$OUTB" -"$want" "$PB" ] && [ "$( strip "$TMP/o" )" = "$( strip "$P" )" ]; then
        ok "(j) --$v --legend=compact: rc 0, $OUTB B against $PB B without the hook ($( [ "$want" = lt ] && echo smaller || echo "not larger" )), rows byte-identical"
    else no "(j) --$v --legend=compact: rc=$RC $OUTB B against $PB B (want $( [ "$want" = lt ] && echo smaller || echo "not larger" )), or rows moved"; fi
    read -r nneed nmiss mlist <<<"$( cover "$P" "$TMP/o" "$TMP/held.$v" )"
    if [ "${nneed:-0}" -gt 0 ] && [ "${nmiss:-1}" -eq 0 ]; then ok "(j) --$v: all $nneed name= the plain legend defines are defined in this answer or a held entry"
    else no "(j) --$v: checked ${nneed:-0} names, ${nmiss:-?} defined nowhere the session holds: $mlist"; fi
    [ "$want" = lt ] || continue
    read -r cneed cmiss _ <<<"$( cover "$P" "$TMP/o" - )"
    if [ "${cmiss:-0}" -gt 0 ]; then ok "(j) control: without the held entries the same check finds $cmiss of $cneed names undefined (it can fail)"
    else no "(j) control: the cover check found nothing missing even with no held entries — the reduction or the check is vacuous"; fi
done
# past a quote: compact is rewritten, a refused posture is not (the binary exits 1 on --legend-seen= beside --legend=full)
PRE="$( hook "$( prejson S6 "" 'ripwire . --grep="return x" --legend=compact' )" )"
if printf '%s' "$PRE" | jq -e '.hookSpecificOutput.updatedInput.command | startswith("ripwire --legend-seen=")' >/dev/null 2>&1; then ok "(j) a --legend=compact past a quote is rewritten"
else no "(j) a --legend=compact past a quote was not rewritten: [$PRE]"; fi
nb="$( wc -l <"$( seenfile S6 )" | tr -d ' ' )"
# a harvest from a skipped call must have had something NEW to add, or "the FILE did not grow" proves nothing
( cd "$REPO" && env PATH="$HPATH" ripwire . --defs=helper ) >"$TMP/cother" 2>/dev/null
nnew="$( "$BIN" --legend-dict=seen <"$TMP/cother" | LC_ALL=C sort -u | LC_ALL=C comm -13 "$( seenfile S6 )" - | wc -l | tr -d ' ' )"
if [ "$nnew" -gt 0 ]; then ok "(j) the skip arms' answer carries $nnew entry hashes the FILE does not hold"; else no "(j) the skip arms' answer adds nothing new: the no-harvest check would be vacuous"; fi
for c in "ripwire . --callers=helper --legend=full" "ripwire . --callers=helper --legend=ref" "ripwire . --callers=helper --legend=dict" \
         "ripwire . --callers=helper --legend=compactx" "ripwire . --callers=helper --legend=compact --legend=full" \
         "ripwire . --callers=helper --legend=compact --json" "ripwire --legend=compact --legend-dict=seen" \
         'ripwire . --grep="return x" --legend=full' "ripwire . --for='how is helper called' --legend=full" \
         'ripwire . --grep="return x" --legend-have=1' 'ripwire . --grep="return x" --mcp'; do
    PRE="$( hook "$( prejson S6 "" "$c" )" )"
    hook "$( postjson S6 "" "$c" "$TMP/cother" )" >/dev/null
    if [ -z "$PRE" ] && [ "$( wc -l <"$( seenfile S6 )" | tr -d ' ' )" = "$nb" ]; then ok "(j) still skipped (no rewrite, no harvest): $c"
    else no "(j) touched a posture it must skip: $c -> [$PRE]"; fi
done
if [ "$nb" -gt 0 ]; then ok "(j) the skip arms ran against a FILE holding $nb hashes"; else no "(j) the skip arms saw an empty FILE"; fi

# ═══ (f) opt-out ══════════════════════════════════════════════════════════════════════════════════════════════════
rm -rf "$STATE"
step S2 "" "$C1" RIPWIRE_LEGEND_SEEN=0
step S2 "" "$C1" RIPWIRE_LEGEND_SEEN=0
if [ -z "$PRE" ] && [ -z "$POST" ] && [ ! -e "$STATE" ]; then ok "(f) RIPWIRE_LEGEND_SEEN=0: no output, no state"; else no "(f) opt-out leaked: pre=[$PRE] state=$( ls "$STATE" 2>/dev/null )"; fi

# ═══ (a) what was not received whole is not recorded ══════════════════════════════════════════════════════════════
rm -rf "$STATE"
( cd "$REPO" && env PATH="$HPATH" ripwire . --callers=helper ) >"$TMP/full" 2>/dev/null
head -c 40000 /dev/zero | tr '\0' 'x' >"$TMP/big"; cat "$TMP/full" >>"$TMP/big"
hook "$( postjson S3 "" "$C1" "$TMP/big" )" >/dev/null
if [ ! -s "$( seenfile S3 )" ]; then ok "(a) output over the display limit is not recorded"; else no "(a) recorded output the agent saw only part of"; fi
hook "$( postjson S3 "" "$C1" "$TMP/full" true )" >/dev/null
if [ ! -s "$( seenfile S3 )" ]; then ok "(a) interrupted output is not recorded"; else no "(a) recorded interrupted output"; fi
head -c 300 "$TMP/full" >"$TMP/cut"
hook "$( postjson S3 "" "$C1 | head -c 300" "$TMP/cut" )" >/dev/null
n_cut=$( { cat "$( seenfile S3 )" 2>/dev/null || true; } | wc -l | tr -d ' ' ); n_full=$( "$BIN" --legend-dict=seen <"$TMP/full" | wc -l | tr -d ' ' )
n_want=$( "$BIN" --legend-dict=seen <"$TMP/cut" | wc -l | tr -d ' ' )
if [ "$n_cut" -eq "$n_want" ] && [ "$n_cut" -lt "$n_full" ]; then ok "(a) a piped cut records exactly what it carried ($n_cut of the whole answer's $n_full hashes)"
else no "(a) a cut recorded $n_cut hashes, it carried $n_want, the whole answer $n_full"; fi

# ═══ (g) a binary too old for the flag gets nothing ═══════════════════════════════════════════════════════════════
OLD="$TMP/oldbin"; mkdir -p "$OLD"
printf '#!/bin/sh\ncase "$*" in *--legend-dict=seen*) echo "unknown form" >&2; exit 1 ;; esac\nexec %s "$@"\n' "$BIN" >"$OLD/ripwire"; chmod +x "$OLD/ripwire"
mkdir -p "$( dirname "$( seenfile S4 )" )"; cp "$TMP/want.seen" "$( seenfile S4 )"
CC="$( grep -c -F '"subtype":"compact_boundary"' "$TRANSCRIPT" )"; printf '%s\n' "$CC" >"$STATE/S4/main/compacts"
PRE="$( printf '%s' "$( prejson S4 "" "$OLD/ripwire . --callers=helper" )" | env HOME="$TMP/home" PATH="$HPATH" RIPWIRE_LEGEND_STATE="$STATE" bash "$HOOK" )"
if [ -z "$PRE" ]; then ok "(g) a binary that does not take --legend-dict=seen gets no --legend-seen="; else no "(g) injected into an old binary: $PRE"; fi
PRE="$( printf '%s' "$( prejson S4 "" "$BIN . --callers=helper" )" | env HOME="$TMP/home" PATH="$HPATH" RIPWIRE_LEGEND_STATE="$STATE" bash "$HOOK" )"
if printf '%s' "$PRE" | jq -e '.hookSpecificOutput.updatedInput.command' >/dev/null 2>&1; then ok "(g) control: the same FILE with this binary IS named"; else no "(g) control failed: the current binary was not given the flag"; fi
# a state path that would need quoting is never written into a command
SP="$TMP/sp ace"; mkdir -p "$SP/S5/main"; cp "$TMP/want.seen" "$SP/S5/main/seen"; printf '%s\n' "$CC" >"$SP/S5/main/compacts"
PRE="$( printf '%s' "$( prejson S5 "" "$C1" )" | env HOME="$TMP/home" PATH="$HPATH" RIPWIRE_LEGEND_STATE="$SP" bash "$HOOK" )"
if [ -z "$PRE" ]; then ok "(b) a state path holding a space is never spliced into a command"; else no "(b) spliced an unquotable path: $PRE"; fi

# ═══ (i) THE DEFAULT (owner ruling 111, 2026-11-20): a --hook install registers this hook, --no-hook-legend-seen
#     does not, and --hook-legend-seen still registers it alone on the four events, once, twice run ════════════════
#     PROOF DIRECTION (LANE_CONSTRAINTS §17): both of the first two arms are TIGHTENED — each requires an
#     installation the pre-111 tree does not make — so each carries the red-on-the-unfixed-TREE proof, measured:
#     on 21d4b66b7's install.sh the default arm reads 0 entries (it was opt-in) and the --no- arm exits 2 with
#     "unknown option --no-hook-legend-seen" and registers no advisory entries either. The --no- arm asserts the
#     ADVISORY entries ARE there as well as the legend-seen ones are not: a bare "installs nothing" prohibition
#     would pass on a tree that rejects the flag outright, which is the vacuous-prohibition shape, not a gate.
ID="$TMP/idefault"; mkdir -p "$ID"
HOME="$ID" PATH="$HPATH" bash "$ROOT/skills/install.sh" --hook >"$TMP/i0" 2>&1; r0=$?
seencount(){ jq '[.. | objects | select(has("command")) | .command | select(test("ripwire-legend-seen"))] | length' "$1" 2>/dev/null || echo NOFILE; }
nudgecount(){ jq '[.. | objects | select(has("command")) | .command | select(test("ripwire-nudge"))] | length' "$1" 2>/dev/null || echo NOFILE; }
n0="$( seencount "$ID/.claude/settings.json" )"
if [ "$r0" -eq 0 ] && [ "$n0" = 4 ]; then ok "(i) --hook registers the legend-seen hook BY DEFAULT: 4 entries (ruling 111)"
else no "(i) --hook default: rc=$r0, legend-seen entries=$n0 (want rc 0 and 4)"; fi
if grep -q "REWRITES a ripwire Bash command" "$TMP/i0" && grep -q -- '--no-hook-legend-seen' "$TMP/i0"; then
    ok "(i) the --hook banner discloses the rewrite and names --no-hook-legend-seen before it writes"
else no "(i) --hook installed a command-rewriting hook without disclosing it: $( grep -c . "$TMP/i0" ) lines, no REWRITES/off-switch line"; fi
IN="$TMP/inoseen"; mkdir -p "$IN"
HOME="$IN" PATH="$HPATH" bash "$ROOT/skills/install.sh" --hook --no-hook-legend-seen >"$TMP/in0" 2>&1; rn=$?
nn="$( seencount "$IN/.claude/settings.json" )"; na="$( nudgecount "$IN/.claude/settings.json" )"
if [ "$rn" -eq 0 ] && [ "$nn" = 0 ] && [ "$na" = 3 ]; then ok "(i) --no-hook-legend-seen: the advisory entries alone (3 nudge: PreToolUse, SessionStart, SubagentStart; 0 legend-seen)"
else no "(i) --no-hook-legend-seen: rc=$rn legend-seen=$nn nudge=$na (want rc 0, 0 legend-seen, 3 nudge)"; fi
IP="$TMP/iplain"; mkdir -p "$IP"
HOME="$IP" PATH="$HPATH" bash "$ROOT/skills/install.sh" >/dev/null 2>&1
# Since 2026-12-02 (lane WORKFLOW-DEFAULT) a plain Claude install writes ONE entry, the workflow hook (workflowhookcheck (D)):
# the claim here is that the legend-seen default still rides only on a hook install.
if [ -f "$IP/.claude/settings.json" ] && grep -q 'ripwire-workflow' "$IP/.claude/settings.json" && [ "$( seencount "$IP/.claude/settings.json" )" = 0 ]; then
    ok "(i) a plain skills install registers no legend-seen entry (its one settings.json entry is the workflow hook) — the default rides on a hook install"
else no "(i) a plain skills install: settings.json $( [ -f "$IP/.claude/settings.json" ] && echo "with $( seencount "$IP/.claude/settings.json" ) legend-seen entries" || echo "absent: no workflow entry, the arm inspected nothing" )"; fi
IH="$TMP/ihome"; mkdir -p "$IH"
HOME="$IH" PATH="$HPATH" bash "$ROOT/skills/install.sh" --hook-legend-seen >"$TMP/i1" 2>&1; r1=$?
HOME="$IH" PATH="$HPATH" bash "$ROOT/skills/install.sh" --hook-legend-seen >"$TMP/i2" 2>&1; r2=$?
iset="$IH/.claude/settings.json"
counts="$( jq -r '[("PreToolUse","PostToolUse","SessionStart","PreCompact") as $k | [(.hooks[$k] // [])[] | .hooks[]? | select(.command | test("ripwire-legend-seen[.]sh"))] | length] | map(tostring) | join(" ")' "$iset" 2>/dev/null )"
if [ "$r1" -eq 0 ] && [ "$r2" -eq 0 ] && [ "$counts" = "1 1 1 1" ]; then ok "(i) --hook-legend-seen registers PreToolUse/PostToolUse/SessionStart/PreCompact once each, twice run"
else no "(i) --hook-legend-seen registration: rc=$r1/$r2 counts=[$counts]"; fi
nh="$( nudgecount "$IH/.claude/settings.json" )"
if [ "$nh" = 0 ]; then ok "(i) --hook-legend-seen is still hook-ONLY: it registers no advisory entry"
else no "(i) --hook-legend-seen also registered $nh advisory entries"; fi
HOME="$IH" PATH="$HPATH" bash "$ROOT/skills/install.sh" --hook-legend-seen --no-hook-legend-seen >"$TMP/ix" 2>&1; rx=$?
if [ "$rx" -eq 2 ] && grep -q 'contradict' "$TMP/ix"; then ok "(i) --hook-legend-seen with --no-hook-legend-seen refuses (exit 2), it does not pick one silently"
else no "(i) contradicting flags: rc=$rx out=[$( head -c 160 "$TMP/ix" )]"; fi
if jq -e '([.hooks.PreToolUse[] | select(any(.hooks[]?; .command | test("ripwire-legend-seen"))) | .matcher] == ["Bash"]) and ([.hooks.PreCompact[] | select(any(.hooks[]?; .command | test("ripwire-legend-seen"))) | .matcher] == ["*"])' "$iset" >/dev/null 2>&1 \
   && grep -q "REWRITES a ripwire Bash command" "$TMP/i1"; then
    ok "(i) matchers Bash / *, and the installer says it rewrites a command before it does"
else no "(i) matcher or disclosure wrong"; fi

if [ "$fail" -eq 0 ]; then echo "legendseenhookcheck: all arms PASS"; exit 0; fi
echo "legendseenhookcheck: FAILURES"; exit 1
