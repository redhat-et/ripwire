#!/usr/bin/env bash
# chacheck.sh — gate for B2.1 CHA-lite (class-hierarchy devirtualization) + B2.2 arity filtering, the two
# SOUND call-graph precision prunes applied to a still-ambiguous receiver-typed / argument-counted call
# BEFORE the locality tie-break (graph.h::buildGraph). Both only ever DROP a candidate the true target is
# provably not among, and both DEGRADE (leave the tier untouched) rather than empty it.
#
# The chafix corpus:
#   cha.cpp   — Animal (bodied speak), Dog+Cat implementors (neither overrides speak), Robot (UNRELATED,
#               its own speak). g() calls `Dog d; d.speak()` → CHA-lite narrows to the Dog cone {Dog,Animal},
#               dropping Robot::speak → resolves to Animal::speak ALONE. h() calls the same through an
#               untyped `auto` local (no var→type binding) → receiver type unknown → CHA can't fire → stays ambiguous.
#   arity.cpp — emit(int) / emit(int,int,int) / emit(const char*,...). caller() does emit(1,2,3): B2.2 drops
#               the arity-1 overload (fixed arity 1 != 3), keeps the arity-3 overload, and KEEPS the variadic
#               overload (variadic is never a fixed arity → never provably wrong).
#
# Usage:  RIPWIRE_BIN=build/ripwire bash test/chacheck.sh   (or asan/ripwire)
# Exits non-zero on any failure; prints PASS/FAIL per check, ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
FIX="$ROOT/test/chafix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" chacheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no test/chafix dir — fixture missing"; exit 2; }
cd "$ROOT"

echo "chacheck: BIN=$BIN  CORPUS=test/chafix"

# derive the def line numbers from the sources so the gate survives fixture edits.
ROBOT_LINE="$(  grep -n 'void speak() { power'   "$FIX/cha.cpp"   | cut -d: -f1 )"   # Robot::speak (unrelated)
ANIMAL_LINE="$( grep -n 'void Animal::speak()'   "$FIX/cha.cpp"   | cut -d: -f1 )"   # Animal::speak (inherited def)
EMIT1_LINE="$(  grep -n 'void emit( int a ) {'   "$FIX/arity.cpp" | cut -d: -f1 )"   # emit(int) — arity 1
EMIT3_LINE="$(  grep -n 'void emit( int a, int b, int c )' "$FIX/arity.cpp" | cut -d: -f1 )"   # arity 3
EMITV_LINE="$(  grep -n 'void emit( const char\* fmt'      "$FIX/arity.cpp" | cut -d: -f1 )"   # variadic

# distinct speak/emit target lines a caller resolves to (via --callees). R-E (2026-08-17 harvest:
# root-relative paths for ALL verbs) — p= is now relative to $FIX itself, so "chafix/" (or "cha/") never
# appears in the path at all; match the bare "<name>.cpp:<line>" shape directly.
targets(){ "$BIN" "$FIX" --callees="$1" --no-cache 2>/dev/null | tr '>' '\n' | grep -oE '[a-z]+\.cpp:[0-9]+' | grep -oE '[0-9]+$' | sort -un; }

# ── 1) CHA positive: g() resolves d.speak() to EXACTLY the Animal (inherited) def — Robot::speak excluded. ──
gT="$( targets g )"
gN="$( printf '%s\n' "$gT" | grep -c . )"
if [ "$gN" = "1" ] && printf '%s\n' "$gT" | grep -qx "$ANIMAL_LINE" && ! printf '%s\n' "$gT" | grep -qx "$ROBOT_LINE"; then
    ok "CHA-lite positive: g() → Animal::speak ONLY (Robot::speak excluded, $gN target)"
else
    no "CHA-lite positive: g() targets = [$(echo $gT)] (want ONLY line $ANIMAL_LINE=Animal; NOT $ROBOT_LINE=Robot)"
fi

# ── 2) CHA control: h() (receiver is an untyped local → unknown type) stays AMBIGUOUS — BOTH speak defs survive. ──
hT="$( targets h )"
hN="$( printf '%s\n' "$hT" | grep -c . )"
if [ "$hN" = "2" ] && printf '%s\n' "$hT" | grep -qx "$ANIMAL_LINE" && printf '%s\n' "$hT" | grep -qx "$ROBOT_LINE"; then
    ok "CHA-lite control: h() stays AMBIGUOUS (both Animal::speak + Robot::speak — unknown receiver keeps current behavior)"
else
    no "CHA-lite control: h() targets = [$(echo $hT)] (want BOTH $ANIMAL_LINE + $ROBOT_LINE — CHA must NOT fire on an untyped receiver)"
fi

# ── 3) amb honesty: g is resolved (no amb marker), h stays flagged (amb=). ──
if "$BIN" "$FIX" --no-cache --top-k=100000 2>/dev/null | grep -oE 'n="g"[^>]*' | grep -q 'amb='; then
    no "g() still carries amb= (CHA-lite did not resolve it)"; else ok "g() carries NO amb= (resolved by CHA-lite)"; fi
if "$BIN" "$FIX" --no-cache --top-k=100000 2>/dev/null | grep -oE 'n="h"[^>]*' | grep -q 'amb='; then
    ok "h() carries amb= (honest ambiguity preserved on the unknown-receiver control)"
else no "h() lost its amb= (the control should stay ambiguous)"; fi

# ── 4) arity: caller() emit(1,2,3) EXCLUDES the arity-1 overload, KEEPS arity-3 AND the variadic overload. ──
cT="$( targets caller )"
cN="$( printf '%s\n' "$cT" | grep -c . )"
if printf '%s\n' "$cT" | grep -qx "$EMIT1_LINE"; then
    no "arity: caller() still resolves to emit(int) at line $EMIT1_LINE (arity-1 NOT excluded on a 3-arg call)"
else
    ok "arity: emit(int) (arity 1) EXCLUDED from the 3-arg call site"
fi
if printf '%s\n' "$cT" | grep -qx "$EMIT3_LINE"; then ok "arity: emit(int,int,int) (arity 3) KEPT (matches the 3-arg call)"; \
    else no "arity: emit(int,int,int) at line $EMIT3_LINE was dropped (a true target removed — FALSE NEGATIVE)"; fi
if printf '%s\n' "$cT" | grep -qx "$EMITV_LINE"; then ok "arity: emit(const char*,...) (variadic) KEPT (variadic is never provably-wrong)"; \
    else no "arity: variadic emit at line $EMITV_LINE was dropped (variadic MUST NOT be arity-filtered — FALSE NEGATIVE)"; fi

# ── 5) determinism — the two prunes must be byte-stable run-to-run. ──
"$BIN" "$FIX" --no-cache >"$TMP/m1" 2>/dev/null
"$BIN" "$FIX" --no-cache >"$TMP/m2" 2>/dev/null
diff -q "$TMP/m1" "$TMP/m2" >/dev/null && ok "deterministic (chafix map byte-identical across two runs)" \
    || { no "non-deterministic chafix map"; diff "$TMP/m1" "$TMP/m2" | head -6; }

# ── 6) cache transparency — the arityExact / argCount facts survive the incremental cache: warm == cold. ──
rm -f "$TMP/cc"
"$BIN" "$FIX" --cache="$TMP/cc" >/dev/null 2>&1
"$BIN" "$FIX" --cache="$TMP/cc" >"$TMP/warm" 2>/dev/null
"$BIN" "$FIX" --no-cache        >"$TMP/cold" 2>/dev/null
diff -q "$TMP/warm" "$TMP/cold" >/dev/null && ok "cache-transparent (arity/CHA facts round-trip: warm == cold)" \
    || { no "cache changes output (warm != cold)"; diff "$TMP/cold" "$TMP/warm" | head -6; }

