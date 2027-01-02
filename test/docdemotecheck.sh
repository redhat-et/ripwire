#!/usr/bin/env bash
# docdemotecheck.sh — the shape-conditional documentation-tier demotion gate.
#
#   test/docdemotecheck.sh                        # uses build/ripwire on test/docdemotefix
#   test/docdemotecheck.sh /path/to/other/ripwire # positional binary (the RED baseline run)
#   RIPWIRE_BIN=asan/ripwire test/docdemotecheck.sh
#
# WHAT IS BEING GATED. --for / --pack-task classify the QUERY's shape before they rank. When the query
# text parses as stack frames / sanitizer output / a compiler diagnostic (trace-shaped), or is a pasted
# issue-template form (bug-report-form-shaped), the DOCUMENT tier is scored down: documents by the same
# shrink-only path multiplier the fixture/generated tier already uses, and repository meta-prose (issue
# templates, CONTRIBUTING, CHANGELOG, CODE_OF_CONDUCT, SECURITY, anything under .github/) by that same
# multiplier applied twice. Demotion, never exclusion — and every firing is disclosed verbatim in the
# route= attribute, which is what makes the behaviour readable instead of magic.
#
# WHY THE FIXTURE LOOKS THE WAY IT DOES. test/docdemotefix is a purpose-built corpus, and it is built to
# LOSE on the unfixed binary: its `.github/ISSUE_TEMPLATE/bug_report.md` is ordinary GitHub boilerplate,
# and a pasted bug report retains that boilerplate, so on the pre-change binary the template outranks
# every line of source code in the repository it belongs to. Its CHANGELOG.md quotes the failure sentence
# of the traceback, which is how a changelog wins a stack-trace query. Both are the shapes the external
# retrieval lanes measured, reduced to the smallest corpus that still exhibits them — arms (b0)/(c0)
# below assert that the loss is REAL on the unfixed binary rather than assumed, so this gate cannot pass
# by measuring a corpus where nothing was ever wrong.
#
# ARMS
#   (a)  presence guard — the meta-documents this gate reasons about are actually indexed.
#   (b0) RED WITNESS — the boilerplate documents outscore the code by a wide margin on the RAW lexical
#        evidence, so the demotion has something to undo (asserted through --no-route, which never demotes).
#   (b)  bug-report form — the shape fires, the route= says so, and rank 1 is code, not a document.
#   (c0) RED WITNESS — same, for the traceback query.
#   (c)  traceback — the shape fires, the route= says so, and rank 1 is code, not a document.
#   (d)  meta-doc harder — two documents with BYTE-IDENTICAL text, one under .github/ISSUE_TEMPLATE/ and
#        one under notes/, tie on the unfixed binary and order .github first (path order); under a shaped
#        query the notes/ copy must now win, which is only true if meta-prose took the extra factor.
#   (e)  demotion, not exclusion — documents still appear in a shaped query's ranked export.
#   (f)  UNSHAPED conceptual --for is byte-identical to the pre-change golden.
#   (g)  --recall (the documents-only verb) is byte-identical to the pre-change golden, shaped query and all.
#   (h)  --no-route is byte-identical to the pre-change golden: with no route= there is nowhere to
#        disclose the demotion, so it does not happen.
#   (i)  --pack-task carries the same shape verdict and the same disclosure as --for.
#   (j)  the MCP `for` verb carries it too (surface parity, not a second implementation).
#   (k)  determinism — a shaped --for run twice is byte-identical.
#
# The three goldens were captured from the PRE-CHANGE binary and are invariance pins: (f)/(g)/(h) are
# red if the change ever leaks into a path it promised not to touch. The fixture is copied to a tmp dir
# OUTSIDE any git repo and scanned through a RELATIVE path, so no churn attribute and no absolute path
# reaches a golden.
#
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
export RIPWIRE_THETA11=0   # THETA11-FLIP (θ11 question-sites block on by default): its goldens (test/docdemotegolden_*.xml) pin the whole --for page for the doc-demote rules; the question-sites block is not theirs and is pinned by test/forqsitescheck.sh
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" docdemotecheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required for the rank assertions"; exit 2; }
echo "docdemotecheck: BIN=$BIN"

# doc-body (FOR-DOC-BODY, #561, 2026-11-06; fordocbodycheck owns it): a prose --for over a documents-heavy tree now ends with a
# <doc_body> block (the first doc files' best sections). The goldens below are the pre-doc-body answers byte for byte, and
# the demotion/ranking arms read rows, not the block, so every run here switches it off; fordocbodycheck (f3) pins
# "answer minus block == the RIPWIRE_NO_FOR_DOC_BODY=1 answer", which is what keeps these goldens honest.
export RIPWIRE_NO_FOR_DOC_BODY=1
cp -R "$ROOT/test/docdemotefix" "$TMP/docdemotefix"
cd "$TMP"

