#!/usr/bin/env bash
# cloneidiomcheck.sh — IDIOM-CLASS DEMOTION for clone findings (src/cloneidiom.h).
#
# WHY THIS GATE EXISTS. A four-branch float threshold ladder (`altitudeBandOf`) clone-grouped with four
# unrelated functions in a real ObjC++/C++ tree — a length bucketer, a height tierer, a difficulty band, a
# giant-assembly motion picker. Five cross-domain functions, 44-56 normalized tokens each, sharing only the
# BUCKETING-LADDER IDIOM and not one domain identifier. Every one of them needed a reasoned ack, twice. The
# detector was not wrong about the token streams; it was wrong about what the streams MEAN.
#
# WHAT LANDED. A closed three-member set of recognized idioms — scalar threshold ladder, enum-to-string
# switch name table, param-struct initializer chain — classified from the body's own token shape. A group
# whose every member classifies to the SAME idiom, whose members share NO non-keyword identifier, and whose
# members live in pairwise-distinct enclosing contexts is DEMOTED: it still prints (with the idiom named, so
# a human can overrule the demotion by reading), it just stops gating.
#
# WHAT THIS GATE PINS — the conjunction, in both directions, and the detection it must not change:
#   (A) the ladder pair (the field shape, reproduced in test/cloneidiomfix) demotes, and names its idiom
#   (B) a ladder pair that SHARES domain identifiers classifies but does NOT demote — a real copy-paste
#   (C) a ladder pair in ONE file and ONE namespace classifies but does NOT demote — copy-paste next door
#   (D) the switch name-table pair demotes
#   (E) the param-struct initializer-chain pair demotes
#   (F) a genuinely duplicated body that is NOT a recognized idiom carries no idiom at all and keeps gating
#       — this is the non-vacuity arm: without it every arm above would pass on a classifier that says yes
#       to everything
#   (G) TRUE-POSITIVE PRESERVATION — every fixture still produces exactly the one group with exactly the two
#       members it produced before the classifier existed. Demotion is an annotation, never a deletion, and
#       this arm is what proves it on the row stream itself
#   (H) the quality-delta half: a demoted group is reported minor and is NOT counted by the gating counter,
#       while the non-idiom duplicate beside it still gates (exit 2 still fires for a real regression)
#   (I) the shared-identifier ladder still GATES through quality-delta
#   (J) determinism — two runs byte-identical
#   (K) MUTATION CONTROL — a deliberately-wrong expectation must fail, so (A)-(J) cannot pass vacuously
#   (L) the two root counters are present and count over ALL groups
#   (M) the emitted legend DEFINES both new attributes (the legend-coverage ratchet's own predicate)
#   (N) the fixture corpus is TRACKED by git — a gate whose corpus only exists locally is not a gate
#   (O) THE FOURTH IDIOM, one-statement (decision C3, QD-DUP-SHORT): a one-return pair sharing only its
#       parameter names demotes; the same pair plus ONE shared named constant gates; the same pair in one
#       namespace gates; an EXPECTS-led member still classifies; an if-then-return member is refused (the
#       group carries no idiom); a pair identical once its parameters are renamed gates although it shares
#       no other identifier at all, also when its signature is generic (`name<T>(…)`, `name[T any](…)`) or one default holds a template comma or a less-than; a pair sharing a MEMBER spelled like a parameter gates. The quality-delta half: the demoted pair is minor, the shared-constant
#       pair gates. The real-history replays live in test/dupshortcheck.sh.
#   (P) THE FIFTH IDIOM, call-sequence (QD-FALSE-ROWS-E0): the reused sortUnique helper and a four-call stream
#       writer — two call runs with no callee in common, the shape that gated a sort-unique lane twice —
#       demote; the writer beside a twin that calls the SAME writer methods gates; the first pair in one file and
#       one namespace gates; a std-only run identical once its parameter is renamed gates; a twin whose last
#       statement is an assignment carries no idiom at all. The quality-delta half: the demoted pair is minor and
#       not gating, its document defines call-sequence, and the shared-callee pair still gates.
#
# Usage:  bash test/cloneidiomcheck.sh            |   RIPWIRE_BIN=asan/ripwire bash test/cloneidiomcheck.sh
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/cloneidiomfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" cloneidiomcheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no test/cloneidiomfix dir — fixture missing"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }

