#!/usr/bin/env bash
# relevancefloorcheck.sh — gate for LB-A (r10 GitNexus head-to-head, PLAN_HARVEST_REPORTS_2026-08-20/
# r10-gitnexus.md §5): THE RELEVANCE FLOOR on --for. A bundle never pads its quota with rows that scored
# ZERO on the query; it SHRINKS, and says by how much.
#
# The measured problem (r10 §5 LB-A). On all 12/12 class-A (symbol-lookup) queries of that round, once the
# name-exact route resolved its anchor the remaining --pack-top-n slots were filled by rows whose lexical
# score is 0, tie-broken by (score desc, id asc) — which for a wall of zeros is crawl/path order, and
# dot-directories sort first. Dot-directory files with no relevance to the query consumed 64-84% of the
# bundle's bytes (mean ~73%): `.github/workflows/*.yml` + `.codex-plugin/plugin.json` on this repo,
# `.github/FUNDING.yml` on django, 17 `.changeset/*.md` fragments on webpack. Across that round's whole
# 48-query sweep it was 82,485 B of 471,454 B = 17.5% of everything ripwire emitted.
#
# It is NOT those directories, and --exclude does not fix it: the round's own probe showed
# `--for=takeRank --exclude=.github --exclude=.codex-plugin` simply refilling with the NEXT files in path
# order and the bundle getting BIGGER (7,465 B -> 8,073 B). The mechanism is the quota, not the paths.
#
# THIS IS AN ADMISSION RULE, NOT A RANKING CHANGE. No score moves and no order changes: the emitted set is
# still exactly the (score desc, id asc) head. What changes is where the head STOPS — at the last row that
# carries any textual evidence at all. Rows scoring zero carry no signal by construction, which is why this
# needs no pre-registered recall band: there is no ranking hypothesis here to be wrong about.
#
# Asserts:
#   (0) PRESENCE GUARD: the padding material really is indexable and really would be selected — the
#       dot-directory file and the 60 unrelated functions are in the corpus, and the anchor query has
#       exactly ONE positively-scoring symbol. A gate whose padding cannot happen is green while inert.
#   (1) THE FLOOR FIRES: --for=ANCHOR emits ONLY the anchor's own file — no dot-directory row, no
#       unrelated-function row.
#   (2) MECHANICAL, NOT PATH-KEYED: every path in the bundle is cross-checked against the SAME run's
#       --format=candidates export; a path whose only candidate rows carry s="0" may not appear. This arm
#       is what makes the gate a floor check rather than a dot-directory blocklist.
#   (3) DISCLOSED SHRINK: the header says how many rows were kept of the quota and why (the --adaptive
#       note's idiom). A quota that silently shrinks is the same honesty defect as one that silently pads.
#   (4) BYTE CEILING on the fixture, pinned.
#   (5) NOTHING MATCHED ⇒ NOTHING CLAIMED: a query no symbol scores on emits an EMPTY <sigs>, zero <d>
#       rows, and says "kept 0". The pre-fix binary answered this with 40 arbitrary rows.
#   (6) INERT ON A WELL-MATCHED QUERY: a query 60 symbols score on keeps its full 40-row quota and carries
#       NO floor note at all — the guard may not shrink a bundle that has real material to fill.
#   (7) BOTH DIALECTS: --json floors identically (its own quota is the same forTopN).
#   (8) MCP PARITY: the `for` verb floors too — one bundle-composition rule, two dialects.
#   (9) determinism + well-formedness on every floored surface.
#
# MUTATION EVIDENCE (red-first, recorded 2026-08-22): against the lane's base binary (5595d01, no floor)
# TWELVE arms fail — (1)(1b)(1c)(1d)(2)(3)(4)(5)(5b)(7)(7b)(8)(8b). The base emits
# `.ci-hidden/workflows/ci.yml` and `src/noise.c` in a 40-row / 5,370-byte bundle for a query with ONE
# match, and answers the no-match query with 40 rows / 5,196 bytes in all three dialects. The two arms that
# stay green on the base are the presence guard (0) — it must, that is its job — and the inertness arm (6),
# which is green on BOTH binaries by construction: it is the arm that proves the floor changes nothing when
# there is real material to serve. Reproduce with:
#     bash test/relevancefloorcheck.sh /path/to/base/build/ripwire
#
# Usage:
#   bash test/relevancefloorcheck.sh                       # uses build/ripwire
#   bash test/relevancefloorcheck.sh path/to/ripwire       # explicit binary (the mutation arm)
#   RIPWIRE_BIN=asan/ripwire bash test/relevancefloorcheck.sh

