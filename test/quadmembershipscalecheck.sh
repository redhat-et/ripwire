#!/usr/bin/env bash
# quadmembershipscalecheck.sh — the two LINEAR-MEMBERSHIP conversions of the 2026-11-28 super-linear audit
# (its rows 12 and 13) are linear in their own input, and answer exactly what the nested scans answered.
#
# THE TWO DEFECTS. Both were a nested scan whose inner loop asked a MEMBERSHIP question over a container the
# file fills:
#
#   row 12  src/ingest_jsimports.h captureJsRebindFacts — for every rebinding WRITE, scan ALL the file's
#           declarations for the innermost one enclosing the write, then scan them ALL AGAIN for whether that
#           declaration already pinned a definition. writes x decls, twice. A hand-written module has a
#           handful of each; a MINIFIED BUNDLE has thousands. Measured on angular's in-tree 2.8 MB
#           .github/actions/deploy-docs-site/main.js: 1,930 writes x 6,671 declarations = 20.4 M inner
#           iterations, 3.0% of that run's retired instructions.
#   row 13  src/ingest_binds.h bindsFinalize — the L3 clobber sweep asked "does this var have a recognizable
#           fn binding anywhere in this file?" by scanning the whole positive list per candidate.
#           fnUnk x fnPos. Measured on cpython's generated Python/executor_cases.c.h (1.04 MB, in tree):
#           1,890 x 2,613 = 3.9 M inner iterations, 1.6% of that run's retired instructions.
#
# THE FIXES. Row 12 groups the declarations by NAME once (both scans open on `d.name == w.name`) and reads
# one bucket per write — writes x decls became writes + decls. The bucket is a LIST in the walk's order, not
# a set: the pick is the innermost enclosing declaration, an order-dependent choice whose ties are broken by
# node start byte, so membership alone would be the wrong answer (arm A4 is that half). Row 13 builds one
# HashSet of the sweep's positives — there nothing reads WHICH positive answered, so a set is exactly the
# question.
#
# WHY A NEW SCALING GATE. test/childwalkscalecheck.sh, padscalecheck.sh and preprocdeadscalecheck.sh all
# measure tree-sitter CHILD WALKS over a flooded node list. Neither site here walks a tree: both are
# post-walk resolutions over the FACTS one file produced, and no fixture that floods comments or children
# reaches either. These fixtures flood the fact lists instead.
#
# THE JS FIXTURE SPELLS ONE `let` PER NAME, DELIBERATELY. A single `let a0,a1,…,aN;` — the shape real
# minified code uses — makes this same walk pay a SECOND, unrelated super-linear cost: the per-declarator
# `kinds.hasChild( statement, JsK::KwConst, … )` const-ness test rescans that one declaration's whole child
# list, so the walk costs O(declarators^2) per declaration. Measured on the FIXED binary with N = 8,000
# names held constant and the declarators per `let` swept: 0.13 s at 1, 0.19 s at 100, 0.72 s at 1,000,
# 4.88 s at 8,000 — linear in the group size, i.e. N x G. That is a different mechanism (a tree-child
# rescan, childwalkscalecheck's family) and is NOT what this gate measures; a one-`let`-per-name fixture
# isolates row 12's own cost, and the hasChild finding is reported separately rather than hidden here.
#
# THE TWO RULES, both on the ISOLATED cost (on-fixture minus off-fixture), because each fixture's own linear
# ingest dominates the raw total at any size a gate can afford:
#   SHARE  — at 4N the site may add at most 60% to the same bytes with the site OFF.
#   RATIO  — 4x the input may cost at most 8x the isolated cost, with the divisor floored so a ~0 cs
#            baseline cannot manufacture a red.
#
# ARMS
#   (P)  the user-CPU instrument answers a number on this host, and reports a failed run as FAIL.
#   (A)  row 12 ANSWERS — the un-written import binding still resolves its caller (A1, the positive twin, so
#        A2/A3 cannot pass on a binary that simply dropped every edge); a written binding's call does not
#        (A2); a write to a SHADOWING inner binding unbinds only that function (A3) and leaves the outer
#        scope's own call alone (A4 — the order-dependent half of the pick); and exactly two rows survive (A5).
#   (D)  row 13 ANSWERS — an unclobbered fn pointer still resolves (D1, the positive twin), an escaped one
#        does not (D2), and exactly one row survives (D3).
#   (B)  row 12 SHARE + RATIO on the JS fixture at N and 4N, calls on and off.
#   (E)  row 13 SHARE + RATIO on the C fixture at N and 4N, positives present and absent.
#   (F)  the two rules' own self-tests on fixed numbers — a "must not exceed" arm passes on unfixed code
#        too, so each rule is shown able to say both yes and no, on this gate's own measured pairs.
#   (G)  BYTE-IDENTITY vs RIPWIRE_REF_BIN — both fixtures and both answer corpora. Neither fix may move one
#        byte. SKIPPED and disclosed when RIPWIRE_REF_BIN is unset.
#
# MUTATION CONTROL. Run against a pre-change binary — RIPWIRE_BIN=<base>/ripwire bash
# test/quadmembershipscalecheck.sh — and B and E must FAIL while A and D still pass (both fixes are
# rewrites of HOW a lookup is done, not of what it answers). Proven on origin/main e94757295 against this
# branch's build, 3 reps, medians, user CPU in centiseconds, load average 12-17 on 18 cores:
#
#            JS  N=6000       JS  4N=24000      C  N=6000        C  4N=24000
#   main     on 21 off 10     on 213 off 36     on  40 off 25    on 402 off 150
#   fixed    on 11 off 10     on  41 off 36     on  25 off 25    on 145 off 146
#   main:  SHARE 591% / 268% (cap 160%) RED;  RATIO 177/11 = 16.1x and 252/15 = 16.8x (cap 8x) RED.
#   fixed: SHARE 113% /  99%            PASS; RATIO   5/1          and  0/0            PASS.
#
# User CPU, never wall: this host runs other jobs and has carried a load average between 10 and 110 on 18
# cores, which moves wall clock by more than any ratio here.
#
# Usage:  bash test/quadmembershipscalecheck.sh [BINARY]
#         RIPWIRE_BIN=asan/ripwire bash test/quadmembershipscalecheck.sh
#         RIPWIRE_REF_BIN=/path/to/pre-change/ripwire bash test/quadmembershipscalecheck.sh   # arm (G)
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" quadmembershipscalecheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "quadmembershipscalecheck: python3 required"; exit 2; }
echo "quadmembershipscalecheck: BIN=$BIN"
echo "     $( uptime | sed 's/.*load/load/' )"

