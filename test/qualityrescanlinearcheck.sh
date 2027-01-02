#!/usr/bin/env bash
# qualityrescanlinearcheck.sh — the four rescan-from-start scans of src/quality.h that the 2026-11-28
# super-linear audit listed and this lane fixed are LINEAR in their driver input, not quadratic.
#
# WHY A COUNTER AND NOT A CLOCK. Every arm below reads an OPERATION COUNT out of the binary
# (RIPWIRE_TEST_QUALITY_SCAN_COUNTERS=1 -> one `ripwire: qscan …` line on stderr), never a wall-clock
# time. test/traceasanlinearcheck.sh times its arm because the defect it guards is a text parse with no
# natural counter; these four have one, and the host does not cooperate with the alternative — load
# average on the machine this lane was measured on ran 4 to 110 on 18 cores inside one afternoon, which
# moves a 4x step by more than a quadratic does. A count is exact, load-free and equal on every host, so
# these arms carry no slack for noise and need no medians, no reps and no runner: ONE run per size.
#
# THE FOUR DEFECTS, and the fix each arm guards:
#
#   row 3  defectSitesOf + enclosingDefOf.  A defect site's LINE NUMBER was
#          `std::count( src.begin(), src.begin() + st.startByte, '\n' )` — a rescan from the top of the
#          file PER SITE — and its OWNING DEFINITION was found by walking every def of the file, also per
#          site. Both are (sites of a file) x (size of that file). Now: the file's newline offsets once
#          plus a binary search per site, and the file's def spans once in a start-ordered table with a
#          running max-end that lets a query stop at nesting depth.
#          MEASURED, one generated 4,000-site file: 560,140,100 -> 337,798 byte-or-probe reads and
#          16,000,000 -> 7,999 span tests; 18.3% of the verb's instructions retired.
#
#   row 8  defectshape_kind::judge's defect-credit loop (qdkind_defectshape.h; appendDefectShapeRows then).  `find_if` over the GROWING `credited` vector per
#          distinct new site: N^2/2. Now a HashMap side-table beside the vector, which stays the ordered
#          truth because the row loop reads it in order and the probe mutates what it finds.
#          MEASURED, 16,000 new sites: 127,992,000 -> 16,000 compares; 1.65% of the verb.
#
#   row 9  appendSimilarArgsRows.  `find_if` over ALL regression rows of EVERY kind per similar-argument
#          key: runs x total regs. Now a key -> first-params-row side-table, built once.
#          MEASURED: 3,500,500 -> 1,000 compares at 1,000 perturbed definitions.
#
#   row 10 healDefectSites.  `std::find` over the growing `filledTo` vector per rename alias: aliases^2.
#          A pure membership test with no ordered consumer, so the vector itself became a HashSet.
#          MEASURED, 3,200 renamed files: 5,118,400 -> 3,200 compares.
#
# ARM SHAPE. Every ratio arm is paired with a POSITIVE TWIN that proves the scan RAN — a ratio over two
# zeros passes on code that never executes, and "must not print X" passes on unfixed code too. So each
# row checks (i) the counter is non-zero at BOTH sizes, (ii) the verb really emitted the rows that drive
# it, and only then (iii) the 4x-input / <=8x-work ratio. Arm (S) then self-tests the ratio RULE on the
# fixed numbers both sides actually measured, so a rule that cannot fail is caught here and not in review.
#
# MUTATION CONTROL. The commit that added the counter seam carries the instrument and NONE of the fixes,
# so it is this gate's negative control. Build it and run:
#     RIPWIRE_BIN=<base>/ripwire bash test/qualityrescanlinearcheck.sh
# B1, B2, C1, D1 and E1 must all FAIL there, and every other arm must still PASS (the fixes are
# rewrites, not capability changes). Recorded on that binary, 2026-11-29, by this gate's own arms:
#   B1  753,725 ->  12,299,600  (16.31x)        B2  22,500 -> 360,000  (16.00x)
#   C1   10,000 ->     160,000  (16.00x)        D1  12,630 -> 201,720  (15.97x)
#   E1    1,770 ->      28,680  (16.20x)
# All five are twice the 8x bar, so the bar has room for a slow machine and none for a quadratic. P1-P3,
# A1, A2 and every (S) row passed on that same run, which is what makes these five reds the DEFECT and
# not a broken harness.
#
# Usage:  bash test/qualityrescanlinearcheck.sh ./build/ripwire .
#         RIPWIRE_BIN=asan/ripwire bash test/qualityrescanlinearcheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # (E) runs `git init`: GIT_DIR and friends outrank `cd`, see test/gitenvhermeticcheck.sh
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qualityrescanlinearcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "qualityrescanlinearcheck: python3 required"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "qualityrescanlinearcheck: git required (row 10's aliases are git rename records)"; exit 2; }
echo "qualityrescanlinearcheck: BIN=$BIN"