# ── 6) #446: C++ base-clause types read as @reference.base captures (the capture IS the language gate).
# The fixture covers direct, qualified, template (CRTP family) and multiple-inheritance bases;
# a nameless struct with a base stays edgeless (the capture only matches a named class/struct),
# and a specialization's base is walked once (captureSpecializationHeader's own path).
FIX446="$ROOT/test/chafix446"
"$BIN" "$FIX446" --no-cache --lego=TBase 2>/dev/null >"$TMP/lego_tbase"
# edge-specific: each impl names TBase (the global one) among its bases
for impl in Tmpl QualTmpl Multi2 DepT In; do
    if grep -q "n=\"$impl\"" "$TMP/lego_tbase"; then ok "C++ base capture: $impl -> TBase"; \
    else no "C++ base capture: $impl lost its TBase edge"; fi
done
# Crtpd implements Crtp, not TBase — check against the right base
"$BIN" "$FIX446" --no-cache --lego=Crtp 2>/dev/null >"$TMP/lego_crtp"
if grep -q "n=\"Crtpd\"" "$TMP/lego_crtp"; then ok "C++ base capture: Crtpd -> Crtp (CRTP)"; \
    else no "C++ base capture: Crtpd lost its Crtp edge"; fi
# Base's direct implementors are exactly Dog, Cat and Multi2 (Multi arrives transitively via Dog).
# anon_var's nameless struct also derives from Base: an edge from it would add a direct row here.
"$BIN" "$FIX446" --no-cache --lego=Base 2>/dev/null >"$TMP/lego_base"
DIRECT446=$( grep -o '<impl n="[^"]*" p="[^"]*"/>' "$TMP/lego_base" | sed 's/^<impl n="\([^"]*\)".*/\1/' | sort | tr '\n' ' ' )
[ "$DIRECT446" = "Cat Dog Multi2 " ] && ok "C++ base capture: Base's direct implementors are exactly Cat Dog Multi2" \
    || no "C++ base capture: Base's direct implementors are [$DIRECT446], want [Cat Dog Multi2 ]"
# nameless struct (line 21): no extends site at all, and no anon_var row
"$BIN" "$FIX446" --no-cache --uses=Base 2>/dev/null >"$TMP/uses_base"
ANON446=$( grep -o 'role="extends" p="cppbase446.cpp:21"' "$TMP/uses_base" | wc -l | tr -d ' ' )
if [ "$ANON446" = 0 ] && ! grep -q 'anon_var' "$TMP/lego_base"; then ok "C++ base capture: nameless struct has no edge"; \
    else no "C++ base capture: nameless struct wrongly edged (extends sites at :21 = $ANON446)"; fi
# specialization (line 23): exactly one extends site — captureSpecializationHeader's own walk, not doubled by the capture
SPEC446=$( grep -o 'role="extends" p="cppbase446.cpp:23"' "$TMP/uses_base" | wc -l | tr -d ' ' )
[ "$SPEC446" = 1 ] && ok "C++ base capture: specialization's base read exactly once" \
    || no "C++ base capture: specialization produced $SPEC446 extends sites (want exactly 1)"
# determinism
"$BIN" "$FIX446" --no-cache >"$TMP/base446_map" 2>/dev/null
"$BIN" "$FIX446" --no-cache >"$TMP/base446_map2" 2>/dev/null
[ -s "$TMP/base446_map" ] && diff -q "$TMP/base446_map" "$TMP/base446_map2" >/dev/null && ok "C++ base capture: deterministic fixture map" \
    || no "C++ base capture: empty or non-deterministic fixture map"

# ── 7) #446 round 2: Java base clauses read as @reference.base captures (LangFacts::basesAsCaptures turns the
# captureBases walk off for Java, so the query must cover every shape the walk took: a simple, generic, qualified
# and qualified-generic base under `superclass` and `super_interfaces`, a nested class's base, and an enum's
# `implements`). An anonymous class (`new JIface() { … }`) is no class_declaration and must not match. The rows
# below are the ones main's walk gives on the same fixture (test/chafix446/java, names prefixed J so the C++
# section's Base/TBase sets above stay untouched).
FIXJ="$ROOT/test/chafix446/java"
jrun(){ "$BIN" "$FIXJ" --no-cache "$1" 2>/dev/null >"$2" || no "Java base capture: ripwire $1 exited non-zero"; }
directOf(){ grep -o '<impl n="[^"]*" p="[^"]*"/>' "$1" | sed 's/^<impl n="\([^"]*\)".*/\1/' | sort | tr '\n' ' '; }
jrun --lego=JBase "$TMP/jlego_base"
D=$( directOf "$TMP/jlego_base" )
[ "$D" = "JGeneric JQualGen JSimple " ] && ok "Java base capture: JBase's direct implementors are simple, generic and qualified-generic (jb.JBase<String>)" \
    || no "Java base capture: JBase's direct implementors are [$D], want [JGeneric JQualGen JSimple ]"
grep -q '<impl n="JQual" [^>]*via="JGeneric"' "$TMP/jlego_base" && ok "Java base capture: qualified base JShapes.JGeneric reaches JBase transitively" \
    || no "Java base capture: JQual (extends JShapes.JGeneric) lost its edge"
jrun --lego=JIface "$TMP/jlego_iface"
D=$( directOf "$TMP/jlego_iface" )
[ "$D" = "JColor JSimple " ] && ok "Java base capture: JIface's direct implementors are JColor (enum implements) and JSimple, no anonymous class" \
    || no "Java base capture: JIface's direct implementors are [$D], want [JColor JSimple ]"
jrun --lego=Entry "$TMP/jlego_entry"
D=$( directOf "$TMP/jlego_entry" )
[ "$D" = "JColor JEntry " ] && ok "Java base capture: qualified generic JMap.Entry<K, V> edges JEntry and the enum JColor" \
    || no "Java base capture: Entry's direct implementors are [$D], want [JColor JEntry ]"
# a nested class's bases (JHolder.JOuterNode extends JShapes.JOuterNode; JKid extends JOuterNode): one extends site each
jrun --uses=JOuterNode "$TMP/juses_node"
D=$( grep -o 'role="extends" p="jb/JShapes.java:[0-9]*"' "$TMP/juses_node" | sed 's/.*://; s/"//' | tr '\n' ' ' )
[ "$D" = "10 11 " ] && ok "Java base capture: nested classes' bases are read once each (lines 10 11)" \
    || no "Java base capture: JOuterNode extends sites at lines [$D], want [10 11 ]"
# every JBase site exactly once (the walk is off for Java, so the capture is the only reader), none from the anonymous class
jrun --uses=JBase "$TMP/juses_base"
jrun --uses=JIface "$TMP/juses_iface"
NB=$( grep -o 'role="extends"' "$TMP/juses_base" | wc -l | tr -d ' ' ); NA=$( grep -o 'role="extends" p="jb/JShapes.java:13"' "$TMP/juses_iface" | wc -l | tr -d ' ' )
[ "$NB" = 3 ] && [ "$NA" = 0 ] && ok "Java base capture: 3 JBase extends sites, none at the anonymous class (:13)" \
    || no "Java base capture: $NB JBase extends sites (want 3), $NA at the anonymous class :13 (want 0)"

