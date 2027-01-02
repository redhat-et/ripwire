#!/usr/bin/env bash
# pagingsweepcheck.sh — §P8 contract gate: --limit/--offset must be HONORED, not accepted-and-ignored,
# and a verb that caps must SAY how many rows it printed.
#
# THE TWO BUGS THIS PINS ( "Contract-level", bullets 1 and 2):
#
#   1. --limit/--offset silently ignored. Before this gate, `--cochange --limit=3` emitted 30 rows, so a
#      paging loop over --cochange NEVER TERMINATED and never errored — it re-read the same first page
#      forever. Same for --owners/--clones/--doc-drift/--communities/--whereis/--grep. The fix HONORS
#      paging in all of them, using the exact six-attribute vocabulary --lint already emits
#      (shown= total= has_more= next_offset= offset= limit=), so one parser reads every paging verb.
#
#   2. Four verbs capped silently: --hotspots said ranked="185" and printed 40; --cochange pairs="363" → 30;
#      --whereis hits="2560" → 60; --clones said groups="36" type3="108" while printing 76 <group> rows —
#      NEITHER attribute was the row count. The fix adds shown= + capped="0|1" beside each verb's own total
#      (the shape --grep already used: hits= shown= capped=). The caps themselves STAY — they are sane
#      defaults, now raisable with the newly-honored --limit.
#
# THE THREE THIS ROUND CLOSES (the same §P8 work, found half-done by a cross-lane pass):
#
#   G1. TWO paging vocabularies coexisted. --callers/--callees/--tree (main.cpp) and --deps (serialize.h)
#       CUT their rows for --limit but disclosed only `offset= limit=` (the retired pageAttr() helper) —
#       no shown/capped/total/has_more/next_offset, so a paging loop over them could not TERMINATE either.
#       Meanwhile --impact and --uses ignored --limit outright (--impact printed a fixed 40 with a partial
#       shown=/capped= disclosure; --uses printed everything and said nothing). All six now speak
#       pageview.h's ONE vocabulary, and pageAttr() is deleted so a second one cannot come back.
#   G3. --match was missed while its sibling --grep got paging: `--match=… --limit=5` still emitted 100
#       rows under a bare shown=/capped=. It is windowed now, default cap unchanged.
#   G2. --limit/--offset stayed accept-and-ignore on the default map and ~15 other verbs. Rather than
#       paginate all of them, cli.h's validateModifierGuards now REFUSES the pair on a verb that does not
#       honor it (check (K)) — the honesty hole, closed the way every other silently-no-op modifier is.
#
# BYTE-NEUTRALITY, and its deliberate exceptions. Check (E) asserts the un-paginated opening tag of every
# touched verb carries no paging attrs, so a caller that never passes --limit sees the pre-§P8 shape. The
# EXCEPTIONS are bug 2's whole point: a verb that CAPS now discloses shown= and capped= on its ROOT ELEMENT
# even with no --limit, because a silent cap is exactly the bug being closed. Enumerated, so (I) can be read
# as a closed claim rather than a fuzzy one:
#
#   verb            un-paginated delta vs the pre-change binary
#   --hotspots      + shown= capped=          (round 1)
#   --cochange      + shown= capped=          (round 1)
#   --clones        + shown= capped=          (round 1)
#   --whereis       + shown= capped=          (round 1)
#   --grep          + shown= capped=          (round 1)
#   --doc-drift     + shown= capped=          (round 1)
#   --owners        (none — never capped)     (round 1)
#   --communities   − shown= capped=          THIS round, N4: the bare pair duplicated shown_modules=/
#                                             modules_capped= for the same listing. The noun-prefixed pair
#                                             is the one that survives (two listings coexist there), so the
#                                             bare one is DROPPED — the only subtractive change in the set.
#   --deps          + files= shown= capped=   THIS round: it caps at --pack-top-n (default 40) of 179 files
#                                             and never said so. files= is part of the delta because the
#                                             un-paginated tag was a BARE `<deps>` — the total only appeared
#                                             when paging was active, so shown="40" would have had nothing
#                                             to be capped AGAINST (rule 2 requires a total beside shown=).
#                                             <health files="785"> is a different number (every indexed
#                                             file, not just those with includes) and is NOT normalized.
# --deps  <health>/<f instab=>  (a SEPARATE fix
#                    content changed too         landing in the same session, unrelated to paging): <f
#                                             instab=> is now project-only Ce (was counting system/
#                                             third-party includes too), and <health>'s ccd/acd/nccd/shape
#                                             are now computed over dep_files= (dependency-capable files
#                                             only — a NEW attribute, alongside the unchanged files=), not
#                                             every indexed file. The `<health .../>` tag content and every
#                                             `instab="…"` VALUE are normalized below (strip()) — this is
#                                             the only entry in this table whose delta is NOT a paging
#                                             change; it exists so this check keeps testing paging
#                                             specifically instead of failing on unrelated, deliberate,
#                                             separately-gated content fixes (see depsprecisecheck.sh /
#                                             propcostcheck.sh for THEIR gates).
#   --match         (none — already spelled shown=/capped=; pageview emits the identical bytes)
#   --impact        (none — already spelled shown=/capped=; pageview emits the identical bytes)
#   --callers       (none — no display cap, so discloseCap=false keeps the tag byte-identical)
#   --callees       (none — same)
#   --tree          (none — same)
#   --uses          (none — same)
#
# §P15/§P16 residual: seven more verbs joined the honoring set — each already spelled its own shown=/capped=
# (or, for the never-capped ones, spelled nothing at all), so the delta table extends the same way:
#   --seams             (none — already spelled bare shown=/capped=; pageDisclosure emits the identical bytes)
#   --zoom              (none — no display cap, so discloseCap=false keeps the tag byte-identical)
#   --external-surface  (none — already spelled bare shown=/capped=; pageDisclosure emits the identical bytes)
#   --dead-code         (none — no display cap, so discloseCap=false keeps the tag byte-identical)
#   --mentions          (none — same)
#   --graph-query       (none — already spelled bare shown=/capped=; pageDisclosure emits the identical bytes)
#   --stray-content     (none — no display cap on the outer refs listing, so discloseCap=false keeps the tag
#                        byte-identical; its per-ref <file> children keep their own separate maxFiles cap)
#
# Everything outside that table must be byte-equal. Check (I) proves it literally when RIPWIRE_PREBIN points
# at a pre-change binary; it is SKIPPED otherwise, so the gate stays runnable in CI, where none exists.
#
# Usage:  RIPWIRE_BIN=build/ripwire bash test/pagingsweepcheck.sh
#         RIPWIRE_BIN=build/ripwire RIPWIRE_PREBIN=/tmp/ripwire.pre bash test/pagingsweepcheck.sh
# Exits non-zero on any failure; prints PASS/FAIL per check, ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
PREBIN="${RIPWIRE_PREBIN:-}"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" pagingsweepcheck   # a binary that cannot run fails every arm: stop before them
# Inherited from a hook running the suite, GIT_DIR/GIT_WORK_TREE/GIT_INDEX_FILE/GIT_COMMON_DIR would aim
# every git and ripwire call below at the caller's repository (GIT_COMMON_DIR too: it redirects refs even
# when GIT_DIR is unset) — the paging fixture's own init/commit/branch calls, and the ref scans of the
# --whereis and --stray-content rows, which must read ONLY the refs that fixture holds (see
# mkPagingFixture). The clearing this gate used to hand-roll here is now test/lib/clean-env.sh's, sourced
# at the top, which also carries the object-directory names neither hand-rolled copy had.
cd "$ROOT" || exit 2

echo "pagingsweepcheck: BIN=$BIN  PREBIN=${PREBIN:-<none>}"

# PAGE_CORPUS lets one arm point at a corpus other than this checkout. The paging contract
# (limit windows, offset advances, has_more terminates) is a property of the CODE, not of the corpus, so
# an arm whose row supply this repo cannot guarantee is re-anchored onto a fixture built below rather
# than left to red on whichever clone happens to be short of rows — and so is an arm whose INPUT this
# checkout cannot hold still between two runs (--whereis: the ref namespace). Defaults to $ROOT: every
# other arm is untouched.
# §R-J: --grep's <unindexed> block (queries/*.scm-class hits) is a SEPARATE population from the indexed
# hits= this whole file's paging CONTRACT is about. Stripped here, at the one seam every page_verb capture
# runs through, so a pattern that happens to also live in an unsupported-ext file cannot inflate a generic
# `<hit `/`<f p=`-style row count this file pins to an exact number.
# H4 (capture-audit 2026-09-04): that block is no longer unwindowed — it carries its own
# count=/shown=/capped= and obeys the same --limit/--offset (test/sublistcountcheck.sh owns that property).
# So the opening tag now has attributes, and this strip matches the tag rather than the byte string
# `<unindexed>`; without the widening the block survived the strip and every grep row count doubled.
stripUnindexed(){ sed -E 's#<unindexed[^>]*>.*</unindexed>##'; }
# L1 (2026-09-19): the CLI default legend is compact and spells each verb's row shape ('<s t=', '<hit ', '<f p=' …) inside its
# comment, which the row-element counts below would read as real rows; every capture here is an XML verb, so both helpers ask for the full legend.
run(){  "$BIN" "${PAGE_CORPUS:-$ROOT}" "$@" --legend=full --cache="$( cacheFor "${PAGE_CORPUS:-$ROOT}" )" 2>/dev/null | stripUnindexed; }
cold(){ "$BIN" "${PAGE_CORPUS:-$ROOT}" "$@" --legend=full --no-cache 2>/dev/null | stripUnindexed; }

