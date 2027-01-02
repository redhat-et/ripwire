#!/usr/bin/env bash
# legocheck.sh — inheritance / "Lego" view gate (interface → impls → factory).
#
#   test/legocheck.sh                        # uses build/ripwire on test/legofix
#   RIPWIRE_BIN=asan/ripwire test/legocheck.sh
#
# Corpus test/legofix (multi-language, IN-TREE but OUTSIDE test/fixture so the golden
# never sees it): each language has an interface/base + >=2 concrete impls + a factory.
#   shapes.h  (C++)  interface Shape  -> {Circle, Square}          + makeShape
#   animal.ts (TS)   interface Animal -> {Dog, Cat}                + makeAnimal
#   Animal.java(Java)interface Animal -> {Wolf, Lion}, Cub:Wolf    + AnimalFactory
#   vehicle.rs(Rust) trait Vehicle    -> {Car, Bike} (impl for T)  + make_vehicle
#   go/packager.go (Go) interface Packager {Package, ConventionalFileName}, Deb (struct implementing both),
#                    SignedPackager (embeds Packager only), Walker (a method taking an interface literal)
#
# `Animal` is DELIBERATELY shared between TS and Java to regression-test the cross-language
# merge bug (P1a): the two must resolve to SEPARATE interfaces with own-language impls only.
#
# Assertions:
#   1) determinism — --for and --lego byte-identical run-to-run; warm==cold
#   2) C++ Shape -> {Circle,Square} with a correct method contract (<m>) in --for <lego>
#   3) mixed-lang: TS Animal and Java Animal DO NOT cross-merge (P1a lang-separation fix)
#   4) no garbage <m> contract for TS/Java interfaces (P1b: <m> only where sound)
#   5) Java capture: Wolf/Lion implement Animal; Cub extends Wolf (P2 superclass/super_interfaces)
#   6) Rust capture: Car/Bike implement Vehicle (P2 impl_item post-pass)
#   7) --lego=Shape surfaces the interface + BOTH impls + method contract + p= paths
#   8) --lego=Animal is own-language only (TS Dog/Cat OR Java Wolf/Lion — never both)
#   9) MCP `lego` verb returns the same interface + impls as --lego
#  10) xmllint: --for and --lego output well-formed
#  11) mutation-check: a deliberately-wrong assertion FAILS (the gate can detect regressions)
#  12) --lego=Render: a Rust trait with implementors beats a data-only C++ class of the same name (rv-pr432-delta B1)
#  16) Go (#404): --lego=Packager reads the interface's own two methods; an embed-only interface lists no <m>; a method of an
#      interface literal in a signature is not the interface's; a Go struct and a Rust trait keep the caveat
#  16b) #947 CodeRabbit: the Go body scan skips comments, stops only at the body's own `}`, counts elements by Go's grammar
#      (a wrapped union is one), and never lists or masks a type parameter constraint's method
#
# §P3 (2026-07-28): --for's embedded <lego> block now carries p= on <iface>/<impl> (identity parity with
# the standalone verb) and is SCOPED to the task's resolved surface. Assertion 2 below was updated: it
# matched the p-LESS row form exactly, i.e. it pinned the missing disambiguator. The new contract lives in
# test/legobundlecheck.sh; this gate keeps testing the interface/impl/contract CAPTURE, which is unchanged.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow repo-relative RIPWIRE_BIN
CORPUS="$ROOT/test/legofix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" legocheck   # a binary that cannot run fails every arm: stop before them

echo "legocheck: BIN=$BIN  CORPUS=$CORPUS"

# ── 1) determinism (--for) + warm==cold ───────────────────────────────────────
# L2 (round-1 lever B1, 2026-09-19): --sections=lego,compose opts back into the full <lego>…</lego> render
# this gate's assertions 2/4 below inspect (the interface/impl/contract CAPTURE this file exists to test,
# unaffected by the stub default: same post-filter data, see test/legobundlecheck.sh's identical note).
FORQ="animal shape vehicle interface implementation factory"
"$BIN" "$CORPUS" --no-cache --for="$FORQ" --sections=lego,compose 2>/dev/null > "$TMP/for_a"
"$BIN" "$CORPUS" --no-cache --for="$FORQ" --sections=lego,compose 2>/dev/null > "$TMP/for_b"
diff -q "$TMP/for_a" "$TMP/for_b" >/dev/null \
    && ok "determinism --for (byte-identical, $(wc -c <"$TMP/for_a" | tr -d ' ') B)" \
    || no "determinism --for (non-deterministic output)"