# ── 8) #688 review (CodeRabbit 4614203119): a TYPE-ANNOTATED superclass. `extends @JMark JABase` wraps the type in
# annotated_type; main's walk reached it one level down, so --lego=JABase listed JAKid and JAGen. Red on 7253fb78e
# (only JAPlain: the capture took direct type children of `superclass` only). An annotated `implements @JMark JAIface`
# was never read by the walk either (main lists no implementor), so it stays absent: a faithful port.
FIXJA="$ROOT/test/chafix446/java-anno"
"$BIN" "$FIXJA" --no-cache --lego=JABase 2>/dev/null >"$TMP/jalego_base" || no "Java annotated base: ripwire --lego=JABase exited non-zero"
D=$( directOf "$TMP/jalego_base" )
[ "$D" = "JAGen JAKid JAPlain " ] && ok "Java annotated base: JABase's direct implementors include the annotated JAKid and JAGen<String> beside JAPlain" \
    || no "Java annotated base: JABase's direct implementors are [$D], want [JAGen JAKid JAPlain ]"
"$BIN" "$FIXJA" --no-cache --uses=JABase 2>/dev/null >"$TMP/jauses_base" || no "Java annotated base: ripwire --uses=JABase exited non-zero"
NB=$( grep -o 'role="extends"' "$TMP/jauses_base" | wc -l | tr -d ' ' )
[ "$NB" = 3 ] && ok "Java annotated base: 3 JABase extends sites, one per class (the annotated pattern does not double the plain one)" \
    || no "Java annotated base: $NB JABase extends sites, want 3"

# ── 9) #446 round 3 (#1054): Python class bases read as @reference.base captures (LangFacts::basesAsCaptures turns
# the captureBases walk off for Python). A port with no intended output change: every row below is what main's walk
# gives on test/chafix446/python. A bare, a dotted (pkg.mod.PDeep) and a subscripted base (Generic[T]) are bases; a
# keyword argument (metaclass=PMeta), a call (namedtuple(...)) and a splat (*bases) name nothing. A nested class, a
# class inside a function and a comment between two bases keep their edges; PBase is imported from another file.
FIXP="$ROOT/test/chafix446/python"
prun(){ "$BIN" "$FIXP" --no-cache "$1" 2>/dev/null >"$2" || no "Python base capture: ripwire $1 exited non-zero"; }
extendsAt(){ grep -o "role=\"extends\" p=\"$2:[0-9]*\"" "$1" | sed 's/.*://; s/"//' | tr '\n' ' '; }
prun --lego=PBase "$TMP/plego_base"
D=$( directOf "$TMP/plego_base" )
[ "$D" = "PA PC PD PG PLocal PNested " ] && ok "Python base capture: PBase's direct implementors are bare, subscript-beside, keyword-beside, commented, nested and function-local" \
    || no "Python base capture: PBase's direct implementors are [$D], want [PA PC PD PG PLocal PNested ]"
prun --lego=PDeep "$TMP/plego_deep"
D=$( directOf "$TMP/plego_deep" )
[ "$D" = "PB PG " ] && ok "Python base capture: dotted base pkg.mod.PDeep edges PB and PG" \
    || no "Python base capture: PDeep's direct implementors are [$D], want [PB PG ]"
prun --lego=PMeta "$TMP/plego_meta"
D=$( directOf "$TMP/plego_meta" )
[ -z "$D" ] && ok "Python base capture: metaclass=PMeta is no base" \
    || no "Python base capture: PMeta has implementors [$D], want none"
prun --uses=PBase "$TMP/puses_base"
D=$( extendsAt "$TMP/puses_base" pshapes.py )
[ "$D" = "11 19 23 36 43 48 " ] && ok "Python base capture: one PBase extends site per class (lines 11 19 23 36 43 48)" \
    || no "Python base capture: PBase extends sites at lines [$D], want [11 19 23 36 43 48 ]"
prun --uses=Generic "$TMP/puses_generic"
prun --uses=T "$TMP/puses_t"
D="$( extendsAt "$TMP/puses_generic" pshapes.py )|$( extendsAt "$TMP/puses_t" pshapes.py )"
[ "$D" = "19 |" ] && ok "Python base capture: Generic[T] names Generic (line 19), never the type argument T" \
    || no "Python base capture: Generic|T extends sites are [$D], want [19 |]"
N=0
for n in namedtuple collections bases PMeta; do
    prun --uses=$n "$TMP/puses_$n"
    N=$(( N + $( grep -c 'role="extends"' "$TMP/puses_$n" || true ) ))
done
[ "$N" = 0 ] && ok "Python base capture: a call, its receiver, a splat and a keyword value are no extends sites" \
    || no "Python base capture: $N extends sites from namedtuple/collections/bases/PMeta, want 0"

# ── 10) #489 (slice 4d): Rust `impl Trait for Type` on the shared base-relations path. These arms were written against
# main before the fold and pass there; the fold must keep every row (test/chafix489, names read by hand off
# src/lib.rs, src/other.rs and src/decoy.rs). Positive: plain, two impls of one trait, a generic `impl<T> Plain for
# Wrapper<T>`, a nested `mod`, a function-local impl, a trait with a default method, a trait defined in another file
# (bare through `use`, and qualified `other::Cross`). Pinned as they are today (not claims of correctness): `impl<T> Plain
# for Vec<T>` (an extends site, no in-tree implementor), `impl<T: Bound> Blanket for T` (an extends site, no
# implementor), `impl Plain for dyn Other` (an extends site of Plain, no implementor of either trait). Near misses that
# must stay edgeless: the inherent `impl Lone` and the `make_plain!`-generated impl for Delta. The impl inside the item-position
# `m! { … }` (line 146) is read AS ITEMS (RS-MACRO-ITEMS, src/ingest_rustmacroargs.h: a fragment that parses as items keeps its
# relation rows, as the same items written outside a macro do), so Gamma IS an implementor with an extends site at :146; the
# fixture's `macro_rules! m { ($($t:tt)*) => { $($t)* } }` emits its tokens verbatim, so that is what Rust compiles too.
FIX489="$ROOT/test/chafix489"
r489(){ "$BIN" "$FIX489" --no-cache "$1" 2>/dev/null >"$2" || no "Rust impl capture: ripwire $1 exited non-zero"; }
r489 --lego=Plain "$TMP/rlego_plain"
D=$( directOf "$TMP/rlego_plain" )
[ "$D" = "Alpha Beta Gamma Inner Local Wrapper " ] && ok "Rust impl capture: Plain's implementors are Alpha Beta (two impls), Gamma (m! items), Wrapper (generic), Inner (nested mod), Local (fn body); no Delta (generated) and no Lone (inherent)" \
    || no "Rust impl capture: Plain's implementors are [$D], want [Alpha Beta Gamma Inner Local Wrapper ]"
r489 --lego=Greeter "$TMP/rlego_greeter"
D=$( directOf "$TMP/rlego_greeter" )
[ "$D" = "Alpha Beta " ] && ok "Rust impl capture: Greeter (a default method) is implemented by Alpha and Beta" \
    || no "Rust impl capture: Greeter's implementors are [$D], want [Alpha Beta ]"
r489 --lego=Cross "$TMP/rlego_cross"
D=$( directOf "$TMP/rlego_cross" )
[ "$D" = "Alpha Beta Decoyed Remote " ] && ok "Rust impl capture: Cross (other.rs, plus decoy.rs's namesake) lists Alpha (other::Cross), Beta (use), Remote and Decoyed" \
    || no "Rust impl capture: Cross's implementors are [$D], want [Alpha Beta Decoyed Remote ]"