set -u
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
# SIBLING-DEMOTE / DECL-TWIN (forsiblingdemote.h, fordecltwin.h; every dialect since DEMOTE-ALL-DIALECTS, fordemoteall.h) print some
# ranked rows as <t p= sym= r=/> pointers in their place. The floor's row quota counts RANKED ENTRIES — a <d> row or such a pointer
# (XML), a row object or a pointer object (--json) — so the gate reads the answer as shipped; the rules are pinned in their own gates.
unset RIPWIRE_NO_SIBLING_DEMOTE RIPWIRE_NO_DECL_TWIN
unset RIPWIRE_QSUBJECT   # QSUBJECT (card S1): the default ON answer; (4)/(4d) normalise the subject out and (4h) holds that strip
ranked(){ grep -oE '<d |<t [^>]* r="[0-9]+"' | wc -l | tr -d ' '; }
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
export RIPWIRE_THETA11=0   # THETA11-FLIP (θ11 question-sites block on by default): (4)-(4e) pin the floored bundle's bytes and its twins; the question-sites block is outside every budget by design, capped at 1,000 B and pinned by test/forqsitescheck.sh (Q3)
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" relevancefloorcheck   # a binary that cannot run fails every arm: stop before them
echo "relevancefloorcheck: BIN=$BIN"

# ── the sandbox: ONE symbol the anchor query names, plus two DIFFERENT kinds of padding material ───────
#   * a dot-directory whose files are genuinely indexed (the r10 shape), and
#   * 60 ordinary source functions with no query term in them (so the arm cannot be passed by a
#     dot-directory blocklist — the floor has to be about SCORE).
SB="$TMP/floorsandbox"
mkdir -p "$SB/src" "$SB/.ci-hidden/workflows"
cat >"$SB/src/anchor.c" <<'EOF'
// The one symbol this fixture's anchor query names.
int FLOORANCHOR_uniquefn( int x )
{
    return x + 1;
}
EOF
python3 - "$SB" <<'PY'
import sys, os
d = sys.argv[1]
with open( os.path.join( d, "src", "noise.c" ), "w" ) as fh:
    for i in range( 60 ):
        fh.write( "int zzUnrelatedAlpha%02d( int a ) { return a * %d; }\n" % ( i, i ) )
with open( os.path.join( d, ".ci-hidden", "workflows", "ci.yml" ), "w" ) as fh:
    fh.write( "name: build\njobs:\n" )
    for i in range( 30 ):
        fh.write( "  qqDotDirJob%02d:\n    runs-on: ubuntu-latest\n" % i )
PY