# ── one primed cache per corpus, and why that is not a weakening ──────────────────────────────────────
# Every arm below invokes the binary five-to-eight times over a corpus that does not change for the
# gate's whole lifetime, and --no-cache made each of those invocations pay a full cold parse of the tree.
# What this gate asserts is the PAGING contract — row counts, the six-attribute vocabulary, seam
# continuity, termination, cap disclosure, refusal. None of that is a claim about parsing, and none of it
# is a claim about the cache: --cache transparency (a warm run's bytes == a cold run's bytes, on this same
# binary) is proven on its own, against its own corpora, by test/regression.sh sections 2 / 2b / 2c. So a
# primed cache cannot change WHAT an arm here proves; it only stops the arm from re-parsing the tree in
# order to prove it. If transparency ever breaks, section 2 goes red — this gate is not the place that
# claim lives, and it must not silently become a second, weaker copy of it.
# TWO places therefore stay COLD on purpose, and say so at their own site: page_verb's (G) determinism
# pair (a pair of runs restoring ONE cache file cannot observe a re-crawl+re-rank ordering defect), and
# section (I)'s differential against a SECOND binary, which must never read a cache this one wrote.
# Cold rules out the cache, not motion in the input: each run of a cold pair re-reads everything it answers
# from, so all of it must hold still between the two. --whereis also answers from the enclosing repository's
# refs, which on $ROOT every session on the machine writes, so its (G) pair runs on the in-gate fixture built
# below — and (I) runs it, and --stray-content, there too.
# cacheFor() keys on the corpus and primes on first use, so the in-gate fixture built below — and any
# PAGE_CORPUS override — gets its OWN file instead of silently reading $ROOT's.
cacheFor(){   # $1 = corpus dir → that corpus's cache path, primed once on first use
    local corpus="$1" c
    c="$TMP/corpus$( printf '%s' "$corpus" | cksum | tr -dc '0-9' ).cache"
    [ -s "$c" ] || "$BIN" "$corpus" --cache="$c" >/dev/null 2>&1
    printf '%s' "$c"
}
ROOTCACHE="$( cacheFor "$ROOT" )"   # the main corpus, primed up front — section (K) invokes $BIN directly
# The git-sweep verbs (--whereis, --stray-content) read every local branch of the enclosing repository and refuse past 512:
# the arms below that ask them on $ROOT ((H) whereis, (J) whereis, (K)'s honoring set, (L)) ask SWEEPROOT instead — $ROOT
# itself under the cap (CI), else a stand-in with CI's ref shape over the same commit (test/lib/sweeproot.sh says why).
. "$ROOT/test/lib/sweeproot.sh"
SWEEPROOT="$( sweepRoot "$ROOT" "$TMP/sweep" )"

# ── the in-gate paging fixture ────────────────────────────────────────────────────────────────────────
# THREE of these arms run here instead of on $ROOT. Two — --mentions and --stray-content — need a
# corpus-SHAPE this repo does not supply on a fresh clone, which is every clone but the author's and
# therefore every CI leg:
#
#   --mentions=main       needs >= 6 doc rows for page_verb's (C) seam check (page[0:3]+[3:6] == [0:6])
#                         and >= 4 for has_more="1" on --limit=3. The published repo has exactly 3 docs
#                         naming `main`, so (B) and (C) red — on a gate about paging, over a fact about
#                         how many READMEs mention a symbol.
#   --stray-content       lists refs holding divergent work. A fresh clone has one branch and nothing
#                         stray, so it emits ZERO rows and five arms red. Worse, CI checks out SHALLOW
#                         by default, and this verb's own header says a shallow clone makes EVERY ref
#                         unanalysable ("v=unknown ... the fix is to deepen the clone") — so even a repo
#                         with real stray branches could not assert here.
#
# The third, --whereis, has rows to spare on $ROOT. What it lacks there is an input that holds still:
#
#   --whereis             scans every refs/heads of the repository ENCLOSING the crawl root. On $ROOT that
#                         is the checkout's .git, which every worktree and every session on the machine
#                         writes, and which pargates' tree tripwire cannot see (a ref write is not a `git
#                         status` line). (G)'s cold pair compares whole documents, so one branch created
#                         between its two runs moved refs_scanned="302" -> "303", blobs=, hits=/total= and
#                         <more hits=>, and a full pargates run (2026-09-12) reported "paged page NOT
#                         deterministic" about a verb that answered correctly both times. Stripping those
#                         attributes would have kept (G) green by comparing less; here the refs are the
#                         gate's own, so (G) still compares every byte.
#
# So all three are re-anchored onto one throwaway fixture built from scratch here: 8 markdown docs naming
# one symbol, and 8 branches each authoring lines HEAD does not have. It carries its own full history, so
# it asserts identically on a fresh clone, a shallow CI checkout, and the author's machine, and nothing but
# this gate writes a ref in it. Every other arm still runs against $ROOT. All three verbs also still meet
# the live corpus in section (K)'s honoring-set loop, and --whereis in (H), (L) and the §A10.1 legend arm
# too — each of those reads the ref namespace once per assertion, so ref motion cannot split a comparison.
PAGEFIX="$TMP/pagefix"
mkPagingFixture(){
    mkdir -p "$PAGEFIX/src" "$PAGEFIX/docs" || return 1
    printf 'int renderWidget( int n ){ return n; }\nint layoutWidget( int n ){ return renderWidget( n ) + 1; }\n' > "$PAGEFIX/src/widget.cpp"
    local i
    for i in 1 2 3 4 5 6 7 8; do
        printf '# Note %d\n\nThe `renderWidget` entry point is described here (note %d).\n' "$i" "$i" > "$PAGEFIX/docs/note$i.md"
    done
    (
        cd "$PAGEFIX" || exit 1
        git init -q . || exit 1
        git config user.email paging@example.invalid
        git config user.name  paging-fixture
        git config commit.gpgsign false
        git config core.hooksPath /dev/null   # no host hook runs in (or adds a ref to) a repo whose refs arms count
        git add -A && git commit -qm "fixture base" || exit 1
        local home; home="$( git rev-parse --abbrev-ref HEAD )"   # init.defaultBranch varies by host
        local b
        for b in 1 2 3 4 5 6 7 8; do
            git checkout -q -b "stray$b" || exit 1
            # Each branch also carries its OWN renderWidget definition line (`n + b`, distinct text per branch): the
            # definitions page lists a line several refs share ONCE (crossref.h foldSharedBranchDefs, lane
            # whereis-defs-fix), so the 8 inherited copies of widget.cpp's line are one row with refs="8" — too few rows
            # to page with --limit=3. Eight distinct branch definitions keep the default page at 10 def rows.
            printf 'int strayFn%d(){ return %d; }\nstatic int renderWidget( int n ){ return n + %d; }\n' "$b" "$b" "$b" > "src/stray$b.cpp"
            git add -A && git commit -qm "stray work $b" || exit 1
            git checkout -q "$home" || exit 1
        done
        # advance the home line so the 8 branches are genuinely divergent, not fast-forwardable
        printf 'int liveFn(){ return 0; }\n' > src/live.cpp
        git add -A && git commit -qm "live work" || exit 1
    ) >/dev/null 2>&1
}
mkPagingFixture || { echo "pagingsweepcheck: could not build the paging fixture (git unusable?)"; exit 2; }

# ── (A)-(G): the paging contract, one verb at a time ─────────────────────────────────────────────────
# $1 = label, $2 = row-element ERE (an item = one emitted result row), $3.. = verb args.
# SHOWNATTR (env, default "shown") names the attribute carrying rule 1's row count: a report with SEVERAL
# independent listings spells it noun-prefixed (--communities' shown_modules=), and the bare pair is then
# NOT emitted — see pageview.h, THE TRUNCATION VOCABULARY, rules 1+6.
page_verb(){
    local label="$1" rowpat="$2"; shift 2
    local shownattr="${SHOWNATTR:-shown}"
    local plain p0 p3 p6 pend n0 n3

    # (E) un-paginated run leaks no paging attribute (byte-neutral posture; see the header's exception) —
    #     UNLESS its default cap cut rows: M2 (arm (L) below) then REQUIRES the paging half on the cut root,
    #     so this arm reads the root's capped bit first and asserts the matching posture.
    plain="$( run "$@" )"
    local plainroot; plainroot="$( printf '%s' "$plain" | perl -0pe 's#<!--.*?-->##gs' | grep -oE '<[a-zA-Z][a-zA-Z_-]*( [^>]*)?>' | head -1 )"
    local cappedattr="capped"; [ "$shownattr" != "shown" ] && cappedattr="${shownattr#shown_}_capped"
    if printf '%s' "$plainroot" | grep -qE " ${cappedattr}=\"1\""; then
        printf '%s' "$plainroot" | grep -qE 'has_more="|next_offset="' \
            && ok "$label: un-paginated run is CUT (capped=1) and carries the paging half (M2)" \
            || no "$label: un-paginated run is CUT (capped=1) but carries no paging half — an agent cannot page from it (M2)"
    elif printf '%s' "$plain" | head -c 4000 | grep -qE 'has_more="|next_offset="|(^|[[:space:]])offset="'; then
        no "$label: un-paginated run leaked paging attrs (must stay pre-P8 byte-shape)"
    else
        ok "$label: un-paginated run carries no paging attrs"
    fi

    # (A) --limit=3 emits EXACTLY 3 rows. This is the bug: before the fix it emitted the full capped list.
    p0="$( run "$@" --limit=3 --offset=0 )"
    n0="$( printf '%s' "$p0" | grep -oE "$rowpat" | wc -l | tr -d ' ' )"
    if [ "$n0" = 3 ]; then ok "$label: --limit=3 emits exactly 3 rows"; else no "$label: --limit=3 emitted $n0 rows (expected 3) — accepted-and-ignored?"; fi

    # (B) the six-attribute vocabulary, spelled as --lint spells it, plus capped=.
    if printf '%s' "$p0" | grep -q 'has_more="1"'; then ok "$label: has_more=\"1\" on a partial page"; else no "$label: missing has_more=\"1\""; fi
    if printf '%s' "$p0" | grep -q 'next_offset="3"'; then ok "$label: next_offset=\"3\" advances the loop"; else no "$label: missing next_offset=\"3\""; fi
    if printf '%s' "$p0" | grep -q 'offset="0" limit="3"'; then ok "$label: offset=/limit= echoed"; else no "$label: missing offset=\"0\" limit=\"3\""; fi
    if printf '%s' "$p0" | grep -q "$shownattr=\"3\""; then ok "$label: $shownattr=\"3\" == rows emitted"; else no "$label: missing $shownattr=\"3\""; fi
    if printf '%s' "$p0" | grep -qE 'total="[0-9]+"'; then ok "$label: total= present"; else no "$label: missing total="; fi

    # (C) --offset ADVANCES: page[0:3] + page[3:6] == page[0:6], no row dropped or duplicated at the seam.
    p3="$( run "$@" --limit=3 --offset=3 )"
    n3="$( printf '%s' "$p3" | grep -oE "$rowpat" | wc -l | tr -d ' ' )"
    p6="$( run "$@" --limit=6 --offset=0 )"
    # rowpat is a prefix, so compare the FULL row text instead — extract whole elements for a real diff.
    # 0.6.5 (depth-labelled --impact): an <s> row's d= is RUN-LENGTH per emitted page — printed on a page's first row
    # and where the depth changes — so row 3 carries d= as the first row of page[3:6] and not inside page[0:6]. The
    # seam compares row IDENTITY, so d= is stripped from <s> rows on both sides; test/impactdepthcheck.sh (3)/(4) gate
    # the depths and the first-row rule themselves.
    { printf '%s' "$p0" | grep -oE "${rowpat}[^>]*>"; printf '%s' "$p3" | grep -oE "${rowpat}[^>]*>"; } | sed -E '/^<s /s/ d="[0-9]+"//' > "$TMP/seam"
    printf '%s' "$p6" | grep -oE "${rowpat}[^>]*>" | sed -E '/^<s /s/ d="[0-9]+"//' > "$TMP/full6"
    if [ "$n3" = 3 ] && diff -q "$TMP/seam" "$TMP/full6" >/dev/null; then
        ok "$label: --offset advances — page[0:3]+[3:6] == page[0:6], no dup/drop"
    else
        no "$label: --offset did NOT advance (page2 rows=$n3, seam mismatch) — the non-terminating-loop bug"
        diff "$TMP/seam" "$TMP/full6" | head -4
    fi

    # (D) TERMINATION: offset past the end → 0 rows, has_more="0", exit 0. This is what ends a paging loop.
    pend="$( run "$@" --limit=5 --offset=999999 )"; local ec=$?
    local nend; nend="$( printf '%s' "$pend" | grep -oE "$rowpat" | wc -l | tr -d ' ' )"
    if [ "$ec" = 0 ] && [ "$nend" = 0 ] && printf '%s' "$pend" | grep -q 'has_more="0"'; then
        ok "$label: offset past the end → 0 rows, has_more=\"0\", exit 0 (loop terminates)"
    else
        no "$label: offset-past-end mishandled (exit=$ec rows=$nend) — a paging loop would not terminate"
    fi

    # (G) a paged page is deterministic and well-formed. This pair stays on cold() — see the priming site.
    # The claim is that a full re-crawl + re-rank lands on the SAME window twice (the astQuery tie-order
    # defect the --match arms below are deliberately shaped to flap on); two runs restoring one already-
    # primed cache would agree by construction and could not observe it.
    local d1 d2; d1="$( cold "$@" --limit=3 --offset=3 )"; d2="$( cold "$@" --limit=3 --offset=3 )"
    if [ "$d1" = "$d2" ]; then ok "$label: paged page deterministic"; else no "$label: paged page NOT deterministic"; fi
    if command -v xmllint >/dev/null 2>&1; then
        if printf '%s' "$p3" | xmllint --noout - 2>/dev/null; then ok "$label: xml well-formed under paging"; else no "$label: xml MALFORMED under paging"; fi
    fi
}