# The fixture is COPIED out of test/ before every run. Under its committed home the quality-delta verb's
# duplication kind exempts it as a fixture path, which would make every arm below vacuously green.
CORPUS="$TMP/corpus"; mkdir -p "$CORPUS"
cp -R "$FIX/." "$CORPUS/"

# (P) THE CALL-SEQUENCE FIXTURES ARE WRITTEN HERE, NOT COMMITTED under test/cloneidiomfix: they copy real call runs
# (warmsnap writeStream, the sortUnique helper) on purpose, and a committed copy would sit in the repo as a NEW clone of
# src/ code that this repo's own quality-delta reports beside every change (a mixed src/fixture group is not exempt).
mkfix(){ mkdir -p "$CORPUS/$1"; cat >"$CORPUS/$1/$2"; }
mkfix callseq_demote frame.h <<'FIXEOF'
#pragma once
// call-sequence fixture: a row stream's frame writer, four calls on one writer. Normalized it is `$I . $I ( … ) ;`
// four times, which is all sortutil.h's helper is too.
#include <cstdint>
#include <string>
#include <vector>
namespace frame
{
struct Out
{
    void u64( std::uint64_t ) {}
    void vec( const std::vector<std::uint64_t>& ) {}
    void put( const char*, std::size_t ) {}
};
inline void writeStream( Out& o, std::size_t rowCount, const std::vector<std::uint64_t>& chunkAt, const std::string& bytes )
{
    o.u64( rowCount );
    o.vec( chunkAt );
    o.u64( bytes.size() );
    o.put( bytes.data(), bytes.size() );
}
}
FIXEOF
mkfix callseq_demote sortutil.h <<'FIXEOF'
#pragma once
// call-sequence fixture (QD-FALSE-ROWS-E0): the reused sort-then-unique helper. Its body only CALLS things, and
// nothing it calls (sort, erase, unique) is called by frame.h's stream writer: two call runs, no shared callee.
#include <algorithm>
#include <functional>
namespace sortutil
{
template< class Container, class Less = std::less<> >
inline void sortUnique( Container& values, Less less = {} )
{
    std::sort( values.begin(), values.end(), less );
    values.erase( std::unique( values.begin(), values.end() ), values.end() );
}
}
FIXEOF
mkfix callseq_sharedcallee frame.h <<'FIXEOF'
#pragma once
// call-sequence fixture: the stream writer again. Its twin (header.h) calls the SAME writer methods (u64, put):
// that is a copy of the framing, so the pair classifies but must keep gating.
#include <cstdint>
#include <string>
#include <vector>
namespace frame
{
struct Out
{
    void u64( std::uint64_t ) {}
    void vec( const std::vector<std::uint64_t>& ) {}
    void put( const char*, std::size_t ) {}
};
inline void writeStream( Out& o, std::size_t rowCount, const std::vector<std::uint64_t>& chunkAt, const std::string& bytes )
{
    o.u64( rowCount );
    o.vec( chunkAt );
    o.u64( bytes.size() );
    o.put( bytes.data(), bytes.size() );
}
}
FIXEOF
mkfix callseq_sharedcallee header.h <<'FIXEOF'
#pragma once
#include "frame.h"
namespace header
{
inline void writeHeader( frame::Out& w, std::size_t version, const std::vector<std::uint64_t>& offsets, const std::string& name )
{
    w.u64( version );
    w.vec( offsets );
    w.u64( name.size() );
    w.put( name.data(), name.size() );
}
}
FIXEOF
mkfix callseq_samefile pair.h <<'FIXEOF'
#pragma once
// call-sequence fixture: two call runs that share no callee, but in ONE file and ONE namespace — copy-paste next
// door is copy-paste, so the pair classifies and keeps gating.
#include <algorithm>
#include <functional>
#include <cstdint>
#include <string>
#include <vector>
namespace near
{
struct Out
{
    void u64( std::uint64_t ) {}
    void vec( const std::vector<std::uint64_t>& ) {}
    void put( const char*, std::size_t ) {}
};
template< class Container, class Less = std::less<> >
inline void sortUnique( Container& values, Less less = {} )
{
    std::sort( values.begin(), values.end(), less );
    values.erase( std::unique( values.begin(), values.end() ), values.end() );
}
inline void writeStream( Out& o, std::size_t rowCount, const std::vector<std::uint64_t>& chunkAt, const std::string& bytes )
{
    o.u64( rowCount );
    o.vec( chunkAt );
    o.u64( bytes.size() );
    o.put( bytes.data(), bytes.size() );
}
}
FIXEOF
mkfix callseq_alpha order.h <<'FIXEOF'
#pragma once
// call-sequence fixture: a call run over standard vocabulary only. Its twin (rank.h) is the same body with the
// parameter renamed — no identifier is left to share once parameters and std:: chains are set aside, so only the
// alpha-rename refusal can say it is a copy, and it must.
#include <algorithm>
#include <vector>
namespace order
{
inline void sortDescending( std::vector<int>& values )
{
    std::sort( values.begin(), values.end() );
    std::reverse( values.begin(), values.end() );
    std::rotate( values.begin(), values.begin(), values.end() );
}
}
FIXEOF
mkfix callseq_alpha rank.h <<'FIXEOF'
#pragma once
#include <algorithm>
#include <vector>
namespace rank
{
inline void rankHighFirst( std::vector<int>& scores )
{
    std::sort( scores.begin(), scores.end() );
    std::reverse( scores.begin(), scores.end() );
    std::rotate( scores.begin(), scores.begin(), scores.end() );
}
}
FIXEOF
mkfix callseq_assign frame.h <<'FIXEOF'
#pragma once
// call-sequence fixture: a row stream's frame writer, four calls on one writer. Normalized it is `$I . $I ( … ) ;`
// four times, which is all sortutil.h's helper is too.
#include <cstdint>
#include <string>
#include <vector>
namespace frame
{
struct Out
{
    void u64( std::uint64_t ) {}
    void vec( const std::vector<std::uint64_t>& ) {}
    void put( const char*, std::size_t ) {}
};
inline void writeStream( Out& o, std::size_t rowCount, const std::vector<std::uint64_t>& chunkAt, const std::string& bytes )
{
    o.u64( rowCount );
    o.vec( chunkAt );
    o.u64( bytes.size() );
    o.put( bytes.data(), bytes.size() );
}
}
FIXEOF
mkfix callseq_assign sink.h <<'FIXEOF'
#pragma once
// call-sequence fixture: frame.h's writer beside a near twin whose last statement is an ASSIGNMENT. A body with
// an assignment is not a call run, so the group carries no idiom and keeps gating.
#include <cstdint>
#include <string>
#include <vector>
namespace sink
{
struct Log
{
    void tag( std::uint64_t ) {}
    void list( const std::vector<std::uint64_t>& ) {}
    std::size_t mark = 0;
};
inline void recordBatch( Log& log, std::size_t batchId, const std::vector<std::uint64_t>& ids, const std::string& label )
{
    log.tag( batchId );
    log.list( ids );
    log.tag( label.size() );
    log.mark = label.size() + ids.size();
}
}
FIXEOF

