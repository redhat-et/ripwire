#!/usr/bin/env bash
# formacrofamilycheck.sh — N4: the rule="macro" step of --for's <exemplar_family> (src/exemplarfamily.h familiesByMacro).
#
# WHY. On `--for="add a new Envoy extension"` the picker answered rule="base" key="BootstrapExtension" — four bootstrap-extension
# classes, 1,959 B — and named NEITHER of the two things a new Envoy extension actually does: derive from UnifiedFactoryBase and
# register with REGISTER_FACTORY. Zero occurrences of either in the unpaged 42,650 B answer, so a gap, not a paging loss. The macro
# rule reads the registration itself: the classes one column-0 ALL-CAPS macro registers, keyed by the macro, with the base its
# members share. Measured at the lane: it fires on 2 rows of a 20-row add-a-new-X battery (envoy, llvm-project) and leaves the other
# 18 byte-identical.
#
# WHAT EACH ARM CLAIMS, and every negative arm has a POSITIVE TWIN — a "must not print X" arm passes on unfixed code too, so each
# one is paired with the same fixture or the same shape showing the rule DOES fire when its condition holds:
#   (m1) FIRES — a C++ tree where three files register a class with one macro and those classes share a base: rule="macro" key= the
#        macro, base= the base, n= the members. On an unfixed binary this arm is the rule="base" answer and FAILS.
#   (m2) BREADTH — it is not one fixture's shape: a second tree, a macro named for the head word itself (ADD_SHAPE) and a different
#        base, fires too. A rule that fires on one shape is a splice.
#   (m3) OTHER KIND (negative) — a macro that names ANOTHER kind is no candidate: INIT_PASS registers passes, so on `add a new
#        driver` the right rule="base" answer must survive even though every member sits under src/drivers/. Its POSITIVE TWIN
#        (m3b) is the same fixture asked `add a new pass`, where INIT_PASS is exactly the answer and fires.
#        This shape is the one picked-Wrong the rule produced before the guard (llvm-project, `add a new target`).
#   (m4) FILES FLOOR (negative) — the same macro in only two files is a local idiom, not a repo-wide registration: no macro family,
#        the base answer stands. POSITIVE TWIN: (m1), the same shape in three files.
#   (m5) BASE FLOOR (negative) — three files, but the registered classes share no base: no macro family, the base answer stands.
#        base= is half the answer, so a family without one is not a family. POSITIVE TWIN: (m1).
#   (m6) LEGEND — a macro answer's own legend defines rule="macro", base= and base_p=, in BOTH dialects (--legend=compact, the CLI
#        default, and --legend=full). NEGATIVE HALF: a non-macro answer from the same binary carries none of that text — the clause
#        is present-only, which is what keeps every row the rule does not fire on byte-identical.
#   (m7) KEY_P — key_p= is the TYPICAL member's own registration line: the first <m>'s file, below that member's own line. A key_p
#        pointing at the macro's #define, or at some other member's file, would not be the line a new sibling copies.
#   (m8) NO C FAMILY ELSEWHERE (negative) — a Python tree's add-a-new-X answer carries no rule="macro" and no base=: the pass is C
#        and C++ only (langFacts xMacroRows). POSITIVE TWIN: (m1) on the C++ tree, same binary, same run.
#   (m9) the macro answer is deterministic (the same bytes twice) and parses as XML, with no double hyphen in a legend comment.
#  (m10) INDEX SITES — the sites come from the index (a call-shaped reference to an ALL-CAPS name), so only the files holding
#        one are read and only their recorded lines are parsed. These are the shapes that derivation must still see, each one
#        a miss mode named before it was tested, and the whole arm is red on a binary without the rule:
#          * a sibling argument that is itself a MACRO (`MAKE_TAG( gamma )`) or a comma-bearing TEMPLATE (`Tmpl<int, long>`)
#            does not disturb the first-argument parse — the line is still handed to macroSiteOf byte for byte;
#          * a registration-only .cc whose class lives in a HEADER is still a member (the envoy config.h/config.cc shape),
#            which is the case that would be lost if a file with no class of its own were skipped;
#          * a class registered through a `#define`d ALIAS of the macro is a member of the ALIAS, not of the macro it expands
#            to, and the macro's name INSIDE the `#define` body is no site at all, because it is not at column 0.
#  (m11) AMBIGUITY (negative) — a first argument that TWO other files define is dropped, not guessed: base= would otherwise be
#        a guessed base, and base= is half the answer. POSITIVE TWIN: the three unambiguous members of the same fixture.
#  (m12) RUST (negative) — a Rust tree whose every file calls an ALL-CAPS macro at column 0 gets no macro family: the pass is
#        C and C++ only, so no Rust RefRole::Macro row can enter it. POSITIVE TWIN: (m1) on the C++ tree.
#
# Usage: formacrofamilycheck.sh [BINARY] [ROOT]   — the BINARY FIRST (test/pargates.py passes (root, binary); a single gate is the
# other way round, exactly like its sibling test/forexemplarcheck.sh).
set -u
ROOT="$( cd "${2:-$( dirname "$0" )/..}" && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
# the arms run from inside a fixture directory, so the binary must be an absolute path even when the caller gave a relative one
[ -e "$BIN" ] && BIN="$( cd "$( dirname "$BIN" )" && pwd )/$( basename "$BIN" )"
echo "formacrofamilycheck: BIN=$BIN"
fail=0
# a lost PASS line must not be silent: a failed write sets the accumulator, exactly as test/forexemplarcheck.sh does
# (test/gateexitcheck.sh arm (G1) fails a gate whose ok() swallows its own write failure)
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
F="$TMP/fx"