# ── the three queries, spelled once ─────────────────────────────────────────────────────────────────────
# BUGQ keeps the template scaffolding a pasted issue keeps; TRACEQ's frames point OUTSIDE the corpus on
# purpose, so nothing here can pass on the query-mention anchor instead of on the ranking; CONCEPTQ is
# ordinary prose that must match NEITHER shape.
BUGQ=$'**Describe the bug**\nA clear and concise description of what the bug is: the flush drops a pinned page.\n\n**Steps to reproduce**\nSteps to reproduce the behavior:\n1. Go to the page and open it\n2. See the error\n\n**Expected behavior**\nA clear and concise description of what you expected to happen.\n\n**Screenshots**\nIf applicable, add screenshots to help explain your problem.\n\n**Additional context**\nAdd any other context about the problem here, including the version and the platform.'
TRACEQ=$'Traceback (most recent call last):\n  File "/usr/lib/python3.11/runpy.py", line 198, in _run_module_as_main\n    return _run_code(code, main_globals, None,\n  File "/usr/lib/python3.11/runpy.py", line 88, in _run_code\n    exec(code, run_globals)\nRuntimeError: eviction of a pinned page in the page cache during flush'
CONCEPTQ='how does the evictor choose a victim page'

# rank of the first row whose path matches $2 in a candidates export $1 (empty when absent)
rank_of(){ python3 - "$1" "$2" <<'PY'
import re, sys
text = open( sys.argv[1], encoding='utf-8', errors='replace' ).read()
for m in re.finditer( r'<cand r="(\d+)"[^>]*? p="([^"]*)"', text ):
    if m.group( 2 ) == sys.argv[2]:
        print( m.group( 1 ) ); break
PY
}
# path of the rank-1 row
top_path(){ python3 - "$1" <<'PY'
import re, sys
text = open( sys.argv[1], encoding='utf-8', errors='replace' ).read()
m = re.search( r'<cand r="1"[^>]*? p="([^"]*)"', text )
print( m.group( 1 ) if m else '' )
PY
}

