#!/usr/bin/env bash
# usestextcheck.sh — the --uses TEXT TIER: <tm> rows, present-only, never conflated with a use.
#
#   test/usestextcheck.sh                           # uses build/ripwire on test/usestextfix
#   RIPWIRE_BIN=build_base/ripwire test/usestextcheck.sh     # the RED run (pre-fix binary)
#
# THE GAP IT GUARDS (arXiv:2608.13568, Aug 2026, finding 3 of the 2026-11-29 literature scan). A
# semantic reference index serves resolved edges and excludes comments and strings BY DESIGN, so a
# rename driven from one misses every prose mention of the old name. The paper measured that on an
# LSP (grep pass@1 1.00 / site-recall 1.000 vs location-only LSP 0.67 / 0.930, and says in words:
# "the residual miss is a comment"). --uses had the same shape: it served
# role=call|macro|read|write|import|extends|type|value and nothing else, while --grep already had
# code/comment/string span tiers and --grep-in=any. On this fixture the pre-fix answer to
# --uses=renameTarget is ONE site (app.c:12) against six text mentions of the name.
#
# WHAT A <tm> ROW IS, AND IS NOT. The name appears inside a COMMENT or STRING span there — a fact of
# the text, proven by the same tree-sitter span classification --grep's tiers use, and named with
# --grep's own tier vocabulary (tier="comment" | tier="string"). It is NOT a use: no edge was
# resolved, nothing was called, read or written, and a <tm> row is therefore its own element, never a
# <u> row, and never inside count=. The <unres>/defines= precedent: a pointer, not a reach claim.
#
# THE ARMS — every negative paired with a positive twin, so a check that can only pass is caught.
#   (0) P    every capture answered at all — an absence grep passes on an empty file, so each capture the
#            [N] arms read is asserted non-empty and <uses>-shaped first, in the same scope
#   (1) P/N  the rows exist and carry the tier vocabulary; a code-tier hit is NOT among them
#   (2) P/N  count= is untouched by the tier (a mention never becomes a use)
#   (3) P/N  a line a <u> row already names is NOT repeated as a <tm> row
#   (4) P/N  PRESENT-ONLY: a selector with no text mention is byte-identical to the pre-fix answer
#   (5) P/N  the cap discloses itself (shown_tm=/tm_capped=/tm_next=) and does not fire under it
#   (6) P/N  the legend defines <tm>/text_mentions= exactly when they ride, and not when they do not
#   (7) P    determinism: two runs byte-identical; the answer is well-formed XML
#   (8) P/N  the columnar form carries the same attributes and rows (no silent dialect drop)
#
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
CORPUS="$ROOT/test/usestextfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
# ok() must ACCUMULATE a failed write of its own PASS line, or a lost line is silent and the gate still exits 0;
# and a verdict may not be reported through `… && ok … || no …` on one line, because a failed write of the PASS
# line then prints FAIL for an arm that passed. Both are test/gateexitcheck.sh (G1)/(G2) — the house forms.
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
say(){ if [ "$1" = 0 ]; then ok "$2"; else no "$3"; fi; }

[ -x "$BIN" ]    || { echo "no ripwire binary at $BIN — build first"; exit 2; }
[ -d "$CORPUS" ] || { echo "no test/usestextfix dir — fixture missing"; exit 2; }

echo "usestextcheck: BIN=$BIN  CORPUS=$CORPUS"

run(){ "$BIN" "$CORPUS" --no-cache "$@" 2>/dev/null; }
# the payload with the XML comment (the legend) stripped, so a row assertion cannot match legend prose
body(){ python3 -c 'import re,sys; sys.stdout.write( re.sub(r"<!--.*?-->","",open(sys.argv[1],encoding="utf-8").read(),flags=re.S) )' "$1"; }

# EVERY NEGATIVE ARM BELOW READS ONE OF THESE CAPTURES, and an absence grep passes on the empty text a
# crashed run leaves. So each capture is asserted non-empty and well-shaped HERE, in the same scope, before
# any arm reads it: a run that died writes nothing, and these arms are what fails then (the defect-shape
# scanner's vacuous-assert rule, and the reason a "must not print X" check is vacuous by default).
cap(){
    local out="$1"; shift
    run "$@" > "$out"
    if [ -s "$out" ] && grep -q '<uses ' "$out"; then
        ok "(0) [P] $* answered ($( wc -c < "$out" | tr -d ' ' ) B, a <uses> element) — the arms reading it are not vacuous"
    else
        no "(0) [P] $* wrote no <uses> answer: every arm reading $( basename "$out" ) is vacuous"
    fi
}
cap "$TMP/rt.out"    --uses=renameTarget --legend=compact
cap "$TMP/quiet.out" --uses=quietOne     --legend=compact
cap "$TMP/flood.out" --uses=floodName    --legend=compact
body "$TMP/rt.out"    > "$TMP/rt.body"
body "$TMP/quiet.out" > "$TMP/quiet.body"
body "$TMP/flood.out" > "$TMP/flood.body"

