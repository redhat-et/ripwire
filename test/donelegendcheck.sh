#!/usr/bin/env bash
# donelegendcheck.sh — G4: the DONE-CHECKPOINT verbs must not re-inflate their legends, and the compaction
# that shrank them must not have cost a definition.
#
#   test/donelegendcheck.sh                        # uses build/ripwire
#   RIPWIRE_BIN=asan/ripwire test/donelegendcheck.sh
#
# WHY (density round 2026-09-02, lane B). --quality-delta ranks FIRST in this tool's measured call mix,
# ahead of --for, because CLAUDE.md tells every agent to run it before calling work done — so its fixed text
# is paid at every checkpoint. Its legend was ONE unconditional 8,574 B constant (10,512 B
# with the scope half) in front of a 572 B payload on a clean run: 93.7% of every "am I done?" checkpoint was
# fixed text the reader had already met, re-paid on every call. --safe-delete was 4,112 B of legend and
# --test-gate 1,332 B on its empty-diff case.
#
# THE FIX, and therefore what this gate pins: A DEFINITION IS EMITTED WHEN THE THING IT DEFINES IS IN THE
# DOCUMENT. Sections are conditional on the attributes, markers and row kinds the run actually produced, so a
# reader still cannot meet an undefined name — the name and its sentence appear together or not at all. That
# property is what makes the byte ceilings safe to ratchet, so arm (c) asserts the property directly and arm
# (a) only asserts the size.
#
# THE RATCHET IS ABSOLUTE BYTES, not legend<=payload, and the arithmetic is why. On the case these verbs are
# most often called in — a clean tree, nothing regressed — the payload is near-zero BY CONSTRUCTION
# (regressions="0" with no rows is the document's own honest report of "nothing to say"). A relative ceiling
# is therefore unsatisfiable there for any legend that still defines the header it introduces: at 40% of a
# 572 B payload the whole legend would have to fit in 381 B, which is shorter than the list of the ten
# measured kinds. testgatelegendbudgetcheck.sh made the same call for the same reason; graphlegendbudgetcheck.sh
# can use a relative arm only because --callers/--impact/--uses payload is real row content. Arm (b) here
# reports the fraction as INFO so the number stays visible without an unsatisfiable assertion attached to it.
#
# EVERY FIXTURE IS A TEMP GIT REPO, never this checkout. Which sections a quality-delta legend earns depends
# on what the run found, so measuring on the live tree would make the ceiling swing on whether the agent
# running the suite happens to have uncommitted edits — a ratchet that reds because you have unstaged work is
# a ratchet nobody keeps (legendcoveragecheck.sh's own pinning note, same class).
#
# Exits non-zero on a budget, presence or coverage failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # make BIN absolute BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){   printf '  FAIL  %s\n' "$*"; fail=1; }
info(){ printf '  INFO  %s\n' "$*"; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "  SKIP  donelegendcheck (git required for the HEAD-baseline fixtures)"; exit 0; }

WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "donelegendcheck: BIN=$BIN  (temp git corpora)"
# PROCESS rule 5 (lane ls2-size-targets): the byte budgets below are STAIR-STEP TARGETs (exceed = a registered present-only clause
# in test/legend_over_target.tsv, printed OVER-TARGET, or FAIL) under a hard RUNAWAY GUARD of 2 x the target rounded up to 500 B;
# RIPWIRE_LEGEND_PINS=strict is the rule 4 twin (today's hard pins). One shared verdict: test/lib/legendtarget.sh.
. "$ROOT/test/lib/legendtarget.sh"

# ── the fixture. ONE committed file with two symbols, then an uncommitted edit that adds a verbatim clone of
# one of them plus a deeply nested, high-arity function. That mix is chosen to light every conditional
# section at once: duplication (members=/tokens=/idiom=), complexity/nesting/params (was=/now=), dead-code,
# api-surface (origin=), and a gating row (gating=). The CLEAN state lights none of them.
FX="$WORK/fx"; mkdir -p "$FX/src"
( cd "$FX" && git init -q && git config user.email t@t && git config user.name t )
cat > "$FX/src/base.cpp" <<'EOF'
#include <string>
int classifyWidth( int w )
{
    if( w < 10 ) { return 0; }
    if( w < 20 ) { return 1; }
    if( w < 40 ) { return 2; }
    if( w < 80 ) { return 3; }
    return 4;
}

int useWidth()
{
    return classifyWidth( 5 );
}

