#!/usr/bin/env bash
# raisectorcheck.sh — gate for PY-RAISE-CTOR: a bare `raise Cls` (no parentheses) constructs Cls, exactly as `raise Cls()` does,
# so it is a call of Cls.
#
# Before this rule the bare form was no call at all: zulip's `api_jira_webhook` and `api_statuspage_webhook` end in
# `raise AnomalousWebhookPayloadError`, and --callers=AnomalousWebhookPayloadError listed neither (2 xf-wiring census items).
#
# THE RULE (queries/python/tags.scm @reference.raise; ingest_binds.h pyRaiseNamesModuleBinding; parser version 376):
#   * `raise X` and `raise m.X` (`raise X from e` too) record the call `X()` — the same reference the parenthesized form
#     records, so the resolver binds it by the same rules (import pins, scope, receiver);
#   * only where the file binds the name at module scope: X by a class definition or an import (one guard level down
#     counts: `try: from a import X`), m by an import. A name bound nowhere in the file — a builtin (`raise ValueError`),
#     a parameter (`def f(Err): raise Err`), an exception instance (`raise err`, `raise exc`) — records nothing, so no
#     same-named class elsewhere in the tree is guessed;
#   * a name an enclosing function rebinds (a parameter, an assignment, `except E as X`) records nothing.
# Stated floors: a raise of an imported FUNCTION (`from m import f; raise f`, a runtime TypeError) records the call `f()`;
# binding forms the walk does not read (`global X` inside a function, `del X`) are not seen.
#
# Each negative arm's decoy is live: the premise arm binds `pkg.other.ValueError` and `pkg.errors.Err` through real calls.
#
# SCALING (CR #1023): S1 a function of N bare `raise Err` costs about what N parenthesized `raise Err()` cost. Every bare raise asks
# whether its function binds the name (pyEnclosingFunctionBinds walks the whole body) and whether the module does; the per-file memo
# (ingest_binds.h PyRaiseBindMemo) answers each (function, name) once. Before it the flood was quadratic (10 000 raises: 227 s, 0.7.1
# 1.4 s). User CPU, never wall; the divisor is floored at 0.05 s. S0 premise: the flood's raises are calls of Err (the walk ran).
# The gate counts the arms it judged: zero judged arms is a FAIL.
#
# Usage:  test/raisectorcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire test/raisectorcheck.sh
# Exits non-zero on any failure. Self-contained via mktemp.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "raisectorcheck: BIN=$BIN"
fail=0
judged=0
ok(){ echo "  PASS  $1" || { fail=1; echo "  FAIL  could not write the PASS line for: $1"; }; judged=$(( judged + 1 )); return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" raisectorcheck   # a binary that cannot run fails every arm: stop before them

DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
PY="$DIR/py"; mkdir -p "$PY/pkg"   # the corpus — outputs live in $DIR, never inside it
: > "$PY/pkg/__init__.py"

cat > "$PY/pkg/errors.py" <<'PY'
class AppError(Exception):
    pass


class Err(Exception):
    pass


class DottedError(Exception):
    pass
PY

cat > "$PY/pkg/other.py" <<'PY'
class ValueError(Exception):
    pass


class err(Exception):
    pass
PY

cat > "$PY/pkg/app.py" <<'PY'
from pkg import errors
from pkg.errors import AppError, Err
from pkg.other import ValueError as OtherValueError

try:
    from pkg.errors import DottedError as GuardedError
except ImportError:
    raise


class LocalError(Exception):
    pass


def bare_import():
    raise AppError


def bare_local():
    raise LocalError


def dotted():
    raise errors.DottedError


def with_cause(e):
    raise AppError from e


def guarded():
    raise GuardedError


def premise_calls():
    OtherValueError()
    Err()


def builtin():
    raise ValueError


def instance(err):
    raise err


def shadowed(Err):
    raise Err


def built_first():
    e = LocalError()
    raise e


def make():
    return AppError()


def reassigned():
    AppError = make()
    raise AppError


def caught():
    try:
        make()
    except Exception as AppError:
        raise AppError
PY

line_of(){ grep -n -- "$2" "$1" | head -1 | cut -d: -f1; }
APP=$(   line_of "$PY/pkg/errors.py" 'class AppError' )
ERR=$(   line_of "$PY/pkg/errors.py" 'class Err(' )
DOT=$(   line_of "$PY/pkg/errors.py" 'class DottedError' )
LOC=$(   line_of "$PY/pkg/app.py"    'class LocalError' )
OVE=$(   line_of "$PY/pkg/other.py"  'class ValueError' )
MAKE=$(  line_of "$PY/pkg/app.py"    'def make' )
for v in APP ERR DOT LOC OVE MAKE; do
    case "${!v}" in ''|*[!0-9]*) echo "  FAIL  fixture line for $v is not numeric: '${!v}'"; exit 1 ;; esac
