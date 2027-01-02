#!/usr/bin/env bash
# qdverdictcheck.sh — DONE-VERDICT gate: the working-tree --quality-delta answer opens with ONE <verdict> row saying whether the
# change is done (src/verbs_quality.h qdDoneVerdict / emitQdDoneVerdictRow), folding the edit check of changed public signatures and
# test-gate's tests to run. Exit codes are untouched: 2 = gating=, else 0.
#
#   (b)  BLOCK: a preexisting function's ccx grows past the bar: v="block" gating= first="complexity lib.py:LINE", exit 2.
#   (wt) WARN, TESTS: a body edit to a function a test file calls, in a pytest project: v="warn" tests="1", next= the test's
#        pytest command, exit 0. (wt2) the same without pytest evidence: no run command is spelled, next="--test-gate".
#   (wc) WARN, CONTRACT: a Python function gains a parameter and its one caller keeps the old call: v="warn"
#        contract_changes="1" broken_callers="1" next="--edit-check=lib.py:api", exit 0.
#   (p)  PASS: a body edit no test reaches and no caller breaks: v="pass", no next=, exit 0.
#   (o)  ORDER: on every positive arm the verdict is the root's first child (before any <r> row).
#   (l)  LEGEND: the full legend defines <verdict> on a verdict answer; the compact legend reads v= on it.
#   (n1) NEGATIVE, CLEAN TREE: no <verdict> row and no verdict legend clause (a clean diff stays byte-minimal).
#   (n2) NEGATIVE, RANGE FORM and --json: no verdict.
#   PREMISE: the positive arms count the <verdict> rows they saw and FAIL on 0 (a vacuous arm is a FAIL).
# Usage: test/qdverdictcheck.sh [BIN]   (default build/ripwire). Red before DONE-VERDICT: every positive arm and (l).
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdverdictcheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0; seen=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qdverdictcheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )

# repo NAME — a fresh git repo under $TMP, its path on stdout
repo(){ local d="$TMP/$1"; mkdir -p "$d"; "${G[@]}" -C "$d" init -q; printf '%s' "$d"; }
commit(){ "${G[@]}" -C "$1" add -A && "${G[@]}" -C "$1" commit -qm "$2"; }
# qd DIR OUT [ARGS...] — run --quality-delta in DIR (full legend unless ARGS says otherwise), stdout to OUT, exit status to OUT.rc
qd(){ local d="$1" o="$2"; shift 2; ( cd "$d" && "$BIN" . --quality-delta "$@" > "$o" 2> "$o.err" ); echo $? > "$o.rc"; }
verdict(){ grep -oE '<verdict [^>]*/>' "$1" | head -1; }
attr(){ printf '%s' "$1" | sed -nE "s/.* $2=\"([^\"]*)\".*/\1/p"; }
# first child of <quality-delta ...>: the text right after the root's open tag must start with <verdict
first_child(){ sed -nE 's/.*<quality-delta [^>]*>(<[a-z-]+).*/\1/p' "$1" | head -1; }

# expect LABEL OUT RC V [ATTR=VALUE...] — the exit status, v=, and each named attribute ("-" = absent)
expect(){
    local label="$1" f="$2" rcwant="$3" vwant="$4"; shift 4
    local rc v row kv k want got bad=0
    rc="$( cat "$f.rc" )"; row="$( verdict "$f" )"
    if [ "$rc" != "$rcwant" ]; then no "($label) exit $rc, want $rcwant (stderr: $( head -c 300 "$f.err" ))"; return; fi
    if [ -z "$row" ]; then no "($label) PREMISE: saw 0 <verdict> rows (stdout head: $( head -c 200 "$f" | tail -c 120 ))"; return; fi
    seen=$(( seen + 1 ))
    v="$( attr "$row" v )"
    [ "$v" = "$vwant" ] || { no "($label) v=\"$v\", want \"$vwant\": $row"; bad=1; }
    for kv in "$@"; do
        k="${kv%%=*}"; want="${kv#*=}"; got="$( attr "$row" "$k" )"
        if [ "$want" = "-" ]; then [ -z "$got" ] || { no "($label) $k=\"$got\", want absent: $row"; bad=1; }
        else [ "$got" = "$want" ] || { no "($label) $k=\"$got\", want \"$want\": $row"; bad=1; }; fi
    done
    [ "$( first_child "$f" )" = "<verdict" ] || { no "($label) (o) the verdict is not the root's first child: $( first_child "$f" )"; bad=1; }
    [ "$bad" = 0 ] && ok "($label) exit $rc, $row (first child)"
}

