#!/usr/bin/env bash
# readwindowcheck.sh — READ-WINDOW-NUDGE (lane read-window-nudge, 2026-12-05): hooks/ripwire-read-window.sh + the at flag's range
# form (--at=FILE:A-B, src/readwindow.h). Before a read window over 3x the function it lands in (and at least 40 lines wider),
# the PreToolUse hook adds ONE additionalContext line naming that function's lines; everything else is silent.
#
#   (P1) Read offset/limit over a 10-line function        -> "fn=small_one 50-59", only additionalContext + hookEventName, rc 0
#   (P2) Bash sed -n 'A,Bp' FILE   (P3) cat -n FILE | sed -n 'A,Bp'   (P4) head -n N FILE   (P5) cd DIR && sed ...: same line
#   (P6) a window whose middle sits between two small functions -> "hold 2 functions, fn=tiny_a ..., fn=tiny_b ..."
#   (P7) the binary alone: --at=FILE:A-B prints the same line; the text stays under 40 tokens (4 B/token)
#   (N1) a window <= 3x its function (inside big_one)  (N2) over 3x but under 40 lines wider  (N3) a non-code file (.md)
#   (N4) a file the index does not hold (.gitignored)  (N5) a whole-file Read  (N6) RIPWIRE_READ_WINDOW=0
#   (N7) a window under 41 lines  (N8) a Bash command that reads no window (grep)  (N9) malformed JSON: no stdout, rc 0
#   (N10) a window that is the whole file (head -n past the end): silent, as a whole-file Read
#   (L1) the line form --at=FILE:LINE is unchanged: the enclosing-chain XML, small_one l=50 el=59   (L2) FILE:B-A is refused
#   (I1) a plain skills install registers one PreToolUse "Read|Bash" read-window entry (disclosed)  (I2) a re-run keeps one
#   (I3) --no-hook-read-window and (I4) RIPWIRE_NO_READ_WINDOW_HOOK=1 register none, the workflow hook still registered
# Every negative arm first proves its premise (the window is wide where that matters, the file exists, the binary sees or
# refuses the file as claimed), and the gate FAILs when an arm saw nothing to judge.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
HOOK="$ROOT/hooks/ripwire-read-window.sh"
[ -f "$HOOK" ] || { echo "readwindowcheck: no hook at $HOOK"; exit 2; }
command -v jq >/dev/null 2>&1 || { echo "readwindowcheck: jq required"; exit 2; }
echo "readwindowcheck: BIN=$BIN HOOK=$HOOK"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
TMP="$( cd "$TMP" && pwd -P )"
mkdir -p "$TMP/bin" "$TMP/tmpdir"; ln -s "$BIN" "$TMP/bin/ripwire"
export RIPWIRE_READ_WINDOW_MS=60000      # a loaded CI box must not turn a positive arm into a silent timeout
unset RIPWIRE_READ_WINDOW
fail=0; seen=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; seen=$(( seen + 1 )); return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

# ── fixture: one C++ file with known spans, a markdown file, an ignored code file
REPO="$TMP/repo"; mkdir -p "$REPO/src/gen"
python3 -I - "$REPO" <<'PY'
import sys, os
repo = sys.argv[1]
L = ['// readwindowcheck fixture']
def pad(upto):
    while len(L) < upto - 1: L.append('// filler line %d' % (len(L) + 1))
def fn(name, start, n):          # a function occupying lines start .. start+n-1
    pad(start)
    L.append('int %s( int x )' % name); L.append('{')
    for i in range(n - 4): L.append('    x = x + %d;' % i)
    L.append('    return x;'); L.append('}')
