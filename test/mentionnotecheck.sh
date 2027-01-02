#!/usr/bin/env bash
# mentionnotecheck.sh — the B8 mention-anchor NOTE says only what the answer satisfies (src/mention.h mentionAnchorNote).
#
# The note on a --for answer read, for every anchored run, "[mention anchor: N files + M symbols named in the task, score
# lifted to within 5% of the top score; ...]". The sentence was false three ways:
#   (a) the slot ladder (mention.h kMentionTopGapStep) puts the FIRST named file within 5% of the top score and each further
#       named file a further 5% lower (top x 0.90, 0.85, ...), while the note promised 5% for all N files;
#   (b) the FILE-EVIDENCE PRIOR (filepool.h applyFileEvidencePrior) runs AFTER the anchor on the prose (subtoken+body) route,
#       any task length, and adds up to kFilePriorPct% of the top score to the leading rows, so a named row can end well
#       under 0.95 x top while the note still promised 5%;
#   (c) the STEM-TOKEN LIFT (mention.h applyStemTokenLift, rule (f)) lifts a file whose name a task WORD spells — a file the
#       task never names — to a bounded file-rank slot, and its counts were folded into "named in the task, within 5%".
# The fix keeps the ranking (candidate output byte-identical) and changes the words: the stem lift has its own clause and
# counts, a run naming several files says the ladder steps down, and a run where the prior followed the anchor says so,
# with the prior's bound.
#
# Arms ([P] RED on the pre-fix binary; [G] guards that hold either way):
#   A1 [P] two named files, prior off: the 2nd lands at ~0.90 x top (probe precondition) and the note says each further named
#          file sits a further 5% lower
#   A2 [G] one named file: no ladder clause (nothing to step down to)
#   B1 [P] a long and a short prose task naming pkg/zulu.py: its row ends < 0.95 x top (probe precondition) and the note
#          discloses the file-evidence prior with its bound ("up to 15% of the top score")
#   B2 [P] the bound in that clause is the knob the run used (RIPWIRE_FILE_PRIOR=10,30 -> "up to 30%")
#   B3 [G] the prior off (RIPWIRE_NO_FILE_PRIOR=1): no prior clause, and the 5% promise holds on the scores
#   B4 [G] the name-exact route (the prior never runs there): no prior clause, and the 5% promise holds on the scores
#   C1 [P] stem word only (`[GoPlay]`): "0 files + 0 symbols named in the task", the lift in its own "stem lift:" clause
#   C2 [P] stem word only: no 5% promise anywhere in the note (the stem rows sit at a file-rank slot, ~0.9 x top here)
#   C3 [P] a named path + a stem word: the path is the 1 named file, the stem file the 1 stem file
#   C4 [G] mention_anchored= (XML root) == anchored= (candidates root) == every count in the note, named + stem
#   C5 [P] the compact legend keeps the split ("stem lift: N file")
#   C6 [P] the MCP `for` verb carries the same split as the CLI
#   X1 [G] determinism   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/mentionnotecheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/mentionnotecheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
unset RIPWIRE_NO_FILE_PRIOR RIPWIRE_FILE_PRIOR RIPWIRE_STEMTOK RIPWIRE_NO_MENTION
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" mentionnotecheck   # a binary that cannot run fails every arm: stop before them
echo "mentionnotecheck: BIN=$BIN"

# ── fixture: one file with twelve strong rows (the file prior pools them), one named file, one file a word spells ──
FIX="$TMP/fix"; mkdir -p "$FIX/pkg" "$FIX/extractor"
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do
    printf 'def parse_widget_records_batch_%d(records):\n    """Parse widget records in a batch and keep the parser stable."""\n    return [r for r in records if r]\n\n' "$i"