CTR=RIPWIRE_TEST_QUALITY_SCAN_COUNTERS

# counterOf NAME ERRFILE -> the counter's value, or the empty string when the line does not carry it
counterOf(){ grep -ao "$1=[0-9]*" "$2" | head -1 | cut -d= -f2; }

# ratio LABEL SMALL BIG CAP -> PASS when BIG <= SMALL * CAP. Integer only; a zero SMALL is rejected by
# the positive twin that always runs first, never silently treated as "linear".
ratio(){ # $1 label, $2 small, $3 big, $4 cap
    if [ "$2" -le 0 ]; then no "$1: the 1x counter is $2 — the scan did not run, so the ratio means nothing"; return; fi
    if [ "$3" -le $(( $2 * $4 )) ]; then
        ok "$1: 4x input cost $2 -> $3 ($(( $3 * 100 / $2 ))%, cap $(( $4 * 100 ))%) — not quadratic"
    else
        no "$1: 4x input cost $2 -> $3 ($(( $3 * 100 / $2 ))%, over the $(( $4 * 100 ))% cap) — looks quadratic"
    fi
}

# ===================================================================================================
# (P) THE INSTRUMENT — readable under the variable, silent without it, and carrying every counter name.
#     A renamed or deleted counter would otherwise read as 0 through every arm below and pass.
# ===================================================================================================
echo "-- (P) the cost-counter seam"
mkdir -p "$TMP/p"
printf 'def only( a ):\n    return a\n' > "$TMP/p/x.py"
( cd "$TMP/p" && env "$CTR=1" "$BIN" . --quality-baseline --no-cache >/dev/null 2>"$TMP/p.on" )   # status: P1 fails when the qscan line is missing
( cd "$TMP/p" && "$BIN" . --quality-baseline --no-cache >/dev/null 2>"$TMP/p.off" ); P_OFF_RC=$?
if grep -aq 'ripwire: qscan ' "$TMP/p.on"; then
    ok "P1: a run under $CTR=1 emits the qscan line"
else
    no "P1: no qscan line under $CTR=1 — every arm below would read 0"; head -c 300 "$TMP/p.on"
fi
if [ "$P_OFF_RC" != 0 ]; then
    no "P2: the run without the variable failed (rc=$P_OFF_RC), so its silence proves nothing"
elif grep -aq 'ripwire: qscan ' "$TMP/p.off"; then
    no "P2: a run WITHOUT $CTR emitted the qscan line — the seam is not test-only"
else
    ok "P2: a run without the variable emits no qscan line"
fi
pmiss=
for name in defect_line_bytes defect_owner_defs rust_drop_defs defect_credit_cmp similar_row_cmp heal_filled_cmp near_move_cmp shrink_lcs_cells; do
    grep -aq "$name=" "$TMP/p.on" || pmiss="$pmiss $name"
done
if [ -z "$pmiss" ]; then
    ok "P3: the line carries all eight counter names"
else
    no "P3: the qscan line is missing:$pmiss — an arm reading one of those would read 0 and pass"
fi

