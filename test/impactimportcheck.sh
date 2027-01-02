#!/usr/bin/env bash
# impactimportcheck.sh — LB-H (r10 GitNexus round, PLAN_HARVEST_REPORTS_2026-08-20/r10-gitnexus.md §5):
# `--impact` on a class/module reported CALL reach only. On webpack, `--impact=ChunkGraph` returned 25
# reaching symbols and no trace of the 8 files that `require("./ChunkGraph")` — not the files, and not a
# count saying they were uncounted. The competitor carried them as a first-class `imports` edge class.
#
# Two facts are gated here, because the round's own premise was wrong about the first one:
#
#   1. EXTRACTION — CommonJS `require("./x")` is an include/import directive. Pre-fix it was invisible:
#      `--deps` over webpack's whole 695-file CommonJS `lib/` reported files="0" (ZERO file→file edges),
#      so the import data LB-H wanted to surface did not exist in the graph at all. `--uses` did not have
#      it either. Only ESM `import … from` was captured.
#
#   2. DISCLOSURE — `--impact` emits the importer files as their OWN tier: `importers=` on the root
#      (always, even when 0), `shown_importers=`/`importers_capped=` per pageview.h rule 6 (a SECONDARY
#      listing discloses through its own noun-prefixed pair, never the paging half), and one
#      `<f p="…"/>` row per file (IMPORT-ROW-SHORT, 2026-11-18: it was `<f p="…" lazy="0|1"/>`). reaches= must NOT move: call reach and import reach are
#      two different measurements over two different units and are never summed into one number
#      (CLAUDE.md non-negotiable #3).
#
# FIXTURE test/impactimportfix — lib/Widget.js is imported by SEVEN siblings and CALLED by exactly one:
#   alpha.js, beta.js, gamma.js  `require("./Widget")`, never call it   → import tier only
#   user.js                      `require("./Widget")` + `new Widget()` → BOTH tiers (file vs symbol)
#   delta.js                     ESM `import Widget from "./Widget.js"` → same tier as the requires
#   lazyimporter.js              `require("./Widget")` INSIDE a function body, never at top level →
#                                 import tier, lazy="1" (kParserVer 72, fnbody-require lane)
#   barrel.js                    `get Widget() { return require("./Widget"); }` — a lazy getter NAMED
#                                 "Widget" (same name as the symbol under test), i.e. a def file that is
#                                 ALSO a genuine importer of a DIFFERENT def file → import tier, lazy="1"
#                                 (barrel-exclusion lane, PLAN_HARVEST_REPORTS_2026-08-20/
#                                 barrel-exclusion-lane.md; the webpack lib/index.js `ChunkGraph` shape)
#   orphan.js                    imported by nobody                     → the importers="0" witness
# So the pre-71 binary shows reaches="1" and nothing else; kParserVer 71 (top-level require only) shows
# importers="5" with no lazy="…" attribute at all; kParserVer 72 (fnbody-require lane) added lazyimporter.js
# for importers="6" but — deliberately, per that lane's own fixture comment — dodged the same-named-getter
# collision; the barrel-exclusion fix adds barrel.js on top for importers="7": the six pre-existing rows
# unchanged, plus lib/barrel.js at lazy="1", with lib/Widget.js STILL never listed as its own importer
# (defs="2" — Widget.js's class AND barrel.js's getter both match the unqualified name — but only ONE of
# those two def files, barrel.js, is also a genuine importer of the OTHER).
#
# LB-H's own webpack re-check (r10-gitnexus.md §5) measured `--impact=ChunkGraph` returning importers="…"
# with no trace of lib/index.js — kParserVer 71 fixed the TOP-LEVEL half of that omission (require() as a
# call expression was invisible at ANY depth) and left the function-body half as a disclosed floor
# (ingest.cpp's kJsImportContainers comment, pre-72: "a require inside a function body stays uncaptured").
# webpack's own lib/index.js is a LAZY-GETTER BARREL — every export is `get X() { return require("./X"); }`
# — which is exactly why the floor mattered: the file the round wanted --impact to name was the one shape
# kParserVer 71 could not reach. This gate's `lazyimporter.js` arm is the minimal reproduction of that shape
# (see the file's own header comment for why it avoids the getter's-name == the module's-name collision
# that keeps the REAL lib/index.js off ChunkGraph's importer tier for an orthogonal, undiagnosed reason).
#
# Usage:  bash test/impactimportcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/impactimportcheck.sh
# Exits non-zero on any failure; prints PASS/FAIL per check, ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/impactimportfix"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" impactimportcheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no test/impactimportfix dir — fixture missing"; exit 2; }
cd "$ROOT"
# every scratch dir below is also removed on an early exit or a stop (each arm still removes its own when it ends)
RS=""; RU=""; MD=""; SD=""; LS=""; PH=""
trap 'rm -rf ${RS:+"$RS"} ${RU:+"$RU"} ${MD:+"$MD"} ${SD:+"$SD"} ${LS:+"$LS"} ${PH:+"$PH"}' EXIT

echo "impactimportcheck: BIN=$BIN  CORPUS=test/impactimportfix"

# ── #0 PRESENCE GUARDS (CONTRIBUTING §2, "a gate that cannot observe what it asserts") ─────────────────
# Every assertion below is about files that must literally spell a require/import of ./Widget. If the
# fixture ever loses them the gate would pass by measuring nothing, so assert the fixture first.
req_n="$( grep -lE 'require\("\./Widget"\)' "$FIX"/lib/*.js 2>/dev/null | wc -l | tr -d ' ' )"
esm_n="$( grep -lE 'import Widget from "\./Widget\.js"' "$FIX"/lib/*.js 2>/dev/null | wc -l | tr -d ' ' )"
{ [ "$req_n" = 6 ] && [ "$esm_n" = 1 ]; } \
    && ok "fixture guard: 6 CommonJS require sites + 1 ESM import site of ./Widget on disk" \
    || no "fixture guard: expected 6 require + 1 ESM importer of ./Widget, found $req_n + $esm_n"
grep -q 'new Widget(' "$FIX/lib/user.js" \
    && ok "fixture guard: user.js is the one importer that also CALLS Widget" \
    || no "fixture guard: user.js no longer constructs Widget — the two-tier case is inert"
# lazyimporter.js's require sits INSIDE lazyBuild()'s body, never at the top level — the presence guard a
# gate that "cannot observe what it asserts" needs (CONTRIBUTING §2): assert the require is NOT a top-level
# statement before trusting any lazy="…" assertion built on it.
grep -qE '^\s*const\s+Widget\s*=\s*require\("\./Widget"\);' "$FIX/lib/lazyimporter.js" \
    && no "fixture guard: lazyimporter.js's require is at the TOP LEVEL — the lazy arm below is inert" \
    || ok "fixture guard: lazyimporter.js's require is not a top-level statement"
grep -qE '^\s*cachedWidget = require\("\./Widget"\);\s*$' "$FIX/lib/lazyimporter.js" \
    && ok "fixture guard: lazyimporter.js's require sits on its own line inside lazyBuild()'s body" \
    || no "fixture guard: lazyimporter.js drifted — the lazy arm below cannot trust its shape"
# barrel.js's getter must be literally named "Widget" (the same-named-symbol-definition half of the bug)
# AND its require must sit inside that getter's body, never at the top level (the genuine-import half).
grep -qE '^\s*get Widget\(\)' "$FIX/lib/barrel.js" \
    && ok "fixture guard: barrel.js defines a getter literally named Widget" \
    || no "fixture guard: barrel.js's getter is not named Widget — the same-named-def half is inert"
grep -qE '^\s*const\s+Widget\s*=\s*require\("\./Widget"\);' "$FIX/lib/barrel.js" \
    && no "fixture guard: barrel.js's require is at the TOP LEVEL — the getter-body arm below is inert" \
    || ok "fixture guard: barrel.js's require is not a top-level statement"
grep -qE '^\s*return require\("\./Widget"\);\s*$' "$FIX/lib/barrel.js" \
    && ok "fixture guard: barrel.js's require sits on its own line inside the getter's body" \
    || no "fixture guard: barrel.js drifted — the barrel arm below cannot trust its shape"

i(){ perl -e 'alarm 30; exec @ARGV' "$BIN" "$FIX" --impact="$1" --no-cache "${@:2}" 2>/dev/null; }
# The legend now SPELLS the row shape (`<f p="…"/>`), so a naive grep for a row matches the
# documentation of the row. Every row-level assertion runs against the ELEMENT, not the whole document.
body(){ printf '%s' "$1" | sed 's/^.*<impact /<impact /'; }
attr(){ printf '%s' "$2" | grep -oE "(^|[^_a-z])$1=\"[^\"]*\"" | head -1 | grep -oE '"[^"]*"' | tr -d '"'; }

OUT_W="$( i Widget )"