# warm==cold: a cached run must match the no-cache run byte-for-byte.
"$BIN" "$CORPUS" --cache="$TMP/idx.cache" --for="$FORQ" --sections=lego,compose 2>/dev/null >/dev/null   # cold: populate
"$BIN" "$CORPUS" --cache="$TMP/idx.cache" --for="$FORQ" --sections=lego,compose 2>/dev/null > "$TMP/for_warm"   # warm: reuse
diff -q "$TMP/for_a" "$TMP/for_warm" >/dev/null \
    && ok "warm==cold --for (cache byte-identical to cold)" \
    || no "warm!=cold --for (cache perturbs output)"

FOR="$( cat "$TMP/for_a" )"
# extract just the <lego>…</lego> block for the contained-scope assertions below
LEGO="$( printf '%s' "$FOR" | grep -o '<lego>.*</lego>' )"

# ── 2) C++ Shape -> {Circle, Square} + method contract ────────────────────────
printf '%s' "$LEGO" | grep -q '<iface n="Shape"' \
    && ok "--for <lego>: Shape interface present" \
    || no "--for <lego>: Shape interface missing"
# §P3 (2026-07-28): the bundle's rows now carry p= like the standalone verb's, so the impl row is
# `<impl n="Circle" p="…"/>`, not the old p-less `<impl n="Circle"/>`. This assertion pinned the
# ABSENCE of the disambiguator — the very defect §P3 fixed — so it is matched by name here and the p=
# requirement is asserted (with the query-scope half) in test/legobundlecheck.sh.
printf '%s' "$LEGO" | grep -q '<impl n="Circle"' && printf '%s' "$LEGO" | grep -q '<impl n="Square"' \
    && ok "--for <lego>: Shape impls Circle + Square" \
    || no "--for <lego>: Shape impls Circle/Square missing"
printf '%s' "$LEGO" | grep -q '<m pure="1">virtual double area() const = 0</m>' \
    && ok "--for <lego>: Shape method contract (area) correct" \
    || no "--for <lego>: Shape method contract missing/garbled"

# ── 4) NO garbage <m> for TS/Java: the contract must never contain 'interface Animal' ─
# (P1b: the C++-only <m> loop grabbed the TS/Java interface's own decl line as a "method".)
printf '%s' "$LEGO" | grep -Eq '<m[^>]*>[^<]*interface Animal' \
    && no "--for <lego>: GARBAGE <m>interface Animal</m> (P1b not fixed)" \
    || ok "--for <lego>: no garbage <m> for TS/Java interface (P1b)"

# ── 3/5/6/8) mixed-lang separation + Java/Rust capture — tested via --lego=TYPE ───
# Query one interface at a time so each block is unambiguous.
"$BIN" "$CORPUS" --no-cache --lego=Shape   2>/dev/null > "$TMP/lego_shape"
"$BIN" "$CORPUS" --no-cache --lego=Vehicle 2>/dev/null > "$TMP/lego_vehicle"
# --lego=Animal is ambiguous (TS + Java). Disambiguate by file substring (resolveFocus file:name).
"$BIN" "$CORPUS" --no-cache --lego="animal.ts:Animal"  2>/dev/null > "$TMP/lego_ts_animal"
"$BIN" "$CORPUS" --no-cache --lego="Animal.java:Animal" 2>/dev/null > "$TMP/lego_java_animal"

# determinism of --lego
"$BIN" "$CORPUS" --no-cache --lego=Shape 2>/dev/null > "$TMP/lego_shape_b"
diff -q "$TMP/lego_shape" "$TMP/lego_shape_b" >/dev/null \
    && ok "determinism --lego=Shape (byte-identical)" \
    || no "determinism --lego=Shape (non-deterministic)"

# 7) --lego=Shape: interface + both impls + contract + p= path
SHP="$( cat "$TMP/lego_shape" )"
printf '%s' "$SHP" | grep -q '<iface n="Shape"' \
    && ok "--lego=Shape: iface present" || no "--lego=Shape: iface missing"
printf '%s' "$SHP" | grep -q '<impl n="Circle"' && printf '%s' "$SHP" | grep -q '<impl n="Square"' \
    && ok "--lego=Shape: both impls (Circle, Square)" || no "--lego=Shape: impls missing"