echo "--- (A)-(G) paging contract ---"
page_verb "cochange"    '<pair '      --cochange
page_verb "owners"      '<f p='       --owners --detail=1
page_verb "clones"      '<group '     --clones
page_verb "doc-drift"   '<doc p='     --doc-drift
SHOWNATTR=shown_modules \
page_verb "communities" '<community ' --communities
page_verb "grep"        '<hit '       --grep=NodeId
page_verb "hotspots"    '<f p='       --hotspots

# ── G1/G3: the six verbs the cross-lane pass found still on the OLD vocabulary (or on none at all) ────
# --deps' row element is <f p=…>, a spelling it shares with <godfiles>/<cycles> preamble rows — the ERE
# pins the paged row by its own `includes=` attribute so the un-paginated preamble can never be counted.
#
# --match's query is (call_expression), a NESTING kind, deliberately: such a kind produces several
# captures at one (file, startByte) — `f(x).count()` yields both the outer and inner call_expression —
# and astQuery's tie order used to be non-total (no endByte tie-break), so two runs differed in the <m>
# BODY text and page[0:3]+page[3:6] could disagree with page[0:6] when a tie straddled the seam. That
# ordering defect is FIXED (astQuery now sorts file, startByte, endByte, tag — see ingest.cpp), and
# det-gate.sh pins it; these arms use the nesting kind ON PURPOSE so a regression makes (G) flap here.
# Section (I)'s differential arm is the one exception — see the note there.
page_verb "callers"     '<s t='                     --callers=escapeXml
page_verb "callees"     '<s t='                     --callees=runUses
page_verb "tree"        '<file p='                  --tree
page_verb "deps"        '<f p="[^"]*" includes='    --deps
page_verb "match"       '<m p='                     '--match=(call_expression) @c'
page_verb "impact"      '<s t='                     --impact=escapeXml
page_verb "uses"        '<u role='                  --uses=escapeXml

# ── §P15/§P16: seven more verbs, each with a real deterministic row model ───────────────────────────────
# --seams' row is the seam-PAIR listing (<seam from= to= ...>), not its nested <edge> children (a second,
# independent, still-capped-at-5 listing per row — rowpat pins the SPACE after "<seam" so it cannot match
# the plural root tag "<seams ...>").
page_verb "seams"           '<seam '        --seams
# --external-surface / --graph-query are flat listings with row counts comfortably above 6 in this repo
# (the corpus page_verb's seam-continuity check (C) needs), so they stay anchored to $ROOT.
page_verb "external-surface" '<x n='         --external-surface
page_verb "graph-query"      '<s t='         --graph-query='name("main")'
# --mentions / --stray-content run against the in-gate fixture instead — see mkPagingFixture() above for
# why this checkout cannot supply their rows on a fresh clone or a shallow CI checkout. The CONTRACT
# asserted is identical; only the corpus that supplies the rows changes.
PAGE_CORPUS="$PAGEFIX" page_verb "mentions"      '<doc p='    --mentions=renderWidget
PAGE_CORPUS="$PAGEFIX" page_verb "stray-content" '<ref name=' --stray-content
# --whereis runs there too, for a different reason: not rows ($ROOT has hits to spare) but its REF input, which on
# $ROOT every session on the machine writes — see mkPagingFixture(). renderWidget's 98 hits sit on HEAD and on the
# 8 strays, each stray defining its own renderWidget line (so the definitions page does not fold them into one row);
# the default page is the definitions page, which is NOT cut on this fixture, so (E) reads the uncut posture here and
# the CUT posture of --whereis stays pinned by crossrefcheck (L15 and §B8.2). (C) and (G) page through the listed rows.
#
# The isolation is asserted, not assumed. GUARD: (G)'s exact page must scan the fixture's 8 stray branches and
# nothing else (refs_scanned= does not count HEAD); pointed back at a shared checkout it reads that clone's branch
# count instead ("302" where this was found, "0" on a fresh clone) and reds. CONTROL: a branch created IN the
# fixture must reach that same page (refs_scanned="9"), and deleting it must restore the page byte for byte — so
# ref motion does reach the pair, and only this gate can cause it. The control branches at stray1, not at HEAD: a
# ref whose tip IS HEAD's commit is not scanned at all, so a control there would move nothing (shape 5).
wherePageG(){ PAGE_CORPUS="$PAGEFIX" cold --whereis=renderWidget --limit=3 --offset=3; }
WH0="$( wherePageG )"
if ! printf '%s' "$WH0" | grep -q '<whereis sym="renderWidget" on-head="1" refs_scanned="8" '; then
    no "whereis fixture refs: (G)'s page does not scan exactly the paging fixture's 8 stray branches — its pair would compare two reads of a ref namespace this gate does not own (got: $( printf '%s' "$WH0" | grep -oE '<whereis [^>]*>' | head -c 160 ))"
else
    git -C "$PAGEFIX" branch -q wherecontrol stray1 >/dev/null 2>&1
    WH1="$( wherePageG )"
    git -C "$PAGEFIX" branch -q -D wherecontrol >/dev/null 2>&1
    WH2="$( wherePageG )"
    if ! printf '%s' "$WH1" | grep -q ' refs_scanned="9" '; then
        no "whereis fixture refs (control): a branch created in the paging fixture did not reach (G)'s page (no refs_scanned=\"9\") — ref motion cannot reach the pair there, so the isolation proves nothing"
    elif [ "$WH2" != "$WH0" ]; then
        no "whereis fixture refs (control): deleting the control branch did not restore (G)'s page byte for byte"
    else
        ok "whereis fixture refs: (G)'s page scans only the fixture's 8 branches; a branch created there reaches it (refs_scanned=9) and deleting it restores every byte"
    fi
fi
PAGE_CORPUS="$PAGEFIX" page_verb "whereis"       '<hit '      --whereis=renderWidget

# --zoom is a NESTED hierarchy — every level emits a <module level="L" ...> element, so a bare '<module '
# pattern would count every descendant too, not just the top-level row list --limit/--offset actually
# windows. Every TOP-level module carries the SAME level number (the recursion always starts at topL and
# only ever recurses to STRICTLY LOWER levels), so pinning that one level value isolates exactly the paged
# row list. Read it from a preliminary plain run rather than hardcoding it — the hierarchy depth is a
# property of the corpus (Louvain contraction), not a constant.
ZOOM_TOPLEVEL="$( run --zoom | grep -oE '<zoom levels="[0-9]+"' | grep -oE '[0-9]+' )"
ZOOM_TOPLEVEL=$(( ZOOM_TOPLEVEL - 1 ))
page_verb "zoom" "<module level=\"${ZOOM_TOPLEVEL}\" id=" --zoom

# --dead-code's candidate count in THIS repo is small (single digits) — below the 6 rows page_verb's (C)
# continuity check assumes (page[0:3]+page[3:6] vs page[0:6]). Its own dedicated, count-adaptive check:
echo "--- dead-code (small-N paging; see comment above) ---"
DC_PLAIN="$( run --dead-code )"
DC_TOTAL="$( printf '%s' "$DC_PLAIN" | grep -oE 'dead-code count="[0-9]+"' | grep -oE '[0-9]+' | head -1 )"
if printf '%s' "$DC_PLAIN" | grep -qE 'has_more="|next_offset="|(^|[[:space:]])offset="'; then
    no "dead-code: un-paginated run leaked paging attrs"
else
    ok "dead-code: un-paginated run carries no paging attrs"