# ── fixtures ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────
# (m1)(m6)(m7) w: three .cc files, each defining one class over WidgetBase and registering it at column 0. The class and its
# registration share a file on purpose — that is how llvm's INITIALIZE_PASS and envoy's REGISTER_FACTORY are written — so key_p=
# can be checked against the typical member's own <m> row.
mkdir -p "$F/w/src/widgets"
printf 'class WidgetBase {\npublic:\n    virtual ~WidgetBase() {}\n    virtual int make() { return 0; }\n};\n' > "$F/w/src/widgets/base.h"
for s in alpha beta gamma; do
    S="$( printf '%s' "$s" | awk '{ print toupper( substr( $0, 1, 1 ) ) substr( $0, 2 ) }' )"
    cat > "$F/w/src/widgets/$s.cc" <<CPP
#include "base.h"

class ${S}WidgetFactory : public WidgetBase {
public:
    int make() override { return 1; }
};

REGISTER_WIDGET_FACTORY( ${S}WidgetFactory, "$s" );
CPP
done

# (m2) s: a different shape — the macro is named for the head word itself (ADD_SHAPE, not *_FACTORY) and the base is another one.
mkdir -p "$F/s/src/shapes"
printf 'class ShapeBase {\npublic:\n    virtual ~ShapeBase() {}\n    virtual double area() { return 0.0; }\n};\n' > "$F/s/src/shapes/base.h"
for s in circle square triangle; do
    S="$( printf '%s' "$s" | awk '{ print toupper( substr( $0, 1, 1 ) ) substr( $0, 2 ) }' )"
    cat > "$F/s/src/shapes/$s.cc" <<CPP
#include "base.h"

class ${S} : public ShapeBase {
public:
    double area() override { return 1.0; }
};

ADD_SHAPE( ${S} );
CPP
done

# (m3)(m3b) p: INIT_PASS registers passes; three *Driver classes over DriverBase live in the SAME directory src/drivers, so the pass
# family's scope holds the word `driver` and, without the other-kind guard, matches `add a new driver` on the scope alone and ties.
# (The directory is src/drivers and not src/target because the crawl excludes a `target/` directory as a build output — a fixture
# under one indexes zero files and every arm on it is vacuous.)
mkdir -p "$F/p/src/drivers"
printf 'class PassBase {\npublic:\n    virtual ~PassBase() {}\n    virtual int run() { return 0; }\n};\n' > "$F/p/src/drivers/pass_base.h"
printf 'class DriverBase {\npublic:\n    virtual ~DriverBase() {}\n    virtual int emit() { return 0; }\n};\n' > "$F/p/src/drivers/driver_base.h"
for s in alpha beta gamma; do
    S="$( printf '%s' "$s" | awk '{ print toupper( substr( $0, 1, 1 ) ) substr( $0, 2 ) }' )"
    cat > "$F/p/src/drivers/${s}_pass.cc" <<CPP
#include "pass_base.h"