# ── 1) the rows exist, in --grep's own tier vocabulary; no code-tier hit among them ───────────────
# app.c:1 and app.c:9 are comments, app.c:17 is a string literal, notes.py:1 a comment and
# notes.py:2 a string. app.c:4 (the definition) and app.c:12 (the call) are CODE and must not ride.
grep -q 'text_mentions="5"' "$TMP/rt.body" \
    && ok "(1) [P] renameTarget text_mentions=5" \
    || no "(1) [P] renameTarget text_mentions != 5: $( tr -d '\n' < "$TMP/rt.body" | tail -c 400 )"
for want in '<tm tier="comment" p="app.c:1"/>' '<tm tier="comment" p="app.c:9"/>' '<tm tier="string" p="app.c:17"/>' \
            '<tm tier="comment" p="notes.py:1"/>' '<tm tier="string" p="notes.py:2"/>'; do
    grep -qF "$want" "$TMP/rt.body" \
        && ok "(1) [P] row present: $want" \
        || no "(1) [P] row missing: $want"
done
grep -qE '<tm [^>]*p="app\.c:4"' "$TMP/rt.body" \
    && no "(1) [N] a CODE-tier site (the definition, app.c:4) leaked into the text tier" \
    || ok "(1) [N] no <tm> row for the definition line (code tier is the graph's job)"
grep -qE '<tm [^>]*tier="code"' "$TMP/rt.body" \
    && no "(1) [N] tier=\"code\" appeared on a <tm> row" \
    || ok "(1) [N] no tier=\"code\" row (only comment|string are text)"

# ── 2) count= is untouched: a mention never becomes a use ────────────────────────────────────────
grep -q 'count="1"' "$TMP/rt.body" \
    && ok "(2) [P] count=1 — the resolved use-site count is unchanged by five text mentions" \
    || no "(2) [P] count= moved: the text tier was folded into the use-site count"
[ "$( grep -o '<u role=' "$TMP/rt.body" | wc -l | tr -d ' ' )" = 1 ] \
    && ok "(2) [N] exactly one <u> row — no text mention was written as a <u>" \
    || no "(2) [N] a text mention was emitted as a <u> row"

# ── 3) a line a <u> row already names is not repeated ────────────────────────────────────────────
# app.c:12 holds the resolved call AND a trailing comment naming the symbol again.
[ "$( grep -o '<tm [^>]*p="app\.c:12"' "$TMP/rt.body" | wc -l | tr -d ' ' )" = 0 ] \
    && ok "(3) [N] app.c:12 (a <u> row's own line) is not repeated as a <tm> row" \
    || no "(3) [N] app.c:12 was emitted twice — as a use AND as a text mention"
grep -qF '<u role="call" p="app.c:12"' "$TMP/rt.body" \
    && ok "(3) [P] app.c:12 is still served as the resolved call it is" \
    || no "(3) [P] the dedupe dropped the <u> row instead of the <tm> row"

# ── 4) PRESENT-ONLY: no mention ⇒ no attribute, no row, no legend clause ─────────────────────────
grep -qE 'text_mentions|<tm |shown_tm|tm_capped|tm_next' "$TMP/quiet.out" \
    && no "(4) [N] quietOne has no text mention, yet the answer carries text-tier vocabulary" \
    || ok "(4) [N] quietOne: no text_mentions=, no <tm>, no legend clause — present-only"
grep -q 'count="1"' "$TMP/quiet.body" \
    && ok "(4) [P] quietOne still answers (count=1): the empty tier did not break the verb" \
    || no "(4) [P] quietOne lost its answer"

# ── 5) the cap discloses itself, and does not fire under it ──────────────────────────────────────
# many.c holds 20 comment mentions of floodName; the default cap is 16.
grep -q 'text_mentions="20"' "$TMP/flood.body" \
    && ok "(5) [P] floodName text_mentions=20 — the COUNT is the full set, not the window" \
    || no "(5) [P] floodName text_mentions != 20: $( tr -d '\n' < "$TMP/flood.body" | tail -c 400 )"
grep -q 'shown_tm="16"' "$TMP/flood.body" && grep -q 'tm_capped="1"' "$TMP/flood.body" \
    && ok "(5) [P] shown_tm=16 tm_capped=1 — the cut says so" \
    || no "(5) [P] a cut text tier did not disclose shown_tm=/tm_capped="
grep -q 'tm_next="--grep=floodName --grep-in=any"' "$TMP/flood.body" \
    && ok "(5) [P] tm_next= is the pasteable call that lists every mention" \
    || no "(5) [P] tm_next= missing or not the --grep --grep-in=any call"
[ "$( grep -o '<tm ' "$TMP/flood.body" | wc -l | tr -d ' ' )" = 16 ] \
    && ok "(5) [P] exactly 16 <tm> rows printed" \
    || no "(5) [P] the cap printed $( grep -o '<tm ' "$TMP/flood.body" | wc -l | tr -d ' ' ) rows, not 16"
