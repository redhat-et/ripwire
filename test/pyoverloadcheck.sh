#!/usr/bin/env bash
# pyoverloadcheck.sh — PY-OVERLOAD-COLLAPSE: a call never binds a Python `@overload` stub that sits beside its implementation.
#
#   At run time a module or class keeps only the LAST undecorated def of a name; the `@overload` defs are typing stubs. Ingest marks
#   each stub (model.h LocalBindKind::PyOverloadStub, ingest_binds.h pythonOverloadStub) and src/graph.h pythonCollapsedOverloadStubs
#   drops it from the call candidates when the SAME file and scope also hold the implementation. With no implementation beside them
#   (a stub-only module, an `if TYPE_CHECKING:` block, an implementation in another file) the stubs stay as today.
#   --callers still lists every def (defs=), so the stub signatures stay visible; only the call edge moves.
#
# Fixture test/pyoverloadfix/m/ (use.py holds every caller):
#   COLLAPSE (the caller must be a proven caller of the implementation ONLY: of_def= names the impl's ix, unhedged)
#     u      f(1)    ov.py:   two `@overload` stubs + impl                    PY4 (the brief's gate): of_def="3"
#     u2     g(1)    ov2.py:  two `@typing.overload` stubs + impl
#     um     c.m(1)  cls.py:  class C, two stubs + impl, c: C
#     umro   d.m(1)  cls.py:  D(C) inherits the collapsed C.m (MRO)
#   KEEP (no implementation beside the stubs: the row still names both stubs, as today)
#     uh     h(1)    tc.py:   stubs only, under `if TYPE_CHECKING:`
#     uk     k(1)    split_a.py stubs, the implementation in split_b.py (another file: no collapse)
#
# Usage: bash test/pyoverloadcheck.sh [BIN]     (default build/ripwire; exits non-zero on any failure)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/pyoverloadfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home" RIPWIRE_HOME="$TMP/home"; mkdir -p "$HOME"
fail=0; judged=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

if [ ! -x "$BIN" ]; then echo "FAIL: no binary at $BIN"; exit 1; fi
echo "pyoverloadcheck: $( "$BIN" --version 2>/dev/null )"

callers(){ ( cd "$FIX" || exit 1; "$BIN" . --no-cache --callers="$2" --legend=compact ) >"$TMP/$1" 2>/dev/null; local rc=$?
           if [ "$rc" -ne 0 ] || [ ! -s "$TMP/$1" ]; then no "$1: --callers=$2 failed (rc=$rc), so its arms prove nothing"; : >"$TMP/$1"; fi; }
row(){ perl -pe 's/<!--.*?-->//g' "$TMP/$1" | grep -o "<s [^>]*n=\"$2\"[^>]*>" | head -1; }
ofdef(){ printf '%s' "$1" | grep -o 'of_def="[^"]*"'; }
# defs TAG: defs= on the answer's ripwire.callers/v1 root, or NOTHING. defs= rides every --callers root, so an absent one is a
# premise failure (a failed or empty run, a changed root), never a count: no default stands in for it.
defs(){ perl -pe 's/<!--.*?-->//g' "$TMP/$1" | grep -o '<callers schema="ripwire.callers/v1"[^>]*>' | head -1 | grep -o ' defs="[0-9][0-9]*"' | tr -dc 0-9; }
seen(){ head -c 200 "$TMP/$1" | tr '\n' ' '; }

callers f m/ov.py:f
callers g m/ov2.py:g
callers m m/cls.py:C.m
callers h h
callers k k

# arm TAG CALLER WANT_OF_DEF WANT_DEFS: the caller's row carries exactly that of_def=, and the answer still lists every def
for a in 'f|u|of_def="3"|3' 'g|u2|of_def="3"|3' 'm|um|of_def="3"|3' 'm|umro|of_def="3"|3' 'h|uh|of_def="1~s 2~s"|2' 'k|uk|of_def="1~s 2~s"|3'; do
    IFS='|' read -r t c w n <<<"$a"; set -- "$t" "$c" "$w" "$n"; r=$( row "$1" "$2" ); o=$( ofdef "$r" ); d=$( defs "$1" ); judged=$(( judged + 1 ))
    if [ -z "$d" ]; then no "$2: premise: the $1 answer has no defs= on a ripwire.callers/v1 root (saw: '$( seen "$1" )')"
    elif [ -z "$r" ]; then no "$2: no row in the $1 answer (the arm judged nothing)"
    elif [ "$o" = "$3" ] && [ "$d" = "$4" ] && ! printf '%s' "$r" | grep -q 'via="name"'; then ok "$2: $o with defs=$d (row: $r)"
    else no "$2: expected $3 with defs=$4, got ${o:-no of_def} with defs=$d (row: $r)"; sed 's/^/        | /' "$TMP/$1"; echo; fi
done

# determinism and warm == cold on the PY4 answer
rc=0
( cd "$FIX" && "$BIN" . --cache="$TMP/c.bin" --callers=m/ov.py:f --legend=compact ) >"$TMP/cold" 2>/dev/null || rc=1
( cd "$FIX" && "$BIN" . --cache="$TMP/c.bin" --callers=m/ov.py:f --legend=compact ) >"$TMP/warm" 2>/dev/null || rc=1
judged=$(( judged + 1 ))
if [ "$rc" -eq 0 ] && [ -s "$TMP/f" ] && cmp -s "$TMP/f" "$TMP/cold" && cmp -s "$TMP/cold" "$TMP/warm"; then ok "warm == cold == --no-cache"
else no "cache changes the answer (or a run failed / answered nothing)"; fi

if [ "$judged" -ne 7 ]; then no "judged $judged arms, expected 7"; fi
if [ "$fail" -eq 0 ]; then echo "ALL PASS (judged=$judged)"; else echo "SOME CHECKS FAILED"; exit 1; fi