fi
DC_P0="$( run --dead-code --limit=2 --offset=0 )"
DC_N0="$( printf '%s' "$DC_P0" | grep -oE '<d n=' | wc -l | tr -d ' ' )"
if [ "$DC_N0" = 2 ]; then ok "dead-code: --limit=2 emits exactly 2 rows"; else no "dead-code: --limit=2 emitted $DC_N0 rows (expected 2)"; fi
if printf '%s' "$DC_P0" | grep -q "total=\"$DC_TOTAL\""; then ok "dead-code: total=\"$DC_TOTAL\" present"; else no "dead-code: missing total=\"$DC_TOTAL\""; fi
DC_END="$( run --dead-code --limit=2 --offset=999999 )"; DC_EC=$?
DC_NEND="$( printf '%s' "$DC_END" | grep -oE '<d n=' | wc -l | tr -d ' ' )"
if [ "$DC_EC" = 0 ] && [ "$DC_NEND" = 0 ] && printf '%s' "$DC_END" | grep -q 'has_more="0"'; then
    ok "dead-code: offset past the end -> 0 rows, has_more=\"0\", exit 0"
else
    no "dead-code: offset-past-end mishandled (exit=$DC_EC rows=$DC_NEND)"
fi
# page[0:2] + page[2:4] must equal the concatenation of every candidate (bounded continuity, whatever N is).
DC_P2="$( run --dead-code --limit=2 --offset=2 )"
{ printf '%s' "$DC_P0" | grep -oE '<d n=[^/]*/>'; printf '%s' "$DC_P2" | grep -oE '<d n=[^/]*/>'; } > "$TMP/dc_seam"
printf '%s' "$DC_PLAIN" | grep -oE '<d n=[^/]*/>' > "$TMP/dc_full"
diff -q "$TMP/dc_seam" "$TMP/dc_full" >/dev/null \
    && ok "dead-code: --offset advances — page[0:2]+[2:4] == the un-paginated full listing" \
    || no "dead-code: --offset did NOT advance (seam mismatch)"

# ── (H): silent caps now disclose shown= beside their own total, with no --limit at all ───────────────
echo "--- (H) cap disclosure on the un-paginated run ---"
disclose(){   # $1=label $2=root-element $3=row-pattern $4..=verb args
    local label="$1" el="$2" rowpat="$3"; shift 3
    local out root rows shown
    out="$( run "$@" )"
    root="$( printf '%s' "$out" | grep -oE "<${el}[^>]*>" | head -1 )"
    rows="$( printf '%s' "$out" | grep -oE "$rowpat" | wc -l | tr -d ' ' )"
    shown="$( printf '%s' "$root" | sed -nE 's/.* shown="([0-9]+)".*/\1/p' )"
    if [ -z "$shown" ]; then
        no "$label: root has no shown= — total-vs-emitted does not reconcile ($root)"
    elif [ "$shown" != "$rows" ]; then
        no "$label: shown=\"$shown\" but $rows rows follow"
    else
        ok "$label: shown=\"$shown\" == the $rows rows that follow"
    fi
    if printf '%s' "$root" | grep -qE 'capped="[01]"'; then ok "$label: capped=\"0|1\" present"; else no "$label: no capped= flag"; fi
}
disclose "hotspots" "hotspots" '<f p='   --hotspots
disclose "cochange" "cochange" '<pair '  --cochange
PAGE_CORPUS="$SWEEPROOT" disclose "whereis"  "whereis"  '<hit '   --whereis=rankGraph
# G1 (2026-08-15): on the UNPAGINATED default view a byte-identical match at another site in the same
# file folds into its <hit>'s n= plus an <at l=… in=…/> child instead of its own <hit> row (search.h's
# grepGroupByFile) — shown= counts underlying HITS (sites), not printed <hit> elements, so the row pattern
# widens to count both; disclose()'s own math (rows == shown=) is otherwise untouched.
disclose "grep"     "grep"     '<hit |<at ' --grep=NodeId
# (d) --clones: the root said groups="36" type3="108" and printed 76 <group> rows. shown= must be 76.
disclose "clones"   "clones"   '<group ' --clones
# --deps capped at --pack-top-n (default 40) of 179 including files and said nothing (G1, this round).
disclose "deps"     "deps"     '<f p="[^"]*" includes=' --deps
disclose "match"    "match"    '<m p='  '--match=(call_expression) @c'
disclose "impact"   "impact"   '<s t='  --impact=escapeXml
# §P15/§P16: --seams/--external-surface/--graph-query already spelled bare shown=/capped= before joining the
# honoring set (pageDisclosure's discloseCap=true reproduces the identical bytes) — --zoom/--dead-code/
# --mentions/--stray-content never capped by default (discloseCap=false), so they carry no shown= here at
# all and are correctly absent from this section, same as --callers/--callees/--tree/--uses/--owners above.
disclose "seams"             "seams"             '<seam '   --seams
disclose "external-surface"  "external-surface"  '<x n='    --external-surface
disclose "graph-query"       "query"             '<s t='    --graph-query='name("main")'

# ── (J) the §P10.3 40-row --impact cap is RAISABLE now, which is the point of honoring --limit ────────
# Before this round --impact ignored --limit entirely: `--limit=200` still printed 40 of a 100+ blast
# radius, so "is it safe to change X?" had a hard ceiling no flag could lift.
echo "--- (J) --impact's historic 40-row cap is raisable with --limit ---"
# IMPACT-POINTER-TAIL (impactptrswitch.h): page 1 prints rows 11-40 as <t p= sym="name:L,…"/> pointer rows; each name:L is a row
IMP_DEFAULT="$( run --impact=escapeXml | python3 -c 'import re,sys
t = sys.stdin.read()
print(len(re.findall(r"<s t=", t)) + sum(len(re.findall(r":[0-9]+(?:,|$)", s)) for s in re.findall(r"<t p=\"[^\"]*\" sym=\"([^\"]*)\"/>", t)))' )"
IMP_RAISED="$(  run --impact=escapeXml --limit=200 | grep -oE '<s t=' | wc -l | tr -d ' ' )"
[ "$IMP_DEFAULT" = 40 ] && ok "--impact: no-flag default still caps at 40 rows" \
                        || no "--impact: default cap changed ($IMP_DEFAULT rows, expected 40)"
{ [ -n "$IMP_RAISED" ] && [ "$IMP_RAISED" -gt 40 ] 2>/dev/null; } \
    && ok "--impact --limit=200: emits $IMP_RAISED rows (> the historic 40 cap)" \
    || no "--impact --limit=200: emitted $IMP_RAISED rows — the 40-row cap is still not raisable"
# The "whole set" claim needs a limit ABOVE the total, so it must READ the total rather than assume one.
# This gate's corpus is the live tree and escapeXml's radius grows with it: a hard-coded 200 sat above
# reaches=199 when the arm was written and below reaches=203 once src/legenddict.h landed, so a corpus that
# gained one header failed a gate that named no defect. The claim is unchanged — a limit above the total
# shows every row — and it is now stated over the total the binary itself reports.
IMP_TOTAL="$( run --impact=escapeXml | grep -oE 'reaches="[0-9]+"' | head -1 | tr -dc 0-9 )"
{ [ -n "$IMP_TOTAL" ] && [ "$IMP_TOTAL" -gt 50 ] 2>/dev/null; } \
    || no "(J) --impact=escapeXml reports reaches=${IMP_TOTAL:-none} — this arm needs a radius past the 40-row default to prove anything"
IMP_FULL="$( run --impact=escapeXml --limit=$(( IMP_TOTAL + 10 )) | grep -oE '<s t=' | wc -l | tr -d ' ' )"
{ [ -n "$IMP_TOTAL" ] && [ "$IMP_FULL" = "$IMP_TOTAL" ]; } \
    && ok "--impact --limit=$(( IMP_TOTAL + 10 )): shows the WHOLE reaches=$IMP_TOTAL radius (limit above the total)" \
    || no "--impact --limit=$(( IMP_TOTAL + 10 )): $IMP_FULL rows vs reaches=$IMP_TOTAL — the window is not the full set"
# …and a limit BELOW the total must still cut, or the arm above would also pass on a verb that ignored --limit
# and simply printed everything.
IMP_CUT="$( run --impact=escapeXml --limit=$(( IMP_TOTAL - 10 )) | grep -oE '<s t=' | wc -l | tr -d ' ' )"
[ "$IMP_CUT" = "$(( IMP_TOTAL - 10 ))" ] \
    && ok "--impact --limit=$(( IMP_TOTAL - 10 )): cuts to $IMP_CUT rows — the window is the limit, not the whole set" \
    || no "--impact --limit=$(( IMP_TOTAL - 10 )): emitted $IMP_CUT rows — --limit is not shaping the window"

# ── (K) G2: --limit/--offset REFUSED on a verb that does not honor them (the honesty hole) ────────────
# Paging ~15 more report verbs was not the answer; the answer is that accept-and-ignore must stop. The
# default map's remedy is a DIFFERENT flag (--top-k), so the message must name it rather than the list.
echo "--- (K) --limit/--offset refused where they are not honored ---"
refuses(){   # $1=label $2=expected stderr substring $3..=argv after ROOT
    local label="$1" want="$2"; shift 2
    "$BIN" "$ROOT" "$@" --cache="$ROOTCACHE" >"$TMP/k.out" 2>"$TMP/k.err" </dev/null; local rc=$?
    if [ "$rc" = 0 ]; then
        no "$label: exited 0 — --limit was accepted and silently ignored"
    elif grep -qF -- "$want" "$TMP/k.err"; then
        ok "$label: refused (exit $rc), message names \"$want\""
    else
        no "$label: refused (exit $rc) with the WRONG message: $( head -1 "$TMP/k.err" )"
    fi
}
refuses "default map --limit=3"  "--top-k"   --limit=3
refuses "default map --offset=3" "--top-k"   --offset=3
refuses "--report --limit=3"     "--callers" --report --limit=3
# (--for left this row 2026-09-12: --limit/--offset now select its FILE PAGE — forpage.h, test/forwidencheck.sh —
#  so it is an honoring verb, listed in the table of arm (L) below and in --help's HONORED-by paragraph.)
refuses "--metrics --limit=3"    "--callers" --metrics --limit=3
refuses "--expand --limit=3"     "--callers" --expand=rankGraph --limit=3
# §P15/§P16: --zoom joined the honoring set but --zoom --mermaid did NOT — it is a fixed-shape diagram, same
# reasoning as plain --mermaid, so the combination must still refuse (not silently ignore --limit either).
refuses "--zoom --mermaid --limit=3" "--callers" --zoom --mermaid --limit=3
# --stray-content's own sub-verbs (--plan, --abi) route to emitters that do not window anything either.
refuses "--stray-content --plan --limit=3" "--callers" --stray-content --plan --limit=3
refuses "--stray-content --abi --limit=3"  "--callers" --stray-content --abi --limit=3

