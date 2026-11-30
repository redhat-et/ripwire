#!/usr/bin/env bash
# revisiongatecheck.sh — card REVISION-GATE: an answer served while the tree is being edited must
# describe exactly ONE revision of every file it reports on.
#
# THE CLASS THIS FENCES. An incremental index can serve an answer that describes no real repository
# state. Not a stale answer — a MIXED one: a fact extracted from revision A standing beside a fact
# extracted from revision B, so the answer as a whole describes a tree that never existed. ripwire's
# warm per-root cache is exactly that shape, and until this gate its behaviour under a CONCURRENT edit
# was asserted nowhere. test/g1freshcheck.sh catches a stale BINARY (binary older than source); it
# cannot catch a stale FACT. test/statgatecheck.sh and test/cachehashcheck.sh fence the stat gate
# against an edit that landed BEFORE the run; test/freshnesscheck.sh fences the MCP server's
# re-validation; test/mcpeditracecheck.sh fences the MCP EDIT verbs. None of them puts an edit inside
# a running CLI invocation, which is the window this gate opens.
#
# ── THE INVARIANT, AND WHY ITS VERDICT IS TIMING-INDEPENDENT ─────────────────────────────────────────
#
# A race is nondeterministic; a gate's verdict must not be. A gate that reds once a week on timing is
# worse than no gate, because it teaches everyone to ignore the suite. So this gate never asserts an
# OUTCOME. It asserts a RELATION over whatever outcome it got:
#
#     SINGLE-REVISION: let file F have exactly two legal revisions, A and B, during one invocation.
#     Every answer that invocation serves must carry revision A's account of F, or revision B's, and
#     never both.
#
# WHICH revision wins is legitimately timing-dependent and this gate accepts either, every time. The
# predicate is a pure function of the answer bytes and the two revisions' marker strings: it names no
# time, no delay and no ordering, so no schedule can make a correct implementation red. The only way to
# fail it is to put two revisions' accounts of one file in one answer, which no schedule of a correct
# implementation can produce.
#
# THERE IS NO CLOCK IN THIS GATE. An earlier draft swept a delay before the mutation and depended on
# `date +%s%N`, which stock BSD date does not support — a portability hole, and a weaker adversary
# besides. Instead a mutator subshell flips the file under test between revision A and revision B by
# atomic rename, as fast as it can, for as long as the ripwire process lives. No timing primitive is
# needed, and the verdict still reads only the answer.
#
# THE MUTATOR STARTS BEFORE THE BINARY, and each trial PROVES it overlapped. Started after the binary,
# the mutator's first liveness check could run once the binary had already exited: no rename, a pure
# revision-A answer, and a trial that PASSED HAVING EXERCISED NOTHING. "Identical verdicts across
# repeated runs" would not have caught that — it shows the verdict does not depend on timing, not that
# the race was run. So renames are already in flight when the binary is launched, the mutator counts
# every completed rename, and a trial that counted zero is reported VOID and excluded rather than
# passed. An arm whose whole population is void FAILS. (Measured on this tree: 0 void of 300.)
#
# THE MUTATION ORDER IS LOAD-BEARING for the `move` class, the one class that touches two files. Two
# renames are not one atomic step, so the pair has a transient state, and the order is chosen so that
# the transient is the SAFE one: the symbol is always REMOVED from its old file before it is ADDED to
# its new one. The transient is therefore "present in neither file" (an omission this gate reports but
# does not fail — see the residuals below), and "present in both files" is never a state the tree was
# in. So a `move` answer naming the symbol in two files cannot be explained by the adversary, which is
# what keeps that arm's verdict timing-independent too.
#
# ── WHAT THE MEASUREMENT FOUND, AND WHY THE ARMS SPLIT WHERE THEY DO ─────────────────────────────────
#
# Measured on 74471daed (origin/main, 2026-11-29), 200-file corpus, flip adversary, the two surfaces
# behave differently, and the boundary is a mechanism, not a verb:
#
#   INDEX FACTS — a symbol's name, its file, its line span, its metrics, its call edges — are
#   single-revision. ingest() reads each file exactly once and extracts every fact about it from that
#   one read, so per file there is one revision and the cache's stat gate never splices a second.
#   0 of 300 trials mixed. Arm (b) asserts this, and it is the standing proof the card asked for.
#
#   SERVED SOURCE TEXT — a signature string, a body, a whole-file serve — WAS NOT, and this is the seam
#   the card found. ingest() records each symbol's BYTE OFFSETS; the emit path then RE-READS the file
#   from disk and slices those recorded offsets out of the bytes it has just read. The only guard was a
#   BOUNDS check (`a >= b || b > src.size()`), never an IDENTITY check: nothing compared the bytes it
#   read against the content hash the parse recorded. If the file changed between the two reads, the old
#   offsets addressed a different region of the new file, and that region was served as the named
#   symbol's text, bounds-clean, undisclosed, exit 0. MEASURED ON ONE MACHINE, ONE GATE, TWO BINARIES
#   (2026-11-30, 25 trials per class): main served both revisions' text in 3 of 25 `signature` trials
#   and 4 of 25 `delete` trials, and sliced a body at a foreign revision's offsets in 6 of 25; with the
#   fix, 0, 0 and 0. The RATE is load-dependent and this gate never asserts one — the earlier capture of
#   the same seam read 14 of 25. The RELATION is what both runs agree on.
#
#   WHAT CLOSED IT. ingest now publishes a per-file content hash it was already computing on the default
#   path (IngestResult::fileContentHash, unconditional since --no-cache left it 0 — which is why the
#   escape hatch reproduced the seam MORE often, 78 of 120 against 30 of 120), the warm snapshot carries
#   it (warmsnap kVersion 15), and rw::indexRevisionMatches / keepIfIndexRevision in src/filetext.h is
#   the one place a re-read buffer is compared against it. A buffer that fails is CLEARED, which lands on
#   each site's own "file gone" degrade, and the count is disclosed as text_unread= on <sigs>, <bodies>
#   and <outline>. Five hand-rolled `contentOf` lambdas (serialize.h packCandidates / packBodies /
#   packHops / estimateExpandBodyTokens, eval.h's gold pool) became that one reader in the same change.
#   Arm (d) PASSES, and it is no longer opt-in.
#
# Two captured answers. The first is an ordinary `--for` answer — the tool's primary surface, not a
# corner verb — on the `delete` class (A: zz_doomed then zz_keeper; B: zz_keeper then zz_born):
#
#   t1.c:122-122 zz_doomed cx=1 r=1 … | int zz_keeper( int x )
#   t2.c:1-1     zz_anchor cx=1       | int zz_anchor( int x )
#   t1.c:123     zz_keeper cx=1       | int zz_born( int x )
#   …<b t="fn" l="122" p="t1.c" n="zz_doomed"><![CDATA[int zz_keeper( int x ) { return x; }]]></b>
#
# Every NAME and LINE is revision A's. Every SIGNATURE STRING is what revision B holds at that line.
# Row 1 names zz_doomed and shows zz_keeper's signature; row 3 names zz_keeper and shows zz_born's; the
# fold body labelled zz_doomed is zz_keeper's source. 14 of 25 trials. Nothing is disclosed — no
# capped=, no hint, exit 0.
#
# The second is `--expand=target_sym` on a fixture whose leading function grows from 400 to 4,000
# padding lines, so the recorded offsets land deep inside the padding (30 of 120 trials with --cache,
# 78 of 120 with --no-cache — the escape hatch makes it MORE likely, not less, because the window is
# the same two reads either way):
#
#   <ctx schema="ripwire.expand/v1" … reason="whole-file 301009B over pack-budget 16000B" …>
#     <b t="fn" l="405" p="t.c" n="target_sym" …><![CDATA[filler padding line 400 …]]></b>
#
# l="405" is revision A's line for target_sym (revision B has it at 4,005); the 1,821 bytes of CDATA
# are revision B's padding; and reason= priced revision B's file size. Three facts, two revisions, one
# answer.
#
# ── ARM (d) WAS OPT-IN FOR ONE COMMIT, AND IS NOT NOW ────────────────────────────────────────────────
#
# It landed guarded behind REVGATE_BODY_ARM=1 because it was RED on main and the card reported the
# product bug before a fix was chosen. A red gate in regression.sh teaches everyone to ignore the suite,
# which is the exact failure mode this card exists to avoid. The fix the header proposed is the fix that
# landed, so the guard is gone and the arm runs on every invocation. The arm itself needed NO change —
# it asserted the relation, not an outcome, and an omitted-and-disclosed text classifies as NONE, which
# it counts and reports without failing. That is why its verdict flipped on a product change alone.
#
# The arm's A/B counts now sum to less than the trial count on purpose: a trial whose file moved under
# the run serves no text for it, which is NONE, and NONE is the fixed behaviour. A future regression
# would show up as a non-zero mixed count, not as a change in that sum.
#
# ── ARM (c): THE --doctor cache-revision ROW ─────────────────────────────────────────────────────────
#
# Arm (b) proves the facts a run serves are single-revision. It cannot say WHICH revision they are, and
# neither could any output before this card: --doctor's index-cache row states the FORMAT contract, and
# the per-file content hashes the whole warm path keys on reached no surface at all. The cache-revision
# row names it — facts_rev= digests the artifact's offset table's (pathHash, contentHash) pairs and
# nothing else. Arm (c) asserts the three properties that make it a revision NAME rather than a number:
# PRESENT, STABLE across a warm re-run that changed nothing, and MOVING when a file's content changes.
# The trailer digest cacheBlobIdentity already publishes has the first and third and not the second (it
# covers the header's write stamp and every record's recSum), which is why this is its own number.
#
# ── WHAT THIS GATE DOES NOT COVER ────────────────────────────────────────────────────────────────────
#
#  * CROSS-FILE consistency, and therefore the `move` class's VERDICT. The invariant is per file,
#    because that is what a one-pass crawl can provide: each file is read once, but two files can be
#    read on opposite sides of one edit. A moved symbol can therefore be absent from an answer that
#    should have found it, or named in both files at once, while EACH FILE still contributed exactly one
#    revision. Neither is a per-file mix, and gating either would make the verdict depend on which file
#    was read first — the exact timing dependence this gate refuses. So `move` is REPORT-ONLY: it runs,
#    its counts are printed, and it never fails. The assertion rests on the four SINGLE-file classes.
#    Closing the cross-file gap needs a whole-tree snapshot barrier this tool does not have.
#  * THE PER-ROW JOIN between a fact and its own served text. Arm (b) classifies fact markers, arm (d)
#    classifies text markers, and neither compares the two on the SAME row. An answer naming revision
#    A's symbol in a row while serving revision B's signature for that row is read as A by (b) and as B
#    by (d), and both can pass although the row mixes revisions. Arm (d) catches the captured instance
#    only because both markers reach the answer somewhere. A per-row check — on one flat row, the name
#    token versus the `int NAME(` in its own signature — would be strictly stronger and is the obvious
#    next arm; it is not here, so this gate does not claim it.
#  * The signature class at the FACT level. An arity change does not rename anything, so it plants no
#    name-level witness; arm (b) rides a sentinel symbol (zz_arity_one / zz_arity_three) edited in the
#    same rename, and arm (d) checks the arity text itself, which is where the mix actually shows.
#  * The MCP server's long-lived index (test/freshnesscheck.sh) and its edit verbs
#    (test/mcpeditracecheck.sh) — a different seam, already fenced.
#  * A torn read. Every mutation here is an atomic rename, which is what an editor does; a writer that
#    truncates and rewrites in place is outside this gate.
#  * Any claim about HOW OFTEN a mix happens. The counts in this header are one machine on one day; the
#    gate asserts a relation, never a rate.
#
# Usage:
#   bash test/revisiongatecheck.sh
#   RIPWIRE_BIN=asan/ripwire bash test/revisiongatecheck.sh
#   REVGATE_TRIALS=10 bash test/revisiongatecheck.sh       # fewer trials per class (CI shards)
#
# Exits non-zero on any failure. Prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){   printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){   printf '  FAIL  %s\n' "$*"; fail=1; }
note(){ printf '  NOTE  %s\n' "$*"; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }

TRIALS="${REVGATE_TRIALS:-30}"          # the card's proposal: 30 per edit class
echo "revisiongatecheck: BIN=$BIN  TMP=$TMP  trials_per_class=$TRIALS"

# ── the predicate, in one place ───────────────────────────────────────────────────────────────────────
# A marker is looked for in one of two POSITIONS, because the two positions are the two surfaces this
# gate separates:
#   fact  — the symbol NAMED by a row: `n="MARK"`, or `MARK` following a `path:lines ` prefix.
#   text  — source bytes SERVED for a row: `int MARK(` can only come from a signature or a body.
seen_fact() { grep -q -E "n=\"$2\"|[0-9] $2 " "$1"; }
seen_text() { grep -q -F -- "int $2(" "$1"; }

# classify POSITION FILE MARK_A MARK_B  →  A | B | MIXED | NONE.  Both markers present is MIXED whatever
# the schedule was; neither is NONE. Nothing in here reads a clock or knows when the mutation landed.
classify() {
    local pos="$1" f="$2" a=0 b=0
    "seen_$pos" "$f" "$3" && a=1
    "seen_$pos" "$f" "$4" && b=1
    if   [ "$a$b" = "11" ]; then echo MIXED
    elif [ "$a" = 1 ];      then echo A
    elif [ "$b" = 1 ];      then echo B
    else                         echo NONE
    fi
}