# ── (b) BLOCK: grow a preexisting Python function far past the ccx bar ───────────────────────────────────────────────────
B="$( repo block )"
printf 'def grow(x):\n    return x\n\n\ndef other(y):\n    return y + 1\n' > "$B/lib.py"
commit "$B" base
{ printf 'def grow(x):\n    t = 0\n'; for k in $( seq 1 24 ); do printf '    if x == %d:\n        t += %d\n' "$k" "$k"; done
  printf '    return t\n\n\ndef other(y):\n    return y + 1\n'; } > "$B/lib.py"
qd "$B" "$TMP/b.out" --legend=full
expect b "$TMP/b.out" 2 block first="complexity lib.py:1" next=- tests=-
if grep -q '<verdict> is the first row' "$TMP/b.out"; then ok "(l) full legend defines <verdict>"; else no "(l) full legend lacks the <verdict> clause"; fi
qd "$B" "$TMP/bc.out" --legend=compact
if grep -q 'verdict v=: is the change done' "$TMP/bc.out"; then ok "(l) compact legend reads verdict v="
else no "(l) compact legend lacks verdict v= ($( head -c 300 "$TMP/bc.out" ))"; fi

# ── (wt) WARN, TESTS: a body edit to a function a test calls ─────────────────────────────────────────────────────────────
W="$( repo warntests )"; mkdir -p "$W/tests"
printf 'def helper(x):\n    return x + 1\n' > "$W/lib.py"
printf 'from lib import helper\n\n\ndef test_helper():\n    assert helper(1) == 2\n' > "$W/tests/test_lib.py"
commit "$W" base
printf 'def helper(x):\n    return x + 2\n' > "$W/lib.py"
qd "$W" "$TMP/wt2.out"
expect wt2 "$TMP/wt2.out" 0 warn tests=1 contract_changes=- next="--test-gate"
printf '[pytest]\n' > "$W/pytest.ini"
qd "$W" "$TMP/wt.out"
expect wt "$TMP/wt.out" 0 warn tests=1 contract_changes=-
nx="$( attr "$( verdict "$TMP/wt.out" )" next )"
case "$nx" in pytest*tests/test_lib.py*) ok "(wt) next= runs the reaching test: $nx" ;; *) no "(wt) next=\"$nx\" is not the pytest command for tests/test_lib.py" ;; esac

# ── (wc) WARN, CONTRACT: a Python function gains a parameter; its caller keeps one argument ────────────────────────────────
C="$( repo warncontract )"
printf 'def api(a):\n    return a + 1\n' > "$C/lib.py"
printf 'from lib import api\n\n\ndef run():\n    return api(1)\n' > "$C/app.py"
commit "$C" base
printf 'def api(a, b):\n    return a + b\n' > "$C/lib.py"
qd "$C" "$TMP/wc.out"
expect wc "$TMP/wc.out" 0 warn contract_changes=1 broken_callers=1 next="--edit-check=lib.py:api"