echo "cloneidiomcheck: BIN=$BIN"

# One <group ...> row per line, for grep-per-row assertions.
# L1 (2026-09-19): the CLI default legend is compact and spells <group ...> row shapes inside its comment; rows()
# counts real rows and (M) reads the FULL legend's definitions, so both ask for --legend=full.
rows(){ "$BIN" "$CORPUS/$1" --clones --no-cache --legend=full 2>/dev/null | sed 's|<group |\n<group |g' | grep '^<group'; }

# ── (A)-(F) the conjunction, one fixture per condition ────────────────────────────────────────────────
# expect_row <dir> <memberA> <memberB> <idiom-or-NONE> <demoted:yes|no>
expect_row()
{
    local dir="$1" a="$2" b="$3" idiom="$4" dem="$5" r
    r="$( rows "$dir" )"
    case "$r" in
        *"n=\"$a\""*) ;;
        *) no "$dir: row does not name $a"; return;;
    esac
    case "$r" in
        *"n=\"$b\""*) ;;
        *) no "$dir: row does not name $b"; return;;
    esac
    if [ "$idiom" = NONE ]; then
        case "$r" in
            *' idiom="'*) no "$dir: an unrecognized body was classified as an idiom"; return;;
        esac
    else
        case "$r" in
            *" idiom=\"$idiom\""*) ;;
            *) no "$dir: row is not marked idiom=$idiom"; return;;
        esac
    fi
    case "$r" in
        *' demoted="1"'*) [ "$dem" = yes ] || { no "$dir: row demoted but must keep gating"; return; };;
        *)               [ "$dem" = no  ] || { no "$dir: row not demoted"; return; };;
    esac
    ok "$dir: idiom=$idiom demoted=$dem on ${a}/${b}"
}