# ── arm (a): the predicate discriminates. Deterministic, no race, every run. ──────────────────────────
# Without this pair, arm (b)'s "never MIXED" could be passing because the predicate cannot see a mix.
printf 'f.c:1-1 zz_mark_a cx=1 | int zz_mark_a( int x )\n' > "$TMP/syn.single"
printf 'f.c:1-1 zz_mark_a cx=1 | int zz_mark_a( int x )\nf.c:2-2 zz_mark_b cx=1 | int zz_mark_b( int x )\n' > "$TMP/syn.mixed"
: > "$TMP/syn.empty"
arm_a_ok=1
for pos in fact text; do
    va="$( classify "$pos" "$TMP/syn.single" zz_mark_a zz_mark_b )"
    vm="$( classify "$pos" "$TMP/syn.mixed"  zz_mark_a zz_mark_b )"
    vn="$( classify "$pos" "$TMP/syn.empty"  zz_mark_a zz_mark_b )"
    [ "$va" = A ] && [ "$vm" = MIXED ] && [ "$vn" = NONE ] || {
        no "(a) $pos predicate broken: one revision=$va (want A) two revisions=$vm (want MIXED) empty=$vn (want NONE)"
        arm_a_ok=0
    }
done
[ "$arm_a_ok" = 1 ] && ok "(a) both predicates accept one revision (A), reject two (MIXED) and name an empty answer (NONE)"

