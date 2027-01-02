#!/usr/bin/env bash
# swiftparamscheck.sh — SWIFT-PARAMS: a Swift function, method, initializer and subscript's params= counts its parameters.
#
# THE DEFECT. ingest_metrics.h countParams searches a def for its FIRST parameter-list node. The vendored Swift grammar has
# none: function_declaration, protocol_function_declaration, init_declaration and subscript_declaration splice `(`, each
# `parameter`, `,` and `)` straight into the def. So every Swift callable read params="0" (review-e2 G3, main 3648c0b57),
# and --metrics params=, qd's params kind (quality.h paramsBySym), the ensemble params bar and dmm read 0 for Swift.
#
# THE CONTRACT. LangFacts::defChildParams names the kind ("parameter" for Swift); definitionParamCount counts the def's own
# direct children of that kind (countDefChildParams). One per `parameter`, whatever its labels (`from a`, `_ b`), `inout`,
# `...` or `= default`; a closure's parameters (in the body, or a function TYPE in an annotation) are never the def's.
# The resolver's arity is untouched: cc_paramShape still finds no list for Swift, so arityExact stays 0 (arm D).
#
# ARMS (fixture test/swiftparamsfix; the expected value is written beside each def)
#   (A) positive, one per Swift shape: labels 2, variadic 1, inout 2, defaulted 3, function-type parameter 1, @escaping 2,
#       generic 2, @autoclosure 2, init 3, subscript 2, method 4, operator 2, protocol requirement 2, and a nested func: the
#       outer 1 (not 3: its body's nested func's 2 are not its own) and the inner 2. None takes 0, so every A arm is red on the
#       pre-fix binary (all read 0); the outer arm also kills a subtree count (lane swift-b mutant Mb survived without it).
#   (B) near-miss negatives (unchanged): no parameters 0, a body closure with 3 of its own 0, a trailing closure 0, deinit 0,
#       a stored property has no params=, and the other languages' lists: Python 3, Kotlin 3, Go 2.
#   (C) the cache round-trips the counts, in a cache directory and TMPDIR the gate owns (clean-env #303): warm run 1 writes
#       an ingest blob (reparsed>0, blob count >0), warm run 2 reads it (reused>0, reparsed=0), and the warm params= rows equal
#       the --no-cache ones (count >0) and the whole warm answer equals the cold one byte for byte. Both warm runs set
#       RIPWIRE_NO_WARMSNAP=1, so run 2 decodes the ingest records rather than serving a warm snapshot's model.
#   (D) the resolver still binds Swift calls: labelsTwo, inoutTwo and methodFour keep in="1" (their one caller), and two
#       statement-level calls whose argument count differs from params= bind too: variadicOne(1, 2, 3) (3 against 1) and
#       defaultedThree(a: 1) (1 against 3). Swift's arityExact or paramsMin turning on would drop those two edges.
#   (E) --edit-check on a git copy of the fixture with a parameter added to methodFour reports status="contract-change",
#       params_was=4 params_now=5. Pre-fix both sides read 0, so the change read "unchanged".
#   Every arm group counts the rows it checked and FAILs on fewer than it names (premise).
#
# Usage: test/swiftparamscheck.sh [BIN]   (BIN defaults to RIPWIRE_BIN, then build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # arm E builds a throwaway git repo: no inherited GIT_DIR/agent homes
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/swiftparamsfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" swiftparamscheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }
echo "swiftparamscheck: BIN=$BIN  FIX=$FIX"

cp -R "$FIX" "$TMP/fx"
export HOME="$TMP/home"; mkdir -p "$HOME"
export TMPDIR="$TMP/tmpdir" RIPWIRE_CACHE_DIR="$TMP/cache"; mkdir -p "$TMPDIR" "$RIPWIRE_CACHE_DIR"   # the gate's own cache (#303)
"$BIN" "$TMP/fx" --metrics --no-cache >"$TMP/cold" 2>"$TMP/cold.err" || no "cold --metrics run exited $?: $( head -c 300 "$TMP/cold.err" )"
# Both cached runs under RIPWIRE_NO_WARMSNAP (as blobcodeccheck and savecachecheck do): once the copied tree ages past the
# 2 s racy slack, run 1 records a warm snapshot and run 2 serves its model and graph, printing reparsed=0 reused=N without
# decoding one ingest record, so arm C would pass on a blob that lost the counts.
RIPWIRE_NO_WARMSNAP=1 RIPWIRE_CACHE_STATS=1 "$BIN" "$TMP/fx" --metrics >"$TMP/w1" 2>"$TMP/w1.err" || no "warm --metrics run 1 exited $?"
blobs="$( find "$RIPWIRE_CACHE_DIR" -type f -name 'ripwire-*-c*p*.bin' | wc -l | tr -d ' ' )"
RIPWIRE_NO_WARMSNAP=1 RIPWIRE_CACHE_STATS=1 "$BIN" "$TMP/fx" --metrics >"$TMP/w2" 2>"$TMP/w2.err" || no "warm --metrics run 2 exited $?"

