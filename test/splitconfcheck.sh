#!/usr/bin/env bash
# splitconfcheck.sh — #672: a prov="split" row says how good the guess was, as conf=.
#
# WHY. Every arm of a split call carries a weight the reader never saw. Per call site the resolver computes
#   conf = tierConf x deboosts / k
# (tierConf 1.0 same file, 0.5 same directory, 0.2 global; x0.1 for a name with 16+ definitions; k = the real targets on the
# rung). An edge's weight is the mean of conf over the sites that drew it, times sqrt(nref), capped at 8. Before #672 a two-way
# pick between overloads in the caller's own file and a seventeen-way pick over a common name printed the same prov="split".
#
# THE ATTRIBUTE. conf= is the per-edge mean confSum / nref, before sqrt(nref) and the cap: the number the edge weight already
# reads, kept. Two significant digits, never an exponent. It rides ONLY beside prov="split", so a row without a split and a
# corpus without one keep their bytes. A mixed edge (drawn by a unique site and a split site) reports the blended mean, the
# one the weight uses. A merged x=N row carries the minimum over the edges it stands for.
#
# HAND-COMPUTED VALUES
#   test/attribmultideffix/cpp  PutInt -> Fmt::put, two overloads in the caller's own file: 1.0 / 2           = 0.5
#   test/splitconffix/near      near -> twin, two arms in the same directory:                 0.5 / 2           = 0.25
#                               (far/t3.py's twin is off the rung: not an arm, so k stays 2)
#   test/splitconffix/three     trio_caller -> trio, three same-directory arms:               0.5 / 3 = 0.1667  -> 0.17
#   test/splitconffix/wide      fan -> many, 17 arms of a name with 16+ definitions:          0.5 x 0.1 / 17 = 0.00294 -> 0.0029
#   test/attribmultideffix/cpp  ParseDefault -> Normalize, two overloads in util.cc beside parser.cc: 0.5 / 2 = 0.25
#   test/splitconffix/zero      two_globs -> TestClient::new, two glob imports: one arm 0.5, the other FE-B's listed-not-weighted
#                               candidate at weight 0. A mean of 0 prints NO conf= (#1101 review, joyful): the formula never
#                               gives 0, so "0" read as "this edge is false". via="name" already says how it was matched.
#
# ARMS
#   M  the map's <c> rows carry the values above, conf= right after prov="split" (M1-M4); every conf= in an answer sits on a
#      prov="split" row (M5); a corpus with no split prints no conf= at all (M6)
#   C  --callees rows carry it, XML and JSON (C1, C2)
#   F  --for <calls> rows carry it beside prov="split" (F1)
#   J  the map's JSON twin carries "conf" right after "prov":"split" (J1)
#   L  every answer above that prints conf= defines it in its own legend, full and compact (L1)
#   Z  a zero mean prints no conf=: the merged x=2 row whose lowest arm is 0 (Z1), the JSON twin keeps the 0.5 arm and drops the
#      0 one (Z2), and no answer in this gate prints conf="0" or "conf":0 anywhere (Z3)
#   K  --format=columnar has no conf column, so its legend does not define conf= (K1; #1101 review, CodeRabbit)
#   S  a --max-tokens map sheds conf=: no conf= on a row or in the legend, shed="conf" on the root, defined in its own legend
#      (S1-S3); the JSON twin drops "conf" and says "shed":"conf" (S4); a corpus with no split sheds nothing (S5). Budget rule
#      (#1101 review, joyful): when a budget binds, optional attributes go before answer rows, and conf= is a ranking hint
#   N  an answer whose split row prints no conf= still says why in its legend: "listed by name, never weighted" (N1, full and
#      compact; #1101 review, joyful: so the phrase is not dropped later)
#   D  determinism: two runs, byte-identical and non-empty (D1)
#   Every run checks the binary's exit status: an answer that crashed to empty output fails here, never passes an absence arm.
#
# THE SIZE LEDGER is not here: the conf= reading is a present-only legend clause, so the legend byte gates (compactlegendcheck,
# graphlegendbudgetcheck) bill it, and test/legend_over_target.tsv registers it where it takes an answer past its pin.
#
# Usage:  RIPWIRE_BIN=build/ripwire bash test/splitconfcheck.sh   |   RIPWIRE_BIN=asan/ripwire bash ...
set -u
export RIPWIRE_NO_CORE_LEGEND=1   # read each answer's whole legend (test/corelegendcheck.sh pins the core one)
export RIPWIRE_NO_ROWLINES=1      # --for rows as elements (test/rowlinescheck.sh pins the line form)
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
CPP="$ROOT/test/attribmultideffix/cpp"
FIX="$ROOT/test/splitconffix"
CLEAN="$ROOT/test/archmetricsfix"
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
say(){ if [ "$1" = 0 ]; then ok "$2"; else no "$3"; fi; }