# ── #1 EXTRACTION: `require("./x")` is a file→file dependency edge, top-level OR function-body ─────────
# The fixture is seven importers of one module; pre-71 the whole dependency graph over it was empty.
# L1 (2026-09-19): the CLI default legend is compact, whose root tag leads with schema=; #1 pins `<deps files=`, and #6/#8
# read the FULL legend's prose — those three documents ask for the full legend.
DEPS="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$FIX" --deps --no-cache --legend=full 2>/dev/null )"
DEPS_FILES="$( printf '%s' "$DEPS" | grep -oE '<deps files="[0-9]+"' | grep -oE '[0-9]+' )"
[ "${DEPS_FILES:-0}" -ge 7 ] \
    && ok "--deps sees the require() edges: files=$DEPS_FILES (>=7 importers with a dependency edge)" \
    || no "--deps files=${DEPS_FILES:-unset} — require(\"./Widget\") is not producing an include edge"

# ── #2 the import tier exists, is complete, and is COUNTED SEPARATELY ─────────────────────────────────
IMPORTERS="$( attr importers "$OUT_W" )"
REACHES="$(   attr reaches   "$OUT_W" )"
[ "$IMPORTERS" = 7 ] \
    && ok "--impact=Widget: importers=7 (alpha, beta, gamma, user, delta, lazyimporter, barrel — one tier)" \
    || no "--impact=Widget: importers='$IMPORTERS', expected 7"
[ "$REACHES" = 1 ] \
    && ok "--impact=Widget: reaches=1 — CALL reach is unchanged, the two reach kinds are never summed" \
    || no "--impact=Widget: reaches='$REACHES', expected 1 (import reach must not leak into it)"

for f in alpha beta gamma user delta; do
    body "$OUT_W" | grep -qE "<f p=\"lib/$f\.js\"/>" \
        && ok "--impact=Widget: import-tier row for lib/$f.js, no lazy= (top-level require/import)" \
        || no "--impact=Widget: missing <f p=\"lib/$f.js\"/>"
done
# ── #2b kParserVer 72: the FUNCTION-BODY require gets its own row, marked lazy="1" ──────────────────────
body "$OUT_W" | grep -qE '<f p="lib/lazyimporter\.js" lazy="1"/>' \
    && ok "--impact=Widget: import-tier row for lib/lazyimporter.js, lazy=\"1\" (function-body require)" \
    || no "--impact=Widget: missing <f p=\"lib/lazyimporter.js\" lazy=\"1\"/> — the lazy require was not captured, or not marked lazy"
body "$OUT_W" | grep -qE '<f p="lib/Widget\.js"' \
    && no "--impact=Widget: the DEFINING file is listed as its own importer" \
    || ok "--impact=Widget: the defining file is not listed as an importer of itself"
# ── #2c barrel-exclusion lane: a def file (defines a getter named Widget) that ALSO genuinely imports a
# DIFFERENT def file (the real Widget.js) must still appear as an importer — the red-first case this lane
# fixes. defs="2" confirms the resolver treated barrel.js's getter as a second definition of "Widget" (the
# condition that used to trigger the wholesale exclusion); the row below confirms it is no longer excluded.
DEFS="$( attr defs "$OUT_W" )"
[ "$DEFS" = 2 ] \
    && ok "--impact=Widget: defs=2 — Widget.js's class AND barrel.js's getter both match the unqualified name" \
    || no "--impact=Widget: defs='$DEFS', expected 2 (barrel.js's getter no longer resolves as a same-named def — fixture drifted)"
body "$OUT_W" | grep -qE '<f p="lib/barrel\.js" lazy="1"/>' \
    && ok "--impact=Widget: import-tier row for lib/barrel.js, lazy=\"1\" — a same-named-def file that also imports the OTHER def file" \
    || no "--impact=Widget: missing <f p=\"lib/barrel.js\" lazy=\"1\"/> — the barrel-getter-named-after-reexport misfire is back"
# ── #2d no double-count: barrel.js earns exactly ONE row, not two (once as "importer", once for its own def) ─
BARREL_ROWS="$( body "$OUT_W" | grep -oE '<f p="lib/barrel\.js"[^/]*/>' | wc -l | tr -d ' ' )"
[ "$BARREL_ROWS" = 1 ] \
    && ok "--impact=Widget: lib/barrel.js appears exactly once in the import tier (no double-count)" \
    || no "--impact=Widget: lib/barrel.js appears $BARREL_ROWS times in the import tier, expected 1"

# ── #3 the two tiers stay distinct in the ROW space too ───────────────────────────────────────────────
# user.js is in both: as the SYMBOL `build` in the call-reach rows, as the FILE in the import rows. The
# symbol-row count must still equal shown=, i.e. no <f> row was counted into the primary listing.
S_ROWS="$( body "$OUT_W" | grep -oE '<s t=' | wc -l | tr -d ' ' )"
SHOWN="$( attr shown "$OUT_W" )"
{ [ "$S_ROWS" = "$SHOWN" ] && [ "$S_ROWS" = 1 ]; } \
    && ok "--impact=Widget: shown=1 and exactly 1 <s> row — import rows are outside the paged listing" \
    || no "--impact=Widget: <s> rows=$S_ROWS vs shown=$SHOWN (expected 1 and 1)"
# 0.6.5: the listing's first row states its hop depth (d="1": build calls Widget directly) — test/impactdepthcheck.sh.
# attrib-multidef: Widget names several definitions, so the row also says which one it depends on (of_def=, defattrib.h)
printf '%s' "$OUT_W" | grep -qE '<s t="fn" n="build" p="lib/user\.js:7" d="1"( of_def="[^"]*")?/>' \
    && ok "--impact=Widget: user.js appears as the SYMBOL build in the call tier" \
    || no "--impact=Widget: the call-reach row for build (lib/user.js:7) is gone"

# ── #4 pageview.h rule 6: a secondary listing discloses shown_<noun>=/<noun>_capped=, always paired ────
SI="$( attr shown_importers "$OUT_W" )"
IC="$( attr importers_capped "$OUT_W" )"
{ [ "$SI" = 7 ] && [ "$IC" = 0 ]; } \
    && ok "--impact=Widget: shown_importers=7 importers_capped=0 (complete listing, pair always emitted)" \
    || no "--impact=Widget: shown_importers='$SI' importers_capped='$IC', expected 7 and 0"

# ── #5 an EMPTY import tier is a measurement, not a missing attribute ─────────────────────────────────
OUT_O="$( i lonely --legend=full )"
{ [ "$( attr importers "$OUT_O" )" = 0 ] && [ "$( attr shown_importers "$OUT_O" )" = 0 ] \
    && [ "$( attr importers_capped "$OUT_O" )" = 0 ]; } \
    && ok "--impact=lonely: importers=0 shown_importers=0 importers_capped=0 (nobody imports orphan.js)" \
    || no "--impact=lonely: the zero case must still emit all three attributes — got: $( printf '%s' "$OUT_O" | grep -oE '<impact [^>]*>' )"
body "$OUT_O" | grep -qE '<f p="' \
    && no "--impact=lonely: emitted an import row for a file nothing imports" \
    || ok "--impact=lonely: no import rows"

# ── #6 the legend names the tier IN BAND (G4/honesty: the reader must not need --help) ────────────────
# Asserted on the ZERO-importer output on purpose: that run emits no <f> row at all, so a `<f p="…"/>`
# anywhere in it can only have come from the legend. A legend check on OUT_W would pass off the rows.
{ printf '%s' "$OUT_O" | grep -qF '<f p="…"/> rows after the symbol rows' \
    && printf '%s' "$OUT_O" | grep -q 'not call reach'; } \
    && ok "legend: the import tier is described in band, and says it is not call reach" \
    || no "legend: --impact's doc comment does not describe the import tier as a separate, weaker reach"

# ── #7 JSON dialect carries the same facts under the same names (§A3a: ONE keyset) ────────────────────
JS_OUT="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$FIX" --impact=Widget --json --no-cache 2>/dev/null )"
{ printf '%s' "$JS_OUT" | grep -q '"importers":7' \
    && printf '%s' "$JS_OUT" | grep -q '"shown_importers":7' \
    && printf '%s' "$JS_OUT" | grep -q '"importers_capped":false' \
    && printf '%s' "$JS_OUT" | grep -q '"reaches":1' \
    && printf '%s' "$JS_OUT" | grep -q '"import_reach":\[' \
    && printf '%s' "$JS_OUT" | grep -q '{"via":"import","p":"lib/alpha.js","lazy":false}'; } \
    && ok "--json: importers/shown_importers/importers_capped/import_reach mirror the XML attrs" \
    || no "--json: the import tier is missing or renamed — got: $( printf '%s' "$JS_OUT" | head -c 400 )"
# ── #7b kParserVer 72: the JSON dialect's per-row lazy carries JSON booleans, not XML's "0"/"1" ─────────
printf '%s' "$JS_OUT" | grep -q '{"via":"import","p":"lib/lazyimporter.js","lazy":true}' \
    && ok "--json: lazyimporter.js's row carries \"lazy\":true" \
    || no "--json: lazyimporter.js's row missing or not \"lazy\":true — got: $( printf '%s' "$JS_OUT" | grep -oE '\{"via":"import"[^}]*\}' )"
