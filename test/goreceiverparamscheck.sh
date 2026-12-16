#!/usr/bin/env bash
# goreceiverparamscheck.sh — GO-RECEIVER-PARAMS: a Go method's params= counts the parameters a call passes, never its receiver.
#
# THE DEFECT. ingest_metrics.h countParams counts the FIRST parameter list inside a def. A Go method_declaration holds two:
# the `receiver` field `(b *Box)` first, the `parameters` field second. So every Go method read params="1" (its receiver
# list), whatever it takes: `func (b *Box) PointerTwo(a int, c string)` was 1, `func (Celsius) UnnamedZero()` was 1. The
# count feeds --metrics params=, qd's params kind (quality.h paramsBySym), the ensemble params bar, dmm's unit-interfacing
# share and --edit-check's params=.
#
# THE CONTRACT. countParams skips the def's own `receiver` field and counts the next list. Only a def with a `receiver`
# field (Go's method_declaration) changes; an interface method, a plain func, and every other language's first list are
# read exactly as before.
#
# ARMS (fixture test/goreceiverfix; the expected value is written beside each def)
#   (A) positive, one per Go method shape: value receiver 2, pointer receiver 2, generic receiver `(s *Set[T])` 3,
#       unnamed receiver `(Celsius)` 0, a method whose body holds a func literal 0, unnamed pointer receiver `(*Box)` 2,
#       a two-type-parameter receiver `(l *List[K, V])` 4. No shape takes exactly 1 parameter, so every A arm is red on the
#       pre-fix binary (all read 1).
#   (B) near-miss negatives (unchanged): a plain func 3, an interface method 2, a func literal bound to a package var is a
#       var row with no params=, a Python method 3 (self as written), a C++ method 2, a Kotlin extension function 2 (the
#       one other grammar whose def node carries a `receiver` field: a type, no list), and a Kotlin FUNCTION-TYPE receiver
#       `fun ((Int, Int) -> Int).twice(a: Int)` 1, the one receiver that holds a list of its own. B6/B7 are 2/1 on main and here;
#       they turn red if the receiver skip leaks into Kotlin (a "count the list after the receiver's" rewrite reads both 0) or
#       if the receiver stops being skipped once its function_type_parameters reads as a list (twice reads 2). Both mutants
#       were planted and seen red (lane go-receiver-params-073, review-e2 G2).
#   (C) the cache round-trips the counts: a warm run equals the --no-cache run byte for byte.
#   (D) --edit-check on a git copy of the fixture with a parameter added to PointerTwo reports status="contract-change",
#       params_was=2 params_now=3. Pre-fix both sides read the receiver list (1 and 1), so the change read "unchanged".
#   Every arm group counts the rows it checked and FAILs on zero (premise).
#
# Usage: test/goreceiverparamscheck.sh [BIN]   (BIN defaults to RIPWIRE_BIN, then build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # arm D builds a throwaway git repo: no inherited GIT_DIR/agent homes
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/goreceiverfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }
echo "goreceiverparamscheck: BIN=$BIN  FIX=$FIX"

cp -R "$FIX" "$TMP/fx"
export HOME="$TMP/home"; mkdir -p "$HOME"
"$BIN" "$TMP/fx" --metrics --no-cache >"$TMP/cold" 2>"$TMP/cold.err" || no "cold --metrics run exited $?: $( head -c 300 "$TMP/cold.err" )"
"$BIN" "$TMP/fx" --metrics           >"$TMP/w1"   2>/dev/null || no "warm --metrics run 1 exited $?"
"$BIN" "$TMP/fx" --metrics           >"$TMP/w2"   2>/dev/null || no "warm --metrics run 2 exited $?"

# the <s …> start tag of symbol NAME (kind KIND) from the cold metrics map
row(){ sed 's/>/>\n/g' "$TMP/cold" | grep -E "<s t=\"$1\" n=\"$2\"" | head -1; }
seen=0
want(){ # kind name params|- label
    local line; line="$( row "$1" "$2" )"
    if [ -z "$line" ]; then no "$5: no t=\"$1\" row for $2"; return; fi
    seen=$(( seen + 1 ))
    if [ "$3" = "-" ]; then
        if printf '%s' "$line" | grep -q ' params='; then no "$5: $2 carries params= on a non-callable row: $line"
        else ok "$5: $2 has no params="; fi
    elif printf '%s' "$line" | grep -q " params=\"$3\""; then ok "$5: $2 params=$3"
    else no "$5: $2 expected params=$3 — got: $line"; fi
}