echo "splitconfcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN"; exit 1; }

# run NAME ROOT ARGS... — one answer into $DIR/NAME.out
run(){
    local n="$1" r="$2" rc; shift 2
    ( cd "$r" && "$BIN" . --no-cache "$@" ) >"$DIR/$n.out" 2>"$DIR/$n.err"; rc=$?
    [ "$rc" = 0 ] && [ -s "$DIR/$n.out" ] || no "[run] $n: exit $rc, $( wc -c <"$DIR/$n.out" | tr -d ' ' ) B of output ($*)"
}
# has NAME NEEDLE MSG — the answer holds the literal needle
has(){ if grep -qF -- "$2" "$DIR/$1.out"; then ok "$3"; else no "$3 (missing: $2)"; fi; }
# count NAME NEEDLE
count(){ grep -oF -- "$2" "$DIR/$1.out" | wc -l | tr -d ' '; }

echo "(M) the map's <c> rows"
run m_cpp "$CPP" --legend=full
run m_fix "$FIX" --legend=full
has m_cpp '<s t="fn" n="PutInt" amb="1" k="0.0115"><c n="put" prov="split" conf="0.5"/><c n="put" prov="split" conf="0.5"/>' \
    "[M1] PutInt's two same-file arms read conf=\"0.5\""
has m_fix '<c n="twin" prov="split" conf="0.25" via="name" x="2"/>' "[M2] near's merged two-arm row reads conf=\"0.25\""
has m_fix '<c n="trio" prov="split" conf="0.17" via="name" x="3"/>' "[M3] trio_caller's three arms read conf=\"0.17\" (two significant digits)"
has m_fix '<c n="many" prov="split" conf="0.0029" via="name" x="17"/>' "[M4] fan's seventeen deboosted arms read conf=\"0.0029\", not an exponent"
for n in m_cpp m_fix; do
    a="$( count $n 'conf="' )"; b="$( count $n 'prov="split" conf="' )"
    [ "$a" -ge 1 ] && [ "$a" = "$b" ]; say $? "[M5] $n: every conf= ($a) sits right after prov=\"split\"" "[M5] $n: $a conf= but $b after prov=\"split\""
done
run m_clean "$CLEAN" --legend=full
[ -s "$DIR/m_clean.out" ] && ! grep -q 'conf=' "$DIR/m_clean.out"; say $? "[M6] a corpus with no split prints no conf= (row or legend)" "[M6] conf= printed on a corpus with no split"

echo "(Z) a zero mean prints no conf="
has m_fix '<c n="new" prov="split" via="name" x="2"/>' "[Z1] two_globs' merged row, lowest arm 0, prints prov=\"split\" with no conf="
run z_j "$FIX/zero" --json
[ "$( count z_j '"prov":"split","conf":0.5' )" = 1 ] && ! grep -qE '"conf":0[,}]' "$DIR/z_j.out"
say $? "[Z2] map --json: the 0.5 arm keeps \"conf\":0.5, the weight-0 arm has no \"conf\"" "[Z2] map --json: zero arm still prints \"conf\":0 (or the 0.5 arm lost it)"

echo "(K) --format=columnar"
run k_col "$CPP" --callees=PutInt --format=columnar --legend=full
! grep -q 'conf=' "$DIR/k_col.out"; say $? "[K1] columnar --callees=PutInt: no conf column, and its legend does not define conf=" "[K1] columnar answer mentions conf= with no conf column"

echo "(C) --callees"
run c_put "$CPP" --callees=PutInt --legend=full
[ "$( count c_put 'prov="split" conf="0.5"/>' )" = 2 ]; say $? "[C1] --callees=PutInt: both put rows read prov=\"split\" conf=\"0.5\"" "[C1] --callees=PutInt rows lack conf=\"0.5\""
run c_putj "$CPP" --callees=PutInt --json
[ "$( count c_putj '"prov":"split","conf":0.5' )" = 2 ]; say $? "[C2] --callees=PutInt --json: \"prov\":\"split\",\"conf\":0.5 on both rows" "[C2] JSON rows lack \"conf\":0.5"

echo "(F) --for <calls>"
run f_pd "$CPP" --for=ParseDefault --legend=full
[ "$( count f_pd 'p="util.cc" prov="split" conf="0.25">' )" -ge 2 ]; say $? "[F1] --for=ParseDefault: the Normalize arms read prov=\"split\" conf=\"0.25\"" "[F1] --for=ParseDefault Normalize arms lack conf=\"0.25\""

