#!/usr/bin/env bash
# cppqualcheck.sh — gate for §H4: C++ qualified calls extract at ANY
# `::` depth, explicit-template-argument calls extract at all, cast keywords extract NEVER, and the widened
# edges stay canonically PRECISE — with the one genuinely ambiguous spelling DISCLOSED rather than guessed.
#
# Before this fix a plainly written, single-target, statically resolvable call produced NO REFERENCE AT ALL
# when it was spelled with two or more `::` segments, or with explicit template arguments. The drop happened
# at EXTRACTION, before resolution, so `ambiguous=`/`unresolved=` — the tool's own published call-graph
# completeness gauges — could not move: the reader had no signal whatsoever. --uses/--callers/--edit-check
# silently under-reported on ripwire's own CLI<->MCP seam.
#
# §11 (added 2026-08-15) carries the DEFINITION half of the same grammar recursion: an out-of-line
# definition written with two or more qualifier segments was dropped by the mirror-image defect in the
# definition pattern, just as silently. Read its own section header for that round's evidence.
#
# §12 (added 2026-09-16) carries the MEMBER half of the explicit-template-argument drop: `r.f<T>( x )`,
# `p->f<T>( x )` and `x.template f<T>()` minted no reference, and the `template` disambiguator corrupted the
# name or qualifier of the qualified form. Read its own section header for that round's evidence.
#
# FOUR CORPORA. test/cppqualfix/ proves each CALL SPELLING extracts and resolves; every name in it has
# exactly one definition, so those arms cannot prove the re-split chose the RIGHT def. test/cppqualdecoyfix/
# (§8) gives each name a same-final-name DECOY in another scope, so a wrong qualifier binds provably wrong.
# test/cppqualdeffix/ (§11) is the definition-side corpus, with its own same-final-name decoy.
# test/cppqualtmplfix/ (§12) is the member-template corpus, with receiver, arity and qualifier decoys.
#
# EVERY expected count below is a LITERAL, read by hand off the fixtures (plan §7 trap 1: a gate that derives
# its expected number the way the code does cannot catch the derivation). Each fixture's header comment maps
# each spelling to the mechanism it proves.
#
# RED-FIRST (recorded 2026-07-31; three reference binaries, each pinned to what it proves):
#   vs build/ripwire_base (pre-§H4): 28 of the 49 checks fail —
#     fixture header edges=3 ambiguous=0   (now 11 / 1)
#     --uses: targetFn 0, make 0, get 0, pick 0, freeTmpl 0, scopedTmpl 0, Widget 0   (now 1/1/2/1/1/1/1)
#     repo root: --uses=selectBaseline 1, --callers=writeTally 0, --uses=writeTally 0, --uses=readWholeFile 1
#     --edit-check arity change on a 3-segment cross-file caller: callers="1"  (now "2", both incompatible)
#   vs build/ripwire_prefixup (§H4 as first shipped): the three §8 `>`-family arms fail — qualified
#     operator> / operator>> / operator>= bound the OUTER decoys at :65/:66/:67 instead of :76/:77/:78.
#   vs asan/ripwire_prefixup: §9's --from-trace arm exits 134 (sanitizer abort). The PLAIN build is silent
#     on that wrap, so §9 only carries evidence when RIPWIRE_BIN points at a G1 binary.
#   All 49 PASS against the fixed binary, plain AND asan (65 with §11's definition arm, added later).
#   (The four cast arms and the two most-vexing-parse arms pass on every binary by construction — they are
#   regression guards for a future round, not evidence of this one.)
#
# Usage:  RIPWIRE_BIN=build/ripwire bash test/cppqualcheck.sh   |   bash test/cppqualcheck.sh asan/ripwire
# Exits non-zero on any failure; prints PASS/FAIL per check, ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"      # BOTH seams: positional arg and RIPWIRE_BIN=
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # absolute BEFORE we cd away
PROBE="$( dirname "$BIN" )/ripwire_probe"
FIX="$ROOT/test/cppqualfix"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
[ -d "$FIX" ] || { echo "no test/cppqualfix dir — fixture missing"; exit 2; }
cd "$ROOT"

# BINARY FLAVOUR, detected once (§9 reads it too). Three independent signs, any one is enough:
#   (1) UNDEFINED symbols: a -fsanitize=integer build imports __ubsan_handle_* from the runtime and an ASan build
#       __asan_report_*; a plain one imports none. This is how a macOS (dynamic-runtime) build is recognised.
#   (2) the runtime's own symbol names INSIDE the binary: Linux clang links the sanitizer runtime STATICALLY, so
#       there the same symbols are DEFINED and `nm -u` lists none of them — (1) alone read the Linux ASan CI binary
#       as "plain" (every ubuntu asan log printed `flavour=plain alarm=30s`), which silently kept the 30 s plain
#       alarm on a sanitizer binary whose one cold repo-root call costs ~22-30 s (issue #421: two TIMEOUTs).
#   (3) the runtime answering ASAN_OPTIONS=help=1 (the probe abicheck.sh uses) — survives a stripped binary.
# A binary none of the three recognises stays plain (or UNKNOWN without nm and strings): it is never guessed up.
BINFLAV="unknown"
if command -v nm >/dev/null 2>&1; then
    nm -u "$BIN" 2>/dev/null | grep -qE '__ubsan_handle|__asan_report' && BINFLAV="sanitizer" || BINFLAV="plain"
elif command -v strings >/dev/null 2>&1; then
    strings -a "$BIN" 2>/dev/null | grep -q '__asan_annotation' && BINFLAV="sanitizer" || BINFLAV="plain"
fi
if [ "$BINFLAV" != sanitizer ]; then
    if LC_ALL=C grep -q -a -E '__asan_init|__asan_report_load|__ubsan_handle_' "$BIN" 2>/dev/null \
        || ASAN_OPTIONS=help=1 "$BIN" --version 2>&1 | grep -q 'AddressSanitizer'; then
        BINFLAV="sanitizer"
    fi
fi

# PER-CALL BUDGET. Every call runs under a perl alarm so a hang fails the gate instead of the CI job. 30 s for a
# plain binary; 90 s for a sanitizer one, which runs ~3-4x slower locally and slower still on a shared CI runner
# (CI measured 22-30 s for ONE cold repo-root call on BOTH asan legs, so a 30 s budget was a coin toss there).
# The alarm is a HANG guard, not a speed gate: 90 s is 3x the worst measured ASan call, and a 10x slowdown of that
# call (220-300 s) or a true hang still trips it; the plain build keeps 30 s (its call costs ~6-9 s on a loaded Mac).
ALARM=30
[ "$BINFLAV" = sanitizer ] && ALARM=90
# THE COLD REPO-ROOT PARSE FOLLOWS THE HARNESS SCALE (CI-FLAKES, 2026-10-27). The first call of each verb at the repo root
# parses all ~4,400 tracked files cold; it is CPU-bound and splits the cores with whatever else the shard runs. Measured on
# a 10-core Mac with a plain build: 3.8 s alone, 11.7 s next to 3 more cold parses, 28.7 s next to 7 (linear in the load) —
# and a CI runner has 3-4 cores with `-j 3` gates sharing them, which is the "3-8x multiplier" test/pargates.py already
# declares and passes down as --budget-scale. macOS Release shard 3 crossed the 30 s alarm on that first call on most
# runs of 2026-10-26 (CI runs 40380040283, 40417160699, 40382636401, 40388958004: both --uses=selectBaseline and
# --uses=readWholeFile timed out, the killed parse writing no cache for the second to reuse). The harness exports that
# factor as PARGATES_BUDGET_SCALE; a COLD repo-root call gets ALARM x it (never less than ALARM: a stray 0.5 or a word
# does not shrink the guard), a WARM call (cache file present: ~1 s alone) keeps ALARM, and a hang still trips either.
# A local run has no harness, so the scale is 1 and nothing changes there.
SCALE="${PARGATES_BUDGET_SCALE:-1}"
COLDALARM="$( awk -v a="$ALARM" -v s="$SCALE" 'BEGIN { if( s !~ /^[0-9]+([.][0-9]+)?$/ || s + 0 < 1 ) s = 1; v = a * s; printf "%d", ( v == int( v ) ) ? v : int( v ) + 1 }' )"
case "$COLDALARM" in ''|*[!0-9]*) COLDALARM="$ALARM";; esac
echo "cppqualcheck: BIN=$BIN  CORPUS=test/cppqualfix + repo root  flavour=$BINFLAV  alarm=${ALARM}s per call (cold repo-root parse: ${COLDALARM}s, harness scale ${SCALE})"

# A call that is KILLED or FAILS prints nothing on stdout, and an empty output reads as a count of '' — which
# used to surface as "expected 32", a wrong-answer verdict for what was a timeout (CHECKLIST 14). So `run`
# keeps the call's exit status: any non-zero rc prints its own FAIL line naming the call — TIMEOUT for 142
# (SIGALRM), ERROR otherwise — on fd 3 (the gate's real stdout, since `run` is nearly always inside a $( )),
# drops a marker the end-of-gate verdict reads (a subshell cannot set $fail), and returns the rc.
exec 3>&1
RUNFAILED="$( mktemp )"; rm -f "$RUNFAILED"     # a NAME only; the file exists iff some call failed
run(){
    local rc
    perl -e 'alarm shift; exec @ARGV' "$ALARM" "$BIN" "$@" 2>/dev/null; rc=$?
    [ "$rc" = 0 ] && return 0
    if [ "$rc" = 142 ]; then
        printf '  FAIL  TIMEOUT (rc=142, alarm %ss): ripwire %s\n' "$ALARM" "$*" >&3
    else
        printf '  FAIL  ERROR (rc=%s): ripwire %s\n' "$rc" "$*" >&3
    fi
    : >"$RUNFAILED"
    return "$rc"
}
cnt(){ printf '%s' "$1" | grep -oE 'count="[0-9]+"' | head -1 | tr -dc 0-9; }