fn('small_one', 50, 10)          # 50-59
fn('big_one', 100, 120)          # 100-219
fn('tiny_a', 240, 5)             # 240-244
fn('tiny_b', 255, 5)             # 255-259
pad(301)
open(os.path.join(repo, 'src/a.cpp'), 'w').write('\n'.join(L) + '\n')
L = ['// readwindowcheck fixture b']
fn('small_one_b', 50, 10)        # 50-59 of a 110-line file
pad(111)
open(os.path.join(repo, 'src/b.cpp'), 'w').write('\n'.join(L) + '\n')
open(os.path.join(repo, 'README.md'), 'w').write('\n'.join(['# Title'] + ['line %d' % i for i in range(2, 301)]) + '\n')
open(os.path.join(repo, 'src/gen/skip.cpp'), 'w').write('\n'.join(['int skipped( int x )', '{'] + ['    x = x + 1;'] * 120 + ['    return x;', '}']) + '\n')
open(os.path.join(repo, '.gitignore'), 'w').write('src/gen/\n')
PY
( cd "$REPO" && git init -q && git add -A && git -c user.email=t@t -c user.name=t commit -qm fixture ) || { echo "readwindowcheck: fixture commit failed"; exit 2; }

hook(){   # hook PAYLOAD [ENV=VAL...]: the hook's stdout (rc in $rc)
    local p="$1"; shift
    out="$( printf '%s' "$p" | env PATH="$TMP/bin:$PATH" TMPDIR="$TMP/tmpdir" "$@" "$BASH" "$HOOK" )"; rc=$?
    ctx="$( printf '%s' "$out" | jq -r '.hookSpecificOutput.additionalContext // empty' 2>/dev/null )"
    keys="$( printf '%s' "$out" | jq -c '[.hookSpecificOutput|keys[]], (keys)' 2>/dev/null | tr -d '\n' )"
}
readp(){ jq -cn --arg f "$1" --argjson x "$2" --arg cwd "$REPO" '{session_id:"s",hook_event_name:"PreToolUse",cwd:$cwd,tool_name:"Read",tool_input:({file_path:$f}+$x)}'; }
bashp(){ jq -cn --arg c "$1" --arg cwd "${2:-$REPO}" '{session_id:"s",hook_event_name:"PreToolUse",cwd:$cwd,tool_name:"Bash",tool_input:{command:$c}}'; }
want_fn(){   # want_fn ARM WHAT: the hook spoke with exactly the small_one line
    if [ "$rc" = 0 ] && printf '%s' "$ctx" | grep -q 'fn=small_one 50-59; read 50-59' \
        && [ "$keys" = '["additionalContext","hookEventName"]["hookSpecificOutput"]' ]
    then ok "$1 $2: '$ctx'"; else no "$1 $2: rc=$rc out='$out'"; fi
}
want_silent(){ if [ "$rc" = 0 ] && [ -z "$out" ]; then ok "$1 $2: silent"; else no "$1 $2: rc=$rc out='$out'"; fi; }

hook "$( readp "$REPO/src/a.cpp" '{"offset":30,"limit":51}' )";                       want_fn "(P1)" "Read offset=30 limit=51"
hook "$( bashp "sed -n '20,90p' src/a.cpp" )";                                        want_fn "(P2)" "sed -n '20,90p'"
hook "$( bashp "cat -n src/a.cpp | sed -n '30,80p'" )";                               want_fn "(P3)" "cat -n | sed -n '30,80p'"
hook "$( bashp "head -n 110 $REPO/src/a.cpp" "/" )";                                   want_fn "(P4)" "head -n 110 (absolute path)"
hook "$( bashp "cd $REPO/src && sed -n 30,80p a.cpp" "/" )";                           want_fn "(P5)" "cd DIR && sed -n 30,80p"
hook "$( readp "$REPO/src/a.cpp" '{"offset":235,"limit":66}' )"
if [ "$rc" = 0 ] && printf '%s' "$ctx" | grep -q 'hold 2 functions, fn=tiny_a 240-244, fn=tiny_b 255-259 (10 lines)'
then ok "(P6) a window between two small functions: '$ctx'"; else no "(P6) two functions: rc=$rc out='$out'"; fi

direct="$( cd "$REPO" && "$BIN" . --at=src/a.cpp:30-80 2>/dev/null )"; drc=$?
n="$( printf '%s' "$direct" | wc -c | tr -d ' ' )"
if [ "$drc" = 0 ] && [ "$direct" = "ripwire: lines 30-80 (51 lines) are 5x the function they sit in, fn=small_one 50-59; read 50-59 unless you need the rest." ] && [ "$n" -le 160 ]
then ok "(P7) --at=FILE:A-B alone prints the line ($n B, <= 40 tokens)"; else no "(P7) --at=src/a.cpp:30-80: rc=$drc '$direct'"; fi