# every extends site of Plain, exactly: the six top-level impls, the nested one and the local one. Vec<T> (:52), &RefType
# (:58) and dyn Other (:64) keep their site; Lone (:97), make_plain! (:130/:138) and m! (:146) have none.
r489 --uses=Plain "$TMP/ruses_plain"
D=$( grep -o 'role="extends" p="src/lib.rs:[0-9]*"' "$TMP/ruses_plain" | sed 's/.*://; s/"//' | tr '\n' ' ' )
[ "$D" = "34 40 46 52 58 64 111 120 146 " ] && ok "Rust impl capture: Plain's extends sites are exactly lines 34 40 46 52 58 64 111 120 146 (146: m! items; none for inherent or generated impls)" \
    || no "Rust impl capture: Plain's extends sites are [$D], want [34 40 46 52 58 64 111 120 146 ]"
# KNOWN GAP (#1048): `impl Plain for &RefType` keeps its extends site (:58) above, but
# the implementor is recorded as the text `&RefType`, which names no type, so RefType is not listed. Fixing it changes
# implementor lists, which slice 4d may not do. When this arm fails the gap has moved: flip it, never delete it.
grep -q '<impl n="RefType"' "$TMP/rlego_plain" && no "KNOWN GAP moved: impl Plain for &RefType now lists RefType — flip this arm" \
    || ok "KNOWN GAP (pinned): impl Plain for &RefType lists no RefType implementor"
# pinned as-is: the blanket impl and the dyn impl each keep one extends site and list no implementor
r489 --lego=Blanket "$TMP/rlego_blanket"; r489 --uses=Blanket "$TMP/ruses_blanket"; r489 --lego=Other "$TMP/rlego_other"
if grep -q 'implementors="0"' "$TMP/rlego_blanket" && [ "$( grep -o 'role="extends" p="src/lib.rs:70"' "$TMP/ruses_blanket" | wc -l | tr -d ' ' )" = 1 ] \
    && grep -q '<iface n="Other" [^>]*implementors="0"' "$TMP/rlego_other"; then
    ok "Rust impl capture (as-is): impl<T: Bound> Blanket for T has one extends site (:70) and no implementor; impl Plain for dyn Other makes no implementor of Other"
else
    no "Rust impl capture (as-is): the blanket / dyn impls moved (Blanket lego, Blanket uses :70, Other lego)"
fi
# the impl inside m! { … }: its fragment is read as items (the call g() in it binds, and its impl is Gamma's)
r489 --callers=g "$TMP/rcallers_g"
if grep -q 'sites_at="146"' "$TMP/rcallers_g" && grep -q '<impl n="Gamma"' "$TMP/rlego_plain"; then
    ok "Rust impl capture: m! { impl Plain for Gamma { … g() … } } — the fragment's call is read, and its impl makes Gamma an implementor"
else
    no "Rust impl capture: m! fragment — call g() at :146 not read, or Gamma is no implementor"
fi
# --callers of a trait-impl method: the &dyn Greeter call in run_greet is a declined iface site of Beta::tag; the inherent
# namesake Lone::tag is no candidate, so it has none.
r489 --callers=src/lib.rs::Beta::tag "$TMP/rcallers_btag"; r489 --callers=src/lib.rs::Lone::tag "$TMP/rcallers_ltag"
if grep -q '<dc in="run_greet" p="src/lib.rs:155" cands="2" via="declined" gate="iface"/>' "$TMP/rcallers_btag" \
    && grep -q '<callers ' "$TMP/rcallers_ltag" && ! grep -q '<dc ' "$TMP/rcallers_ltag"; then
    ok "Rust impl capture: --callers=Beta::tag names run_greet's declined iface site (cands=2); inherent Lone::tag has none"
else
    no "Rust impl capture: --callers rows moved (Beta::tag: $( grep -o '<dc [^>]*>' "$TMP/rcallers_btag" | head -2 ); Lone::tag dc rows: $( grep -c '<dc ' "$TMP/rcallers_ltag" ))"
fi
# A zero-width MISSING `type:` emits nothing. tree-sitter-rust reads `impl<T> ! for  for {}` as an impl_item whose trait is
# the text `for` and whose type is a MISSING type_identifier (zero bytes); the old visitor's span check and the capture
# reader's both refuse it, so `for` gets no extends site. The control line beside it proves the corpus is read.
MISS489="$TMP/rmissing/src"; mkdir -p "$MISS489"
printf 'pub struct Zed;\nimpl Nope for Zed {}\nimpl<T> ! for  for {}\n' >"$MISS489/lib.rs"
"$BIN" "$TMP/rmissing" --no-cache --uses=Nope 2>/dev/null >"$TMP/rmiss_nope"
"$BIN" "$TMP/rmissing" --no-cache --uses=for 2>/dev/null >"$TMP/rmiss_for"
if grep -q 'role="extends" p="src/lib.rs:2"' "$TMP/rmiss_nope" && grep -q '<uses ' "$TMP/rmiss_for" && ! grep -q 'role="extends"' "$TMP/rmiss_for"; then
    ok "Rust impl capture: a zero-width MISSING type emits no inherit reference (control: impl Nope for Zed is read)"
else
    no "Rust impl capture: MISSING-type impl — control read=$( grep -c 'role="extends"' "$TMP/rmiss_nope" ), extends rows for 'for'=$( grep -o 'role="extends"' "$TMP/rmiss_for" | wc -l | tr -d ' ' )"
fi

# ── 11) #446 round 4 (#1055): TypeScript and JavaScript class bases read as @reference.base captures. Every row but the
# last is what main's walk gives on test/chafix446/{ts,js}: `extends` an identifier or ns.Base, `implements` a plain,
# generic or qualified type, a comment between two `implements` types, an abstract class, a `.d.ts` class and a .tsx
# class. A call base (Mixin(Base)) and an anonymous class expression name nothing. KNOWN GAP, kept: an interface's
# `extends` (TsIface extends TsI, TsJ<string>) is read by neither the walk nor the capture; a separate claim flips it.
FIXT="$ROOT/test/chafix446/ts"; FIXE="$ROOT/test/chafix446/js"
trun(){ "$BIN" "$1" --no-cache "$2" 2>/dev/null >"$3" || no "TS/JS base capture: ripwire $2 exited non-zero"; }
trun "$FIXT" --lego=TsBase "$TMP/tlego_base"
D=$( directOf "$TMP/tlego_base" )
[ "$D" = "TsA TsAbs TsB TsC TsDecl TsxComp " ] && ok "TS base capture: TsBase's direct implementors are plain, ns., generic-extends, abstract, .d.ts and .tsx classes" \
    || no "TS base capture: TsBase's direct implementors are [$D], want [TsA TsAbs TsB TsC TsDecl TsxComp ]"
trun "$FIXT" --lego=TsI "$TMP/tlego_i"; trun "$FIXT" --lego=TsJ "$TMP/tlego_j"
D="$( directOf "$TMP/tlego_i" )|$( directOf "$TMP/tlego_j" )"
[ "$D" = "TsAbs TsC TsD TsG |TsC TsG " ] && ok "TS base capture: implements reads plain, generic and ns.-qualified types, also past a comment" \
    || no "TS base capture: TsI|TsJ direct implementors are [$D], want [TsAbs TsC TsD TsG |TsC TsG ]"