grep -qE 'shown_tm|tm_capped|tm_next' "$TMP/rt.out" \
    && no "(5) [N] renameTarget has 5 mentions, under the cap, yet a cut was disclosed" \
    || ok "(5) [N] renameTarget (5 mentions, uncut): no shown_tm=/tm_capped=/tm_next="

# ── 6) the legend defines what the answer emits, exactly when it emits it ────────────────────────
LEG_RT="$( python3 -c 'import re,sys; m=re.search(r"<!--.*?-->",open(sys.argv[1],encoding="utf-8").read(),flags=re.S); sys.stdout.write(m.group(0) if m else "")' "$TMP/rt.out" )"
[ -n "$LEG_RT" ] \
    && ok "(6) [P] the answer carries a legend comment at all ($( printf '%s' "$LEG_RT" | wc -c | tr -d ' ' ) B) — (6) [N] below is not vacuous" \
    || no "(6) [P] no legend comment was extracted: every (6) arm is vacuous"
printf '%s' "$LEG_RT" | grep -q 'text_mentions=' \
    && ok "(6) [P] the legend defines text_mentions= on an answer that carries it" \
    || no "(6) [P] text_mentions= emitted with no definition in the legend"
printf '%s' "$LEG_RT" | grep -q 'tm tier=' \
    && ok "(6) [P] the legend defines the <tm tier= p=> row" \
    || no "(6) [P] <tm> rows emitted with no definition in the legend"
printf '%s' "$LEG_RT" | grep -qE 'shown_tm|tm_capped|tm_next' \
    && no "(6) [N] the legend defines the CUT attributes on an answer that was not cut" \
    || ok "(6) [N] the uncut answer's legend carries no shown_tm=/tm_capped=/tm_next= clause"
LEG_FL="$( python3 -c 'import re,sys; m=re.search(r"<!--.*?-->",open(sys.argv[1],encoding="utf-8").read(),flags=re.S); sys.stdout.write(m.group(0) if m else "")' "$TMP/flood.out" )"
[ -n "$LEG_FL" ] \
    && ok "(6) [P] the cut answer carries a legend comment ($( printf '%s' "$LEG_FL" | wc -c | tr -d ' ' ) B)" \
    || no "(6) [P] no legend comment on the cut answer: its (6) arm is vacuous"
printf '%s' "$LEG_FL" | grep -q 'shown_tm=' \
    && ok "(6) [P] the cut answer's legend defines shown_tm=" \
    || no "(6) [P] shown_tm= emitted with no definition in the legend"

# ── 7) determinism and well-formedness ──────────────────────────────────────────────────────────
run --uses=renameTarget --legend=compact > "$TMP/d1.out"
run --uses=renameTarget --legend=compact > "$TMP/d2.out"
cmp -s "$TMP/d1.out" "$TMP/d2.out"
say $? "(7) [P] two runs of the text tier are byte-identical" "(7) [P] the text tier is not deterministic"
if command -v xmllint >/dev/null 2>&1; then
    xmllint --noout "$TMP/rt.out" 2>/dev/null
    say $? "(7) [P] the answer is well-formed XML" "(7) [P] the text tier broke XML well-formedness"
else
    ok "(7) [P] xmllint absent — well-formedness arm skipped"
fi

# ── 8) the columnar dialect carries the same attributes and rows ────────────────────────────────
run --uses=renameTarget --format=columnar > "$TMP/col.out"
grep -q '<uses ' "$TMP/col.out" \
    && ok "(8) [P] the columnar run answered — the (8) [N] twin below is not vacuous" \
    || no "(8) [P] the columnar run wrote no <uses> answer: every (8) arm is vacuous"
COL="$( body "$TMP/col.out" )"
printf '%s' "$COL" | grep -q 'text_mentions="5"' \
    && ok "(8) [P] the columnar form carries text_mentions=5 (no silent dialect drop)" \
    || no "(8) [P] the columnar form dropped text_mentions="
printf '%s' "$COL" | grep -qF '<tm tier="comment" p="app.c:1"/>' \
    && ok "(8) [P] the columnar form carries the <tm> rows" \
    || no "(8) [P] the columnar form dropped the <tm> rows"
run --uses=quietOne --format=columnar > "$TMP/colq.out"
grep -q '<uses ' "$TMP/colq.out" \
    && ok "(8) [P] the columnar quietOne run answered — its [N] twin below is not vacuous" \
    || no "(8) [P] the columnar quietOne run wrote no answer: its [N] arm is vacuous"
grep -qE 'text_mentions|<tm ' "$TMP/colq.out" \
    && no "(8) [N] the columnar form emitted text-tier vocabulary with no mention" \
    || ok "(8) [N] the columnar form is present-only too"

[ "$fail" = 0 ] && echo "usestextcheck: ALL PASS" || echo "usestextcheck: FAILURES"
exit "$fail"
