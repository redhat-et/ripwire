#!/usr/bin/env bash
# qsitescapcheck.sh — EARLY-STOP: θ11's whole-word question tokens stop being scanned once they pass the 150-line cap.
#
# THE COST (measured 2026-12-13, openclaw 66,209 files, warm `--for="how does the sessions table sort indicator work"`):
# with θ11 on the literal-scan batch opened 49,158 files; with it off, 208. The question's plain words (`sessions`, `table`,
# `sort`, ...) occur all over the corpus, so the grep sieve could prove almost no file free of them, and every file was read
# to count lines rule 3 then drops (a word past 150 lines is not a lead). search.h grepCollectEach `lineCaps` lets the caller
# say "more than N lines is all I need": past N the pattern stops being scanned, stops keeping a file the sieve would skip,
# and comes back `saturated` with no hits; when every pattern is past its cap, no further file is read.
#
# THE ARMS (counts off the RIPWIRE_STATS line `[scan] for ... saturated=S`):
#   P1  PREMISE — the fixture's tokens straddle the cap: `edge_tok` on exactly 150 lines is shown (n="150"), `over_tok` on
#       151 lines and the plain word `widget` on 400 lines are not, the rare word `frobnicator` is.
#   S1  the capped call reports saturated >= 2 (over_tok and widget stopped early); the uncapped twin reports 0.
#   I1  IDENTITY (non-NDEBUG): stdout + stderr + rc equal RIPWIRE_FAULT_SCAN_UNCAPPED=1 (every pattern read in every file, the
#       path before EARLY-STOP), with and without the scan batch (RIPWIRE_FAULT_SCAN_UNBATCHED=1); FAILS on zero compared.
#   D   determinism: the workers race to the cap, so three capped calls must be byte-identical.
#   B1  THE BUDGET (CodeRabbit #1045): `flux` 200,000 times on one line in each of 20 files (the 4,000,000-occurrence collection
#       budget, search.h kGrepCollectionBudget, keeps exactly those 20 lines) plus 131 lines in a later file. The cap counts all
#       151 lines and saturates; the uncapped scan's budget prefix holds 20 and used to show n="20+". A whole-word token whose
#       scan reached the budget is now dropped like one past the cap, so neither path shows `flux`, and both answers are equal.
#   B2  the same with 130 later lines (150 in all): nothing saturates, the budget alone drops `flux`, both answers equal.
#
# Usage:  bash test/qsitescapcheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/qsitescapcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_STATS   # set only on the calls that read the [scan] line: its mere presence turns stats on, and the stderr compares need it off
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qsitescapcheck   # a binary that cannot run fails every arm: stop before them
echo "qsitescapcheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
FIX="$TMP/fix"; mkdir -p "$FIX/src" "$TMP/home"
export HOME="$TMP/home"
# edge_tok: 150 lines in one file (its whole <qs> fits the block's 1,000 B); over_tok: 151 lines over 31 files;
# widget: 400 lines over 40 files (a plain word: its cap is 20, but the scan's cap is the 150 every whole-word token shares)
{
    echo "def edge():"
    for i in $( seq 1 150 ); do echo "    x$i = edge_tok"; done
} >"$FIX/src/edge.py"
for f in $( seq 1 40 ); do
    {
        echo "def part$f():"
        for i in $( seq 1 10 ); do echo "    w$i = widget"; done
        if [ "$f" -le 31 ]; then for i in $( seq 1 5 ); do echo "    o$i = over_tok"; done; fi
        [ "$f" -le 3 ] && echo "    r = frobnicator"
        echo "    return 0"
    } >"$FIX/src/part$f.py"
done
# 31 files x 5 = 155 lines of over_tok: trim to 151 by dropping four from the last file
sed -i.bak '/o[2-5] = over_tok/d' "$FIX/src/part31.py" && rm -f "$FIX/src/part31.py.bak"

TASK='--for=how does the widget frobnicator use edge_tok and over_tok'