class ${S}Pass : public PassBase {
public:
    int run() override { return 1; }
};

INIT_PASS( ${S}Pass, "$s" );
CPP
    cat > "$F/p/src/drivers/${s}_driver.cc" <<CPP
#include "driver_base.h"

class ${S}Driver : public DriverBase {
public:
    int emit() override { return 1; }
};
CPP
done

# (m4) t2: the w shape with the registration in TWO files only (the third class is registered nowhere).
mkdir -p "$F/t2/src/widgets"
cp "$F/w/src/widgets/base.h" "$F/t2/src/widgets/base.h"
cp "$F/w/src/widgets/alpha.cc" "$F/t2/src/widgets/alpha.cc"
cp "$F/w/src/widgets/beta.cc" "$F/t2/src/widgets/beta.cc"
sed '/^REGISTER_WIDGET_FACTORY/d' "$F/w/src/widgets/gamma.cc" > "$F/t2/src/widgets/gamma.cc"

# (m5) nb: three files register three classes that share NO base, beside a real three-member WidgetBase family.
mkdir -p "$F/nb/src/widgets" "$F/nb/src/reg"
cp "$F/w/src/widgets/base.h" "$F/nb/src/widgets/base.h"
for s in alpha beta gamma; do
    S="$( printf '%s' "$s" | awk '{ print toupper( substr( $0, 1, 1 ) ) substr( $0, 2 ) }' )"
    printf '#include "base.h"\n\nclass %sWidget : public WidgetBase {\npublic:\n    int make() override { return 1; }\n};\n' "$S" > "$F/nb/src/widgets/$s.cc"
    cat > "$F/nb/src/reg/$s.cc" <<CPP
class ${S}Registrar {
public:
    int go() { return 1; }
};

REGISTER_WIDGET_FACTORY( ${S}Registrar, "$s" );
CPP
done

# (m8) py: a Python tree with a real base family and no macro anywhere.
mkdir -p "$F/py/app/handlers"
printf 'class Handler:\n    def handle(self):\n        return 0\n' > "$F/py/app/handlers/base.py"
for h in json xml csv; do
    H="$( printf '%s' "$h" | awk '{ print toupper( substr( $0, 1, 1 ) ) substr( $0, 2 ) }' )"
    printf 'from .base import Handler\n\n\nclass %sHandler(Handler):\n    def handle(self):\n        return 1\n' "$H" > "$F/py/app/handlers/$h.py"
done

# (m10) ix: the index-path shapes. alpha is plain; gamma's SECOND argument is a macro and delta's is a comma-bearing template;
# eps is registered from a .cc whose class lives in eps.h (the envoy config.h/config.cc shape); beta is registered through a
# `#define`d ALIAS, so it belongs to REG_ALIAS, and the REGISTER_WIDGET_FACTORY inside that #define body is not at column 0.
mkdir -p "$F/ix/src/widgets"
cp "$F/w/src/widgets/base.h" "$F/ix/src/widgets/base.h"
cp "$F/w/src/widgets/alpha.cc" "$F/ix/src/widgets/alpha.cc"
cat > "$F/ix/src/widgets/beta.cc" <<'CPP'
#include "base.h"

class BetaWidgetFactory : public WidgetBase {
public:
    int make() override { return 1; }
};

#define REG_ALIAS( T ) REGISTER_WIDGET_FACTORY( T, "aliased" )
REG_ALIAS( BetaWidgetFactory );
CPP
cat > "$F/ix/src/widgets/gamma.cc" <<'CPP'
#include "base.h"

class GammaWidgetFactory : public WidgetBase {
public:
    int make() override { return 1; }
};

REGISTER_WIDGET_FACTORY( GammaWidgetFactory, MAKE_TAG( gamma ) );
CPP
cat > "$F/ix/src/widgets/delta.cc" <<'CPP'
#include "base.h"

template <class A, class B> struct Tmpl { int v; };

class DeltaWidgetFactory : public WidgetBase {
public:
    int make() override { return 1; }
};

REGISTER_WIDGET_FACTORY( DeltaWidgetFactory, Tmpl<int, long> );
CPP
printf '#include "base.h"\n\nclass EpsWidgetFactory : public WidgetBase {\npublic:\n    int make() override;\n};\n' > "$F/ix/src/widgets/eps.h"
printf '#include "eps.h"\n\nint EpsWidgetFactory::make() { return 1; }\n\nREGISTER_WIDGET_FACTORY( EpsWidgetFactory, "eps" );\n' > "$F/ix/src/widgets/eps.cc"