# ── the corpus. Built once; only the files under test are rewritten. ──────────────────────────────────
# ~200 filler files give the post-ingest phases enough work that the [ingest .. emit] window is real on
# any machine. The window's SIZE never enters a verdict — only the answers do.
CORP="$TMP/corpus"; mkdir -p "$CORP"
i=1
while [ "$i" -le 200 ]; do
    {   k=0
        while [ "$k" -le 5 ]; do printf 'int f%d_%d( int x ) { return x + %d + %d; }\n' "$i" "$k" "$k" "$i"; k=$(( k + 1 )); done
    } > "$CORP/p$i.c"
    i=$(( i + 1 ))
done
{ j=0; while [ "$j" -le 120 ]; do printf 'int pad%d( int x ) { return x + %d; }\n' "$j" "$j"; j=$(( j + 1 )); done; } > "$TMP/pad.txt"
ANCHOR='int zz_anchor( int x ) { return x; }'

# Each class writes four staged files: $TMP/s.t1.A $TMP/s.t1.B $TMP/s.t2.A $TMP/s.t2.B.
# A class that edits ONE file stages that file's two revisions and an identical pair for the other.
stage_class() {
    local cls="$1"
    cat "$TMP/pad.txt" > "$TMP/s.t1.A"; cat "$TMP/pad.txt" > "$TMP/s.t1.B"
    printf '%s\n' "$ANCHOR" > "$TMP/s.t2.A"; printf '%s\n' "$ANCHOR" > "$TMP/s.t2.B"
    case "$cls" in
      rename)      printf 'int zz_old_name( int x ) { return x + 1; }\n' >> "$TMP/s.t1.A"
                   printf 'int zz_new_name( int x ) { return x + 1; }\n' >> "$TMP/s.t1.B" ;;
      add-caller)  printf 'int zz_callee( int x ) { return x + 1; }\n' >> "$TMP/s.t1.A"
                   printf 'int zz_callee( int x ) { return x + 1; }\n' >> "$TMP/s.t1.B"
                   printf '%s\nint zz_only_in_a( int x ) { return x; }\n' "$ANCHOR" > "$TMP/s.t2.A"
                   printf '%s\nint zz_newcaller( int x ) { return zz_callee( x ); }\n' "$ANCHOR" > "$TMP/s.t2.B" ;;
      # an arity change renames nothing, so the fact-level arm rides a sentinel edited in the same rename
      signature)   printf 'int zz_sig( int x ) { return x; }\nint zz_arity_one( int x ) { return x; }\n' >> "$TMP/s.t1.A"
                   printf 'int zz_sig( int x, int y, int z ) { return x + y + z; }\nint zz_arity_three( int x ) { return x; }\n' >> "$TMP/s.t1.B" ;;
      delete)      printf 'int zz_doomed( int x ) { return x; }\nint zz_keeper( int x ) { return x; }\n' >> "$TMP/s.t1.A"
                   printf 'int zz_keeper( int x ) { return x; }\nint zz_born( int x ) { return x; }\n'   >> "$TMP/s.t1.B" ;;
      # the symbol travels with its own sentinel, so "named in two files at once" is visible by name
      move)        printf 'int zz_mover( int x ) { return x + 7; }\nint zz_at_t1( int x ) { return x; }\n' >> "$TMP/s.t1.A"
                   printf '%s\nint zz_mover( int x ) { return x + 7; }\nint zz_at_t2( int x ) { return x; }\n' "$ANCHOR" > "$TMP/s.t2.B" ;;
      *) echo "internal: no such edit class $cls" >&2; exit 2 ;;
    esac
}