# expect the `count="N"` of a fixture verb to equal a literal
expect(){   # $1 verb  $2 sym  $3 want  $4 prose
    local out; out="$( run "$FIX" "--$1=$2" --no-cache )"
    local got; got="$( cnt "$out" )"
    [ "${got:-REFUSED}" = "$3" ] && ok "--$1=$2 count=$3 — $4" \
        || no "--$1=$2 expected count=$3, got '${got:-REFUSED}' — $4"
}

MAP="$( run "$FIX" --no-cache )"

# ── §1 per-SPELLING extraction + resolution (one call site per spelling; see the fixture header) ────────
expect uses    twoSeg     1 "2-segment control (a::twoSeg) — the shape the REPLACED pattern bound, still bound once"
expect uses    targetFn   1 "3 segments (a::b::targetFn) — bound NOTHING before the widening"
expect uses    make       1 "4 segments (a::b::Widget::make)"
expect uses    globalFn   1 "leading :: with no scope field (::globalFn)"
expect uses    get        2 "templated scope (a::b::Box<int>::get AND a::b::Box<a::b::Tag>::get)"
expect uses    freeTmpl   1 "explicit template arguments (freeTmpl<int>)"
expect uses    scopedTmpl 1 "template_function UNDER a qualified_identifier (a::scopedTmpl<int>)"
expect uses    Widget     1 "qualified constructor (a::b::Widget()) — a call ref named for the CLASS"
expect uses    ping       1 "member call on the ctor temporary — unaffected control"
expect callers targetFn   1 "3-segment call names its caller"
expect callers make       1 "4-segment call names its caller"
expect callers get        1 "both templated-scope sites collapse to ONE caller (edges are distinct pairs)"
expect callers freeTmpl   1 "explicit-template-arg call names its caller"

# ── §2 PRECISION: the trap spelling must land on Box::get, never on the CLASS Box ───────────────────────
# `finalSegment()` truncates at the FIRST '<', so running it on the widened capture would name
# `b::Box<int>::get` as `Box` and spray an edge onto the Box CLASS DEF — a plausible, wrong graph. The
# re-split (last TOP-LEVEL `::`, template args stripped from the scope half) is what prevents it.
CALLEES="$( run "$FIX" --callees=callerQualified --no-cache )"
printf '%s' "$CALLEES" | grep -q 'n="Box::get"' \
    && ok "templated-scope call resolves to the METHOD get" \
    || no "templated-scope call did not resolve to get: $CALLEES"
printf '%s' "$CALLEES" | grep -q 'n="Box"' \
    && no "WRONG GRAPH: callerQualified has an edge to the CLASS Box — finalSegment ran before the re-split" \
    || ok "no edge to the class Box (the first-'<' truncation trap is closed)"
[ "$( cnt "$CALLEES" )" = 7 ] \
    && ok "--callees=callerQualified count=7 (globalFn twoSeg targetFn pick pick make get)" \
    || no "--callees=callerQualified expected 7, got '$( cnt "$CALLEES" )': $CALLEES"

# ── §3 AMBIGUITY IS DISCLOSED, never silently resolved ─────────────────────────────────────────────────
# `a::b::pick( 1 )` has TWO defs of equal arity in the SAME immediate scope, so the arity prune cannot split
# them. New edges must land in `ambiguous=` and carry per-row `amb=` exactly like every other name-based
# edge — if a widened edge bypassed the accounting, the fix would have swapped a silent UNDER-count for a
# silent OVER-count, which is worse. This arm uses a SAME-immediate-scope pair because a different-scope
# pair is separated by the canonical qualifier and so would never reach the ambiguity path at all.
# That is NOT the claim "different-scope pairs resolve precisely" — §8's decoy fixture exists because for
# the `>`-family operator names they did NOT, and the mis-binding was silent (ambiguous=0, no amb=).
# symbols=22 since kParserVer 111 (test/narrowcheck.sh arms 52-60): qual.cpp:136's `std::lock_guard<std::mutex> g( … );` is a
# block-scope direct-initialized local and no longer mints a function symbol `g` — the only symbol that moved (was 23).
printf '%s' "$MAP" | grep -qE 'files=1 symbols=22 edges=11 shown=22 est_tokens=[0-9]+ ambiguous=1 unresolved=0' \
    && ok "fixture header: edges=11 ambiguous=1 unresolved=0 (was edges=3 ambiguous=0)" \
    || no "fixture header wrong: $( printf '%s' "$MAP" | grep -oE 'files=1 [^-]*' | head -1 )"
printf '%s' "$MAP" | grep -q '<s t="fn" n="callerQualified" amb="1"' \
    && ok "callerQualified carries amb=\"1\" — the pick pair, disclosed per-row" \
    || no "callerQualified is missing its amb=\"1\" row attribute"
# C1 (Round C lane B): the split arms now carry the per-EDGE disclosure prov="split", so the row is
# `<c n="pick" prov="split"/>`. The count assertion matches the OPEN TAG rather than a closed literal, and a
# second assertion pins the marker itself — the split is the thing this arm is about, and until now the gate
# could only see that two edges existed, not that the tool admitted which ones were the guess.
[ "$( printf '%s' "$MAP" | grep -oE '<c n="pick"[^>]*/>' | wc -l | tr -d ' ' )" = 2 ] \
    && ok "the ambiguous call splits onto BOTH pick defs (2 rows), never picks one" \
    || no "the ambiguous call did not split onto both pick defs"
# RE-PIN 2026-12-23 (#672): a split arm now says how good the guess was, conf= beside prov="split". Both pick defs are in the
# caller's own file and the call has two arms, so each reads 1.0 / 2 = 0.5 (test/splitconfcheck.sh holds the formula).
[ "$( printf '%s' "$MAP" | grep -oE '<c n="pick" prov="split" conf="0.5"/>' | wc -l | tr -d ' ' )" = 2 ] \
    && ok "both pick edges carry prov=\"split\" — the guess names its own edges, not just its symbol" \
    || no "the split arms are not marked prov=\"split\" (amb= says the symbol guessed, nothing says which edge)"
# and the canonical sites did NOT become ambiguous: exactly ONE ambiguous call in the whole fixture.
printf '%s' "$MAP" | grep -qE '<s t="fn" n="callerTemplated"( |>)' \
    && ! printf '%s' "$MAP" | grep -q 'n="callerTemplated" amb=' \
    && ok "PRECISE: callerTemplated carries no amb= (canonical keying held for the template forms)" \
    || no "callerTemplated unexpectedly ambiguous — canonical keying broke"
printf '%s' "$MAP" | grep -q 'n="callerCtor" amb=' \
    && no "callerCtor unexpectedly ambiguous" \
    || ok "PRECISE: callerCtor carries no amb="

# ── §4 CAST KEYWORDS MINT ZERO REFERENCES ──────────────────────────────────────────────────────────────
# tree-sitter-cpp parses `static_cast<T>( x )` as call_expression function: (template_function name:
# (identifier)) — the SAME node shape as a real explicit-template-argument call. Query predicates cannot
# exclude them (passesPredicates is wired into --match/--lint only, never the tags pass — measured), so the
# exclusion lives at capture time in ingest.cpp. Asserted PRE-resolution via the probe, because a cast ref
# resolves to nothing and would otherwise vanish silently while still inflating every extraction count.
if [ -x "$PROBE" ]; then
    CASTREFS="$( perl -e 'alarm shift; exec @ARGV' "$ALARM" "$PROBE" "$FIX" 2>/dev/null | grep -A1 'callerCasts' | grep 'calls:' )"
    # VACUITY GUARD (L-6). "does not contain a cast keyword" is satisfied by the EMPTY STRING, so if the
    # probe's output format ever shifts under this grep the arm would pass while testing nothing. Assert the
    # POSITIVE first: callerCasts' four cast operands and its parameters are real refs that must be present.
    if printf '%s' "$CASTREFS" | grep -q 'opaque' && printf '%s' "$CASTREFS" | grep -q 'base' \
       && printf '%s' "$CASTREFS" | grep -q 'c1'; then
        ok "probe output for callerCasts is non-vacuous (control refs opaque/base/c1 present)"
        printf '%s' "$CASTREFS" | grep -qE 'static_cast|reinterpret_cast|const_cast|dynamic_cast' \
            && no "cast keywords minted references: $CASTREFS" \
            || ok "callerCasts extracts ZERO cast references (probe, pre-resolution): $CASTREFS"
    else
        no "probe output for callerCasts is EMPTY or unrecognised — the cast arm would pass vacuously. Got: '$CASTREFS'"
    fi
else
    echo "  SKIP  ripwire_probe not built at $PROBE — cast arm is --uses-only"
fi
for kw in static_cast reinterpret_cast const_cast dynamic_cast; do
    RC="$( perl -e 'alarm shift; exec @ARGV' "$ALARM" "$BIN" "$FIX" --uses="$kw" --no-cache >/dev/null 2>&1; echo $? )"
    [ "$RC" = 1 ] && ok "--uses=$kw refuses (no def, no use-sites) — the cast flood stayed out" \
        || no "--uses=$kw expected refusal (exit 1), got exit $RC"
done

# ── §5 MOST-VEXING-PARSE: a permanent, pinned ZERO ──────────────────────────────────────────────────────
# `std::lock_guard<std::mutex> g( a::b::mutexFn() );` contains NO call_expression at all — the whole line
# parses as a declaration with a function_declarator. No query widening can recover it (this is why the
# repo's own --callers=headSnapshotIngestMutex is still 0). The literal 0 is pinned so a later round cannot
# "fix" it by inventing an edge from a shape the grammar never produced.
expect uses    mutexFn 0 "most-vexing-parse: unfixable by any query widening, pinned at literal 0"
expect callers mutexFn 0 "most-vexing-parse: no caller, by construction"