# ── #7c barrel-exclusion lane: the JSON dialect must not diverge from XML on the barrel row either ──────
printf '%s' "$JS_OUT" | grep -q '{"via":"import","p":"lib/barrel.js","lazy":true}' \
    && ok "--json: barrel.js's row carries \"lazy\":true" \
    || no "--json: barrel.js's row missing or not \"lazy\":true — got: $( printf '%s' "$JS_OUT" | grep -oE '\{"via":"import"[^}]*\}' )"
if command -v python3 >/dev/null 2>&1; then
    printf '%s' "$JS_OUT" | python3 -c 'import json,sys; json.load(sys.stdin)' 2>/dev/null \
        && ok "--json: parses as JSON" || no "--json: invalid JSON"
fi

# ── #8 --format=columnar discloses the COUNT (its row form is the symbol table only) ──────────────────
COL="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$FIX" --impact=Widget --format=columnar --no-cache --legend=full 2>/dev/null )"
[ "$( attr importers "$COL" )" = 7 ] \
    && ok "--format=columnar: importers=7 on the root (count disclosed even where rows are not emitted)" \
    || no "--format=columnar: importers= missing from the columnar root"
printf '%s' "$COL" | grep -q 'import-tier rows are not emitted in this form' \
    && ok "--format=columnar: the legend says the count is there and the rows are not" \
    || no "--format=columnar: nothing in band explains that the import ROWS are absent in this form"
body "$COL" | grep -q '<f p="' \
    && no "--format=columnar: emitted <f> rows the columnar legend says are absent" \
    || ok "--format=columnar: no <f> rows, as the legend states"

# ── #8b the MCP twin carries the tier too (the §B4 echo-site class: a marker landing on one surface) ──
MCP_OUT="$( printf '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{}}\n{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"impact","arguments":{"path":"%s","symbol":"Widget"}}}\n' "$FIX" \
            | perl -e 'alarm 60; exec @ARGV' "$BIN" --mcp 2>/dev/null | tail -1 )"
{ printf '%s' "$MCP_OUT" | grep -q 'importers=\\"7\\"' \
    && printf '%s' "$MCP_OUT" | grep -q 'shown_importers=\\"7\\"' \
    && printf '%s' "$MCP_OUT" | grep -q 'importers_capped=\\"0\\"' \
    && printf '%s' "$MCP_OUT" | grep -q 'p=\\"lib/alpha.js\\"' \
    && printf '%s' "$MCP_OUT" | grep -q 'p=\\"lib/lazyimporter.js\\" lazy=\\"1\\"' \
    && printf '%s' "$MCP_OUT" | grep -q 'p=\\"lib/barrel.js\\" lazy=\\"1\\"'; } \
    && ok "MCP impact verb: same importers=/shown_importers=/importers_capped=/lazy= and the same rows" \
    || no "MCP impact verb diverges from the CLI on the import tier — got: $( printf '%s' "$MCP_OUT" | head -c 400 )"

# ── #9 the cap is a DEFAULT that discloses, measured on this repo (src/model.h has 60+ includers) ─────
OUT_CAP="$( perl -e 'alarm 60; exec @ARGV' "$BIN" "$ROOT" --impact=IngestResult 2>/dev/null )"
CAP_N="$( attr importers "$OUT_CAP" )"
CAP_S="$( attr shown_importers "$OUT_CAP" )"
CAP_C="$( attr importers_capped "$OUT_CAP" )"
if [ -n "$CAP_N" ] && [ "$CAP_N" -gt 40 ]; then
    { [ "$CAP_S" = 40 ] && [ "$CAP_C" = 1 ]; } \
        && ok "cap: importers=$CAP_N over 40 → shown_importers=40 importers_capped=1 (default, disclosed)" \
        || no "cap: importers=$CAP_N but shown_importers=$CAP_S importers_capped=$CAP_C (expected 40 / 1)"
    ROWS_CAP="$( body "$OUT_CAP" | grep -oE '<f p="' | wc -l | tr -d ' ' )"
    if [ "$ROWS_CAP" = 40 ]; then ok "cap: exactly 40 import rows printed"; else no "cap: printed $ROWS_CAP import rows, expected 40"; fi
else
    no "cap arm inert: --impact=IngestResult on this repo reported importers='$CAP_N', so the >40 case was never exercised"
fi

# ── #9b RANK BEFORE THE CAP + --limit REACH (cut-fix C, 2026-09-23) ─────────────────────────────────────
# The tier used to sort by path and cut at 40, and --limit could not reach it, so on a >40 tier the files that
# survived were the alphabetically-first ones and the rest were one guess away. Now the most-imported importers
# lead (each file's own importer count), and --limit sizes the tier like the symbol rows. The sandbox makes path
# order and relevance disagree: 45 leaf importers pkg/a_NN.py (nobody imports them) sort before 3 pkg/z_N.py,
# each imported by 4 other files. RED on 60b65f02 (the three arms below); GREEN on cut-fix C.
# lane lean-trio (idea #6): 60 unrelated importers (pkg/x_NN.py, importing pkg/other.py) keep hub.py BELOW the umbrella
# line (imported by fewer than half the files that import anything), so these arms keep their premise; arm #9e builds the
# same sandbox WITHOUT them, where hub.py is an umbrella and the tier becomes a count.
mkhub(){ # $1 dir  $2 extra unrelated importers
mkdir -p "$1/pkg"
python3 - "$1" "$2" <<'PY'
import os, sys
d = os.path.join( sys.argv[1], "pkg" )
open( os.path.join( d, "other.py" ), "w" ).write( "def otherFn( x ):\n    return x\n" )
for k in range( int( sys.argv[2] ) ):
    open( os.path.join( d, "x_%02d.py" % k ), "w" ).write( "from pkg.other import otherFn\n\ndef use_x_%02d( ):\n    return otherFn( %d )\n" % ( k, k ) )
open( os.path.join( d, "__init__.py" ), "w" ).write( "" )
open( os.path.join( d, "hub.py" ), "w" ).write( "def importHubFn( x ):\n    return x\n" )
for i in range( 45 ):
    open( os.path.join( d, "a_%02d.py" % i ), "w" ).write( "from pkg.hub import importHubFn\n\ndef use_a_%02d( ):\n    return importHubFn( %d )\n" % ( i, i ) )
for i in range( 3 ):
    open( os.path.join( d, "z_%d.py" % i ), "w" ).write( "from pkg.hub import importHubFn\n\ndef use_z_%d( ):\n    return importHubFn( %d )\n" % ( i, i ) )
for j in range( 4 ):
    open( os.path.join( d, "d_%d.py" % j ), "w" ).write( "".join( "from pkg.z_%d import use_z_%d\n" % ( i, i ) for i in range( 3 ) ) )
PY
}
RS="$( mktemp -d )"
mkhub "$RS" 60
ri(){ perl -e 'alarm 30; exec @ARGV' "$BIN" "$RS" --impact=importHubFn --no-cache "$@" 2>/dev/null; }
R_DEF="$( ri )"
R_ALL="$( ri --limit=100 )"
zRows(){ body "$1" | grep -oE '<f p="pkg/z_[0-9]\.py"' | wc -l | tr -d ' '; }
{ [ "$( attr importers "$R_DEF" )" = 48 ] && [ "$( attr shown_importers "$R_DEF" )" = 40 ] && [ "$( attr importers_capped "$R_DEF" )" = 1 ]; } \
    && ok "rank: presence guard — importers=48 over the 40 cap, shown_importers=40 importers_capped=1" \
    || no "rank: fixture broken — importers=$( attr importers "$R_DEF" ) shown_importers=$( attr shown_importers "$R_DEF" )"
[ "$( zRows "$R_DEF" )" = 3 ] \
    && ok "rank: the default 40-file page keeps all 3 most-imported importers (they sort LAST by path)" \
    || no "rank: the default page kept $( zRows "$R_DEF" ) of the 3 most-imported importers — the cap cut the head"
