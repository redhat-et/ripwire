#!/usr/bin/env bash
# formatlinescheck.sh — --format=lines (src/lineform.h, lane FORMAT-LINES): the finished page of the ten row verbs re-encoded as one
# line per result, `LOC SYM ROLE [k=v ...] [| TEXT]`, with '#' header/section/#also/#next lines and TAB-prefixed body lines.
# The arms (every one counts what it saw and fails on zero) are test/formatlines.py's:
#   (F1) all ten verbs: '#VERB' first, every line on the grammar, the page's exit code, one record per page row
#   (F2) each record at its page row's location (path, L, and E where the page prints one); every path:L-E inside its file
#   (F3) refused (exit 1, empty stdout) beside --json / --format=columnar / an asked --legend= / --rows=elements, on --hotspots,
#        and when a flag outside the ten answers first (--batch, a verb that wins dispatch)
#   (F4) a paged --for followed by '#next' serves the whole answer's records
#   (F5) deterministic
#   (F6) a cut --grep / --regex page's #next answers in lines; (F7) a --for file page keeps its names as SYM, its count as n=
# The default page is untouched by construction (the form is a pass over its bytes, main.cpp runAsLines); the lane's base-vs-lane
# cmp over three repos is where that was measured.
set -u
export PYTHONDONTWRITEBYTECODE=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" formatlinescheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "formatlinescheck: python3 required"; exit 2; }
echo "formatlinescheck: BIN=$BIN"
python3 "$ROOT/test/formatlines.py" "$BIN"
rc=$?
[ "$rc" -eq 0 ] && echo "formatlinescheck: PASS" || echo "formatlinescheck: FAIL"
exit "$rc"