rw(){ "$BIN" "$SB" --no-cache "$@" 2>/dev/null; }
# every ranked row's p= in a --for bundle, one per DISTINCT file in first-seen (rank) order — RE-PINNED,
# P7 (terminality round A, lane R, 2026-09-05): the lens <sigs> is FLAT — <d … p="FILE" … r=N> rows in rank order, no <f p=> wrapper (test/forrankordercheck.sh)
bundleFiles(){ printf '%s' "$1" | grep -oE '<d [^>]*>' | grep -oE ' p="[^"]*"' | sed -E 's/^ p="//; s/"$//' | awk '!seen[$0]++'; }

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (0) presence guard: the padding material is real, and the anchor scores alone ==="
# ═══════════════════════════════════════════════════════════════════════════
CAND="$( rw --for=FLOORANCHOR_uniquefn --format=candidates --top-k=60 )"
candTotal="$( printf '%s' "$CAND" | grep -oE 'total="[0-9]+"' | head -1 | grep -oE '[0-9]+' )"
candPositive="$( printf '%s' "$CAND" | grep -oE '<cand r="[0-9]+" s="[^"]*"' | grep -cv 's="0"' )"
# the dot-dir file and noise.c must BE in the corpus, or arms (1)/(2) prove nothing
if printf '%s' "$CAND" | grep -q '\.ci-hidden/workflows/ci\.yml' && printf '%s' "$CAND" | grep -q 'src/noise\.c'; then
    ok "(0) the dot-directory file and the 60 unrelated functions are indexed and ranked (corpus total=$candTotal)"
else
    no "(0) the padding material is not in the ranked corpus — this fixture cannot observe LB-A at all"
fi
[ "$candPositive" = "1" ] \
    && ok "(0b) exactly ONE symbol scores above zero on the anchor query — every other slot would be padding" \
    || no "(0b) expected exactly 1 positively-scoring candidate on the anchor query, got $candPositive (re-author the fixture)"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (1) the floor fires: the bundle holds the anchor's file and nothing else ==="
# ═══════════════════════════════════════════════════════════════════════════
# L1 (2026-09-19): the CLI default legend is compact (it spells the floor as "[floor: kept N of M]"); (3)/(5b) read
# the FULL header's "relevance floor: kept" wording, so these runs ask for --legend=full, the pre-change default.
A_OUT="$( rw --for=FLOORANCHOR_uniquefn --legend=full )"
a_files="$( bundleFiles "$A_OUT" )"
a_rows="$( printf '%s' "$A_OUT" | ranked )"
if [ "$( printf '%s\n' "$a_files" | grep -c . )" = "1" ] && printf '%s' "$a_files" | grep -q '^src/anchor\.c$'; then
    ok "(1) the bundle holds exactly src/anchor.c"
else
    no "(1) the bundle padded past the anchor's file — files: $( printf '%s' "$a_files" | tr '\n' ' ' )"
fi
printf '%s' "$a_files" | grep -q '\.ci-hidden' && no "(1b) a dot-directory file is still in the bundle" \
                                               || ok "(1b) no dot-directory row survived the floor"
printf '%s' "$a_files" | grep -q 'noise\.c'    && no "(1c) an unrelated-function file is still in the bundle" \
                                               || ok "(1c) no zero-score source row survived the floor either"
[ "$a_rows" = "1" ] && ok "(1d) exactly one signature row emitted (the anchor), not a 40-row quota" \
                    || no "(1d) expected 1 signature row, got $a_rows"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (2) mechanical: no emitted path is a zero-score-only path ==="
# ═══════════════════════════════════════════════════════════════════════════
# The generic form of arm (1): derive the forbidden set from the SCORES of this very run, so the assertion
# is "no zero-score row is ever emitted", never "these two directories are blocked".
ZERO_PATHS="$( printf '%s' "$CAND" \
    | grep -oE '<cand r="[0-9]+" s="[^"]*" n="[^"]*" id="[^"]*" k="[^"]*" p="[^"]*"' \
    | grep 's="0"' | sed -E 's/.* p="//; s/"$//' | sort -u )"
[ -n "$ZERO_PATHS" ] || no "(2) presence guard: the candidates export listed no zero-score row to forbid"
violation=""
while IFS= read -r zp; do
    [ -n "$zp" ] || continue
    # a path is only forbidden if EVERY candidate row it owns scored zero
    if printf '%s' "$CAND" | grep -oE '<cand r="[0-9]+" s="[^"]*"[^>]*p="[^"]*"' | grep -F "p=\"$zp\"" | grep -qv 's="0"'; then
        continue
    fi
    base="${zp##*/}"
    printf '%s\n' "$a_files" | grep -qF "$base" && violation="$violation $zp"
done <<EOF
$ZERO_PATHS
EOF
[ -z "$violation" ] && ok "(2) every emitted path owns at least one positively-scoring symbol" \
                    || no "(2) zero-score-only path(s) emitted:$violation"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (3) the shrink is disclosed in-band ==="
# ═══════════════════════════════════════════════════════════════════════════
if printf '%s' "$A_OUT" | grep -q 'relevance floor: kept 1 of 40'; then
    ok "(3) the header discloses the shrink and its size (kept 1 of 40)"
else
    no "(3) the bundle shrank without saying so — no 'relevance floor: kept 1 of 40' in the header"
    printf '%s' "$A_OUT" | cut -c1-600
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (4) byte ceiling on the fixture ==="
# ═══════════════════════════════════════════════════════════════════════════
# Pinned, not relative: the pre-fix binary answers this exact fixture in 5,307 B (recorded in the header).
# 3000 leaves room for the shared legends (which are most of what is left) while staying far below any
# padded answer. If a legend legitimately grows past this, re-pin in the same commit and say why.
# RE-PIN 2026-10-07 (lane for-spine-span-068, by design): the one floored row now carries e="N" (its end line)
# and the full legend gains the ~225 B clause defining e= — 2871 -> 3107 B. The 3000 B assertion is KEPT on the
# answer with exactly those two additions normalised out (4), and the whole answer gets its own ceiling of
# 3300 B (4b) — still far below the 5307 B padded answer this arm exists to keep out.
# RE-PIN 2026-11-18 (lane dc-shown-vocab, by design; integration/byte-token-070): the caller hop's full-legend
# clause now DEFINES d2_capped — a cut that previously shipped with no definition anywhere. The companion
# rename d2_shown -> shown_d2 is length-neutral, so the whole +96 B (4130 -> 4226 measured) is the new
# definition of a cut, not padding: (4b) moves 4200 -> 4300 B. Attributed by measuring the answer, not
# assumed — the value_refs= clauses from lane value-bound-disclosure are ABSENT from this fixture's bundle
# (the anchor is bound as a value nowhere), so that lane adds 0 B here. (4) and (4d) are unchanged; note
# that (4d)'s twin now sits at 3449 B against its 3500 B ceiling, 51 B of headroom, and is the next to go.
a_bytes="$( printf '%s' "$A_OUT" | wc -c | tr -d ' ' )"
# RE-PIN 2026-10-15 (lane forbudget-soft round C, FOLD C; rule 4): the <tail> now carries page 0 of the --for file page — rows
# `<t p=… sym=…/>` — and its full legend clause grew 391 -> 598 B to define them. (4) normalises those out too (the page rows,
# and the clause back to its old 391 B), so its 3000 B assertion still measures what it measured; (4b), the whole answer,
# moves 3300 -> 3400 B (measured 3366): still far below the 5307 B padded answer this arm exists to keep out.
# RE-PIN 2026-10-22 (lane mf1-nx, by design; rule 4): the anchor is ONE function on the name-exact route, so the answer now carries
# the caller hop (src/forcallerhop.h) — here the empty <callers … total="0"> shell (the anchor has no callers) and its full legend
# clause. (4) normalises both out, so its 3000 B assertion still measures what it measured; (4b) moves 3400 -> 4100 B (measured
# 3967); (4d) is the twin: the answer minus the hop equals RIPWIRE_NO_CALLER_HOP=1, the pre-hop answer, under (4b)'s old 3400 B.
# RE-PIN 2026-11-06 (lane d2-via-inherit, by design; budget serves answers): the caller-hop legend clause defines via=name on d=2 rows
# (" (via=name if every path has a by-name hop)", 43 B), 4066 -> 4109 B; (4b) moves 4100 -> 4200 B. (4) and (4d) are unchanged.
# RE-PIN 2026-11-08 (lane r-dedup, by design; PR #584 CI): a tail row no longer repeats names its file's sigs rows or <syms> show,
# so the one <t> row loses sym="FLOORANCHOR_uniquefn" (-27 B) and the full tail legend's sym= clause gains ", minus names a sigs
# row or the syms block shows" (+46 B): the hop-off answer is 3384 -> 3405 B on macOS (4109 -> 4130 B with the hop; (4b) holds).
# (4d) moves 3400 -> 3500 B. The answer embeds the fixture's absolute root=, so the same bytes are ~45 B shorter under Linux /tmp
# (~3360 B) — why only the macOS legs crossed 3400. (4) and the strip-equality half of (4d) are unchanged.
# RE-PIN 2026-11-22 (lane FS2; rule 4): the --for act line (BR1/BR1B, foractline.h; on the 0.7.0 train since 53824ea8a) rides this
# answer — <act read="P:L-E"/> after </sigs> and its own full-legend comment "<!-- the act line: ... -->" — and took (4) to 3161 B,
# (4b) to 4447 B and (4d)'s twin to 3670 B on macOS (CI's longer /var/folders root: 3192 / 4478 / 3701). The act line is a pointer
# to the ranges to read, not padding, and the act-free answer is RIPWIRE_NO_ACTLINE=1's, byte for byte. So, by this arm's own
# precedent: (4) and (4d) normalise the act element and its clause out (ACT_STRIP) and keep their 3000 / 3500 B ceilings measuring
# exactly what they measured; (4b), the WHOLE answer, moves 4300 -> 4600 B by the measured act cost (+221 B here), still far below
# the 5307 B padded answer. (4e) proves the strip is live (it removed bytes) and that it removed ONLY the act line.
ACT_STRIP='import re,sys; s=sys.stdin.read(); s=re.sub(r"<act read=\"[^\"]*\"/>","",s); s=re.sub(r"<!-- the act line:.*?-->","",s,flags=re.S); sys.stdout.write(s)'
# RE-PIN 2026-11-30 (lane answer-grade, by design; PR #866 CI): the report-only answer grade (src/answergrade.h) rides this answer —
# set="exact" on the name-exact <sigs>, set="floor" why="zero" on the empty <callers> shell, and their full-legend clause (+330 B
# of the +353 B measured here: 4447 -> 4800 B on macOS, CI 4478 -> 4786). The grade is a label on bytes the answer already
# ships, and the ungraded answer is the --answer-grade=off answer byte for byte (test/lib/ungrade.py; test/answergradecheck.sh
# holds it). So, by this arm's own precedent: (4) and (4d) read the answer MINUS the grade and keep their 3000 / 3500 B ceilings
# measuring exactly what they measured; (4b), the WHOLE answer, moves 4600 -> 4900 B by the measured grade cost, still below the
# 5307 B padded answer, and its old 4600 B ceiling stays on the ungraded whole answer (4g). (4f) proves the ungrade is live (it
# removed bytes) and exact (its result is the RIPWIRE_ANSWER_GRADE=0 answer).
UG="$ROOT/test/lib/ungrade.py"
A_OUT_GRADED="$A_OUT"
A_OUT="$( printf '%s' "$A_OUT_GRADED" | python3 "$UG" )"
a_graded_bytes="$( printf '%s' "$A_OUT_GRADED" | wc -c | tr -d ' ' )"
a_bytes="$( printf '%s' "$A_OUT" | wc -c | tr -d ' ' )"
# TRAIN 0.7.1 (QSUBJECT #914 over ANSWER-GRADE, both by design): QSUBJECT re-prices the root's whole markup after the grade went in
# (verbs_for.h forRepriceSubject, the house fixpoint), so the grade's own rounded price (applyAnswerGrade, the one ungrade.py takes
# off) is not recoverable to the token from the subject-carrying answer: est_tokens= reads 1 off on 2 of every 5 root lengths
# (measured over 20 fixture roots; CI's Linux and macOS roots both hit it). (4f) proves the ungrade on the subject-free twin, where
# the grade is priced once, as ungrade.py reads it; (4h) below holds the subject strip.
A_OUT_G1S0="$( RIPWIRE_QSUBJECT=0 rw --for=FLOORANCHOR_uniquefn --legend=full )"
A_OUT_G0S0="$( printf '%s' "$A_OUT_G1S0" | python3 "$UG" )"
A_OUT_UGOFF="$( RIPWIRE_QSUBJECT=0 RIPWIRE_ANSWER_GRADE=0 rw --for=FLOORANCHOR_uniquefn --legend=full )"
a_g1s0_bytes="$( printf '%s' "$A_OUT_G1S0" | wc -c | tr -d ' ' )"
a_g0s0_bytes="$( printf '%s' "$A_OUT_G0S0" | wc -c | tr -d ' ' )"
if [ "$A_OUT_G0S0" = "$A_OUT_UGOFF" ] && [ "$a_g0s0_bytes" -lt "$a_g1s0_bytes" ]; then
    ok "(4f) the ungrade is live and exact: $a_g1s0_bytes -> $a_g0s0_bytes B, and the result is the RIPWIRE_ANSWER_GRADE=0 answer (both RIPWIRE_QSUBJECT=0)"
elif [ "$A_OUT_G0S0" = "$A_OUT_UGOFF" ] && printf '%s' "$A_OUT_UGOFF" | grep -q 'set="exact"'; then
    no "(4f) the RIPWIRE_ANSWER_GRADE=0 answer still carries set= (the OFF switch did not reach the binary)"
elif [ -n "$A_OUT_UGOFF" ] && [ "$A_OUT_G0S0" = "$A_OUT_UGOFF" ]; then
    ok "(4f) this answer carries no grade (a binary without it, or the grade off): (4)/(4b)/(4d) measure the answer as it is"
else
    no "(4f) the answer minus the grade ($a_g0s0_bytes B) is not the RIPWIRE_ANSWER_GRADE=0 answer (${#A_OUT_UGOFF} chars): ungrade.py and the grade disagree"
fi
# CHAIN-RESTACK 2026-12-01 (S1 over ANSWER-GRADE, both by design): the answer carries the grade AND the subject. The grade is
# taken out first (A_OUT is the ungraded answer, still with its subject), then (4)/(4d) strip the subject too (SUBJ_STRIP), so
# their 3000 / 3500 B ceilings measure exactly what they measured before either. (4b), the WHOLE answer, moves to 5100 B (the grade's
# +353 B and the subject's +208 B over 4600 B); (4g) keeps the old 4600 B ceiling on the answer minus both.
# RE-PIN 2026-12-01 (lane qsubject-core, card S1; rule 4): page 1 carries the question's subject — subject="FLOORANCHOR_uniquefn" on the
# root and its full-legend clause "; subject=: what the question asks about, ... nothing was routed, ranked or cut by it" — +208 B on
# this answer (measured: 4447 -> 4655 B on macOS; CI's longer /var/folders root: 4686). Report-only by contract (questionsubjectcheck
# (O)): it names what was asked, it is not padding. By the act line's precedent, (4) and (4d) normalise the attribute and its clause
# out (SUBJ_STRIP) and keep their 3000 / 3500 B ceilings measuring what they measured; (4b), the WHOLE answer, moves 4600 -> 4800 B by
# the measured cost; (4h) proves the strip is live and removed ONLY the subject (the RIPWIRE_QSUBJECT=0 answer, est_tokens= aside).
SUBJ_STRIP='import re,sys; s=sys.stdin.read(); i=s.find(">"); s=re.sub(r" subject(?:_type|_multi)?=\"[^\"]*\"","",s[:i])+s[i:]; w="; subject=: what the question asks about, read from its words (a symbol\x27s selector unless subject_type= names another kind); report-only: nothing was routed, ranked or cut by it"; s=s.replace(w,"").replace("; subject_type=literal|file|glob: a quoted text, a file or a name pattern","").replace("; subject_multi=1: it asks for every definition",""); sys.stdout.write(s)'
A_OUT_NOACT="$( printf '%s' "$A_OUT" | python3 -c "$ACT_STRIP" | python3 -c "$SUBJ_STRIP" )"
a_norm_bytes="$( printf '%s' "$A_OUT_NOACT" | python3 -c 'import re,sys; s=sys.stdin.read(); s=re.sub(r"<callers [^>]*>.*?</callers>","",s,flags=re.S); s=re.sub(r"; callers of=:.*?next= lists the whole caller radius","",s,flags=re.S); sys.stdout.write(s)' | sed -E 's/ e="[0-9]+"//g; s/; e= on a d row: the 1-based line where that definition ends, body-inclusive; absent when the extent is not known \(extent_suspect, docs, config\), never 0; l= is the line of the definition.s name, so a definition can start above l=//' \
                 | python3 -c 'import re,sys; s=sys.stdin.read(); s=re.sub(r"<t p=\"[^\"]*\" sym=\"[^\"]*\"/>","",s); m=re.search(r"; tail: [^\]]*?budget-trimmed row\)",s); s=s.replace(m.group(0),"x"*391) if m and len(m.group(0))>391 else s; sys.stdout.write(s)' | wc -c | tr -d ' ' )"
case "$a_bytes$a_norm_bytes" in *[!0-9]*|'') no "(4) byte counts are not numeric ('$a_bytes' / '$a_norm_bytes')"; a_bytes=999999; a_norm_bytes=999999 ;; esac
[ "$a_norm_bytes" -lt 3000 ] && ok "(4) the floored bundle without e= and its clause is $a_norm_bytes B (< 3000; pre-fix was 5307 B on this fixture)" \
                             || no "(4) the floored bundle without e= and its clause is $a_norm_bytes B, over the 3000 B ceiling"