# (m11) amb: DupWidgetFactory is defined in two files, neither the registration's own, so the site is ambiguous.
mkdir -p "$F/amb/src/widgets" "$F/amb/src/a" "$F/amb/src/b" "$F/amb/src/reg"
cp "$F/w/src/widgets/base.h" "$F/amb/src/widgets/base.h"
for s in a b; do
    printf '#include "../widgets/base.h"\n\nclass DupWidgetFactory : public WidgetBase {\npublic:\n    int make() override { return 1; }\n};\n' > "$F/amb/src/$s/dup.h"
done
printf 'REGISTER_WIDGET_FACTORY( DupWidgetFactory, "dup" );\n' > "$F/amb/src/reg/dup.cc"
cp "$F/w/src/widgets/alpha.cc" "$F/w/src/widgets/beta.cc" "$F/w/src/widgets/gamma.cc" "$F/amb/src/widgets/"

# (m12) rs: a Rust tree that calls an ALL-CAPS macro at column 0 in every file, beside a real trait family.
mkdir -p "$F/rs/src/widgets"
printf 'pub trait WidgetBase {\n    fn make(&self) -> u32;\n}\n' > "$F/rs/src/widgets/base.rs"
for s in alpha beta gamma; do
    S="$( printf '%s' "$s" | awk '{ print toupper( substr( $0, 1, 1 ) ) substr( $0, 2 ) }' )"
    printf 'use crate::widgets::base::WidgetBase;\n\npub struct %sWidget;\n\nimpl WidgetBase for %sWidget {\n    fn make(&self) -> u32 { 1 }\n}\n\nREGISTER_WIDGET_FACTORY!( %sWidget );\n' "$S" "$S" "$S" > "$F/rs/src/widgets/$s.rs"
done

run(){ local fx="$1"; shift; ( cd "$F/$fx" || exit 1; "$BIN" "$F/$fx" --no-cache "$@" 2>/dev/null </dev/null ); }
block(){ grep -o '<exemplar_family .*</exemplar_family>' "$1" | head -1; }

# fam ARM FIXTURE TASK RULE KEY BASE N — the block fires with rule=, key=, base= and n=
fam(){
    local arm="$1" fx="$2" task="$3" rule="$4" key="$5" base="$6" n="$7"
    if ! run "$fx" "--for=$task" >"$TMP/o.xml"; then no "($arm) $fx: ripwire failed on: $task"; return; fi
    local b; b="$( block "$TMP/o.xml" )"
    local want=" rule=\"$rule\" key=\"$key\""
    [ -n "$base" ] && want="$want[^>]* base=\"$base\""
    if printf '%s' "$b" | grep -q "$want[^>]* n=\"$n\"[ >]"; then ok "($arm) $fx: $task -> rule=$rule key=$key${base:+ base=$base} n=$n"
    else no "($arm) $fx: $task -> want rule=$rule key=$key${base:+ base=$base} n=$n, got: $( printf '%s' "$b" | head -c 320 )"; fi
}

# ── (m1) FIRES ────────────────────────────────────────────────────────────────────────────────────────────────────────────────
fam m1 w "add a new widget" macro REGISTER_WIDGET_FACTORY WidgetBase 3

# ── (m2) BREADTH: a second shape, a macro named for the head word, another base ───────────────────────────────────────────────
fam m2 s "add a new shape" macro ADD_SHAPE ShapeBase 3

# ── (m3) OTHER KIND, and (m3b) its positive twin ──────────────────────────────────────────────────────────────────────────────
fam m3 p "add a new driver" base DriverBase "" 3
if run p "--for=add a new driver" >"$TMP/p1.xml" && ! block "$TMP/p1.xml" | grep -q 'rule="macro"'; then
    ok "(m3) p: INIT_PASS registers passes, so it is no candidate for a driver"
else no "(m3) p: a macro named for another kind was picked on the driver task: $( block "$TMP/p1.xml" | head -c 320 )"; fi
fam m3b p "add a new pass" macro INIT_PASS PassBase 3