body "$R_DEF" | grep -oE '<f p="[^"]*"' | head -3 | grep -c 'pkg/z_' | grep -qx 3 \
    && ok "rank: the most-imported importers lead the tier" \
    || no "rank: the tier does not lead with the most-imported files: $( body "$R_DEF" | grep -oE '<f p="[^"]*"' | head -1 )"
{ [ "$( attr shown_importers "$R_ALL" )" = 48 ] && [ "$( attr importers_capped "$R_ALL" )" = 0 ] \
  && [ "$( body "$R_ALL" | grep -oE '<f p="' | wc -l | tr -d ' ' )" = 48 ]; } \
    && ok "reach: --limit=100 serves the whole 48-file tier (shown_importers=48 importers_capped=0) — the cut is one known call away" \
    || no "reach: --limit=100 left the tier at shown_importers=$( attr shown_importers "$R_ALL" ) — --limit cannot reach it"
# ── #9e UMBRELLA (lane lean-trio, idea #6): the same hub with no unrelated importers — imported by 48 of the 52 files
# that import anything — is an umbrella: its importers are a COUNT (shown_importers=0, importers_umbrella=1), the cut
# names its call, and an explicit --limit still lists the rows. RED on main 0852bc0f: 40 rows, no importers_umbrella=.
RU="$( mktemp -d )"
mkhub "$RU" 0
U_DEF="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$RU" --impact=importHubFn --no-cache 2>/dev/null )"
U_ALL="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$RU" --impact=importHubFn --no-cache --limit=100 2>/dev/null )"
{ [ "$( attr importers "$U_DEF" )" = 48 ] && [ "$( attr shown_importers "$U_DEF" )" = 0 ] && [ "$( attr importers_umbrella "$U_DEF" )" = 1 ] \
  && [ "$( attr importers_next "$U_DEF" )" = "--impact=importHubFn --limit=48" ] && [ "$( body "$U_DEF" | grep -c '<f p="' )" = 0 ]; } \
    && ok "umbrella: importers=48 is a count (shown_importers=0 importers_umbrella=1), importers_next= names the listing call" \
    || no "umbrella: expected a counted tier; got importers=$( attr importers "$U_DEF" ) shown_importers=$( attr shown_importers "$U_DEF" ) umbrella=$( attr importers_umbrella "$U_DEF" )"
[ "$( body "$U_ALL" | grep -oE '<f p="' | wc -l | tr -d ' ' )" = 48 ] \
    && ok "umbrella: an explicit --limit=100 lists all 48 importer rows" \
    || no "umbrella: --limit=100 did not list the 48 rows"
[ -z "$( attr importers_umbrella "$R_DEF" )" ] \
    && ok "umbrella: a hub imported by under half the importing files is not one (no importers_umbrella=)" \
    || no "umbrella: the 60-extra sandbox was called an umbrella"
rm -rf "$RU"
# ── #9f FILE ROLLUP (lane lean-trio, idea #6): beside a CUT symbol window, <files files= shown_files= files_capped=>
# rolls the WHOLE reach set up by file before the symbol rows: files= counts every reaching file, the default page lists
# 20 rf rows with files_next= when cut, and pasting files_next= names every file (as rf rows while the symbol window is
# still cut, as the symbol rows' own p= once it is not). An UNCUT symbol window carries no rollup: its rows already name
# every file. Noun-prefixed counts only, so the root's bare shown=/capped= stay the only ones (emittertruthcheck reads
# the last shown= on the line). RED on main 0852bc0f: no <files> element.
F_ROOT="$( body "$R_DEF" | grep -o '<files [^>]*>' | head -1 )"
F_N="$( attr files "$F_ROOT" )"; F_SH="$( attr shown_files "$F_ROOT" )"
F_DEF="$( body "$R_DEF" | grep -o '<rf ' | wc -l | tr -d ' ' )"
if [ "$( attr capped "$R_DEF" )" = 1 ] && [ -n "$F_N" ] && [ "$F_N" -gt 20 ] && [ "$F_SH" = 20 ] && [ "$F_DEF" = 20 ] \
   && [ "$( attr files_capped "$F_ROOT" )" = 1 ] && [ "$( attr files_next "$F_ROOT" )" = "--impact=importHubFn --limit=$F_N" ] \
   && ! printf '%s' "$F_ROOT" | grep -qE ' (shown|capped|n)="'; then
    ok "rollup: a cut window opens with <files files=$F_N shown_files=20 files_capped=1> and files_next= names the listing call"
else
    no "rollup: expected <files files>20 shown_files=20 files_capped=1 files_next=> beside a cut window; got '$F_ROOT' with $F_DEF rf rows"
fi
R_FN="$( ri --limit="${F_N:-0}" )"
if [ "$( attr capped "$R_FN" )" = 1 ]; then
    F_PASTE="$( body "$R_FN" | grep -o '<rf ' | wc -l | tr -d ' ' )"
else
    F_PASTE="$( body "$R_FN" | grep -oE '<s [^>]*p="[^":]*' | sed 's/.*p="//' | sort -u | wc -l | tr -d ' ' )"
fi
[ -n "$F_N" ] && [ "$F_PASTE" = "$F_N" ] \
    && ok "rollup: pasting files_next= names all $F_N files" \
    || no "rollup: pasting files_next= named $F_PASTE files (want ${F_N:-?})"
body "$R_DEF" | grep -o '<rf [^>]*>' | head -1 | grep -qE 'syms="[0-9]+" d="1"' \
    && ok "rollup: the first rf row is a depth-1 file (ordered by d= first)" \
    || no "rollup: the first rf row is not depth 1: $( body "$R_DEF" | grep -o '<rf [^>]*>' | head -1 )"
[ "$( body "$R_DEF" | sed 's/<s t=.*//' | grep -c '<files ' )" = 1 ] \
    && ok "rollup: the files element precedes the symbol rows" \
    || no "rollup: the files element does not precede the symbol rows"
{ [ "$( attr capped "$R_ALL" )" = 0 ] && ! body "$R_ALL" | grep -q '<files '; } \
    && ok "rollup: an uncut symbol window (--limit=100) carries no files element" \
    || no "rollup: --limit=100 capped=$( attr capped "$R_ALL" ), files element present=$( body "$R_ALL" | grep -c '<files ' )"
ri --json | grep -qE '"files":\{"files":[0-9]+,"shown_files":20,"files_capped":true,"files_next":"--impact=importHubFn --limit=' \
    && ok "rollup: the --json dialect carries the same rollup object" \
    || no "rollup: --json lacks the files object beside a cut window"
# the ABSENCE is read only off a run that succeeded and printed its rows (checklist 14; rv-lean-trio nit a): a crash or an
# empty answer must not read as "no files object"
R_ALLJ="$( ri --limit=100 --json )"; rcAllJ=$?
if [ "$rcAllJ" != 0 ] || ! printf '%s' "$R_ALLJ" | grep -q '"of":"importHubFn"'; then
    no "rollup: --impact --limit=100 --json did not answer (rc=$rcAllJ) — the absence arm has no document to read"
elif printf '%s' "$R_ALLJ" | grep -q '"files":{'; then
    no "rollup: --json carries a files object beside an uncut window"
else
    ok "rollup: --json carries no files object beside an uncut window"
fi

# ── #9g MULTI-DEFINITION FOLD KEEPS THE HEDGE (fix27; round-4 textual `--impact=arrange`) ────────────────────────────
# A bare selector matching SEVERAL definitions (a method Widget.arrange AND a free function arrange) reaches the
# dependants of all of them; the symbol rows say via="name" where a row is reached only through a name-only edge (maybe a
# namesake's dependant). The #9f rollup folded those rows into plain <rf p= syms= d=/> rows, so a file whose every reached
# symbol was hedged read as a dependant of the asked symbol. Now, on a multi-definition selector only, an rf row whose
# reached symbols are ALL hedged carries via="name", a mixed file by_name=K, an all-proven file neither. Near misses: the
# same corpus with ONE definition (the free function's file removed) and a qualified selector fold exactly as before (no
# hedge attribute). Python, TypeScript and Go each. RED on e07f8f33 (train 27): no rf row carries via=/by_name=.
# Shape per language: 45 files o_NN calling o.arrange() on an untyped/interface receiver (name-only edges, so the window is
# cut at 40), mixed.* with one proven call and one name-only call, a_proven.* (py/go: a proven call to the free function).
mkmulti(){ # $1 dir  $2 lang (py|ts|go)  $3 1 = also write the free function's file (two definitions)  $4 closed = Go's
           # Arranger without its out-of-tree fmt.Stringer embed (a CLOSED method set: its calls are proven dispatch)
python3 - "$1" "$2" "$3" "${4:-open}" <<'PY'
import os, sys
d, lang, two, closed = sys.argv[1], sys.argv[2], sys.argv[3] == "1", sys.argv[4] == "closed"
w = lambda n, t: open( os.path.join( d, n ), "w" ).write( t )
if lang == "py":
    os.makedirs( os.path.join( d, "pkg" ) ); d = os.path.join( d, "pkg" ); w( "__init__.py", "" )
    w( "widget.py", "class Widget:\n    def arrange(self, n):\n        return n\n" )
    if two: w( "arr.py", "def arrange(n):\n    return n\n" )
    for k in range( 45 ): w( "o_%02d.py" % k, "def use_o_%02d(o):\n    return o.arrange(%d)\n" % ( k, k ) )
    if two:
        w( "mixed.py", "from pkg.arr import arrange\n\ndef proven_m():\n    return arrange(2)\n\ndef named_m(o):\n    return o.arrange(3)\n" )
        w( "a_proven.py", "from pkg.arr import arrange\n\ndef proven_a():\n    return arrange(4)\n" )
elif lang == "ts":
    os.makedirs( os.path.join( d, "src" ) ); d = os.path.join( d, "src" )
    w( "widget.ts", "export class Widget {\n  arrange(n: number): number { return n; }\n}\n" )
    if two: w( "arr.ts", "export function arrange(n: number): number { return n; }\n" )
    for k in range( 45 ): w( "o_%02d.ts" % k, "export function useO%02d(o: any): number { return o.arrange(%d); }\n" % ( k, k ) )
    w( "mixed.ts", "import { Widget } from \"./widget\";\nexport function provenM(): number { return new Widget().arrange(2); }\n"
                   "export function namedM(o: any): number { return o.arrange(3); }\n" )
else:
    w( "go.mod", "module example.com/m\n\ngo 1.21\n" )
    # the interface's method is a definition too, so the single-definition corpus has no interface: its receivers are *Widget
    w( "widget.go", "package m\n\ntype Widget struct{}\n\nfunc (w *Widget) Arrange(n int) int { return n }\n\nfunc (w *Widget) String() string { return \"w\" }\n" )
    if two:
        # Arranger embeds fmt.Stringer (outside the tree): its method set is OPEN, so o.Arrange() stays a name-only edge
        # (GO-DISPATCH); the closed variant drops the embed and the same calls are proven dispatch edges
        w( "iface.go", "package m\n\ntype Arranger interface{ Arrange(int) int }\n" if closed else
                       "package m\n\nimport \"fmt\"\n\ntype Arranger interface {\n\tArrange(int) int\n\tfmt.Stringer\n}\n" )
        w( "arr.go", "package m\n\nfunc Arrange(n int) int { return n }\n" )
    for k in range( 45 ): w( "o_%02d.go" % k, "package m\n\nfunc UseO%02d(o %s) int { return o.Arrange(%d) }\n" % ( k, "Arranger" if two else "*Widget", k ) )
    if two:
        w( "mixed.go", "package m\n\nfunc ProvenM() int { return Arrange(2) }\n\nfunc NamedM(o Arranger) int { return o.Arrange(3) }\n" )
        w( "a_proven.go", "package m\n\nfunc ProvenA() int { return Arrange(4) }\n" )
PY
}
rfrow(){ body "$1" | grep -oE "<rf p=\"[^\"]*/?$2\"[^>]*>" | head -1; }
for LG in py ts go; do
    # Q: the qualified spelling each language's resolver takes (Owner.name for Python; file:name for TS and Go)
    case $LG in py) SY=arrange; Q=Widget.arrange; PD=pkg/;; ts) SY=arrange; Q=widget.ts:arrange; PD=src/;; go) SY=Arrange; Q=widget.go:Arrange; PD=;; esac
    MD="$( mktemp -d )"; SD="$( mktemp -d )"
    mkmulti "$MD" $LG 1; mkmulti "$SD" $LG 0
    M_OUT="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$MD" --impact=$SY --no-cache --legend=full 2>/dev/null )"; rcM=$?
    S_OUT="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$SD" --impact=$SY --no-cache --legend=full 2>/dev/null )"; rcS=$?
    Q_OUT="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$MD" --impact=$Q --no-cache --legend=full 2>/dev/null )"; rcQ=$?
    M_DEFS="$( attr defs "$M_OUT" )"; S_DEFS="$( attr defs "$S_OUT" )"; Q_DEFS="$( attr defs "$Q_OUT" )"
    # presence guards: each document answered, the multi corpus matched >1 definition and cut its window, its o_ rows are
    # hedged as SYMBOL rows (the fact the fold must keep), and the single/qualified near misses matched exactly one
    if [ "$rcM" = 0 ] && [ -n "$M_DEFS" ] && [ "$M_DEFS" -gt 1 ] && [ "$( attr capped "$M_OUT" )" = 1 ] \
       && body "$M_OUT" | grep -qE '<s [^>]*p="'"$PD"'o_[0-9]+\.[a-z]+:[0-9]+"[^>]* via="name"' \
       && [ "$rcS" = 0 ] && [ "$S_DEFS" = 1 ] && [ "$( attr capped "$S_OUT" )" = 1 ] && [ "$rcQ" = 0 ] && [ "$Q_DEFS" = 1 ]; then
        ok "multidef $LG: guard — defs=$M_DEFS cut window with via=name o_ symbol rows; single-def and $Q near misses defs=1"
    else
        no "multidef $LG: premise broken — rc=$rcM/$rcS/$rcQ defs=$M_DEFS/$S_DEFS/$Q_DEFS capped=$( attr capped "$M_OUT" )/$( attr capped "$S_OUT" )"
    fi
    # the single-definition near miss can only catch a hedge applied regardless of defs= if ITS symbol rows are hedged too
    # (Python, TS: untyped receivers; Go's *Widget receivers bind proven, so its arm is the plain fold only)
    if [ $LG = go ] || body "$S_OUT" | grep -qE '<s [^>]* via="name"'; then
        ok "multidef $LG: single-definition near miss premise (py/ts: its symbol rows carry via=name)"
    else
        no "multidef $LG: the single-definition corpus has no via=name symbol row — its near-miss arm is inert"
    fi
    O_RF="$( rfrow "$M_OUT" 'o_00\.[a-z]+' )"; X_RF="$( rfrow "$M_OUT" 'mixed\.[a-z]+' )"
    # attrib-multidef: the row's of_def= (which definitions its symbols depend on) rides after the fix27 hedge
    printf '%s' "$O_RF" | grep -qE 'syms="1" d="1" via="name"( of_def="[^"]*")?/>' \
        && ok "multidef $LG: an all-by-name file keeps the hedge: $O_RF" \
        || no "multidef $LG: the o_00 rf row lost the symbol rows' via=\"name\": '$O_RF'"
    { printf '%s' "$X_RF" | grep -qE 'syms="2" d="1" by_name="1"( of_def="[^"]*")?/>' && ! printf '%s' "$X_RF" | grep -q 'via='; } \
        && ok "multidef $LG: a mixed file counts its hedged symbols: $X_RF" \
        || no "multidef $LG: the mixed rf row: '$X_RF' (want syms=2 by_name=1, no via=)"
    if [ $LG != ts ]; then
        P_RF="$( rfrow "$M_OUT" 'a_proven\.[a-z]+' )"
        { [ -n "$P_RF" ] && ! printf '%s' "$P_RF" | grep -qE 'via=|by_name='; } \
            && ok "multidef $LG: an all-proven file stays plain: $P_RF" \
            || no "multidef $LG: the all-proven rf row: '$P_RF' (want present, no via=/by_name=)"
    fi
    printf '%s' "$M_OUT" | grep -qF 'rf via="name": of= matched several definitions' \
        && ok "multidef $LG: the rf hedge sentence rides with the hedged rows" \
        || no "multidef $LG: legend lacks the rf via=/by_name= sentence"
    perl -e 'alarm 30; exec @ARGV' "$BIN" "$MD" --impact=$SY --no-cache --json 2>/dev/null | grep -qE '"syms":1,"d":1,"via":"name"(,"of_def":\[[^]]*\])?\}' \
        && ok "multidef $LG: --json carries the same hedge" \
        || no "multidef $LG: --json rollup rows lack \"via\":\"name\""
    for NM in single qualified; do
        [ $NM = single ] && NO="$S_OUT" || NO="$Q_OUT"
        NRF="$( body "$NO" | grep -o '<rf [^>]*>' | wc -l | tr -d ' ' )"
        { [ "$NRF" -gt 0 ] && ! body "$NO" | grep -oE '<rf [^>]*>' | grep -qE 'via=|by_name=' && ! printf '%s' "$NO" | grep -qF 'rf via="name"'; } \
            && ok "multidef $LG: $NM-definition near miss folds as before ($NRF rf rows, no hedge, no sentence)" \
            || no "multidef $LG: $NM-definition near miss: $NRF rf rows, hedge or sentence present"
    done
    if command -v xmllint >/dev/null 2>&1; then
        if printf '%s' "$M_OUT" | xmllint --noout - 2>/dev/null; then
            ok "multidef $LG: well-formed with the hedge sentence (--legend=full)"
        else
            no "multidef $LG: malformed XML"
        fi
    fi
    [ $LG = py ] && {
        MCP_M="$( printf '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{}}\n{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"impact","arguments":{"path":"%s","symbol":"arrange"}}}\n' "$MD" \
                  | perl -e 'alarm 60; exec @ARGV' "$BIN" --mcp 2>/dev/null | tail -1 )"
        printf '%s' "$MCP_M" | grep -qE 'syms=\\"1\\" d=\\"1\\" via=\\"name\\"( of_def=\\"[^\\]*\\")?/>' && printf '%s' "$MCP_M" | grep -qF 'by_name=\"1\"' \
            && ok "multidef py: the MCP impact twin keeps the same hedge" \
            || no "multidef py: MCP impact rollup rows lack via=/by_name="
    }
    rm -rf "$MD" "$SD"