printf '%s' "$SHP" | grep -Eq 'p="[^"]*shapes\.h"' \
    && ok "--lego=Shape: p= file path emitted" || no "--lego=Shape: p= path missing"
printf '%s' "$SHP" | grep -q '<m pure="1">virtual double area() const = 0</m>' \
    && ok "--lego=Shape: method contract present" || no "--lego=Shape: contract missing"

# 8) --lego=Animal own-language only — the merge-bug regression.
TSA="$( cat "$TMP/lego_ts_animal" )"
JVA="$( cat "$TMP/lego_java_animal" )"
# TS Animal: must contain Dog and Cat; must NOT contain Wolf or Lion.
if printf '%s' "$TSA" | grep -q '<impl n="Dog"' && printf '%s' "$TSA" | grep -q '<impl n="Cat"'; then
    if printf '%s' "$TSA" | grep -Eq '<impl n="(Wolf|Lion)"'; then
        no "--lego=Animal(TS): cross-lang leak — Java Wolf/Lion appear in TS Animal (P1a not fixed)"
    else
        ok "--lego=Animal(TS): own-language only (Dog, Cat; no Wolf/Lion)"
    fi
else
    no "--lego=Animal(TS): TS impls Dog/Cat missing (TS capture broken)"
fi
# Java Animal: must contain Wolf and Lion; must NOT contain Dog or Cat.
if printf '%s' "$JVA" | grep -q '<impl n="Wolf"' && printf '%s' "$JVA" | grep -q '<impl n="Lion"'; then
    if printf '%s' "$JVA" | grep -Eq '<impl n="(Dog|Cat)"'; then
        no "--lego=Animal(Java): cross-lang leak — TS Dog/Cat appear in Java Animal (P1a not fixed)"
    else
        ok "--lego=Animal(Java): own-language only (Wolf, Lion; no Dog/Cat)"
    fi
else
    no "--lego=Animal(Java): Java impls Wolf/Lion missing (Java super_interfaces capture broken)"
fi

# 5) Java superclass: Cub extends Wolf → Wolf gets an implementor Cub
"$BIN" "$CORPUS" --no-cache --lego=Wolf 2>/dev/null > "$TMP/lego_wolf"
printf '%s' "$( cat "$TMP/lego_wolf" )" | grep -q '<impl n="Cub"' \
    && ok "--lego=Wolf: Cub (extends Wolf, Java superclass) captured" \
    || no "--lego=Wolf: Cub missing (Java superclass capture broken)"

# 6) Rust impl_item: Car/Bike implement Vehicle
VEH="$( cat "$TMP/lego_vehicle" )"
if printf '%s' "$VEH" | grep -q '<impl n="Car"' && printf '%s' "$VEH" | grep -q '<impl n="Bike"'; then
    ok "--lego=Vehicle: Rust impls Car + Bike (impl_item post-pass)"
else
    no "--lego=Vehicle: Rust Car/Bike missing (impl_item post-pass broken)"
fi

# ── 12) FIX #1 (generic base/impl strip): Java `extends Base<String>` + Rust `impl<T> .. for Wrapper<T>` ─
# The base/derived name is recorded via a `generic_type` node carrying `<...>`; without stripping the type
# args the name is `Base<String>`/`Wrapper<T>` and misses byName["Base"]/["Wrapper"] → --lego empty.
"$BIN" "$CORPUS" --no-cache --lego=Base 2>/dev/null > "$TMP/lego_base"
printf '%s' "$( cat "$TMP/lego_base" )" | grep -q '<impl n="D"' \
    && ok "--lego=Base: Java generic base stripped (D implements Base<String>)" \
    || no "--lego=Base: generic-type args NOT stripped — D missing (FIX #1 Java not applied)"

"$BIN" "$CORPUS" --no-cache --lego=Draw 2>/dev/null > "$TMP/lego_draw"
printf '%s' "$( cat "$TMP/lego_draw" )" | grep -q '<impl n="Wrapper"' \
    && ok "--lego=Draw: Rust generic impl stripped (Wrapper impls Draw for Wrapper<T>)" \
    || no "--lego=Draw: generic-type args NOT stripped — Wrapper missing (FIX #1 Rust not applied)"

