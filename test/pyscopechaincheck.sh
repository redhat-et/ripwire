#!/usr/bin/env bash
# pyscopechaincheck.sh — pythonClassScopeChain is a parent walk, not a scan of the caller's whole file (lane PY-SCOPE-PARENT,
# finding SL-2 of the r1204 perf audit, 2026-12-04).
#
# THE DEFECT. pythonClassScopeChain( ing, derived ) answers "which defs and classes enclose this symbol" — the scopes a Python
# name is looked up in. It walked back from `derived` to the first symbol of its file and then forward over EVERY symbol of the
# file, once per ask. It is asked per bare call of a renamed import (`from m import x as y; y()`: pythonRenamedImportPin ->
# pythonNameBoundLocally), per scoped-import receiver (pythonEnclosingDefBinds) and per module-scope candidate, so one module
# with N defs and ~N calls costs N x N reads. Ordinary modules hold tens of defs and hide it; a generated API module or a
# large test file holds thousands. The fix (ExternalVetoTables::pythonEnclosing, buildPythonEnclosingDefs) sweeps each file
# once into a per-symbol innermost-enclosing-def column; a chain is then a walk up that column, O(depth) per ask. A file whose
# def spans do not nest strictly (a tie or a partial overlap — never seen from the Python grammar) keeps the scan, so the
# answer is the scan's by construction.
#
# THE COUNTER. RIPWIRE_STATS=1 prints `[mem] py_scope_chain calls=C visits=V`: C chains asked, V symbols read to answer them
# (the scan: the walk back plus the file's run; the column: one read per hop). Both are summed over the resolve workers and
# are independent of the worker count and of thread timing.
#
#   (S) SCALE — the hot fixture (ONE module of N defs, each making 4 bare calls through `from lib import target as tgt`) at
#       N and 2N. Premise: calls= > 0 and calls(2N)/calls(N) in [1.8, 2.2] (the pin is asked per call, so the walk was
#       reached in proportion). Verdict: visits(2N) <= 2.5 x max( visits(N), calls(N) ) — linear growth with headroom; the
#       scan reads 4N x N and goes ~4x per doubling. The floor (one visit per ask) keeps a near-zero divisor from passing
#       anything. Red on the pre-change binary (visits ratio ~4.0), green after (~2.0).
#   (C) CONTROL — the same N defs, 50 per module: the scan was already linear there, so the column must not read MORE than
#       the scan's budget: visits(2N) <= 2.5 x max( visits(N), calls(N) ) as well.
#   (A) ANSWERS — a nesting fixture where the chain decides edges (pythonNameBoundLocally asks it per call of `tgt`):
#       reads_closure and innermost (three defs under a def that rebinds tgt) and uses_param (under a def whose PARAMETER is
#       tgt) read the enclosing binding: no edge. method_call's chain is [Holder] — the innermost scope is kept even when it is
#       a class — and Holder's body binds tgt, so its call is not proven (a floor, unchanged by this lane). nested_method's
#       chain drops the OUTER class Holder (only the innermost class is a scope), so its call pins; so do sibling_plain,
#       decorated_call (its signature span starts after the decorator) and after_all (after every nested def has closed).
#       `--callers=target` must list exactly those four. With RIPWIRE_REF_BIN=<a pre-change binary> the default map,
#       `--callers=target` and `--for` are also compared byte for byte between the two binaries on this fixture and on the
#       N-sized hot fixture.
#
#   bash test/pyscopechaincheck.sh [path/to/ripwire]
#   RIPWIRE_REF_BIN=/path/to/pre-change/ripwire bash test/pyscopechaincheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
REF="${RIPWIRE_REF_BIN:-}"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
TMP="$( cd "$TMP" && pwd -P )"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
echo "pyscopechaincheck: BIN=$BIN"

N=1000   # the scan reads ~4N x N = 4e6 symbols at N and 1.6e7 at 2N: milliseconds either way, and 4x apart

# gen DIR N PER — N defs, PER to a module (PER=N: one module big.py), each making 4 bare calls of the renamed import
gen(){
    local dir="$1" n="$2" per="$3" i=0 m=0 f k
    mkdir -p "$dir"
    printf 'def target(x):\n    return x + 1\n' >"$dir/lib.py"
    while [ "$i" -lt "$n" ]; do
        if [ "$per" -eq "$n" ]; then f="$dir/big.py"; else f="$( printf '%s/mod_%05d.py' "$dir" "$m" )"; fi
        {
            printf 'from lib import target as tgt\n\n'
            k=0
            while [ "$k" -lt "$per" ] && [ "$i" -lt "$n" ]; do
                printf 'def fn_%06d(v):\n    v = tgt(v + 0)\n    v = tgt(v + 1)\n    v = tgt(v + 2)\n    v = tgt(v + 3)\n    return v\n\n' "$i"
                i=$(( i + 1 )); k=$(( k + 1 ))
            done
        } >"$f"
        m=$(( m + 1 ))
    done
}

# counters BIN DIR -> "calls visits" (empty when the line is missing OR the run did not exit 0: a crash after the stats line
# must not pass, so the exit status is read off the binary itself, never off a pipe's last stage)
counters(){
    local err="$TMP/counters.err" rc
    RIPWIRE_STATS=1 "$1" "$2" --no-cache >/dev/null 2>"$err"; rc=$?
    if [ "$rc" -ne 0 ]; then
        echo "  counters: $1 $2 exited $rc" >&2
        return
    fi
    sed -n 's/^\[mem\] py_scope_chain calls=\([0-9]*\) visits=\([0-9]*\)$/\1 \2/p' "$err"
}