done
# multidef go, CLOSED variant (GO-DISPATCH): the same two-definition corpus with Arranger's fmt.Stringer embed removed. Its
# method set is closed and *Widget implements it, so every o.Arrange() is a proven dispatch edge to Arranger.Arrange and
# Widget.Arrange: the o_ symbol rows and their rf rows carry no hedge, and the hedge sentence does not ride. Red before the
# dispatch tier (the rows read via="name", exactly as the open corpus above still does).
CD="$( mktemp -d )"; mkmulti "$CD" go 1 closed
C_OUT="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$CD" --impact=Arrange --no-cache --legend=full 2>/dev/null )"; rcC=$?
C_ROWS="$( body "$C_OUT" | grep -oE '<s [^>]*p="o_[0-9]+\.go:[0-9]+"[^>]*>' )"
C_N="$( printf '%s' "$C_ROWS" | grep -c . )"; C_HEDGED="$( printf '%s' "$C_ROWS" | grep -c 'via=' )"
if [ "$rcC" = 0 ] && [ "$( attr defs "$C_OUT" )" = 3 ] && [ "$C_N" -gt 0 ] && [ "$C_HEDGED" = 0 ] \
   && ! grep -q 'fmt.Stringer' "$CD/iface.go"; then
    ok "multidef go closed: $C_N o_ symbol rows judged, every one proven (no via=) through the closed Arranger"
