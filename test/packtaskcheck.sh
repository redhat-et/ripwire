#!/usr/bin/env bash
# packtaskcheck.sh — gate for L4 the budget-shared task bundle (B11):
# `--pack-task="TASK"` — ONE call assembling the 3-5 call orientation dance (ranking → bodies → 1-hop callers
# → field notes → tests_to_run) under ONE deterministic byte budget, in a FIXED section order, with a header
# that reports EVERY truncation (no silent caps).
#
# Covers, per the plan's gate spec:
#   • refuse loudly WITHOUT a task string (bare --pack-task and --pack-task=)
#   • the 5 sections appear in the FIXED byte order  ranking < bodies < callers < notes < tests
#   • the field note on a top-ranked symbol surfaces in section 4; the reaching test surfaces in section 5;
#     a 1-hop caller surfaces in section 3 (a real fixture graph exercises all three)
#   • measured output BYTES <= ceiling × the documented tolerance (ceiling = tokens × kMinBytesPerToken=2.36),
#     across several --token-budget values, on the real src/ tree (exercises the trim ladder)
#   • a TINY budget degrades to ranking-only WITH the truncation note (bodies/callers reported "omitted")
#   • determinism ×3, xmllint (G4) on every emission
#   • --for is UNPERTURBED by the feature: the pack-task ranking is the SAME ranking --for emits (top-file
#     parity) — pack-task reuses computeLensRanking, it does not fork it. (Full --for byte-identity vs the
#     pre-feature binary is additionally guarded by forlenscheck/golden in the full regression.)
#   • HOSTILE note text (XML metachars + a "]]>" CDATA-close) stays xmllint-clean in the bundle
#
# Operates on a private temp git repo + the repo's own src/ (read-only). Needs git + xmllint.
# Usage:  RIPWIRE_BIN=build/ripwire bash test/packtaskcheck.sh   |   RIPWIRE_BIN=asan/ripwire bash …
# Exits non-zero on any failure. Does NOT edit regression.sh.