done >"$FIX/pkg/engine.py"
printf 'def settle_ledger(rows):\n    """Settle the ledger rows."""\n    return rows\n\ndef close_books(rows):\n    return rows\n' >"$FIX/pkg/zulu.py"
printf 'def fetch_stream(url):\n    """Fetch a video stream."""\n    return url\n\ndef extract_info(url):\n    return url\n' >"$FIX/extractor/goplay.py"
printf 'def main():\n    return 0\n' >"$FIX/main.py"
printf 'def tally_rows(rows):\n    """Tally the rows."""\n    return len(rows)\n' >"$FIX/pkg/yankee.py"

LONG="the widget records parser drops records when parsing widget batches, and the fix belongs in pkg/zulu.py so the parser stays stable for every widget record batch"
SHORT="widget records batch parser in pkg/zulu.py"
EXACT="close_books in pkg/zulu.py"
STEM="[GoPlay] broken: fetching widget records fails"
MIXED="[GoPlay] broken: fetching widget records fails, see pkg/zulu.py"
TWO="widget records batch parser, see pkg/yankee.py and pkg/zulu.py"

full(){  "$BIN" "$FIX" --for="$1" --no-cache --legend=full 2>/dev/null; }
cands(){ "$BIN" "$FIX" --for="$1" --no-cache --format=candidates --top-k=20 2>/dev/null; }
note(){  printf '%s' "$1" | grep -o '\[mention anchor:[^]]*\]' | head -1; }
topScore(){  printf '%s' "$1" | tr '<' '\n' | grep -E '^cand r="1" ' | sed -n 's/.* s="\([0-9.]*\)".*/\1/p'; }
fileScore(){ printf '%s' "$1" | tr '<' '\n' | grep -E '^cand ' | grep "p=\"$2\"" | head -1 | sed -n 's/.* s="\([0-9.]*\)".*/\1/p'; }
atLeast95(){ [ -n "$1" ] && [ -n "$2" ] && awk -v f="$1" -v t="$2" 'BEGIN { exit !( f >= 0.95 * t - 0.001 ) }'; }
# every "N file(s) + M symbols" count the note states, summed (named + stem)
noteTotal(){ printf '%s' "$1" | grep -o '[0-9]* files\{0,1\} + [0-9]* symbols' | grep -o '[0-9]*' | awk '{ s += $1 } END { print s + 0 }'; }

echo "-- (a) the named-file slot ladder"
aNote="$( note "$( RIPWIRE_NO_FILE_PRIOR=1 full "$TWO" )" )"; aCand="$( RIPWIRE_NO_FILE_PRIOR=1 cands "$TWO" )"
aZulu="$( fileScore "$aCand" pkg/zulu.py )"; aTop="$( topScore "$aCand" )"
if [ -z "$aNote" ] || atLeast95 "$aZulu" "$aTop"; then
    no "A1 probe broken: expected the 2nd named file under 0.95 x top (note='${aNote:-none}' zulu=${aZulu:-absent} top=${aTop:-none})"
elif printf '%s' "$aNote" | grep -q '2 files + [0-9]* symbols named in the task, score lifted to within 5% of the top score, each further named file a further 5% lower'; then
    ok "A1 2nd named file at $aZulu vs top $aTop and the note says the ladder steps down"
else
    no "A1 the note promises 5% for both named files (pkg/zulu.py $aZulu vs top $aTop): $aNote"
fi
oneNote="$( note "$( full "$SHORT" )" )"
if [ -n "$oneNote" ] && ! printf '%s' "$oneNote" | grep -q 'each further named file'; then
    ok "A2 one named file: no ladder clause"
else
    no "A2 one named file: ${oneNote:-none}"
fi