# ── §6 REPO-ROOT RECOVERY — the seams the defect was found on ───────────────────────────────────────────
# ONE WARM CACHE PER VERB for the repo-root arms (§6 and §12f). Each was a separate --no-cache call, i.e. a full
# cold parse of the whole repo per arm — the cost that crossed the per-call alarm on the macOS ASan runner. None
# of these arms is ABOUT cold extraction (each pins what the resolver answers on the tree), so they share a
# per-run temp dir (CHECKLIST 12): the first call of a verb parses cold and writes its cache, the rest read it
# warm. ONE FILE PER VERB, not one in all: --uses reads the RICH artifact and --callers the lean one (doctor's
# rich_verbs=), and a single --cache= file handed to both is rewritten — a cold parse — on every switch
# (measured: 2.1 s cold, 0.5 s warm, back to 1.7 s cold on the next --callers). So two cold parses, four warm.
# The fixture arms keep --no-cache. The dir is removed on exit (the EXIT trap below and §7/§9's).
RCDIR="$( mktemp -d )"; trap 'rm -rf "$RCDIR"' EXIT
# rrun VAR --VERB=SYM… — one repo-root call on that verb's cache: stdout into VAR, returns the call's own rc
# (non-zero has already printed its TIMEOUT/ERROR line). An arm compares a count only when the call succeeded.
rrun(){
    local __out __rc __verb="${2%%=*}" __cache __budget="$ALARM" __cold=0 __t0
    __cache="$RCDIR/${__verb#--}.cache"
    [ -e "$__cache" ] || { __cold=1; __budget="$COLDALARM"; }   # no cache file yet: this call parses the whole tree cold
    __t0="$( date +%s )"
    __out="$( ALARM="$__budget" run . "${@:2}" --cache="$__cache" )"; __rc=$?
    [ "$__cold" = 1 ] && printf '  ..    cold repo-root parse (%s): rc=%s in %ss of its %ss budget\n' "$2" "$__rc" "$(( $( date +%s ) - __t0 ))" "$__budget"
    printf -v "$1" '%s' "$__out"
    return "$__rc"
}
# Literals from the W1-MEASURE census. These are the
# flagship "did I break a caller?" sites: selectBaseline's second caller is a hard compile error under an
# arity change and was never named; writeTally had a def and two call sites and reported ZERO callers.
# DERIVED, NOT PINNED (2026-11-12, B43 PINNED-SELF-COUNTS). The repo-root --uses counts below were literals re-pinned on
# every lane that added a call site (readWholeFile 4 -> 60 over 40 re-pins, the history below). Each is now compared with
# test/lib/sitecount.py's lexical count of the same name over src/ (calls outside comments and literals, the definition
# excluded): a new call site moves both sides and stays green, a resolver regression moves only ripwire's side and reds.
# (§6-self) proves the derivation is live on a fixture first -- a derivation that counts nothing would make every arm vacuous.
derive(){ python3 "$ROOT/test/lib/sitecount.py" "$1" "$2" 2>/dev/null | cut -d' ' -f1; }
SCX="$( mktemp -d )"; mkdir -p "$SCX/src"
printf '%s\n' 'inline int fooRead( const char* p ) { return p != nullptr; }' 'int a() { return fooRead( "x" ); } // fooRead( "c" )' \
    'int b() { return detail::fooRead( "fooRead(" ) + fooRead<int>( nullptr ); }' \
    'inline int fooRead( int ) noexcept( true ) { return 0; }' 'const char* rs = R"-( " fooRead( 1 ) " )-";' \
    'int c0() { return/**/fooRead( 2 ); }' >"$SCX/src/a.h"
sc0="$( derive "$SCX" fooRead )"
printf '%s\n' 'int c() { return fooRead( "y" ); }' >"$SCX/src/b.cpp"
sc1="$( derive "$SCX" fooRead )"
rm -f "$SCX/src/b.cpp"; printf '%s\n' 'inline int fooRead( const char* p ) { return 0; }' >"$SCX/src/a.h"
sc2="$( derive "$SCX" fooRead )"; rm -rf "$SCX"
if [ "$sc0" = 4 ] && [ "$sc1" = 5 ] && [ "$sc2" = 0 ]; then
    ok "(§6-self) sitecount derives 4 calls on the fixture (comments, literals incl. a R\"-( )-\" raw string, and definitions incl. noexcept( true ) excluded; return/**/f( ) counted), 5 after +1 site, 0 after the drop"
else
    no "(§6-self) sitecount on the fixture: expected 4 / 5 / 0 calls, got '$sc0' / '$sc1' / '$sc2' -- the derived pins below are not live"