int tangle( int a, int b, int c, int d )
{
    int r = 0;
    for( int i = 0; i < a; ++i )
    {
        if( b > i ) { r += 1; } else if( c > i ) { r += 2; } else { r += 3; }
    }
    return r + d;
}
EOF
( cd "$FX" && git add -A >/dev/null 2>&1 && git commit -qm base >/dev/null 2>&1 )

# a SECOND, pristine copy that is never dirtied — the empty-obligation shape --test-gate is most often
# called in (a clean working tree: changed="0", no <t> and no <u> rows for the row contract to govern).
FXC="$WORK/fxc"; mkdir -p "$FXC/src"
( cd "$FXC" && git init -q && git config user.email t@t && git config user.name t )
cp "$FX/src/base.cpp" "$FXC/src/base.cpp"
( cd "$FXC" && git add -A >/dev/null 2>&1 && git commit -qm base >/dev/null 2>&1 )

DIRT='
int classifyDepth( int w )
{
    if( w < 10 ) { return 0; }
    if( w < 20 ) { return 1; }
    if( w < 40 ) { return 2; }
    if( w < 80 ) { return 3; }
    return 4;
}

int tangleHarder( int a, int b, int c, int d, int e, int f )
{
    int r = 0;
    for( int i = 0; i < a; ++i )
    {
        for( int j = 0; j < b; ++j )
        {
            if( c > i ) { if( d > j ) { if( e > i + j ) { r += 1; } else { r += 2; } } else { r += 3; } }
            else if( f > j ) { r += 4; } else { r += 5; }
        }
    }
    return r;
}
'

# ── measurement helpers. The legend is the sum of the LEADING contiguous <!-- … --> blocks — the same split
# panellegendcheck.sh / graphlegendbudgetcheck.sh / testgatelegendbudgetcheck.sh use, kept independent here
# rather than sourced, so a mistake in one derivation cannot green all four gates at once.
split(){ python3 - "$1" <<'PY'
import re, sys
doc  = open( sys.argv[1], 'rb' ).read().decode( 'utf-8', 'replace' )
m    = re.match( r'\A(?:\s*<!--.*?-->)+', doc, re.S )
lead = m.group( 0 ) if m else ''
print( len( doc.encode() ), len( lead.encode() ), len( doc.encode() ) - len( lead.encode() ) )
PY
}
legendOf(){ python3 - "$1" <<'PY'
import re, sys
doc = open( sys.argv[1], 'rb' ).read().decode( 'utf-8', 'replace' )
m   = re.match( r'\A(?:\s*<!--.*?-->)+', doc, re.S )
sys.stdout.write( m.group( 0 ) if m else '' )
PY
}

echo
echo "=== (a) THE RATCHET — absolute legend bytes per shape ==============================================="
# name | budget | pre-fix bytes at 8e186bb | argv…   (budgets leave ~10% headroom over the post-fix number
# for one honest future addition, and no more; the pre-fix column is what the ratchet is holding back)
run_budget(){
    local name="$1" budget="$2" pre="$3"; shift 3
    # L1 (2026-09-19): the CLI default legend is compact; this gate budgets and reads the FULL legend (the ratchet was set on it), so every probe asks for it.
    "$BIN" "$@" --legend=full >"$WORK/$name.xml" 2>/dev/null
    [ -s "$WORK/$name.xml" ] || { no "(a) $name produced NO output — the probe is broken, fix it before trusting any row"; return; }
    read -r total legend payload <<EOF
$( split "$WORK/$name.xml" )
EOF
    lt_gate "(a) $name full legend (pre-fix $pre B; total=$total payload=$payload)" "full:$name" "$legend" "$budget" "$legend" "$( lt_full_guard "$budget" )" "$WORK/$name.xml"
    printf '%s' "$total $legend $payload" >"$WORK/$name.split"
}