echo "-- (b) the file-evidence prior runs after the anchor"
b1(){ # $1 = label, $2 = task; sets the l* variables the (c) arms reuse for the long task
    lFull="$( full "$2" )"; lNote="$( note "$lFull" )"; lCand="$( cands "$2" )"
    lTop="$( topScore "$lCand" )"; lZulu="$( fileScore "$lCand" pkg/zulu.py )"
    if [ -z "$lNote" ] || atLeast95 "$lZulu" "$lTop"; then
        no "B1 $1 probe broken: expected an anchored run whose named row ends under 0.95 x top (note='${lNote:-none}' zulu=${lZulu:-absent} top=${lTop:-none})"
    elif printf '%s' "$lNote" | grep -q 'file-evidence prior, which then adds up to 15% of the top score'; then
        ok "B1 $1: pkg/zulu.py ends at $lZulu vs top $lTop (< 0.95) and the note discloses the prior that moved it"
    else
        no "B1 $1: the note promises 5% the answer does not keep (zulu=$lZulu top=$lTop): $lNote"
    fi
}
b1 "short task (${#SHORT} B)" "$SHORT"
b1 "long task (${#LONG} B)" "$LONG"
kNote="$( note "$( RIPWIRE_FILE_PRIOR=10,30 full "$LONG" )" )"
printf '%s' "$kNote" | grep -q 'adds up to 30% of the top score' \
    && ok "B2 the prior clause states the bound the run used (RIPWIRE_FILE_PRIOR=10,30 -> 30%)" \
    || no "B2 the prior clause does not carry the run's own bound: ${kNote:-none}"
oNote="$( note "$( RIPWIRE_NO_FILE_PRIOR=1 full "$LONG" )" )"; oCand="$( RIPWIRE_NO_FILE_PRIOR=1 cands "$LONG" )"
if printf '%s' "$oNote" | grep -q 'within 5% of the top score' && ! printf '%s' "$oNote" | grep -q 'file-evidence prior' \
    && atLeast95 "$( fileScore "$oCand" pkg/zulu.py )" "$( topScore "$oCand" )"; then
    ok "B3 prior off: the note keeps its plain 5% promise and the scores keep it"
else
    no "B3 prior off: note='${oNote:-none}' zulu=$( fileScore "$oCand" pkg/zulu.py ) top=$( topScore "$oCand" )"
fi
sNote="$( note "$( full "$EXACT" )" )"; sCand="$( cands "$EXACT" )"
if printf '%s' "$sCand" | grep -q 'route="name-exact"' && printf '%s' "$sNote" | grep -q 'within 5% of the top score' \
    && ! printf '%s' "$sNote" | grep -q 'file-evidence prior' && atLeast95 "$( fileScore "$sCand" pkg/zulu.py )" "$( topScore "$sCand" )"; then
    ok "B4 name-exact route (no prior): plain 5% promise, kept on the scores"
else
    no "B4 name-exact route: note='${sNote:-none}' zulu=$( fileScore "$sCand" pkg/zulu.py ) top=$( topScore "$sCand" )"
fi

echo "-- (c) the stem-token lift is not a named mention"
tFull="$( full "$STEM" )"; tNote="$( note "$tFull" )"; tCand="$( cands "$STEM" )"
if [ -z "$( fileScore "$tCand" extractor/goplay.py )" ]; then
    no "C1 probe broken: the stem word lifted nothing into the top 20 (note='${tNote:-none}')"
elif printf '%s' "$tNote" | grep -q '0 files + 0 symbols named in the task' && printf '%s' "$tNote" | grep -q 'stem lift: 1 file + [1-9][0-9]* symbols'; then
    ok "C1 a word that spells a file name is reported as the stem lift, not as a named file: $tNote"
else
    no "C1 the stem lift is counted as named in the task: ${tNote:-none}"
fi
if [ -n "$tNote" ] && ! printf '%s' "$tNote" | grep -q 'within 5%'; then
    ok "C2 nothing named: the note makes no 5% promise (goplay $( fileScore "$tCand" extractor/goplay.py ) vs top $( topScore "$tCand" ))"
else
    no "C2 a stem-only run still promises 5% (goplay $( fileScore "$tCand" extractor/goplay.py ) vs top $( topScore "$tCand" )): ${tNote:-none}"
fi
mFull="$( full "$MIXED" )"; mNote="$( note "$mFull" )"; mCand="$( cands "$MIXED" )"
if printf '%s' "$mNote" | grep -q '1 file + [1-9][0-9]* symbols named in the task' && printf '%s' "$mNote" | grep -q 'stem lift: 1 file + [1-9][0-9]* symbols'; then
    ok "C3 named path and stem word counted apart: $mNote"