# and the honoring set really honors: every verb the message names must exit 0 under --limit=3.
for v in --lint --hotspots --callers=escapeXml --callees=runUses --tree --deps --cochange --owners \
         --clones --doc-drift --communities --whereis=rankGraph --grep=NodeId --impact=escapeXml --uses=escapeXml \
         --flags --situ=src/situ.h \
         --seams --zoom --external-surface --dead-code --mentions=main --stray-content; do
    vroot="$ROOT"; case "$v" in --whereis=*|--stray-content) vroot="$SWEEPROOT" ;; esac
    if "$BIN" "$vroot" $v --limit=3 --cache="$( cacheFor "$vroot" )" >/dev/null 2>"$TMP/k2.err"; then
        ok "honoring set: $v --limit=3 exits 0"
    else
        no "honoring set: $v --limit=3 was REFUSED — the guard's list disagrees with the code ($( head -1 "$TMP/k2.err" ))"
    fi
done
if "$BIN" "$ROOT" --match='(call_expression) @c' --limit=3 --cache="$ROOTCACHE" >/dev/null 2>"$TMP/k3.err"; then
    ok "honoring set: --match --limit=3 exits 0"
else
    no "honoring set: --match --limit=3 was REFUSED ($( head -1 "$TMP/k3.err" ))"
fi
# --graph-query's expr carries quotes/parens, so it rides the same standalone-quoted shape as --match above.
if "$BIN" "$ROOT" --graph-query='name("main")' --limit=3 --cache="$ROOTCACHE" >/dev/null 2>"$TMP/k3b.err"; then
    ok "honoring set: --graph-query --limit=3 exits 0"
else
    no "honoring set: --graph-query --limit=3 was REFUSED ($( head -1 "$TMP/k3b.err" ))"
fi
# --detail=1 --owners --limit=N is a LEGAL composition (--detail restores the full listing, --limit windows it).
"$BIN" "$ROOT" --owners --detail=1 --limit=3 --cache="$ROOTCACHE" >/dev/null 2>"$TMP/k4.err" \
    && ok "--owners --detail=1 --limit=3 stays legal" \
    || no "--owners --detail=1 --limit=3 was refused ($( head -1 "$TMP/k4.err" ))"
# INVERTED this arm. --batch used to be exempt from the guard on the reasoning that
# it "answers its own sub-queries", but the exemption did not do what that implies: the outer --limit reached
# NO sub-query, so `--batch=F --limit=3` exited 0 with the payload unchanged — accept-and-ignore, the exact
# class this whole gate exists to keep extinct, sitting inside the gate's own exception list. A batch
# sub-query that wants a page spells it on its own line in the batch FILE. --mcp keeps its exemption (there
# the per-request arguments are a real channel); --batch now refuses like every other non-honoring verb.
printf 'callers:escapeXml\n' > "$TMP/batch.txt"
if "$BIN" "$ROOT" --batch="$TMP/batch.txt" --limit=3 --cache="$ROOTCACHE" >/dev/null 2>"$TMP/k5.err"; then
    no "--batch --limit=3 was ACCEPTED and ignored (exit 0, payload unchanged) — §A5a"
else
    grep -q 'honored only by' "$TMP/k5.err" \
        && ok "--batch --limit=3 refuses with the standard honoring-set text (§A5a)" \
        || no "--batch --limit=3 failed for the wrong reason ($( head -1 "$TMP/k5.err" ))"
fi
# the control: plain --batch, no paging flags, is untouched.
"$BIN" "$ROOT" --batch="$TMP/batch.txt" --cache="$ROOTCACHE" >/dev/null 2>"$TMP/k5b.err" \
    && ok "--batch without --limit still exits 0 (the refusal is scoped to the ignored flags)" \
    || no "--batch without --limit broke ($( head -1 "$TMP/k5b.err" ))"

# ── (I): un-paginated output identical to the PRE-CHANGE binary except the root disclosure attrs ──────
echo "--- (I) un-paginated byte-identity vs the pre-change binary (except root disclosure attrs) ---"
if [ -n "$PREBIN" ] && [ -x "$PREBIN" ]; then
    # EVERY invocation in this section stays --no-cache — see the priming site. Both sides here are a
    # DIFFERENT binary from each other, and a cache is an artifact of the binary that wrote it: letting
    # $PREBIN read (or rewrite) $BIN's cache would make the differential a statement about two cache
    # formats rather than about two outputs. Cold on both sides is the only honest comparison.
    # Two normalizations, and only two: drop the newly-added root attrs, and drop the <!-- --> header
    # comments (which grew one sentence each, documenting exactly those attrs — the tool self-documents, so
    # a new attribute necessarily edits its own header). Everything that remains is the DATA, and it must be
    # byte-equal to the pre-change binary's.
    # The bare ` shown= capped=` pair is stripped from BOTH sides, which is exactly what makes the two
    # DIRECTIONS of the table above one rule: --deps GAINED the pair, --communities LOST it (N4 — it
    # duplicated shown_modules=/modules_capped= for the same listing), and the surviving noun-prefixed
    # attributes are NOT stripped, so a regression that dropped those would still be caught here.
    # The third normalization is deliberately NARROW — `<deps files="N"` only, never a bare files="N" — so
    # <health files="785"> (a different total, in the same document) still has to match byte-for-byte.
    # A fourth and fifth normalization (§P9.2/§P9.4, unrelated to paging — see the --deps table row above):
    # the WHOLE <health .../> tag is collapsed (its ccd=/acd=/nccd=/shape= values changed and it gained
    # dep_files=) and every `instab="…"` VALUE is blanked (project-only Ce now, was raw #include count) —
    # deliberately narrow to those two spots so a regression ELSEWHERE in --deps' output is still caught.
    strip(){ sed -E -e 's/ shown="[0-9]+" capped="[01]"//g' -e 's/<deps files="[0-9]+"/<deps/' -e 's/<!--[^>]*-->//g' \
                     -e 's/<health[^>]*\/>/<health\/>/' -e 's/instab="[0-9.]+"/instab="X"/g'; }
    for v in "--clones" "--communities" "--doc-drift" "--grep=NodeId" "--hotspots" "--cochange" "--owners" \
             "--callers=escapeXml" "--callees=runUses" "--tree" "--deps" "--impact=escapeXml" "--uses=escapeXml"; do
        "$BIN"    "$ROOT" $v --no-cache 2>/dev/null | strip > "$TMP/new"
        "$PREBIN" "$ROOT" $v --no-cache 2>/dev/null | strip > "$TMP/old"
        if diff -q "$TMP/old" "$TMP/new" >/dev/null; then
            ok "$v: un-paginated data byte-identical modulo root disclosure attrs"
        else
            no "$v: un-paginated output CHANGED beyond the root disclosure attrs"
            diff "$TMP/old" "$TMP/new" | head -4 | cut -c1-200
        fi
    done
    # --whereis separately, on the paging fixture: it reads the enclosing repository's REFS, and on $ROOT every
    # session on the machine writes those, so a branch created between the two sides would red this differential
    # about ref motion rather than about either binary — (G)'s defect, see mkPagingFixture(). --stray-content,
    # below, moves for the same reason.
    "$BIN"    "$PAGEFIX" --whereis=renderWidget --no-cache 2>/dev/null | strip > "$TMP/new"
    "$PREBIN" "$PAGEFIX" --whereis=renderWidget --no-cache 2>/dev/null | strip > "$TMP/old"
    diff -q "$TMP/old" "$TMP/new" >/dev/null \
        && ok "--whereis (paging fixture): un-paginated data byte-identical modulo root disclosure attrs" \
        || no "--whereis (paging fixture): un-paginated output CHANGED beyond the root disclosure attrs"
    # --match separately: its query carries a space, so it cannot ride the unquoted `for v` expansion.
    # This ONE arm stays (string_literal) — a non-nesting kind — while the paging arms above use
    # (call_expression): the PRE-change binary's tie order over a nesting kind was NONDETERMINISTIC (the
    # very defect the endByte tie-break fixed), so a differential against it can only hold on a kind
    # whose capture order was already total. Do not "align" this with the arms above.
    "$BIN"    "$ROOT" --match='(string_literal) @s' --no-cache 2>/dev/null | strip > "$TMP/new"
    "$PREBIN" "$ROOT" --match='(string_literal) @s' --no-cache 2>/dev/null | strip > "$TMP/old"
    diff -q "$TMP/old" "$TMP/new" >/dev/null \
        && ok "--match: un-paginated data byte-identical modulo root disclosure attrs" \
        || no "--match: un-paginated output CHANGED beyond the root disclosure attrs"

    # §P15/§P16's seven: none of them changed their un-paginated byte shape at all (see the extended table
    # above), so no strip() normalization is needed — a bare diff must hold.
    for v in "--seams" "--zoom" "--external-surface" "--dead-code" "--mentions=main"; do
        "$BIN"    "$ROOT" $v --no-cache 2>/dev/null > "$TMP/new"
        "$PREBIN" "$ROOT" $v --no-cache 2>/dev/null > "$TMP/old"
        if diff -q "$TMP/old" "$TMP/new" >/dev/null; then
            ok "$v: un-paginated output byte-identical to the pre-change binary"
        else
            no "$v: un-paginated output CHANGED vs the pre-change binary"
            diff "$TMP/old" "$TMP/new" | head -4 | cut -c1-200
        fi
    done
    # --stray-content on the paging fixture, for --whereis's reason above: its input is the refs.
    "$BIN"    "$PAGEFIX" --stray-content --no-cache 2>/dev/null > "$TMP/new"
    "$PREBIN" "$PAGEFIX" --stray-content --no-cache 2>/dev/null > "$TMP/old"
    diff -q "$TMP/old" "$TMP/new" >/dev/null \
        && ok "--stray-content (paging fixture): un-paginated output byte-identical to the pre-change binary" \
        || no "--stray-content (paging fixture): un-paginated output CHANGED vs the pre-change binary"
    "$BIN"    "$ROOT" --graph-query='name("main")' --no-cache 2>/dev/null > "$TMP/new"
    "$PREBIN" "$ROOT" --graph-query='name("main")' --no-cache 2>/dev/null > "$TMP/old"
    diff -q "$TMP/old" "$TMP/new" >/dev/null \
        && ok "--graph-query: un-paginated output byte-identical to the pre-change binary" \
        || no "--graph-query: un-paginated output CHANGED vs the pre-change binary"
else
    echo "  SKIP  (I) — set RIPWIRE_PREBIN=/path/to/pre-change/ripwire to run the literal identity diff"
fi