# negatives, each with its premise
chain="$( cd "$REPO" && "$BIN" . --at=src/a.cpp:150 2>/dev/null )"
if printf '%s' "$chain" | grep -q 'n="big_one" t="fn" l="100" el="219"'; then
    hook "$( bashp "sed -n '120,180p' src/a.cpp" )"; want_silent "(N1)" "61 lines inside the 120-line big_one (premise: big_one 100-219 indexed)"
else no "(N1) premise: big_one 100-219 not served by --at=src/a.cpp:150: '$chain'"; fi
hook "$( bashp "sed -n '33,77p' src/a.cpp" )"; want_silent "(N2)" "45 lines over the 10-line small_one (4.5x, 35 lines wider)"
[ "$( wc -l < "$REPO/README.md" )" -ge 200 ] && { hook "$( readp "$REPO/README.md" '{"offset":1,"limit":200}' )"; want_silent "(N3)" "200 lines of README.md"; } \
    || no "(N3) premise: README.md under 200 lines"
md="$( cd "$REPO" && "$BIN" . --at=README.md:1-200 2>/dev/null )"; mrc=$?
if [ "$mrc" = 0 ] && [ -z "$md" ]; then ok "(N3b) --at=README.md:1-200 prints nothing (no function there)"; else no "(N3b) --at=README.md:1-200: rc=$mrc printed '$md'"; fi
if ( cd "$REPO" && ! "$BIN" . --at=src/gen/skip.cpp:5 >/dev/null 2>&1 ) && [ -f "$REPO/src/gen/skip.cpp" ]; then
    hook "$( bashp "sed -n '1,120p' src/gen/skip.cpp" )"; want_silent "(N4)" "an ignored, unindexed .cpp (premise: --at refuses it, the file exists)"
else no "(N4) premise: src/gen/skip.cpp is indexed or missing"; fi
hook "$( readp "$REPO/src/a.cpp" '{}' )";                                              want_silent "(N5)" "whole-file Read"
hook "$( readp "$REPO/src/a.cpp" '{"offset":30,"limit":51}' )" RIPWIRE_READ_WINDOW=0;   want_silent "(N6)" "RIPWIRE_READ_WINDOW=0 on the (P1) window"
hook "$( readp "$REPO/src/a.cpp" '{"offset":30,"limit":51}' )" RIPWIRE_READ_WINDOW=;    want_silent "(N6b)" "RIPWIRE_READ_WINDOW set but empty"
hook "$( bashp "sed -n '45,84p' src/a.cpp" )";                                        want_silent "(N7)" "a 40-line window"
b="$( cd "$REPO" && "$BIN" . --at=src/b.cpp:30-80 2>/dev/null )"
if printf '%s' "$b" | grep -q 'fn=small_one_b 50-59'; then
    hook "$( bashp "head -n 400 src/b.cpp" )"; want_silent "(N10)" "head -n 400 of the 110-line b.cpp (the whole file; premise: its 30-80 window fires)"
else no "(N10) premise: --at=src/b.cpp:30-80 did not fire: '$b'"; fi
hook "$( bashp "grep -n small_one src/a.cpp" )";                                      want_silent "(N8)" "grep (no window)"
hook '{"tool_name":"Read","tool_input":{"file_path":';                                want_silent "(N9)" "malformed JSON"

lf="$( cd "$REPO" && "$BIN" . --at=src/a.cpp:55 2>/dev/null )"
if printf '%s' "$lf" | grep -q 'p="src/a.cpp" l="55" sym="small_one" chain="1"' && printf '%s' "$lf" | grep -q '<s n="small_one" t="fn" l="50" el="59"/>'
then ok "(L1) the line form is unchanged (enclosing-chain XML)"; else no "(L1) --at=src/a.cpp:55: '$lf'"; fi
bad="$( cd "$REPO" && "$BIN" . --at=src/a.cpp:80-30 2>&1 )"; brc=$?
[ "$brc" = 1 ] && printf '%s' "$bad" | grep -q 'named no location' && ok "(L2) a reversed range is refused like any malformed seed (rc 1)" \
    || no "(L2) --at=src/a.cpp:80-30: rc=$brc '$bad'"