# the <s …> start tag of symbol NAME (kind KIND) from the cold metrics map
row(){ sed 's/>/>\n/g' "$TMP/cold" | grep -F "<s t=\"$1\" n=\"$2\" " | head -1; }
seen=0
want(){ # kind name params|- label   (attr defaults to params; WANT_ATTR=in checks in= instead)
    local line attr="${WANT_ATTR:-params}"; line="$( row "$1" "$2" )"
    if [ -z "$line" ]; then no "$4: no t=\"$1\" row for $2"; return; fi
    seen=$(( seen + 1 ))
    if [ "$3" = "-" ]; then
        if printf '%s' "$line" | grep -q " $attr="; then no "$4: $2 carries $attr= on a non-callable row: $line"
        else ok "$4: $2 has no $attr="; fi
    elif printf '%s' "$line" | grep -q " $attr=\"$3\""; then ok "$4: $2 $attr=$3"
    else no "$4: $2 expected $attr=$3 — got: $line"; fi
}
premise(){ if [ "$seen" -eq "$2" ]; then ok "$1 premise: $2 of $2 rows seen"; else no "$1 premise: saw $seen of $2 rows"; fi; }

echo "(A) Swift parameter shapes: one per parameter"
seen=0
want fn     labelsTwo      2 "A1 external + internal labels (from a, _ b)"
want fn     variadicOne    1 "A2 variadic Int..."
want fn     inoutTwo       2 "A3 inout"
want fn     defaultedThree 3 "A4 two defaulted parameters"
want fn     fnTypeOne      1 "A5 a function-type parameter (its own list is not the def's)"
want fn     escapingTwo    2 "A6 @escaping closure parameter"
want fn     genericTwo     2 "A7 generic"
want fn     autoclosureTwo 2 "A8 @autoclosure"
want method init           3 "A9 initializer"
want method subscript      2 "A10 subscript"
want fn     methodFour     4 "A11 struct method"
want fn     +              2 "A12 operator"
want method scaled         2 "A13 protocol requirement"
want fn     nestedOuterOne 1 "A14 a nested func's parameters are not the outer's"
want fn     nestedInnerTwo 2 "A15 a nested func counts its own"
premise A 15

echo "(B) negatives that keep their count"
seen=0
want fn     noneZero        0 "B1 no parameters"
want fn     bodyClosureZero 0 "B2 a body closure's 3 parameters are its own"
want fn     trailingZero    0 "B3 a trailing closure's parameters are its own"
want method deinit          0 "B4 deinit"
want var    count           - "B5 a stored property"
want fn     three           3 "B6 Python list"
want fn     threeKt         3 "B7 Kotlin list"
want fn     TwoGo           2 "B8 Go list"
premise B 8