# Two surfaces per query, on purpose. --format=candidates is the FLAT ranked export, so it is the one
# surface where a rank is readable directly; the default --for bundle is where the route= prose lives.
# Both must tell the same story, which is why both are asserted rather than whichever is convenient.
"$BIN" docdemotefix --for="$BUGQ"     --format=candidates --no-cache >"$TMP/bug.xml"      2>/dev/null
"$BIN" docdemotefix --for="$TRACEQ"   --format=candidates --no-cache >"$TMP/trace.xml"    2>/dev/null
"$BIN" docdemotefix --for="$CONCEPTQ" --format=candidates --no-cache >"$TMP/conceptc.xml" 2>/dev/null
"$BIN" docdemotefix --for="$BUGQ" --no-route --format=candidates --no-cache >"$TMP/noroute.xml" 2>/dev/null
"$BIN" docdemotefix --for="$BUGQ"     --no-cache >"$TMP/bugfor.xml"    2>/dev/null
"$BIN" docdemotefix --for="$TRACEQ"   --no-cache >"$TMP/tracefor.xml"  2>/dev/null
# RE-PIN 2026-12-12 b (sprint073r4 order triage; rule 4): docdemotegolden_for.xml 6435 -> 6609 B (est_tokens "2574" -> "2644"), two
# changes. (1) The file-evidence prior now pools CODE rows only (src/filepool.h: a doc unit takes no window slot, pool or gain), so
# the doc-row reorder recorded in the re-pin below is undone: r=8..12 are the bug-report template's two rows, then CHANGELOG.md's
# (Unreleased at r=10, the other two as demote pointers r=11/12) — the pre-prior doc order; r=1..7 unchanged; margin_pct stays 91.
# (2) The mention note says only what the answer keeps (5c7429019): "mention anchor: 0 files + 0 symbols named in the task; stem
# lift: 1 file + 1 symbols ...", the stem lift no longer counted as a named anchor. Mechanically: the same call under
# RIPWIRE_STEMTOK=0 RIPWIRE_CLSMEM=0 RIPWIRE_NO_FILE_PRIOR=1 is the pre-sprint golden (9ad1e9224^) byte for byte, and under
# RIPWIRE_STEMTOK=0 RIPWIRE_CLSMEM=0 alone it differs from it in margin_pct= only (77 -> 89: the code rows' prior gain).
# RE-PIN 2026-12-12 (sprint073r2 gate triage, stale pin; rule 4): docdemotegolden_for.xml 6326 -> 6435 B (est_tokens "2530" -> "2574"),
# three default-on routed --for passes. (1) The file-evidence prior (src/filepool.h) reorders the DOC rows only: CHANGELOG.md (whose
# Unreleased entry is the eviction fix) r=8..10 above the bug-report template (r=11, its second row to the tail); r=1..7 (the code rows
# and notes/paging_design.md) unchanged, docs_after_code= drops (nothing to move), margin_pct 77 -> 91. (2) The stem-token lift (mention.h
# rule f) anchors src/evictor.py: mention_anchored="2" and its note. (3) The class-member lift (forinfile.h): its note only. No demotion
# byte moved. Mechanically: the same call under RIPWIRE_NO_FILE_PRIOR=1 RIPWIRE_STEMTOK=0 RIPWIRE_CLSMEM=0 is the previous golden byte
# for byte; (g) and (h) are unchanged.
# RE-PIN 2026-11-30 (lane READ-NARROW-A, src/forreadnarrowswitch.h; rule 4): docdemotegolden_noroute.xml 9571 -> 9612 B (est_tokens
# "3392" -> "3408"). The whole diff, read mechanically: est_tokens= and the three SIBLING-DEMOTE pointers gaining their row's range
# (PageCache.flush_cache l="25" e="29", PageCache.request_page l="16" e="23", PageCache.__init__ l="7" e="10"); under
# RIPWIRE_READ_NARROW_A=0 the same call is the previous golden byte for byte.
# RE-PIN 2026-11-23 (basename field default 2 -> 1, src/lexical.h kForBasenameFieldW; rule 4): docdemotegolden_for.xml 6326 -> 6326 B
# (est_tokens unchanged). At weight 1 the basename no longer outweighs pin_page's own text: PageCache.pin_page is r=1 again and
# evict_one r=2 (the pre-basename order), confidence/margin_pct/coverage re-read (76 -> 77, 33 -> 35) and the act line lists the
# two reads in that order. Mechanically: the same call under RIPWIRE_BASENAME_W=2 is the previous golden byte for byte.
# RE-PIN 2026-11-22 (lane FS2; rule 4): docdemotegolden_for.xml 6053 -> 6326 B (est_tokens "2423" -> "2530"), two intended 0.7.0 train
# changes, each proven separately. (1) LP1 (4ba1fdec6) kForBasenameFieldW=2: the query word "evictor" now meets src/evictor.py's
# basename, so evict_one rises to r=1 over PageCache.pin_page (r=2), and confidence/margin_pct/coverage re-read (78 -> 76, 36 -> 33).
# (2) BR1B (53824ea8a) the act line: <act read="src/evictor.py:4-11,src/pagecache.py:12-14,src/pagecache.py:4-29"/> and its clause.
# Mechanically: the same call under RIPWIRE_NO_ACTLINE=1 RIPWIRE_BASENAME_W=0 is the previous golden byte for byte; under
# RIPWIRE_BASENAME_W=0 alone it is the previous golden plus the act element and clause only (est_tokens masked); and the new capture
# minus the act line is the RIPWIRE_NO_ACTLINE=1 capture. No demotion byte moved; (g) and (h) are unchanged.
# RE-PIN 2026-11-18 (lane AF4 T-C, pointer kind as ptr=; rule 4): docdemotegolden_for.xml 6040 -> 6053 B (est_tokens "2418" -> "2423")
# and docdemotegolden_noroute.xml 9550 -> 9563 B ("3387" -> "3392"). The whole diff, read mechanically: est_tokens= and the demote
# legend's wording "a <t> in sigs is" -> "a <t> in sigs with no ptr= is" (13 B); no row, rank, pointer or comment position moved
# (these are demote-only answers, so no pointer gains ptr=).
# RE-PIN 2026-11-17 (BAND BC, lane body-callee-file; rule 4): docdemotegolden_noroute.xml 9514 -> 9558 B (est_tokens "3369" -> "3387"). The whole diff,
# read mechanically: est_tokens= and 44 B of the auto-bundle legend, whose bodies clause now reads "callee signatures (c p= their file when it
# is not the body's)". No row, rank or route byte moved: a fixture whose <c> rows are all same-file prints no p=.
# RE-PIN 2026-11-17 (BAND CF, lane callee-row-file; rule 4): docdemotegolden_for.xml 5985 -> 6040 B (est_tokens "2396" -> "2418").
# The whole diff, read mechanically: est_tokens= and 55 B of the bundle legend, whose callee clause now reads "same-named callees
# of one file, c p= that file when it is not the h row's". The golden's <hops> is shown="0" and prints no <c> row, so no row moved.
# RE-PIN 2026-11-15 (lane NEXT-APOS-RAW; rule 4): docdemotegolden_for.xml 5999 -> 5989 B (est_tokens "2400" -> "2396") and
# docdemotegolden_noroute.xml 9524 -> 9514 B ("3373" -> "3369"): nextAttrXml leaves ' raw inside the double-quoted next=
# (2 entities each). Verified mechanically: &apos; -> ' inside next-family values, est_tokens= masked, gives each capture exactly.
# RE-PIN 2026-11-08 (lane SIBLING-DEMOTE, stacked on R-DEDUP-B; rule 4): docdemotegolden_for.xml 6431 -> 5999 B and
# docdemotegolden_noroute.xml 9939 -> 9524 B, diffed by hand: only est_tokens and the deep same-file sibling <d> rows past answer row 10
# (for: CHANGELOG r=11/12, Contributing r=14, both tier_probe rows r=16/18; noroute: PageCache.flush_cache/request_page/__init__ r=12/13/19,
# paging_design r=15, CHANGELOG r=17/18) now print in place as <t p= sym= r=/> pointers, with the demote legend comment before the first.
# RE-PIN 2026-11-08 (lane R-DEDUP, stacked on SIZE-TRIM; rule 4): docdemotegolden_for.xml 6709 -> 6431 B and
# docdemotegolden_noroute.xml 10216 -> 9939 B. The moves: the tail legend clause (sym= minus names a sigs row or the syms block
# shows) and est_tokens; every tail row of a file whose positive-score names the sigs rows all show now prints p= only
# (pagecache.py, evictor.py, the .md pages); and SIZE-3a's same_as= on the second tier_probe <d> row (its text repeats the
# first's), which SIZE-TRIM's own test fix (next note) re-pins on its side; this golden carries both.
# RE-PIN 2026-11-08 (SIZE-TRIM test fix; rule 4): docdemotegolden_for.xml 6709 -> 6624 B (est_tokens "2684" -> "2650") and
# docdemotegolden_noroute.xml 10216 -> 10131 B ("3650" -> "3616"). SIZE-3a's same_as= on the second tier_probe <d> row (its text
# repeats the first's) and the legend clause that explains it are the whole diff (checked mechanically against the previous goldens).
# RE-PIN 2026-11-02 b (lane docs-rest CI fix 2, the tail-order legend clause; rule 4): docdemotegolden_for.xml 6542 -> 6709 B
# (est_tokens "2617" -> "2684") and docdemotegolden_noroute.xml 10049 -> 10216 B ("3583" -> "3650"). Both are code questions, so
# both carry serialize.h kForFileTailCodeFirstLegend (167 B) after the tail clause; removing it and masking est_tokens= gives the
# previous goldens byte for byte (checked mechanically).
# RE-PIN 2026-11-02 (lane docs-rest fix1, code-first --for tail; rule 4): docdemotegolden_for.xml and docdemotegolden_noroute.xml
# keep their bytes outside <tail> and their length (6542 B, 10049 B); only the ORDER of the <tail> rows moves: a code question's tail
# lists its code files first (src/forpage.h fileTailRankRows), so src/evictor.py rises above notes/paging_design.md in (f) and
# src/pagecache.py, src/evictor.py rise above the four doc files in (h). Same rows as a set, checked mechanically.
# RE-PIN 2026-10-18 (train 30, lane tail-sym merged; rule 4): docdemotegolden_for.xml 6539 -> 6557 B (est_tokens "2616" -> "2623")
# and docdemotegolden_noroute.xml 10051 -> 10069 B ("3584" -> "3591"), re-captured from the merged binary and diffed by hand:
# the ONLY bytes that moved are the tail legend clause only: "first t p= alone" / "then t p= sym=" lose the `t p=` words and sym= reads "its top symbols by lens rank (a pointer, not the answer)" (+18 B), and est_tokens with them.
# UN-PIN 2026-10-15 (lane for-body-slot FIX1; rule 4): docdemotegolden_for.xml back to its pre-lane 6529 B. The lane had
# re-pinned it to 7540 B for a pick=subtoken body (pin_page); the owner ruling dropped the subtoken fallback, and the
# question names no owner (no callable is named by a whole question word), so no body rides and the golden is byte-identical
# to the forbudget-soft FIX2 base's again.
# RE-PIN 2026-10-15 (lane forbudget-soft round C, FOLD C; rule 4): docdemotegolden_for.xml 5839 -> 6529 B (est_tokens "2340" ->
# "2616") and docdemotegolden_noroute.xml 9350 -> 10039 B ("3309" -> "3584"). Only the <tail> (page 0 of the file page after the
# rank rows, sym= on its rows, total= every positive-score file), the tail legend clause and est_tokens= moved (checked byte-equal
# with those three stripped).
# RE-PIN 2026-10-08 (train 26b: lean-answers merged): docdemotegolden_for.xml 6167 -> 5851 B (est_tokens "2467" -> "2340")
# and docdemotegolden_noroute.xml 9695 -> 9364 B ("3441" -> "3309"). Only the zero elision and its legend reading moved:
# undoing it (zeros back, reading removed, est_tokens=/at= masked) gives the train-side goldens exactly, on both fixtures,
# and no r= row spells a zero (arm (f) one row spelling). The routed golden was first re-pinned at 5902 B with the two
# rows the docs reorder moved still spelling cx="0" ccx="0" in="0"; the reorder now keeps the spelling (serialize.h).
# RE-PIN 2026-10-08 (train 26b: FE-B merged beside for-spine-span's hop-slot rule): docdemotegolden_for.xml 6268 -> 6167 B
# (est_tokens "2507" -> "2467"). FE-B binds request_page's only callee `evict_one( self )` by name alone, so the hop-slot
# rule gives request_page no <h> slot: <hops shown="1" … noedge="5"> with its one <h> row becomes <hops shown="0" …
# noedge="6">. That and est_tokens= are the whole diff against the train-side golden (checked mechanically); the header
# carries no via clause, since no row carries via="name" (arm (f) present-only via clause). The noroute golden is unchanged.
# RE-PIN 2026-10-04 (lane for-spine-span-068, by design): docdemotegolden_for.xml 5821 -> 6268 B and
# docdemotegolden_noroute.xml 9423 -> 9695 B. Every <d> row with a known extent gains e="N" right after l= (5 and 6
# rows), the full legend gains the e= clause, est_tokens moves with the bytes. The routed golden also shows the
# code-above-docs REORDER: the same 14 rows, flush_cache (r=7 -> r=5) now above the two notes/paging_design.md rows,
# <sigs docs_after_code="2"> and its reading. --no-route has no reorder (the rule is routed-path only). Checked
# mechanically: removing e=, est_tokens=, the e= clause and the docs_after_code attribute/reading leaves the no-route
# golden byte-identical and the routed one differing only in that row order. Gate: test/forsigspancheck.sh.
# RE-PIN 2026-10-04 (lane FE-B, receiver evidence): docdemotegolden_for.xml 5821 -> 6010 B (est_tokens "2328" -> "2404").
# CAUSE: pagecache.py's `evict_one( self )` names a function its file never imports — Python resolves it nowhere — so
# FE-B binds it by NAME ALONE: the hop's <c n="evict_one"> row carries via="name", and --for's header defines it (one
# present-only clause, graphlegend.h kForViaNameClause, on the hop ids the compact route serves). Verified before
# re-pinning, against the pre-change golden: the root's est_tokens=, the header clause and the row's attribute are the whole
# diff — no ranking, demotion or route byte moved, and arm (f)'s own assertions still hold. The noroute golden is
# UNCHANGED: its <bodies> carry no <calls> row through a name-only edge, so the clause does not ride (present-only).
# RE-PIN 2026-10-07 (lane/lean-answers-068, --for zero elision): docdemotegolden_for.xml 5821 -> 5505 B
# (est_tokens "2328" -> "2202") and docdemotegolden_noroute.xml 9423 -> 9092 B (est_tokens "3333" -> "3200").
# ONE identified change: a lens row omits cx=/ccx=/in= when 0 and the legend says an absent one is 0.
# Verified before re-pinning: putting cx="0"/ccx="0"/in="0" back on every r= row, deleting the zero reading
# from the legend comment and masking est_tokens=/at=, live and previous goldens are byte-identical on BOTH
# fixtures — no ranking, demotion, route or row moved. (f)/(h)'s own assertions are unchanged.
# RE-PIN 2026-09-13 (merge of lane/sc-legend and lane/for-widen): docdemotegolden_for.xml RE-MEASURED on the
# MERGED tree at 5,809 B (est_tokens "2328"), from 5,887 on for-widen's tree and 5,425 on sc-legend's. Neither
# lane's own number is the merged one, so this is measured, not summed. Three identified changes, and the golden
# carries all three:
#   sc-legend (PR #215, row 6)  the scoped <d> rows carry sc= instead of the path-repeating id= (this is the
#       SHRINK: 78 B off the rows here); route= is a code, not prose; and the callee rows of one calls block
#       merge, which adds its own reading to the legend.
#   sc-legend (PR #215, 2026-09-13)  the sc= composition rule (29 B) and the route= code's reading (54 B) join
#       the default dialect's legend -- the second present-only, and this conceptual query's root carries route=,
#       so it appears.
#   for-widen (L-W)  the query is a THIN answer under the present-only rule (coverage="36"), so the root carries
#       coverage= with its legend clause and the r=1 row's next= names the file-grain page instead of the body.
# Verified before re-pinning, against BOTH sides' goldens: the legend comment differs from for-widen's by exactly
# two insertions (the two clauses above, and the merged-callee reading) and by nothing else; the rows differ from
# sc-legend's by exactly the r=1 next=. No ranking, demotion or route byte moved, and arm (f)'s own demotion
# assertions still hold. The noroute golden is the control on the present-only rule: with no route= there is no
# route clause, and (h) proves it -- it is byte-identical on the merged tree at 9,409 B.
# RE-PIN 2026-09-10 (cap-disclosure lane, fix 2): docdemotegolden_for.xml 5505 -> 5517 B (est_tokens
# "2202" -> "2207") and docdemotegolden_noroute.xml 9556 -> 9568 B (est_tokens "3386" -> "3391"). ONE
# identified change, +12 B on each = FOUR three-byte U+2026 markers: cleanSig's 240-byte cap
# (kMaxSig, src/serialize.h) used to break a signature mid-token with NO marker at all, and now ends it
# through truncateUtf8WithEllipsis like the tool's three other signature cuts. This fixture is where it
# shows: a markdown section's "signature" is prose, so four of these rows were over the cap and had been
# truncated invisibly for the life of the golden. Verified before re-pinning: with est_tokens= normalised
# and the four new ellipses deleted, live and previous goldens are byte-identical on BOTH fixtures — no
# ranking, demotion, route or budget byte moved, and neither root is capped, so budget_bytes= (the same
# lane's fix 3) is absent from both. Gate: capdisclosurecheck arms B1/B2/B3.
# RE-PIN 2026-09-07 (head-to-head vs Graft, lane 2): both goldens +33 B, the tail legend clause only — the
# file-grain tail now excludes the files of the sigs rows actually SHOWN instead of the whole 40-candidate
# surface, and the clause defining the tail says so. Verified before re-pinning: with every comment and
# est_tokens= normalized out, old and new documents are byte-identical on both fixtures.
# RE-PIN 2026-09-05 (capture-audit wave-3 merge, L7 + V2): docdemotegolden_for.xml 5280 -> 5279 B (-1 B,
# est_tokens="2112" UNCHANGED). Both lanes re-pinned this golden on their own trees: L7 (e2bbf64) for P3's
# top-row next= (+43 B, est_tokens 2095 -> 2112) and V2 (77004e5) for F6's trailing "]" trim (-1 B). The merged
# document is L7's golden with V2's one bracket removed — verified byte-identical to L7's after normalising the
# route= trailing bracket and est_tokens=; regenerated from a git-less temp copy of the fixture as this gate runs it.
# RE-PIN 2026-09-05 (capture-audit verify-wave2 F6, lane V2): docdemotegolden_for.xml 5238 -> 5237 B (-1 B,
# est_tokens="2095" UNCHANGED). ONE identified change: the route= value's TRAILING "]" — the unbalanced half
# L10b's finding-9 trim left behind (it took the leading " [" only, so every route value on every dialect
# shipped a dangling bracket). Verified before re-pinning: with est_tokens= and that one trailing bracket
# normalised out, the live document and the previous golden are byte-identical — no ranking, demotion or
# route byte moved. Gate: routeoncecheck (a1)/(b)/(c)/(c2), which now assert BOTH ends on all five surfaces.
# RE-PIN 2026-09-04 (capture-audit wave-2 merge): docdemotegolden_for.xml 5236 -> 5234 B (-2 B, est_tokens
# 2096 -> 2095). ONE identified change: lane L10b's route= trim (finding 9 — the value no longer starts with
# " [", verbs_for.h computeLensRanking), which landed AFTER lane V1 re-pinned this golden on its own tree.
# Verified before re-pinning: with `route=" [routed:` -> `route="routed:` and est_tokens= normalised, the
# live document and the previous golden are byte-identical — no ranking, demotion or route byte moved.
# RE-PIN 2026-09-04 (capture-audit verify-wave1 N1, lane V1): docdemotegolden_for.xml 5195 -> 5236 B (+41 B,
# est_tokens="2080" -> "2096") and docdemotegolden_noroute.xml 9188 -> 9229 B (+41 B, est_tokens="3240" -> "3257").
# CAUSE: --for now prices its ROOT — est_tokens= moved from the header comment onto <ctx> and the legend gained
# the 41-byte clause defining it (over_ceiling="1" rides the root only under a --token-budget; none here).
# Verified before re-pinning: with est_tokens= and that one clause normalized out, old and new documents are
# byte-identical — no ranking, demotion or route byte moved (gate: estchargecheck #15 d; same re-pin as
# anchorcheck/routecheck the same day).
# L1 (2026-09-19): the CLI default legend is compact; (f)/(h) compare against goldens recorded from the full default, so they ask for it.
"$BIN" docdemotefix --for="$CONCEPTQ" --no-cache --legend=full >"$TMP/concept.xml"   2>/dev/null
# body-fold (train 31; rule 4, by design): the conceptual answer now ends with <fold kind="bodies"> (forbodyfoldcheck owns it).
# The golden stays the pre-fold answer byte for byte — (f) reads it off the fold-off twin — and (f-fold) pins that the default
# answer is that twin plus the fold, its legend clause, the <sigs> next pair and est_tokens, nothing else.
# member-names (train 32; rule 4, by design): owner rows may carry mem= (formembernamescheck owns it). The golden stays the pre-names
# answer too — the twin runs with RIPWIRE_NO_MEMBER_NAMES=1 — and (f-fold) masks the names and their clause (an owner the fold serves
# carries none, so the fold and the names are read together), plus (f-names) the default with the names off is that twin plus the fold.
RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_MEMBER_NAMES=1 "$BIN" docdemotefix --for="$CONCEPTQ" --no-cache --legend=full >"$TMP/conceptoff.xml" 2>/dev/null
RIPWIRE_NO_MEMBER_NAMES=1 "$BIN" docdemotefix --for="$CONCEPTQ" --no-cache --legend=full >"$TMP/conceptnn.xml" 2>/dev/null
"$BIN" docdemotefix --for="$BUGQ" --no-route --no-cache --legend=full >"$TMP/noroutefor.xml" 2>/dev/null
"$BIN" docdemotefix --recall="$BUGQ" --no-cache >"$TMP/recall.xml" 2>/dev/null

