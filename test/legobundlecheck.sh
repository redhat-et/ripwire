#!/usr/bin/env bash
# legobundlecheck.sh — §P3: the bundle's <lego> block must carry the SAME identity as the standalone
# --lego verb, and must be SCOPED to the task it was asked about.
#
#   test/legobundlecheck.sh                         # uses build/ripwire on this repo + test/legofix
#   RIPWIRE_BIN=asan/ripwire test/legobundlecheck.sh
#
# Two defects, one block:
#
#   1) IDENTITY LOSS. `--lego=Shape` prints p= on <iface> and every <impl>; the same rows embedded in
#      `--for`'s bundle printed n= alone. The repo has two genuinely different `Circle`s (one in
#      test/archmetricsfix/src/app/app.cpp, one in test/legofix/shapes.h) — with p= dropped they render
#      as a DUPLICATED ROW and the reader cannot tell them apart. The bundle form of a verb must never
#      carry less identity than its standalone form.
#
#   2) NO QUERY SCOPE. The block was ranked but never FILTERED: `--for="cache invalidation"` returned
#      Shape, Animal, IGreeter, BitfieldCase, Wolf, Base, Draw, Outer, Nested, Vehicle — ten of ten from
#      unrelated test/*fix/ fixtures. The fix keeps an interface only when it, or one of its
#      implementors, intersects the bundle's own resolved surface (the top-N ranked symbols and their
#      files); when nothing intersects, NO <lego> block is emitted at all. Absence is the honest shape
#      here — there is nothing to disclose, and ten irrelevant interfaces are worse than none.
#
# Assertions:
#   1) scope (the RED anchor): `--for="cache invalidation"` on this repo emits no fixture interface —
#      pre-change it emitted 10 ifaces / 14 impls including Shape, Animal, IGreeter.
#   2) scope, generally: in ANY bundle, every <iface>/<impl> p= must be a file the SAME bundle ranked
#      (a <f p=> in its <sigs>), so a reader can always tie a lego row back to the task's surface.
#   3) identity: every <iface>/<impl> row emitted in a bundle carries p=.
#   4) a task that genuinely resolves onto an interface still GETS it — `--for` naming Shape/Circle/
#      Square keeps <iface n="Shape">, and its two same-named Circle impls are distinguishable by p=.
#      (Positive case is repo-real: the filter must pass a hit through a 700-file corpus, not just a
#      fixture-sized one.)
#   5) the STANDALONE verb's p= identity is untouched by the §P3 bundle-scoping fix: --lego=Shape on
#      test/legofix carries the same iface/impl/method identity as before, just root-relative p= (RE-
#      PINNED "test/legofix/shapes.h" → "shapes.h" ×3, R-E 2026-08-17 harvest: root-relative paths for
#      ALL verbs — --lego threads the same rootPrefix as every other verb this lane touched, and a
#      single-root run root-relativizes regardless of whether the root arg was relative or absolute).
#      This one embedded golden is deliberate — the standalone form is the REFERENCE the bundle is now
#      required to match, so a change to it beyond the expected root-relative reshaping is exactly what
#      must be noticed. RE-PINNED a second time (H6/F2, 2026-09-04): the TARGETED --lego now carries
#      defs="N" — how many definitions the selector's NAME has — because resolveFocus picks the lowest-id
#      one and `--lego=size` used to report implementors="0" about a definition the caller never chose.
#      Shape has exactly one definition here, so the pin gains defs="1" and nothing else; singledefcheck.sh
#      owns the ambiguous case.
#   6) determinism (twice → byte-identical) + well-formed XML.
#   7) mutation-check: an assertion known to be false must FAIL (the gate discriminates).
#
# Exits non-zero on any failure.

set -u
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
cd "$ROOT"
echo "legobundlecheck: BIN=$BIN"

OFFTASK="cache invalidation"
ONTASK="Circle Square shape area implementors"