# ===================================================================================================
# (A) CORRECTNESS — row 3's line numbers. The fix replaced a newline COUNT with a lookup in a newline
#     TABLE, so the one thing it could break is the number a row reports. `sites` is a CONCATENATION of
#     several scanner passes and is NOT sorted by offset, which is why the fix is a table and not a
#     running counter; A2 is the arm a running counter would fail.
# ===================================================================================================
echo "-- (A) a defect row still names its site's own line"
mkdir -p "$TMP/a"
# The sites are reported as NEW only against a baseline that predates the file, so the seed tree is
# baselined first and `sites.py` arrives after. Its three unchecked-status calls sit on lines 3, 6 and 9.
printf 'x = 1\n' > "$TMP/a/seed.py"
( cd "$TMP/a" && "$BIN" . --quality-baseline --no-cache >/dev/null 2>&1 ) || no "A: the seed --quality-baseline failed (rc=$?)"
python3 - "$TMP/a/sites.py" <<'PY'
import sys
L = ["import subprocess"]
for i in range(3):
    L.append("def f%d( a ):" % i)
    L.append('    subprocess.call( [ "true", "%d" ] )' % i)
    L.append("    return a")
open(sys.argv[1], "w").write("\n".join(L) + "\n")
PY
OUT_A="$( cd "$TMP/a" && "$BIN" . --quality-delta --no-cache --legend=compact 2>/dev/null )"   # status: rc 2 expected (new defect rows); A1 fails on an empty or crashed answer
LINES_A="$( printf '%s' "$OUT_A" | grep -o 'p="sites\.py:[0-9]*"' | grep -o '[0-9]*' | sort -n | uniq | tr '\n' ' ' )"
if printf '%s' "$OUT_A" | grep -q 'p="sites\.py:3"'; then
    ok "A1: the first site's row names line 3 (lines seen: $LINES_A)"
else
    no "A1: no row named sites.py:3 — lines seen: $LINES_A"; printf '%s\n' "$OUT_A" | head -c 600
fi
if printf '%s' "$OUT_A" | grep -q 'p="sites\.py:9"'; then
    ok "A2: the THIRD site's row names line 9, so later sites are not all numbered alike"
else
    no "A2: no row named sites.py:9 — lines seen: $LINES_A (a constant or running-counter line number)"
fi
# A3 (CR #868): A1/A2's three sites come from ONE scanner pass in rising offset order, so a running newline cursor
# numbers them right too. Here the passes disagree: scanPython runs format-arity BEFORE unchecked-status, and the
# format-arity site (f, line 10) sits BELOW the unchecked-status site (g, line 3), so `sites` holds a higher offset
# first. A cursor that only moves forward has passed line 3 when it reaches g's site; the table does not care.
mkdir -p "$TMP/a3"
printf 'x = 1\n' > "$TMP/a3/seed.py"
( cd "$TMP/a3" && "$BIN" . --quality-baseline --no-cache >/dev/null 2>&1 ) || no "A3: the seed --quality-baseline failed (rc=$?)"
cat > "$TMP/a3/mixed.py" <<'PY'
import subprocess
def g( a ):
    subprocess.call( [ "true" ] )
    return a
def h( a ):
    return a
def k( a ):
    return a
def f( a ):
    return "{} {}".format( a )
PY
OUT_A3="$( cd "$TMP/a3" && "$BIN" . --quality-delta --no-cache --legend=compact 2>/dev/null )"   # status: a format-arity row gates (rc 2); the A3_FMT premise below fails on an empty or crashed answer
A3_FMT="$( printf '%s' "$OUT_A3" | grep -c 'defect="format-arity"[^>]*p="mixed\.py:' )"
A3_UNC="$( printf '%s' "$OUT_A3" | grep -o 'defect="unchecked-status"[^>]*p="mixed\.py:[0-9]*"' | grep -o '[0-9]*"$' | tr -d '"' )"
if [ "$A3_FMT" -ge 1 ] && [ "${A3_UNC:-}" = 3 ]; then
    ok "A3: the later pass's lower-offset site (unchecked-status, after a format-arity site at line 10) names line 3"
else
    no "A3: format-arity rows=$A3_FMT, unchecked-status line=${A3_UNC:-none} (want >=1 and 3) — a later pass's lower offset is mis-numbered, or the fixture no longer fires"
    printf '%s\n' "$OUT_A3" | head -c 600
fi

