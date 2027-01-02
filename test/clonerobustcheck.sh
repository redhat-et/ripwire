#!/usr/bin/env bash
# clonerobustcheck.sh — transform robustness of --clones: a semantics-preserving rewrite of a function must not hide it
# from its original (research plan 2026-12-18, Q10; 21 of 25 detector-dataset pairs lose >= 10 F1 under such rewrites,
# arXiv 2606.25272).
#
# Fixtures: test/clonerobustfix/<lang>/<case>/ hold one ORIGINAL body and one rewritten copy, each case in its own directory
# so a pair can only be found directly (a union-find group through a third member would hide a missed pair).
# Languages: py, cpp, java, go. Cases:
#   rename    every local, parameter and the function name renamed          -> type 2 (the normalized stream is unchanged)
#   reformat  whitespace, brace style, comments, line breaks, `\` continuation -> type 2 (likewise)
#   kwrename  a local renamed onto a word another language reserves (match, ref, self, type) -> type 2
#   reorder   two independent statements swapped                            -> found (type 2 or 3)
#   extract   a sub-expression pulled into a new local                      -> found
#   ifswap    if/else branches swapped under the negated condition          -> found
#   combined  rename + reorder + extract + ifswap + reformat at once         -> found
#   kwsmall   (py) a 29-token body, kwrename's rewrite: above the exact floor (18), below the gapped one (40) -> type 2
#   neg       CONTROL: a different function of similar size                  -> NOT found (the gate is not vacuous)
# The premise at the end checks this set BY NAME: every language's eight cases plus py/kwsmall must have run to a verdict.
#
# Red before the 2026-12-18 fix: py/reformat (the `\` continuation was a token, so a reformat scored type 3 at 0.99),
# py/kwrename and py/kwsmall (`match`/`type` kept verbatim: type 3, and the small pair lost), cpp/kwrename and
# go/kwrename (`match`/`ref`/`self` kept verbatim: the pair is not found at all).
# The similarity of every found type-3 pair is printed: it is the margin over the 0.80 bar (kType3MinSimilarity).
#
# Usage: test/clonerobustcheck.sh [BIN]   (default build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" clonerobustcheck   # a binary that cannot run fails every arm: stop before them
FIX="$ROOT/test/clonerobustfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "clonerobustcheck: BIN=$BIN"

# PREMISE: every case directory holds exactly two code files, so a group of n="2" is the pair and nothing else.
cases=0
ran=" "   # every case that was run to a verdict, so the expected set below is checked by NAME, not by a count
for dir in "$FIX"/*/*/; do
    rel="${dir#"$FIX"/}"; rel="${rel%/}"
    n="$( find "$dir" -type f | wc -l | tr -d ' ' )"
    [ "$n" = "2" ] || { no "$rel: premise: $n files, expected 2"; continue; }
    cases=$(( cases + 1 ))
    work="$TMP/w/$rel"; mkdir -p "$work"; cp "$dir"/* "$work"/
    out="$( "$BIN" "$work" --clones 2>/dev/null )"; rc=$?
    [ "$rc" = "0" ] || { no "$rel: --clones exited $rc"; continue; }
    group="$( printf '%s' "$out" | grep -o '<group type="[^"]*"[^>]*>' | head -1 )"
    type="$( printf '%s' "$group" | sed -n 's/.*type="\([^"]*\)".*/\1/p' )"
    sim="$( printf '%s' "$group" | sed -n 's/.*similarity="\([^"]*\)".*/\1/p' )"
    ran="$ran$rel "
    case="${rel#*/}"
    case "$case" in
        neg)
            if [ -z "$group" ]; then ok "$rel: control not reported"; else no "$rel: control reported as a clone: $group"; fi ;;
        rename|reformat|kwrename|kwsmall)
            if [ "$type" = "2" ]; then ok "$rel: type 2"; else no "$rel: expected type 2, got ${group:-no group}"; fi ;;
        *)
            if [ -n "$group" ]; then ok "$rel: found, type $type${sim:+ similarity $sim}"; else no "$rel: pair not found"; fi ;;
    esac
done
# PREMISE: the fixture tree was read — every expected case BY NAME (4 languages x 8 shared cases, neg among them, + py's kwsmall = 33).
# A count floor let a lost directory pass quietly: with all four neg controls gone, 29 cases remained and the old `-ge 29` held, so
# the gate went green without running a single negative control (CodeRabbit on #1072).
missing=""
for want in py/kwsmall $( for lang in py cpp java go; do for c in rename reformat kwrename reorder extract ifswap combined neg; do printf '%s/%s ' "$lang" "$c"; done; done ); do
    case "$ran" in *" $want "*) ;; *) missing="$missing $want" ;; esac
done
if [ -z "$missing" ]; then ok "premise: all 33 expected cases ran ($cases read)"; else no "premise: expected case(s) not run:$missing"; fi

if [ "$fail" -eq 0 ]; then echo "clonerobustcheck: PASS"; exit 0; fi
echo "clonerobustcheck: FAIL"; exit 1