# qd_clean 2300 -> 2600 (2026-09-20, issue #228 part 1): the CLEAN form gained ONE conditional sentence, and
# it is the one form that always earns it. head_basis="identity" says WHICH git-HEAD floor answered — this
# tree's own snapshot (the tracked files already were HEAD) or the archived commit — and a clean tree is
# exactly when the first is taken. The two are different claims about the same zero, which a review proved is
# not academic: a skip-worktree path made an archived comparison and a self-comparison print byte-identical
# roots while one had seen a real regression and the other could not. METHODOLOGY §9.4 puts the honesty in the
# attribute (24 B on the root); this is the price of the law that no emitted name is undefined. Measured on
# this fixture against the pre-change binary: clean 2282 -> 2542, and the other three forms do not move (the
# attribute rides only the auto-HEAD basis, and dirty/scope/refpair here do not take it). The pin is the next
# multiple of 100 over the measured total, as every anchor in this file is.
# qd 2600/3900/5200/4300 -> 2700/4000/5300/4400 (2026-10-07, lane/cr-qd-kinds-068, the twelfth kind defect-shape):
# the ALWAYS-printed core gained the kind's name in the kind list and the one exception to "new-symbol rows never
# gate" (defect-shape format-arity gates on any origin), which every form must state because the exit code it
# explains is in every form. Measured on this fixture against the main binary (60dd3b3f): clean 2576 -> 2663,
# dirty 3889 -> 3976, scope 5163 -> 5250, refpair 4293 -> 4380 (+87 B each, the same sentence). Each pin is the
# next multiple of 100 over the measured total, as every anchor in this file is.
# qd 2700/4000/5300/4400 -> 2800/4100/5400/4500 (2026-11-20, train ge2, the thirteenth kind tangle from lane qd-tangle):
# the ALWAYS-printed core's kind list names it ("TWELVE" -> "THIRTEEN", ", tangle (a long function's nesting, deep share
# and steering locals; report-only)"), which every form states because kind= can name it in every form. Measured on this
# fixture, main ee8d1a50e's binary vs the train's: clean 2661 -> 2744, dirty 3988 -> 4072, scope 5262 -> 5346, refpair
# 4392 -> 4476 (+83/+84 B, the same sentence; no other legend byte moved). Each pin is the next multiple of 100 over the
# measured total.
# qd dirty 4100 -> 4200, refpair 4500 -> 4600 (2026-11-30, lane qd-superlinear-s1, the fourteenth kind super-linear): the
# ALWAYS-printed core's kind list names it ("THIRTEEN" -> "FOURTEEN", ", super-linear (report-only)", +28 B on every form; the
# row reading rides only with a super-linear row). Measured on this fixture, base af1ffa1be vs the lane: clean 2754 -> 2782,
# dirty 4082 -> 4110 and refpair 4486 -> 4514 without the registered qd-similar clause, scope 5356 -> 5384; no other legend
# byte moved. clean and scope stay under their pins; dirty and refpair take the next multiple of 100.
# qd 2800/4100/5400/4500 -> 2900/4200/5500/4600 (2026-12-05, train integration/m5-1204-qd, the fifteenth kind perf-shape from
# lane qd-perf-shape): the ALWAYS-printed core's kind list names it ("FOURTEEN" -> "FIFTEEN", ", perf-shape (a hint: rule= names
# the shape)"), which every form states because kind= can name it in every form (+42 B, the same sentence). Measured on CI's
# Release leg for the train (run 47488567830, shard 4/4): clean 2803 (3 over 2800), dirty/scope/refpair 37/11/41 B over their pins
# past the registered present-only clauses. Each pin is the next multiple of 100 over the old one, as for the twelfth and
# thirteenth kinds.
# train-072 (2026-12-07): both kinds ride (super-linear 15th + perf-shape 16th): pins re-measured on the train tip.
run_budget qd_clean       2900  8574  "$FX"  --quality-delta
printf '%s' "$DIRT" >> "$FX/src/base.cpp"
# qd_dirty 3800 -> 3900 (2026-09-10, the string/perf round): the --quality-delta legend gained two facts a reader
# needs to act on a row — the api-new-surface= count (one sentence, +105 B in every form, "printed even at zero"
# is emittertruthcheck's roster phrase) and the churn facets' gating rule (one clause). Measured on this fixture
# against the pre-round binary: clean 2177 -> 2282, dirty 3642 -> 3855, scope 4916 -> 5129, refpair 4058 -> 4271.
# Three forms still clear their ceilings; the dirty form's 3800 had 158 B of headroom and the two sentences cost
# 213 there, so the ceiling moves by less than the growth (45 B of headroom left) — a ratchet, not an allowance.
run_budget qd_dirty       4200  8574  "$FX"  --quality-delta
run_budget qd_dirty_scope 5500 10512  "$FX"  --quality-delta "--scope=src/*"
# sd_uses 3800 -> 4100 (2026-10-07, lane count-floor-068, CALLSITE-LINE): every safe-delete <c> row now carries
# sites_l=, the caller's call-site LINES beside p= (the caller's definition line) — graded answers that named every
# caller were scored wrong for printing only definition lines — and the law this gate pins (no emitted name is
# undefined) puts its one defining sentence in the full legend exactly when a row carries it (verbs_navigate.h,
# flags.hasSitesL). Measured on this fixture: 3662 -> 4086 B (+424, the sentence alone); sd_none (no caller row, no
# sites_l=) does not move (3659). The pin is the next multiple of 100 over the measured total. The OLD ceiling is
# not dropped: the twin arm below holds everything EXCEPT that sentence at 3800, so the rest of the essay cannot
# re-inflate under the new headroom.
run_budget sd_uses        4100  4112  "$FX"  --safe-delete=classifyWidth
run_budget sd_none        3800  4112  "$FX"  --safe-delete=tangle
# twin of the pre-2026-10-07 sd_uses ceiling: the sd_uses legend with the call-site sentence cut out still fits 3800 B.
# CALLSITE-AT (2026-10-09): the row attribute is sites_at= (file:line tokens) where it was sites_l= (bare lines), and the
# sentence is the shared callers/safe-delete one (graphlegend.h kCallSitesAtLegend, 4086 -> 4002 B measured: it is shorter);
# the twin cuts THAT sentence now, from its first word to its last, under the same premises.
# The cut is only taken when the row really carries sites_l= AND the sentence is found once, start to end;
# any other premise FAILs (a cut that silently removes nothing, or removes the wrong text, would prove nothing).
sdRest="$( python3 - "$WORK/sd_uses.xml" <<'PY'
import re, sys
doc  = open( sys.argv[1], 'rb' ).read().decode( 'utf-8', 'replace' )
m    = re.match( r'\A(?:\s*<!--.*?-->)+', doc, re.S )
leg  = m.group( 0 ) if m else ''
body = doc[ len( leg ): ]
if not leg or 'sites_at="' not in body:
    print( 'NOPREMISE row-without-sites_at' ); sys.exit( 0 )
