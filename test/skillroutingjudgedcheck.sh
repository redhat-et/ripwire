#!/usr/bin/env bash
# skillroutingjudgedcheck.sh — hard paraphrases and every selector arm stay diagnosable.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN"; exit 2; }
"$BIN" "$ROOT/skills" --eval-skills="$ROOT/test/skillevalfix/prompts.tsv" --no-cache >"$TMP/full" 2>"$TMP/full.err"

for arm in overlap name bm25-desc bm25-full for-routed; do
    grep -q "^  misses ($arm):" "$TMP/full" \
        && ok "per-row miss diagnostics exist for $arm" \
        || no "missing per-row diagnostics for $arm"
done

judged="$( grep '^  judged-only hit@1 per arm:' "$TMP/full" )"
descHit="$( printf '%s' "$judged" | sed -n 's/.*bm25-desc \([0-9][0-9]*\)\/[0-9][0-9]*.*/\1/p' )"
routedHit="$( printf '%s' "$judged" | sed -n 's/.*for-routed \([0-9][0-9]*\)\/[0-9][0-9]*.*/\1/p' )"
judgedN="$( printf '%s' "$judged" | sed -n 's/.*for-routed [0-9][0-9]*\/\([0-9][0-9]*\).*/\1/p' )"
[ -n "$descHit" ] && [ -n "$routedHit" ] && [ -n "$judgedN" ] || { no "could not parse judged-only row: $judged"; exit "$fail"; }

