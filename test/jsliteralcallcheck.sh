#!/usr/bin/env bash
# jsliteralcallcheck.sh — JavaScript/TypeScript: a call that writes its method's name as a string, `obj["save"](x)`, is the call
# `obj.save(x)` (#375; queries/{javascript,typescript,tsx}/tags.scm, ingest_binds.h calleeAccessParent and memberOnlyReceiver).
#
# WHAT WAS BROKEN. The call gave no reference at all: no caller row, no callee row, no use. `service["privateMethod"]()` is how TypeScript
# reaches a private method from a test, so such a method had no caller.
#
# THE CONTRACT. The string's content is the callee's name and the subscript's object is the receiver, so every rule that reads a dotted
# call's receiver reads this one. The arms ask the SAME question of the two spellings and want one answer.
#   (D)  same answer as the dotted call: a typed receiver (proven), `this`, a constructed local, an imported instance, an optional chain, a
#        receiver of unknown type (hedged `via="name"`), a wrong argument count, and one in each of .ts .tsx .js
#   (U)  --uses and --callees count the call, at the line of the call
#   (N)  no call: a computed key, a template with a hole, a key joined with `+`, a key that is no identifier, an escape in the key, a read
#        without a call, a store
#   (B)  a literal that only an unrelated class defines stays hedged, never proven
#   (G)  KNOWN GAPS, the other two languages #375 names: Python `getattr(s, "on_save")()` and Go `reflect.ValueOf(s).MethodByName("OnSave")`
#        give no caller. When one of them lands, its arm fails here and moves to (D).
# RED-FIRST (measured 2027-01-01 on origin/main 20d77f9b1): every (D), (U) and (B) arm, 13 of 23, fails there because the literal
# spelling reaches nothing; (N) and (G) pass.
# Every arm counts what it saw: a function that ripwire does not know FAILS, so a fixture the parser stops reading cannot pass.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "jsliteralcallcheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

T="$WORK/ts"; mkdir -p "$T"
cat >"$T/svc.ts" <<'EOF'
export class Svc {
  onLoad(): number { return 1 }
  private onSave(): number { return 2 }
  two( a: number, b: number ): number { return a + b }
  selfDotted(): number { return this.onLoad() }
  selfLiteral(): number { return this["onLoad"]() }
}
export class Other {
  onSave(): number { return 3 }
  onlyOther(): number { return 4 }
}
export const shared = new Svc()
EOF
cat >"$T/run.ts" <<'EOF'
import { Svc, shared } from "./svc"
export function typedDotted( s: Svc ) { return s.onLoad() }
export function typedLiteral( s: Svc ) { return s["onLoad"]() }
export function privLiteral( s: Svc ) { return s["onSave"]() }
export function newDotted() { const s = new Svc(); return s.onLoad() }
export function newLiteral() { const s = new Svc(); return s['onLoad']() }
export function sharedDotted() { return shared.onLoad() }
export function sharedLiteral() { return shared["onLoad"]() }
export function maybeDotted( s?: Svc ) { return s?.onLoad() }
export function maybeLiteral( s?: Svc ) { return s?.["onLoad"]() }
export function anyDotted( s: any ) { return s.onLoad() }
export function anyLiteral( s: any ) { return s["onLoad"]() }
export function arityDotted( s: any ) { return s.two( 1, 2, 3 ) }
export function arityLiteral( s: any ) { return s["two"]( 1, 2, 3 ) }
export function otherDotted( s: any ) { return s.onlyOther() }
export function otherLiteral( s: any ) { return s["onlyOther"]() }
export function computed( s: any, k: string ) { return s[k]() }
export function holed( s: any, k: string ) { return s[`onLoad${k}`]() }
export function joined( s: any, k: string ) { return s["onLoad" + k]() }
export function notAName( s: any ) { return s["x.onLoad"]() + s["tasks:onLoad"]() + s["on load"]() + s[""]() }
export function escaped( s: any ) { return s["on\u004coad"]() }
export function readOnly( s: any ) { return s["onLoad"] }
export function stored( s: any, f: any ) { s["onLoad"] = f }
EOF
cat >"$T/names.ts" <<'EOF'
export class Names {
  $(): number { return 1 }
  $$(): number { return 2 }
  $1(): number { return 3 }
  éclair(): number { return 4 }
}
export function oddDotted( n: Names ) { return n.$() + n.$$() + n.$1() + n.éclair() }
export function oddLiteral( n: Names ) { return n["$"]() + n["$$"]() + n["$1"]() + n["éclair"]() }
export function digitFirst( n: any ) { return n["1st"]() + n["1"]() }
EOF
cat >"$T/view.tsx" <<'EOF'
import { Svc } from "./svc"
export function viewDotted( s: Svc ) { return <b>{ s.onLoad() }</b> }
export function viewLiteral( s: Svc ) { return <b>{ s["onLoad"]() }</b> }
EOF
J="$WORK/js"; mkdir -p "$J"
cat >"$J/box.js" <<'EOF'
export class Box {
  open() { return 1 }
}
export function boxDotted() { const b = new Box(); return b.open() }
export function boxLiteral() { const b = new Box(); return b["open"]() }
EOF
P="$WORK/gap"; mkdir -p "$P"
cat >"$P/svc.py" <<'EOF'
class Svc:
    def on_save( self ):
        return 1