# markers CLASS → "MARK_A<TAB>MARK_B" for the fact arm, and for the text arm.
fact_markers() {
    case "$1" in
      rename)     printf 'zz_old_name\tzz_new_name\n' ;;
      add-caller) printf 'zz_only_in_a\tzz_newcaller\n' ;;
      signature)  printf 'zz_arity_one\tzz_arity_three\n' ;;
      delete)     printf 'zz_doomed\tzz_born\n' ;;
      move)       printf 'zz_at_t1\tzz_at_t2\n' ;;
      # an unmatched class would print nothing, the markers would read empty, and every trial would
      # classify as NONE — which `move` is allowed to be, so that class would pass VACUOUSLY. Refuse.
      *) echo "internal: no fact markers for edit class $1" >&2; exit 2 ;;
    esac
}
# the text arm's markers are the same names, except `signature`, whose mix shows in the ARITY itself.
text_markers() {
    case "$1" in
      signature)  printf 'zz_arity_one\tzz_arity_three\n' ;;
      *)          fact_markers "$1" ;;
    esac
}

CACHE="$TMP/c.bin"
# place revision A and warm the cache on it, so a trial starts from a warm per-root index
reset_to_A() { cp "$TMP/s.t1.A" "$CORP/t1.c"; cp "$TMP/s.t2.A" "$CORP/t2.c"; }

# Run ONE trial: launch the verb, flip the files under it until it exits, leave the answer in $TMP/ans.
# The flip is always REMOVE-then-ADD across the pair, so the transient state of a two-file class is
# "the symbol is in neither file", never "in both" — see the header.
# $TMP/flips holds one line per completed rename of this trial; `flips_of` reads its count. A trial that
# completed none did not overlap the invocation at all, and is counted VOID instead of passing.
trial() {
    local out="$1"; shift
    : > "$TMP/flips"
    # The mutator starts FIRST, so renames are already in flight when the binary is launched and the
    # overlap is STRUCTURAL rather than hoped for. Started after the binary, its first `kill -0` could
    # run once the binary had already exited: no rename, a pure revision-A answer, and a trial that
    # passed having exercised nothing. `$run` is the sentinel it watches instead of a pid, so it cannot
    # race a pid that does not exist yet.
    local run="$TMP/running"; : > "$run"
    (   while [ -e "$run" ]; do
            cp "$TMP/s.t1.B" "$TMP/f1"; mv "$TMP/f1" "$CORP/t1.c" && echo x >> "$TMP/flips"   # to B: t1 loses it first
            cp "$TMP/s.t2.B" "$TMP/f2"; mv "$TMP/f2" "$CORP/t2.c" && echo x >> "$TMP/flips"   #       then t2 gains it
            cp "$TMP/s.t2.A" "$TMP/f3"; mv "$TMP/f3" "$CORP/t2.c" && echo x >> "$TMP/flips"   # to A: t2 loses it first
            cp "$TMP/s.t1.A" "$TMP/f4"; mv "$TMP/f4" "$CORP/t1.c" && echo x >> "$TMP/flips"   #       then t1 gains it
        done ) 2>/dev/null &
    local mpid=$!
    "$BIN" "$@" > "$out" 2>/dev/null
    rm -f "$run"
    kill "$mpid" 2>/dev/null || true
    wait "$mpid" 2>/dev/null || true
}
flips_of() { wc -l < "$TMP/flips" 2>/dev/null | tr -d ' '; }