fi
# pin_derived LABEL VAR NAME [EXTRA-GREP] -- ripwire's count must equal the derivation, and the derivation must be >= 1.
pin_derived(){
    local got want; got="$( cnt "${!2}" )"; want="$( derive "$ROOT" "$3" )"
    if ! [ "${want:-0}" -ge 1 ] 2>/dev/null; then no "repo: $1 -- sitecount derived '${want}' call sites of $3 (expected >= 1; the derivation went blind)"
    elif [ "$got" != "$want" ]; then no "repo: $1 expected the derived $want, got '$got' -- ripwire's resolver and test/lib/sitecount.py disagree on $3's call sites"
    elif [ -n "${4:-}" ] && ! printf '%s' "${!2}" | grep -q "${4:-}"; then no "repo: $1 count=$got but does not name ${4:-}"
    else ok "repo: $1 count=$got = sitecount's derivation${4:+, names ${4:-}}"; fi
}
rrun US --uses=selectBaseline && pin_derived "--uses=selectBaseline (incl. the mcpverbs.h qualified caller; was 1)" US selectBaseline 'mcpverbs.h'
# 4 -> 5 when src/readability.h adopted docparse::detail::readWholeFile as the canonical whole-file read
# (the feat/readability-lens round); 5 -> 6 when src/renamemine.h adopted the same one (feat/naming-calibration);
# 6 -> 7 when src/commentcoherence.h adopted the same one (feat/comment-coherence);
# 22 -> 23 when src/lexical.h adopted the same one (the 2026-09-10 string-perf round: lexicalScanText read
# every file through ifstream + ostringstream << rdbuf() + str(), two copies, on the BM25 scan path);
# 23 -> 24 when src/quality.h's error-masking confirm read a block's RAW bytes through it (CodeRabbit on
# #127: a flattened block loses the newline that ends a // comment, so comment-only had to be confirmed raw).
# 24 -> 27 for #229: spellUncached reads the Python test source; pytestConfigAt reads pyproject.toml and
# setup.cfg through the same helper. All three qualified call sites were checked in --uses output.
# The literal counts REAL call sites, so it moves when a real call site is
# added; what it pins is that the qualified `docparse::detail::` spelling still RESOLVES, which is the defect
# this arm was written for. Bumping it is correct; changing it to a >= would retire the arm.
# 7 -> 9 2026-08-08: docTextViaBridgeCache (ingest.cpp) reads the doc bytes for its content-hash key and
# reads the cached blob back through the same canonical helper — both sites re-read before this re-pin.
# 9 -> 10 2026-08-15 (G3, report-ugrep §F2): grepApplyBooleanTerms' own ensureFileLoaded (search.h) re-reads
# a candidate file's bytes to test --and=/--not= terms — a THIRD search.h call site alongside grepEnrich's.
# 10 -> 11 2026-08-17 (§R-J, Wave-2 harvest): grepCollectAux (search.h) reads each unsupported-ext/
# text-looking candidate's bytes to scan it for the pattern — a FOURTH search.h call site.
# 11 -> 13 2026-08-24 (R1 identity round): TWO hand-rolled copies of this read retired in one lane.
# quality.h's per-file body walk was extracted to forEachSymbolBody (the R1 content-id index had copied it,
# and --quality-delta flagged the pair as a 495-token clone on the very run that added it), and
# mergescout.h's injectFileLevelFallback had a third copy of the same fopen/fseek/fread/fclose block. Both
# now call the canonical helper; both were re-read first to confirm the degrade is byte-identical (short
# read or ftell failure -> cleared buffer -> the file contributes nothing, silently).
# 13 -> 15 2026-08-28: the registered shell-gate index reads regression.sh and each registered gate through
# the same bounded helper, adding one site in registeredShellTokens and one in addRegisteredShellGate.
# 15 -> 17 2026-08-29 (merged round): TWO lanes each added one caller of the canonical whole-file read.
# (a) readRegisterMacrosConfig reads the new .ripwire_config sidecar through the
# same canonical helper rather than re-rolling its own fopen/fread.
# (b) cloneidiom.h's classifyCloneGroupIdioms reads each clone MEMBER's file through the
# same helper rather than re-rolling the fopen/fseek/fread block findClones carries — the fourth copy this
# arm exists to keep from being written.
# 17 -> 18 2026-08-30 (lane/at-seed): graph.h's resolveAtSeed reads the seed file's bytes through the
# same canonical helper to derive the seed line's byte range — the line-seeded selector's one file read.
# 18 -> 19 2026-09-04 (capture-audit lane L1, f97616d, H10): verbs_quality.h's ackNothingToAccept reads the
# on-disk ack ledger through the same canonical helper to decide whether the rendered ledger already equals its
# bytes (the idempotent-ack path). Measured 19 with BOTH the ec5e3c3 binary and the merged one on this tree —
# a corpus fact, not a resolver change.
# 19 -> 22 2026-09-09 (harvest githarden): githarden.h's local-config pre-scan reads the `.git` gitdir FILE, the
# gitdir's `commondir`, and each config candidate through the same canonical helper — three sites for one probe,
# rather than a fourth fopen/fread of its own.
# 24 -> 21 2026-09-16 (lane/git-and-tempfile-hardening): githarden.h's three local-config pre-scan reads
# (the `.git` gitdir file, commondir, each config candidate) moved to pathguard's non-blocking,
# regular-file-only read, retiring the three sites the 19 -> 22 step added.
# 21 -> 19 2026-09-17 (crash lane, #249, merged over the step above): the two fixed-name readers LEFT the canonical
# whole-file read for its regular-file-only sibling docparse::detail::readRegularFile, because a FIFO or a device link
# at the name hung the blocking open — quality.h's readRegisterMacrosConfig (.ripwire_config) and verbs_quality.h's
# ackNothingToAccept (the acks ledger). Disjoint from the three githarden.h sites; re-derived on the merged tree
# (20 grep lines = 19 call sites + the definition, and --uses answers 19).
# 19 -> 22: Python runner evidence reads source, pyproject.toml and setup.cfg (#229).
# 22 -> 23 2026-09-17 (#279 --lsp, @mpapis, on integration/train-4): src/lsp.h's hover reads the whole file through the
# same canonical detail::readWholeFile helper rather than growing another fopen/fread.
# 23 -> 24 2026-09-24 (train 18, lane/test-gate-tsjs): src/jsrunner.h's nearestPackageJson reads package.json through
# the same canonical detail::readWholeFile helper (measured: the one new <u> row in --uses=readWholeFile on the merged
# tree; main 60b65f02 has 23, the lane tip 7bf48500 already had 24).
# 24 -> 25 2026-09-25 (train 20, lane/nodetest-runner-60, #60): src/testmap.h's resolveJsVerb reads a TS/JS test
# file's own bytes through the same canonical helper, to check them for a node:test import/require when
# package.json evidence decided nothing — one new call site, same helper, no new fopen/fread.
# 25 -> 26 2026-09-25 (fix round, rv-nodetest-runner-60): resolveJsVerb's OTHER branch — an explicit
# scripts.test: "node --test" — now also reads the test file's own bytes (through the same helper), because
# jsrunner::nodeTestVerb needs them too (F2's relative-import-resolvability check applies whichever path
# decided NodeTest, not only the import-fallback path) — one new call site, same helper, no new fopen/fread.
# 26 -> 27 2026-09-26 (lane/train20-cr-followups, C9): jsrunner::tsModuleGraphLoadable reads each local TypeScript
# module a node:test file reaches through the same canonical helper, to check its specifiers and syntax — one new
# call site, same helper, no new fopen/fread.
# 27 -> 29 2026-09-28 (lane/honesty-cuts-066): --pack-top-n's packSource now reads each served file through the canonical
# helper instead of its own fopen/fread loop (crashsweepcheck's registry row for it is gone), and --mentions' residue
# count (mention.h countUnbacktickedDocFiles) reads the markdown files through it — two new call sites, same helper.
# 29 -> 30 (same lane, review round): BuiltinMethodGate::namedBeyondDefinition reads a Python file that defines a class
# to find an annotation naming it — one new call site, same helper.
# 30 -> 31 (lane/fe-a-false-edges): FE-A's Go module census (graph.h collectGoModules) reads each go.mod above a Go file
# through the canonical helper — one new call site, same helper.
# 31 -> 32 (lane/cr-qd-kinds-068): quality.h defectSitesOf reads each C++ / Python / Bash test-script file for the
# defect-shape scanners through the canonical helper — one new call site, same helper.
# 32 -> 35 (lane/fc2-lego-extparent fix 1 + fix 2): cargoCrateNames and pythonRootPackageImports read each Cargo.toml / the root
# pyproject.toml through the canonical helper (two call sites, fix 1), and rustFileAlias (called by rustOutsideUses) reads a .rs file to find its
# `extern crate … as` / `use … as` crate aliases (one more, fix 2) — three new call sites, same helper.
# 35 -> 36 (lane/ep-manifest): findGroupConsumers reads each indexed .py file once for the entry-point group literals.
# 36 -> 37 (lane/qn-input, train 37b): the written-spelling seed tier (graph.h resolveAllByWrittenSpelling) reads a C/C++ candidate's
# source through the canonical helper to read its namespace and class chain — one new call site, same helper.
# 37 -> 38 (lane/testonly-dead, D1): --dead-code's test-only name vetting (verbs_quality.h dropTestOnlySpelledInLibrary) reads each
# non-test code file once through the canonical helper — one new call site, same helper, no new fopen/fread.
# 38 -> 39 2026-10-28 (train 41, lane/upward-2hop): the ranked caller hop's seed choice (forcallerhop.h ForRankedSources::of)
# reads a candidate's file once through the canonical helper to find its message literal — one new call site, same helper
# (measured: the one new <u> row at src/forcallerhop.h:322 on the composed tree; main 12056c16 answers 38).
# 39 -> 41 2026-10-29 (lane/alias-import): the re-export hop rows (forreexport.h) read two kinds of file through the canonical helper — a
# crate's Cargo.toml (buildRustCrates, once per manifest) and a statement's source file (Sources::of, once per file, memoised, for the
# `pub` check and the row's line). Two new call sites, same helper, no new fopen/fread.
# 41 -> 44 2026-10-30 (train 42b, composition of lane/alias-import and lane/mf1-lit): the literal block (forliteral.h) reads the
# shown sites' files through the same helper at three sites (the docstring/tier read, the owner body, the context rows). No new fopen.
# 44 -> 45 2026-10-30 (train 43a, composition of lane/for-file-anchor over train 42b): src/forfilepage.h loadFileText reads the named
# file's whole text (the page's top-level lines) through the same canonical helper — one new call site, same helper
# (the lane's own step was 39 -> 40, CI run 41021256300 answered 40 at fa51be6b).
# 45 -> 46 2026-11-01 (lane/unused-in-file fix round 1): src/forunused.h reads every file its scan touches (indexed files, unindexed text files,
# manifests) through ONE helper, readText; the round first made four new call sites (49), the helper is the one that remains. No new fopen.
# 46 -> 47 2026-11-02 (lane/docs-rest): ingest_crawl.h SphinxTxtRoots::readConf reads a Sphinx conf.py, bounded by
# kMaxSphinxConfBytes, through the same helper — one new call site.
# 47 -> 53 2026-11-03 (lane/edge-prelude-veto, merged over main 6bae81c6): graph.h's Rust macro-scope and prelude-veto reads, six
# call sites, each memoised: rustManifestRoots reads each Cargo.toml once per build (cache.rootsRead); rustMacroScopeOf reads a
# shared-directory root and each parent module file once per macro file (cache.scopes); isProcMacro and preludeBinding read a
# candidate's file once per candidate (procMacroMemo, preludeBindMemo); useNames reads a caller file once (rustUseText). Measured:
# the six new <u> rows at src/graph.h:7249/7387/7423/10513/10523/11264 on the merged tree (53); main pins 47. No new fopen.
# 53 -> 54 2026-11-06 (lane/forliteral-3): src/forliteral.h lit_detail::OneFileText::of (line 3199, measured: the one new <u> row on this lane's tree)
# reads a flag row's file for the FLAG-SHAPE-LIT default and constant-write scan (flagDefaultOfRows / constantWritesOf / ownerTypeOf / writeNamesOwner).
# Bounded and memoised: the scan stops at kForFlagWriteHits hits and the helper keeps one file's text at a time (re-read only when the file id changes);
# it runs for the flag shape only. One new call site, same helper, no new fopen/fread.
# 53 -> 55 2026-11-06 (lane/exemplar-e1, EXEMPLAR): src/exemplarfamily.h reads files through the canonical helper at two new call sites
# (the two new <u> rows at src/exemplarfamily.h:479/1386 on this lane's tree; main pins 53). :479 is FamilyFileText::text, a one-slot
# memo — each file is read once per scan, in symbol-id order, for a symbol's signature-to-end bytes; :1386 is exemplarTouchList, one read
# per indexed file for the touch-share scan, skipping test/doc paths first and dropping a file over kDefaultMaxFileBytes or a generated
# one after the read (bounded by that drop, not memoised across calls). No new fopen/fread. #560 (FORLITERAL-3) also moves this pin (54).
# 54/55 -> 56 2026-11-07 (merge of origin/main into lane/exemplar-e1): both lanes' new call sites, 53 + 1 (forliteral.h) + 2 (exemplarfamily.h).
# 56 -> 57 2026-11-07 (lane/reg-reader over main 87ede40d3): src/forliteral.h lit_detail::tableReadersOf (measured: the one new <u> row) reads the subscript
# row's file and at most kForTableReaderFiles (16) caller files, once each, only when a subscript row is shown and the answer names its table. No new fopen.
# 57 -> 58 2026-11-08 (lane/exemplar-e3a, E3a TOUCH-LIST): src/exemplarfamily.h's into= holder read (the one new call site, the holder's file read once
# per answer, only when the family block resolves an into= holder) uses the same canonical detail::readWholeFile helper. No new fopen.
# 58 -> 60 2026-11-08 (lane/docs-units, DOCS-UNITS, measured after merging main at fc0e35967: the two new <u> rows): a document's bytes are read
# through the canonical helper in src/ingest_docpass.h docTextOfDoc (an HTML page's bytes, read once in the doc post-pass) and src/recall.h
# recallDocText (a document with no extracted text, read for its section offsets). No new fopen/fread. #571 stacks on this pin.
# 60 -> 63 2026-11-11 (lane/import-spelling, IMPORT-SPELLING, measured after merging main at ea25a7888: the three new <u> rows, all in
# src/forimportspec.h): resolveWebSpec reads each in-tree package.json whose text may name the spelled package (an unreadable one is
# counted, never read as empty), and walkImportSpec reads a state's file once (textOf, memoised) and a Python module's file once
# (pyCache). Only when a --for task spells an import. No new fopen/fread.
# 63 -> DERIVED 2026-11-12 (B43): the count is test/lib/sitecount.py's, see (§6-self) above; no further re-pins.
# lane/manifest-row (#565, merged with main 2026-11-17): src/formanifest.h retargetCfgTouchLines adds one <u> row (a touch row's file read
# only when that row's line is a cfg-use line, once per such row); the derived pin counts it. Same canonical helper, no new fopen/fread.
rrun RW --uses=readWholeFile && pin_derived "--uses=readWholeFile (docparse::detail:: -- a seam the audit's rw::-anchored grep missed)" RW readWholeFile
rrun WC --callers=writeTally \
&& { [ "$( cnt "$WC" )" -ge 1 ] 2>/dev/null \
    && ok "repo: --callers=writeTally count=$( cnt "$WC" ) >= 1 (was 0 — the template call sites' callers are named)" \
    || no "repo: --callers=writeTally expected >= 1 (the defect was 0), got '$( cnt "$WC" )'"; }