expect_row ladder_demote    altitudeBandOf      tankStateFor        threshold-ladder  yes   # (A)
expect_row ladder_sharedids gradeOfScore        gradeOfScore        threshold-ladder  no    # (B)
expect_row ladder_samefile  widthClassOf        depthClassOf        threshold-ladder  no    # (C)
expect_row switchtable      hueName             phaseName           switch-name-table yes   # (D)
expect_row paramstruct      defaultCameraParams defaultMixerParams  builder-chain     yes   # (E)
expect_row nonidiom         accumulateWeights   rollupSamples       NONE              no    # (F)
expect_row onestmt_demote      siteBefore  entryBefore one-statement yes   # (O) only parameter names in common
expect_row onestmt_sharedconst siteBefore  entryBefore one-statement no    # (O) + one shared constant kOrderSlack
expect_row onestmt_samefile    siteBefore  entryBefore one-statement no    # (O) one file, one namespace
expect_row onestmt_expects     siteBefore  entryBefore one-statement yes   # (O) EXPECTS does not count as a statement
expect_row onestmt_ifreturn    siteBefore  entryBefore NONE          no    # (O) if-then-return is two statements
expect_row onestmt_alpha       widthBetween gapOf      one-statement no    # (O) identical after renaming parameters
expect_row onestmt_alpha_generic widthBetween gapOf  one-statement no    # (O) the same, through a generic signature (`gapOf<T>(…)`: the parameter list follows the type parameters)
expect_row onestmt_alpha_tdefault widthBetween gapOf one-statement no    # (O) the same, with a template comma in one default (`hi = pick<Lo, Hi>()`: no parameter `long`, `pad` stays third; CodeRabbit #636)
expect_row onestmt_alpha_ltdefault widthBetween gapOf one-statement no   # (O) the same, with a less-than in one default (`hi = kLo < kHi`: the `<` opens no template, `pad` is still a parameter)
expect_row onestmt_alpha_gogeneric WidthBetween GapOf one-statement no   # (O) the same through Go type parameters (`GapOf[T int | int64](…)`)
expect_row onestmt_memberparam rowFits     cellFits    one-statement no    # (O) a shared MEMBER spelled like a parameter
expect_row callseq_demote       sortUnique     writeStream   call-sequence yes   # (P) two call runs, no callee in common
expect_row callseq_sharedcallee writeStream    writeHeader   call-sequence no    # (P) the same writer methods called: a copy
expect_row callseq_samefile     sortUnique     writeStream   call-sequence no    # (P) one file, one namespace
expect_row callseq_alpha        sortDescending rankHighFirst call-sequence no    # (P) identical after renaming the parameter
expect_row callseq_assign       writeStream    recordBatch   NONE          no    # (P) an assignment is not a call statement