# ── (J) §A10.1: the verbs with a genuine BARE-RUN default cap (hotspots=40, cochange=30, whereis=60,
# grep/match=100, impact=40, seams=20 — cli.h's own --limit=N/--offset=M list) must name the raise flag
# in their FIRST-SCREEN legend, not only once --limit is already passed (has_more=/next_offset= — and so
# the existence of --limit at all — used to appear ONLY on a --limit run, never on the bare one).
for spec in "hotspots:--hotspots" "cochange:--cochange" "whereis:--whereis=main" "grep:--grep=main" \
            "match:--match=(function_definition)" "impact:--impact=main" "seams:--seams"; do
    label="${spec%%:*}"; args="${spec#*:}"
    if [ "$label" = whereis ]; then OUT="$( PAGE_CORPUS="$SWEEPROOT" run $args )"; else OUT="$( run $args )"; fi
    printf '%s' "$OUT" | grep -q 'raise the default cap with limit=N' \
        && ok "$label: bare-run legend names the raise flag (§A10.1)" \
        || no "$label: bare-run legend still silent about --limit"
done

# ── (L) M2 (capture-audit 2026-09-04, lens 2 / lens 8 #5): the paging QUINTET whenever a window CUT rows,
#     never only under an explicit --limit. Measured on the audited binary: `--impact=X` (default window)
#     printed `shown="40" capped="1"` and nothing else; only `--impact=X --limit=10` carried
#     total=/has_more=/next_offset=/offset=/limit=. An agent handed a default-window answer therefore could
#     not page from it without first guessing the verb's private total name and re-issuing the call with a
#     --limit it had to invent. The impact/grep/hotspots legends meanwhile described a `limit="0"` root
#     attribute that the bare run never emitted — a legend clause for a never-emitted attribute.
#
#     THE RULE (pageview.h, THE TRUNCATION VOCABULARY rule 3, amended): capped="1" ⇒ the paging half
#     (total= has_more= next_offset= offset= limit=) is on the SAME element, regardless of how the window
#     was set; limit="0" is then the documented sentinel for "no explicit --limit". Roots that window a
#     noun-prefixed PRIMARY listing (<noun>_capped="1", rule 1's exception) carry the same paging half.
#     And a legend may only describe limit="0" on a document that actually emits it.
#
#     FAMILY, NOT INSTANCE: the verb universe is read from the shipped --help's "HONORED by:" paragraph, and
#     every member must have an invocation in the table below — a verb that joins honorsPaging() without a
#     row here reds the arm until it is enumerated, which is the whole point of deriving the universe.
echo "--- (L) capped=\"1\" ⇒ the paging quintet, on the DEFAULT window (M2) ---"
python3 - "$BIN" "$ROOT" "$SWEEPROOT" <<'PYL'
import re, subprocess, sys
BIN, ROOT, SWEEPROOT = sys.argv[1], sys.argv[2], sys.argv[3]
SWEEP_VERBS = ( "--whereis", "--stray-content" )   # asked from SWEEPROOT (see above the (H) arms)
helptxt = subprocess.run( [ BIN, "--help=all" ], capture_output=True, text=True ).stdout
m = re.search( r'HONORED by:(.*?)Emit at most', helptxt, re.S )
if not m:
    print( "  FAIL  (L) --help has no 'HONORED by: ... Emit at most' paragraph — the verb universe cannot be derived" ); sys.exit( 1 )
universe = []
for tok in re.findall( r'--[a-z-]+', m.group( 1 ) ):
    if tok not in universe: universe.append( tok )
# invocation per honoring verb (this repo as the corpus); PRIMARY = the noun-prefixed listing the window takes
TABLE = {
    "--deps":               ( [ "--deps" ], None ),
    "--callers":            ( [ "--callers=escapeXml" ], None ),
    "--callees":            ( [ "--callees=serialize" ], None ),
    "--tree":               ( [ "--tree" ], None ),
    "--lint":               ( [ "--lint" ], None ),
    "--hotspots":           ( [ "--hotspots" ], None ),
    "--clones":             ( [ "--clones" ], None ),
    "--cochange":           ( [ "--cochange" ], None ),
    "--owners":             ( [ "--owners" ], None ),
    "--communities":        ( [ "--communities" ], "modules" ),
    "--community":          ( [ "--community=1" ], None ),
    "--doc-drift":          ( [ "--doc-drift" ], None ),
    "--whereis":            ( [ "--whereis=escapeXml" ], None ),
    "--grep":               ( [ "--grep=escapeXml" ], None ),
    "--regex":              ( [ "--regex=escape\\w+" ], None ),
    "--match":              ( [ "--match=(call_expression)" ], None ),
    "--pattern":            ( [ "--pattern=rankGraphTeleport($A, $B, $C)" ], None ),
    "--impact":             ( [ "--impact=escapeXml" ], None ),
    "--uses":               ( [ "--uses=escapeXml" ], None ),
    "--exercises":          ( [ "--exercises=test/clicheck.sh" ], None ),
    "--seams":              ( [ "--seams" ], None ),
    "--zoom":               ( [ "--zoom" ], None ),
    "--external-surface":   ( [ "--external-surface" ], None ),
    "--dead-code":          ( [ "--dead-code" ], None ),
    "--mentions":           ( [ "--mentions=escapeXml" ], None ),
    "--graph-query":        ( [ '--graph-query=name("main")' ], None ),
    "--stray-content":      ( [ "--stray-content" ], None ),
    "--test-gate":          ( [ "--test-gate" ], "untested" ),
    "--biggest-first":      ( [ "--biggest-first" ], None ),
    "--ensemble":           ( [ "--ensemble" ], "syms" ),
    "--quality-panel":      ( [ "--quality-panel" ], "syms" ),
    "--context-ratio":      ( [ "--context-ratio" ], "syms" ),
    "--nonlocal-state":     ( [ "--nonlocal-state" ], None ),
    "--comment-coherence":  ( [ "--comment-coherence" ], None ),
    "--naming-consistency": ( [ "--naming-consistency" ], None ),
    "--safe-delete":        ( [ "--safe-delete=escapeXml" ], None ),
    "--pr-context":         ( [ "--pr-context" ], None ),   # P4 (L7): the changed-file window pages (plain quintet on the root)
    # 2026-09-10: --edit-check's <c> rows split into the ANSWER (flagged callers, never windowed) and the
    # CONTEXT (unflagged callers, which page) — so the PRIMARY listing is noun-prefixed, like --test-gate's
    # <u> rows, and for the same reason: one bare shown= could not describe a listing whose other half
    # deliberately prints outside the window.
    "--edit-check":         ( [ "--edit-check=escapeXml" ], "unflagged" ),
    # 2026-09-10 (C1 F-07/F-10): --flags' per-gate <read> sites and --flip's six context listings page, and
    # so do --situ's blast-radius and co-change sections. Neither root carries a bare shown=/capped= — every
    # cut is disclosed on the CHILD that was cut (rule 6's secondary-listing pair), so the root is uncut by
    # construction and this arm's "cut nothing ⇒ the quintet must be absent" branch is the one that applies.
    "--flags":              ( [ "--flags" ], None ),
    # --situ is the FIRST PROSE member of the honoring set: it has no XML root, so it spells the same
    # shown=/total=/capped= facts in its section headers. Parsing a root element out of it would fail for a
    # reason that has nothing to do with paging, so it is checked as prose below instead.
    "--situ":               ( [ "--situ=src/situ.h" ], "PROSE" ),
    # 2026-09-12 (C1-b): --in=DIR pages the <recent scope=DIR> block of --rank-by=churn-decay — a CHILD of the map's <r>
    # root, which carries no window of its own (the global <recent> block and the symbol stub are not paged), so the
    # root is uncut by construction and the "cut nothing ⇒ quintet absent" branch applies; the child's own capped="1"
    # + next= page is test/recentscopecheck.sh's arm 3.
    "--in":                 ( [ "--rank-by=churn-decay", "--in=src" ], None ),
    # L-W (2026-09-12, forpage.h): --for joins for its FILE PAGE — --limit/--offset select a <files> document of
    # one row per file, NOT a window over the bundle. The bare --for root (<ctx>) is therefore uncut by
    # construction and carries no quintet; the page itself (test/forwidencheck.sh) carries the full quintet.
    "--for":                ( [ "--for=escapeXml" ], None ),
    # lane lego-transitive (2026-10-10): --lego joins for its DEEPER implementor rows (depth >= 2) — --limit/--offset
    # window those rows; the direct rows repeat on every page. The cut is disclosed on the CHILD <iface> (shown_transitive=
    # has_more="1" next=), so the <ctx> root is uncut by construction and the "quintet absent" branch applies; the page
    # itself is test/legotransitivecheck.sh's arm.
    "--lego":               ( [ "--lego=CalleeCallsSink" ], None ),
    # lane D2 DEFS-LOOKUP (2026-10-28): --defs=NAME pages ONE name's definition rows (--limit/--offset, shown=/offset=/next= on the
    # <name> child; test/defslookupcheck.sh (F) is the page itself). escapeXml binds a handful of definitions here (under the 16-row
    # page), so the root is uncut and the "cut nothing => quintet absent" branch applies, as for --callers.
    "--defs":               ( [ "--defs=escapeXml" ], None ),
}
fail = 0
missing = [ v for v in universe if v not in TABLE ]
if missing:
    print( "  FAIL  (L) honoring verb(s) in --help with no invocation in this arm's table — enumerate them: " + " ".join( missing ) ); fail = 1
else:
    print( f"  PASS  (L) every one of the {len(universe)} --help-listed paging verbs has an invocation in the table" )