case "$a_graded_bytes" in *[!0-9]*|'') no "(4b) byte count is not numeric ('$a_graded_bytes')"; a_graded_bytes=999999 ;; esac
[ "$a_graded_bytes" -lt 5100 ] && ok "(4b) the whole floored bundle is $a_graded_bytes B (< 5100 with e=, the tail page rows, the caller hop, the act line, the answer grade, the subject and their legend clauses)" \
                               || no "(4b) the whole floored bundle is $a_graded_bytes B, over the 5100 B ceiling"
a_bare_bytes="$( printf '%s' "$A_OUT" | python3 -c "$SUBJ_STRIP" | wc -c | tr -d ' ' )"
[ "$a_bare_bytes" -lt 4600 ] && ok "(4g) the whole floored bundle minus the answer grade and the subject is $a_bare_bytes B (< 4600, the ceiling before both)" \
                             || no "(4g) the whole floored bundle minus the answer grade and the subject is $a_bare_bytes B, over the 4600 B ceiling before both"
A_OFF="$( RIPWIRE_NO_CALLER_HOP=1 rw --for=FLOORANCHOR_uniquefn --legend=full | python3 "$UG" )"
A_OFF_ALL="$( RIPWIRE_NO_CALLER_HOP=1 RIPWIRE_NO_ACTLINE=1 rw --for=FLOORANCHOR_uniquefn --legend=full | python3 "$UG" )"
A_OFF="$( printf '%s' "$A_OFF" | python3 -c "$ACT_STRIP" | python3 -c "$SUBJ_STRIP" )"
A_OFF_ALL="$( printf '%s' "$A_OFF_ALL" | python3 -c "$SUBJ_STRIP" )"
a_off_bytes="$( printf '%s' "$A_OFF" | wc -c | tr -d ' ' )"
a_on_strip="$( printf '%s' "$A_OUT_NOACT" | python3 -c 'import re,sys; s=sys.stdin.read(); s=re.sub(r"<callers [^>]*>.*?</callers>","",s,flags=re.S); s=re.sub(r"; callers of=:.*?next= lists the whole caller radius","",s,flags=re.S); s=re.sub(r" est_tokens=\"[0-9]+\"","",s); sys.stdout.write(s)' )"
a_off_strip="$( printf '%s' "$A_OFF" | sed -E 's/ est_tokens="[0-9]+"//g' )"
if [ -n "$A_OFF" ] && [ "$a_on_strip" = "$a_off_strip" ] && [ "$a_off_bytes" -lt 3500 ]; then
    ok "(4d) the answer minus the caller hop is the RIPWIRE_NO_CALLER_HOP=1 answer ($a_off_bytes B, < the 3500 B ceiling)"