done

callees(){ # name tag
    local out="$DIR/$2.xml"
    "$BIN" "$PY" --callees="$1" --no-cache > "$out" 2> "$DIR/$2.err"
    local rc=$?
    if [ $rc -ne 0 ] || ! grep -q '<callees ' "$out"; then
        no "$2: --callees=$1 did not answer (rc=$rc): $( head -c 300 "$DIR/$2.err" )"
        return 1
    fi
    grep -o '<s t="[^"]*" n="[^"]*" p="[^"]*"[^>]*>' "$out" > "$DIR/$2.rows"
    return 0
}
has_row(){ grep -qF -- "n=\"$2\" p=\"$3\"" "$DIR/$1.rows"; }
no_class_row(){ ! grep -q 't="cls"' "$DIR/$1.rows"; }

echo "== premise: the decoys are indexed and bind through real calls"
if callees premise_calls p0; then
    if has_row p0 ValueError "pkg/other.py:$OVE" && has_row p0 Err "pkg/errors.py:$ERR"; then ok "P0 premise_calls -> other.ValueError and errors.Err (the decoys are live)"
    else no "P0 premise_calls should call ValueError at pkg/other.py:$OVE and Err at pkg/errors.py:$ERR: $( tr '\n' ' ' < "$DIR/p0.rows" )"; fi
fi

echo "== a bare raise of a module-bound class constructs it"
pos(){ # name tag class path:line what
    if callees "$1" "$2"; then
        if has_row "$2" "$3" "$4" && [ "$( grep -c 't="cls"' "$DIR/$2.rows" )" = 1 ]; then ok "R $5: $1 -> $3 $4"
        else no "R $5: $1 should construct $3 at $4 (one class row): $( tr '\n' ' ' < "$DIR/$2.rows" )"; fi
    fi
}
pos bare_import r1 AppError    "pkg/errors.py:$APP" "raise X, X imported"
pos bare_local  r2 LocalError  "pkg/app.py:$LOC"    "raise X, X a class of the file"
pos dotted      r3 DottedError "pkg/errors.py:$DOT" "raise m.X, m an imported module"
pos with_cause  r4 AppError    "pkg/errors.py:$APP" "raise X from e"
pos guarded     r5 DottedError "pkg/errors.py:$DOT" "an import one guard level down (try: from a import X as Y)"

