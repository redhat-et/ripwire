#!/usr/bin/env bash
# anchorcheck.sh — the steal-#1 gate: LARGER-style lexically-anchored graph expansion (--for --anchor).
#
#   test/anchorcheck.sh                       # uses build/ripwire on test/anchorfix
#   RIPWIRE_BIN=asan/ripwire test/anchorcheck.sh
#
# --anchor seeds the PPR personalization from the top lexical hits of --for=TASK and blends the walk back
# into the lens rank (graph.h anchoredLexicalRank) — surfacing structurally-adjacent symbols the task's
# words never touch. This gate asserts:
#   * GOLDEN NEUTRALITY — --for WITHOUT --anchor is byte-identical to the pre-change golden capture
#     (test/anchorfix/golden_for.xml, captured from the pre---anchor binary).
# NOT RE-PINNED 2026-09-13 (lane/sc-legend, PR #215), and the round trip is the point. The sc= composition rule
# first joined this legend (+29 B, est_tokens 1349 -> 1361); the review round then made BOTH identity readings
# present-only, and every row this fixture serves is a free function with no enclosing scope, so the reading has
# nothing to define here and does not ride. The golden is byte-identical to its pre-lane self at 3,557 B. That is
# the present-only rule working: a corpus with no scoped symbols pays nothing for the vocabulary of scope, and a
# corpus with them pays 29 B once. This probe is also --no-route, so the route= reading is absent too -- the
# control on the other half of the same rule.
#   * the targeted expansion case — frobnicateWidgetCache (the lexical anchor) directly calls
#     flushEvictionQueue, which shares NO token with the query: it must appear in the ANCHORED top-4
#     and must NOT appear in the plain lexical top-4.
#   * --for --anchor runs, is xmllint-clean, and is deterministic across two runs.
#   * --anchor without --for refuses loudly (exit non-zero) instead of silently doing nothing.
# The fixture is copied to a tmp dir OUTSIDE any git repo and scanned via a RELATIVE path, so the output
# carries no churn/co-change attrs and no absolute paths — the golden is stable across machines and time.
# Mutation-tested: the expansion assertion is checked to actually FAIL against the plain (un-anchored) run.
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
export RIPWIRE_THETA11=0   # THETA11-FLIP (θ11 question-sites block on by default): its goldens (test/anchorfix/golden_for.xml) pin the whole default --for page to show --anchor does not leak into it; the question-sites block is not --anchor's and is pinned by test/forqsitescheck.sh
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

# L5: --anchor is dropped from --help and gated behind RIPWIRE_DEV=1 (negative-result
# experiment, kept reachable for continued eval work). This gate exercises the flag directly, so it
# needs the gate itself set.
export RIPWIRE_DEV=1

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" anchorcheck   # a binary that cannot run fails every arm: stop before them
echo "anchorcheck: BIN=$BIN"