else
    no "(4d) the answer minus the caller hop differs from RIPWIRE_NO_CALLER_HOP=1, or that answer is $a_off_bytes B (>= 3500)"
fi
# (4e) the act strip is live and exact: on an answer carrying the act line it removed bytes, and what is left is the hop-off,
# act-off answer once the hop is stripped (so ACT_STRIP cannot hide anything but the act line from (4) and (4d)).
if printf '%s' "$A_OUT" | grep -q '<act read="'; then
    if [ "${#A_OUT_NOACT}" -lt "${#A_OUT}" ] \
       && [ "$( printf '%s' "$A_OFF" | sed -E 's/ est_tokens="[0-9]+"//g' )" = "$( printf '%s' "$A_OFF_ALL" | sed -E 's/ est_tokens="[0-9]+"//g' )" ]; then
        ok "(4e) the act strip removed the act line only (${#A_OUT} -> ${#A_OUT_NOACT} chars; the hop-off answer minus it is RIPWIRE_NO_ACTLINE=1's)"
    else
        no "(4e) the act strip removed nothing, or the hop-off answer minus the act line is not the RIPWIRE_NO_ACTLINE=1 answer"
    fi
else
    ok "(4e) this answer carries no act line (a binary without it, or RIPWIRE_NO_ACTLINE): (4)/(4d) measure the answer as it is"