trun "$FIXT" --uses=TsBase "$TMP/tuses_base"
NB=$( grep -o 'role="extends"' "$TMP/tuses_base" | wc -l | tr -d ' ' ); NK=$( grep -c 'role="extends" p="shapes.ts:1[68]"' "$TMP/tuses_base" || true )
[ "$NB" = 6 ] && [ "$NK" = 0 ] && ok "TS base capture: 6 TsBase extends sites, none from Mixin(TsBase) (:16) or the anonymous class (:18)" \
    || no "TS base capture: $NB TsBase extends sites (want 6), $NK at :16/:18 (want 0)"
trun "$FIXT" --uses=TsI "$TMP/tuses_i"
NG=$( grep -c 'role="extends" p="shapes.ts:22"' "$TMP/tuses_i" || true )
[ "$NG" = 0 ] && ok "TS base capture: KNOWN GAP kept: interface TsIface extends TsI is not read (:22)" \
    || no "TS base capture: interface extends now read at :22 ($NG); that is a separate claim, not this port"
trun "$FIXE" --lego=JsBase "$TMP/elego_base"
D=$( directOf "$TMP/elego_base" )
[ "$D" = "JsA JsB JsNamedExpr JsParen " ] && ok "JS base capture: JsBase's direct implementors are plain, ns., named class expression and parenthesized" \
    || no "JS base capture: JsBase's direct implementors are [$D], want [JsA JsB JsNamedExpr JsParen ]"
trun "$FIXE" --uses=JsBase "$TMP/euses_base"
NB=$( grep -o 'role="extends"' "$TMP/euses_base" | wc -l | tr -d ' ' ); NK=$( grep -c 'role="extends" p="shapes.js:1[02]"' "$TMP/euses_base" || true )
[ "$NB" = 4 ] && [ "$NK" = 0 ] && ok "JS base capture: 4 JsBase extends sites, none from mixin(JsBase) (:10) or the anonymous class (:12)" \
    || no "JS base capture: $NB JsBase extends sites (want 4), $NK at :10/:12 (want 0)"
# The one intended change: main's walk went one level into `extends bases[0]` (a subscript) and minted the array `bases`
# as a base. A computed base names nothing, like a call; red on main by exactly this row. With that row gone `bases` has
# no indexed use left, so --uses exits non-zero here and says so on stderr; any other failure must not pass as zero rows.
RC=0; "$BIN" "$FIXE" --no-cache --uses=bases >"$TMP/euses_bases" 2>"$TMP/euses_bases.err" || RC=$?
NS=$( grep -c 'role="extends"' "$TMP/euses_bases" || true )
[ "$RC" != 0 ] && grep -q "matched no indexed definition" "$TMP/euses_bases.err" && [ "$NS" = 0 ] && ok "JS base capture: extends bases[0] names nothing (main minted the array bases)" \
    || no "JS base capture: extends bases[0] minted $NS extends site(s) for bases, want 0 (exit $RC, want the no-definition error)"

# ── 12) #1126: Swift `extension Type: Protocol` on the same @reference.base + @implementor path (test/chafix1126, names read by
# hand). Red on main 972c96830: Bar listed B and S only and no extension had an extends site. The name of an extended type is
# looked up like Rust's, except that its WRITTEN path must name it (LangFacts::implementorWrittenPath, #1153 review: a bare name only
# a top-level type, `A.B` only a B declared in A, a leading module segment dropped only where it names a directory of the
# candidate's path) and that on a tie LangFacts::
# implementorTieNeedsSameFile takes the ONE candidate the extension's own file declares; otherwise nobody is listed and
# implementors_floor="1" stays (Rust keeps its last-segment, lowest-id rule, section 10).
FIX1126="$ROOT/test/chafix1126"
s1126(){ "$BIN" "$FIX1126" --no-cache "$1" 2>/dev/null >"$2" || no "Swift extension conformance: ripwire $1 exited non-zero"; }
implRows(){ grep -o '<impl n="[^"]*" p="[^"]*"' "$1" | sed 's/^<impl n="\([^"]*\)" p="\([^"]*\)"/\1@\2/' | sort | tr '\n' ' '; }
for n in Bar Pair Other Boxed Outside Twinned Faraway Echoed; do s1126 --lego=$n "$TMP/slego_$n"; s1126 --uses=$n "$TMP/suses_$n"; done
wantImpl(){ local got; got=$( implRows "$TMP/slego_$1" ); grep -q "<iface n=\"$1\" " "$TMP/slego_$1" && [ "$got" = "$2" ] && ok "Swift extension conformance: $3" \
    || no "Swift extension conformance: $1's implementors are [$got], want [$2] ($3)"; }
wantSites(){ local got; got=$( extendsAt "$TMP/suses_$1" "$2" ); grep -q '<uses ' "$TMP/suses_$1" && [ "$got" = "$3" ] && ok "Swift extension conformance: $4" \
    || no "Swift extension conformance: $1's extends sites in $2 are [$got], want [$3] ($4)"; }
wantImpl Bar "B@a.swift:4 E@a.swift:6 S@a.swift:5 " "Bar lists E (extension E: Bar) beside B and S"
wantSites Bar a.swift "4 5 7 " "the extension's extends site is a.swift:7"
wantImpl Pair "Attributed@shapes.swift:13 Generic@shapes.swift:10 Inner@shapes.swift:7 Multi@shapes.swift:4 " "a list, a nested type, a conditional conformance and an @unchecked one"
wantImpl Other "Multi@shapes.swift:4 " "the second protocol of a list; a where clause's constraint is no base"
wantImpl Boxed "Multi@shapes.swift:4 " "a module-qualified protocol (Mod.Boxed) binds by its last segment"
# decoys: a type the tree does not define keeps its site and lists nobody; a where clause, an empty extension, a member's
# parameter type, an array-sugar extension and a suppressed `~Outside` have no extends site at all
wantImpl Outside "" "an extension of a type not in the tree (String, Array) lists no implementor"
wantSites Outside decoys.swift "3 4 " "only extension String (:3) and extension Array (:4) are extends sites of Outside"
grep -q '<iface n="Outside" [^>]*implementors_floor="1"' "$TMP/slego_Outside" && ok "Swift extension conformance: the unlisted String / Array conformances are disclosed (implementors_floor)" \
    || no "Swift extension conformance: Outside's row does not say implementors_floor=1"
# two types named Twin: the one in the extension's own file is meant, never the lower id in one/
wantImpl Twinned "Twin@two/Twin.swift:2 " "a tie goes to the type the extension's own file declares, not to the lowest id"
# Twin from a third file: undecided, so neither is listed; Lone is the control. Right.Item beside Left.Item in one file is decided
# by its written path (#1153 review): Right's Item (far/Far.swift:4), never Left's
wantImpl Faraway "Item@far/Far.swift:4 Lone@one/Twin.swift:2 " "an undecided tie lists nobody (Twin from a third file); Right.Item is Right's, not Left's"
wantSites Faraway far/Far.swift "2 5 6 " "an undecided tie keeps its extends site"
grep -q '<iface n="Faraway" [^>]*implementors_floor="1"' "$TMP/slego_Faraway" && ok "Swift extension conformance: an undecided tie is disclosed (implementors_floor)" \
    || no "Swift extension conformance: Faraway's row does not say implementors_floor=1"
# an undecided tie keeps its floor even when a namesake is listed through another clause (CodeRabbit on #1153): one/Twin.swift's
# own `extension Twin: Echoed` lists that Twin; echo/Echo.swift's bare `extension Twin: Echoed` names two Twins, neither in its file
wantImpl Echoed "Twin@one/Twin.swift:1 " "a same-file tie is listed (one/Twin.swift), the undecided one in echo/ is not"
grep -q '<iface n="Echoed" [^>]*implementors_floor="1"' "$TMP/slego_Echoed" && ok "Swift extension conformance: an undecided tie beside a listed namesake is disclosed (implementors_floor)" \
    || no "Swift extension conformance: Echoed's row does not say implementors_floor=1 (the undecided echo/Echo.swift clause was read as bound by the listed namesake)"