LEAD = re.compile( r'\A(?:\s*<!--.*?-->)+', re.S )
QUINTET = [ "total", "has_more", "next_offset", "offset", "limit" ]
checked = 0
for verb in universe:
    if verb not in TABLE: continue
    args, primary = TABLE[ verb ]
    doc = subprocess.run( [ BIN, SWEEPROOT if verb in SWEEP_VERBS else ROOT ] + args, capture_output=True, text=True, errors="replace" ).stdout
    if primary == "PROSE":
        # the prose dialect of rules 1+3: a cut section states shown=/total=/capped=1 inline, and nothing
        # states capped=0. There is no window to page from, so the quintet does not apply — but the
        # disclosure still has to be there and still has to be arithmetic.
        cutSections = re.findall( r'shown=(\d+) total=(\d+) capped=1', doc )
        if 'capped=0' in doc:
            print( f"  FAIL  (L) {verb}: prose report emits capped=0 — a disclosure that fired to say nothing was cut" ); fail = 1
        elif not cutSections:
            print( f"  ..    (L) {verb}: prose report cut nothing on this corpus" )
        elif any( int( sh ) >= int( to ) for sh, to in cutSections ):
            print( f"  FAIL  (L) {verb}: prose report says capped=1 with shown >= total: {cutSections}" ); fail = 1
        else:
            checked += 1
            print( f"  PASS  (L) {verb}: {len(cutSections)} cut prose section(s), each shown < total with capped=1" )
        continue
    lead = LEAD.match( doc )
    legend = lead.group( 0 ) if lead else ""
    body = doc[ len( legend ): ]
    r = re.search( r'<([a-zA-Z][\w-]*)((?:\s+[\w:.-]+="[^"]*")*)\s*/?>', body )
    if not r:
        print( f"  FAIL  (L) {verb}: no root element in the bare run (exit shape changed?)" ); fail = 1; continue
    tag, attrs = r.group( 1 ), r.group( 2 )
    def has( a ): return re.search( r'\s' + re.escape( a ) + r'="', attrs ) is not None
    def val( a ):
        mm = re.search( r'\s' + re.escape( a ) + r'="([^"]*)"', attrs );  return mm.group( 1 ) if mm else None
    cut = val( "capped" ) == "1" or ( primary is not None and val( primary + "_capped" ) == "1" )
    if not cut:
        # nothing was cut on this corpus: the paging half must then be ABSENT (byte-neutral bare run)
        leaked = [ a for a in [ "has_more", "next_offset" ] if has( a ) ]
        if leaked:
            print( f"  FAIL  (L) {verb}: bare run cut nothing yet leaks {leaked} on <{tag}>" ); fail = 1
        else:
            print( f"  ..    (L) {verb}: bare run cut nothing on this corpus — quintet correctly absent" )
        continue
    checked += 1
    lacking = [ a for a in QUINTET if not has( a ) ]
    # the WINDOW cut rows (shown < total by the numbers) ⇒ a page after this one exists. A root whose only
    # cut is a fired COLLECTION cap (H8: capped="1" counts_floor="1" with shown == total) has no next page.
    if not lacking and val( "has_more" ) != "1" and int( val( "shown" ) or 0 ) < int( val( "total" ) or 0 ):
        print( f"  FAIL  (L) {verb}: <{tag}> capped on the default window (offset 0) but has_more=\"{val('has_more')}\" — rows were cut, so there IS more" ); fail = 1
    if lacking:
        print( f"  FAIL  (L) {verb}: <{tag}> is capped on the default window but lacks {lacking} — an agent cannot page from this answer" ); fail = 1
    else:
        print( f"  PASS  (L) {verb}: <{tag}> capped on the default window carries total/has_more/next_offset/offset/limit" )
    if val( "limit" ) is not None and val( "limit" ) != "0":
        print( f"  FAIL  (L) {verb}: bare run emits limit=\"{val('limit')}\" — the no-explicit-limit sentinel is limit=\"0\"" ); fail = 1
    # a legend may describe limit="0" only where the document emits it
    if 'limit="0"' in legend and val( "limit" ) != "0":
        print( f"  FAIL  (L) {verb}: legend describes limit=\"0\" but the capped root does not carry it" ); fail = 1
if checked == 0:
    print( "  FAIL  (L) no paging verb was capped on this corpus — the arm asserted nothing" ); fail = 1
else:
    print( f"  ..    (L) {checked} verb(s) were capped on the default window" )
# mutation: the assertion shape can fail
mut = '<impact of="x" shown="40" capped="1">'
if re.search( r'\sshown="', mut ) and not re.search( r'\snext_offset="', mut ):
    print( "  PASS  (L) mutation: a capped root without next_offset= IS detected" )
else:
    print( "  FAIL  (L) mutation: the quintet assertion cannot see a bare capped root" ); fail = 1
sys.exit( fail )
PYL
[ $? = 0 ] || fail=1

# ── (M) --clones: walking next_offset from the BARE run returns every group exactly once ────────────────────
# 2026-09-24 (cut-fix correctness). The bare run serves the two per-list heads, cg[0,40) + cg3[0,40), and says
# next_offset="80" — but --offset addressed ONE flat stream (all Type-1/2 groups, then all Type-3), so with more
# than 40 Type-1/2 groups, --offset=80 landed at cg[80]: cg[40,80) was served by no page, and the Type-3 head was
# served twice once the walk crossed the seam. The stream is now ordered so the bare run IS its prefix. Fixture:
# 45 structurally distinct exact-clone pairs (so cg > 40) whose neighbours are also Type-3 near-misses (cg3 > 40).
# A row's identity is its type plus its member list. Also walks the --limit loop from offset 0 (never broken, kept
# as the control: both loops must agree on the SET).
echo "--- (M) --clones: bare run + next_offset pages = every group exactly once ---"
CLFIX="$TMP/clonepages"; mkdir -p "$CLFIX"
python3 - "$CLFIX" <<'PYGEN'
import sys
ops = [ "+", "-", "*", "//", "%", "&", "|", "^" ]
for k in range( 45 ):
    body = "    v0 = 0\n" + "".join( f"    v{i} = v{i-1} {ops[i % 8]} {i}\n" for i in range( 1, 10 + k ) )
    with open( f"{sys.argv[1]}/g{k:02d}.py", "w" ) as f:
        for c in "ab":
            f.write( f"def g{k:02d}{c}():\n{body}    return v0\n\n" )
PYGEN
python3 - "$BIN" "$CLFIX" <<'PYM'
import re, subprocess, sys
BIN, FIX = sys.argv[1], sys.argv[2]
def run( *extra ):
    doc = subprocess.run( [ BIN, FIX, "--clones", "--no-cache" ] + list( extra ), capture_output=True, text=True, errors="replace", timeout=300 ).stdout
    root = re.search( r'<clones [^>]*>', doc )
    attrs = dict( re.findall( r'(\w+)="([^"]*)"', root.group( 0 ) ) ) if root else {}
    rows = [ m.group( 1 ) + "|" + ",".join( re.findall( r'<f n="([^"]*)"', m.group( 2 ) ) )
             for m in re.finditer( r'<group type="(\d)"[^>]*>(.*?)</group>', doc ) ]
    return attrs, rows
fail = 0
bare, rows = run()
groups, type3 = int( bare.get( "groups", 0 ) ), int( bare.get( "type3", 0 ) )
if groups <= 40 or type3 <= 40:
    print( f"  FAIL  (M) fixture broken: groups={groups} type3={type3}, both must exceed the 40-row per-list head" ); sys.exit( 1 )
total, walked, nxt, pages = int( bare[ "total" ] ), list( rows ), bare.get( "next_offset" ), 0
while bare.get( "has_more" ) == "1" and pages < 50:
    bare, more = run( f"--offset={nxt}", "--limit=40" ); walked += more; nxt = bare.get( "next_offset" ); pages += 1
if len( walked ) == total and len( set( walked ) ) == total:
    print( f"  PASS  (M) bare run + {pages} next_offset page(s) returned all {total} groups, each exactly once" )
else:
    print( f"  FAIL  (M) bare run + {pages} page(s): {len( walked )} rows, {len( set( walked ) )} distinct, total={total} — groups skipped or served twice" ); fail = 1
limited, off, pages = [], 0, 0
while pages < 50:
    a, more = run( "--limit=40", f"--offset={off}" ); limited += more; pages += 1
    if a.get( "has_more" ) != "1": break
    off = int( a[ "next_offset" ] )
if len( limited ) == total and len( set( limited ) ) == total and ( fail or set( limited ) == set( walked ) ):
    print( f"  PASS  (M) the --limit=40 loop from offset 0 returns all {total} groups, each once, in {pages} page(s)" )
else:
    print( f"  FAIL  (M) the --limit=40 loop returned {len( limited )} rows ({len( set( limited ) )} distinct) vs total={total}" ); fail = 1
sys.exit( fail )
PYM
[ $? = 0 ] || fail=1

# ── #362 review round 4 — B1/B2: one list across all five page paths; the ranking flags ride next= ──
# B1: CLI --for, CLI --pack-task and MCP for/explore/pack_task must page ONE candidate list, with
#     pruning in its DEFAULT state (no RIPWIRE_NO_PRUNE): a pruned ranking is exact only for its
#     top-K, so a page that reads past it made total= depend on a performance optimisation
#     (measured on src/: 931 vs 1232; the reproduction corpus there yields 1232 candidates).
#     The walk anchors on $ROOT/test (152 candidates on the same task) because walking 1232
#     heavy <d> rows on FIVE surfaces pushed the slowest macos shard past this gate's declared
#     1200s budget (#362 round 4, CI). The walk proves order and completeness; on test/ the
#     pruning drops NOTHING (0a8432a1 answers the same total with and without
#     RIPWIRE_NO_PRUNE), so B1b below adds one page per surface on src/ — a corpus where the
#     pruning does drop candidates — and asserts all five totals are equal. Every walk runs to
#     has_more="0" and the five row sequences must be identical, r= 1..total, each exactly once.
# B2: every ACCEPTED flag that changes the ranking rides next= (or the paste re-ranks a different
#     list — measured: --no-route page 1 total=563, its flagless next= pasted gave total=1).
#     For each flag: page 1 with it, paste the returned next= verbatim (shlex), and the rows must
#     equal page 2 of the SAME ranking taken directly. --cochange-boost needs RIPWIRE_DEV=1 on
#     both runs (its gate), so its env rides the paste too. MCP `for` no_route: the page's next=
#     (a CLI argv now, B1) must carry --no-route and paste onto the same list.
PGCORPUS="$ROOT/test"
PGCACHE="$TMP/pg_b1b2.cache"
[ -s "$PGCACHE" ] || "$BIN" "$PGCORPUS" --cache="$PGCACHE" >/dev/null 2>&1
PGBIN="$BIN" PGROOT="$PGCORPUS" PGCACHE="$PGCACHE" python3 <<'PGB'
import html, json, os, re, shlex, subprocess, sys
BIN, CORPUS, CACHE = os.environ["PGBIN"], os.environ["PGROOT"], os.environ["PGCACHE"]
fail = 0
def ok( m ): print( "  PASS  " + m )
def no( m ): print( "  FAIL  " + m ); globals()["fail"] = 1
ROW = re.compile( r'<d\b[^>]*>' )
def rows_of( doc ):
    out = []
    for tag in ROW.findall( doc ):
        r = re.search( r'\br="(\d+)"', tag ); n = re.search( r'\bn="([^"]+)"', tag ); p = re.search( r'\bp="([^"]+)"', tag )
        if r and n and p: out.append( ( r.group( 1 ), n.group( 1 ), p.group( 1 ) ) )
    return out
