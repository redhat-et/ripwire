#!/usr/bin/env bash
# multigoldcheck.sh — MULTI-GOLD CONCENTRATION on the routed --for lens (src/formultigold.h applyMultiGold).
#
# THE CONTRACT THIS PINS ([P] arms are RED with the pass off — RIPWIRE_MULTIGOLD unset, the default and the pre-change
# behavior; [G] arms are negatives and identities that must hold either way):
#
#   TRIGGER  RIPWIRE_MULTIGOLD="<rows>,<window>,<close%>,<min close>" and the top-ranked file holds at least <min close>
#            definitions whose routed lexical score is within <close%> of the best one among the first <window> rows.
#   WHAT     the top file's next function rows (list order, type rows skipped, at most <rows> of the file counting its best
#            row, only rows already inside the window) are placed directly below its best row; the answer note says so.
#   NOT      a task under RIPWIRE_MULTIGOLD_MINTASK bytes (default 300) is never touched; row 1 never changes; the file order never changes; a task with one sharp hit in the top file, an unset, "0" or
#            malformed value: byte-identical to the pass off (a malformed value is reported on stderr).
#
# Arms (fixture created at runtime in a temp dir):
#   M1 [P] gate met: rows 1..4 are all parser.py (with the pass off another file's row sits among them)
#   M2 [P] the XML answer's note names the pass (multi-gold:) when it fired
#   M3 [G] row 1 and the order of files by first appearance are unchanged
#   M4 [G] gate not met (min close above what the file holds): byte-identical to the pass off
#   M5 [G] RIPWIRE_MULTIGOLD=0 and a malformed value: byte-identical to unset; the malformed one says so on stderr
#   M6 [G] a task under 300 bytes (the default minimum; the arms above lower it with RIPWIRE_MULTIGOLD_MINTASK=0) is byte-identical
#          to the pass off
#   X1 [G] determinism   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/multigoldcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/multigoldcheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
unset RIPWIRE_MULTIGOLD
# The fixture task below is 116 bytes; the file prior (filepool.h) skips tasks under 120 bytes by default, and this fixture's
# fired arms were measured with the prior running. Arm it on every length so the gate keeps isolating multi-gold alone.
export RIPWIRE_FILE_PRIOR_MINTASK=0
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "multigoldcheck: BIN=$BIN"

FIX="$TMP/fix"
mkdir -p "$FIX/conf" "$FIX/util"
cat > "$FIX/conf/parser.py" <<'PY'
def strip_value(line):
    """Strip one value of a config line."""
    return line.strip('"')

def parse_escape_sequence(text):
    """Decode one escape sequence inside a quoted config value."""
    return text.replace("\\n", "\n")

def parse_config_line(line):
    """Split one config line into key and quoted value; escape sequences are decoded."""
    key, _, value = line.partition("=")
    return key, strip_value(value)

def parse_config_section(lines):
    """Parse every config line of a section; quoted values keep their escape sequences."""
    return [parse_config_line(l) for l in lines]

def unrelated_helper(x):
    return x
PY
cat > "$FIX/util/strings.py" <<'PY'
def quoted_value_escape_sequence(text):
    """Escape sequences of a quoted config value: parse and escape a value before it is quoted into a config line."""
    return '"' + text + '"'
PY
cat > "$FIX/util/io.py" <<'PY'
def read_config_lines(path):
    """Read the raw config lines of a file."""
    with open(path) as f:
        return f.readlines()
PY