# ── (G) true-positive preservation: the row stream itself is untouched ────────────────────────────────
# Demotion is an ANNOTATION. Every fixture must still yield exactly ONE group of exactly TWO members —
# the shape each yielded before any of this existed. A classifier that suppressed a row would pass every
# attribute arm above and fail here.
for d in ladder_demote ladder_sharedids ladder_samefile switchtable paramstruct nonidiom \
         onestmt_demote onestmt_sharedconst onestmt_samefile onestmt_expects onestmt_ifreturn onestmt_alpha onestmt_alpha_generic onestmt_alpha_gogeneric onestmt_alpha_tdefault onestmt_alpha_ltdefault onestmt_memberparam \
         callseq_demote callseq_sharedcallee callseq_samefile callseq_alpha callseq_assign; do
    n="$( rows "$d" | wc -l | tr -d ' ' )"
    m="$( rows "$d" | grep -c 'n="2"' )"
    if [ "$n" = 1 ] && [ "$m" = 1 ]; then
        ok "$d: still exactly one 2-member group (detection unchanged)"
    else
        no "$d: expected 1 group of 2, got $n group rows ($m two-member)"
    fi
done

# ── (N) the fixture is TRACKED ────────────────────────────────────────────────────────────────────────
# Found the hard way in this gate's own first commit: `.gitignore` carries `build*/`, so a fixture
# subdirectory named `builder/` was silently never added and every arm above still passed — against files
# that exist only in this checkout. A gate whose corpus is untracked is a gate that is green here and
# absent in CI, so it checks its own corpus.
if git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1; then
    untracked="$( git -C "$ROOT" ls-files --others --exclude-standard --ignored -- test/cloneidiomfix )$( git -C "$ROOT" ls-files --others --exclude-standard -- test/cloneidiomfix )"
    if [ -z "$untracked" ]; then
        ok "every test/cloneidiomfix file is tracked"
    else
        no "test/cloneidiomfix holds files git does not track: $( printf '%s' "$untracked" | tr '\n' ' ' )"
    fi
fi

# ── (L) the two root counters, over ALL groups ────────────────────────────────────────────────────────
root(){ "$BIN" "$CORPUS/$1" --clones --no-cache 2>/dev/null | tr '<' '\n' | grep '^clones '; }
check_counter()
{
    local dir="$1" attr="$2" want="$3" got
    got="$( root "$dir" | sed -n "s/.* $attr=\"\([0-9]*\)\".*/\1/p" )"
    if [ "$got" = "$want" ]; then ok "$dir: $attr=$want"; else no "$dir: $attr=$got, expected $want"; fi
}
check_counter ladder_demote idiom_groups   1
check_counter ladder_demote demoted_groups 1
check_counter nonidiom      idiom_groups   0
check_counter nonidiom      demoted_groups 0

# ── (M) the legend defines both new attributes ────────────────────────────────────────────────────────
# The DEFINITIONAL predicate legendcoveragecheck uses for a closure: the attribute name followed by `=`.
# The legend is everything ahead of the root element, which is where a reader meets it.
LEG="$( "$BIN" "$CORPUS/ladder_demote" --clones --no-cache --legend=full 2>/dev/null | sed 's/<clones .*//' )"
for a in idiom demoted idiom_groups demoted_groups; do
    case "$LEG" in
        *"$a="*) ok "legend defines $a=";;
        *)       no "legend never defines $a=";;
    esac
done