# ===================================================================================================
# (B) ROW 3 — ONE generated file, 150 then 600 defect sites. The quadratic is per FILE (sites x file
#     bytes), so the ladder grows one file, never the file count.
# ===================================================================================================
echo "-- (B) row 3: one file, 150 -> 600 defect sites (4x)"
r3run(){ # $1 = site count -> writes "$TMP/r3.$1.err"
    local d="$TMP/r3_$1"
    rm -rf "$d"; mkdir -p "$d"
    python3 - "$d/big.py" "$1" <<'PY'
import sys
n = int(sys.argv[2])
L = ["import subprocess"]
for i in range(n):
    L.append("def f%d( a ):" % i)
    L.append('    subprocess.call( [ "true", "%d" ] )' % i)
    L.append("    return a")
open(sys.argv[1], "w").write("\n".join(L) + "\n")
PY
    ( cd "$d" && env "$CTR=1" "$BIN" . --quality-baseline --no-cache >/dev/null 2>"$TMP/r3.$1.err" )   # status: the B arms fail when a counter is missing
}
r3run 150; r3run 600
B_LB1=$( counterOf defect_line_bytes "$TMP/r3.150.err" ); B_LB4=$( counterOf defect_line_bytes "$TMP/r3.600.err" )
B_OD1=$( counterOf defect_owner_defs "$TMP/r3.150.err" ); B_OD4=$( counterOf defect_owner_defs "$TMP/r3.600.err" )
echo "     line_bytes ${B_LB1:-?} -> ${B_LB4:-?}   owner_defs ${B_OD1:-?} -> ${B_OD4:-?}"
if [ -n "${B_LB1:-}" ] && [ -n "${B_OD1:-}" ] && [ "${B_LB1:-0}" -gt 0 ] && [ "${B_OD1:-0}" -gt 0 ] \
   && [ "${B_LB4:-0}" -gt 0 ] && [ "${B_OD4:-0}" -gt 0 ]; then
    ok "B0: both row-3 counters are non-zero at both sizes — the pass ran on each"
    ratio "B1: row 3 line numbers (defect_line_bytes)" "$B_LB1" "$B_LB4" 8
    ratio "B2: row 3 owner lookup (defect_owner_defs)" "$B_OD1" "$B_OD4" 8
else
    no "B0: a row-3 counter is missing or zero (line_bytes ${B_LB1:-?}/${B_LB4:-?}, owner_defs ${B_OD1:-?}/${B_OD4:-?}) — the ratio arms would be vacuous"
fi

# ===================================================================================================
# (C) ROW 8 — 100 then 400 NEW files, each holding TWO unchecked-status sites of one function. Two sites
#     under one anchor and facet is what makes the probe HIT: a tree of all-distinct anchors leaves the
#     fixed counter at 0 on every probe, and an arm whose fixed reading is 0 cannot tell a working
#     side-table from a deleted counter.
# ===================================================================================================
echo "-- (C) row 8: 100 -> 400 new files (4x), two sites per anchor"
r8run(){ # $1 = file count
    local d="$TMP/r8_$1"
    rm -rf "$d"; mkdir -p "$d"
    printf 'x = 1\n' > "$d/seed.py"
    ( cd "$d" && "$BIN" . --quality-baseline --no-cache >/dev/null 2>&1 )
    mkdir -p "$d/pkg"
    python3 - "$d/pkg" "$1" <<'PY'
import sys, os
n = int(sys.argv[2])
for k in range(n):
    L = ["import subprocess"]
    L.append("def g%d( a ):" % k)
    L.append('    subprocess.call( [ "true", "one" ] )')
    L.append('    subprocess.call( [ "true", "two" ] )')
    L.append("    return a")
    open(os.path.join(sys.argv[1], "m%05d.py" % k), "w").write("\n".join(L) + "\n")
PY
    ( cd "$d" && env "$CTR=1" "$BIN" . --quality-delta --no-cache --legend=compact >"$TMP/r8.$1.out" 2>"$TMP/r8.$1.err" )
}
r8run 100; r8run 400
C_1=$( counterOf defect_credit_cmp "$TMP/r8.100.err" ); C_4=$( counterOf defect_credit_cmp "$TMP/r8.400.err" )
C_ROWS=$( grep -ao 'kind="defect-shape"' "$TMP/r8.400.out" | wc -l | tr -d ' ' )
echo "     credit_cmp ${C_1:-?} -> ${C_4:-?}   defect-shape rows at 4x: $C_ROWS"
if [ "${C_ROWS:-0}" -gt 0 ]; then
    ok "C0: the 4x delta really reported $C_ROWS defect-shape rows — the credit loop ran"