# scale NAME PER — arm (S) / (C)
scale(){
    local name="$1" per1="$2" per2="$3" a b c1 v1 c2 v2 base
    gen "$TMP/${name}_1" "$N" "$per1"
    gen "$TMP/${name}_2" $(( 2 * N )) "$per2"
    a="$( counters "$BIN" "$TMP/${name}_1" )"; b="$( counters "$BIN" "$TMP/${name}_2" )"
    if [ -z "$a" ] || [ -z "$b" ]; then
        no "($name) no '[mem] py_scope_chain' line under RIPWIRE_STATS=1, or the binary did not exit 0"
        return
    fi
    read -r c1 v1 <<<"$a"; read -r c2 v2 <<<"$b"
    echo "  ($name) N=$N calls=$c1 visits=$v1 | 2N calls=$c2 visits=$v2"
    if [ "$c1" -le 0 ] || [ $(( 10 * c2 )) -lt $(( 18 * c1 )) ] || [ $(( 10 * c2 )) -gt $(( 22 * c1 )) ]; then
        no "($name) premise: calls must be > 0 and grow ~2x per doubling (got $c1 -> $c2): the walk was not reached as the fixture intends"
        return
    fi
    base=$v1; [ "$c1" -gt "$base" ] && base=$c1
    if [ $(( 10 * v2 )) -le $(( 25 * base )) ]; then
        ok "($name) visits grow linearly: $v1 -> $v2 (ceiling 2.5 x $base)"
    else
        no "($name) visits grow super-linearly: $v1 -> $v2 exceeds 2.5 x $base — the chain reads the whole file per ask"
    fi
}

echo "(S) scale: one module of N defs"
scale hot "$N" $(( 2 * N ))
echo "(C) control: 50 defs per module"
scale control 50 50

echo "(A) answers: the chain decides which calls pin"
NEST="$TMP/nest"; mkdir -p "$NEST"
printf 'def target(x):\n    return x + 1\n' >"$NEST/lib.py"
cat >"$NEST/app.py" <<'PY'
from lib import target as tgt


def deco(f):
    return f


def binds_outer(v):
    tgt = len

    def reads_closure(w):
        return tgt(w)

    return reads_closure(v)


def deep_outer(v):
    tgt = abs

    def mid(w):
        def inner(z):
            def innermost(q):
                return tgt(q)
            return innermost(z)
        return inner(w)

    return mid(v)


class Holder:
    tgt = staticmethod(len)

    def method_call(self, v):
        return tgt(v)

    class Nested:
        def nested_method(self, v):
            return tgt(v)


def sibling_plain(v):
    return tgt(v)


@deco
def decorated_call(v):
    return tgt(v)


def outer_param(tgt):
    def uses_param(v):
        return tgt(v)
    return uses_param


def after_all(v):
    return tgt(v) + 1
PY
"$BIN" "$NEST" --no-cache --callers=target >"$TMP/nest.callers" 2>/dev/null; arc=$?
got="$( grep -o '<s t="fn" n="[^"]*"' "$TMP/nest.callers" | sed 's/.*n="//; s/"$//' | LC_ALL=C sort | tr '\n' ' ' )"
want="Nested.nested_method after_all decorated_call sibling_plain "
if [ "$arc" -ne 0 ]; then
    no "(A) --callers=target exited $arc"
elif [ "$got" = "$want" ]; then
    ok "(A) --callers=target is exactly: $want"
else
    no "(A) --callers=target: want '$want', got '$got'"
fi

if [ -n "$REF" ]; then
    echo "(R) byte identity against RIPWIRE_REF_BIN=$REF"
    [ -x "$REF" ] || { no "(R) RIPWIRE_REF_BIN is not an executable: $REF"; REF=""; }
fi
if [ -n "$REF" ]; then
    for dir in "$NEST" "$TMP/hot_1"; do
        for argv in "" "--callers=target" "--for=renamed import target call"; do
            # shellcheck disable=SC2086
            "$BIN" "$dir" --no-cache ${argv:+"$argv"} >"$TMP/new.out" 2>/dev/null; nrc=$?
            # shellcheck disable=SC2086
            "$REF" "$dir" --no-cache ${argv:+"$argv"} >"$TMP/ref.out" 2>/dev/null; rrc=$?
            if [ "$nrc" -eq 0 ] && [ "$rrc" -eq 0 ] && [ -s "$TMP/new.out" ] && cmp -s "$TMP/new.out" "$TMP/ref.out"; then
                ok "(R) ${dir##*/} ${argv:-<map>}: byte-identical"
            else
                no "(R) ${dir##*/} ${argv:-<map>}: differs from the reference binary, is empty, or a run exited non-zero ($nrc/$rrc)"
            fi
        done
    done
else
    echo "  (R) not run: set RIPWIRE_REF_BIN to a pre-change binary"
fi

[ "$fail" -eq 0 ] && echo "pyscopechaincheck: PASS" || echo "pyscopechaincheck: FAIL"
exit "$fail"