# fixture copy: sources only (never the golden itself), relative path, outside any git repo
mkdir -p "$TMP/anchorfix"
cp "$ROOT"/test/anchorfix/*.cpp "$TMP/anchorfix/"
cd "$TMP"
QUERY="frobnicate widget cache"

# ── 1) GOLDEN NEUTRALITY — --for --no-route WITHOUT --anchor byte-identical to the pre-change capture ──
# The golden captures the plain subtoken+body lens. Routing is now the DEFAULT, so the byte-stable reference
# is the --no-route path (which restores exactly the pre-routing bytes); --anchor must not leak into it.
# (This conceptual query — "frobnicate widget cache" — falls back to subtoken+body even under DEFAULT routing,
# so the RANKING is unchanged either way; the default only ADDS a "[routed: subtoken+body …]" header note,
# which is why the golden compare uses --no-route to stay byte-exact.)
# RE-PIN 2026-07-30 (CA4 fixup wave, §F1): est_tokens="725" -> "732", the ONLY bytes that moved (the document
# is 1830 B before and after; every ranking byte identical vs the pre-wave binary). CAUSE — and it is NOT the
# emitted-bytes change: routefix's golden moved by exactly +7 too, and a CONSTANT delta on two unrelated
# fixtures is a fixed-size addition, not a content-dependent re-measurement. It is the self-reference fix at
# main.cpp:1938-1945 — the est_tokens attribute is part of the document est_tokens measures, and the previous
# form summed the bundle WITHOUT its own digit string, "reported ~8 tokens under, which is why the measured
# rate read 2.51 B/tok where this emitter's rate is 2.50". Arithmetic: 1830 B / 732 tok = 2.5000 (the old 725
# gave 2.5241, i.e. the under-count). This golden's PURPOSE is anchor-neutrality, not the estimate;
# byte-identity is kept deliberately as the strongest available statement of that property.
# CORRECTED at 2026-07-30 by the w1fix2 verifier (finding G1) after the first re-pin comment got the byte
# count, the new value, both rates and the causal story wrong — see the trap ledger entries 17-19.
# RE-PIN 2026-08-19 (R-E CORRECTION): 1095 -> 1082, document 2932 -> 2889 B. CAUSE: root-relative p=. The
# gate crawls the RELATIVE arg `anchorfix` from $TMP, so every <f p=> used to repeat "anchorfix/"; the bundle
# now states it once as root="anchorfix" on the <ctx> and spells the rows "frob.cpp". FEWER bytes, same rows,
# same ranking, same bodies — the only moving bytes are the path prefixes, the new root= and est_tokens
# re-measuring itself. 2889/1082 = 2.6700 B/tok (this document is signatures+bodies, not the map's rate band).
# RE-PIN 2026-08-15 (harvest wave, V5 item 3): est_tokens="725"-era note above still applies; this re-pin
# moves 1088 -> 1095 (+17 B, document 2915 -> 2932 B). CAUSE: the --for legend's phantom-flag fix — the clause
# "the signatures-only flag opts out" now reads "the signatures-only flag (no-bodies mode) opts out" (V5 lane,
# merged at 6bd6c00); no such flag existed and the wording was corrected rather than a flag added. Every ranking
# and body byte is identical; the ONLY moving bytes are that clause and est_tokens re-measuring itself.
# RE-PIN 2026-08-19 (W3-S item 5): 2889 -> 3015 B (+126 B), est_tokens="1082" -> "1132" (+50 tok).
# CAUSE: --for's header now carries the shared root= legend clause (rw::kForRootRelPathsLegendShort,
# graphlegend.h) — "<!-- root= is the crawl root; p= below is RELATIVE to it (single-root only; absent
# => p= is ingest's own path, unchanged). -->", closing the "root= on this element is undocumented" gap
# every OTHER root=-carrying verb's legend already closed (R-E, 2026-08-17). Every ranking and body byte
# is identical; the only moving bytes are this new trailing comment and est_tokens re-measuring itself
# (2.5 B/tok markup rate x 126 B extra = the +50 tok, consistent with every prior re-pin's arithmetic).
# RE-PIN 2026-08-28 (paper-shape lane): 2376 -> 2632 B (+256 B), est_tokens="877" -> "979".
# CAUSE: --for's <ctx> root now always carries the ranking-confidence facts confidence=/margin_pct= plus
# their terse legend clause (derived from the SAME adaptiveCut gap statistic the adaptive flag cuts at;
# arXiv 2607.24882's abstention axis, disclosure only — gate test/forcompresscheck.sh arms 8-10).
# Verified before re-pinning: with the two attrs, the legend clause and est_tokens normalized out, old
# and new documents are byte-identical — every ranking and body byte is unmoved, which is the
# anchor-neutrality property this golden exists for.
# RE-PIN 2026-08-29 (deep-tail lane): 2622 -> 3046 B (+424 B), est_tokens="979" -> "1149".
# CAUSE: the two deep-tail default surfaces (docs/EVALS.md "Deep-tail serving"; gate test/deeptailcheck.sh):
# every ranked <d> row now carries its 1-based lens rank r=, the bundle ends its signature-shaped sections
# with the file-grain <tail> element (total="0" here — this one-directory fixture's head covers every file,
# and the zero is emitted, not omitted), and the legend gains the clause defining both. Verified before
# re-pinning: with r=, the <tail> element, the tail legend clause and est_tokens normalized out, old and
# new documents are byte-identical — every ranking and body byte is unmoved, which is the anchor-neutrality
# property this golden exists for.
# RE-PIN 2026-09-04 (capture-audit verify-wave1 N1, lane V1): 3046 -> 3087 B (+41 B), est_tokens="1149" -> "1165".
# CAUSE: --for now prices its ROOT — est_tokens= moved from the header comment onto <ctx> (where --pack-task /
# --from-trace / --handoff put theirs, M11) and the legend gained the 41-byte clause defining it; over_ceiling="1"
# rides the root on the ladder's last rung (absent here: no --token-budget). Verified before re-pinning: with
# est_tokens= and that one clause normalized out, old and new documents are byte-identical (gate: estchargecheck #15 d).
# RE-PIN 2026-09-07 (head-to-head vs Graft, lane 2): +33 B, the tail legend clause only. The file-grain tail now
# excludes the files of the sigs rows actually SHOWN instead of the whole 40-candidate surface (a row the byte
# ladder trimmed used to appear in neither section), and the clause defining the tail says so. Verified before
# re-pinning: with every comment and est_tokens= normalized out, old and new documents are byte-identical —
# this fixture's head covers every file, so its tail is unchanged and every ranking byte is unmoved.
# RE-PIN 2026-10-08 (train 26b: lean-answers merged onto for-spine-span): 3807 -> 3783 B, est_tokens="1449" -> "1439".
# The two lanes' changes compose: e= rows and clause (for-spine-span) plus the zero elision and its clause (lean). Verified
# mechanically: undoing ONLY the zero elision (zeros back after e=/p=, clause removed, est_tokens=/at= masked) gives the
# train-side golden exactly.
# RE-PIN 2026-10-07 (lane for-spine-span-068, by design): 3557 -> 3807 B (+250 B), est_tokens="1349" -> "1449". CAUSE: --for
# rows with a known extent carry e="N" (the definition's last line) right after l= (3 rows here), and the full
# legend gains the clause defining e=. Verified before re-pinning (tmp re-pin script, base binary 0c115310 == old golden):
# with e= attributes, that clause and est_tokens normalized out, old and new documents are byte-identical — no
# ranking, body or route byte moved.
# RE-PIN 2026-10-07 (lane/lean-answers-068, --for zero elision): 3557 -> 3533 B, est_tokens="1349" -> "1339". ONE
# identified change: a lens row omits cx=/ccx=/in= when 0 and the full legend says ", each absent when 0;". Verified
# before re-pinning: the base binary (255dc199) reproduces the previous golden byte for byte, and putting cx="0"/ccx="0"/
# in="0" back on every r= row, deleting that clause and masking est_tokens= gives the previous golden exactly — no
# ranking, body or anchor byte moved (anchor-neutrality, this golden's purpose, untouched).
# L1 (2026-09-19): the CLI default legend is compact; this arm compares against a golden recorded from the full default, so it asks for it.
"$BIN" anchorfix --no-cache --for="$QUERY" --no-route --legend=full >"$TMP/plain_full.xml" 2>/dev/null
# RE-PIN 2026-11-22 (lane FS2; rule 4): golden_for.xml 4119 -> 4366 B, est_tokens "1572" -> "1671". CAUSE: the --for act line
# (BR1/BR1B, merged into the 0.7.0 train at 53824ea8a "the act line ... rides the raw render"), which now rides --no-route too:
# <act read="frob.cpp:4-8,frob.cpp:18-21,frob.cpp:11-15"/> after </sigs> and its one full-legend clause. Nothing to do with
# --anchor. Verified mechanically: the same call under RIPWIRE_NO_ACTLINE=1 (the act line's A/B handle) is the previous golden
# byte for byte, and deleting the <act> element and its clause from the new capture with est_tokens= masked gives it too.
# RE-PIN 2026-11-18 (train byte-token-070, aeaacdad2 "a callee signature row under a <b> body names the file its line is in";
# rule 4): golden_for.xml 4061 -> 4119 B, est_tokens "1551" -> "1572". The train changed the output and did not re-pin here:
# the full legend's calls clause gains " (c p= their file when it is not the body's)" and a callee <c> row whose line is in another
# file carries p=. Verified mechanically: deleting that clause and every <c ... l="N"> p= attribute from the new capture, with
# est_tokens= masked, gives the previous golden byte for byte. No ranking, body, or anchor byte moved.
# RE-PIN 2026-11-15 (lane NEXT-APOS-RAW; rule 4): golden_for.xml 4071 -> 4061 B, est_tokens "1555" -> "1551". nextAttrXml
# leaves ' raw inside the double-quoted next= (2 entities). Verified mechanically: &apos; -> ' inside next-family values
# of the old golden, est_tokens= masked, gives the new capture byte for byte (nextaposcheck.sh arm d is the same proof live).
# RE-PIN 2026-11-08 (lane R-DEDUP, stacked on SIZE-TRIM; rule 4): golden_for.xml 4085 -> 4071 B: the tail legend clause
# (minus names a sigs row or the syms block shows), est_tokens, and the frob.cpp tail row (all three names shown as sigs rows)
# printing p= only.
# RE-PIN 2026-10-18 (train 30, lane tail-sym merged; rule 4): golden_for.xml 4067 -> 4085 B (est_tokens "1553" -> "1560"),
# re-captured from the merged binary and diffed by hand: the ONLY bytes that moved are the tail legend clause only: "first t p= alone" / "then t p= sym=" lose the `t p=` words and sym= reads "its top symbols by lens rank (a pointer, not the answer)".
# RE-PIN 2026-10-15 (forbudget-soft round C, FOLD C; rule 4): golden_for.xml re-captured — the ONLY bytes that moved are the
# <tail> (page rows with sym= after the rank rows; total= every positive-score file), the tail legend clause and est_tokens=.
diff -q "$TMP/plain_full.xml" "$ROOT/test/anchorfix/golden_for.xml" >/dev/null \
    && ok "golden-neutral: plain --for --no-route byte-identical to the pre---anchor golden" \
    || no "plain --for --no-route drifted from test/anchorfix/golden_for.xml (--anchor leaked into the default lens)"

# ── 2) the targeted expansion case — a lexically-invisible direct callee, top-4 window ────────────────
PLAIN="$( "$BIN" anchorfix --no-cache --for="$QUERY" --pack-top-n=4 2>/dev/null )"
ANCH="$(  "$BIN" anchorfix --no-cache --for="$QUERY" --pack-top-n=4 --anchor 2>/dev/null )"
# T3 (contract update, same wave): the default bundle appends an enrichment section beyond the sigs —
# on this fixture's CONCEPTUAL query that is now the COMPACT <hops> edge context (2026-08-23 sweep:
# both runs here serve bundle="compact"; a name-exact query would append the FULL body instead), and a
# direct callee's name legitimately appears in either enrichment — the property THIS gate pins is the
# RANKED top-4 window, so both membership probes scope to the <sigs> span, not the whole document.
sigspan(){ python3 -c 'import sys; s=sys.stdin.buffer.read(); a=s.find(b"<sigs"); b=s.find(b"</sigs>"); sys.stdout.buffer.write(s[a:b+7] if a>=0 and b>=0 else b"")'; }
PLAIN_SIGS="$( printf '%s' "$PLAIN" | sigspan )"
ANCH_SIGS="$(  printf '%s' "$ANCH"  | sigspan )"
printf '%s' "$PLAIN_SIGS" | grep -q 'flushEvictionQueue' \
    && no "plain lexical top-4 wrongly contains the zero-overlap callee (fixture no longer discriminates)" \
    || ok "plain lexical top-4 excludes flushEvictionQueue (lexically invisible, as designed)"
printf '%s' "$ANCH_SIGS" | grep -q 'flushEvictionQueue' \
    && ok "anchored top-4 surfaces flushEvictionQueue (graph expansion from the lexical anchor)" \
    || no "anchored top-4 missing flushEvictionQueue — expansion did not propagate to the direct callee"
# the anchors themselves must survive the blend (lexical stays dominant — never drowned by the walk)
printf '%s' "$ANCH_SIGS" | grep -q 'frobnicateWidgetCache' \
    && ok "anchored top-4 keeps the lexical anchor itself (frobnicateWidgetCache)" \
    || no "anchored rank drowned the top lexical anchor — blend is broken"

# ── 3) determinism + well-formed XML on the anchored bundle ───────────────────────────────────────────
# L1 (2026-09-19): the EXPERIMENTAL marker below is FULL-legend prose, so both runs ask for the full legend.
"$BIN" anchorfix --no-cache --for="$QUERY" --anchor --legend=full >"$TMP/a1" 2>/dev/null
"$BIN" anchorfix --no-cache --for="$QUERY" --anchor --legend=full >"$TMP/a2" 2>/dev/null
if diff -q "$TMP/a1" "$TMP/a2" >/dev/null; then ok "determinism (--for --anchor byte-identical run-to-run)"; else no "non-deterministic --anchor output"; fi
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$TMP/a1" 2>/dev/null; then ok "xml well-formed (--for --anchor)"; else no "xml malformed (--for --anchor)"; fi
else
    ok "xml well-formed (xmllint absent — skipped)"
fi
# the anchored header comment must declare the mode honestly (EXPERIMENTAL marker)
grep -q 'anchored, EXPERIMENTAL' "$TMP/a1" && ok "anchored output self-declares EXPERIMENTAL in the header comment" \
                                           || no "anchored output missing the EXPERIMENTAL header marker"

# ── 4) --anchor without --for refuses loudly ──────────────────────────────────────────────────────────
"$BIN" anchorfix --no-cache --anchor >/dev/null 2>"$TMP/err"
[ $? -ne 0 ] && grep -qi 'anchor' "$TMP/err" && ok "--anchor without --for exits non-zero with a clear message" \
                                             || no "--anchor without --for did not refuse loudly"

# ── 4b) --anchor WITHOUT RIPWIRE_DEV=1 refuses loudly (the L5 experimental gate) ──────────────────────
env -u RIPWIRE_DEV "$BIN" anchorfix --no-cache --for="$QUERY" --anchor >/dev/null 2>"$TMP/deverr"
[ $? -ne 0 ] && grep -q 'RIPWIRE_DEV' "$TMP/deverr" && ok "--anchor without RIPWIRE_DEV=1 refuses loudly (exit nonzero, names RIPWIRE_DEV)" \
                                                     || no "--anchor without RIPWIRE_DEV=1 did not refuse loudly"

# ── 5) MUTATION self-test — the expansion assertion must FAIL against the un-anchored output ──────────
MUT="$( printf '%s' "$PLAIN_SIGS" | grep -q 'flushEvictionQueue' && echo BAD || echo TRIPPED )"
[ "$MUT" = "TRIPPED" ] && ok "mutation self-test (the expansion assertion fails on the plain run, so it is live)" \
                       || no "mutation self-test broke — the expansion assertion cannot fail"

[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit "$fail"