else
    no "C0: the 4x delta reported no defect-shape row, so the credit loop never ran"
fi
if [ -n "${C_1:-}" ] && [ "${C_1:-0}" -gt 0 ] && [ "${C_4:-0}" -gt 0 ]; then
    ok "C0b: defect_credit_cmp is non-zero at both sizes"
    ratio "C1: row 8 defect credit (defect_credit_cmp)" "$C_1" "$C_4" 8
else
    no "C0b: defect_credit_cmp is missing or zero (${C_1:-?}/${C_4:-?}) — C1 would be vacuous"
fi

# ===================================================================================================
# (D) ROW 9 — 60 then 240 new C++ definitions with a 4-long same-typed parameter run, ALONGSIDE the
#     dead-code and defect rows the same files produce. The quadratic is runs x TOTAL regs, so a fixture
#     with no other rows measures nothing: the Python half of the perturbation is what fills `regs`.
# ===================================================================================================
echo "-- (D) row 9: 60 -> 240 similar-argument definitions (4x), with other rows present"
r9run(){ # $1 = definition count
    local d="$TMP/r9_$1"
    rm -rf "$d"; mkdir -p "$d"
    printf 'int seed( int q ) { return q; }\n' > "$d/seed.cpp"
    ( cd "$d" && "$BIN" . --quality-baseline --no-cache >/dev/null 2>&1 )
    python3 - "$d" "$1" <<'PY'
import sys, os
d, n = sys.argv[1], int(sys.argv[2])
py = ["import subprocess"]
for i in range(n):
    py.append("def pert_py_%d( a ):" % i)
    py.append('    subprocess.call( [ "true", "%d" ] )' % i)
    py.append("    return a")
open(os.path.join(d, "zz_perturb.py"), "w").write("\n".join(py) + "\n")
cpp = ["#include <cstdio>"]
for i in range(n):
    cpp.append("int widened_%d( int alpha, int beta, int gamma, int delta )" % i)
    cpp.append("{")
    cpp.append('    printf( "%d\\n", alpha );')
    cpp.append("    return alpha + beta + gamma + delta;")
    cpp.append("}")
open(os.path.join(d, "zz_perturb.cpp"), "w").write("\n".join(cpp) + "\n")
PY
    ( cd "$d" && env "$CTR=1" "$BIN" . --quality-delta --no-cache --legend=compact >"$TMP/r9.$1.out" 2>"$TMP/r9.$1.err" )
}
r9run 60; r9run 240
D_1=$( counterOf similar_row_cmp "$TMP/r9.60.err" ); D_4=$( counterOf similar_row_cmp "$TMP/r9.240.err" )
D_ROWS=$( grep -ao 'kind="params"' "$TMP/r9.240.out" | wc -l | tr -d ' ' )
echo "     similar_row_cmp ${D_1:-?} -> ${D_4:-?}   params rows at 4x: $D_ROWS"
if [ "${D_ROWS:-0}" -gt 0 ]; then
    ok "D0: the 4x delta really reported $D_ROWS params rows — the similar-args loop ran"
else
    no "D0: the 4x delta reported no params row, so the similar-args loop never ran"
fi
if [ -n "${D_1:-}" ] && [ "${D_1:-0}" -gt 0 ] && [ "${D_4:-0}" -gt 0 ]; then
    ok "D0b: similar_row_cmp is non-zero at both sizes"
    ratio "D1: row 9 similar-args probe (similar_row_cmp)" "$D_1" "$D_4" 8
else
    no "D0b: similar_row_cmp is missing or zero (${D_1:-?}/${D_4:-?}) — D1 would be vacuous"
fi