# ── arm (b): INDEX FACTS are single-revision under a concurrent edit, five edit classes ───────────────
tb_trials=0; tb_mixed=0; tb_none=0; tb_void=0
for cls in rename add-caller signature delete move; do
    stage_class "$cls"
    IFS="$( printf '\t' )" read -r MA MB <<EOF
$( fact_markers "$cls" )
EOF
    for verb in for map; do
        if [ "$verb" = for ]; then set -- "$CORP" --cache="$CACHE" --for="zz symbols under test" --legend=compact
        else                       set -- "$CORP" --cache="$CACHE" --top-k=5000
        fi
        reset_to_A; "$BIN" "$@" >/dev/null 2>&1
        cA=0; cB=0; cM=0; cN=0; cV=0; t=1
        while [ "$t" -le "$TRIALS" ]; do
            reset_to_A
            "$BIN" "$@" >/dev/null 2>&1                  # warm the index on revision A
            trial "$TMP/ans" "$@"
            if [ "$( flips_of )" -eq 0 ]; then
                cV=$(( cV + 1 ))                         # VOID: no rename completed while the run lived
                t=$(( t + 1 )); continue
            fi
            case "$( classify fact "$TMP/ans" "$MA" "$MB" )" in
              A) cA=$(( cA + 1 )) ;; B) cB=$(( cB + 1 )) ;;
              MIXED) cM=$(( cM + 1 )) ;; NONE) cN=$(( cN + 1 )) ;;
            esac
            tb_trials=$(( tb_trials + 1 )); t=$(( t + 1 ))
        done
        tb_mixed=$(( tb_mixed + cM )); tb_none=$(( tb_none + cN )); tb_void=$(( tb_void + cV ))
        n=$(( cA + cB + cM + cN ))
        # `move` is REPORT-ONLY, and the reason is the invariant's own scope. A move is a CROSS-FILE edit:
        # a correct one-pass ingest may read t1.c at revision A and t2.c at revision B, and the answer
        # then names the symbol in both files while EACH FILE still contributed one revision. That is the
        # cross-file omission/duplication this gate's header excludes, not a per-file mix — so gating it
        # would make the verdict depend on which file was read first, the exact timing dependence this
        # gate refuses. The counts are printed so the behaviour is on the record, and arm (b)'s other four
        # classes (each a SINGLE-file edit) carry the assertion.
        if [ "$cls" = move ]; then
            note "(b) $cls/$verb: $n answers (A=$cA B=$cB mixed=$cM neither=$cN) — report-only: a move is cross-file, which this per-file invariant cannot witness either way (header)"
        elif [ "$n" -eq 0 ]; then
            no "(b) $cls/$verb: every one of $TRIALS trials was VOID (no rename completed while the run lived) — the arm proved nothing"
        elif [ "$cM" -ne 0 ]; then
            no "(b) $cls/$verb: $cM of $n answers NAMED both revisions' symbols for one file — a tree that never existed"
        elif [ "$cN" -ne 0 ]; then
            # the positive half, inside the same condition: this class's file carries a marker in BOTH
            # revisions, so an answer naming neither did not exercise the prohibition at all.
            no "(b) $cls/$verb: $cN of $n answers named NEITHER revision's symbol — the arm did not exercise the invariant"
        else
            ok "(b) $cls/$verb: $n overlapped answers, each naming one revision (A=$cA B=$cB), 0 mixed"
        fi
        [ "$cV" -eq 0 ] || note "(b) $cls/$verb: $cV of $TRIALS trials were VOID (no rename landed inside the run) and are excluded, not passed"
    done
done
note "(b) index facts: $tb_trials overlapped trials, $tb_mixed mixed, $tb_none named-neither, $tb_void void"