# The written path (#1153 review, LangFacts::implementorWrittenPath): a bare `extension Deep` means a TOP-LEVEL Deep, so
# nest/Nest.swift's own nested Nest.Deep is not taken; the top-level Deep in one/Twin.swift is (this arm pinned the reverse as a known gap)
s1126 --lego=Nested "$TMP/slego_Nested"
[ "$( implRows "$TMP/slego_Nested" )" = "Deep@nest/Nest.swift:2 " ] && no "a bare extended name took the same file's nested Nest.Deep (the #1153 known gap is back)" \
    || wantImpl Nested "Deep@one/Twin.swift:3 " "a bare extended name takes the top-level Deep, never the same file's nested Nest.Deep"
for n in Wire Sided Fits Modded Three Binned Ghost; do s1126 --lego=$n "$TMP/slego_$n"; s1126 --uses=$n "$TMP/suses_$n"; done
wantFloor(){
    if grep -q "<iface n=\"$1\" [^>]*implementors_floor=\"1\"" "$TMP/slego_$1"; then ok "Swift extension conformance: $2"
    else no "Swift extension conformance: $1's row does not say implementors_floor=1 ($2)"; fi
}
# wrong-row shapes: each lists nobody (or the right type) and keeps its floor; the sites prove the clauses were read
wantImpl Wire "Data@gap1/Packet.swift:2 " "only extension Packet.Data lists Packet.Data: a bare Data / Local takes no nested Data and no function-local Local"
wantSites Wire gap1/Wire.swift "2 3 " "extension Data (:2) and extension Local (:3) keep their extends sites"
wantFloor Wire "the bare Data / Local conformances stay disclosed beside the listed Packet.Data (it answers only for its own clause)"
wantImpl Sided "Slot@qual2/East.swift:1 " "extension East.Slot in a file that declares West.Slot lists East's Slot"
wantImpl Ghost "" "a path no in-tree type matches (Thing.Shelf) and a protocol (extension Modded) list nobody"
wantSites Ghost path/Fit.swift "11 12 " "extension Thing.Shelf (:11) and extension Modded (:12) keep their extends sites"
wantFloor Ghost "the unmatched Thing.Shelf / Modded clauses are disclosed"
# positives: a nested type extended from another file beside a top-level namesake, a module-qualified top-level type beside a
# nested namesake, three levels beside the same two levels under another owner, a type nested by an extension, and its bare namesake
wantImpl Fits "Shelf@path/Rack.swift:2 " "extension Rack.Shelf (from path/Fit.swift) lists Rack's Shelf, not the top-level Shelf"
# a dropped module segment must name a directory of the candidate's path (#1164 review): MyModule names none of path/Thing.swift's,
# so MyModule.Thing is that module's own Thing, not the in-tree one (and never Rack.Thing): nobody, the floor, the site kept
wantImpl Modded "" "extension MyModule.Thing lists neither the top-level Thing (MyModule is no directory of path/Thing.swift) nor Rack.Thing"
wantSites Modded path/Fit.swift "7 " "extension MyModule.Thing keeps its extends site (:7)"
wantFloor Modded "the MyModule.Thing conformance is disclosed"
wantImpl Three "Gamma@path/Deep3.swift:3 " "extension Alpha.Beta.Gamma lists Alpha's Beta's Gamma, not Omega's"
wantImpl Binned "Bin@path/RackExt.swift:2 Bin@path/RackExt.swift:4 " "extension Rack.Bin lists the Bin an extension of Rack declares; bare Bin the top-level one"
# interface-file shapes (bodyless members, test/chafix1126/iface): extension Swift.Set takes no nested Placement.Set; and parse
# recovery folds `extension Crate.Inner : Keyed` into the open `extension Box.Inner`, so Keyed is paired with the folded header's
# own type (recoveredImplementorOf), never Box.Inner; the garbled header names no in-tree path here, so nobody + the floor
for n in Settable Keyed; do s1126 --lego=$n "$TMP/slego_$n"; s1126 --uses=$n "$TMP/suses_$n"; done
wantImpl Settable "" "extension Swift.Set takes no nested Placement.Set"
wantFloor Settable "the Swift.Set conformance is disclosed"
# (the pinned grammar puts the recovered `extension Crate.Inner` user_type in an ERROR child of the declaration, before `: Keyed`;
# the grammar admits no bare user_type child there outside an ERROR). Nor is it the `init` the
# folded `public typealias T` spans: that bodyless typealias, inside the ERROR, took the open declaration's span by the declarator
# climb, whose clause walk read `: Keyed` as its own (#1164 review; listed `init@iface/Keys.swift:8` on 931c15213 and on main)
got=$( implRows "$TMP/slego_Keyed" ); sites=$( extendsAt "$TMP/suses_Keyed" iface/Keys.swift )
[ -n "$sites" ] && [ -z "$got" ] && ok "Swift extension conformance: a conformance folded into extension Box.Inner by parse recovery lists nobody, neither Box.Inner nor a member beside it (sites: $sites)" \
    || no "Swift extension conformance: Keyed lists [$got] (sites [$sites]), want nobody: Box.Inner (iface/Keys.swift:1) or a folded member took a folded conformance, or no site was read"
wantFloor Keyed "the folded Keyed clause stays disclosed"
# recovery nests the unindented, top-level `struct Fixed` in the open `extension Dims` (no ERROR above it): it stays top level,
# so the bare `extension Fixed : Sizing` still lists it (iface/Dims.swift)
s1126 --lego=Sizing "$TMP/slego_Sizing"
wantImpl Sizing "Fixed@iface/Dims.swift:9 " "a top-level type parse recovery nested in the declaration before it keeps top level"

# A MODULE qualifier (#1164 review): a leading segment that names no in-tree type is dropped only when it names a directory of the
# candidate's path (LangFacts::writtenModule, Swift DirsOnly: a module directory, SwiftPM's Sources/<Module>/; verbatim case, `_`
# for `-`). Otherwise `extension Swift.Result: P` beside an in-tree `enum Result` listed the in-tree Result with no floor: the
# qualifier is written exactly when the bare name collides. Red on 9fef7717e for Swift.Result and Foundation.Data.
M1164="$TMP/s1164"; mkdir -p "$M1164/Model" "$M1164/Sources/Kit" "$M1164/Sources/App" "$M1164/lower/kit"
printf 'enum Result {\n    case ok\n}\nprotocol PShadowMod {}\nextension Swift.Result: PShadowMod {}\n' >"$M1164/Shadow.swift"
printf 'struct Data {\n    let bytes: [UInt8]\n}\n' >"$M1164/Model/Data.swift"
printf 'import Foundation\nprotocol PData {}\nextension Foundation.Data: PData {}\n' >"$M1164/Model/FoundationDataExt.swift"
printf 'public struct Widget {}\n' >"$M1164/Sources/Kit/Widget.swift"
printf 'protocol PKit {}\nextension Kit.Widget: PKit {}\n' >"$M1164/Sources/App/KitExt.swift"
printf 'struct Gizmo {}\nprotocol PGizmo {}\nextension Kit.Gizmo: PGizmo {}\n' >"$M1164/Sources/App/Gizmo.swift"
printf 'struct Bolt {}\n' >"$M1164/lower/kit/Bolt.swift"
printf 'protocol PBolt {}\nextension Kit.Bolt: PBolt {}\n' >"$M1164/Sources/App/BoltExt.swift"
# a type nested by `extension Host.Part` is Part's (the extension's LAST segment), so `extension Host.Part.Sub` lists it
printf 'struct Host {}\nextension Host {\n    struct Part {}\n}\n' >"$M1164/Host.swift"
printf 'extension Host.Part {\n    struct Sub {}\n}\nstruct Sub {}\nprotocol PDeepExt {}\nextension Host.Part.Sub: PDeepExt {}\n' >"$M1164/HostDeep.swift"
for n in PShadowMod PData PKit PGizmo PBolt PDeepExt; do
    "$BIN" "$M1164" --no-cache --lego=$n 2>/dev/null >"$TMP/slego_$n" || no "Swift module qualifier: ripwire --lego=$n exited non-zero"
    "$BIN" "$M1164" --no-cache --uses=$n 2>/dev/null >"$TMP/suses_$n" || no "Swift module qualifier: ripwire --uses=$n exited non-zero"