REPS=3
N=6000                 # and 4N below; see the measured table in the header for why these two
SHARE_CAP_PCT=160      # at 4N: the site may add at most 60% to the same bytes with it off (fixed: 113% / 99%)
RATIO_CAP=8            # 4x the input, at most 8x the isolated cost (a true quadratic reads ~16x)
RATIO_FLOOR_CS=10      # the divisor's floor: with the fix the isolated cost is 0-1 cs, and a ratio against
                       # that is noise. 10 cs is well above every fixed-binary delta measured (0-5 cs).

# ===================================================================================================
# (P) THE INSTRUMENT
# ===================================================================================================
usercpu(){ # usercpu CORPUS -> centiseconds of user CPU (floored at 1), or FAIL for a run that did not exit 0
    _t="$( mktemp -d )"
    if TMPDIR="$_t" /usr/bin/time -p "$BIN" "$1" --no-cache >/dev/null 2>"$TMP/cpu.txt"; then
        rm -rf "$_t"
        awk '/^user/ { v = ( $2 * 100 ) + 0.5; printf "%d\n", ( v < 1 ? 1 : v ); seen = 1 } END { if ( !seen ) print "FAIL" }' "$TMP/cpu.txt"
    else
        rm -rf "$_t"
        printf 'FAIL\n'
    fi
}
med(){ for _v in "$@"; do echo "$_v"; done | sort -n | awk '{ a[NR] = $1 } END { print a[ int( ( NR + 1 ) / 2 ) ] }'; }