# ── (a) presence guard — the documents this gate reasons about exist in the index ────────────────────────
missing=0
for p in ".github/ISSUE_TEMPLATE/bug_report.md" "CHANGELOG.md" "CONTRIBUTING.md" \
         ".github/ISSUE_TEMPLATE/tier_probe.md" "notes/tier_probe.md" "src/evictor.py"; do
    grep -q "p=\"$p\"" "$TMP/noroute.xml" || { missing=1; printf '        absent from the index: %s\n' "$p"; }
done
[ "$missing" -eq 0 ] && ok "(a) presence: every fixture document and the source file are indexed and ranked" \
                      || no "(a) presence: the fixture did not index what this gate asserts about"

# ── (b0) RED WITNESS — on the RAW lexical evidence the template beats the code ──────────────────────────
nr_top="$( top_path "$TMP/noroute.xml" )"
case "$nr_top" in
    *.md) ok "(b0) red witness: raw lexical rank 1 for a pasted bug form is a document ($nr_top)";;
    *)    no "(b0) red witness: raw lexical rank 1 is '$nr_top', not a document — the fixture no longer exhibits the loss this gate exists to fix";;
esac

# ── (b) bug-report form — the shape fires, is disclosed, and code takes rank 1 ──────────────────────────
grep -q 'doc tier demoted' "$TMP/bugfor.xml" \
    && grep -q 'bug-report-form-shaped' "$TMP/bugfor.xml" \
    && ok "(b) bug-report form: route= discloses the demotion and names the shape" \
    || no "(b) bug-report form: no demotion disclosure in route= for a pasted issue-template query"