rrun WU --uses=writeTally && pin_derived "--uses=writeTally (the explicit-template-argument call sites)" WU writeTally
rrun HM --callers=headSnapshotIngestMutex \
&& { [ "$( cnt "$HM" )" = 0 ] \
    && ok "repo: --callers=headSnapshotIngestMutex stays 0 — its 4 sites are most-vexing-parse declarations" \
    || no "repo: --callers=headSnapshotIngestMutex expected 0 (widening must NOT invent these edges), got '$( cnt "$HM" )'"; }

# ── §7 --edit-check names a CROSS-FILE QUALIFIED caller on a contract change (plan §6) ──────────────────
# The measured defect: `--edit-check=selectBaseline` on an arity change reported callers="1" and never named
# the `rw::quality::selectBaseline( … )` caller in mcpverbs.h — a hard compile error under that change.
# Same scenario, hermetically, in a private temp git repo (editcheckcheck.sh's mechanism).
if command -v git >/dev/null 2>&1; then
    WORK="$( mktemp -d )"; trap 'rm -rf "$WORK" "$RCDIR"' EXIT
    mkdir -p "$WORK/src"
    cat > "$WORK/src/a.cpp" <<'EOF'
namespace app
{
namespace core
{

int inner( int x ) { return x + 1; }

int nearUse( int a ) { return inner( a ); }

}
}
EOF
    cat > "$WORK/src/far.cpp" <<'EOF'
int farUse( int a )
{
    return app::core::inner( a );   // 3-segment cross-file caller — invisible before §H4
}
EOF
    ( cd "$WORK" && git init -q && git config user.email t@t && git config user.name t \
      && git add -A && git commit -qm init >/dev/null 2>&1 )

    EC0="$( cd "$WORK" && perl -e 'alarm shift; exec @ARGV' "$ALARM" "$BIN" . --edit-check=inner --no-cache 2>/dev/null )"
    printf '%s' "$EC0" | grep -q 'status="unchanged"' && printf '%s' "$EC0" | grep -q 'callers="2"' \
        && ok "--edit-check clean tree: callers=\"2\" — the qualified cross-file caller is counted (was 1)" \
        || no "--edit-check clean tree: expected unchanged + callers=\"2\", got: $EC0"

    # arity change: BOTH callers are now provably incompatible and BOTH must be named.
    cat > "$WORK/src/a.cpp" <<'EOF'
namespace app
{
namespace core
{

int inner( int x, int y ) { return x + y; }

int nearUse( int a ) { return inner( a ); }

}
}
EOF
    EC1="$( cd "$WORK" && perl -e 'alarm shift; exec @ARGV' "$ALARM" "$BIN" . --edit-check=inner --no-cache 2>/dev/null )"
    ROWS="$( printf '%s' "$EC1" | grep -oE '<c [^>]*/>' )"
    printf '%s' "$EC1" | grep -q 'status="contract-change"' && printf '%s' "$EC1" | grep -q 'params_was="1" params_now="2"' \
        && ok "--edit-check arity change: contract-change, params 1 -> 2" \
        || no "--edit-check arity change: expected contract-change 1->2, got: $EC1"
    printf '%s' "$ROWS" | grep -q 'n="farUse".*incompatible="1"' \
        && ok "--edit-check names the QUALIFIED cross-file caller farUse() as incompatible — the §H4 headline" \
        || no "--edit-check did NOT name the qualified caller farUse: $ROWS"
    printf '%s' "$ROWS" | grep -q 'n="nearUse".*incompatible="1"' \
        && ok "--edit-check still names the unqualified caller nearUse() (no regression)" \
        || no "--edit-check lost the unqualified caller nearUse: $ROWS"
else
    echo "  SKIP  git not available — the --edit-check arm needs a temp repo"
fi

# ── §8 THE DECOY CORPUS: prove the re-split picked the RIGHT def, not merely A def ─────────────────────
# Every name in cppqualfix has ONE definition, so a garbage qualifier still lands on it by bare-name
# fallback — those arms prove extraction, never binding. test/cppqualdecoyfix/decoy.cpp gives each name a
# same-final-name DECOY in a different scope, so a wrong qualifier binds provably wrong. Line numbers are
# read off the fixture: outer decoys 65-70, inner targets 76-81, Box::get 41, Other::get 46.
DEC="$ROOT/test/cppqualdecoyfix"
if [ -d "$DEC" ]; then
    DMAP="$( run "$DEC" --no-cache )"
    DOPS="$( run "$DEC" --callees=callerOperators --no-cache )"
    DSTR="$( run "$DEC" --callees=callerStrip --no-cache )"

    # M-2: the `>`-family. A trailing `>` opened a template group the reverse scan never closed, so the
    # re-split was SKIPPED and the qualifier fell back to the OUTERMOST scope — binding the outer decoy.
    # Measured before the fix: operator> -> :65, operator>> -> :66, operator>= -> :67 (all decoys).
    for pair in 'operator&gt;:76' 'operator&gt;&gt;:77' 'operator&gt;=:78'; do
        opname="${pair%:*}"; wantline="${pair##*:}"
        printf '%s' "$DOPS" | grep -qE "<s [^>]*n=\"$opname\" p=\"[^\"]*decoy\.cpp:$wantline\"" \
            && ok "qualified $opname binds the INNER target (decoy.cpp:$wantline), not the outer decoy" \
            || no "qualified $opname bound the WRONG def — expected decoy.cpp:$wantline, got: $DOPS"
    done
    # controls: the `<`-family never broke, and a plain identifier that merely STARTS with "operator"
    # must NOT take the operator path.
    printf '%s' "$DOPS" | grep -qE '<s [^>]*n="operator&lt;&lt;" p="[^"]*decoy\.cpp:79"' \
        && ok "control: operator<< still binds the inner target (decoy.cpp:79)" \
        || no "control: operator<< regressed — got: $DOPS"
    printf '%s' "$DOPS" | grep -qE '<s [^>]*n="operatorId" p="[^"]*decoy\.cpp:80"' \
        && ok "control: operatorId is a PLAIN identifier (decoy.cpp:80) — the operator path did not swallow it" \
        || no "control: operatorId took the operator path — got: $DOPS"
    printf '%s' "$DOPS" | grep -qE '<s [^>]*n="gt" p="[^"]*decoy\.cpp:81"' \
        && ok "control: the plain-name 3-segment call binds the inner gt (decoy.cpp:81)" \
        || no "control: plain-name 3-segment call bound the outer decoy — got: $DOPS"

    # M-3: the template-argument strip. `a::b::Box<int>::get` re-splits to the qualifier `Box<int>` — not a
    # canonical key — unless the scope half is stripped first, and then the call sprays across BOTH get defs.
    # NOTE: --callees alone does NOT discriminate here (a sprayed call still touches both defs, so the same
    # two rows appear). `ambiguous=` is the discriminator — verified by a scratch build with the strip
    # removed, which moved this corpus to ambiguous=1 while --callees stayed byte-identical.
    printf '%s' "$DMAP" | grep -q 'ambiguous=0 unresolved=0' \
        && ok "decoy corpus: ambiguous=0 — the template-arg strip kept every call canonically bound" \
        || no "decoy corpus: expected ambiguous=0 (a lost stripTemplateArgs sprays Box::get across Other::get): $( printf '%s' "$DMAP" | grep -oE 'ambiguous=[0-9]+ unresolved=[0-9]+' )"
    printf '%s' "$DSTR" | grep -qE '<s [^>]*n="Box::get" p="[^"]*decoy\.cpp:41"' \
        && printf '%s' "$DSTR" | grep -qE '<s [^>]*n="Other::get" p="[^"]*decoy\.cpp:46"' \
        && ok "decoy: Box<int>::get -> :41 and Other::get -> :46, each on its own def" \
        || no "decoy: callerStrip did not reach both gets by line: $DSTR"

    # L-2 REGRESSION FENCE (explicitly NOT red-first — see hostile.cpp's header). operatorNameStart used a
    # bare rfind and so returned non-npos for a NON-trailing operator segment, splitting `op::operator>::go`
    # into name `operator>::go` / qualifier `op` — a contract violation, but one the graph never showed:
    # both the pre-fix and post-fix binaries name this reference `go`. The helper now requires the operator's
    # punctuation run to reach end-of-text; this pins the observable behaviour so a future scan change cannot
    # start mis-splitting the spelling unnoticed.
    DHOS="$( run "$DEC" --callees=hostileCaller --no-cache )"
    printf '%s' "$DHOS" | grep -qE '<s [^>]*n="go" p="[^"]*hostile\.cpp:25"' \
        && ok "L-2 fence: op::operator>::go resolves to go (hostile.cpp:25) — no wrong split from the non-trailing operator segment" \
        || no "L-2 fence: op::operator>::go did not resolve to go at hostile.cpp:25 — got: $DHOS"
else
    echo "  SKIP  test/cppqualdecoyfix missing — the discriminating arms cannot run"
fi