a, z = 'sites_at= on a caller row', '(an aliased import). '
i = leg.find( a ); j = leg.find( z, i + 1 ) if i >= 0 else -1
if i < 0 or j < 0 or leg.count( a ) != 1:
    print( 'NOPREMISE sentence-not-found-once' ); sys.exit( 0 )
rest = leg[ :i ] + leg[ j + len( z ): ]
print( len( rest.encode() ), len( leg.encode() ) - len( rest.encode() ) )
PY
)"
case "$sdRest" in
    NOPREMISE*) no "(a) sd_uses twin (old 3800 ceiling minus the sites_at= sentence) cannot measure: ${sdRest#NOPREMISE }" ;;
    *)  read -r restB cutB <<EOF
$sdRest
EOF
        lt_gate "(a) sd_uses twin: legend minus the sites_at= sentence ($cutB B; the pre-CALLSITE-LINE ceiling)" full:sd_uses "${restB:-}" 3800 "${restB:-}" "$( lt_full_guard 3800 )" "$WORK/sd_uses.xml" ;;
esac
# tg_empty 1200 -> 1400 (2026-09-04, capture-audit wave-1 close, lane L4 M15): the zero-row root now carries
# graph_ambiguous=/graph_unresolved= (the resolver gauge every graph-floored root spells, floormarkcheck arm 11),
# and two emitted attributes must be DEFINED in this document (arm (d) below) — the shortest honest sentence is
# 186 B on a legend that was 1111 B, so 1200 cannot hold any wording of it. L4's M2 <u>-paging clause, which had
# landed in the unconditional half too, moved into kTestGateRowLegend (a rule about rows; tg_empty pays nothing).
# Measured post-fix 1297 B; 1400 is the ~8% headroom this table's own rule gives one future honest addition.
# tg_empty 1400 -> 1510 (2026-09-05, capture-audit wave-3, lane L7 P3): that one addition arrived — next= on the
# root (106 B, unconditional: an empty gate still names its follow-up, --situ). Measured 1403 B; 1510 is the same
# ~8% headroom rule applied once more.
# tg_empty 1510 -> 1590 (2026-09-24, CodeRabbit on #331): the root has carried untested_modscope="0" since the
# TS/JS runner round, with its defining clause gated on N>0, so this zero-row document printed an attribute it never
# defined (a gap that had been ADDED to legendcoverage_baseline.txt). The shortest honest definition at N=0 is 75 B.
# Measured 1500 -> 1575 B on this fixture; the ceiling becomes that measured total plus 15 B (a move of 80, not 90), a ratchet, not an allowance.
run_budget tg_empty       1590  1332  "$FXC" --test-gate
# The ref-pair form — the only shape that lights the ref-pair marker, omits at= and reports churn as
# unavailable. Measured on the FIXTURE, with the same edit committed as a second commit, NOT on this repo's
# own HEAD~1..HEAD: that range means a different diff after every landing, so a budget on it would be a
# ratchet whose value depends on whoever committed last.
( cd "$FX" && git add -A >/dev/null 2>&1 && git commit -qm dirt >/dev/null 2>&1 )
run_budget qd_refpair     4600  8574  "$FX"  --quality-delta=HEAD~1..HEAD

