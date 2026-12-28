#!/usr/bin/env bash
# padscalecheck.sh — the single-file ingest SCALING gate (comment-flood pathology).
#
#   test/padscalecheck.sh                       # uses build/ripwire
#   RIPWIRE_BIN=asan/ripwire test/padscalecheck.sh
#
# ts_node_child( n, i ) restarts tree-sitter's child iterator from the FIRST child on every call, so
# an indexed loop over a node's C children costs O(C^2). A file whose root holds tens of thousands of
# top-level nodes (14 000 line comments = ~1 MB) once turned a ~ms ingest into ~2 s of user CPU —
# quadratic in line count, measured 4x time per 2x lines. This gate generates that exact pathology at
# two sizes (7 000 and 28 000 comment lines + one small function) and asserts near-LINEAR scaling:
#
#   * short-circuit: if the 28 000-line ingest costs < 1.0 s of user CPU, scaling is moot — PASS.
#   * otherwise the 28000/7000 user-CPU ratio must stay < 8 (linear ~= 4, quadratic ~= 16; the
#     one-walker-regressed case measured ~15). User CPU, not wall time, so a loaded CI box can't flake it.
#
# Arm 3 is the Python in-block comment run (the vendored scanner, third_party/patches/python/001):
# 4 000 vs 16 000 comments in a function body, an isolation pair at module level, and a mutation arm.
#
# Correctness on the padded file is asserted too (the one real symbol must still be found, twice,
# byte-identically) so a "fix" that skips comment-flooded files can never pass.
#
# Exit 0 = ALL PASS, non-zero = SOME FAILED.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

echo "padscalecheck: BIN=$BIN"

# ── fixture: NLINES identical line comments, then one small function ─────────────────────────────────
gen(){ # $1 = dir, $2 = line count
    mkdir -p "$1"
    python3 - "$1/big.cpp" "$2" <<'PY'
import sys
path, n = sys.argv[ 1 ], int( sys.argv[ 2 ] )
open( path, 'w' ).write( ( '// pad ' + 'x' * 60 + '\n' ) * n + 'int target() { return 424242; }\n' )
PY
}
gen "$TMP/small" 7000
gen "$TMP/big"   28000

# user-CPU seconds of one cold ingest of $1 (map to /dev/null; output correctness is checked separately)
usercpu(){ # $1 = corpus dir
    { /usr/bin/time -p "$BIN" "$1" --no-cache >/dev/null; } 2>"$TMP/t" || { echo FAIL; return; }
    awk '/^user/ { print $2 }' "$TMP/t"
}

# ── 1) correctness + determinism on the padded file — before any timing ──────────────────────────────
"$BIN" "$TMP/big" --no-cache >"$TMP/a" 2>/dev/null
"$BIN" "$TMP/big" --no-cache >"$TMP/b" 2>/dev/null
if [ ! -s "$TMP/a" ]; then
    no "padded-file ingest (empty output)"
elif ! grep -q 'target' "$TMP/a"; then
    no "padded-file ingest (the one real symbol 'target' is missing from the map)"
elif ! diff -q "$TMP/a" "$TMP/b" >/dev/null; then
    no "padded-file determinism (two cold runs differ)"
else
    ok "padded-file ingest (symbol found, deterministic, $( wc -c <"$TMP/a" | tr -d ' ' ) B)"
fi

# ── 2) scaling: 4x the comment lines must NOT cost ~16x the user CPU ─────────────────────────────────
u_small="$( usercpu "$TMP/small" )"
u_big="$(   usercpu "$TMP/big" )"
if [ "$u_small" = FAIL ] || [ "$u_big" = FAIL ] || [ -z "$u_small" ] || [ -z "$u_big" ]; then
    no "scaling (a timed ingest run failed outright)"
else
    verdict="$( awk -v s="$u_small" -v b="$u_big" 'BEGIN {
        if( b < 1.0 )        { print "fast";  exit }      # short-circuit: absolute cost is already fine
        if( s < 0.02 ) s = 0.02                           # floor the divisor so a ~0 small run cannot flake the ratio
        if( b / s < 8.0 )    { print "linear" } else { printf "quad %.1f", b / s }
    }' )"
    case "$verdict" in
        fast)   ok "scaling (28000-line ingest ${u_big}s user CPU < 1.0s — quadratic walk absent)";;
        linear) ok "scaling (ratio $( awk -v s="$u_small" -v b="$u_big" 'BEGIN{ if( s < 0.02 ) s = 0.02; printf "%.1f", b/s }' )x for 4x lines, ${u_big}s user CPU)";;
        *)      no "scaling (${verdict#quad }x user CPU for 4x lines — O(children^2) walk is back; small=${u_small}s big=${u_big}s)";;
    esac
fi