# run TAG ARGS... : stdout, stderr and rc of one call into $TMP/TAG.{out,err,rc}
run(){ local tag="$1"; shift; ( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache "$@" </dev/null >"$TMP/$tag.out" 2>"$TMP/$tag.err" ); echo $? >"$TMP/$tag.rc"; }
count(){ grep -m1 '^\[scan\] for ' "$TMP/$1.err" | grep -oE "$2=[0-9]+" | cut -d= -f2; }
lines(){ grep -c "$1" "$FIX"/src/*.py | awk -F: '{ s += $2 } END { print s }'; }

[ "$( lines edge_tok )" = 150 ] && [ "$( lines over_tok )" = 151 ] && [ "$( lines widget )" = 400 ] \
    || no "fixture: edge_tok=$( lines edge_tok ) over_tok=$( lines over_tok ) widget=$( lines widget ) lines (want 150/151/400)"

RIPWIRE_STATS=1 run cap "$TASK"
if [ "$( cat "$TMP/cap.rc" )" != 0 ]; then no "P1 the capped call exited $( cat "$TMP/cap.rc" ): $( head -c 300 "$TMP/cap.err" )"; fi
if grep -q '<qs t="edge_tok" n="150">' "$TMP/cap.out" && grep -q '<qs t="frobnicator" n="3">' "$TMP/cap.out" \
   && ! grep -q '<qs t="over_tok"' "$TMP/cap.out" && ! grep -q '<qs t="widget"' "$TMP/cap.out"; then
    ok "P1 the cap's edge: edge_tok (150 lines) and frobnicator shown, over_tok (151) and widget (400) dropped"
else
    no "P1 the <qs> rows do not straddle the cap: $( grep -o '<qs t="[^"]*" n="[^"]*"' "$TMP/cap.out" | tr '\n' ' ' )"
fi
sat="$( count cap saturated )"
if [ "${sat:-0}" -ge 2 ]; then ok "S1 the capped call stopped $sat patterns early (saturated=$sat)"; else no "S1 saturated='${sat:-none}' (want >= 2: over_tok and widget)"; fi

RIPWIRE_FAULT_SCAN_UNCAPPED=1 RIPWIRE_STATS=1 run probe "$TASK"
if [ "$( cat "$TMP/probe.rc" )" != 0 ]; then
    no "I1 the fault-switch probe itself failed (rc=$( cat "$TMP/probe.rc" ))"
elif [ "$( count probe saturated )" = 0 ]; then
    ok "S1b the uncapped twin stops nothing early (saturated=0)"
    compared=0
    for mode in batched unbatched; do
        ub=""; [ "$mode" = unbatched ] && ub=1
        RIPWIRE_FAULT_SCAN_UNBATCHED="${ub:-0}" run "$mode.c" "$TASK"
        RIPWIRE_FAULT_SCAN_UNBATCHED="${ub:-0}" RIPWIRE_FAULT_SCAN_UNCAPPED=1 run "$mode.u" "$TASK"
        if [ "$( cat "$TMP/$mode.c.rc" )" != 0 ]; then
            no "I1 $mode: the capped call exited $( cat "$TMP/$mode.c.rc" ) (equal failures prove nothing)"
        elif cmp -s "$TMP/$mode.c.out" "$TMP/$mode.u.out" && cmp -s "$TMP/$mode.c.err" "$TMP/$mode.u.err" && cmp -s "$TMP/$mode.c.rc" "$TMP/$mode.u.rc"; then
            compared=$(( compared + 1 ))
        else
            no "I1 $mode: the capped answer differs from the uncapped one: $( diff "$TMP/$mode.c.out" "$TMP/$mode.u.out" | head -5 )"
        fi
    done
    if [ "$compared" -eq 2 ]; then ok "I1 stdout + stderr + rc equal the uncapped path, batched and unbatched"; else no "I1 compared $compared of 2"; fi
else
    printf '  INFO  I1 this binary compiles fault switches out (NDEBUG); the identity arm runs on the plain-flavour leg\n'
fi

run d1 "$TASK"; run d2 "$TASK"; run d3 "$TASK"
if cmp -s "$TMP/d1.out" "$TMP/d2.out" && cmp -s "$TMP/d1.out" "$TMP/d3.out" && cmp -s "$TMP/d1.err" "$TMP/d2.err" && cmp -s "$TMP/d1.err" "$TMP/d3.err"; then
    ok "D three capped calls are byte-identical"
else
    no "D the capped answer is not deterministic"
fi

# B1 / B2: a second fixture, 20 MB, read only by these calls
FIXB="$TMP/fixb"; mkdir -p "$FIXB/src"
for i in $( seq -w 0 19 ); do perl -e 'print "// ", "flux " x 200000, "\n"' >"$FIXB/src/a$i.cpp"; done
echo "int q() { return 0; }   // frobnicator" >"$FIXB/src/q.cpp"
late(){ { echo "int z() {"; for i in $( seq 1 "$1" ); do echo "    int v$i = 0;   // flux"; done; echo "    return 0;"; echo "}"; } >"$FIXB/src/z.cpp"; }
TASKB='--for=how does flux reach the frobnicator'
runb(){ local tag="$1"; shift; ( cd "$FIXB" || exit 1; "$BIN" "$FIXB" --no-cache "$@" </dev/null >"$TMP/$tag.out" 2>"$TMP/$tag.err" ); echo $? >"$TMP/$tag.rc"; }
for arm in B1:131:1 B2:130:0; do
    IFS=: read -r name nlate wantsat <<<"$arm"
    late "$nlate"
    runb "$name.g" --grep=flux
    if ! grep -q 'hits_capped="1"' "$TMP/$name.g.out"; then
        no "$name premise: --grep=flux did not reach the collection budget (hits_capped=\"1\" missing); the arm proves nothing"
        continue
    fi
    RIPWIRE_STATS=1 runb "$name.c" "$TASKB"
    sat="$( count "$name.c" saturated )"
    if [ "$( cat "$TMP/$name.c.rc" )" != 0 ]; then
        no "$name the capped call exited $( cat "$TMP/$name.c.rc" ): $( head -c 300 "$TMP/$name.c.err" )"
    elif grep -q '<qs t="frobnicator" n="1">' "$TMP/$name.c.out" && ! grep -q '<qs t="flux"' "$TMP/$name.c.out" && [ "${sat:-x}" = "$wantsat" ]; then
        ok "$name flux (budget reached, $(( 20 + nlate )) lines) dropped and frobnicator shown, saturated=$sat"
    else
        no "$name want no flux row, a frobnicator row and saturated=$wantsat: saturated='${sat:-none}' $( grep -o '<qs t="[^"]*" n="[^"]*"' "$TMP/$name.c.out" | tr '\n' ' ' )"
    fi
    runb "$name.cq" "$TASKB"
    if [ "$( count probe saturated )" != 0 ]; then   # the I1 probe: the uncapped switch took effect there or not at all
        printf '  INFO  %s identity: this binary compiles fault switches out (NDEBUG); it runs on the plain-flavour leg\n' "$name"
        continue
    fi
    RIPWIRE_FAULT_SCAN_UNCAPPED=1 runb "$name.u" "$TASKB"
    if [ "$( cat "$TMP/$name.cq.rc" )" = 0 ] && cmp -s "$TMP/$name.cq.out" "$TMP/$name.u.out" && cmp -s "$TMP/$name.cq.err" "$TMP/$name.u.err" \
       && cmp -s "$TMP/$name.cq.rc" "$TMP/$name.u.rc"; then
        ok "$name stdout + stderr + rc equal the uncapped path"
    else
        no "$name the capped answer differs from the uncapped one: $( diff "$TMP/$name.cq.out" "$TMP/$name.u.out" | head -5 )"
    fi
done

[ "$fail" = 0 ] && echo "qsitescapcheck: PASS" || echo "qsitescapcheck: FAIL"
exit "$fail"