else
    no "multidef go closed: rc=$rcC defs=$( attr defs "$C_OUT" ) o_ rows judged=$C_N, hedged=$C_HEDGED (want >0 judged, 0 hedged)"
fi
C_RF="$( rfrow "$C_OUT" 'o_00\.go' )"; C_X="$( rfrow "$C_OUT" 'mixed\.go' )"
{ printf '%s' "$C_RF" | grep -qE '^<rf p="o_00\.go" syms="1" d="1" of_def="1 2"/>$' && printf '%s' "$C_X" | grep -qE 'syms="2" d="1" of_def="1 2 3"/>$' \
  && ! printf '%s%s' "$C_RF" "$C_X" | grep -qE 'via=|by_name='; } \
    && ok "multidef go closed: the rf rows are plain proven rows (o_00: interface + Widget defs; mixed: all three): $C_RF $C_X" \
    || no "multidef go closed: rf rows '$C_RF' '$C_X' (want o_00 of_def=\"1 2\" and mixed of_def=\"1 2 3\", no via=/by_name=)"
{ [ -n "$C_OUT" ] && ! printf '%s' "$C_OUT" | grep -qF 'rf via="name"'; } \
    && ok "multidef go closed: no hedged row, so no rf hedge sentence" \
    || no "multidef go closed: the rf hedge sentence rides with no hedged row (or no answer)"
rm -rf "$CD"

# ── #9c THE CUT NAMES ITS CALL (cut-fix E, 2026-09-24) ──────────────────────────────────────────────────
# A cut tier was a DEAD-END cut (answer-completeness §1.3/§5.8): counted, and no call named that serves the rest.
# importers_next= on a cut root (the root's next= is --safe-delete's), in the XML and the JSON dialect; pasting it
# serves the whole tier; absent on an uncut tier. RED on 9936ba4e (no importers_next= anywhere).
INX="$( attr importers_next "$R_DEF" )"
[ "$INX" = "--impact=importHubFn --limit=48" ] \
    && ok "next: the cut tier names its call, importers_next=\"$INX\"" \
    || no "next: the cut tier carries importers_next='$INX' (want --impact=importHubFn --limit=48)"
R_NX="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$RS" $INX --no-cache 2>/dev/null )"
{ [ "$( attr shown_importers "$R_NX" )" = 48 ] && [ "$( attr importers_capped "$R_NX" )" = 0 ] && [ -z "$( attr importers_next "$R_NX" )" ]; } \
    && ok "next: pasting importers_next= serves all 48 importers, and that uncut answer carries no importers_next=" \
    || no "next: pasting importers_next= gave shown_importers=$( attr shown_importers "$R_NX" ) importers_next='$( attr importers_next "$R_NX" )'"
ri --json | grep -q '"importers_next":"--impact=importHubFn --limit=48"' \
    && ok "next: the --json dialect carries the same importers_next" \
    || no "next: --json lacks \"importers_next\" on the cut tier"
# --format=columnar serves the import tier as its count only, and its lens= names what it withholds that the XML root
# carries. importers_next= is on the XML root only when the tier is cut, so lens= names it exactly then. RED on
# 17963410: the cut tier's lens= named only shown_importers,importers_capped.
LCUT="$( attr lens "$( ri --format=columnar )" )"; LALL="$( attr lens "$( ri --limit=100 --format=columnar )" )"
{ [ "$LCUT" = "shown_importers,importers_capped,importers_next" ] && [ "$LALL" = "shown_importers,importers_capped" ]; } \
    && ok "next: --format=columnar's lens= names importers_next on the cut tier, and not on the uncut one" \
    || no "next: --format=columnar lens='$LCUT' on the cut tier (want shown_importers,importers_capped,importers_next), lens='$LALL' uncut (want shown_importers,importers_capped)"
rm -rf "$RS"

# ── #9d A LONG SELECTOR KEEPS ITS CALL (knob-honesty-068) ───────────────────────────────────────────────
# sizeImportTier offered importers_next= only while the invocation was <= kNextAttrMaxBytes (120 B), so a cut tier
# whose symbol name is long lost its ONLY continuation with no marker: importers_capped="1" and nothing that serves
# the rest — the silent drop the 2026-09-25 ruling (138b383c: "emit the FULL next=") removed everywhere else. Same
# 48-importer shape as #9b with a 110-character function name: `--impact=NAME --limit=48` is 130 B. RED on 255dc199
# (no importers_next= on the XML root, the --json dialect, or the MCP twin).
LS="$( mktemp -d )"; mkdir -p "$LS/pkg"
LONGN="importHubFn_$( printf 'x%.0s' $( seq 1 98 ) )"
python3 - "$LS" "$LONGN" <<'PY'
import os, sys
d, n = os.path.join( sys.argv[1], "pkg" ), sys.argv[2]
open( os.path.join( d, "__init__.py" ), "w" ).write( "" )
open( os.path.join( d, "hub.py" ), "w" ).write( "def %s( x ):\n    return x\n" % n )
for i in range( 48 ):
    open( os.path.join( d, "a_%02d.py" % i ), "w" ).write( "from pkg.hub import %s\n\ndef use_a_%02d( ):\n    return %s( %d )\n" % ( n, i, n, i ) )
PY
rl(){ perl -e 'alarm 30; exec @ARGV' "$BIN" "$LS" --impact="$LONGN" --no-cache "$@" 2>/dev/null; }
L_DEF="$( rl )"
WANT_L="--impact=$LONGN --limit=48"
{ [ "${#LONGN}" = 110 ] && [ "${#WANT_L}" -gt 120 ] && [ "$( attr importers_capped "$L_DEF" )" = 1 ]; } \
    && ok "long: presence guard — a ${#LONGN}-char selector, a ${#WANT_L} B call (> 120), importers_capped=1" \
    || no "long: fixture broken — name ${#LONGN} chars, call ${#WANT_L} B, importers_capped='$( attr importers_capped "$L_DEF" )'"
[ "$( attr importers_next "$L_DEF" )" = "$WANT_L" ] \
    && ok "long: the cut tier still names its call (importers_next= is ${#WANT_L} B, never dropped for length)" \
    || no "long: importers_next='$( attr importers_next "$L_DEF" )' on a cut tier (want the full ${#WANT_L} B call)"
L_NX="$( perl -e 'alarm 30; exec @ARGV' "$BIN" "$LS" $( attr importers_next "$L_DEF" ) --no-cache 2>/dev/null )"
{ [ "$( attr shown_importers "$L_NX" )" = 48 ] && [ "$( attr importers_capped "$L_NX" )" = 0 ]; } \
    && ok "long: pasting the long importers_next= serves all 48 importers" \
    || no "long: pasting importers_next= gave shown_importers='$( attr shown_importers "$L_NX" )'"
rl --json | grep -qF "\"importers_next\":\"$WANT_L\"" \
    && ok "long: the --json dialect carries the same full importers_next" \
    || no "long: --json lacks the full \"importers_next\" on the cut tier"
L_MCP="$( printf '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{}}\n{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"impact","arguments":{"path":"%s","symbol":"%s"}}}\n' "$LS" "$LONGN" \
          | perl -e 'alarm 60; exec @ARGV' "$BIN" --mcp 2>/dev/null | tail -1 )"
printf '%s' "$L_MCP" | grep -qF "importers_next=\\\"$WANT_L\\\"" \
    && ok "long: the MCP impact twin carries the same full importers_next" \
    || no "long: MCP impact lacks importers_next on the cut tier: $( printf '%s' "$L_MCP" | grep -oE 'importers_[a-z]+=[^ ]+' | tr '\n' ' ' | cut -c1-200 )"
# negative twin: an UNCUT long tier carries no importers_next= (the follow-up rides a cut only)
[ -z "$( attr importers_next "$( rl --limit=100 )" )" ] \
    && ok "long: the uncut tier (--limit=100) carries no importers_next=" \
    || no "long: an uncut tier carries importers_next="
rm -rf "$LS"