echo "(J) the map's JSON"
run j_cpp "$CPP" --json
[ "$( count j_cpp '"prov":"split","conf":0.5' )" -ge 2 ]; say $? "[J1] map --json: \"prov\":\"split\",\"conf\":0.5 on PutInt's arms" "[J1] map --json lacks \"conf\":0.5"

echo "(L) the answer's own legend defines conf="
for lg in full compact; do
    run l_map_$lg "$FIX" --legend=$lg
    run l_cal_$lg "$CPP" --callees=PutInt --legend=$lg
    run l_for_$lg "$CPP" --for=ParseDefault --legend=$lg
    for n in l_map_$lg l_cal_$lg l_for_$lg; do
        rows="$( count $n 'conf="' )"
        python3 -c 'import re,sys; d=open(sys.argv[1]).read(); head="".join(re.findall(r"<!--.*?-->",d,re.S)); sys.exit(0 if re.search(r"(^|[ (,;])conf=",head) else 1)' "$DIR/$n.out"
        rc=$?
        [ "$rows" -ge 1 ] && [ "$rc" = 0 ]; say $? "[L1] $n: $rows conf= row(s), and its legend defines conf=" "[L1] $n: rows=$rows legend-defines=$(( 1 - rc ))"
    done
done

echo "(S) a --max-tokens map sheds conf="
run s_cpp "$CPP" --max-tokens=4000 --legend=full
has s_cpp 'prov="split"' "[S0] premise: the --max-tokens=4000 map still prints PutInt's prov=\"split\" rows"
! grep -q 'conf=' "$DIR/s_cpp.out"; say $? "[S1] --max-tokens map: no conf= on any row or in the legend" "[S1] --max-tokens map still prints conf="
python3 -c 'import re,sys; d=open(sys.argv[1]).read(); r=re.search(r"<r [^>]*>",d); sys.exit(0 if r and " shed=\"conf\"" in r.group(0) else 1)' "$DIR/s_cpp.out"
say $? "[S2] --max-tokens map: the <r> root carries shed=\"conf\"" "[S2] --max-tokens map root lacks shed=\"conf\""
python3 -c 'import re,sys; d=open(sys.argv[1]).read(); head="".join(re.findall(r"<!--.*?-->",d,re.S)); sys.exit(0 if re.search(r"(^|[ (,;])shed=",head) else 1)' "$DIR/s_cpp.out"
say $? "[S3] --max-tokens map: its own legend defines shed=" "[S3] --max-tokens map prints shed= with no definition"
run s_cppj "$CPP" --max-tokens=4000 --json
[ "$( count s_cppj '"prov":"split"' )" -ge 2 ] && ! grep -q '"conf":' "$DIR/s_cppj.out" && grep -qF '"shed":"conf"' "$DIR/s_cppj.out"
say $? "[S4] --max-tokens --json: split rows without \"conf\", and \"shed\":\"conf\"" "[S4] --max-tokens --json kept \"conf\" or lacks \"shed\":\"conf\""
run s_clean "$CLEAN" --max-tokens=4000 --legend=full
! grep -q 'shed=' "$DIR/s_clean.out"; say $? "[S5] a --max-tokens map of a corpus with no split sheds nothing" "[S5] shed= printed on a corpus with no split"

echo "(N) a split row without conf= still has its reading"
for lg in full compact; do
    run n_zero_$lg "$FIX/zero" --legend=$lg
    python3 -c 'import re,sys; d=open(sys.argv[1]).read(); head="".join(re.findall(r"<!--.*?-->",d,re.S)); sys.exit(0 if re.search(r"listed[ -]by[ -]name,[ -]?never[ -]weighted",head) and "<c n=\"new\" prov=\"split\" via=\"name\"" in d else 1)' "$DIR/n_zero_$lg.out"
    say $? "[N1] $lg: the conf-less split row's legend reads \"listed by name, never weighted\"" "[N1] $lg: the conf-less split row's legend lost \"listed by name, never weighted\""
done

echo "(D) determinism"
run d1 "$FIX"; run d2 "$FIX"
[ -s "$DIR/d1.out" ] && cmp -s "$DIR/d1.out" "$DIR/d2.out"; say $? "[D1] two runs of the map are byte-identical (and non-empty)" "[D1] two runs differ, or printed nothing"

echo "(Z3) no answer above prints a zero conf"
z3="$( cat "$DIR"/*.out | grep -cE 'conf="0"|"conf":0[,}]' )"
[ "$z3" = 0 ]; say $? "[Z3] no conf=\"0\" / \"conf\":0 in any answer this gate ran" "[Z3] $z3 line(s) still print a zero conf"

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