done
wantImpl PShadowMod "" "extension Swift.Result lists no in-tree Result (Swift names no directory of Shadow.swift)"
wantSites PShadowMod Shadow.swift "5 " "extension Swift.Result keeps its extends site (:5)"
wantFloor PShadowMod "the Swift.Result conformance is disclosed"
wantImpl PData "" "extension Foundation.Data lists no in-tree Data (Model/Data.swift)"
wantSites PData Model/FoundationDataExt.swift "3 " "extension Foundation.Data keeps its extends site (:3)"
wantFloor PData "the Foundation.Data conformance is disclosed"
wantImpl PKit "Widget@Sources/Kit/Widget.swift:1 " "extension Kit.Widget lists the Widget under the module directory Sources/Kit/"
wantImpl PGizmo "" "extension Kit.Gizmo lists no Gizmo outside a Kit directory (Sources/App/Gizmo.swift)"
wantFloor PGizmo "the Kit.Gizmo conformance is disclosed"
wantImpl PBolt "" "extension Kit.Bolt lists no Bolt under lower/kit/ (a module directory is matched verbatim, case included)"
wantFloor PBolt "the Kit.Bolt conformance is disclosed"
wantImpl PDeepExt "Sub@HostDeep.swift:2 " "extension Host.Part.Sub lists the Sub that extension Host.Part declares, not the top-level Sub"

# A type an extension declares keeps that extension's LAST segment as its scope (#1164 review, CodeRabbit T1): with `C` declared in
# `extension A.B` (One.swift) and in `extension X.B` (Two.swift), both read as B's, so `extension X.B.C: PT1` in One.swift cannot
# tell them apart: nobody and the floor, never A.B's C by the same-file rule. Red on 931c15213 (listed C@One.swift:2, no floor).
T1164="$TMP/s1164t1"; mkdir -p "$T1164"
printf 'struct A {\n    struct B {}\n}\nstruct X {\n    struct B {}\n}\n' >"$T1164/Types.swift"
printf 'extension A.B {\n    struct C {}\n}\nprotocol PT1 {}\nextension X.B.C: PT1 {}\n' >"$T1164/One.swift"
printf 'extension X.B {\n    struct C {}\n}\n' >"$T1164/Two.swift"
"$BIN" "$T1164" --no-cache --lego=PT1 2>/dev/null >"$TMP/slego_PT1" || no "Swift extension owner: ripwire --lego=PT1 exited non-zero"
"$BIN" "$T1164" --no-cache --uses=PT1 2>/dev/null >"$TMP/suses_PT1" || no "Swift extension owner: ripwire --uses=PT1 exited non-zero"
wantImpl PT1 "" "extension X.B.C lists neither C: an extension-declared C is known as B's alone (A.B's in One.swift, X.B's in Two.swift)"
wantSites PT1 One.swift "5 " "extension X.B.C keeps its extends site (:5)"
wantFloor PT1 "the X.B.C conformance is disclosed"

# A type local to a closure scopes to "{closure}", never top level (#1164 review, CodeRabbit T2). `let make = { struct Local {} }`
# beside a top-level `struct Local` made an undecided same-file tie (nobody); and from another file than the top-level Widget, the
# same-file rule took the closure's Widget, with no floor. Red on 931c15213 (PT2 nobody + floor; PT2b Widget@Make.swift:2).
T2D="$TMP/s1164t2"; mkdir -p "$T2D"
printf 'protocol PT2 {}\nstruct Local {}\nlet make = {\n    struct Local {}\n    return Local()\n}\nextension Local: PT2 {}\n' >"$T2D/Closure.swift"
printf 'struct Widget {}\n' >"$T2D/Top.swift"
printf 'let build = {\n    struct Widget {}\n    return Widget()\n}\nprotocol PT2b {}\nextension Widget: PT2b {}\n' >"$T2D/Make.swift"
for n in PT2 PT2b; do
    "$BIN" "$T2D" --no-cache --lego=$n 2>/dev/null >"$TMP/slego_$n" || no "Swift closure-local type: ripwire --lego=$n exited non-zero"
done
wantImpl PT2 "Local@Closure.swift:2 " "a bare extension Local lists the top-level Local, not the one local to the closure beside it"
wantImpl PT2b "Widget@Top.swift:1 " "a bare extension Widget lists the top-level Widget, never the closure-local Widget of the clause's own file"

# An unindented type the parse keeps inside its owner stays the owner's when an error elsewhere in that owner (a bodyless member)
# is no recovery that displaced it (#1164 review, CodeRabbit T3): only a `}` line closing the owner above the type moves it to top
# level (iface/Dims.swift, the Sizing arm). Red on 931c15213: Outer.Inner read as top level, so `extension Outer.Inner: PT3` listed
# nobody and the bare `extension Inner: PT3b` took Outer's Inner (its own file) over the top-level Inner, with no floor.
T3D="$TMP/s1164t3"; mkdir -p "$T3D"
printf 'public struct Outer {\npublic struct Inner {}\npublic func render() -> Swift.String\n}\npublic protocol PT3 {}\nextension Outer.Inner: PT3 {}\npublic protocol PT3b {}\nextension Inner: PT3b {}\n' >"$T3D/Iface.swift"
printf 'public struct Inner {}\n' >"$T3D/Top.swift"
for n in PT3 PT3b; do
    "$BIN" "$T3D" --no-cache --lego=$n 2>/dev/null >"$TMP/slego_$n" || no "Swift recovery owner: ripwire --lego=$n exited non-zero"
done
wantImpl PT3 "Inner@Iface.swift:2 " "extension Outer.Inner lists the unindented Inner the parse kept in Outer, despite Outer's bodyless member"
wantImpl PT3b "Inner@Top.swift:1 " "a bare extension Inner lists the top-level Inner, not Outer's unindented Inner of the clause's own file"

# ── 13) #1124: PHP bases. Pin the old walk, including the omissions, before moving to @reference.base.
phpBases(){
    local name=$1 want=$2 out="$TMP/php_$1" got
    "$BIN" "$ROOT/test/chafix446/php" --no-cache --lego="$name" >"$out" 2>/dev/null || no "PHP: --lego=$name failed"
    grep -q "<iface n=\"$name\" " "$out" || no "PHP: missing definition for $name"
    got=$( directOf "$out" )
    if [ "$got" = "$want" ]; then
        ok "PHP: direct implementors of $name [$got]"
    else
        no "PHP: $name got [$got], want [$want]"
    fi
}
# Neither namespace\Base nor the anonymous class contributes a direct implementor. Leaf is indirect.
phpBases Base "A B Middle "
if grep -q '<impl n="C" ' "$TMP/php_Base"; then
    no 'PHP: C extends \Demo\Base now resolves (known gap moved: flip this arm)'