Q="config parser mishandles escape sequences in quoted values: parse a quoted config value line and its escape sequence"
cands(){ "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=20 --no-cache 2>/dev/null; }
on(){ RIPWIRE_MULTIGOLD_MINTASK=0 RIPWIRE_MULTIGOLD="${1:-8,50,70,3}" "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=20 --no-cache 2>/dev/null; }
rowFile(){ printf '%s' "$1" | grep -o "<cand r=\"$2\" [^>]*" | grep -o ' p="[^"]*"' | head -1; }
headFiles(){ for r in 1 2 3 4; do rowFile "$1" "$r"; done | sort -u | tr -d '\n'; }
fileOrder(){ printf '%s' "$1" | grep -o '<cand r="[0-9]*" [^>]*' | grep -o ' p="[^"]*"' | awk '!seen[$0]++' | tr -d '\n'; }

OFF="$( cands )"; ON="$( on )"
hOn="$( headFiles "$ON" )"; hOff="$( headFiles "$OFF" )"
if [ "$hOn" = ' p="conf/parser.py"' ] && [ "$hOff" != ' p="conf/parser.py"' ]; then ok "M1: rows 1-4 are all conf/parser.py with the pass on (off:$hOff)"
else no "M1: expected rows 1-4 all conf/parser.py on and not off (on:$hOn off:$hOff)"; fi

XON="$( RIPWIRE_MULTIGOLD_MINTASK=0 RIPWIRE_MULTIGOLD=8,50,70,3 "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null )"
XOFF="$( "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null )"
if printf '%s' "$XON" | grep -q 'multi-gold:' && ! printf '%s' "$XOFF" | grep -q 'multi-gold:'; then ok "M2: the answer note names the pass when it fired"
else no "M2: no multi-gold: note in the fired answer (or one in the unfired answer)"; fi

if [ "$( rowFile "$ON" 1 )" = "$( rowFile "$OFF" 1 )" ] && [ "$( fileOrder "$ON" )" = "$( fileOrder "$OFF" )" ]; then ok "M3: row 1 and the file order are unchanged"
else no "M3: row 1 or the file order moved"; fi

if [ -n "$OFF" ] && [ "$( on 8,50,70,9 )" = "$OFF" ]; then ok "M4: gate not met (min close 9): byte-identical to the pass off"
else no "M4: the answer moved with the gate unmet (or the answer was empty)"; fi

Z="$( RIPWIRE_MULTIGOLD=0 "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=20 --no-cache 2>/dev/null )"
BADERR="$( RIPWIRE_MULTIGOLD=8,x "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=20 --no-cache 2>&1 >/dev/null )"
BAD="$( RIPWIRE_MULTIGOLD=8,x "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=20 --no-cache 2>/dev/null )"
if [ -n "$OFF" ] && [ "$Z" = "$OFF" ] && [ "$BAD" = "$OFF" ] && printf '%s' "$BADERR" | grep -q 'RIPWIRE_MULTIGOLD'; then ok "M5: =0 and a malformed value are the pass off; the malformed one is reported"
else no "M5: =0 or a malformed value moved the answer, or the malformed value was silent"; fi

SHORT="$( RIPWIRE_MULTIGOLD=8,50,70,3 "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=20 --no-cache 2>/dev/null )"
if [ -n "$OFF" ] && [ "$SHORT" = "$OFF" ] && [ "$ON" != "$OFF" ]; then ok "M6: a task under the default 300-byte minimum is byte-identical to the pass off (the same task fires with RIPWIRE_MULTIGOLD_MINTASK=0)"
else no "M6: a short task moved with the default minimum, or the minimum-0 run did not fire"; fi

if [ -n "$ON" ] && [ "$( on )" = "$ON" ] && [ "$( RIPWIRE_MULTIGOLD_MINTASK=0 RIPWIRE_MULTIGOLD=8,50,70,3 "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null )" = "$XON" ]; then ok "X1: deterministic"
else no "X1: two runs differ (or the answer was empty)"; fi
if command -v xmllint >/dev/null 2>&1; then
    if [ -n "$XON" ] && printf '%s' "$XON" | xmllint --noout - 2>/dev/null; then ok "X2: well-formed XML"; else no "X2: not well-formed (or empty)"; fi
fi

[ "$fail" = 0 ] && echo "multigoldcheck: ALL PASS" || echo "multigoldcheck: FAILURES"
exit "$fail"