def attrs_of( doc ):
    root = re.search( r'<sigs\b[^>]*>', doc )
    return dict( re.findall( r'(\w+)="([^"]*)"', root.group( 0 ) ) ) if root else {}
def cli( extra, env=None ):
    e = dict( os.environ ); e.update( env or {} )
    t = subprocess.run( [ BIN, CORPUS, "--cache=" + CACHE, "--legend=full" ] + extra,
                         capture_output = True, text = True, env = e ).stdout
    return t
def cli_on( corpus, cache, extra, env=None ):
    e = dict( os.environ ); e.update( env or {} )
    return subprocess.run( [ BIN, corpus, "--cache=" + cache, "--legend=full" ] + extra,
                            capture_output = True, text = True, env = e ).stdout
def mcp( verb, args ):
    reqs = [ '{"jsonrpc":"2.0","id":1,"method":"initialize"}',
             json.dumps( { "jsonrpc": "2.0", "id": 2, "method": "tools/call",
                            "params": { "name": verb, "arguments": args } } ) ]
    p = subprocess.run( [ BIN, "--mcp" ], input = "\n".join( reqs ) + "\n",
                        capture_output = True, text = True )
    for line in p.stdout.splitlines():
        try:    msg = json.loads( line )
        except ValueError: continue
        if msg.get( "id" ) == 2:
            return msg["result"]["content"][0]["text"]
    return ""
def mcp_on( corpus, verb, args ):
    reqs = [ '{"jsonrpc":"2.0","id":1,"method":"initialize"}',
             json.dumps( { "jsonrpc": "2.0", "id": 2, "method": "tools/call",
                            "params": { "name": verb, "arguments": args } } ) ]
    p = subprocess.run( [ BIN, "--mcp" ], input = "\n".join( reqs ) + "\n",
                        capture_output = True, text = True )
    for line in p.stdout.splitlines():
        try:    msg = json.loads( line )
        except ValueError: continue
        if msg.get( "id" ) == 2:
            return msg["result"]["content"][0]["text"]
    return ""
def walk_mcp( verb, budget, limit ):
    # walked page by page (each page's next_offset names the next window), capped at 8 pages (4 until train 1117d2,
    # whose fixtures grew test/ past four MCP pages):
    # the pack_task twin can serve fewer rows per page than its window (its shell reserves
    # differ), so 152 candidates are not always 2 pages; the cap FAILs loudly rather than
    # walking silently short.
    def page( off ):
        doc = mcp( verb, { "path": CORPUS, "task": "how does pagerank converge",
                            "budget_tokens": budget, "limit": limit, "offset": off } )
        if not doc.startswith( "<sigs" ):
            no( "B1 walk: MCP " + verb + " page at offset=" + str( off ) + " is not a <sigs page" ); return None
        return doc
    seq, off, pages = [], 0, 0
    while pages < 8:
        doc = page( off )
        if doc is None: return None, None
        a = attrs_of( doc ); seq += rows_of( doc ); pages += 1
        if a.get( "has_more" ) != "1": return seq, a
        off = int( a["next_offset"] )
    no( "B1 walk: MCP " + verb + " on " + CORPUS + " needs more than 8 pages - raise the arm's page cap here, not a silent partial walk" )
    return None, None

# B1 — the five surfaces, pruning default, one list.
def walk_cli( verb_flag, budget, limit ):
    seq, off, pages = [], 0, 0
    while pages < 80:
        d2 = cli( [ verb_flag + "how does pagerank converge", "--token-budget=" + str( budget ),
                    "--limit=" + str( limit ), "--offset=" + str( off ) ] )
        a2 = attrs_of( d2 )
        if not a2: no( "B1 walk: " + verb_flag + " page at offset=" + str( off ) + " has no <sigs root" ); return None, None
        seq += rows_of( d2 ); pages += 1
        if a2.get( "has_more" ) != "1": return seq, a2
        off = int( a2["next_offset"] )
    no( "B1 walk: " + verb_flag + " 80 pages without has_more=0" ); return None, None
seq_for,  a_for  = walk_cli( "--for=", 999999, 80 )
seq_pack, a_pack = walk_cli( "--pack-task=", 999999, 80 )
total = int( a_for["total"] ) if a_for else -1
seq_mfor, a_mfor = walk_mcp( "for", 999999, 80 )
seq_mexp, a_mexp = walk_mcp( "explore", 999999, 80 )
seq_mpk,  a_mpk  = walk_mcp( "pack_task", 999999, 80 )
if None in ( seq_for, seq_pack, seq_mfor, seq_mexp, seq_mpk ):
    no( "B1: a walk did not terminate - see the failures above" )
else:
    walks = { "cli --for": seq_for, "cli --pack-task": seq_pack, "mcp for": seq_mfor,
              "mcp explore": seq_mexp, "mcp pack_task": seq_mpk }
    base = walks["cli --for"]
    same = all( w == base for w in walks.values() )
    ranks = [ int( r[ 0 ] ) for r in base ]
    complete = ranks == list( range( 1, len( base ) + 1 ) )
    if same and complete and len( base ) == total:
        ok( "B1: five surfaces page one list — " + str( total ) + " rows, identical order, r= 1.." + str( total )
            + ", walked to has_more=0 with pruning in its default state" )
    else:
        diff = [ k for k, w in walks.items() if w != base ]
        no( "B1: walks differ (" + ",".join( diff ) + ") or the sequence is not r=1..total="
            + str( total ) + " (got " + str( len( base ) ) + " rows)" )

# B1b - the test/ walk above proves order and completeness, but on test/ the pruning drops
# NOTHING (a 0a8432a1 build answers the same total with and without RIPWIRE_NO_PRUNE), so it
# cannot catch B1 by itself: one page per surface on src/ (a corpus where the pruning does drop
# candidates - 931 pruned vs 1232 exhaustive on 0a8432a1) asserts all five totals are equal.
SRCCACHE = os.environ.get( "PGSRCCACHE", os.path.join( os.path.dirname( CACHE ), "src.cache" ) )
if not os.path.isfile( SRCCACHE ) or os.path.getsize( SRCCACHE ) == 0:
    subprocess.run( [ BIN, os.path.join( os.path.dirname( CORPUS ), "src" ), "--cache=" + SRCCACHE ],
                    capture_output = True )
SRCROOT = os.path.join( os.path.dirname( CORPUS ), "src" )
src_totals = {}
for verb_flag in ( "--for=", "--pack-task=" ):
    doc = cli_on( SRCROOT, SRCCACHE, [ verb_flag + "how does pagerank converge",
                                        "--token-budget=1000", "--limit=1" ] )
    a = attrs_of( doc )
    src_totals[ "cli " + verb_flag ] = int( a["total"] ) if a else -1
for verb in ( "for", "explore", "pack_task" ):
    doc = mcp_on( SRCROOT, verb, { "path": SRCROOT, "task": "how does pagerank converge",
                                    "budget_tokens": 1000, "limit": 1, "offset": 0 } )
    a = attrs_of( doc ) if doc.startswith( "<sigs" ) else {}
    src_totals[ "mcp " + verb ] = int( a["total"] ) if a else -1
vals = sorted( set( src_totals.values() ) )
if len( vals ) == 1 and vals[ 0 ] > 0:
    ok( "B1b: all five surfaces report the same total= (" + str( vals[ 0 ] ) + ") on the pruning-sensitive corpus - "
        + ", ".join( k + "=" + str( v ) for k, v in src_totals.items() ) )
else:
    no( "B1b: totals differ across the five surfaces on the pruning-sensitive corpus: "
        + ", ".join( k + "=" + str( v ) for k, v in src_totals.items() ) )

# B2 — each accepted ranking flag rides next=; the paste continues the same list.
# (a BROAD-route task: the name-exact route can answer total=1 has_more="0", where no next=
# exists to echo — the echo is a property of the walkable lists, so the arm asks for one.)
for flag, env in ( ( "--no-route", {} ), ( "--no-mention-boost", {} ), ( "--no-doc-mention", {} ),
                   ( "--cochange-boost", { "RIPWIRE_DEV": "1" } ) ):
    p1 = cli( [ flag, "--for=how does pagerank converge", "--token-budget=3000", "--limit=40" ], env )
    a1 = attrs_of( p1 )
    nxt = a1.get( "next", "" )
    if flag not in nxt:
        no( "B2: " + flag + " changed the ranking but next= does not echo it: " + nxt[:80] ); continue
    pasted = cli( shlex.split( html.unescape( nxt ) ), env )
    a2p = attrs_of( pasted )
    direct = cli( [ flag, "--for=how does pagerank converge", "--token-budget=3000", "--limit=40",
                    "--offset=" + a1["next_offset"] ], env )
    if rows_of( pasted ) == rows_of( direct ) and a2p.get( "total" ) == a1.get( "total" ):
        ok( "B2: " + flag + " rides next=; the pasted handle continues the same list (total=" + str( a1.get( "total" ) ) + ")" )
    else:
        no( "B2: pasting " + flag + "'s next= walked a different list — pasted total="
            + str( a2p.get( "total" ) ) + " vs page-1 total=" + str( a1.get( "total" ) ) )
# MCP no_route: the page's next= is a CLI argv now — it must carry --no-route and paste onto the
# same list. "packSignatures budget" is the divergence-catching task: routed it answers
# total=0 (name-exact, nothing found), unrouted total=87 — so a pasted handle that lost
# --no-route walks a DIFFERENT list and the row comparison fails, not just the echo check.
p1 = mcp( "for", { "path": CORPUS, "task": "packSignatures budget", "budget_tokens": 3000,
                    "limit": 40, "no_route": True } )
a1 = attrs_of( p1 )
nxt = a1.get( "next", "" )
if "--no-route" not in nxt:
    no( "B2: MCP for no_route page does not echo --no-route in next=: " + nxt[:80] )
else:
    pasted = cli( shlex.split( html.unescape( nxt ) ) )
    direct = cli( [ "--no-route", "--for=packSignatures budget", "--token-budget=3000", "--limit=40",
                    "--offset=" + a1["next_offset"] ] )
    if rows_of( pasted ) == rows_of( direct ) and attrs_of( pasted ).get( "total" ) == a1.get( "total" ):
        ok( "B2: MCP for no_route echoes --no-route; the pasted CLI handle continues the MCP page's list" )
    else:
        no( "B2: pasting the MCP no_route page's next= walked a different list" )
sys.exit( fail )
PGB
[ $? = 0 ] || fail=1

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