echo "== not a module-bound class: no edge, no by-name guess"
neg(){ # name tag what
    if callees "$1" "$2"; then
        if no_class_row "$2"; then ok "N $3: $1 has no class row"
        else no "N $3: $1 must construct nothing: $( tr '\n' ' ' < "$DIR/$2.rows" )"; fi
    fi
}
neg builtin  n1 "a builtin name the file never binds (an in-tree class ValueError exists)"
neg instance n2 "an exception instance parameter (an in-tree class err exists)"
neg shadowed n3 "a parameter shadowing the imported class"
neg_local(){ # name tag what — make() is the one call row these functions may carry
    if callees "$1" "$2"; then
        if no_class_row "$2" && has_row "$2" make "pkg/app.py:$MAKE"; then ok "N $3: $1 has no class row (the make() row is there)"
        else no "N $3: $1 must construct nothing: $( tr '\n' ' ' < "$DIR/$2.rows" )"; fi
    fi
}
neg_local reassigned n5 "a local assignment rebinding the imported name"
neg_local caught     n6 "except E as X rebinding the imported name"
if callees built_first n4; then
    if has_row n4 LocalError "pkg/app.py:$LOC" && [ "$( grep -c 't="cls"' "$DIR/n4.rows" )" = 1 ]; then ok "N raise e after e = LocalError(): only the construction call's row"
    else no "N built_first: $( tr '\n' ' ' < "$DIR/n4.rows" )"; fi
fi

echo "== scaling: N bare raises in one function vs N parenthesized ones"
N=2000
flood(){ # dir form
    mkdir -p "$1"
    printf 'class Err(Exception):\n    pass\n' > "$1/errs.py"
    { printf 'from errs import Err\n\n\ndef check(x):\n'
      i=0; while [ $i -lt $N ]; do printf '    if x == %d:\n        raise %s\n' "$i" "$2"; i=$(( i + 1 )); done; } > "$1/big.py"
}
flood "$DIR/sflood" "Err"; flood "$DIR/sctl" "Err()"
ucpu(){ # dir -> user CPU seconds of one cold --callees=check run; the answer into $DIR/$(basename dir).xml; the run's status
        # into $DIR/$(basename dir).rc (CR #1030: printf's status was the function's, so a failed run still gave a time)
    local t; t="$( { TIMEFORMAT=%U; time "$BIN" "$1" --no-cache --callees=check > "$DIR/$( basename "$1" ).xml" 2>/dev/null; echo $? > "$DIR/$( basename "$1" ).rc"; } 2>&1 )"
    printf '%s' "$t"
}
uf="$( ucpu "$DIR/sflood" )"; uc="$( ucpu "$DIR/sctl" )"
frc="$( cat "$DIR/sflood.rc" 2>/dev/null )"; crc="$( cat "$DIR/sctl.rc" 2>/dev/null )"
if [ "$frc" != 0 ] || [ "$crc" != 0 ]; then no "S0 a timed run failed (flood exit '${frc:-?}', control exit '${crc:-?}'): no answer or time to judge"
elif grep -q '<s t="cls" n="Err" p="errs.py:1"' "$DIR/sflood.xml" && grep -q '<s t="cls" n="Err" p="errs.py:1"' "$DIR/sctl.xml"; then
    ok "S0 premise: the flood's $N bare raises and the control's $N calls both bind Err"
    num='^[0-9]+([.][0-9]+)?$'
    if ! [[ "$uf" =~ $num && "$uc" =~ $num ]]; then no "S1 the user-CPU readings are not numbers (flood '$uf', control '$uc'): no ratio to judge"
    else
        ratio="$( awk -v f="$uf" -v c="$uc" 'BEGIN { d = c < 0.05 ? 0.05 : c; printf "%.1f", f / d }' )"
        if awk -v r="$ratio" 'BEGIN { exit !( r < 4 ) }'; then ok "S1 $N bare raises cost ${uf}s user vs ${uc}s for the parenthesized control (ratio $ratio < 4)"
        else no "S1 $N bare raises cost ${uf}s user vs ${uc}s for the parenthesized control (ratio $ratio, want < 4): the bare-raise walk is quadratic"; fi
    fi
else no "S0 premise: check does not bind Err in both fixtures (flood: $( grep -o '<s [^>]*>' "$DIR/sflood.xml" | head -2 | tr '\n' ' ' ))"; fi

echo "judged $judged arms"
[ "$judged" -gt 0 ] || no "the gate judged zero arms"
[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