fi
# Pair has a comment between the two interfaces, Both extends them and Choice is an enum.
phpBases Bar "B Both Choice Pair "
phpBases Baz "Both Pair "
phpBases Middle "Leaf "
phpBases Shared ""  # use Shared inside User is a trait use.
phpBases ParentType "ChildType "  # braced namespace
"$BIN" "$ROOT/test/chafix446/php" --no-cache --uses=Base >"$TMP/php_uses" 2>/dev/null || no "PHP: --uses=Base failed"
D=$( extendsAt "$TMP/php_uses" shapes.php )
if [ "$D" = "7 8 12 " ]; then
    ok "PHP: one Base site per named direct subclass"
else
    no "PHP: Base sites [$D], want [7 8 12 ]"
fi

# ── 14) #1122 / #446 Kotlin: class bases read as @reference.base captures. These rows were pinned on main's walk
# before the port: direct, called, qualified and generic bases, delegated interfaces, named companions, objects,
# nested classes, enums and comments between specifiers. Anonymous companions/object expressions gain no extends site.
# The expect/actual pair stays two implementors (#154 is separate). Function-type return types are not bases.
FIXK="$ROOT/test/chafix446/kotlin"
krun(){ "$BIN" "$FIXK" --no-cache "$1" 2>/dev/null >"$2" || no "Kotlin base capture: ripwire $1 exited non-zero"; }
krun --lego=KBase "$TMP/klego_base"
D=$( directOf "$TMP/klego_base" )
[ "$D" = "KCalled KCommented KFactory KMultiple KNested KObject KQualified " ] \
    && ok "Kotlin base capture: KBase's seven implementors include the qualified, nested, named companion and object bases" \
    || no "Kotlin base capture: KBase's direct implementors are [$D], want [KCalled KCommented KFactory KMultiple KNested KObject KQualified ]"
krun --lego=KBar "$TMP/klego_bar"
D=$( directOf "$TMP/klego_bar" )
[ "$D" = "KBare KCommented KDelegated KEnum KFactory KMultiple KObject KPlatform KPlatform " ] \
    && ok "Kotlin base capture: KBar keeps delegation, the enum and both expect/actual rows" \
    || no "Kotlin base capture: KBar's direct implementors are [$D], want [KBare KCommented KDelegated KEnum KFactory KMultiple KObject KPlatform KPlatform ]"
krun --lego=KGenericBase "$TMP/klego_generic"
D=$( directOf "$TMP/klego_generic" )
[ "$D" = "KGeneric " ] && ok "Kotlin base capture: KGenericBase<KArg>() names KGenericBase" \
    || no "Kotlin base capture: KGenericBase's direct implementors are [$D], want [KGeneric ]"

krun --uses=KBase "$TMP/kuses_base"
D=$( extendsAt "$TMP/kuses_base" kshapes.kt )
[ "$D" = "8 10 11 16 17 20 24 " ] && ok "Kotlin base capture: each KBase site appears once; ordinary construction at :32 is no base" \
    || no "Kotlin base capture: KBase extends sites are [$D], want [8 10 11 16 17 20 24 ]"
krun --uses=KBar "$TMP/kuses_bar"
D=$( extendsAt "$TMP/kuses_bar" kshapes.kt )
[ "$D" = "9 10 13 16 22 24 25 " ] && ok "Kotlin base capture: KBar's exact sites exclude the anonymous companion (:28) and object expression (:31)" \
    || no "Kotlin base capture: KBar extends sites are [$D], want [9 10 13 16 22 24 25 ]"
for part in common platform; do
    D=$( extendsAt "$TMP/kuses_bar" "$part/kplatform.kt" )
    [ "$D" = "3 " ] && ok "Kotlin base capture: $part KPlatform keeps exactly one extends site (#154 unchanged)" \
        || no "Kotlin base capture: $part KPlatform extends sites are [$D], want [3 ]"
done
krun --uses=KGenericBase "$TMP/kuses_generic"
krun --uses=KArg "$TMP/kuses_arg"
D="$( extendsAt "$TMP/kuses_generic" kshapes.kt )|$( extendsAt "$TMP/kuses_arg" kshapes.kt )"
[ "$D" = "12 |" ] && ok "Kotlin base capture: the generic base has one extends site, its type argument has none" \
    || no "Kotlin base capture: KGenericBase|KArg extends sites are [$D], want [12 |]"

# The capture's clause parent must remain the declaration: the nested and companion sites keep their original owners.
if grep -q '<u role="extends" p="kshapes.kt:16" in_id="kshapes.kt::KHolder::KFactory"' "$TMP/kuses_base" \
    && grep -q '<u role="extends" p="kshapes.kt:17" in_id="kshapes.kt::KHolder::KNested"' "$TMP/kuses_base"; then
    ok "Kotlin base capture: named companion and nested class retain their enclosing attribution"
else
    no "Kotlin base capture: named companion or nested class lost its extends-site owner"
fi
# Constructor calls are a separate capture and survive the port; a bare interface never becomes a call.
D=$( grep -o '<u role="call" p="kshapes.kt:[0-9]*"' "$TMP/kuses_base" | sed 's/.*://; s/"//' | tr '\n' ' ' )
if [ "$D" = "8 10 11 16 17 20 24 32 " ] && ! grep -q '<u role="call"' "$TMP/kuses_bar"; then
    ok "Kotlin base capture: all constructor calls remain, with no call to the bare interface"
else
    no "Kotlin base capture: KBase call sites are [$D], want [8 10 11 16 17 20 24 32 ], and KBar must have none"
fi

# Red on main: the old one-level walk mistakes a function type's return type for a base, even beside a real base.
krun --lego=KFunctionBase "$TMP/klego_function_base"
D=$( directOf "$TMP/klego_function_base" )
[ "$D" = "KCallable " ] && ok "Kotlin base capture: a constructor base beside a function type is retained" \
    || no "Kotlin base capture: KFunctionBase's direct implementors are [$D], want [KCallable ]"
krun --lego=KFunctionResult "$TMP/klego_function_result"
D=$( directOf "$TMP/klego_function_result" )
[ "$D" = "KFunctionValue " ] && ok "Kotlin base capture: a function return type is no implemented interface" \
    || no "Kotlin base capture: KFunctionResult's direct implementors are [$D], want [KFunctionValue ]"
krun --uses=KFunctionResult "$TMP/kuses_function_result"
D=$( extendsAt "$TMP/kuses_function_result" kfunctions.kt )
[ "$D" = "5 " ] && ok "Kotlin base capture: only the genuine interface base has an extends site" \
    || no "Kotlin base capture: KFunctionResult extends sites are [$D], want [5 ]"
"$BIN" "$FIXK" --no-cache --uses=Unit >"$TMP/kuses_unit" 2>"$TMP/kuses_unit.err"
RC=$?
if [ "$RC" = 1 ] && grep -q 'matched no indexed definition: Unit' "$TMP/kuses_unit.err" && ! grep -q 'role="extends"' "$TMP/kuses_unit"; then
    ok "Kotlin base capture: () -> Unit has no extends site"
else
    no "Kotlin base capture: () -> Unit must have no extends site and refuse the lookup (exit=$RC, want 1)"
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
