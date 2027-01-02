#!/usr/bin/env bash
# qdnamesakecheck.sh — Q4 NEAR-NAMESAKE gate (src/qdnamesake.h): --quality-delta's <namesakes> section lists each NEW function whose
# name-subtoken Jaccard with an existing function in an untouched file is >= 0.5 at the same parameter count, with the callee-set
# Jaccard and a size-matched chance control beside it. Report-only: never a row, never counted, never gating.
#
# The fixture: four existing two-line Python functions in untouched files (the pool), four new ones, every function two lines (one
# size band, bit_width(2) = 2), so the chance control is computable by hand:
#   pool  util/text.py  parse_header_line(line, sep) -> split_fields     namesake of parse_header_text (2 of 4 subtokens)  hit
#         util/text.py  split_fields(s)                                    none                                               miss
#         util/more.py  parse_header_text(line, sep)                       namesake of parse_header_line                      hit
#         util/cfg.py   load_config_file(path)                             none                                               miss
#   new   app/reader.py parse_header_lines(line, sep) -> split_fields      sim .50 with both parse_header_*: callee overlap picks _line
#         app/reader.py load_config_file(path, mode, extra)                same name, other arity: no row
#         app/reader.py unrelated_thing(a)                                 no namesake
#         util/other.py build_index_maps(a)                                its namesake build_index_map is in the SAME (touched) file
#         tests/test_reader.py parse_header_lines(line, sep)               a test file: not judged
#   (A) one nn row: parse_header_lines -> parse_header_line at util/text.py:1, sim=0.50 callee_sim=1.00 arity=2
#   (B) the arity, touched-file and test-path exclusions: no other row; new_fns=4 (the test file's copy not judged), pool=4
#       (build_index_map, in a file this change added a function to, is not in the pool)
#   (C) chance control: chance=0.50 chance_n=4 (2 of the 4 pool functions have a namesake), expected=2.0 banded=4
#   (D) report-only: regressions=/gating= equal the run with the namesake renamed away; exit status equal
#   (E) legend: the full legend defines the section; the compact legend defines new_fns= and callee_sim=
#   (F) the --json twin carries the same row
#   (G) determinism: two runs byte-identical
#   (H) a one-word new function still TOUCHES its file: util/x.py gains run() (not judged), so its parse_header_text leaves the
#       pool (pool=1) and the one row names util/text.py's parse_header_line
#   (I) chance unknown is not zero: that new function is 6 lines (band 3) while every pool function is 2 (band 2), so its band
#       has no sample: chance_n=0 and NO chance= on either surface (banded=0, expected=0.0)
# Usage: test/qdnamesakecheck.sh [BIN]   (default build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdnamesakecheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qdnamesakecheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )
attr(){ printf '%s' "$1" | sed -nE "s/.* $2=\"([^\"]*)\".*/\1/p"; }

R="$TMP/repo"; mkdir -p "$R/util" "$R/app" "$R/tests"
printf 'def parse_header_line(line, sep):\n    return split_fields(line)\ndef split_fields(s):\n    return s.split()\n' >"$R/util/text.py"
printf 'def parse_header_text(line, sep):\n    return str(line)\n' >"$R/util/more.py"
printf 'def load_config_file(path):\n    return open(path)\n' >"$R/util/cfg.py"
printf 'def build_index_map(a):\n    return list(a)\n' >"$R/util/other.py"
"${G[@]}" -C "$R" init -q && "${G[@]}" -C "$R" add -A && "${G[@]}" -C "$R" commit -qm base
printf 'from util.text import split_fields\ndef parse_header_lines(line, sep):\n    return split_fields(line)\ndef load_config_file(path, mode, extra):\n    return open(path, mode)\ndef unrelated_thing(a):\n    return a\n' >"$R/app/reader.py"
printf 'def build_index_maps(a):\n    return list(a)\n' >>"$R/util/other.py"
printf 'def parse_header_lines(line, sep):\n    return line\n' >"$R/tests/test_reader.py"

run(){ ( cd "$R" && "$BIN" . --quality-delta "$@" ); }
run --legend=full >"$TMP/full" 2>"$TMP/err"; rc=$?
sec="$( grep -oE '<namesakes [^>]*>' "$TMP/full" )"
rows="$( grep -oE '<nn [^>]*/>' "$TMP/full" )"
nrows="$( printf '%s' "$rows" | grep -c '<nn ' )"

# (A)
r="$( printf '%s\n' "$rows" | grep 'n="parse_header_lines"' )"
if [ -n "$r" ] && [ "$( attr "$r" of )" = parse_header_line ] && [ "$( attr "$r" of_p )" = util/text.py:1 ] && [ "$( attr "$r" p )" = app/reader.py:2 ] \
   && [ "$( attr "$r" sim )" = 0.50 ] && [ "$( attr "$r" callee_sim )" = 1.00 ] && [ "$( attr "$r" arity )" = 2 ]; then
    ok "(A) parse_header_lines -> parse_header_line (util/text.py:1), sim=0.50 callee_sim=1.00 arity=2: the callee overlap broke the name tie"
else no "(A) want parse_header_lines -> parse_header_line util/text.py:1 sim=0.50 callee_sim=1.00 arity=2; got '${r:-none}' (rc=$rc, section '${sec:-none}', stderr $( head -c 300 "$TMP/err" ))"; fi

# (B)
if [ "$nrows" = 1 ] && [ "$( attr "$sec" new_fns )" = 4 ] && [ "$( attr "$sec" pool )" = 4 ] && [ "$( attr "$sec" n )" = 1 ]; then
    ok "(B) one row; arity mismatch, same-file namesake and test file excluded; new_fns=4 pool=4"