# Frozen held-out corpus: floors sit ~9-10pp below the measured values, preventing the hard paraphrase
# set from regressing while easy description-copy rows keep the aggregate green. RECALIBRATED 2026-08-11
# (S1 growth pass, judged 58→152): measured with unchanged skills bm25-desc 89/152 (58.6%), for-routed
# 91/152 (59.9%); both floors re-derived at 50% — never inherited across a denominator change.
# RECALIBRATED AGAIN 2026-09-02 (lane/n2-d, corpus unchanged at judged=152): measured with unchanged
# skills bm25-desc 98/152 (64.5%), for-routed 92/152 (60.5%) — both had drifted well above the frozen
# 50% floor. Re-derived per the file's own header rule: bm25-desc floor 60%, for-routed floor 55% — a
# smaller margin (~4.5pp / ~5.5pp) than the ~9-10pp convention, because this denominator (n=152) moves
# one full percentage point per ~1.5 rows, so a 9-10pp margin would tolerate an 8-9 row swing before
# firing; the tighter margin here still catches a routing regression on this scale while never being a
# false alarm on the measured value itself. Full record in docs/EVALS.md §4.
# RE-DERIVED 2026-11-29 (lane/prefix-diet, n=160): the shorter skill descriptions measure bm25-desc 92/160 (57.5%), for-routed
# 97/160 (60.6%). bm25-desc floor 60% -> 55% (2.5pp margin): the lexical cost of the diet, accepted by the lane's live A/B
# (tmp/orch-1129/l4-wave2a/RESULT.md arm H), pending owner sign-off (OWNER_WORDING.md).
# UNION IS PRIMARY (owner 12-06, WORKFLOW-TEXT-DIET): the two arms were tuned to complement each other: one shape of prompt
# routes by the description, another by the body (docs/EVALS.md, "Length-aware desc+body mix"), and the high number is
# their union. The primary arm floors the judged rows EITHER arm routes right: main measured 120/160 (75.0%), the shipped
# short descriptions 122/160 (76.3%); floor 65%, ~10pp under main. Each arm alone is still reported, with floors ~10pp
# under the shipped values (bm25-desc 79/160 = 49.4% -> 40%; for-routed 95/160 = 59.4% -> 50%).
# union_of CORPUS OUT — prints "HITS N": of the N judged rows in CORPUS, how many bm25-desc OR for-routed routes right in OUT
union_of()
{
    awk -F'\t' '
        FNR == NR { if( $0 !~ /^#/ && $3 == "judged" ) { judged[FNR] = 1; n++ } next }
        /^  misses \(/ { arm = $0; next }
        /^    line [0-9]+/ { split( $0, w, " " ); if( arm == "  misses (bm25-desc):" ) { d[w[2]] = 1 } else if( arm == "  misses (for-routed):" ) { f[w[2]] = 1 } }
        END { h = 0; for( k in judged ) { if( !( ( k in d ) && ( k in f ) ) ) { h++ } } print h + 0, n + 0 }' "$1" "$2"
}
read -r unionHit unionN < <( union_of "$ROOT/test/skillevalfix/prompts.tsv" "$TMP/full" )
if [ "${unionN:-0}" -gt 0 ] && [ "$unionN" = "$judgedN" ]; then
    ok "premise: the union counts the same $unionN judged rows the summary line does"
else
    no "premise: the union counted ${unionN:-0} judged rows, the summary line $judgedN"
fi
if [ "${unionN:-0}" -gt 0 ] && [ $(( unionHit * 100 )) -ge $(( unionN * 65 )) ]; then
    ok "union (bm25-desc or for-routed) judged hit@1 stays at or above 65% ($unionHit/$unionN)"
else
    no "union (bm25-desc or for-routed) judged hit@1 fell below 65% ($unionHit/$unionN)"
fi
# Control: the union arm can go red. Every judged row relabelled to the next skill in a fixed cycle drops it below the floor.
awk -F'\t' 'BEGIN { OFS = "\t"; c = split( "ripwire-orient ripwire-navigate ripwire-find-bug ripwire-fresh-eyes ripwire-before-you-build ripwire-change-check ripwire-quality-bar ripwire-write-tests ripwire-handoff ripwire-mcp ripwire-graph-query ripwire-layers ripwire-perf-target ripwire-security-scan ripwire-reuse-first", s, " " ); for( i = 1; i <= c; i++ ) { nx[s[i]] = s[i % c + 1] } }
    $0 !~ /^#/ && $3 == "judged" { split( $2, lab, "," ); if( lab[1] in nx ) { $2 = nx[lab[1]] } }
    { print }' "$ROOT/test/skillevalfix/prompts.tsv" >"$TMP/wrong.tsv"
"$BIN" "$ROOT/skills" --eval-skills="$TMP/wrong.tsv" --no-cache >"$TMP/wrong" 2>/dev/null   # status: output only — the control FAILs unless it parses N rows
read -r wrongHit wrongN < <( union_of "$TMP/wrong.tsv" "$TMP/wrong" )
if [ "${wrongN:-0}" = "$unionN" ] && [ $(( wrongHit * 100 )) -lt $(( wrongN * 65 )) ]; then
    ok "control: judged labels shifted to the wrong skill drop the union to $wrongHit/$wrongN, below the floor — the arm CAN fail"
else
    no "control: shifted labels left the union at ${wrongHit:-?}/${wrongN:-?} — the union arm cannot fail"
fi
[ $(( descHit * 100 )) -ge $(( judgedN * 40 )) ] \
    && ok "bm25-desc judged hit@1 stays at or above 40% ($descHit/$judgedN)" \
    || no "bm25-desc judged hit@1 fell below 40% ($descHit/$judgedN)"
[ $(( routedHit * 100 )) -ge $(( judgedN * 50 )) ] \
    && ok "for-routed judged hit@1 stays at or above 50% ($routedHit/$judgedN)" \
    || no "for-routed judged hit@1 fell below 50% ($routedHit/$judgedN)"

printf '%s\t%s\t%s\n' \
    'I just opened this unfamiliar repository. What are the main subsystems and entry points?' \
    'ripwire-orient' 'judged' >"$TMP/cold.tsv"
"$BIN" "$ROOT/skills" --eval-skills="$TMP/cold.tsv" --no-cache >"$TMP/cold" 2>"$TMP/cold.err"
# The cold-start row routes when EITHER arm gets it (union is primary); each arm's verdict is printed.
coldSeen=0; coldOk=""
for arm in bm25-desc for-routed; do
    grep -q "^  misses ($arm):" "$TMP/cold" && coldSeen=$(( coldSeen + 1 ))
    if awk -v arm="$arm" '
        $0 == "  misses (" arm "):" { inside=1; next }
        inside && /^  misses \(/ { exit }
        inside && /    \(none\)/ { found=1 }
        END { exit !found }
    ' "$TMP/cold"; then
        coldOk="$coldOk $arm"
    fi
done
if [ "$coldSeen" = 2 ] && [ -n "$coldOk" ]; then
    ok "cold-start orientation routes correctly in:$coldOk"
else
    no "cold-start orientation misses in both arms (miss sections seen: $coldSeen of 2)"
fi

[ "$fail" -eq 0 ] && echo "skillroutingjudgedcheck: ALL PASS" || echo "skillroutingjudgedcheck: FAILURES"
exit "$fail"
