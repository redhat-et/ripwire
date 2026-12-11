#!/usr/bin/env bash
# pyimportpinscheck.sh — PY-IMPORT-PINS: a Python call is bound when the caller's own imports prove ONE in-repo definition.
#
#   Part A (src/graph.h pythonRenamedImportPin / pythonImportEndpoint): a plain `from p.a import f` pins `f()` to p/a.py's f even when
#     another imported module (p/bb.py) defines an f too — before, the name ladder saw two imported candidates and declined the call.
#     A from-import inside the caller's own def pins the same way (ExternalVetoTables::scopedMemberImport).
#   Part B (src/graph.h pythonPackageMayBindMember + src/pygetattr.h): `from pkg import _ops as ops; ops.marlin()` binds the submodule
#     pkg/_ops.py although pkg/__init__.py defines a module `__getattr__` (PEP 562), when that `__getattr__` returns only under name tests
#     and raises AttributeError on its fall-through path, and `_ops` appears nowhere in pkg/__init__.py.
#
# Fixture test/pyimportpinsfix/<arm>/ (each arm is its own root; fixtures from the 12-07 resolve-gaps study, gates py-pin2 / py-getattr /
# py-getattr-guard, plus the arms below):
#   POSITIVE (u must be a proven caller: a row with no via="name" / split / ~ hedge)
#     pin2          c.py: from p.bb import g ; from p.a import f ; u(): f(1)         --callers=p/a.py:f
#     local         c.py: from p.bb import g ; u(): from p.a import f ; f(g())        --callers=p/a.py:f   (a function-local import)
#     getattr       pkg/__init__.py: def __getattr__(name): raise AttributeError     --callers=pkg/_ops.py:marlin
#     getattrlazy   vllm's shape: MODULE_ATTRS + `if name in MODULE_ATTRS: return … else: raise AttributeError`, under `else:` of TYPE_CHECKING
#     getattrtest   `if name == "legacy": return 42`, and the file also names AttributeError in an `except (ImportError, AttributeError):`
#   NEGATIVE / GUARD (u must NOT be a proven caller; the call site must still be seen: a declined or hedged count > 0)
#     star          c.py also star-imports p.st (it may bind f): no pin
#     rebind        c.py rebinds f at module scope (`f = g`): no pin
#     getattrguard  __getattr__ returns another module for "_ops": the submodule never binds
#     getattrname   MODULE_ATTRS names "_ops": the name test may answer it, so the submodule never binds
#     getattrconcat   `if name in ("_ops_real"):` is a substring test of a parenthesized str (not a tuple): "_ops" may answer
#     getattrimplicit `if name in ("_o" "ps", "zz"):` concatenates to "_ops": the display holds it, so it may answer
#     getattrrebind   `name = "_" + name.lstrip("_")` rebinds the parameter before the test: the compared literal says nothing
#     getattryield    the hook says `yield`: a generator answers every name and never raises (CR #1023)
#     getattrshadow   `AttributeError = RuntimeError` at module scope: the hook's raise is no AttributeError (CR #1023)
#     getattrrebound  `__getattr__ = lambda key: object()` after the def: Python calls the lambda, which answers every name (CR #1023)
#
# Usage: bash test/pyimportpinscheck.sh [BIN]     (default build/ripwire; exits non-zero on any failure)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/pyimportpinsfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home" RIPWIRE_HOME="$TMP/home"; mkdir -p "$HOME"
fail=0; judged=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

if [ ! -x "$BIN" ]; then echo "FAIL: no binary at $BIN"; exit 1; fi
echo "pyimportpinscheck: $( "$BIN" --version 2>/dev/null )"

# callers ARM SYM: the --callers answer for SYM in fixture ARM, into $TMP/ARM; a failed query fails the arm (it proved nothing)
callers(){ ( cd "$FIX/$1" || exit 1; "$BIN" . --no-cache --callers="$2" --legend=compact ) >"$TMP/$1" 2>/dev/null; local rc=$?
           if [ "$rc" -ne 0 ] || [ ! -s "$TMP/$1" ]; then no "$1: --callers=$2 failed (rc=$rc), so its arm proves nothing"; return 1; fi; return 0; }