# ── §9 G1: an operator frame through --from-trace must not ABORT the sanitizer build ───────────────────
# stripTrailingGroup's reverse scan used the classic `for( i = n; i-- > 0; )`, whose final test wraps i to
# SIZE_MAX. That is a defined unsigned overflow, but `-fsanitize=integer -fno-sanitize-recover=all` ABORTS
# on it, and the wrap only happens when the scan runs off the front — i.e. on an UNBALANCED trailing group,
# which every `>`-family operator name supplies. Measured before the fix: rc=134.
#
# TWO THINGS MAKE THIS ARM MEAN SOMETHING, and it had neither when it was first written (V3-H-2):
#
#   (a) A POSITIVE CONTROL. `rc == 0` is satisfied by a run that never enters stripTrailingGroup at all — a
#       trace naming a symbol that is not in the corpus exits 0 just as happily. So the arm FIRST proves the
#       hostile frame was actually parsed and RESOLVED BY NAME. `resolved_by="name"` is the exact signal:
#       name resolution is what runs the frame's spelling through nameCandidates -> stripTemplateArgs, so
#       that attribute is the receipt that the scan was executed on `nsx::ops::operator>`. If --from-trace
#       ever stops parsing operator frames — or falls back to line-enclosure — this arm reds instead of
#       silently going vacuous.
#
#   (b) A FLAVOUR PROBE, so the arm cannot be mistaken for evidence it did not gather. The integer-overflow
#       class is ONLY observable under the G1 stack; a plain binary executes the same wrap in silence. The
#       probe reports which flavour ran. It deliberately does NOT fail on a plain binary — unlike
#       estchargecheck #14a, where the alert SHOULD be visible in the plain build and its absence means
#       NDEBUG — because here the plain build legitimately cannot see the class, and the whole suite runs
#       plain. What a plain rc=0 still buys: the frame parses, the scan terminates, and the document is
#       produced — everything except the sanitizer class. The abort evidence comes from CI, which runs this
#       gate under asan (.github/workflows/ci.yml, the G1 heavy-verb list).
TRDIR="$( mktemp -d )"; TRTXT="$( mktemp )"; trap 'rm -rf "$TRDIR" "$TRTXT" "$RCDIR" ${WORK:+"$WORK"}' EXIT
cat > "$TRDIR/edge.cpp" <<'EOF'
namespace nsx
{
namespace ops
{

struct S { int v = 0; };

bool operator>( const S& a, const S& b ) { return a.v > b.v; }

}
}
EOF
printf '#0 0x1 in nsx::ops::operator>(S const&, S const&) edge.cpp:8\n' > "$TRTXT"
TROUT="$( perl -e 'alarm shift; exec @ARGV' "$(( ALARM * 2 ))" "$BIN" "$TRDIR" --from-trace="$TRTXT" --no-cache 2>/dev/null )"
TRC="$( perl -e 'alarm shift; exec @ARGV' "$(( ALARM * 2 ))" "$BIN" "$TRDIR" --from-trace="$TRTXT" --no-cache >/dev/null 2>&1; echo $? )"

# (a) POSITIVE CONTROL first — without it, rc=0 proves nothing about the scan.
#
# TWO traps live in this one assertion, and both were stepped in while writing it:
#   * Match the <frame/> ELEMENT, never the whole document. --from-trace's legend comment prose-describes
#     `resolved_by="name"`, so a document-wide grep matches the LEGEND and passes on a frame that resolved
#     by line. (editcheckcheck.sh documents the identical trap for incompatible="1"; its `rows()` helper is
#     the pattern followed here.)
#   * `resolved_by` is the whole assertion. A frame naming a symbol that does not exist ANYWHERE still comes
#     back with n="operator&gt;" p="edge.cpp:8" — because line-enclosure binds it to whatever squats on line
#     8. Measured: an absent-symbol frame yields resolved_by="line" with byte-identical n=/p=. Asserting the
#     obvious n=/p= pair alone would therefore have been satisfied by a frame the name ladder never touched.
#     Only resolved_by="name" proves nameCandidates -> stripTemplateArgs actually ran the hostile spelling.
TRFRAME="$( printf '%s' "$TROUT" | grep -oE '<frame [^>]*/>' )"
if printf '%s' "$TRFRAME" | grep -q 'n="operator&gt;"' \
   && printf '%s' "$TRFRAME" | grep -q 'p="edge.cpp:8"' \
   && printf '%s' "$TRFRAME" | grep -q 'resolved_by="name"'; then
    ok "positive control: the operator> frame IS parsed and resolved BY NAME (edge.cpp:8) — the hostile spelling really ran through the scan"
else
    no "positive control FAILED: the <frame/> did not resolve by NAME, so the rc check below would be vacuous. Got: ${TRFRAME:-<no frame element>}"
fi

# (b) FLAVOUR PROBE — disclose whether this binary can observe the class the arm is about. BINFLAV is detected
#     once at the top from the binary's UNDEFINED symbols (a -fsanitize=integer build imports __ubsan_handle_*
#     from the runtime, a plain one imports none); if neither nm nor strings is present it is UNKNOWN, not guessed.
TRFLAV="$BINFLAV"
case "$TRFLAV" in
    sanitizer) echo "  NOTE  §9 flavour: SANITIZER binary — this run CAN observe the integer-overflow class (rc=134 before the fix)" ;;
    plain)     echo "  NOTE  §9 flavour: PLAIN binary — the wrap would execute SILENTLY here, so rc=0 below is NOT abort evidence."
               echo "        It still proves the frame parses, the scan terminates and the document is produced."
               echo "        The abort evidence is CI's asan run of this gate (.github/workflows/ci.yml, G1 job)." ;;
    *)         echo "  NOTE  §9 flavour: UNKNOWN (no nm/strings) — treat rc=0 below as parse evidence only." ;;
esac

[ "$TRC" = 0 ] \
    && ok "--from-trace on an operator> frame exits 0 (rc=134 before the fix, under the G1 sanitizer stack)" \
    || no "--from-trace on an operator> frame exited $TRC — the reverse-scan wrap is back (134 = sanitizer abort)"

# ── §11 the DEFINITION half of the same recursion (C1 — memgraph F1) ────────────────────────────────────
# Everything above is about qualified CALLS. A C++ out-of-line DEFINITION written with TWO OR MORE
# qualifier segments — `void nsD::OuterD::InnerD::deep3(){}`, the house style of whole codebases — was
# dropped by the mirror-image defect in the DEFINITION pattern, and dropped SILENTLY: no --skipped row, no
# floor, no `unresolved=`. The symbol did not exist, so every caller of it read as a leaf.
#
# THIRD CORPUS: test/cppqualdeffix/. §3 pins a hand-read `files=1 symbols=23` header for cppqualfix/, so a
# second .cpp there would invalidate that literal for reasons unrelated to what it proves. See the
# fixture's own header for the shape->sink table every literal below is read off.
#
# Each definition body calls its OWN uniquely named sink, so `--callers=<sink>` is one literal that proves
# BOTH halves of the claim at once: the definition is indexed, AND it carries its body's call edges (a def
# indexed without a body would report the same count="0" as a def that was never indexed at all).
#
# RED-FIRST (recorded 2026-08-15 against build/ripwire_c1base, the pre-fix binary built at 4b9386c):
# 12 of the 14 checks below FAIL. The fixture header reads `symbols=24 edges=1` (now 30 / 7); six of the
# seven sink arms report count=0 — sinkOneSeg, the 1-qualifier control, is the only definition that was
# ever indexed; and neither deep3 row carries overloads="2", because both rows are the in-class
# DECLARATIONS alone. The two that pass pre-fix are the control and the negative `nsD::deep3` arm (a
# spelling neither binary produces — it is the guard against the outermost-scope key, not evidence of this
# round). All 14 pass against the fixed binary.
DEFFIX="$ROOT/test/cppqualdeffix"
[ -d "$DEFFIX" ] || { echo "no test/cppqualdeffix dir — the definition fixture is missing"; exit 2; }
DEFMAP="$( run "$DEFFIX" --no-cache )"

# (a) POSITIVE CONTROL first (L-6 vacuity guard): the 1-qualifier definition was ALWAYS indexed, so an arm
#     that reports 0 for it means the corpus/run is broken, not that the fix regressed.
[ "$( cnt "$( run "$DEFFIX" --callers=sinkOneSeg --no-cache )" )" = 1 ] \
    && ok "def §11 control: --callers=sinkOneSeg count=1 (OuterB::oneSeg — 1 qualifier, indexed before the fix too)" \
    || no "def §11 control: --callers=sinkOneSeg expected 1 — the fixture or the run is broken, every arm below is vacuous"

# (b) one literal per newly indexed SHAPE.
defcallers(){   # $1 sink  $2 prose
    local got; got="$( cnt "$( run "$DEFFIX" --callers="$1" --no-cache )" )"
    [ "${got:-REFUSED}" = 1 ] && ok "def §11: --callers=$1 count=1 — $2" \
        || no "def §11: --callers=$1 expected 1, got '${got:-REFUSED}' — $2"
}
defcallers sinkTwo     "OuterB::InnerB::deep2 — 2 qualifiers, class in class"
defcallers sinkNsCls   "nsC::ClsC::nsQualMeth — 2 qualifiers, namespace + class"
defcallers sinkThree   "nsD::OuterD::InnerD::deep3 — 3 qualifiers"
defcallers sinkTmplDef "OuterT<T>::InnerT::tdeep — 2 qualifiers, TEMPLATED outer scope"
defcallers sinkOpDef   "VecV::InnerV::operator== — 2 qualifiers, OPERATOR name"
defcallers sinkDecoy   "nsD::OuterD::deep3 — the decoy definition is itself 2 qualifiers"