# ── 13) FIX #2 (nested-class contract): --lego=Outer must list outerMethod but NOT nestedMethod ─
# nestedMethod belongs to Outer::Nested (a class nested inside Outer); pure byte-containment over-lists it.
"$BIN" "$CORPUS" --no-cache --lego=Outer 2>/dev/null > "$TMP/lego_outer"
OUT="$( cat "$TMP/lego_outer" )"
if printf '%s' "$OUT" | grep -q '<m[^>]*>virtual void outerMethod() = 0</m>'; then
    if printf '%s' "$OUT" | grep -q 'nestedMethod'; then
        no "--lego=Outer: nested-class method leaked into Outer's contract (FIX #2 not applied)"
    else
        ok "--lego=Outer: own contract only (outerMethod present; nestedMethod excluded)"
    fi
else
    no "--lego=Outer: outerMethod missing (FIX #2 wrongly DROPPED a real own-method — false negative)"
fi

# ── 14) D8: zero-implementor interface vs genuine not-found MUST be distinguishable ─────────────
# --lego=Renderer (real symbol, deliberately zero implementors) must emit the interface + its contract
# with implementors="0" and exit 0 — NOT the old bare "<ctx></ctx>" no-message degrade. --lego=NoSuchType
# (not resolvable at all) must exit 1 with a "not found" message — a genuinely different outcome.
"$BIN" "$CORPUS" --no-cache --lego=Renderer 2>"$TMP/lego_renderer.err" > "$TMP/lego_renderer"
ECR=$?
REN="$( cat "$TMP/lego_renderer" )"
if [ "$ECR" = 0 ]; then ok "--lego=Renderer (0 implementors): exit 0"; else no "--lego=Renderer (0 implementors): should exit 0 (got $ECR)"; fi
printf '%s' "$REN" | grep -q '<iface n="Renderer"[^>]*implementors="0"' \
    && ok "--lego=Renderer: interface emitted with implementors=\"0\" (not a bare <ctx></ctx>)" \
    || no "--lego=Renderer: expected implementors=\"0\" iface, got: $REN"
printf '%s' "$REN" | grep -q '<m[^>]*>virtual void present() const = 0</m>' \
    && ok "--lego=Renderer: method contract still emitted despite zero implementors" \
    || no "--lego=Renderer: contract missing for the zero-implementor case"
[ -s "$TMP/lego_renderer.err" ] \
    && no "--lego=Renderer: unexpected stderr output for a legitimate zero-implementor answer: $( cat "$TMP/lego_renderer.err" )" \
    || ok "--lego=Renderer: no stderr noise"

"$BIN" "$CORPUS" --no-cache --lego=NoSuchType 2>"$TMP/lego_nf.err" > "$TMP/lego_nf"
ENF=$?
if [ "$ENF" = 1 ]; then ok "--lego=NoSuchType (not found): exit 1"; else no "--lego=NoSuchType (not found): should exit 1 (got $ENF)"; fi
grep -q 'not found' "$TMP/lego_nf.err" \
    && ok "--lego=NoSuchType: stderr reports not-found" \
    || no "--lego=NoSuchType: expected a not-found message on stderr, got: $( cat "$TMP/lego_nf.err" )"

if command -v xmllint >/dev/null 2>&1; then
    printf '%s' "$REN" | xmllint --noout - 2>/dev/null \
        && ok "xml well-formed (--lego=Renderer, 0 implementors)" || no "xml malformed (--lego=Renderer)"
fi

# 14b) MCP `lego` verb: same distinction — zero-implementor returns real content, not-found errors out.
REQR='{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"lego","arguments":{"path":"'"$CORPUS"'","type":"Renderer"}}}'
printf '%s\n' "$REQR" | "$BIN" --mcp 2>/dev/null > "$TMP/mcp_renderer" || true
MCPR="$( cat "$TMP/mcp_renderer" )"
if printf '%s' "$MCPR" | grep -q 'iface n=\\"Renderer\\"' && printf '%s' "$MCPR" | grep -q 'implementors=\\"0\\"'; then
    ok "MCP lego verb: Renderer (0 implementors) returns real content, not an error"
else
    no "MCP lego verb: Renderer (0 implementors) should return content, got: $MCPR"
fi
REQNF='{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"lego","arguments":{"path":"'"$CORPUS"'","type":"NoSuchType"}}}'
printf '%s\n' "$REQNF" | "$BIN" --mcp 2>/dev/null > "$TMP/mcp_nf" || true
MCPNF="$( cat "$TMP/mcp_nf" )"
if printf '%s' "$MCPNF" | grep -qi '"error"' && printf '%s' "$MCPNF" | grep -q 'not found'; then
    ok "MCP lego verb: NoSuchType errors with an unambiguous not-found message (D8: no longer conflated)"