row(){ perl -pe 's/<!--.*?-->//g' "$TMP/$1" | grep -o '<s [^>]*n="u"[^>]*>' | head -1; }
# the sites the answer judged about SYM: its proven/hedged callers (count=) plus the calls it declined (declined_calls=)
seen(){ local c d; c=$( grep -o ' count="[0-9]*"' "$TMP/$1" | head -1 | tr -dc 0-9 ); d=$( grep -o 'declined_calls="[0-9]*"' "$TMP/$1" | head -1 | tr -dc 0-9 )
        echo $(( ${c:-0} + ${d:-0} )); }

for a in "pin2 p/a.py:f" "local p/a.py:f" "getattr pkg/_ops.py:marlin" "getattrlazy pkg/_ops.py:marlin" \
         "getattrtest pkg/_ops.py:marlin"; do
    set -- $a
    callers "$1" "$2" || continue
    r=$( row "$1" ); n=$( seen "$1" ); judged=$(( judged + 1 ))
    if [ -n "$r" ] && ! printf '%s' "$r" | grep -q 'via="name"\|prov="split"\|~s\|~n'; then ok "$1: u is a proven caller of $2 (sites seen=$n; row: $r)"
    else no "$1: expected u as a proven caller of $2 (sites seen=$n; row: ${r:-none})"; { sed "s/<!--.*-->//; s/^/        | /" "$TMP/$1"; echo; }; fi
done
for a in "star p/a.py:f" "rebind p/a.py:f" "getattrguard pkg/_ops.py:marlin" "getattrname pkg/_ops.py:marlin" \
         "getattrconcat pkg/_ops.py:marlin" "getattrimplicit pkg/_ops.py:marlin" "getattrrebind pkg/_ops.py:marlin" \
         "getattryield pkg/_ops.py:marlin" "getattrshadow pkg/_ops.py:marlin" "getattrrebound pkg/_ops.py:marlin"; do
    set -- $a
    callers "$1" "$2" || continue
    r=$( row "$1" ); n=$( seen "$1" ); judged=$(( judged + 1 ))
    if [ "$n" -eq 0 ]; then no "$1: the answer judged no call site of $2 (seen=0): the arm proves nothing"
    elif [ -n "$r" ] && ! printf '%s' "$r" | grep -q 'via="name"\|prov="split"\|~s\|~n'; then no "$1: u bound as a proven caller of $2 (must stay declined; row: $r)"
    else ok "$1: u is not a proven caller of $2 (sites seen=$n; row: ${r:-none})"; fi
done

# determinism and warm == cold on the vllm-shaped arm
rc=0
( cd "$FIX/getattrlazy" && "$BIN" . --no-cache --callers=pkg/_ops.py:marlin ) >"$TMP/d1" 2>/dev/null || rc=1
( cd "$FIX/getattrlazy" && "$BIN" . --cache="$TMP/c.bin" --callers=pkg/_ops.py:marlin ) >"$TMP/cold" 2>/dev/null || rc=1
( cd "$FIX/getattrlazy" && "$BIN" . --cache="$TMP/c.bin" --callers=pkg/_ops.py:marlin ) >"$TMP/warm" 2>/dev/null || rc=1
judged=$(( judged + 1 ))
if [ "$rc" -eq 0 ] && [ -s "$TMP/d1" ] && cmp -s "$TMP/d1" "$TMP/cold" && cmp -s "$TMP/cold" "$TMP/warm"; then ok "warm == cold == --no-cache"
else no "cache changes the answer (or a run failed / answered nothing)"; fi

if [ "$judged" -ne 16 ]; then no "judged $judged arms, expected 16"; fi
if [ "$fail" -eq 0 ]; then echo "ALL PASS (judged=$judged)"; else echo "SOME CHECKS FAILED"; exit 1; fi