echo
echo "=== (b) the fraction, reported not asserted (see the header for why) ==============================="
for n in qd_clean qd_dirty qd_dirty_scope qd_refpair sd_uses sd_none tg_empty; do
    read -r total legend payload <"$WORK/$n.split"
    info "(b) $n: legend $legend B of $total B = $( python3 -c "print( f'{100.0*$legend/$total:.1f}%' )" ) (payload $payload B)"
done

echo
echo "=== (c) EMIT-ON-PRESENCE — a section is in the document exactly when its subject is ================"
# This is the property the compaction bought, and the one a future edit is most likely to undo by merging
# the sections back into one constant. Each row names a legend anchor and the shape it must / must not be in.
present(){ case "$( legendOf "$WORK/$1.xml" )" in *"$2"*) ok "(c) $1 legend states: $2";; *) no "(c) $1 legend is MISSING: $2";; esac; }
absent(){  case "$( legendOf "$WORK/$1.xml" )" in *"$2"*) no "(c) $1 legend still carries a section it did not earn: $2";; *) ok "(c) $1 legend correctly omits: $2";; esac; }

# the baseline marker in force, and only it. All five fixtures above run the working-tree-vs-HEAD path.
present qd_clean 'baseline="git-HEAD" means no sidecar existed'
for m in 'baseline="sidecar"' 'baseline="ref-pair"' 'baseline="git-HEAD (stale sidecar removed)"' 'baseline="git-HEAD (stale sidecar ignored)"'; do
    absent qd_clean "$m"
done
# the row dictionaries: absent on a clean tree, present the moment there are rows to read.
absent  qd_clean 'ROWS: sym='
absent  qd_clean 'CLONE ROWS name the whole group'
present qd_dirty 'ROWS: sym='
present qd_dirty 'CLONE ROWS name the whole group'
# the scope half follows the scope flag, as it has since P1.
absent  qd_dirty       'SCOPE, present only when the scope flag was given'
present qd_dirty_scope 'SCOPE, present only when the scope flag was given'
# foreign-acks= is "present only when non-zero" — so is its paragraph.
absent  qd_dirty_scope 'foreign-acks= is a SEPARATE axis'
# issue #499: the Rust test-harness sentence rides only when the excluded set holds a Rust test (registermacrocheck arm 13 holds
# it present); these fixtures are C++ with no Rust test, so no form pays for it (lane land-499-500 fix 1: with it in the core, 2730/4057/5331/4461 B
# had been over the 2700/4000/5300/4400 targets with it in the core).
for n in qd_clean qd_dirty qd_dirty_scope qd_refpair; do
    absent "$n" 'Rust #[test] and #[tokio::test] functions count too'
    absent "$n" 'Rust #[test]'
done
# test-gate's row contract governs rows; the empty-obligation case has none.
absent  tg_empty 'REPEAT VERBATIM'
"$BIN" "$ROOT" --test-gate=src/model.h --legend=full >"$WORK/tg_rows.xml" 2>/dev/null
present tg_rows 'REPEAT VERBATIM'
# the ref-pair form lights its own marker, omits at=, and omits the four working-tree markers.
present qd_refpair 'baseline="ref-pair" means neither a sidecar nor the working tree'
absent  qd_refpair 'baseline="git-HEAD" means no sidecar existed'
absent  qd_refpair 'at= is the git commit'
present qd_clean   'at= is the git commit'
# safe-delete names the risk= value THIS run reports, not a glossary of all three. Two probes, one per
# branch, so neither sentence can rot behind a fixture that never reaches it.
present sd_uses 'risk= NAMES what was found'
present sd_uses 'untested-radius: callers or uses exist'
absent  sd_uses 'none-found: zero callers AND zero uses'
present sd_none 'none-found: zero callers AND zero uses'
absent  sd_none 'untested-radius: callers or uses exist'
# sites_l= (CALLSITE-LINE, 2026-10-07; sites_at= since CALLSITE-AT 2026-10-09) is defined exactly where a caller row carries
# it: sd_uses has one caller row, sd_none none.
present sd_uses 'sites_at= on a caller row'
absent  sd_none 'sites_at='
absent  sd_uses 'sites_l='