# L2 (round-1 lever B1, 2026-09-19): --sections=lego,compose opts back into the full <lego>…</lego> render
# these assertions test — the §P3 scope/identity mechanism this gate exists for is unchanged by the stub
# default (the stub is built from the SAME post-filter legoScoped, after this gate's own machinery runs);
# without the flag every row below would see the counted stub instead (test/forsectioncollapsecheck.sh owns
# THAT shape). Byte-identical to the pre-L2 default otherwise.
"$BIN" . --no-cache --for="$OFFTASK" --sections=lego,compose >"$TMP/off.xml"  2>/dev/null
# The on-task corpus excludes the product's own src/ (train 26b, 2026-10-08): over the whole checkout the answer's shown set
# is decided by this repo's own src — on the merged train-26b tree src/'s lego/compose/countfloor code outranks and out-budgets
# test/legofix (20 rows shown, legofix's Circle at rank 24; the d82e4cf1 binary gives the same 20 on that tree and 23 on its
# own, so the move is the tree's content, not the binary). The arm asserts the §P3 filter over a tree full of fixture
# interfaces, which test/ still is; the premise below fails by name if the fixture ever leaves the shown set again.
"$BIN" . --no-cache --for="$ONTASK"  --sections=lego,compose --exclude=src/ >"$TMP/on.xml"   2>/dev/null
"$BIN" . --no-cache --for="$ONTASK"  --sections=lego,compose --exclude=src/ >"$TMP/on2.xml"  2>/dev/null
grep -q '<d [^>]*p="test/legofix/shapes.h"' "$TMP/on.xml" \
    && ok "--for=\"$ONTASK\" (premise): test/legofix/shapes.h is in the shown <sigs> rows the lego block is narrowed to" \
    || no "--for=\"$ONTASK\" (premise): test/legofix/shapes.h is not among the shown rows — the on-task arm below would test another corpus"

for f in off on; do
    [ -s "$TMP/$f.xml" ] || no "bundle $f.xml is empty — the rest of this gate is meaningless"
done

# the <lego>…</lego> block of a bundle (empty string when the block is absent, which is a legal answer)
legoblock(){ grep -o '<lego>.*</lego>' "$1" || true; }

OFFLEGO="$( legoblock "$TMP/off.xml" )"
ONLEGO="$( legoblock "$TMP/on.xml" )"

# ── 1) scope: an off-task query must not surface unrelated fixture interfaces ─────────────────────────
# Pre-change these five were all present for "cache invalidation"; the honest post-change answer for this
# query is NO <lego> block at all (nothing in the repo's interface set touches the task's surface).
BADIFACE=0
for i in Shape Animal IGreeter Wolf Vehicle BitfieldCase Base Draw Outer Nested; do
    printf '%s' "$OFFLEGO" | grep -q "<iface n=\"$i\"" && { BADIFACE=1; echo "      off-task lego row: <iface n=\"$i\">"; }
done
[ "$BADIFACE" = 0 ] \
    && ok "--for=\"$OFFTASK\": no unrelated fixture interface in <lego> ($( [ -z "$OFFLEGO" ] && echo "block absent" || echo "block present but scoped" ))" \
    || no "--for=\"$OFFTASK\": <lego> still lists fixture interfaces unrelated to the task (§P3 filter missing)"

# ── 2) scope, generally: every lego p= is a file the same bundle ranked ───────────────────────────────
scopecheck(){
    python3 - "$1" "$2" <<'PY'
import re, sys
xml   = open(sys.argv[1]).read()
label = sys.argv[2]
lego  = re.search(r'<lego>.*?</lego>', xml, re.S)
if not lego:
    print("ABSENT no <lego> block (the honest empty-surface shape)")
    sys.exit(0)
sigs   = re.search(r'<sigs.*?</sigs>', xml, re.S)
ranked = set( re.findall(r'<d [^>]*?\bp="([^"]+)"', sigs.group(0) if sigs else '') )   # P7: p= rides each <d> row, no <f> wrapper
rows   = re.findall(r'<(?:iface|impl)\b[^>]*>', lego.group(0))
if not rows:
    print("FAIL <lego> present but has no iface/impl rows")
    sys.exit(1)
missingPath = [ r for r in rows if ' p="' not in r ]
if missingPath:
    print("FAIL %d of %d rows carry no p= (e.g. %s)" % ( len(missingPath), len(rows), missingPath[0] ))
    sys.exit(1)
offSurface = sorted( { p for r in rows for p in re.findall(r' p="([^"]+)"', r) } - ranked )
if offSurface:
    print("FAIL %d lego path(s) outside the bundle's ranked files: %s" % ( len(offSurface), offSurface[:4] ))
    sys.exit(1)
print("OK %d rows, all p= within the %d ranked files" % ( len(rows), len(ranked) ))
PY
}
for v in off on; do
    OUT="$( scopecheck "$TMP/$v.xml" "$v" )"
    case "$OUT" in
        OK*|ABSENT*) ok "--for ($v-task) lego scope+identity: $OUT" ;;
        *)         no "--for ($v-task) lego scope+identity: $OUT" ;;
    esac
done

# ── 3) identity: p= on every emitted row (asserted where rows actually exist) ─────────────────────────
[ -n "$ONLEGO" ] \
    && ok "--for=\"$ONTASK\": <lego> block present (the positive case has rows to check)" \
    || no "--for=\"$ONTASK\": <lego> block absent — the filter dropped a genuinely on-task interface"