else
    no "C3 named + stem not split: ${mNote:-none}"
fi
c4ok=1
c4(){ # $1 = the --legend=full answer, $2 = the candidates answer, $3 = the note
    local ma an nt
    ma="$( printf '%s' "$1" | grep -o 'mention_anchored="[0-9]*"' | head -1 | grep -o '[0-9]*' )"
    an="$( printf '%s' "$2" | tr '<' '\n' | grep -E '^candidates ' | sed -n 's/.* anchored="\([0-9]*\)".*/\1/p' )"
    nt="$( noteTotal "$3" )"
    if [ -z "$ma" ] || [ "$ma" != "$an" ] || [ "$ma" != "$nt" ]; then
        c4ok=0; no "C4 mention_anchored=${ma:-absent} anchored=${an:-absent} note total=$nt disagree: $3"
    fi
}
c4 "$tFull" "$tCand" "$tNote"; c4 "$mFull" "$mCand" "$mNote"; c4 "$lFull" "$lCand" "$lNote"
[ "$c4ok" = 1 ] && ok "C4 mention_anchored= == anchored= == the note's named + stem counts (stem, mixed, long runs)"
cNote="$( "$BIN" "$FIX" --for="$STEM" --no-cache 2>/dev/null | grep -o '\[mention anchor:[^]]*\]' | head -1 )"
printf '%s' "$cNote" | grep -q 'stem lift: 1 file' \
    && ok "C5 compact legend keeps the split: $cNote" \
    || no "C5 compact legend folds the stem lift into the named count: ${cNote:-none}"
mkdir -p "$TMP/mcphome"
mcpNote="$( cd "$FIX" && HOME="$TMP/mcphome" TMPDIR="$TMP/mcphome/" python3 - "$BIN" "$FIX" "$STEM" <<'X'
import json, re, subprocess, sys
b, repo, q = sys.argv[1:4]
req = json.dumps( { "jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": { "name": "for", "arguments": { "path": repo, "task": q } } } ) + "\n"
p = subprocess.run( [ b, "--mcp" ], input=req.encode(), capture_output=True, timeout=300, cwd=repo )
out = ""
for l in p.stdout.decode( "utf8", "replace" ).splitlines():
    try:
        d = json.loads( l )
    except Exception:
        continue
    if d.get( "id" ) == 1:
        out = "".join( x.get( "text", "" ) for x in d[ "result" ][ "content" ] )
m = re.search( r"\[mention anchor:[^\]]*\]", out )
print( m.group( 0 ) if m else "" )
X
)"
if printf '%s' "$mcpNote" | grep -q '0 files + 0 symbols named in the task' && printf '%s' "$mcpNote" | grep -q 'stem lift: 1 file'; then
    ok "C6 MCP \`for\` carries the same split: $mcpNote"
else
    no "C6 MCP \`for\` note: ${mcpNote:-none}"
fi

echo "-- (x) determinism, well-formedness"
full "$MIXED" >"$TMP/d1.xml"; full "$MIXED" >"$TMP/d2.xml"
if [ -s "$TMP/d1.xml" ] && grep -q 'stem lift:' "$TMP/d1.xml" && cmp -s "$TMP/d1.xml" "$TMP/d2.xml"; then
    ok "X1 determinism (stem + named run, $( wc -c <"$TMP/d1.xml" | tr -d ' ' ) B)"
else
    no "X1 output empty, unanchored or not deterministic"
fi
if command -v xmllint >/dev/null 2>&1; then
    printf '%s' "$lFull" >"$TMP/l.xml"
    if xmllint --noout "$TMP/d1.xml" 2>/dev/null && xmllint --noout "$TMP/l.xml" 2>/dev/null; then ok "X2 xmllint well-formed"; else no "X2 not well-formed"; fi
else
    ok "X2 xmllint not present — skipped"
fi

[ "$fail" = 0 ] && echo "mentionnotecheck: PASS" || echo "mentionnotecheck: FAIL"
exit "$fail"