echo "-- (P) the user-CPU instrument"
mkdir -p "$TMP/tiny"; printf 'function f(){ return 1; }\n' > "$TMP/tiny/t.js"
P1="$( usercpu "$TMP/tiny" )"
case "$P1" in ''|*[!0-9]*) no "P1: usercpu did not answer a number on a trivial corpus: '$P1'" ;;
              *)           ok "P1: usercpu answers centiseconds ($P1 cs on a one-function corpus)" ;; esac
P2="$( usercpu "$TMP/no-such-corpus-anywhere" )"
case "$P2" in FAIL) ok "P2: a run that does not exit 0 reads FAIL, never a fast number" ;;
              *)    no "P2: a failed run answered '$P2' instead of FAIL" ;; esac

# ===================================================================================================
# THE FIXTURES
# ===================================================================================================
gen(){ # gen js|c OUTDIR N on|off
    mkdir -p "$2"
    python3 - "$1" "$2" "$3" "$4" <<'PY'
import os, sys
kind, root, n, on = sys.argv[1], sys.argv[2], int( sys.argv[3] ), sys.argv[4] == "on"
PER_FN = 20
if kind == "js":
    # n declarations of written AND called names, n writes, n calls. With on=False the calls name OTHER
    # identifiers of the same length, so `called` never holds a written name, every write is erased, and
    # captureJsRebindFacts returns before its two resolution loops — same bytes, same nodes, site off.
    # One `let` per name on purpose: see "THE JS FIXTURE SPELLS ONE `let` PER NAME" in the header.
    names = [ "ident_aaaa_%06d" % i for i in range( n ) ]
    other = [ "zzzzz_bbbb_%06d" % i for i in range( n ) ]
    out  = [ "let %s;" % s for s in names ]
    out += [ "function makeIt(){ return function(){ return 1; }; }" ]
    out += [ "%s();" % s for s in ( names if on else other ) ]
    out += [ "%s = makeIt();" % s for s in names ]
    open( os.path.join( root, "bundle.js" ), "w" ).write( "\n".join( out ) + "\n" )
else:
    # n clobber candidates (q* assigned from an unknown call) and, with on, n recognizable fn-pointer
    # bindings (p* = &a*) sharing NO name with the candidates, so the sweep scans every positive for every
    # candidate. Both lists are file-wide (bindsFinalize runs per file) but spread over n/PER_FN small
    # functions: one body thousands of statements wide is itself non-linear to ingest and would swamp the
    # ratio. With on=False fnPos is empty and the sweep is skipped at its own `if`.
    out  = [ "typedef void (*cb_t)(void);" ]
    out += [ "void a%06d(void);" % i for i in range( n ) ]
    out += [ "cb_t unknown_src(void);" ]
    for f in range( ( n + PER_FN - 1 ) // PER_FN ):
        out.append( "void driver%06d(void)" % f )
        out.append( "{" )
        for k in range( PER_FN ):
            i = f * PER_FN + k
            if i >= n:
                break
            out.append( "    cb_t p%06d = &a%06d;" % ( i, i ) if on else "    cb_t p%06d = (cb_t)0  ;" % i )
            out.append( "    cb_t q%06d = (cb_t)0; q%06d = unknown_src(); q%06d();" % ( i, i, i ) )
        out.append( "}" )
    open( os.path.join( root, "amalgam.c" ), "w" ).write( "\n".join( out ) + "\n" )
PY
}

# The legend is a comment, and every name these arms look for occurs in it — strip it before reading rows.
rows(){ ( cd "$1" && "$BIN" . --callers="$2" --no-cache --legend=compact 2>/dev/null ) \
        | python3 -I -c 'import re, sys; sys.stdout.write( re.sub( r"<!--.*?-->", "", sys.stdin.read(), flags = re.S ) )'; }

# ===================================================================================================
# (A) row 12 answers
# ===================================================================================================
echo "-- (A) row 12: a rebinding write still resolves to the INNERMOST declaration"
mkdir -p "$TMP/a12/src" "$TMP/a12/cases"
cat > "$TMP/a12/src/mod.js" <<'EOF'
export function target_fn( p ) { return p; }
export function other_fn( p ) { return p + 1; }
EOF
cat > "$TMP/a12/cases/nowrite.js" <<'EOF'
let { target_fn, other_fn } = require( "../src/mod" );
function run_nowrite() { return target_fn( 1 ); }
EOF
cat > "$TMP/a12/cases/write.js" <<'EOF'
let { target_fn, other_fn } = require( "../src/mod" );
function run_write() { target_fn = other_fn; return target_fn( 1 ); }
EOF
cat > "$TMP/a12/cases/shadow.js" <<'EOF'
let { target_fn, other_fn } = require( "../src/mod" );
function run_shadow() { let target_fn = other_fn; target_fn = other_fn; return target_fn( 1 ); }
function run_outer() { return target_fn( 1 ); }
EOF
A="$( rows "$TMP/a12" target_fn )"
callerIs(){ printf '%s' "$A" | grep -q "<s [^>]*n=\"$1\""; }
if callerIs run_nowrite; then
    ok "A1 (positive twin): the un-written import binding still resolves run_nowrite -> target_fn"
else
    no "A1: the un-written import binding lost its caller row — nothing below can mean what it says"; printf '%s\n' "$A" | head -c 600
fi
if callerIs run_write; then
    no "A2: run_write still resolves to target_fn although it WRITES the binding"; printf '%s\n' "$A" | head -c 600
else
    ok "A2: a written binding's call no longer resolves to target_fn"
fi
if callerIs run_shadow; then
    no "A3: run_shadow still resolves to target_fn although its own inner binding is written"; printf '%s\n' "$A" | head -c 600
else
    ok "A3: the write inside run_shadow unbinds run_shadow's own call"
fi
if callerIs run_outer; then
    ok "A4 (innermost pick): run_outer's call SURVIVES the inner write — the span is the inner declaration's, not the module's"
else
    no "A4: the inner write unbound run_outer too — the pick was not the innermost enclosing declaration"; printf '%s\n' "$A" | head -c 600
fi
if printf '%s' "$A" | grep -q 'count="2"'; then
    ok "A5: exactly two callers survive (count=\"2\") — no extra row and no missing one"
else
    no "A5: the surviving caller count is not 2"; printf '%s\n' "$A" | head -c 600
fi

# ===================================================================================================
# (D) row 13 answers
# ===================================================================================================
echo "-- (D) row 13: a clobbered fn pointer still loses its edge, an unclobbered one keeps it"
mkdir -p "$TMP/a13"
# `&fn` escaping into indirect_mutate is the sweep's own input (fnUnk); both functions bind &alpha, so the
# sweep's set is asked about BOTH names and must answer yes for fn and no for fn2 — the membership itself.
cat > "$TMP/a13/m.c" <<'EOF'
typedef void (*cb_t)(void);
void alpha(void) { }
void indirect_mutate( cb_t *p );
void escaped(void) { cb_t fn = &alpha; indirect_mutate( &fn ); fn(); }
void useDirect(void) { cb_t fn2 = &alpha; fn2(); }
EOF
D="$( rows "$TMP/a13" alpha )"
dCallerIs(){ printf '%s' "$D" | grep -q "<s [^>]*n=\"$1\""; }
if dCallerIs useDirect; then
    ok "D1 (positive twin): an unclobbered fn pointer still resolves useDirect -> alpha"
else
    no "D1: the unclobbered fn pointer lost its edge to alpha — nothing below can mean what it says"; printf '%s\n' "$D" | head -c 600
fi
if dCallerIs escaped; then
    no "D2: the escaped fn pointer still resolves escaped -> alpha — the sweep's tombstone is missing"; printf '%s\n' "$D" | head -c 600
else
    ok "D2: an escaped fn pointer no longer resolves escaped -> alpha"
fi
if printf '%s' "$D" | grep -q 'count="1"'; then
    ok "D3: exactly one caller survives (count=\"1\")"
else
    no "D3: the surviving caller count is not 1"; printf '%s\n' "$D" | head -c 600
fi

# ===================================================================================================
# THE TWO RULES
# ===================================================================================================
shareOk(){  # shareOk OFF_CS ON_CS -> 0 when the site adds at most SHARE_CAP_PCT-100 % to the ingest
    [ $(( $2 * 100 )) -le $(( $1 * SHARE_CAP_PCT )) ]
}
ratioOk(){  # ratioOk DELTA_AT_N DELTA_AT_4N -> 0 when within RATIO_CAP x the floored divisor
    _base="$1"; [ "$_base" -lt "$RATIO_FLOOR_CS" ] && _base="$RATIO_FLOOR_CS"
    [ "$2" -le $(( _base * RATIO_CAP )) ]
}

scaleArm(){ # scaleArm ROWLABEL js|c WHAT
    _label="$1"; _kind="$2"; _what="$3"
    _big=$(( N * 4 ))
    echo "-- ($_label) $_kind fixture at $N and $_big $_what, site on and off"
    gen "$_kind" "$TMP/${_kind}_s_on"  "$N"    on
    gen "$_kind" "$TMP/${_kind}_s_off" "$N"    off
    gen "$_kind" "$TMP/${_kind}_b_on"  "$_big" on
    gen "$_kind" "$TMP/${_kind}_b_off" "$_big" off
    _sOn=(); _sOff=(); _bOn=(); _bOff=()
    for (( _r = 0; _r < REPS; ++_r )); do
        _sOn+=(  "$( usercpu "$TMP/${_kind}_s_on"  )" ); _sOff+=( "$( usercpu "$TMP/${_kind}_s_off" )" )
        _bOn+=(  "$( usercpu "$TMP/${_kind}_b_on"  )" ); _bOff+=( "$( usercpu "$TMP/${_kind}_b_off" )" )
    done
    for _v in "${_sOn[@]}" "${_sOff[@]}" "${_bOn[@]}" "${_bOff[@]}"; do
        case "$_v" in ''|*[!0-9]*)
            no "$_label-0: a timing run failed — samples ${_sOn[*]} / ${_sOff[*]} / ${_bOn[*]} / ${_bOff[*]}"
            return 0 ;;
        esac
    done
    _mSOn="$(  med "${_sOn[@]}"  )"; _mSOff="$( med "${_sOff[@]}" )"
    _mBOn="$(  med "${_bOn[@]}"  )"; _mBOff="$( med "${_bOff[@]}" )"
    _dS=$(( _mSOn - _mSOff )); [ "$_dS" -lt 0 ] && _dS=0
    _dB=$(( _mBOn - _mBOff )); [ "$_dB" -lt 0 ] && _dB=0
    echo "     medians of $REPS (cs): N on=$_mSOn off=$_mSOff delta=$_dS | 4N on=$_mBOn off=$_mBOff delta=$_dB"
    if shareOk "$_mBOff" "$_mBOn"; then
        ok "$_label-1 (share): at 4N the site adds <= $(( SHARE_CAP_PCT - 100 ))% to the same bytes with it off (${_mBOff} cs -> ${_mBOn} cs)"
    else
        no "$_label-1 (share): at 4N the site took the ingest from ${_mBOff} cs to ${_mBOn} cs, over $(( SHARE_CAP_PCT - 100 ))% more — looks quadratic"
    fi
    if ratioOk "$_dS" "$_dB"; then
        ok "$_label-2 (ratio): 4x the input cost <= ${RATIO_CAP}x the isolated site (${_dS} cs -> ${_dB} cs, divisor floored at ${RATIO_FLOOR_CS} cs)"
    else
        no "$_label-2 (ratio): 4x the input took the isolated site from ${_dS} cs to ${_dB} cs, over ${RATIO_CAP}x — looks quadratic"
    fi
}