# (M) the DEFAULT (compact) legend's demoted=1 reading on a demoted one-statement pair: that pair may share its
# parameter names (the identifier test leaves them out), so a reading that says only "no shared identifier"
# states something false about the very row it explains (CodeRabbit #629). Premise: the row is demoted.
CL="$( "$BIN" "$CORPUS/onestmt_demote" --clones --no-cache 2>/dev/null )" || no "--clones on onestmt_demote exited $?"
case "$CL" in
    *'idiom="one-statement" demoted="1"'*)
        DR="$( printf '%s' "$CL" | sed 's/<clones .*//' | grep -oE 'group demoted=1: [^;]*' | head -1 )"
        case "$DR" in
            '') no "compact legend: a demoted one-statement row, but no 'group demoted=1:' reading";;
            *parameter*) ok "compact legend: demoted=1 qualifies the one-statement identifier test ($DR)";;
            *) no "compact legend: demoted=1 reads '$DR' without the one-statement parameter exclusion";;
        esac;;
    *) no "compact legend premise: onestmt_demote printed no demoted one-statement row";;
esac

# ── (H)/(I) the quality-delta half ────────────────────────────────────────────────────────────────────
# A group is only judged preexisting-worse when at least one member EXISTED at the baseline, so each repo
# commits one member and leaves the twin in the working tree. Without that the row is origin="new-symbol",
# which never gates on either side of this change and would make the arm vacuous.
# mkrepo <name> "<committed files>" "<working-tree files>" — every path relative to the fixture corpus.
# The COMMIT must contain only the baseline halves: commit a twin as well and the group exists at the
# baseline, which is no longer a NEW duplication and produces no row at all (this gate's first draft did
# exactly that and read as a missing feature).
mkrepo()
{
    local R="$TMP/$1" f
    mkdir -p "$R/src"
    ( cd "$R" && git init -q . && git config user.email t@t && git config user.name t \
      && git config commit.gpgsign false ) || return 1
    for f in $2; do cp "$CORPUS/$f" "$R/src/"; done
    ( cd "$R" && git add -A && git commit -qm base ) || return 1
    for f in $3; do cp "$CORPUS/$f" "$R/src/"; done
    return 0
}

qd(){ "$BIN" "$TMP/$1" --quality-delta --no-cache 2>/dev/null; }

mkrepo qd_demote "ladder_demote/altitude.h nonidiom/acc.h" "ladder_demote/tank.h nonidiom/roll.h" \
    || { echo "git fixture setup failed"; exit 2; }
QD="$( qd qd_demote )"

# the demoted ladder: minor, idiom named, NOT gating
LROW="$( printf '%s' "$QD" | tr '<' '\n' | grep 'kind="duplication"' | grep 'altitudeBandOf' )"
case "$LROW" in
    *'idiom="threshold-ladder"'*) ok "quality-delta: the ladder row names its idiom";;
    *)                            no "quality-delta: the ladder row has no idiom (row: ${LROW:-<none>})";;
esac
case "$LROW" in
    *'sev="minor"'*) ok "quality-delta: the ladder row is minor";;
    *)               no "quality-delta: the ladder row is not minor";;
esac
case "$LROW" in
    *'gating="1"'*) no "quality-delta: the demoted ladder row still gates";;
    *)              ok "quality-delta: the demoted ladder row does not gate";;
esac

# the non-idiom duplicate beside it: still a gating regression
NROW="$( printf '%s' "$QD" | tr '<' '\n' | grep 'kind="duplication"' | grep 'accumulateWeights' )"
case "$NROW" in
    *'gating="1"'*) ok "quality-delta: the non-idiom duplicate still gates";;
    *)              no "quality-delta: the non-idiom duplicate stopped gating (row: ${NROW:-<none>})";;
esac
case "$NROW" in
    *'idiom='*) no "quality-delta: the non-idiom duplicate was classified";;
    *)          ok "quality-delta: the non-idiom duplicate carries no idiom";;
esac