# ── (wk) WARN, PAST THE CAP: nine contract changes, eight compatible (a defaulted parameter), the ninth breaks its caller ─────
K="$( repo warncap )"
{ for n in a1 a2 a3 a4 a5 a6 a7 a8 z9; do printf 'def %s(p):\n    return p\n\n' "$n"; done; } > "$K/lib.py"
{ printf 'from lib import a1, a2, a3, a4, a5, a6, a7, a8, z9\n\n\ndef run():\n'; for n in a1 a2 a3 a4 a5 a6 a7 a8 z9; do printf '    %s(1)\n' "$n"; done; } > "$K/app.py"
commit "$K" base
{ for n in a1 a2 a3 a4 a5 a6 a7 a8; do printf 'def %s(p, q=None):\n    return p\n\n' "$n"; done; printf 'def z9(p, q):\n    return p\n'; } > "$K/lib.py"
qd "$K" "$TMP/wk.out"
wkrows="$( grep -o 'surface="contract-change"' "$TMP/wk.out" | wc -l | tr -d ' ' )"   # rows, not lines: the answer is one line
if [ "$wkrows" = 9 ]; then ok "(wk) PREMISE: 9 contract-change rows"
else no "(wk) PREMISE: $wkrows contract-change rows, want 9"; fi
# red before the fix: v="pass" contract_changes="8" broken_callers="0" (the ninth, broken, row was never checked)
expect wk "$TMP/wk.out" 0 warn contract_changes=8 broken_callers=0 contract_unchecked=1 next="--edit-check=lib.py:z9"

# ── (p) PASS: a body edit nothing tests and nothing calls ────────────────────────────────────────────────────────────────
P="$( repo pass )"
printf 'def lonely(x):\n    return x + 1\n' > "$P/lib.py"
commit "$P" base
printf 'def lonely(x):\n    return x + 3\n' > "$P/lib.py"
qd "$P" "$TMP/p.out"
expect p "$TMP/p.out" 0 pass tests=0 next=-

# ── (n1) NEGATIVE, CLEAN TREE / (n2) RANGE FORM and --json ───────────────────────────────────────────────────────────────
commit "$P" edit
qd "$P" "$TMP/n1.out" --legend=full
n1="$( grep -c '<verdict' "$TMP/n1.out" )"; n1l="$( grep -c 'is the first row' "$TMP/n1.out" )"
if [ "$( cat "$TMP/n1.out.rc" )" = 0 ] && [ "$n1" = 0 ] && [ "$n1l" = 0 ] && [ -s "$TMP/n1.out" ]; then
    ok "(n1) clean tree: no <verdict> row, no verdict legend clause ($( wc -c < "$TMP/n1.out" | tr -d ' ' ) B)"
else no "(n1) clean tree: rc=$( cat "$TMP/n1.out.rc" ) verdict rows=$n1 legend=$n1l"; fi
( cd "$P" && "$BIN" . --quality-delta=HEAD~1..HEAD > "$TMP/n2.out" 2> "$TMP/n2.out.err" ); n2rc=$?
( cd "$W" && "$BIN" . --quality-delta --json > "$TMP/n3.out" 2> "$TMP/n3.out.err" ); n3rc=$?
if [ "$n2rc" = 0 ] && [ -s "$TMP/n2.out" ] && ! grep -q '<verdict' "$TMP/n2.out"; then ok "(n2) range form: no verdict"
else no "(n2) range form: rc=$n2rc, verdict rows=$( grep -c '<verdict' "$TMP/n2.out" )"; fi
if [ "$n3rc" = 0 ] && [ -s "$TMP/n3.out" ] && ! grep -q 'verdict' "$TMP/n3.out"; then ok "(n2) --json: no verdict"
else no "(n2) --json: rc=$n3rc, verdict mentions=$( grep -c 'verdict' "$TMP/n3.out" )"; fi

if [ "$seen" -lt 6 ]; then no "PREMISE: saw $seen <verdict> rows over the 6 positive arms, want 6"; else ok "PREMISE: $seen <verdict> rows over the 6 positive arms"; fi
[ "$fail" = 0 ] && echo "qdverdictcheck: OK" || echo "qdverdictcheck: FAIL"
exit "$fail"