scaleArm B js "written+called names"
scaleArm E c  "fn-pointer binds"

# ===================================================================================================
# (F) the rules' own self-tests — a bound that cannot say "no" proves nothing
# ===================================================================================================
echo "-- (F) the two rules say both yes and no on this gate's own measured pairs"
fn=0
fcheck(){ # fcheck LABEL GOT WANT
    fn=$(( fn + 1 ))
    if [ "$2" = "$3" ]; then ok "F: $1 -> $2"; else no "F: $1 -> $2, wanted $3"; fi
}
sh_(){ shareOk "$1" "$2" && printf pass || printf fail; }
ra_(){ ratioOk "$1" "$2" && printf pass || printf fail; }
fcheck "share, fixed JS 4N (off 36, on 41 = 113%)"        "$( sh_  36  41 )"  pass
fcheck "share, main  JS 4N (off 36, on 213 = 591%)"       "$( sh_  36 213 )"  fail
fcheck "share, fixed C  4N (off 146, on 145 = 99%)"       "$( sh_ 146 145 )"  pass
fcheck "share, main  C  4N (off 150, on 402 = 268%)"      "$( sh_ 150 402 )"  fail
fcheck "ratio, fixed JS (delta 1 -> 5)"                   "$( ra_   1   5 )"  pass
fcheck "ratio, main  JS (delta 11 -> 177 = 16.1x)"        "$( ra_  11 177 )"  fail
fcheck "ratio, fixed C  (delta 0 -> 0)"                   "$( ra_   0   0 )"  pass
fcheck "ratio, main  C  (delta 15 -> 252 = 16.8x)"        "$( ra_  15 252 )"  fail
fcheck "ratio floor does not pass a huge delta (0 -> 81)" "$( ra_   0  81 )"  fail
[ "$fn" = 9 ] || no "F: expected 9 rule self-tests, ran $fn"

