#!/usr/bin/env bash
# grepcasecheck.sh — gate for #1203: --grep/--regex's case mode (--case=, case_hits=, case_only=, (?i)).
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "grepcasecheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
H="$WORK/home"; mkdir -p "$H"
C="$WORK/corpus"; mkdir -p "$C/src"
cat > "$C/src/ledger.py" <<'PY'
def emitGrepReport(rows):
    # the pageOffset of every ledger row, pageOffset counted once
    return rows

def other_helper():
    return 1
PY
# twice.py: TWO occurrences of the folded reading on ONE line (case_hits= counts lines, as hits= does).
cat > "$C/src/twice.py" <<'PY'
def twice():
    return pageOffset + pageOffset
PY
# commentonly.py: the ONLY folded hit is a comment, which the default code tier suppresses.
cat > "$C/src/commentonly.py" <<'PY'
def comment_only():
    # PageOffset appears in this comment and nowhere else
    return 1
PY
for i in 1 2 3 4 5 6 7 8; do printf 'def emit_%d():\n    return emitGrepReport(%d)\n' "$i" "$i" > "$C/src/emit$i.py"; done
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
run(){ ( cd "$C" && HOME="$H" TMPDIR="$WORK/" "$BIN" "$C" --no-cache "$@" < /dev/null 2>/dev/null ); }
# the refusal text lives on stderr: a gate that reads only stdout proves nothing about a refusal
runerr(){ ( cd "$C" && HOME="$H" TMPDIR="$WORK/" "$BIN" "$C" --no-cache "$@" < /dev/null 2>&1 >/dev/null ); }
# read the ROOT tag only: the legend prose above it spells hits= and case_hits= as illustration
root_of(){ printf '%s' "$1" | grep -o '<grep [^>]*>' | head -1; }
hits_of(){ root_of "$1" | grep -o ' hits="[0-9]*"' | head -1 | grep -o '[0-9]*'; }
case_of(){ root_of "$1" | grep -o ' case_hits="[0-9]*"' | head -1 | grep -o '[0-9]*'; }
only_of(){ root_of "$1" | grep -o ' case_only="[0-9]*"' | head -1 | grep -o '[0-9]*'; }
next_of(){ root_of "$1" | grep -o ' next="[^"]*"' | head -1; }
unindexed_of(){ root_of "$1" | grep -o ' unindexed_hits="[0-9]*"' | head -1 | grep -o '[0-9]*'; }
mcp(){ printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$C\",\"pattern\":\"$1\"${2:-}}}}" | ( cd "$C" && HOME="$H" TMPDIR="$WORK/" "$BIN" --mcp 2>/dev/null ); }
# the payload rides as an escaped JSON STRING inside content[0].text, so read it with a parser, not a grep
mcp_field(){ python3 -c '
import json, sys
try:
    print( json.loads( json.loads( sys.stdin.readline() )[ "result" ][ "content" ][ 0 ][ "text" ] ).get( sys.argv[1], "" ) )
except Exception:
    print( "" )
' "$1"; }

# ── (A) the default is smart
out="$( run --grep=emitgrepreport )"; n="$( hits_of "$out" )"
if [ -n "$n" ] && [ "$n" -gt 0 ]; then ok "(A) the default is smart: an all-lowercase pattern finds emitGrepReport ($n hits)"; else no "(A) --grep=emitgrepreport answered $n hits at the default — smart-case is not on"; fi
out="$( run --grep=emitGrepReport )"; n="$( hits_of "$out" )"
if [ -n "$n" ] && [ "$n" -gt 0 ] && printf '%s' "$out" | grep -q 'case_hits='; then no "(A) a pattern holding an upper-case letter must stay byte-exact, and it reported a folded reading"
elif [ -n "$n" ] && [ "$n" -gt 0 ]; then ok "(A) a pattern with an upper-case letter stays byte-exact ($n hits)"; else no "(A) --grep=emitGrepReport answered $n hits"; fi

# ── (B) --case=sensitive / --case=insensitive
out="$( run --grep=emitgrepreport --case=sensitive )"
if [ "$( hits_of "$out" )" = "0" ]; then ok "(B) --case=sensitive compares bytes: the lowercase pattern answers 0"; else no "(B) --case=sensitive did not turn the fold off (hits=$( hits_of "$out" ))"; fi
out="$( run --grep=EMITGREPREPORT --case=insensitive )"
if [ -n "$( hits_of "$out" )" ] && [ "$( hits_of "$out" )" -gt 0 ] && ! printf '%s' "$out" | grep -q 'case_hits='; then ok "(B) --case=insensitive folds a pattern that holds an upper-case letter"; else no "(B) --case=insensitive did not fold an upper-case pattern"; fi

# ── (C) the closed value set
msg="$( cd "$C" && HOME="$H" TMPDIR="$WORK/" "$BIN" "$C" --no-cache --grep=emitgrepreport --case=bogus < /dev/null 2>&1 )"
if printf '%s' "$msg" | grep -q 'unknown value' && printf '%s' "$msg" | grep -q 'sensitive|insensitive|smart'; then ok "(C) --case=bogus refuses and names the set"; else no "(C) --case=bogus did not refuse with the closed value set: $msg"; fi

# ── (D) the case-only zero is disclosed, and its legend clause rides with it
out="$( run --grep=emitgrepreport --case=sensitive )"; ch="$( case_of "$out" )"
if [ -n "$ch" ] && [ "$ch" -gt 0 ]; then ok "(D) a case-only zero discloses what the folded reading finds (case_hits=$ch)"; else no "(D) a zero-hit sensitive answer carried no case_hits="; fi
if printf '%s' "$( run --grep=emitgrepreport --case=sensitive --legend=full )" | grep -q 'case_hits= (present only'; then ok "(D) the full legend defines case_hits= where the reader meets it"; else no "(D) case_hits= is emitted with no legend clause defining it"; fi
out="$( run --grep=zzzNoSuchNameZzz --case=sensitive )"
if [ "$( hits_of "$out" )" = "0" ] && ! printf '%s' "$out" | grep -q 'case_hits='; then ok "(D) a true zero (the folded reading is empty too) carries no case_hits="; else no "(D) a true zero carried case_hits="; fi

# ── (G) case_hits= IS the folded re-run's hits=: the probe runs the answer's own pipeline
for pat in pageoffset emitgrepreport; do
    fold_hits="$( hits_of "$( run --grep=$pat )" )"; zero_case="$( case_of "$( run --grep=$pat --case=sensitive )" )"
    if [ "$fold_hits" = "$zero_case" ]; then ok "(G) case_hits= equals the folded re-run's hits= for $pat ($fold_hits)"; else no "(G) case_hits=$zero_case disagrees with the folded re-run's hits=$fold_hits for $pat"; fi
done
if [ "$( hits_of "$( run --grep=pageoffset )" )" = "1" ]; then ok "(G) premise: twice.py's two occurrences on one line count as ONE line (hits=1)"; else no "(G) premise: the twice.py fixture no longer folds to one line (hits=$( hits_of "$( run --grep=pageoffset )" ))"; fi

# ── (I) --regex takes --case= too, so its zero-hit answer discloses case_hits= the same way
rx_root="$( root_of "$( run --regex=emitgrepreport --case=sensitive )" )"
rx_hits="$( printf '%s' "$rx_root" | grep -o ' hits="[0-9]*"' | head -1 | grep -o '[0-9]*' )"
rx_case="$( printf '%s' "$rx_root" | grep -o ' case_hits="[0-9]*"' | head -1 | grep -o '[0-9]*' )"
rx_fold="$( hits_of "$( run --regex=emitgrepreport --case=insensitive )" )"
if [ "$rx_hits" = "0" ] && [ -n "$rx_case" ] && [ "$rx_case" = "$rx_fold" ]; then ok "(I) a --regex case-only zero discloses case_hits=$rx_case, equal to its folded re-run's hits="; else no "(I) --regex case-only zero: hits=$rx_hits case_hits=$rx_case folded=$rx_fold"; fi

# ── (H) the --case= mode rides the continuation; the default (smart) pays nothing
nx="$( next_of "$( run --grep=emitGrepReport --case=insensitive --limit=1 )" )"
if printf '%s' "$nx" | grep -q 'case=insensitive'; then ok "(H) a --case=insensitive cut page's next= replays the case mode"; else no "(H) the --case=insensitive next= dropped the case mode: $nx"; fi
pnx="$( next_of "$( run --grep=emitGrepReport --limit=1 )" )"
if printf '%s' "$pnx" | grep -q 'case='; then no "(H) a default next= spelled a --case= flag: $pnx"; else ok "(H) a default run's next= carries no --case= (smart is the default)"; fi

# ── (E) determinism and well-formedness
a="$( run --grep=emitgrepreport )"; b="$( run --grep=emitgrepreport )"
if [ "$a" = "$b" ] && [ -n "$a" ]; then ok "(E) two runs are byte-identical"; else no "(E) two runs differ (or the run printed nothing)"; fi
for f in "$a" "$( run --grep=emitgrepreport --case=sensitive )"; do
    if printf '%s' "$f" | xmllint --noout - 2>/dev/null; then ok "(E) the answer is well-formed XML"; else no "(E) an answer is not well-formed XML"; fi
done

# ── (F) the MCP twin agrees
cli_hits="$( hits_of "$( run --grep=emitgrepreport )" )"
got="$( mcp emitgrepreport | mcp_field total )"
if [ "$got" = "$cli_hits" ]; then ok "(F) the MCP grep answers the same total as the CLI by default ($cli_hits)"; else no "(F) the MCP grep's default total ($got) disagrees with the CLI's ($cli_hits)"; fi
res="$( mcp emitgrepreport ',"case":"bogus"' )"
if printf '%s' "$res" | grep -q 'invalid value for field: case'; then ok "(F) the MCP case argument refuses an unknown value"; else no "(F) the MCP case argument did not refuse bogus: $( printf '%s' "$res" | head -c 200 )"; fi
got="$( mcp emitgrepreport ',"case":"sensitive"' | mcp_field total )"
if [ "$got" = "0" ]; then ok "(F) the MCP case=sensitive answers the zero the CLI does"; else no "(F) the MCP case=sensitive did not answer 0 (total=$got)"; fi

# ── (J) the MCP continuation replays the case mode, and its zero-hit answer discloses case_hits=
nx="$( mcp emitGrepReport ',"case":"insensitive","limit":1' | mcp_field next )"
if printf '%s' "$nx" | grep -q 'case=insensitive'; then ok "(J) the MCP cut page's next= replays the case mode"; else no "(J) the MCP next= dropped the case mode: $nx"; fi
ch="$( mcp emitgrepreport ',"case":"sensitive"' | mcp_field case_hits )"
if [ -n "$ch" ] && [ "$ch" != "0" ]; then ok "(J) the MCP zero-hit answer discloses case_hits=$ch"; else no "(J) the MCP case-only zero carried no case_hits="; fi

# ── (K) the MCP next= on the REGEX-SHAPED branch carries the case mode too (the CLI grepRootNext twin)
nxr="$( mcp 'emitGrepReport|other' ',"case":"insensitive"' | mcp_field next )"
if printf '%s' "$nxr" | grep -q 'case=insensitive'; then ok "(K) the MCP regex-shaped next= carries the case mode"; else no "(K) the MCP regex-shaped next= dropped the case mode: $nxr"; fi

# ── (L) a leading (?i) on --regex is the folded read; any other inline flag, or (?i) beside --case=sensitive, refuses
o="$( run --regex='(?i)PAGEOFFSET' )"
if [ "$( hits_of "$o" )" = "1" ]; then ok "(L) --regex='(?i)PAT' reads folded"; else no "(L) --regex='(?i)PAT' did not fold: $( root_of "$o" | head -c 200 )"; fi
o="$( runerr --regex='(?m)foo' )"
if printf '%s' "$o" | grep -q 'only inline flag --regex takes is (?i)'; then ok "(L) another leading inline flag is refused by name"; else no "(L) (?m) was not refused by name: $( printf '%s' "$o" | head -c 200 )"; fi
o="$( runerr --regex='(?i)pageOffset' --case=sensitive )"
if printf '%s' "$o" | grep -q 'asks for a case-insensitive read with (?i)'; then ok "(L) (?i) beside --case=sensitive is refused as a contradiction"; else no "(L) (?i) with --case=sensitive was not refused: $( printf '%s' "$o" | head -c 200 )"; fi

# ── (M) --and=/--not= follow the run's case mode
o="$( run --grep=pageoffset --and=PAGEOFFSET )"
if [ -n "$( hits_of "$o" )" ] && [ "$( hits_of "$o" )" != "0" ]; then ok "(M) --and= follows the folded pattern (hits=$( hits_of "$o" ))"; else no "(M) a folded --grep with a camelCase --and= answered $( hits_of "$o" )"; fi
# the sensitive control must be able to match: `pageOffset` is byte-exact in the fixture, and the term's
# case is what varies, so a permanently byte-exact --and would keep this row and pass a weaker arm.
o="$( run --grep=pageoffset --and=PAGEOFFSET --case=sensitive )"
if [ "$( hits_of "$o" )" = "0" ]; then ok "(M) --case=sensitive keeps both sides byte-exact"; else no "(M) --case=sensitive --and= answered $( hits_of "$o" )"; fi
o="$( run --grep=pageOffset --and=pageOffset --case=sensitive )"
if [ "$( hits_of "$o" )" != "0" ] && [ -n "$( hits_of "$o" )" ]; then ok "(M) the sensitive control matches when the term's case agrees (hits=$( hits_of "$o" ))"; else no "(M) the sensitive control did not match its own byte-exact input (hits=$( hits_of "$o" ))"; fi
o="$( run --grep=pageoffset --not=PAGEOFFSET )"
if [ "$( hits_of "$o" )" = "0" ]; then ok "(M) --not= follows the case mode too (a folded term excludes the rows)"; else no "(M) a folded --not=PAGEOFFSET left $( hits_of "$o" ) rows — the term did not read folded"; fi
o="$( run --grep=pageoffset --not=PAGEOFFSET --case=sensitive )"
if [ "$( hits_of "$o" )" = "0" ]; then ok "(M) the same --not= under --case=sensitive is byte-exact"; else no "(M) --case=sensitive --not=PAGEOFFSET answered $( hits_of "$o" )"; fi

# ── (N) a folded answer says how many rows match ONLY through the fold; a byte-exact one carries none
o="$( run --grep=pageoffset )"
if [ -n "$( only_of "$o" )" ] && [ "$( only_of "$o" )" != "0" ]; then ok "(N) a folded answer carries case_only=$( only_of "$o" )"; else no "(N) the folded answer carried no case_only=: $( root_of "$o" | head -c 200 )"; fi
o="$( run --grep=pageOffset )"
if [ -z "$( only_of "$o" )" ]; then ok "(N) a byte-exact answer carries no case_only="; else no "(N) a byte-exact answer carried case_only=$( only_of "$o" )"; fi

# ── (O) the regex screen is screened FOLDED: two branches the sensitive screen proves disjoint
# (`a` and `A`) overlap under icase, so the folded screen must refuse the repeat-of-an-alternation
# rather than hand the engine a bomb. The sensitive control keeps its old verdict.
o="$( runerr --regex='^(a|A)+z$' --case=insensitive )"
if printf '%s' "$o" | grep -q 'PROVE are disjoint'; then ok "(O) the folded screen refuses an alternation it can no longer prove disjoint"; else no "(O) a folded ^(a|A)+z\$ was not screened folded: $( printf '%s' "$o" | head -c 160 )"; fi
# the control must SUCCEED: a refusal carrying any other sentence would otherwise pass this arm
so="$( run --regex='^(a|A)+z$' --case=sensitive )"; src=$?
se="$( runerr --regex='^(a|A)+z$' --case=sensitive )"
if [ "$src" = "0" ] && [ -n "$( root_of "$so" )" ] && ! printf '%s' "$se" | grep -q 'PROVE are disjoint'; then
    ok "(O) the sensitive control answers a real grep root and is not screened folded"
else no "(O) the sensitive control did not answer a grep root (rc=$src) or changed verdict: $( printf '%s' "$se" | head -c 120 )"; fi

# ── (P) the terms apply to the UNINDEXED rows too: an off-index text file holding FOO BAR must not
# survive a --not=BAR, and the positive control shows the row is really there to be filtered.
U="$WORK/aux"; mkdir -p "$U/src"
printf 'def ok():\n    return 1\n' > "$U/src/ok.py"
printf 'FOO BAR here\n' > "$U/data.xyz"
auxrun(){ ( cd "$U" && HOME="$H" TMPDIR="$WORK/" "$BIN" "$U" --no-cache "$@" < /dev/null 2>/dev/null ); }
o="$( auxrun --grep=foo --case=insensitive )"
if [ "$( unindexed_of "$o" )" = "1" ]; then ok "(P) the positive control finds the off-index row (unindexed_hits=$( unindexed_of "$o" ))"; else no "(P) the positive control found nothing: the arm below would prove nothing"; fi
o="$( auxrun --grep=foo --not=BAR --case=insensitive )"
if [ "$( unindexed_of "$o" )" = "0" ]; then ok "(P) --not= filters the unindexed row too"; else no "(P) an off-index row survived --not=BAR: unindexed_hits=$( unindexed_of "$o" )"; fi

# ── (Q) the unindexed term filter reads the WHOLE line, not the 512-byte display cap, and counts its
# suppression in raw hits (terms_suppressed='s own unit)
Q="$WORK/auxlong"; mkdir -p "$Q/src"
printf 'def ok():\n    return 1\n' > "$Q/src/ok.py"
python3 -c "
open('$Q/data.xyz','w').write('foo ' + '.' * 600 + ' BAR\n')
open('$Q/twice.xyz','w').write('foo foo baz\n')
"
qrun(){ ( cd "$Q" && HOME="$H" TMPDIR="$WORK/" "$BIN" "$Q" --no-cache "$@" < /dev/null 2>/dev/null ); }
o="$( qrun --grep=foo --case=insensitive )"
if [ "$( unindexed_of "$o" )" = "2" ]; then ok "(Q) the positive control finds both long and repeated rows (unindexed_hits=2)"; else no "(Q) the positive control found $( unindexed_of "$o" ) rows — the arms below would prove nothing"; fi
supof(){ printf '%s' "$1" | grep -oE 'terms_suppressed="[0-9]+"' | head -1 | grep -o '[0-9]*'; }
o="$( qrun --grep=foo --and=BAR --case=insensitive )"
if [ "$( unindexed_of "$o" )" = "1" ]; then ok "(Q) --and= sees a term past the 512-byte display cap"; else no "(Q) --and=BAR past byte 512 dropped the row: unindexed_hits=$( unindexed_of "$o" )"; fi
# twice.xyz holds TWO occurrences, so the rejected raw-hit count is 2 — a row count would read 1
if [ "$( supof "$o" )" = "2" ]; then ok "(Q) --and= rejects twice.xyz and terms_suppressed counts its 2 occurrences"; else no "(Q) --and= terms_suppressed=$( supof "$o" ) (want 2 raw hits from the two-occurrence row)"; fi
o="$( qrun --grep=foo --not=BAR --case=insensitive )"
if [ "$( unindexed_of "$o" )" = "1" ]; then ok "(Q) --not= sees a forbidden term past byte 512"; else no "(Q) --not=BAR past byte 512 kept the row: unindexed_hits=$( unindexed_of "$o" )"; fi
# data.xyz holds ONE occurrence: a row count and a hit count agree here, which is why the AND arm above pins the unit
if [ "$( supof "$o" )" = "1" ]; then ok "(Q) --not= terms_suppressed=1 for the single-occurrence row"; else no "(Q) --not= terms_suppressed=$( supof "$o" ) (want 1)"; fi

# ── (R) a folded-only row on the FILE'S FIRST LINE still counts as case-only (the forward cursor starts
# pending: npos meant "not looked up yet", and 0 also meant "never searched", so offset 0 was skipped)
R="$WORK/auxfirst"; mkdir -p "$R/src"
printf 'def ok():\n    return 1\n' > "$R/src/ok.py"
printf 'FOO\n' > "$R/src/first.py"
rrun(){ ( cd "$R" && HOME="$H" TMPDIR="$WORK/" "$BIN" "$R" --no-cache "$@" < /dev/null 2>/dev/null ); }
o="$( rrun --grep=foo )"
if [ "$( printf '%s' "$o" | grep -oE 'case_only="[0-9]+"' | head -1 | grep -o '[0-9]*' )" = "1" ]; then
    ok "(R) a folded-only row at offset 0 is counted case-only"
else no "(R) the offset-0 row was not classified case-only: $( printf '%s' "$o" | grep -oE 'case_only=\"[0-9]+\"|hits=\"[0-9]+\"' | head -2 | tr '\n' ' ' )"; fi

# ── (S) the case-only zero probe covers the UNINDEXED scan too: a zero-hit answer whose only folded
# match sits in an off-index text file must not answer a silent zero. --regex is used because the
# respell path would otherwise rewrite the pattern before the probe.
S="$WORK/auxprobe"; mkdir -p "$S/src"
printf 'def ok():\n    return 1\n' > "$S/src/ok.py"
printf 'pageoffset here\n' > "$S/data.xyz"
srun(){ ( cd "$S" && HOME="$H" TMPDIR="$WORK/" "$BIN" "$S" --no-cache "$@" < /dev/null 2>/dev/null ); }
o="$( srun --regex=PageOffset --case=sensitive )"
if [ "$( printf '%s' "$o" | grep -oE 'case_hits_unindexed="[0-9]+"' | head -1 | grep -o '[0-9]*' )" = "1" ]; then
    ok "(S) a folded-only off-index row is counted case_hits_unindexed"
else no "(S) the off-index folded match was not reported: $( printf '%s' "$o" | grep -oE 'case_hits[a-z_]*=\"[0-9]+\"|unindexed_hits=\"[0-9]+\"' | head -3 | tr '\n' ' ' )"; fi
o="$( srun --regex=PageOffset --case=insensitive )"
if ! printf '%s' "$o" | grep -q 'case_hits_unindexed='; then ok "(S) the folded control carries no case_hits_unindexed (it hit directly)"; else no "(S) a folded answer still carried the zero-hit probe attribute"; fi

[ "$fail" -eq 0 ] && echo 'grepcasecheck: PASS' || echo 'grepcasecheck: FAILURES ABOVE'
exit "$fail"
