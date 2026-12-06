#!/usr/bin/env bash
# aroundslimcheck.sh — `--around=SYM` is the callers AND the callees of one definition in one answer (AROUND-SLIM, 2026-12-06).
#
# THE CONTRACT. At depth 1 the role="in" rows ARE the --callers=SYM rows and the role="out" rows ARE the --callees=SYM rows:
# the same symbols (n=) at the same definition lines (p=file:L; --around adds -E, the definition's last line). Nothing is
# re-derived — src/aroundpage.h calls the verbs' own callHierarchyRowsOf — so a drift here is a second definition of "who
# calls X" creeping in. Checked on every function of a fixture with a spread of fan-in and fan-out; the case count is printed
# and a run that compared nothing FAILS (a premise that saw zero cases proves nothing).
#
# Also pinned: p= carries L-E; --json serves the same rows; --around-fanout cuts each direction and in_next=/out_next= page
# the cut; depth 2 discloses itself (hop="2" rows, depth="2"); the page is well-formed and byte-stable across two runs.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "aroundslimcheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
FIX="$TMP/fix"; mkdir -p "$FIX"
cat > "$FIX/core.py" <<'EOF'
def leaf_a(x):
    return x + 1


def leaf_b(x):
    return x * 2


def mid(x):
    y = leaf_a(x)
    return leaf_b(y)


def hub(x):
    total = 0
    for f in (leaf_a, leaf_b):
        total += f(x)
    return mid(total) + leaf_a(total) + leaf_b(total)
EOF
cat > "$FIX/users.py" <<'EOF'
from core import hub, mid, leaf_a


def user_one():
    return hub(1)


def user_two():
    return hub(2) + mid(3)


def user_three():
    return leaf_a(4) + hub(5)


def top():
    return user_one() + user_two() + user_three()
EOF
cat > "$FIX/calc.cpp" <<'EOF'
static int sq( int x ) { return x * x; }
static int cube( int x ) { return x * sq( x ); }
int poly( int x )
{
    return sq( x ) + cube( x ) + 1;
}
int drive()
{
    return poly( 2 ) + poly( 3 ) + sq( 4 );
}
EOF

SYMS="leaf_a leaf_b mid hub user_one user_two user_three top sq cube poly drive"
# rows of one verb as sorted "role n=… p=file:L" lines (p= cut to file:L, so --around's -E does not count as a difference)
nocomment(){ perl -0pe 's/<!--.*?-->//gs'; }
rows(){ nocomment | grep -oE '<s [^>]*>' | sed -E 's/.* n="([^"]*)" p="([^":]*):([0-9]+)(-[0-9]+)?".*/\1 \2:\3/' | sort; }
cases=0; diffs=0
for s in $SYMS; do
    a="$( "$BIN" "$FIX" --around="$s" --no-cache 2>/dev/null )"
    c="$( "$BIN" "$FIX" --callers="$s" --no-cache 2>/dev/null | rows )"
    e="$( "$BIN" "$FIX" --callees="$s" --no-cache 2>/dev/null | rows )"
    ai="$( printf '%s' "$a" | nocomment | grep -oE '<s [^>]*role="in"[^>]*>' | rows )"
    ao="$( printf '%s' "$a" | nocomment | grep -oE '<s [^>]*role="out"[^>]*>' | rows )"
    if [ -z "$a" ]; then no "--around=$s printed nothing"; continue; fi
    cases=$(( cases + 1 ))
    if [ "$ai" != "$c" ]; then diffs=$(( diffs + 1 )); no "--around=$s role=in rows != --callers rows: [$( echo $ai )] vs [$( echo $c )]"; fi
    if [ "$ao" != "$e" ]; then diffs=$(( diffs + 1 )); no "--around=$s role=out rows != --callees rows: [$( echo $ao )] vs [$( echo $e )]"; fi
done
nonempty="$( for s in $SYMS; do "$BIN" "$FIX" --around="$s" --no-cache 2>/dev/null | nocomment | grep -oE '<s [^>]*role="(in|out)"' ; done | wc -l | tr -d ' ' )"
if [ "$cases" -ge 12 ] && [ "$nonempty" -ge 20 ] && [ "$diffs" -eq 0 ]; then
    ok "rows = callers ∪ callees on $cases symbols ($nonempty rows compared, role=in vs --callers, role=out vs --callees)"