# ── #11 IMPACT-PATH + IMPACT-ROLLUP (GRAPH-SCALE flood) ───────────────────────────────────────────────────────────────
# `--impact=<path>` answered found="0" with no hedge on a file hundreds of files include. A selector that matches no
# symbol and names one indexed file now answers with that file's import tier (selector="file", exit 0); a cut tier, on a
# path or a symbol answer, carries importers_tests= and importers_dirs= over EVERY importer. Every arm reads the exit
# code, so a crash or an empty answer is red. Fixture at runtime (SAFETY (f)(6)).
PH="$( mktemp -d )"; mkdir -p "$PH/lib" "$PH/other" "$PH/src/a" "$PH/src/b" "$PH/tests/unit"
printf 'int core_fn(void);\n' > "$PH/lib/core.h"
printf 'int small_fn(void);\n' > "$PH/lib/small.h"
printf 'int util_a(void);\n' > "$PH/lib/util.h"; printf 'int util_b(void);\n' > "$PH/other/util.h"
for k in $( seq 1 20 ); do printf '#include "../../lib/core.h"\nint a%d(void) { return core_fn(); }\n' "$k" "$k" > "$PH/src/a/s$k.c"; done
for k in $( seq 1 10 ); do printf '#include "../../lib/core.h"\nint b%d(void) { return core_fn(); }\n' "$k" "$k" > "$PH/src/b/s$k.c"; done
for k in $( seq 1 15 ); do printf '#include "../../lib/core.h"\nint t%d(void) { return core_fn(); }\n' "$k" "$k" > "$PH/tests/unit/test_s$k.c"; done
printf '#include "../../lib/small.h"\n#include "../../lib/util.h"\nint m1(void) { return small_fn(); }\n' > "$PH/src/b/m1.c"
printf '#include "../../lib/small.h"\nint m2(void) { return small_fn(); }\n' > "$PH/src/b/m2.c"
pi(){ PO="$( cd "$PH" && perl -e 'alarm 30; exec @ARGV' "$BIN" "$PH" --impact="$1" --no-cache "${@:2}" 2>/dev/null )"; PRC=$?; }
proot(){ printf '%s' "$PO" | grep -oE '<impact [^>]*>' | head -1; }
pi lib/core.h; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'selector="file" file="lib/core.h" importers="45" shown_importers="40" importers_capped="1" importers_next="--impact=lib/core.h --limit=45" importers_tests="15" importers_dirs="src/a:20,tests/unit:15,src/b:10"' \
   && [ "$( printf '%s' "$PO" | grep -oE '<f p="' | wc -l | tr -d ' ' )" = 40 ]; then
    ok "path (a): --impact=lib/core.h lists its importers (45, 40 shown) under selector=file, with the cut rollup tests=15 dirs=src/a:20,tests/unit:15,src/b:10"
else no "path (a) rc=$PRC: $R"; fi
if [ "$PRC" = 0 ] && [ -n "$R" ] && ! printf '%s' "$R" | grep -qE ' (reaches|defs|found)='; then ok "path (a): no call reach, no defs=, no found= on a file answer"; else no "path (a) carries symbol attributes: $R"; fi
for spell in core.h ./lib/core.h "$PH/lib/core.h"; do
    pi "$spell"; R2="$( proot )"
    if [ "$PRC" = 0 ] && printf '%s' "$R2" | grep -qE 'selector="file" file="lib/core.h"( matched="suffix")? importers="45"'; then ok "path (b): the spelling '${spell#$PH/}' names the same file, file=lib/core.h"; else no "path (b) '$spell' rc=$PRC: $R2"; fi
done
pi util.h; R="$( printf '%s' "$PO" | grep -oE '<impact [^>]*>' )"
if [ "$PRC" = 1 ] && printf '%s' "$R" | grep -q 'found="0" near="lib/util.h"'; then ok "path (c): a suffix two files share stays a refusal (exit 1) whose near= is the first path"; else no "path (c) rc=$PRC: $R"; fi
pi lib/nope.h; R="$( printf '%s' "$PO" | grep -oE '<impact [^>]*>' )"
if [ "$PRC" = 1 ] && printf '%s' "$R" | grep -q 'found="0"' && ! printf '%s' "$R" | grep -q 'selector='; then ok "path (d): a path no file has stays found=0, exit 1"; else no "path (d) rc=$PRC: $R"; fi
pi lib/core.h --limit=45; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'importers="45" shown_importers="45" importers_capped="0"' && ! printf '%s' "$R" | grep -qE 'importers_(tests|dirs|next)='; then
    ok "rollup (e): an uncut tier (--limit=45) has no importers_tests=/importers_dirs= (every importer is a row)"
else no "rollup (e) rc=$PRC: $R"; fi
pi lib/small.h; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'selector="file" file="lib/small.h" importers="2" shown_importers="2" importers_capped="0"' && ! printf '%s' "$R" | grep -q 'importers_tests='; then
    ok "rollup (f): a 2-importer file: uncut, no rollup"
else no "rollup (f) rc=$PRC: $R"; fi
pi core_fn; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'importers="45" shown_importers="0" importers_capped="1"' && printf '%s' "$R" | grep -q 'importers_umbrella="1" importers_tests="15" importers_dirs="src/a:20,tests/unit:15,src/b:10"' && ! printf '%s' "$R" | grep -q 'selector='; then
    ok "rollup (g): the symbol answer's umbrella tier (a count, 0 rows) carries the same rollup (no selector=: a symbol still wins)"
else no "rollup (g) rc=$PRC: $R"; fi
pi lib/core.h:core_fn; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'defs="1"' && ! printf '%s' "$R" | grep -q 'selector='; then ok "path (h): FILE:SYM is still a symbol answer"; else no "path (h) rc=$PRC: $R"; fi
pi lib/core.h --json
if [ "$PRC" = 0 ] && printf '%s' "$PO" | grep -q '"selector":"file","file":"lib/core.h","importers":45,"shown_importers":40,"importers_capped":true' && printf '%s' "$PO" | grep -q '"importers_tests":15,"importers_dirs":"src/a:20,tests/unit:15,src/b:10"'; then
    ok "path (i): --json carries selector, the tier and the rollup"
else no "path (i) rc=$PRC: $( printf '%s' "$PO" | head -c 400 )"; fi
pi core_fn --json
if [ "$PRC" = 0 ] && printf '%s' "$PO" | grep -q '"importers_tests":15,"importers_dirs":"src/a:20,tests/unit:15,src/b:10"'; then ok "rollup (j): the symbol --json carries the rollup"; else no "rollup (j) rc=$PRC"; fi
pi core_fn --format=columnar
if [ "$PRC" = 0 ] && printf '%s' "$PO" | grep -q 'importers_tests="15" importers_dirs="src/a:20,tests/unit:15,src/b:10"' && printf '%s' "$PO" | grep -q 'importers_tests=/importers_dirs='; then
    ok "rollup (k): columnar carries the rollup and its legend"
else no "rollup (k) rc=$PRC: $( printf '%s' "$PO" | grep -oE '<impact [^>]*>' )"; fi
MO="$( printf '%s\n%s\n%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
        '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
        '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"impact","arguments":{"path":"'"$PH"'","symbol":"core_fn"}}}' \
        | ( cd "$PH" && perl -e 'alarm 60; exec @ARGV' "$BIN" "$PH" --mcp --no-cache 2>/dev/null | tail -1 ) )"; MRC=$?
if [ "$MRC" = 0 ] && printf '%s' "$MO" | grep -q 'importers_tests=\\"15\\" importers_dirs=\\"src/a:20,tests/unit:15,src/b:10\\"' && printf '%s' "$MO" | grep -q 'importers_tests=/importers_dirs='; then
    ok "rollup (n): the MCP impact tool carries the rollup and its legend sentence"
else no "rollup (n) rc=$MRC: $( printf '%s' "$MO" | grep -oE 'importers=[^ ]*' | head -1 )"; fi
pi lib/core.h --legend=full
if [ "$PRC" = 0 ] && printf '%s' "$PO" | grep -q 'selector="file": of= names an indexed FILE' && printf '%s' "$PO" | grep -q 'importers_tests=/importers_dirs='; then
    ok "path (l): the full legend defines selector= and the rollup"
else no "path (l) rc=$PRC"; fi
if command -v xmllint >/dev/null 2>&1; then
    pi lib/core.h --legend=full
    if printf '%s' "$PO" | xmllint --noout - 2>/dev/null; then ok "path (m): xml well-formed"; else no "path (m): xml malformed"; fi
else
    printf '  SKIP  path (m) xml well-formed (no xmllint)\n'