# (I) shared identifiers → classified, still gating
mkrepo qd_shared "ladder_sharedids/grade.h ladder_sharedids/alphaGrade.h" "ladder_sharedids/betaGrade.h" \
    || { echo "git fixture setup failed"; exit 2; }
SROW="$( qd qd_shared | tr '<' '\n' | grep 'kind="duplication"' | grep 'gradeOfScore' )"
case "$SROW" in
    *'idiom="threshold-ladder"'*) ok "quality-delta: the shared-identifier ladder is classified";;
    *)                            no "quality-delta: the shared-identifier ladder lost its idiom (row: ${SROW:-<none>})";;
esac
case "$SROW" in
    *'gating="1"'*) ok "quality-delta: the shared-identifier ladder still gates";;
    *)              no "quality-delta: the shared-identifier ladder stopped gating";;
esac

# (O) the quality-delta half of the fourth idiom: the parameter-only pair is minor, the shared-constant pair gates
mkrepo qd_onestmt "onestmt_demote/site.h" "onestmt_demote/ledger.h" || { echo "git fixture setup failed"; exit 2; }
OROW="$( qd qd_onestmt | tr '<' '\n' | grep 'kind="duplication"' | grep 'siteBefore' )"   # status: --quality-delta exits 0 or 2 (gating) by design; the row's sev= is the verdict, and an empty row FAILs
case "$OROW" in
    *'idiom="one-statement"'*'sev="minor"'*|*'sev="minor"'*'idiom="one-statement"'*) ok "quality-delta: the parameter-only one-statement pair is minor, idiom named";;
    *) no "quality-delta: the parameter-only one-statement pair is not a minor one-statement row (row: ${OROW:-<none>})";;
esac
case "$OROW" in
    *'gating="1"'*) no "quality-delta: the demoted one-statement pair still gates";;
    '')             no "quality-delta: no row for the one-statement pair at all — the arm above is vacuous";;
    *)              ok "quality-delta: the demoted one-statement pair does not gate";;
esac
# the one-statement legend sentence rides only a document that carries a one-statement row (G4); it is part of
# the FULL legend, so both halves ask for it (the compact one would make the negative half vacuous)
qdfull(){ "$BIN" "$TMP/$1" --quality-delta --no-cache --legend=full 2>/dev/null; }
case "$( qdfull qd_onestmt )" in
    *'one-statement is a body of one return statement'*) ok "quality-delta: the one-statement row's document defines the idiom's narrowed test";;
    *) no "quality-delta: a document with a one-statement row never defines the narrowed test";;
esac
LFULL="$( qdfull qd_demote )"   # status: --quality-delta exits 0 or 2 (gating) by design; the next case FAILs a document with no clone paragraph
case "$LFULL" in
    *'CLONE ROWS name the whole group'*) ;;
    *) no "quality-delta: the ladder document's full legend has no clone paragraph — the next arm would be vacuous";;
esac
case "$LFULL" in
    *'one-statement is a body of one return statement'*) no "quality-delta: a ladder-only document pays for the one-statement sentence";;
    *) ok "quality-delta: a ladder-only document does not carry the one-statement sentence";;
esac
mkrepo qd_onestmt_const "onestmt_sharedconst/site.h" "onestmt_sharedconst/ledger.h" || { echo "git fixture setup failed"; exit 2; }
CROW="$( qd qd_onestmt_const | tr '<' '\n' | grep 'kind="duplication"' | grep 'siteBefore' )"   # status: --quality-delta exits 2 here by design (the pair gates); the row's gating= is the verdict, and an empty row FAILs
case "$CROW" in
    *'idiom="one-statement"'*'gating="1"'*|*'gating="1"'*'idiom="one-statement"'*) ok "quality-delta: the shared-constant one-statement pair still gates";;
    *) no "quality-delta: the shared-constant one-statement pair stopped gating (row: ${CROW:-<none>})";;
esac