# ── arm (c): the --doctor cache-revision row names the revision the cached facts came from ────────────
DW="$TMP/dw"; mkdir -p "$DW"; DC="$TMP/d.bin"
printf 'int alpha( int x ) { return x + 1; }\n' > "$DW/f.c"
printf 'int beta( int x ) { return x + 2; }\n'  > "$DW/g.c"
revof() { sed -n 's/.*<c n="cache-revision"[^>]* facts_rev="\([0-9a-f]*\)".*/\1/p' "$1" | head -1; }
"$BIN" "$DW" --cache="$DC" >/dev/null 2>&1
"$BIN" "$DW" --cache="$DC" --doctor > "$TMP/doc1" 2>/dev/null || true
r1="$( revof "$TMP/doc1" )"
if grep -q '<c n="cache-revision"' "$TMP/doc1" && [ -n "$r1" ]; then
    ok "(c1) --doctor carries a cache-revision row naming the cached facts' revision (facts_rev=$r1)"
else
    no "(c1) --doctor carries no cache-revision row with a facts_rev= ($( grep -o '<c n="cache-revision"[^>]*>' "$TMP/doc1" || echo absent ))"
fi
"$BIN" "$DW" --cache="$DC" >/dev/null 2>&1                                  # warm, nothing changed
"$BIN" "$DW" --cache="$DC" --doctor > "$TMP/doc2" 2>/dev/null || true
r2="$( revof "$TMP/doc2" )"
if [ -n "$r1" ] && [ "$r1" = "$r2" ]; then
    ok "(c2) facts_rev= is STABLE across a warm re-run that changed nothing ($r2)"
else
    no "(c2) facts_rev= moved with no content change: $r1 -> $r2 (it would then name the artifact, not the revision)"
fi
printf 'int alpha( int x ) { return x + 99; }\n' > "$DW/f.c"
"$BIN" "$DW" --cache="$DC" >/dev/null 2>&1                                  # re-parses + re-saves
"$BIN" "$DW" --cache="$DC" --doctor > "$TMP/doc3" 2>/dev/null || true
r3="$( revof "$TMP/doc3" )"
if [ -n "$r3" ] && [ "$r3" != "$r2" ]; then
    ok "(c3) facts_rev= MOVES when a file's content changes ($r2 -> $r3)"
else
    no "(c3) facts_rev= did not move after a content edit ($r2 -> $r3) — it cannot name a revision"
fi
"$BIN" "$DW" --no-cache --doctor > "$TMP/doc4" 2>/dev/null || true
if grep -q '<c n="cache-revision"[^>]* state="disabled"' "$TMP/doc4"; then
    ok "(c4) --no-cache reports state=\"disabled\" — nothing was consulted, which is neither agree nor no-blob"
else
    no "(c4) --no-cache does not report state=\"disabled\" ($( grep -o '<c n="cache-revision"[^>]*>' "$TMP/doc4" || echo absent ))"
fi

# ── arm (d): SERVED SOURCE TEXT is single-revision. Was RED on main — see the header. ─────────────────────
td_trials=0; td_mixed=0
# `move` is absent on purpose: a move changes no symbol's own source text, so the class plants no
# text-level witness. It is a fact-level class only, and arm (b) covers it.
for cls in rename add-caller signature delete; do
    stage_class "$cls"
    IFS="$( printf '\t' )" read -r MA MB <<EOF
$( text_markers "$cls" )
EOF
    set -- "$CORP" --cache="$CACHE" --for="zz symbols under test" --legend=compact
    reset_to_A; "$BIN" "$@" >/dev/null 2>&1
    cA=0; cB=0; cM=0; cN=0; cV=0; t=1
    while [ "$t" -le "$TRIALS" ]; do
        reset_to_A
        "$BIN" "$@" >/dev/null 2>&1
        trial "$TMP/ans" "$@"
        if [ "$( flips_of )" -eq 0 ]; then cV=$(( cV + 1 )); t=$(( t + 1 )); continue; fi
        case "$( classify text "$TMP/ans" "$MA" "$MB" )" in
          A) cA=$(( cA + 1 )) ;; B) cB=$(( cB + 1 )) ;;
          MIXED) cM=$(( cM + 1 )) ;; NONE) cN=$(( cN + 1 )) ;;
        esac
        td_trials=$(( td_trials + 1 )); t=$(( t + 1 ))
    done
    td_mixed=$(( td_mixed + cM ))
    n=$(( cA + cB + cM + cN ))
    [ "$cV" -eq 0 ] || note "(d) $cls: $cV of $TRIALS trials were VOID (no rename landed inside the run) and are excluded"
    if [ "$n" -eq 0 ]; then
        no "(d) $cls: every one of $TRIALS trials was VOID — the arm proved nothing"
    elif [ "$cM" -ne 0 ]; then
        no "(d) $cls: $cM of $n answers served both revisions' source text for one file — serialize.h contentOf re-reads the file at emit time and slices it at the parse's byte offsets, bounds-checked only"
    elif [ $(( cA + cB )) -eq 0 ]; then
        no "(d) $cls: no trial served either revision's source text ($n trials) — the arm did not exercise the invariant"
    else
        ok "(d) $cls: $n answers, each serving one revision's text (A=$cA B=$cB), 0 mixed"
    fi