# ===================================================================================================
# (E) ROW 10 — 60 then 240 files renamed with `git mv` and LEFT UNCOMMITTED. The sidecar baseline is
#     HEAD's, so healIdentity reads gitUncommittedRenameMap: a COMMITTED rename yields no alias at all
#     and this whole row goes unmeasured (it cost this lane two drivers to find that out).
# ===================================================================================================
echo "-- (E) row 10: 60 -> 240 uncommitted git renames (4x)"
r10run(){ # $1 = file count
    local d="$TMP/r10_$1"
    rm -rf "$d"; mkdir -p "$d/pkg"
    (
        cd "$d" || exit 2
        git init -q . && git config user.email gate@example.invalid && git config user.name gate || exit 2
        python3 - "$d/pkg" "$1" <<'PY'
import sys, os
n = int(sys.argv[2])
for k in range(n):
    L = ["import subprocess",
         "def fn%d( a, b ):" % k,
         '    subprocess.call( [ "true", "%d" ] )' % k,
         "    t = a + b + %d" % k,
         "    return t * 2"]
    open(os.path.join(sys.argv[1], "m%05d.py" % k), "w").write("\n".join(L) + "\n")
PY
        git add -A && git commit -qm init || exit 2
        "$BIN" . --quality-baseline --no-cache >/dev/null 2>&1
        cd "$d/pkg" && for f in m*.py; do git mv -f "$f" "r_$f"; done
        cd "$d" && env "$CTR=1" "$BIN" . --quality-delta --no-cache --legend=compact >"$TMP/r10.$1.out" 2>"$TMP/r10.$1.err"
    )
}
r10run 60; r10run 240
E_1=$( counterOf heal_filled_cmp "$TMP/r10.60.err" ); E_4=$( counterOf heal_filled_cmp "$TMP/r10.240.err" )
echo "     heal_filled_cmp ${E_1:-?} -> ${E_4:-?}"
if [ -n "${E_1:-}" ] && [ "${E_1:-0}" -gt 0 ] && [ "${E_4:-0}" -gt 0 ]; then
    ok "E0: heal_filled_cmp is non-zero at both sizes — the rename aliases reached healDefectSites"
    ratio "E1: row 10 rename heal (heal_filled_cmp)" "$E_1" "$E_4" 8
else
    no "E0: heal_filled_cmp is missing or zero (${E_1:-?}/${E_4:-?}) — the git rename produced no alias, so E1 would be vacuous"
fi

# ===================================================================================================
# (S) THE RULE ITSELF, on the fixed numbers both sides actually measured. No binary, no timing: this is
#     the arm that proves an 8x cap can FAIL, so a reviewer does not have to take the mutation control
#     on trust. Every "want=fail" pair below is a reading from the instrument-only binary.
# ===================================================================================================
echo "-- (S) the 4x/8x rule self-test on recorded numbers"
sn=0
s(){ # $1 label, $2 small, $3 big, $4 want(pass|fail)
    local got=pass out
    out="$( ratio "x" "$2" "$3" 8 )"
    case "$out" in *"  FAIL  "*) got=fail ;; esac
    sn=$(( sn + 1 ))
    if [ "$got" = "$4" ]; then ok "S: $1 -> the rule says $got"; else no "S: $1 -> the rule said $got, wanted $4"; fi
}
s "row 3 line numbers, unfixed (2,111,975 -> 34,292,600)"        2111975   34292600  fail
s "row 3 line numbers, fixed (19,548 -> 80,798)"                 19548     80798     pass
s "row 3 owner lookup, unfixed (62,500 -> 1,000,000)"            62500     1000000   fail
s "row 3 owner lookup, fixed (499 -> 1,999)"                     499       1999      pass
s "row 8 credit, unfixed (7,998,000 -> 127,992,000)"             7998000   127992000 fail
s "row 9 similar-args, unfixed (218,875 -> 3,500,500)"           218875    3500500   fail
s "row 9 similar-args, fixed (250 -> 1,000)"                     250       1000      pass
s "row 10 rename heal, unfixed (19,900 -> 319,600)"              19900     319600    fail
s "row 10 rename heal, fixed (200 -> 800)"                       200       800       pass
s "a 1x counter of 0 is never read as linear"                    0         0         fail
[ "$sn" = 10 ] || no "S: expected 10 rule self-tests, ran $sn"

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"