fi
# (4h) the subject strip is live and exact: on an answer carrying subject= it removed bytes, and what is left is the RIPWIRE_QSUBJECT=0
# answer (est_tokens= aside: it prices the subject's bytes), so SUBJ_STRIP cannot hide anything but the subject from (4) and (4d).
A_NOSUBJ="$( RIPWIRE_QSUBJECT=0 rw --for=FLOORANCHOR_uniquefn --legend=full | python3 "$UG" )"
if printf '%s' "$A_OUT" | grep -q ' subject="'; then
    a_subj_strip="$( printf '%s' "$A_OUT" | python3 -c "$SUBJ_STRIP" | sed -E 's/ est_tokens="[0-9]+"//g' )"
    if [ -n "$A_NOSUBJ" ] && [ "${#a_subj_strip}" -lt "${#A_OUT}" ] && [ "$a_subj_strip" = "$( printf '%s' "$A_NOSUBJ" | sed -E 's/ est_tokens="[0-9]+"//g' )" ]; then
        ok "(4h) the subject strip removed the subject only (${#A_OUT} -> ${#a_subj_strip} chars; what is left is RIPWIRE_QSUBJECT=0's answer)"
    else
        no "(4h) the subject strip removed nothing, or the answer minus its subject is not the RIPWIRE_QSUBJECT=0 answer"
    fi