echo "(A) Go method shapes: the receiver is not a parameter"
seen=0
want method ValueTwo     2 x "A1 value receiver"
want method PointerTwo   2 x "A2 pointer receiver"
want method GenericThree 3 x "A3 generic receiver (s *Set[T])"
want method UnnamedZero  0 x "A4 unnamed receiver (Celsius)"
want method LiteralZero  0 x "A5 func literal in the body"
want method UnnamedPtrTwo 2 x "A6 unnamed pointer receiver (*Box)"
want method PairFour     4 x "A7 generic receiver with two type parameters (l *List[K, V])"
if [ "$seen" -eq 7 ]; then ok "A premise: 7 of 7 method rows seen"; else no "A premise: saw $seen of 7 method rows"; fi

echo "(B) negatives that keep their count"
seen=0
want fn     PlainThree 3 x "B1 plain func"
want method Speak      2 x "B2 interface method (no receiver list)"
want var    Handler    - x "B3 func literal bound to a var"
want fn     bump       3 x "B4 Python method (self as written)"
want method read       2 x "B5 C++ method"
want fn     shout      2 x "B6 Kotlin extension function (its receiver field holds a type, no list)"
want fn     twice      1 x "B7 Kotlin function-type receiver ((Int, Int) -> Int): the receiver's own list is not the def's"
if [ "$seen" -eq 7 ]; then ok "B premise: 7 of 7 negative rows seen"; else no "B premise: saw $seen of 7 negative rows"; fi

echo "(C) cache round-trip"
if [ -s "$TMP/w2" ] && cmp -s "$TMP/cold" "$TMP/w2" && cmp -s "$TMP/w1" "$TMP/w2"; then ok "C warm --metrics == --no-cache ($( wc -c <"$TMP/w2" | tr -d ' ' ) B)"
else no "C warm run differs from the --no-cache run (or is empty)"; fi

echo "(D) --edit-check sees a Go method's parameter change (pre-fix: both sides read the receiver list, status=unchanged)"
if command -v git >/dev/null 2>&1; then
    cp -R "$FIX" "$TMP/ec"
    ( cd "$TMP/ec" && git init -q && git add -A && git -c user.name=gate -c user.email=gate@example.invalid commit -qm base ) \
        || no "D could not make the fixture repo"
    sed -i.bak 's/PointerTwo(a int, c string)/PointerTwo(a int, c string, d int)/' "$TMP/ec/recv.go" && rm -f "$TMP/ec/recv.go.bak"
    grep -q 'PointerTwo(a int, c string, d int)' "$TMP/ec/recv.go" || no "D premise: the signature edit did not apply"
    EC="$( cd "$TMP/ec" && "$BIN" . --edit-check=PointerTwo --no-cache 2>/dev/null )"; ecrc=$?
    [ "$ecrc" -eq 0 ] || no "D --edit-check exited $ecrc"
    ROOTTAG="$( printf '%s' "$EC" | grep -o '<edit-check [^>]*>' | head -1 )"
    [ -n "$ROOTTAG" ] || no "D premise: no <edit-check> element in the answer"
    if printf '%s' "$ROOTTAG" | grep -q 'status="contract-change"'; then ok "D status=contract-change"
    else no "D expected status=contract-change — got: $ROOTTAG"; fi
    if printf '%s' "$ROOTTAG" | grep -q 'params_was="2" params_now="3"'; then ok "D params_was=2 params_now=3"
    else no "D expected params_was=2 params_now=3 — got: $ROOTTAG"; fi
else
    no "D needs git on PATH"
fi

if [ "$fail" -eq 0 ]; then echo "goreceiverparamscheck: PASS"; exit 0; fi
echo "goreceiverparamscheck: FAIL"; exit 1
