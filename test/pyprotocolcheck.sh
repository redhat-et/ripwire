#!/usr/bin/env bash
# pyprotocolcheck.sh — Python calls through a typing.Protocol receiver (PY-PROTOCOL, #386).
#
# THE DEFECT. A Python class satisfies a typing.Protocol by its methods alone, no base clause names it. A call on a receiver
# typed as the Protocol (`def render(d: Drawable): d.draw()`) reached the Protocol's own `...` stub and nothing else: Circle,
# which defines draw and area, had no caller, and even the nominal subclass Square was not reached.
#
# THE CONTRACT (pymethodset.h PyProtocolSets, langfacts.h methodSetDispatch). A call on a receiver typed as an in-tree class
# that names typing's (or typing_extensions') Protocol as a direct base is an edge to the Protocol's own method and to that
# method of every in-tree class whose methods, its own or those of a proven in-tree base, cover the Protocol's: every name,
# and a parameter list that takes the calls the Protocol's takes (positional counts, keyword-only names, awaitable or not).
# The set must be CLOSED (plain methods only, any base another in-tree Protocol) and hold two methods or more; else the answer is today's.
#
# ARMS (fixture test/pyprotocolfix; --no-cache runs). Each arm FAILs when it judged no row.
#   (A) --callees=render: the issue's shapes.py. Drawable.draw, Circle.draw, Square.draw and the covering classes of the other
#       files; HalfShape (no area) and OutsideRing (its base is outside the tree) are not            [FAILs on c9bc86e23]
#   (B) --callers=Circle.draw lists render, proven                                                   [FAILs on c9bc86e23]
#   (C) --callees=paint: Ring.draw counts, its area comes from an in-tree base; the caller sits in another file, same targets
#                                                                                                    [FAILs on c9bc86e23]
#   (D) --callees=load (te.Protocol, docstrings, @abstractmethod on the Protocol's method, an __init__ that is no member):
#       MemStore, LooseStore (*args / **kwargs), StaticStore; not ShortStore (too few parameters), NeedyStore (one more
#       required), NoTtlStore (no `ttl`), AsyncStore (async def), PropStore (get is a property), AbstractStore (never runs)
#                                                                                                    [FAILs on c9bc86e23]
#   (E) a Protocol extending an in-tree Protocol: --callees=fill is {Solid.volume, Cube.volume}, --callees=outline (draw, from
#       the base) is {Drawable.draw, Cube.draw}; Circle has no volume                                [FAILs on c9bc86e23]
#   (F) --callees=follow: `def events() -> AsyncIterator` is met by an `async def` generator, not by a plain list
#                                                                                                    [FAILs on c9bc86e23]
#   (G) unchanged answers: a one-method Protocol, an open set (property, attribute, __call__, a base outside the tree),
#       asyncio.Protocol and an ABC each reach the declared class's method alone
#   (H) which receivers: --callees=Frame.show (a field annotated with the Protocol) and --callees=lazy (the import under
#       TYPE_CHECKING) are (A)'s list; `super().draw()`, `Drawable.draw( c )` and a Drawable imported from another package keep
#       today's one answer                                                                 [H1, H2 FAIL on c9bc86e23]
#   (I) determinism: two --callees=load runs are byte-identical
#   (J) which Protocol: `from typing import Protocol as P` is typing's; an `import` inside a function leaves the module's name alone,
#       so `from asyncio import Protocol` stays asyncio's                                            [J1 FAILs on c9bc86e23]
#   (K) what a body binds: a name rebound under an `if` or in `a = b = None` is no method, a decorator is `final` only when the file
#       binds it to typing's, and a keyword does not reach a parameter before `/`                    [FAILs on c9bc86e23]
#   (L) awaited or iterated: a `yield` of a nested function is not the method's, and `Awaitable` counts under the name the file
#       imports it by; concurrent.futures' Future is not awaited                                     [FAILs on c9bc86e23]
#   (M) inherited methods come in Python's C3 order: a shared ancestor after the classes overriding it, nothing past a base outside
#       the tree, no answer for a class no order exists for                                          [FAILs on c9bc86e23]
#
# Usage: test/pyprotocolcheck.sh [BIN]   (BIN defaults to RIPWIRE_BIN, then build/ripwire)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
FIX="$ROOT/test/pyprotocolfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

echo "pyprotocolcheck: BIN=$BIN  FIX=$FIX"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }

# verb VERB SYM → the answer (legend comments dropped) in $TMP/o; rc in $rc
verb(){ ( cd "$FIX" && "$BIN" . --no-cache "--$1=$2" ) 2>"$TMP/err" | perl -pe 's/<!--.*?-->//g' >"$TMP/o"; rc=${PIPESTATUS[0]}; }
rows(){ grep -o '<s [^>]*>' "$TMP/o" | sed -E 's/.* n="([^"]*)" p="([^":]*).*/\2:\1/' | sort; }
marked(){ grep -o '<s [^>]*>' "$TMP/o" | grep -E ' (via|prov)=' ; }   # a proven dispatch edge carries neither