echo "(C) cache round-trip (cache dir $RIPWIRE_CACHE_DIR)"
stat1="$( grep -o 'cache-stats .*' "$TMP/w1.err" | head -1 )"; stat2="$( grep -o 'cache-stats .*' "$TMP/w2.err" | head -1 )"
n1="$( printf '%s' "$stat1" | sed -n 's/.*reparsed=\([0-9]*\).*/\1/p' )"; r2="$( printf '%s' "$stat2" | sed -n 's/.*reused=\([0-9]*\).*/\1/p' )"
n2="$( printf '%s' "$stat2" | sed -n 's/.*reparsed=\([0-9]*\).*/\1/p' )"
if [ "${n1:-0}" -gt 0 ] && [ "${blobs:-0}" -gt 0 ]; then ok "C run 1 parsed $n1 files and wrote $blobs ingest blob(s)"
else no "C premise: run 1 wrote no ingest blob (reparsed=${n1:-none}, blobs=${blobs:-0}): $stat1 $( grep -m1 'cache' "$TMP/w1.err" | head -c 200 )"; fi
if [ "${r2:-0}" -gt 0 ] && [ "${n2:-1}" -eq 0 ]; then ok "C run 2 read $r2 files from the blob (reparsed=0)"
else no "C premise: run 2 did not read the blob (reused=${r2:-none}, reparsed=${n2:-none}): $stat2"; fi
params(){ sed 's/>/>\n/g' "$1" | grep -oE '<s t="[a-z]+" n="[^"]*" .* params="[0-9]+"' | sed -E 's/^(<s t="[a-z]+" n="[^"]*").* (params="[0-9]+")$/\1 \2/'; }
params "$TMP/cold" >"$TMP/pc"; params "$TMP/w2" >"$TMP/pw"
pn="$( wc -l <"$TMP/pc" | tr -d ' ' )"; sw="$( grep -c 'params="[1-9]' "$TMP/pw" )"
if [ "$pn" -gt 0 ] && [ "$sw" -gt 0 ] && cmp -s "$TMP/pc" "$TMP/pw"; then ok "C the warm params= rows equal the cold ones ($pn rows, $sw nonzero)"
else no "C warm params= rows differ from the cold ones, or none seen (cold $pn rows, warm nonzero $sw): $( diff "$TMP/pc" "$TMP/pw" | head -4 | tr '\n' ' ' )"; fi
if [ -s "$TMP/w2" ] && cmp -s "$TMP/cold" "$TMP/w2" && cmp -s "$TMP/w1" "$TMP/w2"; then ok "C warm --metrics == --no-cache ($( wc -c <"$TMP/w2" | tr -d ' ' ) B)"
else no "C warm run differs from the --no-cache run (or is empty)"; fi

echo "(D) the resolver still binds Swift calls (arityExact stays 0)"
seen=0
WANT_ATTR=in want fn labelsTwo  1 "D1 labelsTwo's caller"
WANT_ATTR=in want fn inoutTwo   1 "D2 inoutTwo's caller"
WANT_ATTR=in want fn methodFour 1 "D3 methodFour's caller"
WANT_ATTR=in want fn variadicOne 1 "D4 variadicOne(1, 2, 3): 3 arguments against params=1 still bind"
WANT_ATTR=in want fn defaultedThree 1 "D5 defaultedThree(a: 1): 1 argument against params=3 still binds"
premise D 5

echo "(E) --edit-check sees a Swift method's parameter change (pre-fix: 0 and 0, status=unchanged)"
if command -v git >/dev/null 2>&1; then
    cp -R "$FIX" "$TMP/ec"
    ( cd "$TMP/ec" && git init -q && git add -A && git -c user.name=gate -c user.email=gate@example.invalid commit -qm base ) \
        || no "E could not make the fixture repo"
    sed -i.bak 's/methodFour(a: Int, b: Int, c: Int, d: Int)/methodFour(a: Int, b: Int, c: Int, d: Int, e: Int)/' "$TMP/ec/params.swift" && rm -f "$TMP/ec/params.swift.bak"
    grep -q 'methodFour(a: Int, b: Int, c: Int, d: Int, e: Int)' "$TMP/ec/params.swift" || no "E premise: the signature edit did not apply"
    EC="$( cd "$TMP/ec" && "$BIN" . --edit-check=methodFour --no-cache 2>/dev/null )"; ecrc=$?
    [ "$ecrc" -eq 0 ] || no "E --edit-check exited $ecrc"
    ROOTTAG="$( printf '%s' "$EC" | grep -o '<edit-check [^>]*>' | head -1 )"
    [ -n "$ROOTTAG" ] || no "E premise: no <edit-check> element in the answer"
    if printf '%s' "$ROOTTAG" | grep -q 'status="contract-change"'; then ok "E status=contract-change"
    else no "E expected status=contract-change — got: $ROOTTAG"; fi
    if printf '%s' "$ROOTTAG" | grep -q 'params_was="4" params_now="5"'; then ok "E params_was=4 params_now=5"
    else no "E expected params_was=4 params_now=5 — got: $ROOTTAG"; fi
else
    no "E needs git on PATH"
fi

if [ "$fail" -eq 0 ]; then echo "swiftparamscheck: PASS"; exit 0; fi
echo "swiftparamscheck: FAIL"; exit 1