else
    no "MCP lego verb: NoSuchType should error with a not-found message, got: $MCPNF"
fi

# ── 15) rv-pr432-delta B1: implementors outrank "contract extracted" on --lego's type rung ───────────────────────
# Kept in a throwaway corpus, not test/legofix (other gates pin that tree's bytes). A Rust `trait Render` with two
# implementors and a same-named, data-only C++ class (no methods, no implementors) in a vendored header: the
# extracted-contract key depends on the language (C++/ObjC; Go interfaces since #404), so it must sort BELOW hasImplementor, or the
# empty C++ answer would beat the trait. Red before the key swap, green after.
XC="$TMP/xlangpick"; mkdir -p "$XC/src" "$XC/ext"
cat > "$XC/src/render.rs" <<'RS'
pub trait Render {
    fn render(&self) -> String;
}
pub struct Button;
impl Render for Button {
    fn render(&self) -> String { String::from("b") }
}
pub struct Label;
impl Render for Label {
    fn render(&self) -> String { String::from("l") }
}
RS
cat > "$XC/ext/render.hpp" <<'HPP'
namespace vendor {
class Render {
 public:
  int frame;
};
}
HPP
"$BIN" "$XC" --no-cache --lego=Render 2>/dev/null > "$TMP/lego_xpick"
XP="$( cat "$TMP/lego_xpick" )"
if printf '%s' "$XP" | grep -q '<iface n="Render" [^>]*p="src/render.rs"[^>]*implementors="2"' \
   && printf '%s' "$XP" | grep -q '<impl n="Button"' && printf '%s' "$XP" | grep -q '<impl n="Label"'; then
    ok "--lego=Render: the Rust trait with 2 implementors beats a data-only C++ class of the same name"
else
    no "--lego=Render: expected the Rust trait (src/render.rs, implementors=2, Button+Label), got: $XP"
fi

# ── 16) #404: a Go interface's method contract is read off its own body ──────────────────────────────────────────────
# langfacts.h legoContract: Go = InterfacesOnly. Red on main: every Go type printed methods="0" caveat="not-extracted-for-lang".
# What must hold for the contract to be SOUND (not merely present): each <m> is a method signature from the interface's own
# body — never the `type Packager interface {` line, never an embedded interface's name, never a method of an interface
# literal written in a parameter type (scoped to the named interface by the scope walker, serialize.h legoContractMembers).
# Rows are counted by their CLOSING tag: the compact legend spells "<m>" in prose, never "</m>".
"$BIN" "$CORPUS" --no-cache --lego=Packager           2>/dev/null > "$TMP/lego_go_packager"
"$BIN" "$CORPUS" --no-cache --lego=SignedPackager     2>/dev/null > "$TMP/lego_go_signed"
"$BIN" "$CORPUS" --no-cache --lego=ReadSignedPackager 2>/dev/null > "$TMP/lego_go_readsigned"
"$BIN" "$CORPUS" --no-cache --lego=Number             2>/dev/null > "$TMP/lego_go_number"
"$BIN" "$CORPUS" --no-cache --lego=Walker             2>/dev/null > "$TMP/lego_go_walker"
"$BIN" "$CORPUS" --no-cache --lego=Deb                2>/dev/null > "$TMP/lego_go_deb"
GOP="$( cat "$TMP/lego_go_packager" )"
if printf '%s' "$GOP" | grep -q '<iface n="Packager" p="go/packager.go" defs="1"'; then
    ok "--lego=Packager (Go): iface row present, no caveat between p= and defs="
    NGOM="$( printf '%s' "$GOP" | grep -o '</m>' | wc -l | tr -d ' ' )"
    if [ "$NGOM" = 2 ]; then
        ok "--lego=Packager (Go): exactly 2 <m> rows"
    else
        no "--lego=Packager (Go): expected 2 <m> rows, got $NGOM: $GOP"
    fi
    printf '%s' "$GOP" | grep -q '<m>Package(info \*Info, w io.Writer) error</m>' \
       && printf '%s' "$GOP" | grep -q '<m>ConventionalFileName(info \*Info) string</m>' \
        && ok "--lego=Packager (Go): Package + ConventionalFileName signatures read from the interface body" \
        || no "--lego=Packager (Go): contract rows missing or garbled: $GOP"
    printf '%s' "$GOP" | grep -Eq '<m[^>]*>[^<]*(interface|type Packager)' \
        && no "--lego=Packager (Go): the declaration line was passed off as a method: $GOP" \
        || ok "--lego=Packager (Go): no <m> carries the interface's own declaration line"
    printf '%s' "$GOP" | grep -q 'unread_elems=' \
        && no "--lego=Packager (Go): unread_elems should be absent (all body elements are listed methods): $GOP" \
        || ok "--lego=Packager (Go): no unread_elems (every body element is a listed method)"