# (P) the quality-delta half of the fifth idiom. The writer is committed and the helper arrives in the working tree,
# so the pair is preexisting-worse (the writer existed) — the shape that gated: without call-sequence it is a gating row.
mkrepo qd_callseq "callseq_demote/frame.h" "callseq_demote/sortutil.h" || { echo "git fixture setup failed"; exit 2; }
QROW="$( qd qd_callseq | tr '<' '\n' | grep 'kind="duplication"' | grep 'sortUnique' )"   # status: --quality-delta exits 0 or 2 (gating) by design; the row's sev= is the verdict, and an empty row FAILs
case "$QROW" in
    '')                                                                              no "quality-delta: no row for the call-sequence pair at all — the arms below are vacuous";;
    *'idiom="call-sequence"'*'sev="minor"'*|*'sev="minor"'*'idiom="call-sequence"'*) ok "quality-delta: the no-shared-callee call-sequence pair is minor, idiom named";;
    *)                                                                               no "quality-delta: the no-shared-callee call-sequence pair is not a minor call-sequence row (row: $QROW)";;
esac
case "$QROW" in
    *'gating="1"'*) no "quality-delta: the demoted call-sequence pair still gates";;
    '')             ;;
    *)              ok "quality-delta: the demoted call-sequence pair does not gate";;
esac
case "$( qdfull qd_callseq )" in
    *'call-sequence is a body of call statements only'*) ok "quality-delta: the call-sequence row's document defines the idiom's narrowed test";;
    *) no "quality-delta: a document with a call-sequence row never defines the narrowed test";;
esac
mkrepo qd_callseq_shared "callseq_sharedcallee/frame.h" "callseq_sharedcallee/header.h" || { echo "git fixture setup failed"; exit 2; }
KROW="$( qd qd_callseq_shared | tr '<' '\n' | grep 'kind="duplication"' | grep 'writeHeader' )"   # status: --quality-delta exits 2 here by design (the pair gates); the row's gating= is the verdict, and an empty row FAILs
case "$KROW" in
    *'idiom="call-sequence"'*'gating="1"'*|*'gating="1"'*'idiom="call-sequence"'*) ok "quality-delta: the shared-callee call-sequence pair still gates";;
    *) no "quality-delta: the shared-callee call-sequence pair is not a gating call-sequence row (row: ${KROW:-<none>})";;
esac

# ── (J) determinism ───────────────────────────────────────────────────────────────────────────────────
"$BIN" "$CORPUS" --clones --no-cache >"$TMP/a" 2>/dev/null
"$BIN" "$CORPUS" --clones --no-cache >"$TMP/b" 2>/dev/null
if cmp -s "$TMP/a" "$TMP/b"; then ok "two --clones runs byte-identical"; else no "--clones is not deterministic"; fi

# ── (K) mutation control ──────────────────────────────────────────────────────────────────────────────
# Every arm above is a grep for a string. If the emitter stopped emitting entirely, the NONE/no arms would
# still pass — absence looks like success to half of them. Prove the predicates can still fail: assert a
# claim we KNOW is false (the non-idiom pair classified as a ladder) and require the same machinery to
# report a miss rather than a hit.
MUT="$( rows nonidiom )"
case "$MUT" in
    *'idiom="threshold-ladder"'*) no "mutation control: a non-ladder body matched the ladder classifier";;
    *)                            ok "mutation control: the ladder claim is refutable on this corpus";;
esac
# ...and the positive half: the same string MUST be findable where it belongs, or the arms above are
# passing on an emitter that never runs.
case "$( rows ladder_demote )" in
    *'idiom="threshold-ladder"'*) ok "mutation control: the ladder claim is provable where it holds";;
    *)                            no "mutation control: no ladder row anywhere — the arms above are vacuous";;
esac

echo
[ "$fail" = 0 ] && { echo "ALL PASS"; exit 0; }
echo "FAILURES"; exit 1