echo
echo "=== (d) COVERAGE — every attribute the root emits is DEFINED in that document's own legend =========="
# The honesty ratchet that makes (a) safe: the definitional predicate legendcoveragecheck.sh arm (B) uses
# (the attribute name immediately followed by '='), applied to the quality-delta shapes only, with NO
# baseline file — quality-delta has zero recorded gaps in test/legendcoverage_baseline.txt and this lane
# closed seven more that legendcoveragecheck's own roster never reached because they only appear on shapes
# it does not run (sa@key, sa@why, r@was, r@now, quality-delta@minor, @stale, @churn). The floor is zero.
covgaps(){ python3 - "$1" <<'PY'
import re, sys
LEAD = re.compile( r'\A(?:\s*<!--.*?-->)+', re.S )
ATTR = re.compile( r'<([a-zA-Z][\w-]*)((?:\s+[\w:.-]+="[^"]*")*)\s*/?>' )
CORE = { "p", "n", "t", "id", "l", "k", "c" }          # the v1 row keys every map legend already defines
doc  = open( sys.argv[1], 'rb' ).read().decode( 'utf-8', 'replace' )
m    = LEAD.match( doc )
leg  = m.group( 0 ) if m else ''
body = doc[ len( leg ): ]
seen = {}
for tag, attrs in ATTR.findall( body ):
    seen.setdefault( tag, re.findall( r'\s([\w:.-]+)="', attrs ) )
gaps = sorted( { f"{tag}@{a}" for tag, names in seen.items() for a in names if a not in CORE and ( a + "=" ) not in leg } )
print( " ".join( gaps ) )
PY
}
for n in qd_clean qd_dirty qd_dirty_scope qd_refpair; do
    g="$( covgaps "$WORK/$n.xml" )"
    if [ -z "$g" ]; then ok "(d) $n: every emitted attribute is defined in its own legend"
    else no "(d) $n: attributes emitted with NO definition on the first screen: $g"; fi
done
# mutation control: the predicate is live, not inert — a document whose legend is stripped must report gaps.
python3 - "$WORK/qd_dirty.xml" "$WORK/qd_stripped.xml" <<'PY'
import re, sys
doc = open( sys.argv[1], 'rb' ).read().decode( 'utf-8', 'replace' )
open( sys.argv[2], 'w' ).write( re.sub( r'\A(?:\s*<!--.*?-->)+', '<!-- x -->', doc, flags=re.S ) )
PY
[ -n "$( covgaps "$WORK/qd_stripped.xml" )" ] \
    && ok "(d) mutation control — a stripped legend DOES report gaps (the coverage arm is live)" \
    || no "(d) mutation control FAILED: a legend replaced by one word reports no gaps, so arm (d) proves nothing"

echo
echo "=== (e) still well-formed and still deterministic after a prose-only edit =========================="
for n in qd_clean qd_dirty qd_dirty_scope qd_refpair sd_uses sd_none tg_empty; do
    if command -v xmllint >/dev/null 2>&1; then
        if xmllint --noout "$WORK/$n.xml" 2>/dev/null; then ok "(e) $n is well-formed XML"; else no "(e) $n fails xmllint"; fi
    fi
done
# The ref-pair form is the one re-run that is safe HERE: the fixture's working tree was committed above
# for the qd_refpair probe, so a working-tree shape would legitimately report something else now.
"$BIN" "$FX" --quality-delta=HEAD~1..HEAD --legend=full >"$WORK/qd_twice.xml" 2>/dev/null
diff -q "$WORK/qd_refpair.xml" "$WORK/qd_twice.xml" >/dev/null \
    && ok "(e) quality-delta deterministic (byte-identical twice on the same fixture state)" \
    || no "(e) quality-delta differs across two runs on an unchanged fixture"

lt_summary donelegendcheck
[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