# (c) --callees on such a definition is non-empty and names the right sink (the downstream symptom the
#     finding was reported on: `--callees=<a Storage::Accessor:: method>` returned count=0 because the only
#     def it could see was the bodyless header declaration).
DEFCALLEES="$( run "$DEFFIX" --callees=deep2 --no-cache )"
{ [ "$( cnt "$DEFCALLEES" )" = 1 ] && printf '%s' "$DEFCALLEES" | grep -q 'n="sinkTwo"'; } \
    && ok "def §11: --callees=deep2 count=1 and names sinkTwo — the def has a BODY to read callees from" \
    || no "def §11: --callees=deep2 expected count=1 naming sinkTwo, got: $DEFCALLEES"

# (d) PRECISION: the scope is the IMMEDIATE one, not the outermost. The captured node is an INNER
#     qualified_identifier, so the naive read — qualifierOf() on the capture's own parent — yields the
#     OUTERMOST scope (`nsD` for a 3-segment name). `nsD::OuterD` declares its own `deep3()` precisely so
#     that a mis-key is observable: an outermost-scope def would merge into that decoy row and hand
#     sinkThree to the wrong method, silently and plausibly.
#
#     WHY NOT ASSERT THE id= ROWS ALONE: both `InnerD::deep3` and `OuterD::deep3` rows exist even on the
#     PRE-FIX binary, minted by the in-class DECLARATIONS — so an id-presence arm passes while the two
#     definitions are missing entirely. The discriminating fact is which row the def MERGED INTO, read off
#     `overloads=` (decl+def collapsed = 2) and off the caller line each sink names.
printf '%s' "$DEFMAP" | grep -qE '<s t="method" n="deep3" sc="InnerD" overloads="2"' \
    && ok "def §11 precision: the 3-segment def merged into the InnerD::deep3 row (overloads=2) — IMMEDIATE scope" \
    || no "def §11 precision: InnerD::deep3 is not overloads=2 — the def took the wrong scope or is absent"
printf '%s' "$DEFMAP" | grep -qE '<s t="method" n="deep3" sc="OuterD" overloads="2"' \
    && ok "def §11 precision: the decoy OuterD::deep3 kept exactly its own def (overloads=2, not 3)" \
    || no "def §11 precision: OuterD::deep3 is not overloads=2 — the two deep3 definitions merged"
printf '%s' "$DEFMAP" | grep -qE 'id="[^"]*nesteddef\.cpp::nsD::deep3"' \
    && no "def §11 precision: a nsD::deep3 row exists — the def keyed on the OUTERMOST namespace" \
    || ok "def §11 precision: no nsD::deep3 row (the outermost-scope mis-key is closed)"
# and the two sinks name DIFFERENT definition lines — the same fact from the edge side, where a merge
# would be invisible to any row attribute. Literals read by hand off the fixture.
printf '%s' "$( run "$DEFFIX" --callers=sinkThree --no-cache )" | grep -qE 'p="[^"]*nesteddef\.cpp:107"' \
    && ok "def §11 precision: sinkThree's caller is the def at nesteddef.cpp:107 (nsD::OuterD::InnerD::deep3)" \
    || no "def §11 precision: sinkThree's caller is not the :107 definition"
printf '%s' "$( run "$DEFFIX" --callers=sinkDecoy --no-cache )" | grep -qE 'p="[^"]*nesteddef\.cpp:102"' \
    && ok "def §11 precision: sinkDecoy's caller is the def at nesteddef.cpp:102 (nsD::OuterD::deep3)" \
    || no "def §11 precision: sinkDecoy's caller is not the :102 definition"

# (e) the fixture header, hand-read: 7 definitions x 1 sink call each = 7 edges, all canonical.
printf '%s' "$DEFMAP" | grep -qE 'files=1 symbols=30 edges=7 shown=30 est_tokens=[0-9]+ ambiguous=0 unresolved=0' \
    && ok "def §11 header: symbols=30 edges=7 ambiguous=0 unresolved=0 (was symbols=24 edges=1)" \
    || no "def §11 header wrong: $( printf '%s' "$DEFMAP" | grep -oE 'files=1 [^-]*' | head -1 )"

# ── §12 MEMBER calls with explicit template arguments, and the `template` disambiguator ─────────────────
# §1 proved `freeTmpl<int>()` and `a::scopedTmpl<int>()` extract. The MEMBER spelling of the same call —
# `r.get<K>( 1 )`, `p->get<K>( 1 )`, `x.template get<K>()` — never did: its callee parses as
# `field_expression field: (template_method …)`, or `field: (dependent_name (template_method …))` behind the
# disambiguator, and no C++ reference pattern bound either. Measured 2026-09-16 on main 3bf884e2: a
# four-line repro answered `--callers=get` count="0" beside `--callers=plain` count="1", and in the wild
# --quality-delta reported a method reached ONLY this way as kind="dead-code". The QUALIFIED dependent form
# did extract, but wrong: `X::template f<int>()` minted a reference NAMED `template f`, and
# `X::template Rebind<int>::g()` keyed its qualifier as `template Rebind`, which no definition carries.
#
# FOURTH CORPUS: test/cppqualtmplfix/ — its own directory for the reason §11 gives (§3's header literal).
# Every literal below is read by hand off that fixture; its header maps each spelling to its line.
#
# RED-FIRST (recorded 2026-09-16, plain builds, two reference binaries, each pinned to what it proves):
#   vs the pre-fix binary (main f8e6087c): 19 of this section's 24 new checks FAIL — all but the four
#     controls (a) and the determinism arm. Header `edges=6 ambiguous=1` (now 19 / 0); every member-template
#     --uses/--callers reads 0; --callees=tqCallRebind is 2 rows (:132 and the decoy :133); --callers=pod
#     names only Reader::str.
#   vs a MUTATION build of the fix (the same tree with three one-line reversions; 8 checks FAIL):
#     receiverOf reading the raw parent -> tqDecoyCaller binds the decoy :110;
#     skipTemplateDisambiguator inert   -> --uses=tqDepQualTmpl/tqDeepDepTmpl/tqCommentDepTmpl read 0, the probe
#                                          name arm fails, and tqCallRebind splits onto :133;
#     callArity's hop bound 4 -> 3      -> tqDepArityCaller splits over :122 and :123;
#     and the header, which all three move (edges=18 ambiguous=2).
#   All 90 checks PASS against the fixed binary. (g)'s six documented-absent checks, added later from the
#   review of #243, pass on the pre-fix binary and the fix alike: they fence a future widening.
TMPLFIX="$ROOT/test/cppqualtmplfix"
[ -d "$TMPLFIX" ] || { echo "no test/cppqualtmplfix dir — the member-template fixture is missing"; exit 2; }
TMPLMAP="$( run "$TMPLFIX" --no-cache )"

tmplexpect(){   # $1 verb  $2 sym  $3 want  $4 prose
    local got; got="$( cnt "$( run "$TMPLFIX" "--$1=$2" --no-cache )" )"
    [ "${got:-REFUSED}" = "$3" ] && ok "tmpl §12 --$1=$2 count=$3 — $4" \
        || no "tmpl §12 --$1=$2 expected count=$3, got '${got:-REFUSED}' — $4"
}
# --callees=<caller> must be exactly ONE row, at member.cpp:<line> — the def the call must bind.
tmplbinds(){    # $1 caller  $2 line  $3 prose
    local out; out="$( run "$TMPLFIX" --callees="$1" --no-cache )"
    { [ "$( cnt "$out" )" = 1 ] && printf '%s' "$out" | grep -qE "<s [^>]*p=\"member\.cpp:$2\""; } \
        && ok "tmpl §12 precision: --callees=$1 is ONE row, member.cpp:$2 — $3" \
        || no "tmpl §12 precision: --callees=$1 expected one row at member.cpp:$2 — $3. Got count='$( cnt "$out" )' rows: $( printf '%s' "$out" | grep -oE '<s [^>]*>' | tr '\n' ' ' )"
}

# (a) POSITIVE CONTROLS first (L-6 vacuity guard): spellings the pre-round patterns already bound. A 0 here
#     means the corpus or the run is broken, and every arm below would be vacuous.
tmplexpect uses tqFreeTmpl   1 "6. CONTROL: free f<T>( x )"
tmplexpect uses tqQualTmpl   1 "7. CONTROL: ns::f<T>( x )"
tmplexpect uses tqIndexTmpl  1 "8. CONTROL: ns::f<0>( x ), the std::get<0>( t ) shape"
tmplexpect uses tqStaticTmpl 1 "9. CONTROL: ns::Holder::f<T>( x )"

# (b) one literal per MEMBER spelling. `--uses` counts SITES, so a site double-minted (a call row plus a
#     read row for the same field_identifier) would read one high rather than pass.
tmplexpect uses    tqDotTmpl       2 "1. r.f<T>( x ) AND 13. o.reader.f<T>( x ) — both call rows, no read row"
tmplexpect uses    tqArrowTmpl     1 "2. p->f<T>( x )"
tmplexpect uses    tqDepDotTmpl    1 "3. x.template f<T>()"
tmplexpect uses    tqDepArrowTmpl  1 "4. p->template f<T>()"
tmplexpect uses    tqThisTmpl      1 "5. this->template f<T>()"
tmplexpect uses    tqNestedArgTmpl 1 "12. r.f<Pair<int, Pair<K, int>>>( x ) — arguments closing on >>"
tmplexpect callers tqDotTmpl       2 "the defect's own verb: both member-template callers are named"
tmplexpect callers tqArrowTmpl     1 "p->f<T>( x ) names its caller"

