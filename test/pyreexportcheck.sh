#!/usr/bin/env bash
# pyreexportcheck.sh — issue #935: `import pkg; pkg.f()` where pkg/__init__.py re-exports f from a submodule
# (`from .templating import f`) is a call of the submodule's f. Before this fix pythonModuleReceiver admitted the call only
# when the module file the receiver names (pkg/__init__.py) WAS the target's file, so `--callers=f` listed the direct importer
# and dropped every `pkg.f()` caller. The fix admits it when that package file's own memberImportFile entry for the called name
# (the one module file `from m import f [as g]` names) is the target's file. Star imports are not read (v1).
#
# Fixture test/pyreexportfix:
#   mylib/__init__.py + mylib/templating.py   re-export of render_template (the issue's reproduction)
#   app/views.py        import mylib ; mylib.render_template(..) in index() and about()   -> MUST be callers
#   app/direct.py       from mylib.templating import render_template ; home()             -> caller (already was)
#   app/plain_views.py  import plain ; plain.render_template(..)   plain/ re-exports nothing -> MUST stay out
#   app/rebound_views.py  mylib = make() at module scope, then mylib.render_template(..)    -> MUST stay out
#   app/shadow_views.py   def f(mylib): mylib.render_template(..)  (a parameter)            -> MUST stay out
#   twin/__init__.py    try: from .primary import render_twin / except: from .fallback import render_twin
#                       app/twin_views.py twin.render_twin(..)    name bound to two files (kNoFile) -> MUST stay out
#   selfdef/__init__.py imports render_own from .impl, then defs its own render_own
#                       app/own_views.py selfdef.render_own(..)   the package rebinds the name   -> MUST stay out
#
# Every arm reads the answer's own rows: a run that fails, prints no schema, or finds no definition of the queried name
# (defs="0") fails the arm instead of passing it vacuously. Usage: bash test/pyreexportcheck.sh [BIN]
set -u
export RIPWIRE_NO_ROWLINES=1   # this gate reads <s n=..> rows as elements (see test/rowlinescheck.sh)
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/lib/clean-env.sh"
BIN=${1:-${RIPWIRE_BIN:-$HERE/../build/ripwire}}
case "$BIN" in /*) ;; *) BIN=$PWD/$BIN ;; esac
FIX="$HERE/pyreexportfix"
echo "pyreexportcheck: BIN=$BIN FIX=$FIX"
[ -x "$BIN" ] || { echo "pyreexportcheck: no binary at $BIN"; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/pyreexportcheck.XXXXXX")
trap 'rm -rf "$T"' EXIT
fail=0
ok() { printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no() { printf '  FAIL  %s\n' "$*"; fail=1; }

# ask TARGET -> $T/out, and sets $defs $count $callers (the caller names, one per line) or fails the run
ask() {
    defs=; count=; callers=
    "$BIN" "$FIX" "--callers=$1" --no-cache --legend=compact </dev/null >"$T/out" 2>/dev/null || { no "$1: run failed"; return 1; }
    grep -q 'schema="ripwire.callers/v1"' "$T/out" || { no "$1: no callers answer"; return 1; }
    defs=$( sed -n 's/.*<callers [^>]*defs="\([0-9]*\)".*/\1/p' "$T/out" )
    count=$( sed -n 's/.*<callers [^>]*count="\([0-9]*\)".*/\1/p' "$T/out" )
    callers=$( grep -o '<s [^>]*' "$T/out" | sed -n 's/.* n="\([^"]*\)".*/\1/p' | sort )
    if [ "${defs:-0}" -lt 1 ]; then no "$1: defs=${defs:-?} — the queried definition was not found (vacuous arm)"; return 1; fi
    return 0
}
has() { printf '%s\n' "$callers" | grep -qx "$1"; }
# want CALLER LABEL: PASS iff CALLER is listed;  wantnot CALLER LABEL: PASS iff it is not (if/else, never `A && no || ok`)
want()    { if has "$1"; then ok "$2: lists $1"; else no "$2: missing caller $1"; fi; }
wantnot() { if has "$1"; then no "$2: wrongly lists $1"; else ok "$2: refuses $1"; fi; }

# positive: the issue's reproduction, by bare name
if ask render_template; then
    if [ "$count" = 3 ]; then ok "render_template: count=3"; else no "render_template: count=$count, want 3"; sed 's/^/        | /' "$T/out"; fi
    for c in index about home; do want "$c" render_template; done
    # negatives against the same answer: none of these may be listed
    for c in uses_plain uses_rebound_module uses_shadowed_param uses_twin uses_own; do
        wantnot "$c" render_template
    done
fi
# positive, file-qualified: the three callers bind the submodule's definition and nothing else
if ask mylib/templating.py:render_template; then
    if [ "$count" = 3 ]; then ok "mylib/templating.py:render_template: count=3"; else no "mylib/templating.py:render_template: count=$count, want 3"; fi
fi

# negatives by file-qualified target: the caller must be absent, and the definition must exist (ask enforces defs>=1)
neg() {   # $1 target  $2 caller  $3 label
    if ask "$1"; then wantnot "$2" "$3: $1"; fi
}
neg twin/primary.py:render_twin   uses_twin "re-export bound to two files (primary)"
neg twin/fallback.py:render_twin  uses_twin "re-export bound to two files (fallback)"
neg selfdef/impl.py:render_own    uses_own  "package defines the name itself"

# warm cache == cold == --no-cache, byte for byte
"$BIN" "$FIX" --callers=render_template --no-cache --legend=compact >"$T/nc" 2>/dev/null
"$BIN" "$FIX" --callers=render_template --cache="$T/c.bin" --legend=compact >"$T/cold" 2>/dev/null
"$BIN" "$FIX" --callers=render_template --cache="$T/c.bin" --legend=compact >"$T/warm" 2>/dev/null
[ -s "$T/nc" ] || no "no-cache answer is empty"
if cmp -s "$T/nc" "$T/cold" && cmp -s "$T/cold" "$T/warm"; then ok "warm == cold == --no-cache"; else no "cache answers differ"; fi
"$BIN" "$FIX" --no-cache >"$T/d1" 2>/dev/null
"$BIN" "$FIX" --no-cache >"$T/d2" 2>/dev/null
if cmp -s "$T/d1" "$T/d2" && [ -s "$T/d1" ]; then ok "deterministic (two --no-cache maps identical)"; else no "map is empty or non-deterministic"; fi

if [ "$fail" -eq 0 ]; then echo "ALL PASS"; else echo "SOME CHECKS FAILED"; exit 1; fi