# ===================================================================================================
# (G) byte identity against a pre-change binary
# ===================================================================================================
echo "-- (G) byte identity vs RIPWIRE_REF_BIN"
REF="${RIPWIRE_REF_BIN:-}"
if [ -z "$REF" ]; then
    echo "     SKIPPED — RIPWIRE_REF_BIN is unset. Both fixes are lookup rewrites; set it to prove zero bytes moved."
else
    [ "${REF#/}" = "$REF" ] && REF="$ROOT/$REF"
    if [ ! -x "$REF" ]; then
        no "G0: RIPWIRE_REF_BIN=$REF is not executable"
    else
        gi=0
        identical(){ # identical LABEL CORPUS
            gi=$(( gi + 1 ))
            _t1="$( mktemp -d )"; _t2="$( mktemp -d )"
            TMPDIR="$_t1" "$BIN" "$2" --no-cache >"$TMP/g_new.xml" 2>/dev/null
            TMPDIR="$_t2" "$REF" "$2" --no-cache >"$TMP/g_ref.xml" 2>/dev/null
            rm -rf "$_t1" "$_t2"
            if cmp -s "$TMP/g_new.xml" "$TMP/g_ref.xml"; then
                ok "G: $1 is byte-identical to the pre-change binary ( $( wc -c < "$TMP/g_new.xml" | tr -d ' ' ) B )"
            else
                no "G: $1 differs from the pre-change binary"
                diff <( head -c 2000 "$TMP/g_ref.xml" ) <( head -c 2000 "$TMP/g_new.xml" ) | head -5
            fi
        }
        identical "the row-12 fixture (site on)"  "$TMP/js_s_on"
        identical "the row-12 fixture (site off)" "$TMP/js_s_off"
        identical "the row-12 answer corpus"      "$TMP/a12"
        identical "the row-13 fixture (site on)"  "$TMP/c_s_on"
        identical "the row-13 answer corpus"      "$TMP/a13"
        [ "$gi" -ge 5 ] || no "G: expected at least 5 identity comparisons, ran $gi"
    fi
fi

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"