def run( s ):
    getattr( s, "on_save" )()
EOF
cat >"$P/svc.go" <<'EOF'
package svc

import "reflect"

type Svc struct{}

func ( Svc ) OnSave() {}

func Run( s Svc ) { reflect.ValueOf( s ).MethodByName( "OnSave" ).Call( nil ) }
EOF

# no output when the binary fails, which no arm accepts
ask(){ local raw; raw="$( "$BIN" "$1" --no-cache "$2" 2>/dev/null )" || return 1; printf '%s' "$raw" | perl -0pe 's/<!--.*?-->//gs'; }
# callees TREE CALLER: sets CALLEES to the callee rows, each `name@path:line` with its via= when hedged, one space between; "?" for an unknown caller
callees(){
    local out
    out="$( ask "$1" "--callees=$2" )"
    case "$out" in
        *'<callees '*' of="'"$2"'"'*) CALLEES="$( printf '%s' "$out" | grep -oE '<s [^>]*>' | sed -E 's/.* n="([^"]*)".* p="([^"]*)".*/\1@\2&/; s/<s [^>]*via="([^"]*)".*/~\1/; s/<s [^>]*>//' | LC_ALL=C sort | paste -sd' ' - )" ;;
        *) CALLEES='?' ;;
    esac
}
# same TREE DOTTED LITERAL WANT PROSE: both spellings answer WANT
same(){
    local dotted
    callees "$1" "$2"; dotted="$CALLEES"; callees "$1" "$3"
    if [ "$dotted" = "$4" ] && [ "$CALLEES" = "$4" ]; then
        ok "$3: $5"
    else
        no "$3: dotted '$dotted', literal '$CALLEES', want '$4' — $5"
    fi
}
# none CALLER PROSE: a known caller with no callee
none(){ callees "$T" "$1"; if [ -z "$CALLEES" ]; then ok "$1: $2"; else no "$1: '$CALLEES', want no callee — $2"; fi; }

LOAD='Svc.onLoad@svc.ts:2'
same "$T" typedDotted  typedLiteral  "$LOAD" "(D) a receiver typed by its annotation, proven"
same "$T" selfDotted   selfLiteral   "$LOAD" "(D) this"
same "$T" newDotted    newLiteral    "$LOAD Svc@svc.ts:1" "(D) a constructed local, single quotes"
same "$T" sharedDotted sharedLiteral "$LOAD~name" "(D) an imported instance (the dotted call is hedged too)"
same "$T" maybeDotted  maybeLiteral  "$LOAD" "(D) an optional chain"
same "$T" anyDotted    anyLiteral    "$LOAD~name" "(D) a receiver of unknown type stays hedged"
same "$T" arityDotted  arityLiteral  "Svc.two@svc.ts:4~name" "(D) three arguments for a method of two (JavaScript drops the third)"
same "$T" viewDotted   viewLiteral   "$LOAD" "(D) .tsx"
same "$J" boxDotted    boxLiteral    "Box.open@box.js:2 Box@box.js:1" "(D) .js"
same "$T" oddDotted    oddLiteral    'Names.$$@names.ts:3 Names.$1@names.ts:4 Names.$@names.ts:2 Names.éclair@names.ts:5' "(D) names that start with a dollar sign or a letter outside ASCII"
same "$T" otherDotted  otherLiteral  "Other.onlyOther@svc.ts:10~name" "(B) a name only an unrelated class defines is hedged"
callees "$T" privLiteral
if [ "$CALLEES" = "Svc.onSave@svc.ts:3" ]; then ok "privLiteral: (D) a private method, and not the other class's onSave"; else no "privLiteral: '$CALLEES', want 'Svc.onSave@svc.ts:3'"; fi

none computed "(N) a computed key"
none holed    "(N) a template with a hole"
none joined   "(N) a key joined with +"
none notAName "(N) keys that are no identifier"
none digitFirst "(N) a key that starts with a digit"
none escaped  "(N) an escape in the key (a floor: the name is not decoded)"
none readOnly "(N) a read without a call"
none stored   "(N) a store"

USES="$( ask "$T" --uses=svc.ts:onLoad | grep -oE '<u role="call" p="run.ts:[0-9]+"' | grep -oE '[0-9]+' | paste -sd' ' - )"
if [ "$USES" = "2 3 5 6 7 8 9 10 11 12" ]; then ok "(U) --uses=svc.ts:onLoad lists both spellings, each at its line"; else no "(U) --uses=svc.ts:onLoad lists run.ts lines '$USES', want '2 3 5 6 7 8 9 10 11 12'"; fi

gap(){
    local out
    out="$( ask "$P" "--callers=$1" )"
    case "$out" in
        *'<callers '*' defs="1" count="0"'*) ok "(G) $2 — no caller yet (#375)" ;;
        *) no "(G) $2: want defs=\"1\" count=\"0\", got $( printf '%s' "$out" | head -c 200 )" ;;
    esac
}
gap on_save 'Python getattr(s, "on_save")()'
gap OnSave  'Go reflect.ValueOf(s).MethodByName("OnSave")'

if [ "$fail" = 0 ]; then echo "jsliteralcallcheck: ALL PASS"; else echo "jsliteralcallcheck: FAILED"; fi
exit "$fail"