set -u
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # make BIN absolute BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" packtaskcheck   # a binary that cannot run fails every arm: stop before them
command -v git     >/dev/null 2>&1 || { echo "git required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "xmllint required"; exit 2; }

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
echo "packtaskcheck: BIN=$BIN"

# ── the documented budget ceiling: tokens × kMinBytesPerToken (the densest byte/token rate) × a small
#    tolerance for the single-entry overshoot packBodies can add (it emits its first body whole). ───────────
KMINBPT=2.36
TOL=1.15
ceiling_bytes(){ awk "BEGIN{printf \"%d\", $1 * $KMINBPT * $TOL}"; }

# W3-S item 6 (2026-08-19): ANY byte-ceiling assertion below must run the corpus by a root-relative "."
# (from INSIDE $ROOT/src), never "$ROOT/src" from outside it. The bundle's id=/root= attributes embed the
# corpus root verbatim, so an absolute root spends bytes proportional to $ROOT's own path DEPTH — a
# worktree living under a long scratch path (e.g. .../claude-501/.../scratchpad/wt-...) measurably inflates
# every ceiling comparison below over a short-path checkout of the IDENTICAL commit (measured: 5692 B vs
# 5039 B on the same --pack-task at --token-budget=2000, the 5428 B ceiling arm breaching only in the deep
# case). This is a GATE-ENVIRONMENT bug, not a product one — the fix is here, not in the binary. Structural
# assertions elsewhere in this file (determinism, xmllint, exit codes, and F4's --token-budget=1-vs-2
# RELATIVE comparison, where the same path-byte constant cancels on both sides) are unaffected and
# deliberately left as "$BIN" "$ROOT/src" — only a comparison against ceiling_bytes()'s absolute allowance
# needs this.
runRel(){ ( cd "$ROOT/src" && "$BIN" . "$@" ); }
byte_off(){ grep -boF -- "$2" "$1" 2>/dev/null | head -1 | cut -d: -f1; }   # first byte offset of a literal, or empty

# ── 1) refuse loudly WITHOUT a task string ────────────────────────────────────────────────────────────────
for arg in "--pack-task" "--pack-task="; do
    ERR="$( "$BIN" "$ROOT/src" --no-cache "$arg" 2>&1 >/dev/null )"
    RC="$( "$BIN" "$ROOT/src" --no-cache "$arg" >/dev/null 2>&1; echo $? )"
    { [ "$RC" -ne 0 ] && printf '%s' "$ERR" | grep -qi 'task string'; } \
        && ok "refuses loudly without a task string ($arg → exit $RC)" \
        || { no "expected a loud refusal for '$arg'"; printf '  rc=%s err=%s\n' "$RC" "$ERR"; }
done

# ── 2) the fixture: a scoped method graph so callers/notes/tests all have something to surface. Sized so
#    R2's distance tiers each get a genuine, distinct member: kPackTaskBodyCandidates caps d0 (the anchors)
#    at 6, so the 6 decoys below fill that cap, pushing run_budget_tests OUT of d0 despite calling an anchor
#    (applyBudget) — it lands at d1 instead. decoyBudgetThree..Six + unrelatedHelper have no call edge to any
#    anchor, so they land at d2+ (the <far> name-only tier). auxiliaryInvoker is a 2nd, weaker caller of the
#    parseBudget anchor that DOES make the d0 cut (graph+lexical score both favor it) — its presence proves
#    d0 membership is about the FINAL rank, not merely "calls an anchor".
WORK="$TMP/repo"; mkdir -p "$WORK/src" "$WORK/test"
cat > "$WORK/src/pipeline.cpp" <<'EOF'
struct BudgetPlanner {
    int parseBudget( int raw ) { return raw > 0 ? raw : 6000; }
    int applyBudget( int raw ) { return parseBudget( raw ) * 2; }
};
int decoyBudgetOne( int y )   { return y + 1; }
int decoyBudgetTwo( int y )   { return y + 2; }
int decoyBudgetThree( int y ) { return y + 3; }
int decoyBudgetFour( int y )  { return y + 4; }
int decoyBudgetFive( int y )  { return y + 5; }
int decoyBudgetSix( int y )   { return y + 6; }
int unrelatedHelper( int y )  { return y - 1; }
int auxiliaryInvoker()        { BudgetPlanner p; return p.parseBudget( 7 ); }
EOF
cat > "$WORK/test/test_budget.cpp" <<'EOF'
#include "../src/pipeline.cpp"
int run_budget_tests() { BudgetPlanner p; return p.applyBudget( 10 ); }
EOF
( cd "$WORK" && git init -q && git config user.email t@t && git config user.name t \
  && git add -A && git commit -qm init >/dev/null 2>&1 )
runw(){ ( cd "$WORK" && "$BIN" . --no-cache "$@" 2>/dev/null ); }

# discover the scoped canonical id EXACTLY as serialization spells it (id= is emitted only when scoped)
# row 6 (2026-09-12): the <d> row prints the short id sc= beside its own p=; the canonical id composes as p::sc::n
PID="$( runw | python3 -c '
import re, sys
doc, name, scope = sys.stdin.read(), sys.argv[1], ( sys.argv[2] if len( sys.argv ) > 2 else None )
for f in re.finditer( r"<f p=\"([^\"]*)\"[^>]*>(.*?)</f>", doc, re.S ):
    for row in re.finditer( r"<[sd]\b([^>]*)>", f.group( 2 ) ):
        a = dict( re.findall( r"\s([\w:.-]+)=\"([^\"]*)\"", row.group( 1 ) ) )
        if a.get( "n" ) == name and "sc" in a and ( scope is None or a[ "sc" ] == scope ):
            print( f.group( 1 ) + "::" + a[ "sc" ] + "::" + a[ "n" ] ); sys.exit( 0 )
for row in re.finditer( r"<d\b([^>]*)>", doc ):
    a = dict( re.findall( r"\s([\w:.-]+)=\"([^\"]*)\"", row.group( 1 ) ) )
    if a.get( "n" ) == name and "sc" in a and "p" in a and ( scope is None or a[ "sc" ] == scope ):
        print( a[ "p" ] + "::" + a[ "sc" ] + "::" + a[ "n" ] ); sys.exit( 0 )
' parseBudget BudgetPlanner )"
if [ -n "$PID" ]; then ok "discovered scoped canonical id: $PID"; else no "could not discover BudgetPlanner::parseBudget id"; fi
# D5: --note-add normalizes a target's path component to ROOT-RELATIVE on write (strips the crawl's leading
# "./"), and --pack-task's notes section keys on that same normalized form — see notescheck.sh for the full
# root-relative-notes gate.
NORM_PID="${PID#./}"

runw --note-add="$PID: watch integer overflow when raw is INT_MAX" >/dev/null
GIT_DATE="$( cd "$WORK" && git log -1 --format=%cs HEAD )"

BUN="$TMP/bundle.xml"
# L1 (2026-09-19): the CLI default legend is compact — it spells <callers ...>/<sigs ...> inside its comment and omits the full
# legend's per-section truncation prose; the bundle/tiny/lens arms read real sections and that prose, so they ask for the full legend.
# PB1 (2026-11-19): the task NAMES applyBudget in backticks. <callers> is now the KEY BODY's own 1-hop callers
# (PT1 design D1), so the arms below — which are about run_budget_tests, the fixture's genuine 1-hop caller of
# applyBudget — have to pin WHICH body is served, or they are asserting a relationship to whichever decoy the
# ranker happened to head. KB1's rule (forkeybody.h) is the backtick span, so naming it is how a gate says
# "this body". The decoy words stay: they are what keeps run_budget_tests out of the candidate set itself.
runw --pack-task="parse budget planner decoy \`applyBudget\`" --legend=full > "$BUN"

# section presence
for tag in "<sigs" "<bodies " "<callers " "<notes " "<tests " "<tail "; do
    if grep -qF -- "$tag" "$BUN"; then ok "section present: ${tag}…"; else no "section missing: ${tag}"; fi
done

# section ORDER (fixed): ranking < bodies < callers < notes < tests < tail, by first byte offset
p_sigs="$(   byte_off "$BUN" "<sigs" )"
p_bodies="$( byte_off "$BUN" "<bodies " )"
p_callers="$(byte_off "$BUN" "<callers " )"
p_notes="$(  byte_off "$BUN" "<notes " )"
p_tests="$(  byte_off "$BUN" "<tests " )"
p_tail="$(   byte_off "$BUN" "<tail " )"
if [ -n "$p_sigs" ] && [ -n "$p_bodies" ] && [ -n "$p_callers" ] && [ -n "$p_notes" ] && [ -n "$p_tests" ] && [ -n "$p_tail" ] \
   && [ "$p_sigs" -lt "$p_bodies" ] && [ "$p_bodies" -lt "$p_callers" ] \
   && [ "$p_callers" -lt "$p_notes" ] && [ "$p_notes" -lt "$p_tests" ] && [ "$p_tests" -lt "$p_tail" ]; then
    ok "sections emitted in the FIXED order ranking < bodies < callers < notes < tests < tail"
else
    no "section order is wrong (sigs=$p_sigs bodies=$p_bodies callers=$p_callers notes=$p_notes tests=$p_tests tail=$p_tail)"
fi

# section 3: a 1-hop caller of the top symbols surfaces (run_budget_tests calls applyBudget, an anchor,
# but the 6-decoy fixture keeps run_budget_tests itself OUT of the d0/bodies cap — so it's a genuine d1)
grep -oE '<callers[^>]*>.*</callers>' "$BUN" | grep -qF 'n="run_budget_tests"' \
    && ok "section 3 (callers) surfaces the 1-hop caller run_budget_tests" || no "callers section did not surface run_budget_tests"

# ── R2: distance-aware detail allocation ──────────────────────────────────────────────────────────────────
# d0 (anchors): parseBudget/BudgetPlanner get a FULL BODY (section 2) — the deepest tier.
# NOTE: <bodies> embeds raw multi-line source verbatim (CDATA) — a plain single-line grep -oE can't bridge
# an embedded newline, so flatten a throwaway copy of the bundle to one line for these block extractions.
FLAT="$( tr '\n' ' ' < "$BUN" )"
CALLERS_BLOCK="$( printf '%s' "$FLAT" | grep -oE '<callers[^>]*>.*</callers>' )"
BODIES_BLOCK="$(  printf '%s' "$FLAT" | grep -oE '<bodies [^>]*>.*</bodies>'   )"
printf '%s' "$BODIES_BLOCK" | grep -qF 'n="parseBudget"' \
    && ok "R2 d0: parseBudget (an anchor) has a FULL BODY" || no "R2 d0: parseBudget missing from <bodies>"

# d1 (run_budget_tests, a 1-hop caller of the applyBudget anchor): a SIGNATURE (rel= + real signature text),
# and — the "no d1 bodies" half of the contract — it must NEVER also appear in <bodies>.
printf '%s' "$CALLERS_BLOCK" | grep -qE '<s[^>]*n="run_budget_tests"[^>]*rel="caller"[^>]*>int run_budget_tests\(\)</s>' \
    && ok "R2 d1: run_budget_tests carries a real one-line SIGNATURE + rel=\"caller\" (not a bare name row)" \
    || no "R2 d1: run_budget_tests missing its signature/rel in <callers>"
printf '%s' "$BODIES_BLOCK" | grep -qF 'n="run_budget_tests"' \
    && no "R2 REGRESSION: run_budget_tests (d1) got a FULL BODY too — d1 must stay signature-only" \
    || ok "R2 d1: run_budget_tests never gets a body, even though the budget could afford one"

# PB1 (2026-11-19): there is no <far> tier and no distance mask any more. The bundle's ranking IS --for's head,
# so a symbol with no call edge to the key body is not demoted to a name-only row — it keeps whatever row shape
# the head's own ladder gives it, which is the point of sharing the head. What survives from this arm is the
# part that is still a contract: a symbol that is neither the key body nor one of its callers gets NO body and
# NO caller row, however it is ranked.
printf '%s' "$BODIES_BLOCK"  | grep -qF 'n="unrelatedHelper"' && no "unrelatedHelper (not the key body) got a body"  || ok "unrelatedHelper is not served a body"
printf '%s' "$CALLERS_BLOCK" | grep -qF 'n="unrelatedHelper"' && no "unrelatedHelper (not a caller of the key body) got a row in <callers>" || ok "unrelatedHelper has no <callers> row"
grep -qF '<far ' "$BUN" \
    && no "the removed <far> tier is back in the bundle" || ok "no <far> tier: the ranking is --for's head, not a distance-masked window"

# section 4: the field note surfaces as a dated CDATA <note> on the top symbol
grep -oE '<notes[^>]*>.*</notes>' "$BUN" \
    | grep -qF '<note d="'"$GIT_DATE"'"><![CDATA[watch integer overflow when raw is INT_MAX]]></note>' \
    && ok "section 4 (notes) surfaces the field note (dated, CDATA-wrapped)" || no "notes section did not surface the field note"
grep -oE '<notes[^>]*>.*</notes>' "$BUN" | grep -qF 'id="'"$NORM_PID"'"' \
    && ok "section 4 targets the D5-normalized (root-relative) scoped canonical id" || no "notes section target id mismatch"

# section 5: the reaching test file surfaces (test_budget.cpp reaches applyBudget/parseBudget)
grep -oE '<tests[^>]*>.*</tests>' "$BUN" | grep -qF 'test/test_budget.cpp' \
    && ok "section 5 (tests) surfaces the reaching test file" || no "tests section did not surface the reaching test"

# xmllint on the fixture bundle
if xmllint --noout "$BUN" 2>/dev/null; then ok "fixture bundle is xmllint-clean (G4)"; else no "fixture bundle is not well-formed"; fi

# the header names every truncation (no silent caps): it must carry the per-section report line
grep -q 'sections in FIXED order ranking > key body > callers > notes > tests > tail' "$BUN" \
    && grep -qE 'ranking: (full|capped) \| bodies: .* \| callers: .* \| notes: .* \| tests: ' "$BUN" \
    && ok "header carries the per-section truncation report (no silent caps)" || no "header truncation report missing/incomplete"

# determinism ×3 (fixed notes file + fixed HEAD)
D1="$( runw --pack-task="parse budget planner decoy" )"
D2="$( runw --pack-task="parse budget planner decoy" )"
D3="$( runw --pack-task="parse budget planner decoy" )"
if { [ "$D1" = "$D2" ] && [ "$D2" = "$D3" ]; }; then ok "bundle is deterministic (byte-identical ×3)"; else no "bundle is non-deterministic"; fi

# ── 3) TINY budget → ranking-only, <bodies> present with shown="0" (R9 fix, W3-S 2026-08-19) ───────────────
# Before the fix, a budget too tight for the bodies section left bodiesStr empty and the WHOLE <bodies>
# element absent — "a zero means none found, never none exists" (CONTRIBUTING #3) says that is a lie by
# omission when real candidates existed (total=6 here). packTaskListSection's <callers>/<tests> siblings
# still degrade to fully absent (that is THEIR own, separately-scoped defect — not this item), so this arm
# only tightens the <bodies> assertion, from "absent" to "present with shown=0/capped=1/the true total".
TINY="$TMP/tiny.xml"
"$BIN" "$ROOT/src" --no-cache --pack-task="serialize signatures budget" --token-budget=50 --legend=full > "$TINY" 2>/dev/null
# PB1: total= on <bodies> is what qualified to be SERVED — 1 when a bodied key body exists — and the candidates
# not served are <bn> pointer rows inside the element, so a tiny budget reads shown="0" total="1" capped="1".
# The assertion this arm exists for is unchanged: the element is PRESENT, not absent, and says it kept nothing.
if grep -qF '<sigs' "$TINY" \
   && grep -qE '<bodies shown="0" total="1" capped="1"[^>]*>' "$TINY" \
   && ! grep -qF '<callers ' "$TINY" && ! grep -qF '<tests ' "$TINY" \
   && grep -qE 'bodies: kept 0 of 1' "$TINY"; then
    ok "tiny budget: <sigs> survives, <bodies shown=\"0\"> is PRESENT (not absent), other sections omitted"
else
    no "tiny-budget degradation wrong (expected <sigs> + <bodies shown=\"0\" total=\"N\" capped=\"1\">)"
    head -c 400 "$TINY"; echo
fi
if xmllint --noout "$TINY" 2>/dev/null; then ok "tiny-budget bundle is xmllint-clean"; else no "tiny-budget bundle is not well-formed"; fi

# ── 4) budget ceiling respected across several --token-budget values (real src/ tree, exercises trimming) ──
# runRel (not "$ROOT/src"): see the W3-S item-6 note by ceiling_bytes()'s definition above.
for tb in 2000 4000 8000; do
    OUT="$TMP/b$tb.xml"
    runRel --no-cache --pack-task="serialize signatures budget payload trim" --token-budget=$tb > "$OUT" 2>/dev/null
    bytes="$( wc -c < "$OUT" | tr -d ' ' )"
    ceil="$( ceiling_bytes "$tb" )"
    { [ "$bytes" -le "$ceil" ]; } \
        && ok "budget respected: --token-budget=$tb → $bytes B <= ceiling×tol=$ceil B" \
        || no "budget EXCEEDED: --token-budget=$tb → $bytes B > ceiling×tol=$ceil B"
    xmllint --noout "$OUT" 2>/dev/null || no "bundle at --token-budget=$tb is not well-formed"
done

# default (16K since 2026-12-21; 6K before) budget is xmllint-clean + within its own ceiling — runRel, same item-6 reason as arm 4 above.
DEF="$TMP/def.xml"
runRel --no-cache --pack-task="serialize signatures budget payload trim" > "$DEF" 2>/dev/null
defbytes="$( wc -c < "$DEF" | tr -d ' ' )"; defceil="$( ceiling_bytes 16000 )"
if { [ "$defbytes" -le "$defceil" ]; }; then ok "default 16K-token budget within ceiling ($defbytes <= $defceil)"; else no "default budget exceeded ceiling ($defbytes > $defceil)"; fi
if xmllint --noout "$DEF" 2>/dev/null; then ok "default bundle is xmllint-clean"; else no "default bundle is not well-formed"; fi

# ── 5) --for is UNPERTURBED: pack-task's ranking is the SAME ranking --for emits (shared computeLensRanking) ─
#
# THE ARM USED TO BE BLIND (PR #1, run 30732976779, asan (ubuntu-24.04)). It piped both runs straight into
# grep with `2>/dev/null`, so it kept ONE bit — the extracted path — and threw away the exit code, stderr,
# and the emitted bytes. CI reported exactly `for= pack=…/src/serialize.h` and nothing else, which is the
# SAME observation for at least four different causes:
#   (a) --for aborted (a sanitizer report / an ASSUME panic) and wrote nothing — rc and stderr both discarded;
#   (b) --for emitted an EMPTY payload, `<sigs capped="1"></sigs>` (serialize.h's ladder drops every <f>
#       once sigsBudget clamps toward 1), which is a real product defect and a real thing to see;
#   (c) the <sigs>/<f> shape changed and only the EXTRACTOR broke — a gate bug, not a product bug;
#   (d) the ranking genuinely diverged — the only cause the message actually named.
# Not reproducible on macos-14/arm64 or on ubuntu-24.04/aarch64 under the identical ASan stack and the
# identical env (checked at this commit, in a clean clone at the CI path), so the next run has to identify
# itself. Keep BOTH runs' rc, stderr and bytes, and report whichever of (a)-(d) the evidence shows.
Q="serialize signatures budget payload"
run_lens(){                                    # $1 = tag, $2… = the flags; sets rc_<tag>, and leaves $TMP/<tag>.{xml,err}
    local tag="$1"; shift
    "$BIN" "$ROOT/src" --no-cache "$@" >"$TMP/$tag.xml" 2>"$TMP/$tag.err"
    printf '%s' "$?"
}
# RE-PINNED: P7 (terminality round A, lane R, 2026-09-05): the lens <sigs> is FLAT — <d … p="FILE" … r=N> rows in rank order, no <f p=> wrapper (test/forrankordercheck.sh) — the top file is the r=1 row's p=
top_file(){ grep -oE '<sigs[^>]*><d [^>]*>' "$1" | head -1 | grep -oE ' p="[^"]*"' | head -1 | sed -E 's/^ p="//; s/"$//'; }
lens_evidence(){                               # the four-way discriminator, printed only on failure
    local tag="$1" rc="$2"
    printf '    [%s] rc=%s  bytes=%s\n' "$tag" "$rc" "$( wc -c <"$TMP/$tag.xml" | tr -d ' ' )"
    [ -s "$TMP/$tag.err" ] && { printf '    [%s] stderr:\n' "$tag"; sed -n '1,12p' "$TMP/$tag.err" | sed "s/^/      /"; }
    printf '    [%s] sigs region: %s\n' "$tag" "$( grep -oE '<sigs[^>]*>.{0,120}' "$TMP/$tag.xml" | head -1 )"
    return 0
}
FOR_RC="$(  run_lens forlens  --for="$Q" )"
PACK_RC="$( run_lens packlens --pack-task="$Q" --legend=full )"
FOR_TOPF="$(  top_file "$TMP/forlens.xml" )"
PACK_TOPF="$( top_file "$TMP/packlens.xml" )"
if [ "$FOR_RC" -ne 0 ] || [ "$PACK_RC" -ne 0 ]; then
    # cause (a): name the crash instead of mis-reporting it as a ranking divergence
    no "--for/--pack-task did not exit 0 (for rc=$FOR_RC pack rc=$PACK_RC) — the ranking comparison below is moot"
    lens_evidence forlens "$FOR_RC"; lens_evidence packlens "$PACK_RC"
elif [ -z "$FOR_TOPF" ] || [ -z "$PACK_TOPF" ]; then
    # causes (b)/(c): both exited 0, so the payload really is empty or the shape really did move
    no "no top file extractable (for='$FOR_TOPF' pack='$PACK_TOPF') — empty <sigs> payload, or the <sigs>/<f> shape moved"
    lens_evidence forlens "$FOR_RC"; lens_evidence packlens "$PACK_RC"
elif [ "$FOR_TOPF" = "$PACK_TOPF" ]; then
    ok "--for ranking is unperturbed: pack-task's top file == --for's top file ($FOR_TOPF)"
else
    # cause (d): the real assertion, now the only thing this message can mean
    no "pack-task ranking diverges from --for (for=$FOR_TOPF pack=$PACK_TOPF)"
fi
# --for is itself deterministic + well-formed with the feature compiled in. NOTE: two EMPTY outputs are
# byte-identical, so this arm passed vacuously in the run above — require non-empty before comparing.
F1="$( "$BIN" "$ROOT/src" --no-cache --for="$Q" 2>/dev/null )"; F2="$( "$BIN" "$ROOT/src" --no-cache --for="$Q" 2>/dev/null )"
{ [ -n "$F1" ] && [ "$F1" = "$F2" ]; } && ok "--for stays deterministic with --pack-task compiled in" \
    || no "--for non-deterministic or empty (bytes: ${#F1} vs ${#F2})"

# ── 6) hostile note text stays xmllint-clean in the bundle ────────────────────────────────────────────────
runw --note-add="$PID: danger ]]> <script>alpha & beta --> end" >/dev/null
runw --pack-task="parse budget planner decoy" | xmllint --noout - 2>/dev/null \
    && ok "hostile note text (incl. ]]>) keeps the bundle xmllint-clean" || no "hostile note text broke bundle well-formedness"

# ── 7) F4 — a --token-budget=1 ranking-section share must NOT invert into an unlimited section: cap(frac) can
#    floor a tiny bundleBudget × 0.45 to 0, and 0 means "no cap" to packSignatures downstream (its own "0 = no
#    budget" convention) — so an UNFLOORED cap() at budget=1 produced a BIGGER bundle than budget=2. Gate:
#    budget=1 output <= budget=2 output, in bytes, on the real src/ tree (exercises the trim ladder for real).
B1="$TMP/budget1.xml"; B2="$TMP/budget2.xml"
"$BIN" "$ROOT/src" --no-cache --pack-task="serialize signatures budget payload trim" --token-budget=1 > "$B1" 2>/dev/null
"$BIN" "$ROOT/src" --no-cache --pack-task="serialize signatures budget payload trim" --token-budget=2 > "$B2" 2>/dev/null
b1bytes="$( wc -c < "$B1" | tr -d ' ' )"; b2bytes="$( wc -c < "$B2" | tr -d ' ' )"
{ [ "$b1bytes" -le "$b2bytes" ]; } \
    && ok "F4: --token-budget=1 ($b1bytes B) <= --token-budget=2 ($b2bytes B) — no 0-floor inversion" \
    || no "F4 REGRESSION: --token-budget=1 ($b1bytes B) > --token-budget=2 ($b2bytes B) — the 0-floor inversion is back"
if xmllint --noout "$B1" 2>/dev/null; then ok "F4: --token-budget=1 bundle is xmllint-clean"; else no "F4: --token-budget=1 bundle is not well-formed"; fi
if xmllint --noout "$B2" 2>/dev/null; then ok "F4: --token-budget=2 bundle is xmllint-clean"; else no "F4: --token-budget=2 bundle is not well-formed"; fi

# ── 8) F5 — --token-budget beyond INT_MAX must not go negative / crash (UBSan aborts on the size_t->int
#    narrowing this used to do; release wrapped negative and read as effectively unlimited). Sanity-only: the
#    binary must still exit cleanly with a well-formed, non-huge bundle (a real "ceiling" ceiling is meaningless
#    at this scale — the point is no negative/garbage header and no crash).
HUGE="$TMP/huge.xml"
"$BIN" "$ROOT/src" --no-cache --pack-task="serialize signatures budget payload trim" --token-budget=3000000000 > "$HUGE" 2>/dev/null
HUGE_RC=$?
{ [ "$HUGE_RC" = 0 ]; } && ok "F5: --token-budget=3000000000 exits cleanly (rc=$HUGE_RC, no UBSan abort)" \
    || no "F5: --token-budget=3000000000 exited abnormally (rc=$HUGE_RC)"
grep -qE 'budget="-|target, ceiling -' "$HUGE" \
    && no "F5 REGRESSION: header carries a negative budget/ceiling value" \
    || ok "F5: header carries no negative budget/ceiling value"
if xmllint --noout "$HUGE" 2>/dev/null; then ok "F5: --token-budget=3000000000 bundle is xmllint-clean"; else no "F5: --token-budget=3000000000 bundle is not well-formed"; fi

# ── RENDER: a section whose render FAILS is marked, named on the root, and never breaks the JSON ─────────────
# packTaskRenderToString kept only Rendered::text, so a failed ranking/bodies render was an empty string: the XML
# lost the section with a ledger saying "ranking: full", and the JSON wrote `"ranking":` with no value — not JSON
# (CodeRabbit on #295). INFRA_FAULT_RENDER_EMIT_THROW=1 (infra/emit.h) makes every renderToString fail; it is
# compiled out under NDEBUG together with the DISCLOSE trace, so the trace on stderr is the proof the switch is live.
RFX="$TMP/renderfix"; mkdir -p "$RFX"
printf 'int helper( int x )\n{\n    return x * 2;\n}\nint compute( int y )\n{\n    return helper( y ) + 1;\n}\n' > "$RFX/a.cpp"
"$BIN" "$RFX" --pack-task="compute helper" --no-cache >"$TMP/rf_ok.xml" 2>/dev/null; rcOK=$?
INFRA_FAULT_RENDER_EMIT_THROW=1 "$BIN" "$RFX" --pack-task="compute helper" --no-cache >"$TMP/rf.xml" 2>"$TMP/rf.err"; rcX=$?
INFRA_FAULT_RENDER_EMIT_THROW=1 "$BIN" "$RFX" --pack-task="compute helper" --json --no-cache >"$TMP/rf.json" 2>/dev/null; rcJ=$?
if [ "$rcOK" = 0 ] && grep -q '<sigs' "$TMP/rf_ok.xml" && ! grep -q 'render_failed' "$TMP/rf_ok.xml"; then
    ok "RENDER control: an unfaulted bundle has its sections and no render_failed="
else
    no "RENDER control: the unfaulted bundle is not clean (exit $rcOK)"
fi
if grep -q 'emitter THREW' "$TMP/rf.err"; then
    RFROOT="$( grep -o '<ctx [^>]*>' "$TMP/rf.xml" | head -1 )"
    { [ "$rcX" = 0 ] && printf '%s' "$RFROOT" | grep -q 'render_failed="ranking,bodies' ; } \
        && ok "RENDER: the root names the sections whose render failed ($( printf '%s' "$RFROOT" | grep -o 'render_failed="[^"]*"' ))" \
        || no "RENDER: a failed section render left no render_failed= on the root (exit $rcX): $RFROOT"
    grep -q '<sigs render_failed="1">' "$TMP/rf.xml" && grep -q '<bodies [^>]*render_failed="1"' "$TMP/rf.xml" \
        && ok "RENDER: the ranking and bodies sections are present and marked render_failed=\"1\"" \
        || no "RENDER: a failed section is absent or unmarked: $( grep -o '<sigs[^>]*>\|<bodies[^>]*>' "$TMP/rf.xml" | tr '\n' ' ' )"
    if xmllint --noout "$TMP/rf.xml" 2>/dev/null; then
        ok "RENDER: the faulted bundle is well-formed XML"
    else
        no "RENDER: the faulted bundle fails xmllint"
    fi
    if [ "$rcJ" = 0 ] && python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); sys.exit(0 if d.get("ranking",1) is None and d.get("bodies",1) is None and "ranking" in d.get("render_failed","") else 1)' "$TMP/rf.json" 2>/dev/null; then
        ok "RENDER: --json stays valid JSON: ranking/bodies null, render_failed names them"
    else
        no "RENDER: --json under a failed render is not valid JSON or does not say so (exit $rcJ): $( head -c 300 "$TMP/rf.json" )"
    fi
else
    printf '  INFO  RENDER: this binary compiles fault switches out (NDEBUG); the failed-render arm is proved on the plain-flavour leg\n'
fi

echo
# ── ARM E of the paging spec (upstream issue #294, corrected scope): the pack-task bundle continuation ──
# --pack-task under --token-budget cuts sections tail-first and discloses them, but --offset/--limit are
# refused today, so the cut has no resumable handle. RED on the pre-change binary by design. Once the
# continuation exists: a continuation page (offset>0) that serves BELOW-CLIFF candidates must carry its
# OWN disclosed set marker (a tier=/"below-cliff"-shaped attribute) so a consumer never reads
# cliff-rejected content as relevant — the packtask.h:1690 lesson (two dialects, one count) says the
# continuation must not borrow page 1's label. And offset=0 must be byte-identical to the un-paged answer.
echo "=== ARM E: paged pack-task — own tier marker on continuation pages; offset=0 byte-identical ==="
"$BIN" "$ROOT" --pack-task="rank symbols by pagerank" --token-budget=800 --offset=0 >"$TMP/e_page0" 2>/dev/null
"$BIN" "$ROOT" --pack-task="rank symbols by pagerank" --token-budget=800 --offset=3 >"$TMP/e_page3" 2>/dev/null
"$BIN" "$ROOT" --pack-task="rank symbols by pagerank" --token-budget=800 >"$TMP/e_nopage" 2>/dev/null

python3 - "$TMP" <<'PY'
import os, sys, xml.etree.ElementTree as ET

tmp = sys.argv[1]
problems = []

def load(name):
    path = os.path.join(tmp, name)
    if not os.path.exists(path) or os.path.getsize(path) == 0:
        problems.append(f"{name}: no output — the pack-task continuation does not exist yet "
                        "(today --token-budget refuses --offset; that refusal IS this arm's recorded red)")
        return None
    raw = open(path, encoding="utf-8", errors="replace").read()
    try:
        return ET.fromstring(raw), raw
    except ET.ParseError as e:
        problems.append(f"{name}: not parseable XML ({e})"); return None

p0 = load("e_page0"); p3 = load("e_page3")
nopage = os.path.join(tmp, "e_nopage")
if p0 is not None and os.path.exists(nopage) and os.path.getsize(nopage) > 0:
    if p0[1] != open(nopage, encoding="utf-8", errors="replace").read():
        problems.append("e_page0: offset=0 is NOT byte-identical to the un-paged pack-task — the regression floor is broken")
if p3 is not None:
    root, _ = p3
    a = root.attrib
    tier = a.get("tier") or a.get("set") or ""
    if not tier:
        problems.append('e_page3: a continuation page carries no own set marker (tier=/set=) — '
                        "below-cliff content must never borrow page 1's relevance label")

# mutation: the marker check can fail — a fabricated bare continuation page must be DETECTED
mut = ET.fromstring('<pack shown="3" total="9" capped="1" has_more="1" next_offset="9"/>').attrib
if not (mut.get("tier") or mut.get("set")):
    print("  PASS  (E) mutation: a bare continuation page (no tier marker) IS detected")
else:
    problems.append("mutation: the tier-marker check cannot fail")

for p in problems: print("  FAIL  " + p)
sys.exit(1 if problems else 0)
PY
[ $? = 0 ] && ok 'ARM E: paged pack-task carries its own tier marker; offset=0 is byte-identical' \
               || no 'ARM E: the pack-task continuation contract (upstream issue #294) does not hold — see FAIL lines above'

[ "$fail" = 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