fi
# (o) Envoy's envoy/registry/registry.h: 580 files include it by an include-root path the index does not resolve, and the
# path answer read importers="0" bare. unresolved_naming= counts the files whose directive target is a suffix of the
# path yet did not land on it; a target that only shares the basename (other/reg.h) is not counted. Since C-ROOT-INCLUDE
# a quote include that misses its own directory probes the tree root and an existing root include/ or src/ base, so
# c2's "inc/proj/reg.h" lands (importers=1, c2 in import_reach) and only c1's "proj/reg.h" stays unresolved: inc/ is no
# root base. The twin (o2) keeps unresolved_naming=2 exercised: two directives name peer/pr.h and neither lands.
mkdir -p "$PH/inc/proj" "$PH/src/c"; printf 'int reg_fn(void);\n' > "$PH/inc/proj/reg.h"
printf '#include "proj/reg.h"\nint c1(void) { return reg_fn(); }\n' > "$PH/src/c/c1.c"
printf '#include "inc/proj/reg.h"\nint c2(void) { return reg_fn(); }\n' > "$PH/src/c/c2.c"
printf '#include "other/reg.h"\nint c3(void) { return 0; }\n' > "$PH/src/c/c3.c"
pi inc/proj/reg.h; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'selector="file" file="inc/proj/reg.h" importers="1" shown_importers="1" importers_capped="0" unresolved_naming="1"' \
   && printf '%s' "$PO" | grep -q '<f p="src/c/c2.c"' && printf '%s' "$PO" | grep -q 'unresolved_naming=:'; then
    ok "path (o): the root-relative include lands (importers=1, src/c/c2.c), the one directive by an unknown root carries unresolved_naming=1 and its legend"
else no "path (o) rc=$PRC: $R"; fi
pi inc/proj/reg.h --json
if [ "$PRC" = 0 ] && printf '%s' "$PO" | grep -q '"importers":1,.*"unresolved_naming":1,.*"import_reach":\[{"via":"import","p":"src/c/c2.c"'; then ok "path (o): --json carries unresolved_naming and c2 in import_reach"; else no "path (o) json rc=$PRC: $( printf '%s' "$PO" | head -c 300 )"; fi
# (o2) the twin: inc/peer/pr.h, named "peer/pr.h" by two files whose directory, tree root and src/ base hold no peer/,
# answers importers=0 unresolved_naming=2 (the count stays per directive, not capped at 1).
mkdir -p "$PH/inc/peer" "$PH/src/d"; printf 'int pr_fn(void);\n' > "$PH/inc/peer/pr.h"
for k in 1 2; do printf '#include "peer/pr.h"\nint d%d(void) { return pr_fn(); }\n' "$k" > "$PH/src/d/d$k.c"; done
pi inc/peer/pr.h; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'selector="file" file="inc/peer/pr.h" importers="0" shown_importers="0" importers_capped="0" unresolved_naming="2"' \
   && printf '%s' "$PO" | grep -q 'unresolved_naming=:'; then
    ok "path (o2): importers=0 on a file two directives name by an unknown include root carries unresolved_naming=2 and its legend"
else no "path (o2) rc=$PRC: $R"; fi
pi inc/peer/pr.h --json
if [ "$PRC" = 0 ] && printf '%s' "$PO" | grep -q '"importers":0,.*"unresolved_naming":2'; then ok "path (o2): --json carries unresolved_naming=2"; else no "path (o2) json rc=$PRC: $( printf '%s' "$PO" | head -c 300 )"; fi
pi lib/core.h; R="$( proot )"
if [ "$PRC" = 0 ] && [ -n "$R" ] && ! printf '%s' "$R" | grep -q 'unresolved_naming=' && ! printf '%s' "$PO" | grep -q 'unresolved_naming=:'; then
    ok "path (o): a fully resolved file has no unresolved_naming= and no legend sentence (present-only)"
else no "path (o) absent rc=$PRC: $R"; fi
# ── truth-fixes fix 1: the path answer names its file (M3), unresolved_naming= skips a directive that resolved to another
# same-named file (M2), an ambiguous suffix says how many (S3), and an absolute path under a root typed `.` answers.
# (p) a selector naming a deleted or unindexed file that another file's path ends with: file= and matched="suffix" say
# which file answered; the exact path of that file answers with no matched=.
mkdir -p "$PH/x/lib"; printf 'int gone_fn(void);\n' > "$PH/x/lib/gone.h"
printf '#include "../x/lib/gone.h"\nint g1(void) { return gone_fn(); }\n' > "$PH/src/g1.c"
pi lib/gone.h; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'of="lib/gone.h" selector="file" file="x/lib/gone.h" matched="suffix" importers="1"'; then
    ok "path (p): --impact=lib/gone.h (no such file) answers for x/lib/gone.h and says so: file=x/lib/gone.h matched=suffix"
else no "path (p) rc=$PRC: $R"; fi
pi x/lib/gone.h; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'selector="file" file="x/lib/gone.h" importers="1"' && ! printf '%s' "$R" | grep -q 'matched='; then
    ok "path (p) twin: the whole path answers with file= and no matched="
else no "path (p) twin rc=$PRC: $R"; fi
pi lib/gone.h --json
if [ "$PRC" = 0 ] && printf '%s' "$PO" | grep -q '"selector":"file","file":"x/lib/gone.h","matched":"suffix","importers":1'; then ok "path (p): --json carries file and matched"; else no "path (p) json rc=$PRC: $( printf '%s' "$PO" | head -c 300 )"; fi
pi lib/gone.h --legend=full
if [ "$PRC" = 0 ] && printf '%s' "$PO" | grep -q 'file=: the indexed file this answer is for; matched="suffix"'; then ok "path (p): the legend defines file= and matched="; else no "path (p) legend rc=$PRC"; fi
# (q) M2: d/a/x1..3.c include "util.h" and it resolves to d/a/util.h; d/b/y.c's "util.h" resolves to d/b/util.h. None of
# d/a's three may count toward d/b/util.h. d/c/z.c's "b/util.h" resolves to no file (no d/c/b/util.h): it counts, once.
mkdir -p "$PH/d/a" "$PH/d/b" "$PH/d/c"; printf 'int du_a(void);\n' > "$PH/d/a/util.h"; printf 'int du_b(void);\n' > "$PH/d/b/util.h"
for k in 1 2 3; do printf '#include "util.h"\nint dx%d(void) { return du_a(); }\n' "$k" "$k" > "$PH/d/a/x$k.c"; done
printf '#include "util.h"\nint dy(void) { return du_b(); }\n' > "$PH/d/b/y.c"
pi d/b/util.h; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'file="d/b/util.h" importers="1" shown_importers="1" importers_capped="0"' && ! printf '%s' "$R" | grep -q 'unresolved_naming='; then
    ok "path (q): three directives that resolved to d/a/util.h are not unresolved_naming= for d/b/util.h"
else no "path (q) rc=$PRC: $R"; fi
printf '#include "b/util.h"\nint dz(void) { return 0; }\n' > "$PH/d/c/z.c"
pi d/b/util.h; R="$( proot )"
if [ "$PRC" = 0 ] && printf '%s' "$R" | grep -q 'file="d/b/util.h" importers="1" shown_importers="1" importers_capped="0" unresolved_naming="1"'; then
    ok "path (q) twin: a directive that resolved to no file still counts (unresolved_naming=1)"
else no "path (q) twin rc=$PRC: $R"; fi
# (r) S3: util.h now ends 4 indexed paths: the refusal says matches=4, near= is the first by path, stderr names the same retry
PE="$( cd "$PH" && perl -e 'alarm 30; exec @ARGV' "$BIN" "$PH" --impact=util.h --no-cache 2>&1 >/dev/null )"
pi util.h; R="$( printf '%s' "$PO" | grep -oE '<impact [^>]*>' )"
if [ "$PRC" = 1 ] && printf '%s' "$R" | grep -q 'found="0" near="d/a/util.h" matches="4"' && printf '%s' "$PE" | grep -q '4 indexed files end with .util.h.*--impact=d/a/util.h'; then
    ok "path (r): an ambiguous suffix refuses with near=d/a/util.h matches=4, and stderr names the same retry"
else no "path (r) rc=$PRC: $R / $PE"; fi
pi util.h --json
if [ "$PRC" = 1 ] && printf '%s' "$PO" | grep -q '"near":"d/a/util.h","matches":4'; then ok "path (r): --json carries matches"; else no "path (r) json rc=$PRC: $PO"; fi
# (s) CodeRabbit 4445823336: an absolute path under a root typed `.`
for abs in "$PH" "$( cd "$PH" && pwd -P )"; do
    PA="$( cd "$PH" && perl -e 'alarm 30; exec @ARGV' "$BIN" . --impact="$abs/lib/core.h" --no-cache 2>/dev/null )"; PARC=$?
    if [ "$PARC" = 0 ] && printf '%s' "$PA" | grep -q 'selector="file" file="lib/core.h" importers="45"'; then ok "path (s): an absolute path ($abs) under the root typed . answers for lib/core.h"; else no "path (s) $abs rc=$PARC: $( printf '%s' "$PA" | grep -oE '<impact [^>]*>' )"; fi
done
rm -rf "$PH"

# ── #10 determinism + well-formedness ─────────────────────────────────────────────────────────────────
A="$( i Widget )"; B="$( i Widget )"
if [ "$A" = "$B" ]; then ok "determinism: --impact=Widget byte-identical run-to-run"; else no "non-deterministic --impact output"; fi
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$OUT_W" | xmllint --noout - 2>/dev/null; then ok "xml well-formed"; else no "xml malformed"; fi
    if printf '%s' "$COL"   | xmllint --noout - 2>/dev/null; then ok "xml well-formed (columnar)"; else no "xml malformed (columnar)"; fi
else
    printf '  SKIP  xml well-formed (no xmllint)\n'
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