else no "(B) want 1 row, new_fns=4 pool=4 n=1; got $nrows rows, section '${sec:-none}'"; fi

# (C)
if [ "$( attr "$r" chance )" = 0.50 ] && [ "$( attr "$r" chance_n )" = 4 ] && [ "$( attr "$sec" expected )" = 2.0 ] && [ "$( attr "$sec" banded )" = 4 ]; then
    ok "(C) chance=0.50 over chance_n=4 (2 of 4 pool functions have a namesake); expected=2.0 over banded=4"
else no "(C) want chance=0.50 chance_n=4 expected=2.0 banded=4; got row '${r:-none}', section '${sec:-none}'"; fi

# (D) the same tree with the namesake renamed away: the root counts and the exit status must not move
sed -i.bak 's/parse_header_lines/zz_quux_frob/' "$R/app/reader.py" && rm -f "$R/app/reader.py.bak"
run --legend=full >"$TMP/renamed" 2>/dev/null; rc2=$?
rootof(){ grep -oE '<quality-delta [^>]*>' "$1" | head -1; }
a="$( rootof "$TMP/full" )"; b="$( rootof "$TMP/renamed" )"
if [ "$rc" = "$rc2" ] && [ "$( attr "$a" regressions )" = "$( attr "$b" regressions )" ] && [ "$( attr "$a" gating )" = "$( attr "$b" gating )" ] \
   && [ "$( grep -c '<nn ' "$TMP/renamed" )" = 0 ]; then
    ok "(D) report-only: regressions=$( attr "$a" regressions ) gating=$( attr "$a" gating ) rc=$rc with and without the namesake"
else no "(D) the namesake moved a count or the exit status: rc $rc vs $rc2; '$a' vs '$b'"; fi
sed -i.bak 's/zz_quux_frob/parse_header_lines/' "$R/app/reader.py" && rm -f "$R/app/reader.py.bak"

# (E)
run --legend=compact >"$TMP/compact" 2>/dev/null
if grep -q 'namesakes lists NEW functions' "$TMP/full" && grep -q 'new_fns=' "$TMP/compact" && grep -q 'callee_sim=' "$TMP/compact"; then
    ok "(E) the full legend defines the section; the compact legend defines new_fns= and callee_sim="
else no "(E) a legend is missing the namesakes definitions"; fi

# (F)
run --json >"$TMP/json" 2>/dev/null
if grep -q '"namesakes":{"new_fns":4,"n":1,' "$TMP/json" && grep -q '"n":"parse_header_lines","of":"parse_header_line"' "$TMP/json"; then
    ok "(F) the --json twin carries the section and the row"
else no "(F) --json lacks the namesakes section: $( grep -o '"namesakes".\{0,200\}' "$TMP/json" | head -1 )"; fi

# (G)
run --legend=full >"$TMP/again" 2>/dev/null
if cmp -s "$TMP/full" "$TMP/again"; then ok "(G) deterministic: two runs byte-identical"; else no "(G) two runs differ"; fi

# (H)/(I) a second repo: a file gaining only a one-word function is still touched, and an unsampled band prints no chance=
R2="$TMP/repo2"; mkdir -p "$R2/util" "$R2/app"
printf 'def parse_header_line(line, sep):\n    return str(line)\n' >"$R2/util/text.py"
printf 'def parse_header_text(line, sep):\n    return str(sep)\n' >"$R2/util/x.py"
"${G[@]}" -C "$R2" init -q && "${G[@]}" -C "$R2" add -A && "${G[@]}" -C "$R2" commit -qm base
printf 'def run():\n    return 1\n' >>"$R2/util/x.py"
printf 'def parse_header_lines(line, sep):\n    a = str(line)\n    b = a.strip()\n    c = b.lower()\n    d = c.upper()\n    return d\n' >"$R2/app/reader.py"
( cd "$R2" && "$BIN" . --quality-delta --legend=full ) >"$TMP/r2" 2>/dev/null
( cd "$R2" && "$BIN" . --quality-delta --json ) >"$TMP/r2j" 2>/dev/null
sec2="$( grep -oE '<namesakes [^>]*>' "$TMP/r2" )"; r2="$( grep -oE '<nn [^>]*/>' "$TMP/r2" )"
if [ "$( attr "$sec2" pool )" = 1 ] && [ "$( attr "$sec2" new_fns )" = 1 ] && [ "$( printf '%s\n' "$r2" | grep -c '<nn ' )" = 1 ] \
   && [ "$( attr "$r2" of_p )" = util/text.py:1 ]; then
    ok "(H) run() touched util/x.py: pool=1, the one row names util/text.py:1"
else no "(H) want pool=1 new_fns=1 and one row of util/text.py:1; got section '${sec2:-none}', rows '${r2:-none}'"; fi
if [ -n "$r2" ] && [ "$( attr "$r2" chance_n )" = 0 ] && ! printf '%s' "$r2" | grep -q ' chance=' && [ "$( attr "$sec2" banded )" = 0 ] \
   && grep -q '"chance_n":0' "$TMP/r2j" && ! grep -q '"chance":' "$TMP/r2j"; then
    ok "(I) an unsampled band: chance_n=0 and no chance= in XML or JSON (banded=0)"
else no "(I) want chance_n=0 with chance= absent on both surfaces; got row '${r2:-none}', json $( grep -o '"chance[^,}]*' "$TMP/r2j" | tr '\n' ' ' )"; fi

[ "$fail" = 0 ] && echo "qdnamesakecheck: PASS" || echo "qdnamesakecheck: FAIL"
exit "$fail"