# ── 3) Python: a comment run INSIDE an indented block (vendored scanner, third_party/patches/python/001) ─
# tree-sitter-python's external scanner, called at each newline, skipped EVERY following comment line to
# learn the next code line's indent; the token ends where the scan began, so each comment of a C-line
# run re-skipped the rest of it — C^2/2 line skips (audit 12-27 P1: 32 000 comments in a class body =
# 36 s user CPU). The patch returns at the first comment once nothing after it can change the result.
# One dimension grows (the function-body comment count, 4 000 vs 16 000); user-CPU ratio, never a
# time budget. ISOLATION pair: the same 16 000 comments at MODULE level, where the scanner never
# re-skipped (indent 0 is never shallower than the current block). MUTATION: the verdict is fed the
# pair measured on the pre-patch binary and must call it quadratic.
pyflood(){ # $1 = dir, $2 = comment count, $3 = fn (inside the function body) | mod (module level)
    mkdir -p "$1"
    python3 - "$1/flood.py" "$2" "$3" <<'PY'
import sys
path, n, where = sys.argv[ 1 ], int( sys.argv[ 2 ] ), sys.argv[ 3 ]
run = lambda ind: ''.join( f'{ind}# comment {i}\n' for i in range( n ) )
body = ( 'def pyflood_target():\n' + run( '    ' ) + '    return 1\n' ) if where == 'fn' else ( run( '' ) + 'def pyflood_target():\n    return 1\n' )
open( path, 'w' ).write( body )
PY
}
# ratio verdict: $1 = small CPU, $2 = big CPU, $3 = ceiling, $4 = divisor floor → "ok R" | "quad R"
ratioverdict(){
    awk -v s="$1" -v b="$2" -v c="$3" -v f="$4" 'BEGIN { if( s < f ) s = f; r = b / s; printf "%s %.1f", ( r < c ? "ok" : "quad" ), r }'
}
# user CPU of one cold map of $1, map kept in $2 for the premise check
usercpu_keep(){
    { /usr/bin/time -p "$BIN" "$1" --no-cache >"$2"; } 2>"$TMP/t" || { echo FAIL; return; }
    awk '/^user/ { print $2 }' "$TMP/t"
}
pyflood "$TMP/pyfn4k"  4000  fn
pyflood "$TMP/pyfn16k" 16000 fn
pyflood "$TMP/pymod16k" 16000 mod
p_small="$( usercpu_keep "$TMP/pyfn4k"   "$TMP/pyfn4k.out" )"
p_big="$(   usercpu_keep "$TMP/pyfn16k"  "$TMP/pyfn16k.out" )"
p_mod="$(   usercpu_keep "$TMP/pymod16k" "$TMP/pymod16k.out" )"
# premise: each timed map must have parsed its fixture to the one real symbol (a skipped file is fast too)
seen=0
for o in pyfn4k pyfn16k pymod16k; do
    grep -q 'pyflood_target' "$TMP/$o.out" && seen=$(( seen + 1 ))
done
if [ "$seen" != 3 ]; then
    no "python comment run: premise (pyflood_target found in $seen of 3 timed maps, need 3 — a fixture was not parsed)"
elif [ "$p_small" = FAIL ] || [ "$p_big" = FAIL ] || [ "$p_mod" = FAIL ]; then
    no "python comment run: a timed map failed outright"
elif awk -v b="$p_big" 'BEGIN { exit !( b < 1.0 ) }'; then
    # short-circuit as in arm 2: a 16 000-line run costing < 1.0 s of user CPU is already fine, and a slow runner
    # cannot turn a ~0 small run into a false ratio (the pre-patch binary costs ~17 s here, far above it)
    ok "python comment run (16000 comments in a function body ${p_big}s user CPU < 1.0s — quadratic run absent; isolation moot)"
else
    v="$( ratioverdict "$p_small" "$p_big" 8.0 0.02 )"
    case "$v" in
        ok*) ok "python comment run in a function body: 16000/4000 = ${v#ok }x user CPU for 4x comments (linear ~4, quadratic ~16; ${p_small}s / ${p_big}s)";;
        *)   no "python comment run in a function body: 16000/4000 = ${v#quad }x user CPU for 4x comments — the scanner re-skips the run again (${p_small}s / ${p_big}s)";;
    esac
    v="$( ratioverdict "$p_mod" "$p_big" 4.0 0.05 )"
    case "$v" in
        ok*) ok "python comment run isolation: function body / module level at 16000 = ${v#ok }x (${p_big}s / ${p_mod}s)";;
        *)   no "python comment run isolation: function body / module level at 16000 = ${v#quad }x — the in-block run costs more than the same comments at module level (${p_big}s / ${p_mod}s)";;
    esac
fi
# MUTATION: the pair measured on the pre-patch binary (f5c5bb7bc, 2026-12-27, loaded M2: 4000 → 1.11 s, 16000 → 17.32 s)
# must read quadratic, and a linear pair must not — the verdict can go both ways.
m_pre="$( ratioverdict 1.11 17.32 8.0 0.02 )"; m_lin="$( ratioverdict 0.05 0.19 8.0 0.02 )"
if [ "${m_pre%% *}" = quad ] && [ "${m_lin%% *}" = ok ]; then
    ok "python comment run mutation: the pre-patch pair reads quadratic (${m_pre#quad }x), a linear pair passes (${m_lin#ok }x)"
else
    no "python comment run mutation: verdict cannot discriminate (pre-patch pair: $m_pre, linear pair: $m_lin)"
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