else
    ok "(4h) this answer carries no subject (a binary without it, or RIPWIRE_QSUBJECT=0): (4)/(4d) measure the answer as it is"
fi
if printf '%s' "$A_OUT" | grep -q ' e="'; then
    [ "$a_norm_bytes" -lt "$a_bytes" ] \
        && ok "(4c) the normalisation in (4) removed e= bytes ($a_bytes -> $a_norm_bytes B), so the 3000 B twin is live" \
        || no "(4c) the answer carries e= but normalising it removed nothing — the (4) twin would be inert"
else
    ok "(4c) this answer carries no e= (a binary without it): (4) measures the answer as it is"
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (5) nothing matched ⇒ nothing claimed ==="
# ═══════════════════════════════════════════════════════════════════════════
Z_OUT="$( rw --for=ZZQQNOSUCHTOKENXYZ --legend=full )"
z_rows="$( printf '%s' "$Z_OUT" | ranked )"
z_bytes="$( printf '%s' "$Z_OUT" | wc -c | tr -d ' ' )"
if [ "$z_rows" = "0" ] && printf '%s' "$Z_OUT" | grep -q '<sigs></sigs>'; then
    ok "(5) a query nothing scores on emits an empty <sigs> ($z_bytes B), not 40 arbitrary rows"
else
    no "(5) a no-match query still emitted $z_rows signature rows ($z_bytes B)"