# ── (m4) FILES FLOOR ──────────────────────────────────────────────────────────────────────────────────────────────────────────
fam m4 t2 "add a new widget" base WidgetBase "" 3
if run t2 "--for=add a new widget" >"$TMP/t2.xml" && ! block "$TMP/t2.xml" | grep -q 'rule="macro"'; then
    ok "(m4) t2: two files is a local idiom, not a registration (the twin m1 has three and fires)"
else no "(m4) t2: a two-file macro was picked: $( block "$TMP/t2.xml" | head -c 320 )"; fi

# ── (m5) BASE FLOOR ───────────────────────────────────────────────────────────────────────────────────────────────────────────
fam m5 nb "add a new widget" base WidgetBase "" 3
if run nb "--for=add a new widget" >"$TMP/nb.xml" && ! block "$TMP/nb.xml" | grep -q 'rule="macro"'; then
    ok "(m5) nb: three registered classes sharing no base are no family (the twin m1 shares one and fires)"
else no "(m5) nb: a macro family resolved with no shared base: $( block "$TMP/nb.xml" | head -c 320 )"; fi

# ── (m6) LEGEND, both dialects, and the present-only negative half ────────────────────────────────────────────────────────────
run w "--for=add a new widget" >"$TMP/wc.xml"
run w "--for=add a new widget" --legend=full >"$TMP/wf.xml"
for d in wc wf; do
    if grep -q 'rule="macro"' "$TMP/$d.xml" && grep -q 'base=' "$TMP/$d.xml" && grep -q 'base_p=' "$TMP/$d.xml" \
       && python3 - "$TMP/$d.xml" <<'PY'
import re, sys
s = open( sys.argv[1], encoding = "utf8" ).read()
legend = " ".join( re.findall( r'<!--(.*?)-->', s, re.S ) )
for a in ( "rule", "key", "key_p", "base", "base_p", "matched", "scope", "n" ):
    if not re.search( r'(?<![\w])' + a + r'=', legend ):
        sys.exit( "attribute %s= is not defined in the legend" % a )
if 'rule="macro"' not in legend:
    sys.exit( 'the legend does not define rule="macro"' )
PY
    then ok "(m6) $d: the macro answer's legend defines rule=\"macro\", base= and base_p="
    else no "(m6) $d: the macro answer's legend does not define its own attributes"; fi
done
# not a bare prohibition: the same answer must still carry its OWN rule's legend, so the file is a real answer and the two
# absences below are evidence rather than an empty file passing
if grep -q 'implementors of' "$TMP/p1.xml" && grep -q 'rule="base"' "$TMP/p1.xml" \
   && ! grep -q 'base_p=' "$TMP/p1.xml" && ! grep -q 'ALL-CAPS macro' "$TMP/p1.xml"; then
    ok "(m6) the macro clause is present-only: a non-macro answer keeps its own legend and carries none of the macro clause"
else no "(m6) a non-macro answer lost its own legend, or carries the macro clause or base_p="; fi

# ── (m7) KEY_P is the typical member's own registration line ───────────────────────────────────────────────────────────────────
if python3 - "$TMP/wc.xml" <<'PY'
import re, sys
s = open( sys.argv[1], encoding = "utf8" ).read()
fam = re.search( r'<exemplar_family [^>]*key_p="([^"]+)"[^>]*>', s )
mem = re.search( r'<m n="[^"]*" p="([^"]+)"', s )
if not fam or not mem:
    sys.exit( "no key_p= or no <m> row" )
kf, kl = fam.group( 1 ).rsplit( ":", 1 )
mf, ml = mem.group( 1 ).rsplit( ":", 1 )
if kf != mf:
    sys.exit( "key_p=%s is not in the typical member's file %s" % ( fam.group( 1 ), mem.group( 1 ) ) )
if int( kl ) <= int( ml ):
    sys.exit( "key_p= line %s is not below the member's own line %s" % ( kl, ml ) )
PY
then ok "(m7) w: key_p= is the typical member's own registration line"
else no "(m7) w: key_p= is not the typical member's registration line"; fi

# ── (m8) the pass is C and C++ only ───────────────────────────────────────────────────────────────────────────────────────────
fam m8 py "add a new handler" base Handler "" 3
if run py "--for=add a new handler" >"$TMP/py.xml" && ! grep -q 'rule="macro"' "$TMP/py.xml" && ! grep -q 'base_p=' "$TMP/py.xml"; then
    ok "(m8) py: no macro family and no macro legend outside C and C++ (the twin m1 fires on the C++ tree)"