else
    no "rows = callers ∪ callees: cases=$cases rows=$nonempty diffs=$diffs (needs >=12 cases, >=20 rows, 0 diffs)"
fi

A="$( "$BIN" "$FIX" --around=mid --no-cache 2>/dev/null )"
printf '%s' "$A" | grep -qE '<s [^>]*n="leaf_a" p="core.py:1-2" role="out"' && ok "p= carries file:L-E (leaf_a core.py:1-2)" || no "p= lacks L-E: $( printf '%s' "$A" | grep -oE '<s [^>]*leaf_a[^>]*>' | head -1 )"
printf '%s' "$A" | grep -qE '<around schema="ripwire.around/v2" of="mid" depth="1" fanout="32"' && ok "root names schema, of=, depth=, fanout=" || no "root: $( printf '%s' "$A" | grep -oE '<around [^>]*>' )"
printf '%s' "$A" | grep -qE ' act="read first: [^"]+"' && ok "act= names the rows to read first" || no "no act= on --around=mid"
printf '%s' "$A" | grep -q 'next="--around=mid --around-depth=2"' && ok "next= is the depth-2 call (a hop past depth 1 exists)" || no "next=: $( printf '%s' "$A" | grep -oE 'next="[^"]*"' )"
if command -v xmllint >/dev/null 2>&1; then
    printf '%s' "$A" | xmllint --noout - 2>/dev/null && ok "well-formed (xmllint)" || no "--around=mid is not well-formed XML"
fi
B="$( "$BIN" "$FIX" --around=mid --no-cache 2>/dev/null )"
[ "$A" = "$B" ] && ok "byte-stable across two runs" || no "--around=mid differs run to run"

J="$( "$BIN" "$FIX" --around=mid --json --no-cache 2>/dev/null )"
jn="$( printf '%s' "$J" | python3 -c 'import json,sys; d=json.load(sys.stdin); print(sorted((r["role"], r["n"], r["p"]) for r in d["rows"]) == sorted((r[2], r[0], r[1]) for r in __import__("re").findall(r"n=\"([^\"]*)\" p=\"([^\"]*)\" role=\"(in|out)\"", sys.argv[1])), len(d["rows"]))' "$A" 2>/dev/null )"
case "$jn" in "True "[1-9]*) ok "--json serves the same rows ($jn)";; *) no "--json rows differ from XML: $jn";; esac

F="$( "$BIN" "$FIX" --around=hub --around-fanout=1 --no-cache 2>/dev/null )"
fi_n="$( printf '%s' "$F" | grep -oE '<s [^>]*role="in"' | wc -l | tr -d ' ' )"
fo_n="$( printf '%s' "$F" | grep -oE '<s [^>]*role="out"' | wc -l | tr -d ' ' )"
if [ "$fi_n" = 1 ] && [ "$fo_n" = 1 ] && printf '%s' "$F" | grep -q 'in_next="--callers=hub --offset=1"' && printf '%s' "$F" | grep -q 'out_next="--callees=hub --offset=1"' && printf '%s' "$F" | grep -qE ' fanout_cut="[1-9]'; then
    ok "--around-fanout=1: one row per direction, in_next=/out_next= page the rest, fanout_cut= says so"
else
    no "--around-fanout=1: in=$fi_n out=$fo_n $( printf '%s' "$F" | grep -oE '<around [^>]*>' )"
fi

D="$( "$BIN" "$FIX" --around=mid --around-depth=2 --no-cache 2>/dev/null )"
if printf '%s' "$D" | grep -q ' depth="2"' && printf '%s' "$D" | grep -qE '<s [^>]*n="top"[^>]*role="in" hop="2"'; then
    ok "depth 2 is opt-in and discloses itself (depth=\"2\", hop=\"2\" on user_*→top)"
else
    no "--around-depth=2: $( printf '%s' "$D" | grep -oE '<s [^>]*hop="2"[^>]*>' | head -3 )"
fi
printf '%s' "$A" | grep -q ' hop=' && no "depth 1 carries hop= (it should be absent at hop 1)" || ok "depth 1 rows carry no hop="

[ "$fail" -eq 0 ] && echo "aroundslimcheck: PASS" || echo "aroundslimcheck: FAIL"
exit "$fail"