grep -q 'doc_tier="demoted:bug-report"' "$TMP/bug.xml" \
    && ok "(b) bug-report form: the flat candidates export carries the same fact as doc_tier=" \
    || no "(b) bug-report form: --format=candidates re-ranked without a doc_tier= attribute to say so"
bug_top="$( top_path "$TMP/bug.xml" )"
case "$bug_top" in
    src/*) ok "(b) bug-report form: rank 1 is source ($bug_top), not the issue template";;
    *)     no "(b) bug-report form: rank 1 is '$bug_top' — the document tier still wins";;
esac

# ── (c0) RED WITNESS + (c) traceback ────────────────────────────────────────────────────────────────────
"$BIN" docdemotefix --for="$TRACEQ" --no-route --format=candidates --no-cache >"$TMP/tracenr.xml" 2>/dev/null
tnr_top="$( top_path "$TMP/tracenr.xml" )"
case "$tnr_top" in
    *.md) ok "(c0) red witness: raw lexical rank 1 for a pasted traceback is a document ($tnr_top)";;
    *)    no "(c0) red witness: raw lexical rank 1 is '$tnr_top', not a document — the traceback loss is no longer in the fixture";;
esac
grep -q 'doc tier demoted' "$TMP/tracefor.xml" \
    && grep -q 'trace-shaped' "$TMP/tracefor.xml" \
    && ok "(c) traceback: route= discloses the demotion and names the shape" \
    || no "(c) traceback: no demotion disclosure in route= for a pasted traceback"
grep -q 'doc_tier="demoted:trace"' "$TMP/trace.xml" \
    && ok "(c) traceback: the flat candidates export carries the same fact as doc_tier=" \
    || no "(c) traceback: --format=candidates re-ranked without a doc_tier= attribute to say so"
tr_top="$( top_path "$TMP/trace.xml" )"
case "$tr_top" in
    src/*) ok "(c) traceback: rank 1 is source ($tr_top), not the changelog";;
    *)     no "(c) traceback: rank 1 is '$tr_top' — the document tier still wins";;
esac

# ── (d) repository meta-prose takes the factor TWICE ────────────────────────────────────────────────────
# The two tier_probe documents carry byte-identical text, so any rank difference between them is the tier
# and nothing else. On the unfixed binary they tie and .github/ sorts first.
meta_rank="$( rank_of "$TMP/bug.xml" ".github/ISSUE_TEMPLATE/tier_probe.md" )"
note_rank="$( rank_of "$TMP/bug.xml" "notes/tier_probe.md" )"
if [ -n "$meta_rank" ] && [ -n "$note_rank" ] && [ "$note_rank" -lt "$meta_rank" ]; then
    ok "(d) meta-prose demoted harder: notes/tier_probe.md r=$note_rank above the .github/ twin r=$meta_rank"
else
    no "(d) meta-prose not demoted harder: notes/ r='$note_rank' vs .github/ r='$meta_rank' (identical text, so only the tier can separate them)"
fi

# ── (e) demotion, NOT exclusion ─────────────────────────────────────────────────────────────────────────
grep -q 'p="[^"]*\.md"' "$TMP/bug.xml" \
    && ok "(e) documents are demoted, not removed — a .md row still ranks under a shaped query" \
    || no "(e) no document survived a shaped query: this is exclusion, which the tier contract forbids"

# ── (f) UNSHAPED conceptual --for is byte-identical to the pre-change golden ─────────────────────────────
grep -q 'doc tier demoted' "$TMP/concept.xml" \
    && no "(f) conceptual query claimed a demotion: the detector over-fires on ordinary prose" \
    || ok "(f) conceptual query: no demotion claimed"
grep -q 'doc_tier="' "$TMP/conceptc.xml" \
    && no "(f) conceptual query emitted a doc_tier= attribute: the detector over-fires on ordinary prose" \
    || ok "(f) conceptual query: no doc_tier= attribute on the candidates export either"
diff -q "$TMP/conceptoff.xml" "$ROOT/test/docdemotegolden_for.xml" >/dev/null \
    && ok "(f) conceptual --for (fold-off twin) byte-identical to the pre-change golden" \
    || no "(f) conceptual --for (fold-off twin) drifted from test/docdemotegolden_for.xml"
cat > "$TMP/ffold.py" <<'PYF'
import re, sys
t, o = open(sys.argv[1]).read(), open(sys.argv[2]).read()
if '<fold kind="bodies"' not in t: sys.exit(1)
t = re.sub(r'<fold .*?</fold>', '', t, flags=re.S)
t = re.sub(r'; fold kind=bodies:.*?sigs_next= the signatures-only re-call', '', t, flags=re.S)
m = re.search(r'<sigs\b[^>]*>', t)
if m: t = t[:m.start()] + re.sub(r' next="--expand=[^"]*"', '', m.group(0)).replace(' sigs_next="', ' next="') + t[m.end():]
t = t.replace('[sigs sigs_next=: one', '[sigs next=: one')
names = len(sys.argv) > 3   # (f-fold): the member names (mem=, its clause) masked; (f-names) runs with them off and masks nothing
if names:
    t = re.sub(r' mem="[^"]*"( mem_more="\d+")?', '', t)
    t = re.sub(r'; mem= on an owner d row:[^;]*?mem_more= the member names not listed', '', t)
mask = lambda x: re.sub(r' est_tokens="\d+"', '', x)
sys.exit(0 if mask(t) == mask(o) else 1)
PYF
if python3 "$TMP/ffold.py" "$TMP/concept.xml" "$TMP/conceptoff.xml" mask-names
then ok "(f-fold) the default conceptual answer is the golden's answer plus the fold and the member names, nothing else moved"; else no "(f-fold) the default conceptual answer differs from its fold-off twin outside the fold and the member names"; fi
if python3 "$TMP/ffold.py" "$TMP/conceptnn.xml" "$TMP/conceptoff.xml"
then ok "(f-names) names off: the default conceptual answer is the golden's answer plus the fold, unmasked"; else no "(f-names) names off: the default answer differs from its fold-off twin outside the fold"; fi
# (f) one row spelling: every r= row of a --for answer omits a zero cx=/ccx=/in= (the lens legend: absent = 0), the rows
# the code-above-docs reorder moved and re-headed (serialize.h reorderDocsAfterCode) included. This routed question
# moves the two notes/paging_design.md rows below the code.
if [ -s "$TMP/concept.xml" ] && grep -q '<ctx ' "$TMP/concept.xml"; then
    zrows="$( grep -oE '<d [^>]* r="[0-9]+"[^>]*>' "$TMP/concept.xml" | grep -cE ' (cx|ccx|in)="0"' )"
    if [ "$zrows" = "0" ]; then ok "(f) no --for row spells a zero cx=/ccx=/in= (moved rows included)"
    else no "(f) $zrows --for row(s) still spell a zero cx=/ccx=/in= (a re-headed row lost the lens spelling)"; fi
else
    no "(f) conceptual --for produced no <ctx> root, so the row-spelling arm proves nothing"
fi
# (f) present-only via clause: the header's via="name" reading rides only when a row carries via="name". On this
# fixture the one hop whose only callee is name-only (request_page -> evict_one) takes no <h> slot (the hop-slot rule,
# test/forsigspancheck.sh (H)), so no row is left to carry the attribute and the clause must not ride either.
if [ -s "$TMP/concept.xml" ] && grep -q '<ctx ' "$TMP/concept.xml"; then
    # a ROW's attribute (an element's), not the legend's own spelling of it (`via="name" on a <c> row`)
    if grep -q 'matched by name alone' "$TMP/concept.xml" && ! grep -Eq '<[a-z]+ [^<>]*via="name"' "$TMP/concept.xml"; then
        no "(f) the via=\"name\" legend clause rides with no via=\"name\" row in the answer (a hop dropped by the hop-slot rule still counted)"
    else
        ok "(f) the via=\"name\" legend clause rides only beside a via=\"name\" row"
    fi
else
    no "(f) conceptual --for produced no <ctx> root, so the present-only via arm proves nothing"
fi

# ── (g) --recall untouched ──────────────────────────────────────────────────────────────────────────────
diff -q "$TMP/recall.xml" "$ROOT/test/docdemotegolden_recall.golden" >/dev/null \
    && ok "(g) --recall byte-identical to the pre-change golden on the same shaped query" \
    || no "(g) --recall drifted from test/docdemotegolden_recall.golden — the documents lens must not take the ranking tier"

# ── (h) --no-route untouched ────────────────────────────────────────────────────────────────────────────
diff -q "$TMP/noroutefor.xml" "$ROOT/test/docdemotegolden_noroute.xml" >/dev/null \
    && ok "(h) --no-route byte-identical to the pre-change golden (no route= ⇒ no undisclosed demotion)" \
    || no "(h) --no-route drifted from test/docdemotegolden_noroute.xml"
grep -q 'doc_tier="' "$TMP/noroute.xml" \
    && no "(h) --no-route emitted a doc_tier= attribute: the opt-out path must not demote at all" \
    || ok "(h) --no-route carries no doc_tier= attribute"

# ── (i) --pack-task carries the same verdict and disclosure ─────────────────────────────────────────────
"$BIN" docdemotefix --pack-task="$BUGQ" --no-cache >"$TMP/pack.xml" 2>/dev/null
grep -q 'doc tier demoted' "$TMP/pack.xml" && grep -q 'bug-report-form-shaped' "$TMP/pack.xml" \
    && ok "(i) --pack-task discloses the same demotion as --for" \
    || no "(i) --pack-task did not disclose the demotion — the two verbs share one ranking and must share its disclosure"

# ── (j) the MCP `for` verb, same fact, same words ───────────────────────────────────────────────────────
python3 - "$BIN" "$TMP/docdemotefix" "$BUGQ" >"$TMP/mcp.txt" 2>/dev/null <<'PY'
import json, subprocess, sys
binp, root, task = sys.argv[1], sys.argv[2], sys.argv[3]
req = [ json.dumps( { "jsonrpc": "2.0", "id": 1, "method": "initialize" } ),
        json.dumps( { "jsonrpc": "2.0", "id": 2, "method": "tools/call",
                      "params": { "name": "for", "arguments": { "path": root, "task": task } } } ) ]
p = subprocess.run( [ binp, "--mcp" ], input = "\n".join( req ) + "\n",
                    capture_output = True, text = True )
for line in p.stdout.splitlines():
    try:
        r = json.loads( line )
    except Exception:
        continue
    if r.get( "id" ) == 2 and "result" in r:
        sys.stdout.write( r["result"]["content"][0]["text"] )
PY
if [ -s "$TMP/mcp.txt" ]; then
    grep -q 'doc tier demoted' "$TMP/mcp.txt" && grep -q 'bug-report-form-shaped' "$TMP/mcp.txt" \
        && ok "(j) MCP for verb discloses the same demotion as the CLI --for" \
        || no "(j) MCP for verb did not disclose the demotion — CLI/MCP ranking parity is broken"
else
    no "(j) MCP for verb returned nothing (the parity arm must not pass by producing no output)"
fi

# ── (k) determinism on the shaped route ─────────────────────────────────────────────────────────────────
"$BIN" docdemotefix --for="$BUGQ" --format=candidates --no-cache >"$TMP/bug2.xml" 2>/dev/null
diff -q "$TMP/bug.xml" "$TMP/bug2.xml" >/dev/null \
    && ok "(k) determinism: a shape-matched --for run twice is byte-identical" \
    || no "(k) determinism: two shape-matched --for runs differ"

[ "$fail" -eq 0 ] && echo "docdemotecheck: ALL PASS" || echo "docdemotecheck: FAILURES"
exit "$fail"