# installer: the read-window entry is registered by default beside the workflow hook; both opt-outs leave it out
JQ="$( command -v jq )"
IPATH="$TMP/ipath"; mkdir -p "$IPATH"; ln -s "$JQ" "$IPATH/jq"; ln -s "$BIN" "$IPATH/ripwire"
inst(){ _cfg="$1"; shift; env -u RIPWIRE_NO_READ_WINDOW_HOOK -u RIPWIRE_NO_WORKFLOW_HOOK HOME="$TMP/home" CLAUDE_CONFIG_DIR="$_cfg" \
          PATH="$IPATH:/usr/bin:/bin" "$@" >"$TMP/inst.out" 2>&1; IRC=$?; }
rwn(){ RW="$( "$JQ" '[.hooks.PreToolUse // [] | .[] | select(.matcher == "Read|Bash") | .hooks[]? | select((.command // "") | test("/hooks/ripwire-read-window\\.sh'"'"'?$"))] | length' "$1" 2>/dev/null || echo 0 )"
       WFN="$( "$JQ" '[.hooks.SessionStart // [] | .[] | .hooks[]? | select((.command // "") | test("ripwire-workflow"))] | length' "$1" 2>/dev/null || echo 0 )"; }
mkdir -p "$TMP/home"
inst "$TMP/cfg1" bash "$ROOT/skills/install.sh"; rwn "$TMP/cfg1/settings.json"
[ "$IRC" = 0 ] && [ "$RW" = 1 ] && [ "$WFN" = 1 ] && grep -q 'RIPWIRE_READ_WINDOW=0' "$TMP/inst.out" && grep -q -- '--no-hook-read-window' "$TMP/inst.out" \
    && ok "(I1) a plain skills install registers one PreToolUse Read|Bash read-window entry beside the workflow hook, disclosed with both switches" \
    || no "(I1) plain install: rc $IRC, read-window entries $RW, workflow $WFN: $( head -c 300 "$TMP/inst.out" )"
inst "$TMP/cfg1" bash "$ROOT/skills/install.sh"; rwn "$TMP/cfg1/settings.json"
[ "$IRC" = 0 ] && [ "$RW" = 1 ] && grep -q 'read-window hook already registered' "$TMP/inst.out" \
    && ok "(I2) a re-run keeps exactly one read-window entry" || no "(I2) re-run: rc $IRC, $RW entries"
inst "$TMP/cfg3" bash "$ROOT/skills/install.sh" --no-hook-read-window; rwn "$TMP/cfg3/settings.json"
[ "$IRC" = 0 ] && [ "$RW" = 0 ] && [ "$WFN" = 1 ] && grep -q 'skipped the read-window hook (--no-hook-read-window' "$TMP/inst.out" \
    && ok "(I3) --no-hook-read-window: no read-window entry, the workflow hook still registered" || no "(I3) --no-hook-read-window: rc $IRC, $RW entries, workflow $WFN"
inst "$TMP/cfg4" env RIPWIRE_NO_READ_WINDOW_HOOK=1 bash "$ROOT/skills/install.sh"; rwn "$TMP/cfg4/settings.json"
[ "$IRC" = 0 ] && [ "$RW" = 0 ] && [ "$WFN" = 1 ] \
    && ok "(I4) RIPWIRE_NO_READ_WINDOW_HOOK=1: no read-window entry, the workflow hook still registered" || no "(I4) env opt-out: rc $IRC, $RW entries, workflow $WFN"

[ "$seen" -ge 25 ] || { echo "  FAIL  only $seen arms passed; expected 25"; fail=1; }
if [ "$fail" = 0 ]; then echo "readwindowcheck: PASS ($seen arms)"; else echo "readwindowcheck: FAIL"; fi
exit "$fail"