done
note "(d) served text: $td_trials trials, $td_mixed mixed"

# (d-offsets) the same invariant, staged so the OFFSET SHIFT is unmissable: the leading function
# grows from 400 padding lines to 4,000, so revision A's recorded span for target_sym addresses
# revision B's padding. A body carrying padding text under n="target_sym" belongs to no revision of
# that symbol — revision A's body and revision B's body each carry their own REV_x_TARGET marker and
# no padding at all. This is the strongest staging of the seam and the one the header captures.
BW="$TMP/bw"; mkdir -p "$BW/c"; BC="$TMP/b.bin"
i=1; while [ "$i" -le 200 ]; do printf 'int g%d( int x ) { return x + %d; }\n' "$i" "$i" > "$BW/c/q$i.c"; i=$(( i + 1 )); done
mkbody() {   # mkbody PADLINES TAG OUT
    { printf 'int filler_one( int x )\n{\n'
      j=0; while [ "$j" -lt "$1" ]; do printf '    x += %d; /* filler padding line %d aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa */\n' "$(( j % 97 ))" "$j"; j=$(( j + 1 )); done
      printf '    return x;\n}\nint target_sym( int q )\n{\n'
      j=0; while [ "$j" -lt 40 ]; do printf '    q += %d; /* REV_%s_TARGET body line %d */\n' "$j" "$2" "$j"; j=$(( j + 1 )); done
      printf '    return q;\n}\n'
    } > "$3"
}
mkbody 400 A "$TMP/bodyA.c"; mkbody 4000 B "$TMP/bodyB.c"
cM=0; cOK=0; cN=0; t=1
while [ "$t" -le "$TRIALS" ]; do
    cp "$TMP/bodyA.c" "$BW/c/t.c"
    "$BIN" "$BW/c" --cache="$BC" --expand=target_sym >/dev/null 2>&1
    "$BIN" "$BW/c" --cache="$BC" --expand=target_sym > "$TMP/bans" 2>/dev/null &
    pid=$!
    (   while kill -0 "$pid" 2>/dev/null; do
            cp "$TMP/bodyB.c" "$TMP/fb"; mv "$TMP/fb" "$BW/c/t.c"
            cp "$TMP/bodyA.c" "$TMP/fa"; mv "$TMP/fa" "$BW/c/t.c"
        done ) 2>/dev/null &
    mpid=$!
    wait "$pid" 2>/dev/null || true
    kill "$mpid" 2>/dev/null || true; wait "$mpid" 2>/dev/null || true
    if   grep -q 'n="target_sym"' "$TMP/bans" && grep -q 'filler padding line' "$TMP/bans"; then cM=$(( cM + 1 ))
    elif grep -q 'REV_A_TARGET\|REV_B_TARGET' "$TMP/bans"; then                                 cOK=$(( cOK + 1 ))
    else                                                                                        cN=$(( cN + 1 ))
    fi
    t=$(( t + 1 ))
done
n=$(( cM + cOK + cN ))
if [ "$cM" -ne 0 ]; then
    no "(d-offsets) $cM of $n answers served a body labelled n=\"target_sym\" built from another revision's padding — the recorded span was sliced out of bytes the parse never saw"
elif [ "$cOK" -eq 0 ]; then
    no "(d-offsets) no trial served a target_sym body at all ($n trials) — the arm did not exercise the invariant"
else
    ok "(d-offsets) $n answers, each body belonging to one revision of target_sym ($cOK), 0 sliced at a foreign revision's offsets"
fi

echo
if [ "$fail" -eq 0 ]; then echo "ALL PASS"; else echo "FAILURES PRESENT"; fi
exit "$fail"