fi
printf '%s' "$Z_OUT" | grep -q 'relevance floor: kept 0 of 40' \
    && ok "(5b) and it says so: kept 0 of 40" \
    || no "(5b) the empty bundle does not disclose why it is empty"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (6) INERT on a query with real material — the guard never shrinks a full bundle ==="
# ═══════════════════════════════════════════════════════════════════════════
F_OUT="$( rw --for="unrelated alpha" )"
f_rows="$( printf '%s' "$F_OUT" | ranked )"
if [ "$f_rows" = "40" ] && ! printf '%s' "$F_OUT" | grep -q 'relevance floor'; then
    ok "(6) 60 positively-scoring symbols ⇒ the full 40-row quota, and NO floor note (inert, byte-neutral)"
else
    no "(6) the floor interfered with a well-matched query: rows=$f_rows, note present=$( printf '%s' "$F_OUT" | grep -c 'relevance floor' )"
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (7) the JSON dialect floors identically ==="
# ═══════════════════════════════════════════════════════════════════════════
J_OUT="$( rw --for=FLOORANCHOR_uniquefn --json )"
j_rows="$( printf '%s' "$J_OUT" | grep -oE '"sig":|"pointer":' | wc -l | tr -d ' ' )"
if [ "$j_rows" = "1" ] && ! printf '%s' "$J_OUT" | grep -q 'ci-hidden'; then
    ok "(7) --json emits the anchor row alone"
else
    no "(7) --json still padded: $j_rows rows, dot-dir present=$( printf '%s' "$J_OUT" | grep -c 'ci-hidden' )"
fi
JZ_OUT="$( rw --for=ZZQQNOSUCHTOKENXYZ --json )"
printf '%s' "$JZ_OUT" | grep -q '"sigs":\[\]' \
    && ok "(7b) --json answers a no-match query with an empty sigs array" \
    || no "(7b) --json still answered a no-match query with rows"
if command -v python3 >/dev/null 2>&1; then
    if printf '%s' "$J_OUT"  | python3 -c 'import json,sys; json.load(sys.stdin)' 2>/dev/null; then ok "(7c) the floored --json bundle parses"; else no "(7c) the floored --json bundle is not valid JSON"; fi
    if printf '%s' "$JZ_OUT" | python3 -c 'import json,sys; json.load(sys.stdin)' 2>/dev/null; then ok "(7d) the empty --json bundle parses"; else no "(7d) the empty --json bundle is not valid JSON"; fi
fi

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (8) MCP parity — the for verb floors too ==="
# ═══════════════════════════════════════════════════════════════════════════
MCP_OUT="$( printf '%s\n%s\n%s\n' \
    '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
    '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"for","arguments":{"path":"'"$SB"'","task":"FLOORANCHOR_uniquefn"}}}' \
    | "$BIN" "$SB" --mcp --no-cache 2>/dev/null | tail -1 )"
if printf '%s' "$MCP_OUT" | grep -q 'anchor\.c' && ! printf '%s' "$MCP_OUT" | grep -q 'ci-hidden' && ! printf '%s' "$MCP_OUT" | grep -q 'noise\.c'; then
    ok "(8) the MCP for verb serves the anchor and none of the padding"
else
    no "(8) the MCP for verb still pads — one bundle-composition rule may not have two behaviours"
    printf '%s\n' "$MCP_OUT" | cut -c1-400
fi
printf '%s' "$MCP_OUT" | grep -q 'relevance floor' \
    && ok "(8b) and it carries the same disclosure" \
    || no "(8b) the MCP dialect shrank without disclosing it"

# ═══════════════════════════════════════════════════════════════════════════
echo "=== (9) determinism + well-formed XML on every floored surface ==="
# ═══════════════════════════════════════════════════════════════════════════
for q in FLOORANCHOR_uniquefn ZZQQNOSUCHTOKENXYZ "unrelated alpha"; do
    r1="$( rw --for="$q" )"
    r2="$( rw --for="$q" )"
    if [ "$r1" = "$r2" ]; then ok "(9) --for=$q is byte-identical across runs"; else no "(9) --for=$q is nondeterministic"; fi
    if command -v xmllint >/dev/null 2>&1; then
        if printf '%s' "$r1" | xmllint --noout - 2>/dev/null; then ok "(9b) --for=$q is well-formed XML"; else no "(9b) --for=$q is not well-formed XML"; fi
    fi
done

echo
[ "$fail" = 0 ] && { echo "relevancefloorcheck: PASS"; exit 0; } || { echo "relevancefloorcheck: FAIL"; exit 1; }