else no "(m8) py: a Python answer carried the macro rule"; fi

# ── (m10) the index-derived sites still see every shape named above ───────────────────────────────────────────────────────────
fam m10 ix "add a new widget" macro REGISTER_WIDGET_FACTORY WidgetBase 4
if run ix "--for=add a new widget" >"$TMP/ix.xml"; then
    mem="$( grep -o '<m n="[^"]*"' "$TMP/ix.xml" | sed 's/.*n="//;s/"//' | sort | tr '\n' ' ' )"
    if [ "$mem" = "AlphaWidgetFactory DeltaWidgetFactory EpsWidgetFactory GammaWidgetFactory " ]; then
        ok "(m10) ix: a macro-valued and a comma-bearing-template sibling argument, and a registration-only .cc, all keep their member"
    else no "(m10) ix: members are [$mem], want Alpha Delta Eps Gamma"; fi
    if printf '%s' "$mem" | grep -q 'BetaWidgetFactory'; then
        no "(m10) ix: a class registered through a #defined ALIAS was counted a member of the macro it expands to"
    else ok "(m10) ix: the aliased registration belongs to the alias, and the macro inside the #define body is no site"; fi
else no "(m10) ix: ripwire failed"; fi

# ── (m11) an ambiguous first argument is dropped, not guessed, and its unambiguous siblings are not ───────────────────────────
fam m11 amb "add a new widget" macro REGISTER_WIDGET_FACTORY WidgetBase 3
if run amb "--for=add a new widget" >"$TMP/amb.xml"; then
    mem="$( grep -o '<m n="[^"]*"' "$TMP/amb.xml" | sed 's/.*n="//;s/"//' | sort | tr '\n' ' ' )"
    if [ "$mem" = "AlphaWidgetFactory BetaWidgetFactory GammaWidgetFactory " ]; then
        ok "(m11) amb: the three unambiguous members are in, and the two-definition name is dropped rather than guessed"
    else no "(m11) amb: members are [$mem], want Alpha Beta Gamma and no Dup"; fi
else no "(m11) amb: ripwire failed"; fi

# ── (m12) the pass does not run on Rust, however the macro is written ─────────────────────────────────────────────────────────
fam m12 rs "add a new widget" base WidgetBase "" 3
if run rs "--for=add a new widget" >"$TMP/rs.xml" && ! grep -q 'rule="macro"' "$TMP/rs.xml" && ! grep -q 'base_p=' "$TMP/rs.xml"; then
    ok "(m12) rs: an ALL-CAPS column-0 macro call in every Rust file yields no macro family (the twin m1 fires on C++)"
else no "(m12) rs: a Rust answer carried the macro rule"; fi

# ── (m9) deterministic and well formed ────────────────────────────────────────────────────────────────────────────────────────
run w "--for=add a new widget" >"$TMP/d1.xml"; run w "--for=add a new widget" >"$TMP/d2.xml"
# two EMPTY files also compare equal, so the run must have produced a macro answer before the comparison means anything
if grep -q 'rule="macro"' "$TMP/d1.xml" && cmp -s "$TMP/d1.xml" "$TMP/d2.xml"; then ok "(m9) w: the macro answer is byte-identical twice"
else no "(m9) w: the macro answer is missing or not deterministic"; fi
# python3 is a hard requirement of this gate, so the well-formedness arm never degrades into a PASS that checked nothing
if python3 - "$TMP/wc.xml" <<'PYX'
import re, sys, xml.etree.ElementTree as ET
s = open( sys.argv[1], encoding = "utf8" ).read()
ET.fromstring( s )
for body in re.findall( r'<!--(.*?)-->', s, re.S ):
    if "--" in body:
        sys.exit( "a double hyphen inside a legend comment is not well formed" )
PYX
then ok "(m9) w: the macro answer parses as XML and no legend comment holds a double hyphen"
else no "(m9) w: the macro answer is not well-formed XML"; fi

[ "$fail" = 0 ] && echo "formacrofamilycheck: PASS" || echo "formacrofamilycheck: FAIL"
[ "$fail" = 0 ]