# (c) the QUALIFIED dependent form extracted under the wrong NAME. Resolution alone cannot prove the name
#     is clean — a `template tqDepQualTmpl` reference resolves to nothing and vanishes from every graph
#     verb — so the name is read PRE-resolution from the probe's raw reference list, after a presence guard.
tmplexpect uses tqDepQualTmpl 1 "10. X::template f<T>() resolves (was named \`template tqDepQualTmpl\`)"
tmplexpect uses tqDeepDepTmpl 1 "11. X::Y::template f<T>() resolves through the re-split"
tmplexpect uses tqCommentDepTmpl 1 "15. X::template /* c */ f<T>() — a comment between the keyword and the name"
if [ -x "$PROBE" ]; then
    TMPLREFS="$( perl -e 'alarm shift; exec @ARGV' "$ALARM" "$PROBE" "$TMPLFIX" 2>/dev/null | grep -A1 ' tqCallDependentQualified ' | grep 'calls:' )"
    if [ -z "$TMPLREFS" ]; then
        no "tmpl §12 probe: tqCallDependentQualified has no reference list — the name arm would be vacuous"
    else
        { printf '%s' "$TMPLREFS" | grep -qw 'tqDepQualTmpl' && printf '%s' "$TMPLREFS" | grep -qw 'tqDeepDepTmpl' \
              && printf '%s' "$TMPLREFS" | grep -qw 'tqCommentDepTmpl' \
              && ! printf '%s' "$TMPLREFS" | grep -qw 'template' && ! printf '%s' "$TMPLREFS" | grep -q '/\*'; } \
            && ok "tmpl §12 probe: the dependent qualified calls extract as tqDepQualTmpl/tqDeepDepTmpl/tqCommentDepTmpl — no keyword, no comment" \
            || no "tmpl §12 probe: a \`template\` disambiguator leaked into a reference NAME: $TMPLREFS"
    fi
else
    no "ripwire_probe missing at $PROBE — the pre-resolution name arm cannot run, and a gate that cannot run must say so"
fi

# (d) PRECISION: the right definition, not merely a definition. Each caller has a same-final-name decoy.
#     RECEIVER: read as a BARE call, `other.tqPick<int>( 1 )` inside TqDecoy would be pinned to TqDecoy's own
#     tqPick (:110) by the enclosing-class rule; the receiver's type pins TqTarget's (:105). The receiver is a
#     LOCAL on purpose: parameter-type narrowing is a separate resolver rule (measured on main f8e6087c there was
#     none, and a plain `other.pick( 1 )` on a `TqTarget&` parameter bound the enclosing class; #248 changes
#     that), so a parameter receiver would measure that rule instead of the template_method climb. TqTarget has
#     ONE tqPick for the same kind of reason: measured on main f8e6087c, type narrowing had no arity prune, so a
#     plain `other.pick( 1 )` split over a same-class two-parameter overload as well.
tmplbinds tqDecoyCaller 105 "the receiver's type, never the enclosing class's same-named :110"
tmplbinds tqSelfCaller  110 "this->template binds the enclosing class"
#     ARITY: the call-site argument count survives the wrapper — 3 hops from the name to the call through
#     template_method, 4 behind `template` (callArity's whole bound). Unknown arity splits over :122 and :123.
tmplbinds tqArityCaller    123 "a.f<T>( 3, 4 ) binds the two-parameter overload only"
tmplbinds tqDepArityCaller 123 "a.template f<T>( 5, 6 ) binds the two-parameter overload only, at the hop bound"
#     QUALIFIER: `X::template TqRebind<int>::tqScopedFn` keys as TqRebind::tqScopedFn (:132); keyed as
#     `template TqRebind` the canonical tier missed and the call split over :132 and the decoy :133.
tmplbinds tqCallRebind  132 "the scope behind a template disambiguator keys canonically, no split onto :133"

# (e) the fixture header, hand-read: 19 distinct caller->callee pairs (1 viaThis + 2 tqCallMember +
#     2 tqCallDependent + 4 tqCallControls + 3 tqCallDependentQualified + 2 tqCallShapes + 1 each for
#     tqDecoyCaller, tqSelfCaller, tqArityCaller, tqDepArityCaller, tqCallRebind), none ambiguous, none
#     unresolved; 54 symbols (43, plus §12e's 3 structs, 4 member functions and 4 callers — which add no edge).
printf '%s' "$TMPLMAP" | grep -qE 'files=1 symbols=54 edges=19 shown=54 est_tokens=[0-9]+ ambiguous=0 unresolved=0' \
    && ok "tmpl §12 header: symbols=54 edges=19 ambiguous=0 unresolved=0 (was edges=6 ambiguous=1)" \
    || no "tmpl §12 header wrong: $( printf '%s' "$TMPLMAP" | grep -oE 'files=1 symbols=[0-9]+ edges=[0-9]+ shown=[0-9]+ est_tokens=[0-9]+ ambiguous=[0-9]+ unresolved=[0-9]+' | head -1 )"

# (f) REPO ROOT: src/gitoracle.h's loader reads every field through `r.pod<T>()`, so its only caller-edge to
#     the reader was the one spelled bare inside Reader::str. Presence guard first: the arm proves nothing
#     once the loader stops spelling the member form.
if grep -q 'r\.pod<' src/gitoracle.h; then
    rrun POD --callers=pod \
    && { printf '%s' "$POD" | grep -qE '<s [^>]*n="loadOracleCache"' \
        && ok "repo: --callers=pod names loadOracleCache (was only Reader::str — the r.pod<T>() sites minted nothing)" \
        || no "repo: --callers=pod does not name loadOracleCache. Rows: $( printf '%s' "$POD" | grep -oE '<s [^>]*>' | tr '\n' ' ' )"; }
else
    no "repo: src/gitoracle.h no longer spells r.pod<…>() — re-point this arm at a live member-template call site"
fi

# (g) DOCUMENTED-ABSENT (review F4 on #243): the spellings this round does NOT bind, each a literal 0 behind a
#     SOURCE presence guard — an absence arm is satisfied as well by deleting the spelling as by the tool
#     behaving (callformcheck.sh's V5 MED-3). Measured 0 on the pre-fix binary and on the fix alike, so these
#     are fences for a future widening, not evidence of this round: one that starts binding a spelling here,
#     correctly or not, has to move a pin deliberately.
tmplabsent(){   # $1 the spelling as written in member.cpp  $2 its caller  $3 prose
    if ! grep -qF -- "$1" "$TMPLFIX/member.cpp"; then
        no "tmpl §12 absent: \`$1\` is no longer written in member.cpp — the zero for --callees=$2 would be vacuous"
        return
    fi
    local got; got="$( cnt "$( run "$TMPLFIX" --callees="$2" --no-cache )" )"
    [ "${got:-REFUSED}" = 0 ] && ok "tmpl §12 absent: --callees=$2 count=0 — $3" \
        || no "tmpl §12 absent: --callees=$2 expected count=0, got '${got:-REFUSED}' — $3. A widening landed: move this pin on purpose"
}
tmplabsent 'r.tqLiteralArgTmpl<0>( x )'                tqCallLiteralArg   "r.f<0>( x ) without \`template\` parses as two comparisons"
tmplabsent 'r.TqAbsentBase::tqBaseQualTmpl<int>( 1 )'  tqCallBaseQual     "r.Base::f<T>() (the qualified-field family)"
tmplabsent 'p->TqAbsentBase::tqBaseQualTmpl<int>( 2 )' tqCallBaseQual     "p->Base::f<T>() (the qualified-field family)"
tmplabsent 'r.TqAbsentBase::tqBasePlain( 1 )'          tqCallBasePlain    "the plain twin r.Base::f() — absent on main too, so the gap is not template-shaped"
tmplabsent 'r.operator()<int>( 1 )'                    tqCallOperatorTmpl "r.operator()<T>()"
#     …and the comparison parse is a READ of the member, exactly one row, never a call row.
LITUSES="$( run "$TMPLFIX" --uses=tqLiteralArgTmpl --no-cache )"
{ [ "$( cnt "$LITUSES" )" = 1 ] && printf '%s' "$LITUSES" | grep -qE '<u role="read" p="member\.cpp:158"' \
      && ! printf '%s' "$LITUSES" | grep -oE '<u [^>]*>' | grep -q 'role="call"'; } \
    && ok "tmpl §12 absent: --uses=tqLiteralArgTmpl is ONE role=\"read\" row at member.cpp:158, no call row" \
    || no "tmpl §12 absent: --uses=tqLiteralArgTmpl expected one read row at member.cpp:158 and no call row. Rows: $( printf '%s' "$LITUSES" | grep -oE '<u [^>]*>' | tr '\n' ' ' )"

# ── §10 determinism + well-formed XML ───────────────────────────────────────────────────────────────────
[ "$( run "$FIX" --no-cache )" = "$( run "$FIX" --no-cache )" ] \
    && ok "determinism: the fixture map is byte-identical run-to-run" \
    || no "determinism: the fixture map is not byte-identical"
[ "$TMPLMAP" = "$( run "$TMPLFIX" --no-cache )" ] \
    && ok "determinism: the §12 member-template fixture map is byte-identical run-to-run" \
    || no "determinism: the §12 member-template fixture map is not byte-identical"
# V4 MED-1: a missing xmllint is a FAILURE, not a silent skip — G4 is a hard guardrail and a PASS
# count that silently shrinks hides the hole (same law floormarkcheck/rustqualcheck already follow).
if command -v xmllint >/dev/null 2>&1; then
    printf '%s' "$MAP" | xmllint --noout - 2>/dev/null && printf '%s' "$CALLEES" | xmllint --noout - 2>/dev/null \
        && printf '%s' "$TMPLMAP" | xmllint --noout - 2>/dev/null \
        && ok "xml well-formed (fixture map + --callees + the §12 member-template map)" || no "xml malformed"
else
    no "xmllint not on PATH — the G4 arm cannot run; install libxml2/xmllint (a gate that cannot run must say so)"
fi

# A call `run` saw fail (TIMEOUT/ERROR, already printed) fails the gate even when its arm's own check could not.
[ -e "$RUNFAILED" ] && { fail=1; rm -f "$RUNFAILED"; }
[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