else
    no "--lego=Packager (Go): expected the iface row without a caveat, got: $GOP"
fi
GOS="$( cat "$TMP/lego_go_signed" )"
if printf '%s' "$GOS" | grep -q '<iface n="SignedPackager" p="go/packager.go" defs="1"'; then
    printf '%s' "$GOS" | grep -q '</m>' \
        && no "--lego=SignedPackager (Go, embed only): an embedded interface was passed off as a method: $GOS" \
        || ok "--lego=SignedPackager (Go, embed only): no <m> row (the embedded Packager is not a method of its own)"
    printf '%s' "$GOS" | grep -q 'unread_elems="1"' \
        && ok "--lego=SignedPackager (Go): unread_elems=1 (the embedded Packager is disclosed)" \
        || no "--lego=SignedPackager (Go): expected unread_elems=\"1\" for the embedded Packager, got: $GOS"
else
    no "--lego=SignedPackager (Go): expected the iface row without a caveat, got: $GOS"
fi
GORS="$( cat "$TMP/lego_go_readsigned" )"
if printf '%s' "$GORS" | grep -q '<iface n="ReadSignedPackager" p="go/packager.go" defs="1"'; then
    NRSOM="$( printf '%s' "$GORS" | grep -o '</m>' | wc -l | tr -d ' ' )"
    if [ "$NRSOM" = 1 ] && printf '%s' "$GORS" | grep -q '<m>Verify('; then
        ok "--lego=ReadSignedPackager (Go, mixed): one <m> (Verify), the embed is not a method"
    else
        no "--lego=ReadSignedPackager (Go, mixed): expected 1 <m> (Verify), got $NRSOM: $GORS"
    fi
    printf '%s' "$GORS" | grep -q 'unread_elems="1"' \
        && ok "--lego=ReadSignedPackager (Go): unread_elems=1 (the embedded Packager is disclosed)" \
        || no "--lego=ReadSignedPackager (Go): expected unread_elems=\"1\", got: $GORS"
else
    no "--lego=ReadSignedPackager (Go): expected the iface row without a caveat, got: $GORS"
fi
GONU="$( cat "$TMP/lego_go_number" )"
if printf '%s' "$GONU" | grep -q '<iface n="Number" p="go/packager.go" defs="1"'; then
    printf '%s' "$GONU" | grep -q '</m>' \
        && no "--lego=Number (Go, type-set): a type term was passed off as a method: $GONU" \
        || ok "--lego=Number (Go, type-set): no <m> row (type terms are not methods)"
    printf '%s' "$GONU" | grep -q 'unread_elems="1"' \
        && ok "--lego=Number (Go): unread_elems=1 (the type-set constraint is disclosed)" \
        || no "--lego=Number (Go): expected unread_elems=\"1\", got: $GONU"
else
    no "--lego=Number (Go): expected the iface row without a caveat, got: $GONU"
fi
GOW="$( cat "$TMP/lego_go_walker" )"
NGOW="$( printf '%s' "$GOW" | grep -o '</m>' | wc -l | tr -d ' ' )"
# #947 CodeRabbit: a Go method_elem has no body, so its whole span is the signature — the interface literal is printed in full
# (serialize.h cleanSigText), not cut at its `{` as cleanSig's body rule did (`Walk(n interface`, red on 6577491ca).
if [ "$NGOW" = 1 ] && printf '%s' "$GOW" | grep -qF '<m>Walk(n interface{ Pos() int }) bool</m>'; then
    ok "--lego=Walker (Go): one <m>, the whole Walk(n interface{ Pos() int }) bool"
else
    no "--lego=Walker (Go): expected exactly one <m>, Walk(n interface{ Pos() int }) bool, got $NGOW: $GOW"