printf '%s' "$ONLEGO" | grep -Eq '<iface n="[^"]*" p="[^"]*"' \
    && ok "bundle <iface> carries p= (identity parity with --lego)" \
    || no "bundle <iface> has no p= — the bundle carries less identity than the standalone verb (§P3)"
printf '%s' "$ONLEGO" | grep -Eq '<impl n="[^"]*" p="[^"]*"/>' \
    && ok "bundle <impl> carries p= (identity parity with --lego)" \
    || no "bundle <impl> has no p= — the bundle carries less identity than the standalone verb (§P3)"

# ── 4) the on-task interface survives, and its two same-named impls are distinguishable ──────────────
printf '%s' "$ONLEGO" | grep -q '<iface n="Shape"' \
    && ok "--for=\"$ONTASK\": Shape kept (the filter passes a genuine hit through)" \
    || no "--for=\"$ONTASK\": Shape dropped — the filter is too aggressive"
NCIRCLE="$( printf '%s' "$ONLEGO" | grep -o '<impl n="Circle" p="[^"]*"' | sort -u | wc -l | tr -d ' ' )"
NCIRCLEROWS="$( printf '%s' "$ONLEGO" | grep -o '<impl n="Circle"' | wc -l | tr -d ' ' )"
if [ "$NCIRCLEROWS" -gt 1 ]; then
    [ "$NCIRCLE" = "$NCIRCLEROWS" ] \
        && ok "the $NCIRCLEROWS Circle rows are distinguishable by p= (no duplicated-looking row)" \
        || no "$NCIRCLEROWS Circle rows collapse to $NCIRCLE distinct p= — identity still lost (§P3)"
else
    ok "only $NCIRCLEROWS Circle row in this bundle (nothing to disambiguate)"
fi

# ── 5) the STANDALONE verb is byte-identical to the pre-change (post-root-relative) reference ──────────
# RE-PINNED 2026-08-19 (R-E CORRECTION): the reference gained root="test/legofix" on <ctx>. The 2026-08-17
# landing made packLego's p= root-relative and disclosed the root NOWHERE, so this document served relative
# paths against a root it never named — the one thing --lego's p= exists to let you do (open the file) is
# undoable without it. Every other byte of the reference is unchanged, which is what this arm is for.
# L1 (2026-09-19): the CLI default legend is compact; the embedded golden below was recorded from the full default, so this run asks for it.
"$BIN" test/legofix --no-cache --legend=full --lego=Shape >"$TMP/standalone" 2>/dev/null
# RE-PINNED 2026-09-04 (capture-audit H5, floormarkcheck arm (9)): the reference gained the shared lego legend
# (graphlegend.h kLegoLegend — the verb shipped with none) and counts_floor="1" on <lego> (implementors= is read
# off the name-based extends/implements edges) plus the M15 gauge pair (0/0 on this fixture: every call resolves).
# Every other byte is unchanged, which is still what this arm is for.
# RE-PINNED AGAIN at the wave-1 merge (capture-audit H6, lane L5 singledefcheck): <iface> gains defs="1" — Shape is
# unambiguous, and --lego now discloses the definition count beside the pick.
# RE-PINNED AGAIN (§L10b LOW tail): the legend gained one clause defining methods="0" caveat="not-extracted-for-lang"
# (the value --lego=Vehicle prints on a Rust trait, previously nowhere spelled out).
# RE-PINNED (lane lego-transitive, S2): the STANDALONE answer's <impl> rows carry their definition line (shapes.h:16 / :26);
# the bundle embedding keeps the bare p= (asserted below and in test/legotransitivecheck.sh).
# RE-PINNED (lane lego-unread-for-lang): the legend gained the clause defining implementors_unread_for_lang=LANG (the
# attribute --lego=TYPE prints in place of implementors= where no extends/implements edge is read for the language at
# all), and the sentence before it no longer claims "implementors= still stands" unconditionally. The <lego> PAYLOAD
# below is byte-identical — Shape is C++, whose relation IS read, so it keeps defs="1" implementors="2" and both <impl>
# rows. That the C++ row does not move is the control arm of test/legounreadlangcheck.sh (C).
# RE-PINNED (#404): the caveat clause names where the contract IS read — C++/ObjC types and, now, Go interfaces
# (test/legocheck.sh arm 16) — and states that a Go interface's embedded interfaces are not read (a floor on its <m>
# rows). The Shape answer itself is unchanged.
LEGO_LEGEND='<!-- ripwire lego: ONE interface/base type — its method contract (<m>, where the language captures it soundly) and every implementor (<impl>) the extends/implements edges reach, own-language only; implementors= counts them. counts_floor="1": every graph-derived count here is a FLOOR, never a total. Call edges are extracted from source text by NAME, so dynamic dispatch, callbacks, macros and cross-language calls can be missing; read a zero as "none found", never as "none exists". graph_ambiguous=/graph_unresolved= are the whole graph'"'"'s resolver gauge (calls split over several defs / calls whose in-repo defs were all language-filtered), the map header'"'"'s ambiguous=/unresolved=. On a NAMED target only, methods="0" caveat="not-extracted-for-lang" means the method contract itself is not read soundly for this interface'"'"'s language (currently read for C++/ObjC types and Go interfaces only; a Go interface'"'"'s embedded interfaces and type-set terms (~T constraints) are not read, so its <m> rows are the methods its own body declares; unread_elems=N counts those elements when present) — that caveat is about <m> rows alone. Also on a NAMED target only, implementors_unread_for_lang=LANG is the SEPARATE and stronger fact about the count: this build reads no extends/implements edge for LANG at all (a language that states conformance structurally, such as Go, or writes its clause in a shape the extractor does not read), so implementors= is ABSENT rather than zero — unread-for-lang is unknown, not "none found"; a count printed beside it is a floor over whatever evidence did reach the graph. Without that attribute, implementors= stands. -->'
printf '%s' "<ctx root=\"test/legofix\">${LEGO_LEGEND}"'<lego graph_ambiguous="0" graph_unresolved="0" counts_floor="1"><iface n="Shape" p="shapes.h" defs="1" implementors="2"><m pure="1">virtual double area() const = 0</m><m pure="1">virtual void draw() const = 0</m><impl n="Circle" p="shapes.h:16"/><impl n="Square" p="shapes.h:26"/></iface></lego></ctx>' >"$TMP/standalone.golden"
cmp -s "$TMP/standalone" "$TMP/standalone.golden" \
    && ok "--lego=Shape standalone byte-identical to the reference output (bundle-only change)" \
    || no "--lego=Shape standalone CHANGED — the §P3 fix must touch the bundle embedding only: $( cat "$TMP/standalone" )"

# ── 6) determinism + well-formed XML ─────────────────────────────────────────────────────────────────
cmp -s "$TMP/on.xml" "$TMP/on2.xml" \
    && ok "determinism --for (byte-identical, $( wc -c <"$TMP/on.xml" | tr -d ' ' ) B)" \
    || no "determinism --for (non-deterministic output)"
if command -v xmllint >/dev/null 2>&1; then
    for v in off on; do
        xmllint --noout "$TMP/$v.xml" 2>/dev/null \
            && ok "xml well-formed (--for $v-task)" || no "xml malformed (--for $v-task)"
    done
    xmllint --noout "$TMP/standalone" 2>/dev/null \
        && ok "xml well-formed (--lego=Shape)" || no "xml malformed (--lego=Shape)"
else
    ok "xml well-formed (xmllint absent — skipped)"
fi

# ── 7) mutation-check: a deliberately-wrong assertion MUST fail ──────────────────────────────────────
printf '%s' "$ONLEGO" | grep -q '<impl n="Triangle"' \
    && no "mutation-check: matched a Triangle impl that does not exist (gate is broken)" \
    || ok "mutation-check: absent Triangle correctly not matched (gate discriminates)"

# ── 8) §L10b LOW tail: --lego=Vehicle (a Rust trait) prints caveat="not-extracted-for-lang" with no
#      clause anywhere defining that value — fixed by the legend addition this arm's LEGO_LEGEND above
#      already pins; this arm checks the VALUE actually fires on the fixture and that the legend defines it.
# L1 (2026-09-19): the legend-definition arm below reads the FULL legend's prose, so this run asks for it.
"$BIN" test/legofix --no-cache --legend=full --lego=Vehicle >"$TMP/vehicle" 2>/dev/null
grep -q 'caveat="not-extracted-for-lang"' "$TMP/vehicle" \
    && ok "--lego=Vehicle (Rust trait): caveat=\"not-extracted-for-lang\" fires" \
    || no "--lego=Vehicle did not carry the expected caveat (fixture or extraction changed)"
grep -q 'caveat="not-extracted-for-lang" means the method contract itself is not read soundly' "$TMP/vehicle" \
    && ok "--lego legend now DEFINES caveat=\"not-extracted-for-lang\" (previously nowhere spelled out)" \
    || no "--lego legend still does not define the caveat value"

[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit "$fail"