# callees_is ARM SYM EXPECTED... — --callees=SYM lists exactly EXPECTED, every row proven
callees_is(){
    local arm="$1" sym="$2"; shift 2
    verb callees "$sym"
    local got want; got="$( rows )"; want="$( printf '%s\n' "$@" | sort )"
    if [ "$rc" -ne 0 ] || ! grep -q '<callees ' "$TMP/o"; then no "$arm premise: --callees=$sym rc=$rc $( head -c 300 "$TMP/err" )"
    elif [ -z "$got" ]; then no "$arm --callees=$sym judged 0 rows"
    elif [ "$got" = "$want" ] && [ -z "$( marked )" ]; then ok "$arm --callees=$sym = $( printf '%s' "$got" | tr '\n' ' ')"
    else no "$arm --callees=$sym got [$( printf '%s' "$got" | tr '\n' ' ')] want [$( printf '%s' "$want" | tr '\n' ' ')] marked=[$( marked | tr '\n' ' ' )]"; fi
}

DRAW_SET=( shapes.py:Drawable.draw shapes.py:Circle.draw shapes.py:Square.draw bases.py:Ring.draw bases.py:SubSquare.draw subproto.py:Cube.draw )
echo "=== (A) the Protocol's method and every covering class's ==="
callees_is "(A)" render "${DRAW_SET[@]}"

echo "=== (B) the structural implementor has its caller ==="
verb callers shapes.py:Circle.draw
r="$( grep -o '<s [^>]* n="render"[^>]*>' "$TMP/o" | head -1 )"
if [ "$rc" -eq 0 ] && [ -n "$r" ] && ! printf '%s' "$r" | grep -qE ' (via|prov)='; then ok "(B) render calls Circle.draw, proven: $r"
else no "(B) render is no proven caller of Circle.draw: rc=$rc [$( grep -o '<s [^>]*>' "$TMP/o" | tr '\n' ' ' )] $( head -c 300 "$TMP/err" )"; fi

echo "=== (C) a method held through an in-tree base; a caller in another file ==="
callees_is "(C)" paint "${DRAW_SET[@]}"

echo "=== (D) parameter lists ==="
callees_is "(D)" load stores.py:Store.get stores.py:MemStore.get stores.py:LooseStore.get stores.py:StaticStore.get

echo "=== (E) a Protocol extending a Protocol ==="
callees_is "(E1)" fill subproto.py:Solid.volume subproto.py:Cube.volume
callees_is "(E2)" outline shapes.py:Drawable.draw subproto.py:Cube.draw

echo "=== (F) awaitable results ==="
callees_is "(F)" follow streams.py:Feed.events streams.py:LiveFeed.events

echo "=== (G) one method, an open set, or no typing.Protocol: the declared class's method alone ==="
callees_is "(G1)" use_single openset.py:Single.close
callees_is "(G2)" use_property openset.py:WithProperty.rename
callees_is "(G3)" use_attribute openset.py:WithAttribute.grow
callees_is "(G4)" use_call openset.py:WithCall.reset
callees_is "(G5)" measure subproto.py:Foreign.weigh
callees_is "(G6)" use_wire openset.py:Wire.data_received
callees_is "(G7)" use_job openset.py:Job.start

echo "=== (H) which receivers dispatch ==="
callees_is "(H1)" Frame.show "${DRAW_SET[@]}"
callees_is "(H2)" lazy "${DRAW_SET[@]}"
callees_is "(H3)" Echo.replay shapes.py:Drawable.draw
callees_is "(H4)" unbound shapes.py:Drawable.draw
callees_is "(H5)" trace shapes.py:Drawable.draw

echo "=== (I) determinism ==="
( cd "$FIX" && "$BIN" . --no-cache --callees=load ) >"$TMP/d1" 2>/dev/null
( cd "$FIX" && "$BIN" . --no-cache --callees=load ) >"$TMP/d2" 2>/dev/null
if [ -s "$TMP/d1" ] && cmp -s "$TMP/d1" "$TMP/d2"; then ok "(I) two --callees=load runs are byte-identical ($( wc -c <"$TMP/d1" | tr -d ' ' ) B)"
else no "(I) --callees=load differs between runs (or is empty)"; fi

echo "=== (J) which Protocol a base clause names ==="
callees_is "(J1)" feed aliased.py:Sink.push aliased.py:FileSink.push
callees_is "(J2)" use_conn localimport.py:Conn.open_conn

echo "=== (K) what a class body binds, and which parameters a keyword reaches ==="
callees_is "(K)" show_pane panes.py:Pane.paint_pane panes.py:PlainPane.paint_pane panes.py:TypingFinalPane.paint_pane \
    panes.py:SpillPane.paint_pane panes.py:DebugPane.paint_pane

echo "=== (L) how a result is consumed ==="
callees_is "(L)" run_all tasks.py:Task.run_task tasks.py:NestedTask.run_task tasks.py:AliasTask.run_task

echo "=== (M) inherited methods in C3 order ==="
callees_is "(M)" show_it diamond.py:Panel.show_panel diamond.py:RightPanel.show_panel diamond.py:ShowMixin.show_panel diamond.py:SizedFirst.show_panel

if [ "$fail" -ne 0 ]; then echo "pyprotocolcheck: FAIL"; exit 1; fi
echo "pyprotocolcheck: PASS"