fi
printf '%s' "$GOW" | grep -q '<m>Pos()' \
    && no "--lego=Walker (Go): Pos, a method of the parameter's interface literal, was listed as Walker's: $GOW" \
    || ok "--lego=Walker (Go): Pos (the parameter's interface literal) is not in Walker's contract"
printf '%s' "$GOW" | grep -q 'unread_elems=' \
    && no "--lego=Walker (Go): unread_elems should be absent (the interface literal is inside Walk's signature span): $GOW" \
    || ok "--lego=Walker (Go): no unread_elems (the interface literal is inside Walk's signature span)"
grep -q '<iface n="Deb" p="go/packager.go" methods="0" caveat="not-extracted-for-lang"' "$TMP/lego_go_deb" \
    && ok "--lego=Deb (Go struct): keeps the caveat — its methods are declared by receiver, outside its body" \
    || no "--lego=Deb (Go struct): expected methods=\"0\" caveat=\"not-extracted-for-lang\", got: $( cat "$TMP/lego_go_deb" )"
grep -q '<iface n="Vehicle" p="vehicle.rs" methods="0" caveat="not-extracted-for-lang"' "$TMP/lego_vehicle" \
    && ok "--lego=Vehicle (Rust trait): still carries the caveat (its members are not captured as methods)" \
    || no "--lego=Vehicle (Rust trait): expected the caveat to stay, got: $VEH"
"$BIN" "$CORPUS" --no-cache --legend=full --lego=SignedPackager 2>/dev/null \
    | grep -q "Go interface's embedded interfaces and type-set terms" \
    && ok "--lego legend states the floor: a Go interface's embedded interfaces and type-set terms are not read" \
    || no "--lego legend does not state the embedded-interface and type-set-term floor for Go"
# #947 CodeRabbit: that Go clause rides its own comment on a Go interface target only; a Rust or C++ answer keeps the base
# legend bytes (red on 6577491ca, where the shared kLegoLegend carried the Go wording on every answer).
for NONGO in Vehicle Shape; do
    NGL="$( "$BIN" "$CORPUS" --no-cache --legend=full --lego=$NONGO 2>/dev/null )"
    if ! printf '%s' "$NGL" | grep -q 'ripwire lego: ONE interface/base type' || ! printf '%s' "$NGL" | grep -q "<iface n=\"$NONGO\""; then
        no "--lego=$NONGO (not Go): premise — expected the full legend and the $NONGO row, got: $( printf '%s' "$NGL" | head -c 300 )"
    elif printf '%s' "$NGL" | grep -q "Go interface"; then
        no "--lego=$NONGO (not Go): the legend carries the Go interface clause"
    else
        ok "--lego=$NONGO (not Go): the base legend, with no Go interface clause"
    fi
done

# ── 16b) #947 CodeRabbit: the Go body scan reads Go's grammar, not lines and first braces ─────────────────────────────
# Throwaway corpus (test/legofix bytes are pinned by other gates). Each type is one CodeRabbit finding, red on 6577491ca:
#   Commented  a `{ }` inside a comment before the body was taken as the body (unread_elems absent; want 1)
#   Box        a type parameter's constraint method (Key) was listed as Box's <m>, and its span, ending before the body,
#              wrapped the covered-byte mask's upper bound (rc 133/139); want one <m>, Get() T, and a clean exit
#   Wrapped    one union written over two lines counted as two elements (want 1)
#   Mixed      a nested `~struct{ X int }` ended the walk at its own `}` (unread_elems=1; want 2: the term and Other)
GB="$TMP/gobody"; mkdir -p "$GB"
cat > "$GB/cr.go" <<'GO'
package cr

// Commented has a brace inside a comment before its body.
type Commented /* { } */ interface {
	Embedded
}

// Embedded is embedded by Commented.
type Embedded interface {
	E() int
}

// Box's type parameter constraint declares Key; Box's own contract is Get alone.
type Box[T interface{ Key() string }] interface {
	Get() T
}

// Wrapped is one union written across two lines.
type Wrapped interface {
	~int |
		~float64
}

// Mixed holds a struct type term and an embedded interface.
type Mixed interface {
	~struct{ X int }; Other
}

// Other is embedded by Mixed.
type Other interface {
	O()
}
GO
gobody(){ "$BIN" "$GB" --no-cache --lego="$1" 2>/dev/null > "$TMP/gobody_$1"; echo $?; }
RC="$( gobody Commented )"
grep -q '<iface n="Commented" p="cr.go" defs="1"[^>]* unread_elems="1"' "$TMP/gobody_Commented" && [ "$RC" = 0 ] \
    && ok "--lego=Commented (Go): a brace inside a comment is not the body's; unread_elems=1 (Embedded)" \
    || no "--lego=Commented (Go): expected unread_elems=\"1\" (rc $RC), got: $( grep -o '<iface[^>]*>' "$TMP/gobody_Commented" )"
RC="$( gobody Box )"
NBOX="$( grep -o '</m>' "$TMP/gobody_Box" | wc -l | tr -d ' ' )"
if [ "$RC" = 0 ] && [ "$NBOX" = 1 ] && grep -qF '<m>Get() T</m>' "$TMP/gobody_Box"; then
    ok "--lego=Box (Go, generic): exits 0 with one <m>, Get() T; the constraint's Key is not Box's"
else
    no "--lego=Box (Go, generic): expected rc 0 and one <m> Get() T, got rc $RC, $NBOX rows: $( grep -o '<iface.*</iface>' "$TMP/gobody_Box" )"
fi
grep -q 'unread_elems=' "$TMP/gobody_Box" \
    && no "--lego=Box (Go, generic): unread_elems should be absent (Get is the body's only element)" \
    || ok "--lego=Box (Go, generic): no unread_elems"
RC="$( gobody Wrapped )"
grep -q '<iface n="Wrapped"[^>]* unread_elems="1"' "$TMP/gobody_Wrapped" && [ "$RC" = 0 ] \
    && ok "--lego=Wrapped (Go): a union wrapped after its | is one element (unread_elems=1)" \
    || no "--lego=Wrapped (Go): expected unread_elems=\"1\" (rc $RC), got: $( grep -o '<iface[^>]*>' "$TMP/gobody_Wrapped" )"
RC="$( gobody Mixed )"
grep -q '<iface n="Mixed"[^>]* unread_elems="2"' "$TMP/gobody_Mixed" && [ "$RC" = 0 ] \
    && ok "--lego=Mixed (Go): a nested struct term does not end the body; unread_elems=2 (the term and Other)" \
    || no "--lego=Mixed (Go): expected unread_elems=\"2\" (rc $RC), got: $( grep -o '<iface[^>]*>' "$TMP/gobody_Mixed" )"

# ── 9) MCP `lego` verb parity with --lego=Shape ───────────────────────────────
if printf '%s' "$SHP" | grep -q '<iface n="Shape"'; then
    REQ='{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"lego","arguments":{"path":"'"$CORPUS"'","type":"Shape"}}}'
    printf '%s\n' "$REQ" | "$BIN" --mcp 2>/dev/null > "$TMP/mcp_out" || true
    MCP="$( cat "$TMP/mcp_out" )"
    if printf '%s' "$MCP" | grep -q 'iface n=\\"Shape\\"' \
       && printf '%s' "$MCP" | grep -q 'impl n=\\"Circle\\"' \
       && printf '%s' "$MCP" | grep -q 'impl n=\\"Square\\"'; then
        ok "MCP lego verb: Shape + Circle + Square (parity with --lego)"
    else
        no "MCP lego verb: missing Shape/Circle/Square (see $TMP/mcp_out)"
    fi
fi

# ── 10) well-formed XML ───────────────────────────────────────────────────────
if command -v xmllint >/dev/null 2>&1; then
    printf '%s' "$FOR" | xmllint --noout - 2>/dev/null \
        && ok "xml well-formed (--for)" || no "xml malformed (--for)"
    printf '%s' "$SHP" | xmllint --noout - 2>/dev/null \
        && ok "xml well-formed (--lego=Shape)" || no "xml malformed (--lego=Shape)"
    printf '%s' "$VEH" | xmllint --noout - 2>/dev/null \
        && ok "xml well-formed (--lego=Vehicle)" || no "xml malformed (--lego=Vehicle)"
else
    ok "xml well-formed (xmllint absent — skipped)"
fi

# ── 11) mutation-check: this WRONG assertion MUST fail (proves the gate has teeth) ──
if printf '%s' "$SHP" | grep -q '<impl n="Triangle"'; then
    no "mutation-check: found a Triangle impl that should not exist (gate is broken)"
else
    ok "mutation-check: absent Triangle correctly not matched (gate discriminates)"
fi

[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit "$fail"
