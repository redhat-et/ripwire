#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include <string_view>       // %.*s (precision, pointer) collapses to one view


// situ.h — situational_awareness (--situ / MCP verb): after an edit, the three things to know about a change
// set, in one call —
//   (1) BLAST RADIUS  — everything that transitively depends on the changed symbols (in-edge reachability)
//   (2) TESTS TO RUN  — test files among those dependents (= --affected)
//   (3) CO-CHANGE MISS— files usually edited together with the change but NOT in the diff (forgot-to-update)
// Pure synthesis of transitiveCallers + isTestPath + cochangePartners — the daily-driver agent call. Text out.

#include "model.h"
#include "nextverb.h"     // P3 (L7): next= on the test-gate root, the situ next: line
#include "graph.h"
#include "filter.h"
#include "gitmine.h"
#include "infra/sortutil.h"   // svLess — string_view order without libstdc++'s length subtraction (#344)
#include "lexical.h"     // lexicalScanText — the working-tree bytes of a file, read once, for the hunk-coverage and accessor checks below
#include "diffhunks.h"   // gitDiffHunksAllVsHead — the ONE-spawn whole-tree hunk evidence the symbol-granular change set narrows by
#include "prcontext.h"   // A3-F17b/A3-F13: reuse the ONE numstat-based mask builder (gitDiffChangedMaskNumstat)
#include "gitcmd.h"     // SITU-NAME: gitCmd — the last-commit line
#include "infra/shquote.h"   // shSingleQuote
#include "gitstamp.h"    // r26-stamp Task A: gitstamp::atAttr — the at="<sha>[+dirty]" root anchor
#include "testmap.h"     // §P11.4: TestRunnerIndex / runAttr — the run= hint on a named test row
#include "didyoumean.h"  // H6: nearestIndexedFileClause — the ONE path near-miss suggester, shared with the MCP arm
#include "siblift.h"     // L-D: siblift_detail::dirOf — the ONE "directory of a path" primitive, reused not re-rolled
#include "serialize.h"   // L2: jsonStr() — writeTestGateReportJson's escaping (self-contained: don't rely on
                         // include-order in whichever TU pulls situ.h in first)
#include "pageview.h"    // §A3a: the ONE paging/truncation vocabulary — the
                         // <u> untested-row list migrates onto it instead of a bare kMaxUntestedRows literal
                         // (self-contained: serialize.h already pulls this in, but don't rely on that order)

#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{

// `git -C root diff HEAD` → a changed-file mask (parallel to ing.files). Returns {mask, ok};
// ok=false ONLY when git itself fails (non-zero exit + no output = no repo / detached HEAD / git unavailable).
// ok=true + empty mask = CLEAN working tree (git ran cleanly but found zero changed files — valid, not an
// error). Callers use ok=false to distinguish "no git" from "clean tree". The reported repo-relative
// paths are suffix-matched to ingested (absolute) paths at a path boundary.
//
// THE ONE working-tree changed-file mask, for BOTH surfaces of every verb that takes one. The MCP arms
// (mcpindex.h, mcpverbs.h) have always called it; main.cpp's gitChangedFiles — which is what CLI --situ,
// --test-gate, --map-diff and --eval take — now delegates here too, and used to run `git diff --name-only`
// itself. That is why the two forms of ONE verb disagreed about a mass chmod: the CLI counted 272 mode-flipped
// files as changed and the MCP verb did not. The point of the seam is not that the two agree today, it is
// that there is only one place where they could stop agreeing.
//
// A3-F17b (mirrors the A3-F10 fix landed in prcontext.h): built from `git diff --numstat`, NOT `--name-only`.
// numstat reports "0<TAB>0<TAB>path" for a content-identical entry (a pure mode flip, e.g. a chmod), which a
// raw --name-only mask cannot distinguish from a real edit — a mass chmod (a real incident: 272 files) inflated
// the situ change set with pure noise. This DELEGATES to prcontext.h's gitDiffChangedMaskNumstat (A3-F13: the
// three git-diff mask builders collapse to that one helper) so the mode-only filter lives in exactly one place;
// we adapt its {mask, ok, skippedModeOnly} result to this function's {mask, ok} contract (no caller consumes
// the skipped count — --pr-context, which discloses it, reads the numstat builder directly). A pure RENAME is
// content-identical too and is deliberately NOT dropped: numstatRowPath separates the two on the " => " marker.
// baseRef "" ⇒ the working-tree diff vs HEAD (the --situ default).
inline std::pair<std::vector<char>, bool> gitDiffChangedMask( const std::string& root, const IngestResult& ing,
                                                              std::uint32_t onlyRoot = UINT32_MAX )   // multi-root §5
{
    const PrContextMask r = gitDiffChangedMaskNumstat( root, ing, "", onlyRoot );
    return { r.mask, r.ok };
}

// resolve a comma-separated list of file path-substrings into a changed-file mask (parallel to ing.files).
// §P8 seam 2: each item passes through stripLineLocator first, so the `path:line` locator that --hotspots/
// --clones/--grep/--lint/--quality-delta emit as their PRIMARY row spelling can be pasted straight into
// --situ/--test-gate (and the MCP situational_awareness verb) — the same strip --affected applies. A bare
// path is returned untouched, so every argument shape that already worked is byte-identical.
// TWO surfaces over ONE parse (2026-08-24, the --test-gate silent-zero fix): the checked form additionally
// reports the FIRST item that resolved to no indexed file, plus how many items the list held at all, so a
// verb whose exit code is a gate can REFUSE an unparseable list instead of reading it as an all-zero mask —
// `--test-gate=da61bac..HEAD` used to report changed="0" at exit 0, which a caller reads as "your change
// touches nothing" (non-negotiable #3). The lenient form keeps the historic silently-skipping contract for
// --situ and the MCP situational_awareness verb by DELEGATING — one loop, so the two surfaces cannot drift.
struct ChangedList
{
    std::vector<char> mask;          // parallel to ing.files, exactly the mask this function always built
    std::string       badItem;       // FIRST item resolving to no indexed file — empty = every item resolved
    std::size_t       itemCount = 0; // non-empty items parsed (0 = the list names no files at all)
    std::vector<std::string> badItems;   // AF5: EVERY item resolving to no indexed file, list order (badItem is the first)
};

inline ChangedList changedMaskFromListChecked( const IngestResult& ing, std::string_view csv )
{
    ChangedList result;
    result.mask.assign( ing.files.size(), 0 );
    for( std::size_t start = 0; start < csv.size(); )
    {
        std::size_t c = csv.find( ',', start );
        if( c == std::string_view::npos )
        {
            c = csv.size();
        }
        if( c > start )
        {
            ++result.itemCount;
            const std::string_view item = csv.substr( start, c - start );
            const std::uint32_t    f    = resolveFileSuffix( ing, stripLineLocator( item ) );
            if( f != UINT32_MAX )
            {
                result.mask[f] = 1;
            }
            else
            {
                if( result.badItem.empty() )
                {
                    result.badItem = std::string( item );
                }
                result.badItems.emplace_back( item );
            }
        }
        start = c + 1;
    }
    return result;
}

// Promoted from main.cpp (2026-08-29 main.cpp split): shared by the CLI change verbs (--situ/--affected/
// --test-gate), --eval, and runDefaultMap's --map-diff seed — a cross-family helper, so it lives in the
// domain header of the mask it delegates to (gitDiffChangedMask above), not in any one verb family file.

// Mark ing.files that the working-tree diff against git HEAD reports as changed. false ⇒ git unavailable
// (an EMPTY diff at status 0 is a CLEAN TREE, not a failure, and returns true with nothing marked).
// onlyRoot (multi-root): != UINT32_MAX ⇒ mark ONLY files of that root — one repo's
// diff must never suffix-match a same-named file in another root. Default = all files (single-root, unchanged).
//
// THE MASK IS NOT BUILT HERE. It comes from situ.h's gitDiffChangedMask — the same call mcpindex.h and
// mcpverbs.h make — which delegates to prcontext.h's gitDiffChangedMaskNumstat. Until this delegation, the
// CLI and the MCP form of ONE verb disagreed about a mass chmod: situ.h's builder is `--numstat`-based and
// drops a content-identical entry (git reports "0<TAB>0<TAB>path" for a pure mode flip), while this function
// ran `--name-only`, which cannot tell a mode flip from a real edit. So `--situ` and `--test-gate` from the
// CLI inflated their change set with the exact 272-file chmod incident that situ.h's own header records as
// fixed, and the MCP verb of the same name did not. One helper, both arms — the alternative is two
// implementations that agree today.
//
// Union, never overwrite: --map-diff's multi-root teleport seed calls this once per root with the SAME
// accumulator, so the per-root masks must OR together (each root's call is already narrowed by onlyRoot).
inline bool gitChangedFiles( const std::string& root, const rw::IngestResult& ing, std::vector<char>& out,
                      std::uint32_t onlyRoot = UINT32_MAX )
{
    const auto [ mask, isGitOk ] = rw::gitDiffChangedMask( root, ing, onlyRoot );
    if( !isGitOk )
    {
        return false;
    }

    const std::size_t markCount = std::min( out.size(), mask.size() );
    for( std::size_t fileIndex = 0; fileIndex < markCount; ++fileIndex )
    {
        if( mask[fileIndex] )
        {
            out[fileIndex] = 1;
        }
    }
    return true;
}

inline std::vector<char> changedMaskFromList( const IngestResult& ing, std::string_view csv )
{
    return changedMaskFromListChecked( ing, csv ).mask;
}

// THE FILE-LIST REFUSAL, for every verb that takes one (def-over-decl lane 2026-08-24, widened to the family
// by H6 on 2026-09-04). `--test-gate=da61bac..HEAD` — a ref range the verb has no grammar for — used to fall
// through resolveFileSuffix item by item into an all-zero mask and report changed="0" at exit 0, which a
// caller reads as "your change touches nothing" and skips every test. Non-negotiable #3: that zero meant
// "cannot parse", not "none found". House standard is --quality-delta's refusal (qdrefpaircheck arms (C)):
// exit 1, the offending token NAMED verbatim, an adjacent probe offered. Per-token, so a mixed list cannot
// hide one bad item behind a good one — the silent-drop variant of the same zero.
//
// WHY IT TAKES THE FLAG NAME NOW. --test-gate was the only member wired to it; --situ, running the SAME
// ChangedList over the SAME grammar, kept the lenient reading and answered `--situ=src/nosuch.h` with
// "0 changed file(s) — nothing to analyze" at exit 0 while --affected/--test-gate/--exercises refused the
// identical path (lens 6 F1). That is not a per-verb policy, it is one arm that was never joined up: an
// agent that misspells the file it just edited must not be told its edit has no blast radius. So the
// message is parameterised by the flag (or the MCP field) instead of hard-coding one member's spelling, and
// the returned string is what the MCP twin puts in its -32602 — one refusal, three surfaces.
//
// `lead` is the surface's own opening ("ripwire: " on the CLI, "" inside a JSON-RPC error message, which is
// already attributed by its envelope); `selector` is how THAT surface spells the argument ("--situ",
// "--test-gate", or the MCP field name "files"). Returns the refusal text (no trailing newline), or "" when
// the list is fine.
// Gates: testgaterefusecheck.sh (the --test-gate arms), fileselectorrefusecheck.sh (the family).
inline std::string fileListRefusalText( const IngestResult& ing, std::string_view lead, std::string_view selector,
                                        const std::string& root, std::string_view csv, const ChangedList& list )
{
    const std::string prefix( lead );
    const std::string name( selector );
    if( list.itemCount == 0 )
    {
        return prefix + name + "=" + std::string( csv ) + " names no files — it needs changed files, e.g. "
             + name + "=src/cli.h";
    }
    // AF5 (owner ruling 2026-11-21, "answer, never pass"): a list with at least one usable item ANSWERS for it and
    // names the rest (changedListUnused below; --situ's `unused:` block, --test-gate's <unused> rows and its
    // never-0 exit, situational_awareness's "unused" array). Only a list with NOTHING usable is refused here, and
    // a longer one says that none of its items resolved.
    if( list.badItem.empty() || list.badItems.size() < list.itemCount )
    {
        return {};
    }
    const std::string noneResolved = affectedNoneResolvedClause( list.badItems.size() );
    if( list.badItem.find( ".." ) != std::string::npos )
    {
        // The found shape: a git ref range (A..B or A...B). The adjacent probe expands the range into the
        // FILES this verb actually takes; echoed verbatim, so both spellings paste back into a working command.
        return prefix + name + ": '" + list.badItem + "' matches no indexed file — " + name
             + " takes FILES (F1,F2), never a git ref range; to gate a COMMITTED range, expand it into its changed files: "
             + name + "=\"$(git -C " + root + " diff --name-only " + list.badItem + " | paste -sd, -)\"" + noneResolved;
    }
    return prefix + name + ": '" + list.badItem + "' matches no indexed file — FILES are path substrings over "
           "the indexed tree; files the ingest skipped are not searchable (the --skipped verb lists exactly which, with "
           "reasons)" + nearestIndexedFileClause( ing, list.badItem ) + noneResolved;
}

// AF5: the items of an ANSWERED list that resolved to no indexed file, classified for the answer to name
// (testmap.h classifyUnusedItems — the one vocabulary --affected already prints). Empty when every item resolved.
inline std::vector<UnusedItem> changedListUnused( const IngestResult& ing, const std::string& root, const ChangedList& list )
{
    return classifyUnusedItems( ing, root, list.badItems, ing.realPaths.empty() ? sarif::rootPrefixOf( root ) : std::string() );
}

// The CLI wrapper: prints the refusal and returns true when the list was refused (the caller exits 1).
inline bool cliRefusesFileList( const IngestResult& ing, std::string_view flag, const std::string& root,
                                std::string_view csv, const ChangedList& list )
{
    const std::string message = fileListRefusalText( ing, "ripwire: ", flag, root, csv, list );
    if( message.empty() )
    {
        return false;
    }
    rw::emitTo( stderr, "{}\n", message.c_str() );
    return true;
}

// --situ is a fixed report, so each of its three sections has its own hard row cap. §B12.1 gave section [1]
// the "showing N of M <noun>" form; §H6 (W3FIX) gives the other two the SAME form from the SAME function
// rather than two more hand-written parentheticals — the sentence that exists three times is the sentence
// that gets fixed once. Empty when nothing was dropped, so an untruncated section is byte-unchanged.

// ── the named file's own DECLARATION/DEFINITION partner (F3, round C) ────────────────────────────────────
//
// TAKEN FROM COCOINDEX. Measured in the round-C head-to-head: `--situ=db/wal_manager.cc` on RocksDB spent
// 3,104 bytes and never named `db/wal_manager.h` — the gold answer — anywhere in its output, while an
// embedding search returned that header as result #1 in 55 bytes. Same shape on `table/get_context.cc`.
// ripwire's S2 recall was 2/14. The cause is not retrieval: section [1] ranks by DEPENDENT-SYMBOL COUNT,
// which systematically surfaces the largest test files and can never surface the header, because a header
// does not transitively depend on the source that implements it. It is a different relationship, and one
// ripwire ALREADY KNOWS — it needs no embeddings (G3 stands; no embedding mode is being added).
//
// THE RELATIONSHIP, stated so it is not a C++ special case: another file where the SAME (scope, name)
// symbols are DECLARED that this file DEFINES, or vice versa. That covers a C/C++ header/impl pair, an
// Objective-C .h/.m, a Python .pyi stub and a TypeScript .d.ts, without reading one file extension or
// comparing one basename — both of which are guesses about a convention rather than facts about the code.
//
// THE DECL-vs-DEF HALF IS LOAD-BEARING, and it was found by dogfooding rather than reasoned out. A first
// version matched on (scope, name) alone under a majority guard, and `--situ` on this repo's own 17-file
// diff answered `test/w2verbscheck.sh (10 shared symbols)` — every shell gate here defines `ok`, `no`,
// `fail`, `run`. Those files all DEFINE those names; none DECLARES them, so they are not a decl/def pair and
// the corrected rule drops them to zero shared. A symbol is a DEFINITION when model.h's isDefinitionNotDeclaration
// says so — its span carries a body, or it is a Kotlin type, which has no forward declaration to pair with — and a
// pure DECLARATION otherwise; a shared name counts only when the two sides disagree about which it is.
//
// THE SECOND GUARD is a MAJORITY test, per (changed file, partner) PAIR and never in aggregate — the same
// dogfooding run showed why: an aggregate `min()` taken against the LARGEST changed file makes the bar
// EASIER for every small partner, which is the opposite of what a guard is for. A pair qualifies when the
// shared symbols are at least half of the smaller of the two files: 2*shared >= min(symbols(c), symbols(p)).
// The row publishes `shared`, so the reader audits the judgment rather than trusting it.
//
// The partner is NOT part of the blast radius and is never merged into it: the counts in section [1] stay
// exactly what they were, and this is a separate, separately-labelled fact printed above them.
struct DeclDefPartner
{
    std::uint32_t fileId = 0;
    std::uint32_t shared = 0;   // symbols this file DECLARES that a changed file DEFINES, or vice versa
};

inline std::vector<DeclDefPartner> declDefPartners( const IngestResult& ing, const std::vector<char>& changedFile )
{
    const std::uint32_t         F = std::uint32_t( ing.files.size() );
    std::vector<DeclDefPartner> out;
    std::vector<std::uint32_t>  symsPerFile( F, 0 );
    for( const Symbol& s : ing.symbols )
    {
        ++symsPerFile[ s.fileId ];
    }

    // the house definition test (model.h isDefinitionNotDeclaration), spelled once, so both passes below cannot read it
    // differently.
    const auto isDefinition = []( const Symbol& s ) { return isDefinitionNotDeclaration( s ); };

    // Every CHANGED symbol, indexed by its (scope \x1f name) identity. \x1f cannot occur in an identifier,
    // so the join is exact and needs no second field.
    struct ChangedSym { std::uint32_t fileId; bool isDef; };
    std::vector<ChangedSym>                            changedSyms;
    HashMap<std::string, std::vector<std::uint32_t>>   byKey;   // key -> indices into changedSyms
    std::string                                        key;
    for( const Symbol& s : ing.symbols )
    {
        if( !changedFile[ s.fileId ] )
        {
            continue;
        }
        key.assign( s.scope ).append( 1, '\x1f' ).append( s.name );
        byKey[ key ].push_back( std::uint32_t( changedSyms.size() ) );
        changedSyms.push_back( ChangedSym{ s.fileId, isDefinition( s ) } );
    }
    if( changedSyms.empty() )
    {
        return out;
    }

    // ONE pass over the non-changed symbols, tallying per (changed file, partner file) PAIR. The pair count
    // is bounded by the matches themselves, so a diff that shares nothing costs one hash lookup per symbol.
    HashMap<std::uint64_t, std::uint32_t> pairShared;
    for( const Symbol& s : ing.symbols )
    {
        if( changedFile[ s.fileId ] )
        {
            continue;
        }
        key.assign( s.scope ).append( 1, '\x1f' ).append( s.name );
        const auto it = byKey.find( key );
        if( it == byKey.end() )
        {
            continue;
        }
        const bool otherIsDef = isDefinition( s );
        for( std::uint32_t ci : it->second )
        {
            if( changedSyms[ci].isDef == otherIsDef )
            {
                continue;   // both define it, or both merely declare it — a shared NAME, not a decl/def pair
            }
            ++pairShared[ ( std::uint64_t( changedSyms[ci].fileId ) << 32 ) | s.fileId ];
        }
    }

    // the majority test, per pair; a partner keeps its BEST pair, so one qualifying changed file is enough.
    std::vector<std::uint32_t> bestShared( F, 0 );
    for( const auto& [ pair, shared ] : pairShared )
    {
        const std::uint32_t c = std::uint32_t( pair >> 32 );
        const std::uint32_t p = std::uint32_t( pair & 0xFFFFFFFFu );
        const std::uint32_t smaller = ( symsPerFile[c] < symsPerFile[p] ) ? symsPerFile[c] : symsPerFile[p];
        if( 2u * shared >= smaller && shared > bestShared[p] )
        {
            bestShared[p] = shared;
        }
    }
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( bestShared[f] != 0 )
        {
            out.push_back( DeclDefPartner{ f, bestShared[f] } );
        }
    }
    std::sort( out.begin(), out.end(), [ & ]( const DeclDefPartner& a, const DeclDefPartner& b )
               { return a.shared != b.shared ? a.shared > b.shared : ing.files[a.fileId] < ing.files[b.fileId]; } );
    return out;
}

// C1 F-10 (2026-09-10): --situ is the mid-task verb CLAUDE.md's protocol names, and it cut section [1] to
// 8 of 69 files and section [3] to 8 of 116 partners with the cut stated in PROSE ONLY and --limit REFUSED —
// so the one report an agent runs mid-change had no relief on its two widest listings. Both are CONTEXT and
// now page through pageview.h like every other listing in the tool (--limit=N raises the default, --offset=M
// pages it). Section [2], tests to run, is the ANSWER — you act on those rows, --test-gate exits 4 on them,
// and its sibling <t> listing has never been windowed — so it is served WHOLE and has no cap at all any more
// (kSituTestRowsShown is deleted rather than raised: a cap on an answer is the finding, not the number).
inline constexpr std::size_t kSituBlastFilesShown = 8;    // section [1] — blast-radius file rows; a raisable DEFAULT
inline constexpr std::size_t kSituPartnerRowsShown = 8;   // section [3] — co-change partner rows; a raisable DEFAULT
inline constexpr std::size_t kSituPartnerFileRowsShown = 4;   // section [1] — decl/def partner rows
inline constexpr std::uint32_t kSituCochangeProbeFiles = 20;  // section [3] — changed files probed for co-change (cut-fix E: disclosed)
inline constexpr std::size_t kSituSiblingRowsShown = 8;      // section [1] — L-D lexical sibling rows; a raisable DEFAULT

// The test-of pair the backtest pre-registered (results/cofloor/decision_rule_tail.txt): the same stem once a test marker is
// removed — _test .test _spec .spec tests test as a suffix, test_ test as a prefix — case-insensitive. Deliberately not
// testmap.h isTestPartnerOf (case-sensitive, test_ prefix only, plus _unittest): the shipped rule is the one that was measured.
inline std::string coTestBase( const std::string& stem )
{
    for( const std::string_view suf : { std::string_view( "_test" ), std::string_view( ".test" ), std::string_view( "_spec" ), std::string_view( ".spec" ),
                                        std::string_view( "tests" ), std::string_view( "test" ) } )
    {
        if( stem.size() > suf.size() && stem.ends_with( suf ) )
        {
            return stem.substr( 0, stem.size() - suf.size() );
        }
    }
    for( const std::string_view pre : { std::string_view( "test_" ), std::string_view( "test" ) } )
    {
        if( stem.size() > pre.size() && stem.starts_with( pre ) )
        {
            return stem.substr( pre.size() );
        }
    }
    return {};
}
inline bool coTestOfPair( std::string_view a, std::string_view b )
{
    const std::string sa = mention_detail::asciiLower( mention_detail::pathStem( a ) ), sb = mention_detail::asciiLower( mention_detail::pathStem( b ) );
    const std::string ta = coTestBase( sa ), tb = coTestBase( sb );
    return ( !ta.empty() && ta == sb ) || ( !tb.empty() && tb == sa );
}

// (S) for ONE seed, built once per answer: a direct include/import edge either way (the precise adjacency surprising= reads),
// a call edge either way between the files' symbols (markdown links are not calls), a test-of pair (coTestOfPair), or the
// seed's own directory when it holds at most kCoTailSameDirMaxFiles indexed files. Lives here, not in gitmine.h, beside
// siblift_detail::dirOf, the one directory-of-a-path primitive.
class CoSeedLinks
{
public:
    CoSeedLinks( const IngestResult& ing, const Graph* g, std::uint32_t seed, CoCouplingCache& cache )
        : ing_( ing ), seed_( seed ), cache_( cache ), called_( ing.files.size(), 0 )
    {
        const std::string_view dir = siblift_detail::dirOf( ing.files[seed] );
        std::size_t            inDir = 0;
        for( const std::string& f : ing.files )
        {
            inDir += siblift_detail::dirOf( f ) == dir ? 1u : 0u;
        }
        smallDir_ = inDir <= kCoTailSameDirMaxFiles;
        if( g != nullptr )
        {
            markCallEdges( *g );
        }
    }
    bool linked( std::uint32_t other )
    {
        return ( other < called_.size() && called_[other] != 0 ) || cache_.get( ing_ ).hasDirectEdge( seed_, other )
            || coTestOfPair( ing_.files[seed_], ing_.files[other] ) || ( smallDir_ && siblift_detail::dirOf( ing_.files[other] ) == siblift_detail::dirOf( ing_.files[seed_] ) );
    }

private:
    void markCallEdges( const Graph& g )
    {
        const std::size_t nodes = std::min( g.outOff.empty() ? 0 : g.outOff.size() - 1, ing_.symbols.size() );
        for( std::size_t u = 0; u < nodes; ++u )
        {
            for( std::uint32_t e = g.outOff[u]; e < g.outOff[u + 1]; ++e )
            {
                const NodeId v = g.outTargets[e];
                if( v >= ing_.symbols.size() || ( !g.outNameOnly.empty() && ( g.outNameOnly[e] & 0x7f ) == 2 ) )   // 2: a markdown link
                {
                    continue;
                }
                markPair( ing_.symbols[u].fileId, ing_.symbols[v].fileId );
            }
        }
    }
    void markPair( std::uint32_t from, std::uint32_t to )
    {
        if( from == seed_ && to < called_.size() )
        {
            called_[to] = 1;
        }
        if( to == seed_ && from < called_.size() )
        {
            called_[from] = 1;
        }
    }
    const IngestResult& ing_;
    std::uint32_t       seed_;
    CoCouplingCache&    cache_;
    std::vector<char>   called_;   // file -> a call edge either way with the seed
    bool                smallDir_ = false;
};

// The one-seed list: `cands` is cochangePartners at kCoTailSupport (deg desc, path asc). Support rows keep that order; then the
// admitted 2-commit rows, in the same order, while the list holds fewer than kCoTailFillTo.
inline std::vector<CoPartner> coCorroboratedTail( const IngestResult& ing, const Graph* g, std::uint32_t seed, const std::vector<CoPartner>& cands,
                                                  CoCouplingCache& cache )
{
    std::vector<CoPartner> out;
    for( const CoPartner& p : cands )
    {
        if( p.together >= kCoSupportFloor )
        {
            out.push_back( p );
        }
    }
    std::optional<CoSeedLinks> links;
    for( const CoPartner& p : cands )
    {
        if( out.size() >= kCoTailFillTo )
        {
            break;
        }
        if( p.together >= kCoSupportFloor )
        {
            continue;
        }
        CoPartner row = p;
        if( p.deg >= kCoTailMinConfidence )
        {
            row.why = CoWhy::Confidence;
        }
        else if( ( links ? *links : links.emplace( ing, g, seed, cache ) ).linked( p.fileId ) )
        {
            row.why = CoWhy::Link;
        }
        else
        {
            continue;
        }
        out.push_back( row );
    }
    return out;
}
// One seed's partners from the shared sets: a one-seed question's list takes the tail, a several-seed question's does not.
inline std::vector<CoPartner> coSeedPartners( const IngestResult& ing, const Graph* g, std::uint32_t seed, std::uint32_t& outCommits,
                                              const std::vector<std::vector<std::uint32_t>>& sets, CoCouplingCache& cache, bool oneSeed )
{
    if( !oneSeed )
    {
        return cochangePartners( ing, ing.files[seed], outCommits, sets, nullptr, &cache );
    }
    return coCorroboratedTail( ing, g, seed, cochangePartners( ing, ing.files[seed], outCommits, sets, nullptr, &cache, kCoTailSupport ), cache );
}

// ── THE co-change partners of a SEED SET, merged — one rule for --situ's [3], its MCP facts, and --pack-task's <partners> ──
// Each seed (seedMask[f] != 0, file-id order, the first probeCap of them) is answered from the SAME mined commit sets
// (cochangePartners' precomputed overload, A4-P10); a partner outside the mask keeps its BEST seed's degree — and that
// seed's shared-commit count, so together= and deg= are one pair's numbers — and the rows sort (deg desc, path asc), a
// total order. Was written out inline twice in this file (writeSituation, computeSituationFacts); --pack-task is the third
// reader, so it is one function now rather than a third copy.
struct SeedPartner
{
    std::uint32_t fileId   = 0;
    double        deg      = 0.0;   // the best seed's degree: the fraction of that seed's commits the partner is also in
    std::uint32_t together = 0;     // commits that seed and the partner share (kCoSupportFloor or more; 2 on a tail row)
    CoWhy         why      = CoWhy::Support;   // a one-seed list's tail rows say confidence or link (coCorroboratedTail)
};
struct SeedPartners
{
    std::vector<SeedPartner>                             rows;          // partners NOT in the mask, (deg desc, path asc)
    std::uint32_t                                        probed = 0;    // seeds probed: fewer than the mask holds ⇒ rows is a FLOOR
    std::vector<std::pair<std::uint32_t, std::uint32_t>> seedCommits;   // (seed, its own commits in the window), probe order
    bool                                                 tail = false;  // ONE seed: the corroborated tail applied (floor_tail="corroborated")
};
inline SeedPartners mergeSeedPartners( const IngestResult& ing, const std::vector<char>& seedMask,
                                       const std::vector<std::vector<std::uint32_t>>& sets, std::uint32_t probeCap, CoCouplingCache& coupling,
                                       const Graph* g )   // the one-seed tail's call-edge link (coCorroboratedTail)
{
    SeedPartners                        out;
    HashMap<std::uint32_t, std::size_t> rowOf;   // partner file → its index in out.rows
    const std::uint32_t                 F      = std::uint32_t( std::min( seedMask.size(), ing.files.size() ) );
    const auto                          isSeed = [ & ]( std::uint32_t f ) { return f < seedMask.size() && seedMask[f] != 0; };
    // ONE seed file in the mask (probed or not) is a one-seed question: its list takes the corroborated tail
    out.tail = F - std::size_t( std::count( seedMask.begin(), seedMask.begin() + F, char( 0 ) ) ) == 1;
    for( std::uint32_t f = 0; f < F && out.probed < probeCap; ++f )
    {
        if( !isSeed( f ) )
        {
            continue;
        }
        ++out.probed;
        std::uint32_t commits = 0;
        for( const CoPartner& p : coSeedPartners( ing, g, f, commits, sets, coupling, out.tail ) )
        {
            if( isSeed( p.fileId ) )
            {
                continue;
            }
            const auto it = rowOf.find( p.fileId );
            if( it == rowOf.end() )
            {
                rowOf[p.fileId] = out.rows.size();
                out.rows.push_back( SeedPartner{ p.fileId, p.deg, p.together, p.why } );
            }
            else if( p.deg > out.rows[it->second].deg )
            {
                out.rows[it->second] = SeedPartner{ p.fileId, p.deg, p.together, p.why };
            }
        }
        out.seedCommits.emplace_back( f, commits );
    }
    // every support row above every tail row (only a one-seed list has any), then deg desc, path asc: coCorroboratedTail's order
    std::sort( out.rows.begin(), out.rows.end(), [ & ]( const SeedPartner& a, const SeedPartner& b )
               {
                   const bool ta = a.why != CoWhy::Support, tb = b.why != CoWhy::Support;
                   return ta != tb ? tb : a.deg != b.deg ? a.deg > b.deg : ing.files[a.fileId] < ing.files[b.fileId];
               } );
    return out;
}

// §B12.1 gave this the "showing N of M <noun>" form so a reader could see the gap without a second sentence;
// C1 F-10 adds the machine half — pageview.h's shown=/total=/capped= spelled in prose, because --situ has no
// XML root to carry attributes — and the exact pasteable follow-up. All of it appears ONLY on a cut section:
// an untruncated section is byte-unchanged, and no section ever prints capped=0.
inline std::string situShowingNote( std::size_t shown, std::size_t rowTotal, const char* rowNoun,
                                    std::string_view nextInvocation = {}, std::string_view extraAttrs = {} )
{
    if( rowTotal <= shown )
    {
        return {};
    }
    // ORDER IS THE CONTRACT: the reading first, then the machine attributes, then `next:` LAST — a pasteable
    // command has to run to the end of the parenthetical or a reader cannot tell where it stops. A5:
    // `extraAttrs` is the one section-specific fact (section [1] naming --pr-context's own cap), and it is an
    // ATTRIBUTE spelled beside the triple rather than the 68 B sentence it used to be spliced in as.
    std::string note = " (showing " + std::to_string( shown ) + " of " + std::to_string( rowTotal ) + " " + rowNoun;
    note += " — shown=" + std::to_string( shown ) + " total=" + std::to_string( rowTotal ) + " capped=1";
    note += std::string( extraAttrs );
    if( !nextInvocation.empty() )
    {
        note += "; next: " + std::string( nextInvocation );
    }
    return note + ")";
}

// The three facts --situ's two context sections need about the caller's window, as ONE parameter rather
// than three: writeSituation already sat at 6 parameters, over the bar, and three more would have been the
// largest single params regression in the round that is about not letting a listing grow silently.
// AF5: --situ's text twin of the <unused> rows — a header line, then one line per item; nothing when every item
// resolved. Called by writeSituation for a single root, and ONCE above the per-root sections under multi-root.
inline void writeSituUnusedBlock( std::FILE* out, std::span<const UnusedItem> unused )
{
    if( unused.empty() )
    {
        return;
    }
    rw::emitTo( out, "unused: {} listed item(s) not used — this report covers the other items only (not_indexed: a file under the root "
                     "the index does not hold, --skipped says why; not_found: no indexed path, symbol or file — deleted, renamed or "
                     "misspelled; near= the closest indexed path)\n", unused.size() );
    for( const UnusedItem& u : unused )
    {
        rw::emitTo( out, "  unused item={} reason={}{}{}\n", u.item.c_str(), u.reason, u.near.empty() ? "" : " near=", u.near.c_str() );
    }
}

struct SituPageArgs
{
    int              limit    = 0;    // 0 = the verb's own default row caps (8 and 8)
    int              offset   = 0;
    std::string_view selector;        // the caller's own --situ spelling, echoed back in `next:`
    std::span<const UnusedItem> unused;   // AF5: --situ=FILES items that resolved to nothing — named, never dropped
};

// The exact `--situ … --limit=N` that cuts nothing, built from the selector the caller was actually given so
// it pastes back verbatim (bare --situ reads the git diff; --situ=F1,F2 named its own files).
inline std::string situNextInvocation( std::string_view selector, std::size_t needed )
{
    // Echo the selector with each item's `:line` locator STRIPPED — the same normalization the verb applies
    // before resolving (stripLineLocator, §P8 seam 2) — so `--situ=F:1148` and `--situ=F` produce byte-identical
    // reports (selectorchaincheck arm d2) and the pasted follow-up is the canonical spelling, not the caller's.
    std::string verb = "--situ";
    if( !selector.empty() )
    {
        verb += "=";
        std::size_t start = 0;
        while( start <= selector.size() )
        {
            const std::size_t comma = selector.find( ',', start );
            const std::string_view item = selector.substr( start, comma == std::string_view::npos ? std::string_view::npos : comma - start );
            verb += std::string( stripLineLocator( item ) );
            if( comma == std::string_view::npos )
            {
                break;
            }
            verb += ",";
            start = comma + 1;
        }
    }
    return verb + " --limit=" + std::to_string( needed );
}

// ── L-D — a changed file's LEXICAL siblings ──────────────────────────────────────────────────────────
// The files that move WITH a changed file are usually its neighbours by NAME, and the caller-walk can reach
// none of them: a header does not call the source that implements it, an .inl is not indexed at all, and a
// harness the graph cannot link (a fixture-built test, a generated main) is reached by nothing. On the frozen
// question set (PLAN_OUTPUT_ROUTING_LOOP §1.5, lesson L-D) two answers were incomplete for exactly that
// reason. So section [1] lists them, and the rule is deliberately the dumbest one that is always right:
//
//   SAME DIRECTORY, and the same filename stem — or the stem-partner convention testmap.h already owns
//   (<stem>_test, test_<stem>, <Stem>Test, _unittest, _spec), so widget.cc names widget_test.cc.
//
// SAME DIRECTORY is load-bearing, not a performance trick: a same-stem file in another directory is a
// NAMESAKE, not a partner (RocksDB has db/version_set.cc and utilities/…/version_set_test.cc that are about
// different things), and listing namesakes would make the block noise on exactly the large corpora it is for.
//
// The candidate population is the crawl's, not the INDEX's: a `.inl`, `.ipp` or `.tcc` partner has no grammar
// in any build, so it never enters ing.files, and it is the sibling a C++ change most often has to edit. Those
// come from ing.crawlSkips.unsupported — whose ROW list is capped even though its count is exact, which is the
// one place this list can be short of the truth and is disclosed as unindexed_rows_floor=1 when it applies.
//
// STATIC BY CONSTRUCTION: no git, no graph, no history window. That is what makes it cheap, and it is also
// why it cannot leak a future commit into an answer about the present.
struct SituSiblings
{
    std::vector<std::string> paths;                   // the STORED spelling (relativized by the caller), path-ascending, unique
    bool                     unindexedRowsFloor = false;   // the crawl's unsupported-extension ROW list was itself cut
};

// dirOf is siblift.h's (the other same-directory lens) and the stem is mention.h's pathStem — both
// primitives already existed, and a third spelling of either is the clone --quality-delta reports.
// One changed file's test: same directory, and the same stem or testmap.h's stem-partner convention. Named
// so lexicalSiblings below reads as the two loops it is (candidates x changed files) rather than four levels.
inline bool isLexicalSiblingOf( std::string_view cand, std::string_view changed ) noexcept
{
    if( cand == changed || siblift_detail::dirOf( cand ) != siblift_detail::dirOf( changed ) )
    {
        return false;
    }
    return mention_detail::pathStem( cand ) == mention_detail::pathStem( changed )
        || isTestPartnerOf( cand, changed ) || isTestPartnerOf( changed, cand );
}

// ── the directory index the two loops below became ───────────────────────────────────────────────────
// Second review of #219 (scalability): lexicalSiblings was two nested loops — every candidate against every
// changed path, with isLexicalSiblingOf re-splitting BOTH paths into directory and stem on each pair — and
// the sibling ROW cap applies only after collection, so it bounded the ANSWER and never the work. That is
// O( ( F + U ) x C ), and C is not small on the changes this block exists for. Measured on the function
// itself, best of 3, on a real llvm-project path population grown to the 182,555-file rung by re-rooting
// whole copies of the tree, interleaved, best of 5: C=500 2.20 s, C=2,000 9.10 s. A --situ that spends
// nine seconds deciding which neighbours to NAME is not a mid-task report.
//
// SAME DIRECTORY is the rule's most selective clause, so the changed paths are indexed by directory once: a
// sorted vector and a lower_bound, never a std::map or std::unordered_map (CONTRIBUTING's container rule).
// Each candidate pays exactly one dirOf and one binary search, and a candidate in a directory nothing changed
// in costs nothing beyond that. Both views point into ing.files[], which outlives the vector built from them.
struct ChangedDirRow
{
    std::string_view dir;
    std::string_view path;
};

// Sorted by ( dir, path ): the directory is the lookup key, and ordering within a directory keeps the scan
// below deterministic without the caller having to think about it.
inline std::vector<ChangedDirRow> changedRowsByDir( const IngestResult& ing, const std::vector<char>& changedFile )
{
    std::vector<ChangedDirRow> rows;
    rows.reserve( 64 );
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        if( changedFile[f] )
        {
            rows.push_back( { siblift_detail::dirOf( ing.files[f] ), ing.files[f] } );
        }
    }
    // svLess on both string_view keys, not operator<: libstdc++'s string_view::_S_compare wraps n1 - n2
    // and aborts the Linux G1 leg (#344). svLess keeps operator<'s total order, so this sort and
    // hasLexicalSiblingIn's lower_bound below still name the same order (infra/sortutil.h's contract).
    std::sort( rows.begin(), rows.end(), []( const ChangedDirRow& a, const ChangedDirRow& b ) noexcept
               { return a.dir != b.dir ? rw::sortutil::svLess( a.dir, b.dir )
                                       : rw::sortutil::svLess( a.path, b.path ); } );
    return rows;
}

// Is any changed path in `cand`'s OWN directory a lexical sibling of it? This NARROWS the candidates by
// binary search; the rule itself is still isLexicalSiblingOf, called rather than restated, so it cannot drift
// from the paragraph that documents it.
inline bool hasLexicalSiblingIn( const std::vector<ChangedDirRow>& changedByDir, std::string_view cand )
{
    const std::string_view candDir = siblift_detail::dirOf( cand );
    const auto             first   = rw::sortutil::lowerBound( changedByDir.begin(), changedByDir.end(), candDir,
                                                       []( const ChangedDirRow& row, std::string_view dir ) noexcept { return rw::sortutil::svLess( row.dir, dir ); } );   // svLess: #344, the sort above names the same order
    for( auto it = first; it != changedByDir.end() && it->dir == candDir; ++it )
    {
        if( isLexicalSiblingOf( cand, it->path ) )
        {
            return true;
        }
    }
    return false;
}

// ADDITIVE, deliberately: a file may be BOTH a decl/def partner (symbol identity) and a lexical sibling
// (name), and the header/implementation pair is the commonest case of exactly that. Suppressing the overlap
// was tried and reverted — it removed `widget.h` from "the siblings of widget.cc", which is the one row a
// reader of this block is looking for, to save about 20 B. The two blocks answer two questions, and each
// answers its own whole.
inline SituSiblings lexicalSiblings( const IngestResult& ing, const std::vector<char>& changedFile )
{
    SituSiblings out;
    // The candidate order, the sort and the unique below are untouched by the directory index above, so the
    // rows and their order are identical to the two-loop form's.
    const std::vector<ChangedDirRow> changedByDir = changedRowsByDir( ing, changedFile );
    if( changedByDir.empty() )
    {
        return out;
    }
    const auto consider = [ & ]( std::string_view cand )
    {
        if( hasLexicalSiblingIn( changedByDir, cand ) )
        {
            out.paths.emplace_back( cand );
        }
    };
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        if( !changedFile[f] )
        {
            consider( ing.files[f] );
        }
    }
    for( const SkippedFile& sk : ing.crawlSkips.unsupported )
    {
        consider( sk.path );
    }
    rw::sortutil::sortUnique( out.paths );
    // Review of #219: this used to be gated on a NON-EMPTY result, and the emitter suppressed an empty
    // block — so when the crawl's 500-row cut removed the only candidate, the report said nothing at all.
    // That is the silent zero non-negotiable #3 forbids: the cut is a property of the CANDIDATE LIST, not
    // of the answer, so it is recorded whenever the row list was short and the block speaks even at zero.
    out.unindexedRowsFloor = ing.crawlSkips.unsupported.size() < ing.crawlSkips.unsupportedFiles;
    return out;
}

// ── THE SYMBOL-GRANULAR CHANGE SET — what the diff actually touched, not every symbol of every file it touched
//
// WHY. Field report (PR #302 thread, a 759-file Flask monolith): a two-function edit in a 37,000-line
// routes.py answered --situ with 117 suggested tests and a 1,414-symbol blast radius, unrelated payment and
// encounter tests ranked highly "because routes.py is shared". Reproduced on django at depth-1: a 3-line edit
// inside QuerySet.exists() answered 4,748 symbols across 442 files and 323 tests — most of the suite. The
// cause is granularity, not traversal: the caller walk seeded from EVERY symbol of every changed file, so one
// edited function in a shared monolith file dragged in every caller of every other function in it. The walk
// was never wrong; it was faithfully answering a question nobody asked.
//
// THE RULE. When git hunk evidence exists (working tree vs HEAD, diff --unified=0 — diffhunks.h's ONE-spawn
// whole-tree form), a symbol is IN the change set when a hunk's NEW-side range overlaps the symbol's
// working-tree span [line, line+loc-1]. Only BODY-BEARING symbols locate a hunk — Function and Method:
// an edit inside one propagates to its CALLERS, which the name-based graph models. Every other kind
// (Var/Field/Macro/Section/Class/Struct/Interface/ModuleScope/Other) does NOT locate: an edit to a
// declaration, constant, macro or class body propagates to its READERS and instantiators, which a call graph
// never models, so pretending to locate one would trade the tool's known blind spot for a silent miss.
//
// THE FALLBACK IS PER-FILE AND CONSERVATIVE — one unlocatable hunk returns its WHOLE FILE to the
// file-granular treatment this verb has always had:
//   * a hunk no body-bearing span overlaps  — a module-level statement, an import, a decorator line the
//     extractor's span does not cover, a class-body attribute default;
//   * newCount==0 — a DELETION. The removed symbol has no working-tree span to be located in, and its
//     callers are precisely the ones that break;
//   * no hunks for the file at all — a pure rename, a file the diff and the mask builder disagree about,
//     or git degraded (diffhunks.h's contract: degrade-only, empty = "no evidence", never "no change");
//   * a hunk only PARTLY inside body spans — one that also covers module-level lines (a statement right
//     below a function, a file-wide CRLF rewrite). Located means every non-blank new-side line sits inside a
//     body-bearing span; the module-level remainder seeds the file (maintainer round, CodeRabbit on #423);
//   * a hunk inside a member that callers reach through its CLASS — a constructor, destructor, dunder
//     (`__init__`, `__enter__`), initializer, or a property/getter/setter. Nobody calls `__init__` by name, so
//     seeding it walks zero callers and the gate would go green on an edit every user of the class feels.
//     The honest answer is the file-level one (maintainer round, owner-chosen: fall back, never guess a class).
// An EXPLICIT file list (`--situ=F`, `--test-gate=F`, the MCP `diff` argument) is never narrowed at all: the
// caller named FILES, and a working-tree hunk elsewhere in them says nothing about which symbols they meant.
// In every direction the failure mode is the OLD answer (a superset), never a narrower wrong one, and the
// report names which treatment applied — the honesty contract: a narrower answer must say what narrowed it.
//
// DETERMINISM: one git spawn; files visited in ascending fileId order; symbols marked through a mask and
// collected in ascending NodeId order; the HashMap bind only ever answers "which file does this diff path
// name" through gitmine.h's forEachBoundGitPath — the ONE join the numstat mask builder itself uses, so the
// hunks and the changed-file mask can never disagree about a path.

// Members whose callers reach the CLASS, not the member by name — the constructor spellings of every language
// the extractor indexes (Python `__init__`/`__new__`/`__post_init__`, PHP `__construct`, JS/TS `constructor`,
// Swift `init`/`deinit`, Ruby `initialize`); C++/Java/C# constructors are the owner's own name, tested below.
// Rust `new` and Go `NewT` are ordinary named functions that callers do name (measured), so they stay out.
inline constexpr std::string_view kClassEntryNames[] = { "__construct", "__destruct", "__init__", "__new__", "__post_init__",
                                                         "constructor", "deinit", "init", "initialize" };
static_assert( std::ranges::is_sorted( kClassEntryNames, rw::sortutil::svLess ), "kClassEntryNames is binary-searched: keep it sorted" );

// Is `s` entered through its class by NAME alone: a constructor/destructor/initializer spelling, any other
// Python dunder (`__enter__`, `__eq__`: invoked by a protocol, never by name — quality.h's dead-code note), or a
// member spelled as its owner (C++ `Widget::Widget`, Java/C# `Widget`, destructor `~Widget`).
inline bool isClassEntryByName( const Symbol& s ) noexcept
{
    const std::string_view n = s.name;
    if( n.empty() ) { return false; }
    if( rw::sortutil::binarySearch( kClassEntryNames, n, rw::sortutil::svLess ) || n.front() == '~' ) { return true; }
    if( n.size() > 4 && n.starts_with( "__" ) && n.ends_with( "__" ) ) { return true; }
    return !s.scope.empty() && n == scopeLastSegment( s.scope );
}

// One file's working-tree bytes, read at most once per run and only when a hunk needs them (coverage gaps,
// accessor decorators): the common narrowed edit never touches the disk beyond the index.
struct HunkSourceText
{
    const IngestResult& ing;
    std::uint32_t       fileId;
    std::string         scratch;
    const std::string*  text  = nullptr;
    std::vector<std::size_t> lineStart;   // byte offset of each 1-based line (index 0 = line 1)

    HunkSourceText( const IngestResult& i, std::uint32_t f ) : ing( i ), fileId( f ) {}
    const std::string& bytes()
    {
        if( !text )
        {
            text = lexicalScanText( ing, fileId, scratch );
            lineStart.push_back( 0 );
            for( std::size_t i = 0; i < text->size(); ++i )
            {
                if( ( *text )[i] == '\n' ) { lineStart.push_back( i + 1 ); }
            }
        }
        return *text;
    }
    // the text of 1-based `line` without its newline; empty view when out of range or unreadable
    std::string_view line( std::uint32_t n )
    {
        const std::string& t = bytes();
        if( n == 0 || n > lineStart.size() ) { return {}; }
        const std::size_t a = lineStart[n - 1];
        const std::size_t b = n < lineStart.size() ? lineStart[n] - 1 : t.size();
        return a <= b && b <= t.size() ? std::string_view( t ).substr( a, b - a ) : std::string_view();
    }
};

// A property / getter / setter, read off the declaration's own text (the extractor keeps no flag for it), by two
// language-neutral probes that cost nothing where they do not apply (a miss only means "narrow", a false hit only
// means "fall back"): a decorator line at or directly above the symbol that names `property` / `.setter` / `.getter` /
// `.deleter` (Python's `@property` family), and a `get` / `set` keyword right before the member's name on its line
// (JS/TS accessors). Callers read these as attributes, so the call graph has no edge to the member.
inline bool isAccessorDeclaration( const Symbol& s, HunkSourceText& src )
{
    if( s.kind != SymKind::Method && s.scope.empty() ) { return false; }   // a member: the extractor files some class members as Function with the class as scope
    const auto isDecorator = [ & ]( std::uint32_t ln ) { const std::string_view t = trimWs( src.line( ln ) ); return !t.empty() && t.front() == '@'; };
    const auto namesAccessor = [ & ]( std::uint32_t ln )
    {
        const std::string_view t = trimWs( src.line( ln ) );
        return t.find( "property" ) != std::string_view::npos || t.find( ".setter" ) != std::string_view::npos
            || t.find( ".getter" ) != std::string_view::npos || t.find( ".deleter" ) != std::string_view::npos;
    };
    // The symbol's line is its `def` — or, when the extractor starts a decorated def at its first decorator, a
    // decorator line itself. Either way the decorator run is the contiguous `@` lines around that line.
    for( std::uint32_t k = 1; k < 8 && k < s.line && isDecorator( s.line - k ); ++k )
    {
        if( namesAccessor( s.line - k ) ) { return true; }
    }
    for( std::uint32_t ln = s.line; ln < s.line + 8 && isDecorator( ln ); ++ln )
    {
        if( namesAccessor( ln ) ) { return true; }
    }
    const std::string_view ln  = src.line( s.line );
    const std::size_t      pos = ln.find( s.name );
    if( pos == std::string_view::npos ) { return false; }
    const std::string_view before = trimWs( ln.substr( 0, pos ) );
    for( const std::string_view kw : { std::string_view( "get" ), std::string_view( "set" ) } )
    {
        if( before.ends_with( kw ) && ( before.size() == kw.size() || before[before.size() - kw.size() - 1] == ' ' ) )
        {
            return true;
        }
    }
    return false;
}

// Is every NON-BLANK new-side line of the hunk [hStart, hEnd] inside one of `spans` (sorted by start, the
// overlapping body spans already clipped to the hunk)? A gap of blank lines (the separator between two functions
// a hunk straddles) is covered; a gap holding any other line is module-level text the narrowing must not drop.
inline bool hunkFullyInBodies( const std::vector<std::pair<std::uint32_t, std::uint32_t>>& spans, std::uint32_t hStart,
                               std::uint32_t hEnd, HunkSourceText& src )
{
    std::uint32_t next = hStart;   // first line not yet accounted for
    const auto    gapIsBlank = [ & ]( std::uint32_t a, std::uint32_t b )
    {
        for( std::uint32_t ln = a; ln <= b; ++ln )
        {
            if( !trimWs( src.line( ln ) ).empty() ) { return false; }
        }
        return true;
    };
    for( const auto& [ a, b ] : spans )
    {
        if( a > next && !gapIsBlank( next, a - 1 ) ) { return false; }
        next = std::max( next, b + 1 );
    }
    return next > hEnd || gapIsBlank( next, hEnd );
}

struct SymbolChangeSet
{
    std::vector<NodeId> changedSyms;         // ascending NodeId — the caller walk's seeds
    std::vector<char>   symMask;             // parallel to ing.symbols, 1 = seed
    std::size_t         fileSymbols       = 0;   // every symbol of every changed file (the file-granular count)
    std::size_t         hunksTotal        = 0;   // hunks the diff held for the changed files
    std::size_t         hunksLocated      = 0;   // of those, the ones inside a body-bearing symbol's span
    std::size_t         hunksUnlocated    = 0;   // of those, the ones that forced a file back to file-granular
    std::size_t         filesNarrowed     = 0;   // changed files seeded from their located symbols only
    std::size_t         filesFileGranular = 0;   // changed files kept whole (fallback / no evidence)
    std::vector<std::uint32_t> wholeFiles;       // SITU-NAME: the fileIds behind filesFileGranular, ascending — --situ's changed: rows
    bool                evidence          = false;   // the whole-tree hunk spawn succeeded
};

// granularity=symbol when every changed file narrowed, =file when none did, =mixed in between. The label is
// the report's one-word answer to "how much did the hunk evidence decide this change set".
inline const char* changeGranularityLabel( std::size_t narrowed, std::size_t fileGranular ) noexcept
{
    if( narrowed && !fileGranular ) { return "symbol"; }
    if( !narrowed )                 { return "file"; }
    return "mixed";
}

// One changed file's hunks located against its symbols. `mark` is parallel to the file's symbol list.
struct FileHunkLocation
{
    std::vector<char> mark;
    std::size_t       located   = 0;
    std::size_t       unlocated = 0;
};

// A hunk is LOCATED when it (1) lies wholly inside body-bearing spans (hunkFullyInBodies), and (2) touches no
// member callers reach through its class (isClassEntryByName / isAccessorDeclaration). Anything else is
// unlocated and returns the whole file to the file-granular treatment. EVERY overlapping body-bearing symbol,
// inner and enclosing, is marked: a nested def's edit changes its outer function too.
inline FileHunkLocation locateHunksInFile( const IngestResult& ing, std::uint32_t fileId, const std::vector<NodeId>& syms,
                                           const std::vector<DiffHunk>& hunks )
{
    FileHunkLocation out;
    out.mark.assign( syms.size(), 0 );
    HunkSourceText src( ing, fileId );   // bytes read lazily: only a gap check or an accessor probe pays for them
    std::vector<std::pair<std::uint32_t, std::uint32_t>> spans;
    for( const DiffHunk& h : hunks )
    {
        if( h.newCount == 0 )
        {
            ++out.unlocated;   // deletion: nothing on the NEW side to locate in — the removed symbol's callers are exactly the risk
            continue;
        }
        const std::uint32_t hStart = h.newStart;
        const std::uint32_t hEnd   = h.newStart + h.newCount - 1;
        spans.clear();
        bool viaClass = false;
        for( std::size_t idx = 0; idx < syms.size(); ++idx )
        {
            const Symbol& s = ing.symbols[ syms[idx] ];
            if( !ReceiverEvidence::callableKind( s.kind ) || s.line == 0 )   // body-bearing: function or method — the one test (receiverevidence.h)
            {
                continue;
            }
            const std::uint32_t sEnd = s.line + ( s.loc > 0 ? s.loc - 1 : 0 );
            if( s.line <= hEnd && hStart <= sEnd )
            {
                out.mark[idx] = 1;
                spans.emplace_back( std::max( s.line, hStart ), std::min( sEnd, hEnd ) );
                viaClass = viaClass || isClassEntryByName( s ) || isAccessorDeclaration( s, src );
            }
        }
        std::sort( spans.begin(), spans.end() );
        if( !spans.empty() && !viaClass && hunkFullyInBodies( spans, hStart, hEnd, src ) ) { ++out.located; } else { ++out.unlocated; }
    }
    return out;
}

inline SymbolChangeSet computeSymbolChangeSet( const std::string& root, const IngestResult& ing,
                                               const std::vector<char>& changedFile,
                                               std::uint32_t onlyRoot = UINT32_MAX,   // multi-root §5: bind this root's diff paths only
                                               bool narrow = true,    // false for an EXPLICIT file list: no spawn, every changed file stays whole
                                               const HunkDiffAll* readHunks = nullptr )   // the caller already ran the one diff (DONE-VERDICT): no spawn
{
    SymbolChangeSet     out;
    const std::uint32_t N = std::uint32_t( ing.symbols.size() );
    out.symMask.assign( N, 0 );

    std::vector<std::uint32_t> changedFiles;
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ) && f < changedFile.size(); ++f )
    {
        if( changedFile[f] )
        {
            changedFiles.push_back( f );
        }
    }
    if( changedFiles.empty() )
    {
        return out;
    }

    // the changed files' symbols, bucketed per file (one pass, NodeId-ascending within each bucket)
    std::vector<std::vector<NodeId>> symsByFile( ing.files.size() );
    for( NodeId i = 0; i < N; ++i )
    {
        const std::uint32_t f = ing.symbols[i].fileId;
        if( f < changedFile.size() && changedFile[f] )
        {
            symsByFile[f].push_back( i );
            ++out.fileSymbols;
        }
    }

    // ONE spawn for the whole working tree, bound to fileIds through the mask builder's own join. An explicit
    // file list skips it (`narrow` false): `all` stays empty and `evidence` false, so every file is kept whole.
    const HunkDiffAll  spawned = narrow && readHunks == nullptr ? gitDiffHunksAllVsHead( root ) : HunkDiffAll{};
    const HunkDiffAll& all     = narrow && readHunks != nullptr ? *readHunks : spawned;
    out.evidence          = all.ok;
    HashMap<std::uint32_t, const std::vector<DiffHunk>*> hunksByFile;
    if( all.ok && !all.byPath.empty() )
    {
        // GENERIC lambda, deliberately (the mapChurnCountsOntoFiles pattern): unordered_dense's value_type is
        // pair<Key, Value> with a NON-const key, so a concrete pair<const string, …> parameter would bind
        // through a per-entry TEMPORARY — and the stored &entry.second would dangle the moment the callback
        // returned. `const auto&` binds the map's own value; all.byPath outlives every use below and receives
        // no further inserts, so the pointers stay put.
        forEachBoundGitPath( all.byPath, ing, onlyRoot,
                             [ & ]( std::uint32_t fileId, const auto& entry )
                             { hunksByFile.emplace( fileId, &entry.second ); } );   // first binding wins; the join is one-file-per-path by construction
    }

    for( const std::uint32_t f : changedFiles )
    {
        const auto                          hit   = hunksByFile.find( f );
        const std::vector<DiffHunk>* const  hunks = hit != hunksByFile.end() ? hit->second : nullptr;
        bool                                narrowed = false;
        if( hunks && !hunks->empty() )
        {
            out.hunksTotal += hunks->size();
            const FileHunkLocation loc = locateHunksInFile( ing, f, symsByFile[f], *hunks );
            out.hunksLocated += loc.located;
            out.hunksUnlocated += loc.unlocated;
            if( loc.unlocated == 0 )
            {
                narrowed = true;   // every hunk located ⇒ at least one symbol marked, by construction of locateHunksInFile
                for( std::size_t idx = 0; idx < symsByFile[f].size(); ++idx )
                {
                    if( loc.mark[idx] )
                    {
                        out.symMask[ symsByFile[f][idx] ] = 1;
                    }
                }
                ++out.filesNarrowed;
            }
        }
        if( !narrowed )
        {
            for( const NodeId i : symsByFile[f] )
            {
                out.symMask[i] = 1;
            }
            ++out.filesFileGranular;
            out.wholeFiles.push_back( f );
        }
    }

    out.changedSyms.reserve( out.fileSymbols );
    for( NodeId i = 0; i < N; ++i )
    {
        if( out.symMask[i] )
        {
            out.changedSyms.push_back( i );
        }
    }
    return out;
}

// Section [1]'s decl/def rows and section [3]'s empty-co-change line, as their own emitters: writeSituation
// is already this file's largest function and the quality bar counts what a caller ADDS to it, so a fact that
// is nameable gets a name. `pathRel` is the caller's own root-relative spelling, passed in rather than
// re-derived, so the rows here cannot disagree with the rows around them.
template <typename PathRelFn>
inline void writeSituDeclDefRows( std::FILE* out, const std::vector<DeclDefPartner>& partnerFiles, PathRelFn pathRel )
{
    if( partnerFiles.empty() )
    {
        return;
    }
    // A5: the 229 B sentence said one nameable thing the reader could not otherwise know — these rows are
    // NOT transitive dependents, so they are absent from the [1] list below. That is not_dependents=1.
    rw::emitTo( out, "        decl/def partners ({}) not_dependents=1{} — symbols declared there and defined here, or the reverse (header/impl, stub, partial class); "
                       "NOT transitive dependents, so they are absent from the list below:\n",
                  partnerFiles.size(), situShowingNote( kSituPartnerFileRowsShown, partnerFiles.size(), "files" ).c_str() );
    for( std::size_t i = 0; i < partnerFiles.size() && i < kSituPartnerFileRowsShown; ++i )
    {
        const std::string_view pp = pathRel( partnerFiles[i].fileId );
        rw::emitTo( out, "        {}  ({} shared symbols)\n", std::string_view( pp.data(), pp.size() ), partnerFiles[i].shared );
    }
}

// L-D's rows. `pathRel` takes a STORED path rather than a fileId, because an unindexed sibling (.inl/.ipp)
// has no fileId at all — the one place this report names a file the index does not hold.
template <typename PathRelStrFn>
inline void writeSituSiblingRows( std::FILE* out, const SituSiblings& sibs, PathRelStrFn pathRel, const SituPageArgs& page )
{
    // Review of #219: an empty list is NOT nothing to say when the candidate list itself was cut — that zero
    // is a floor, and a floor a reader cannot see is a confident wrong answer. Silence is kept only for the
    // honest empty: nothing found, and nothing was hidden from the search.
    if( sibs.paths.empty() && !sibs.unindexedRowsFloor )
    {
        return;
    }
    // …and the block does NOT take section [1]'s offset. Review of #219: it did, so `--situ=F --offset=20`
    // printed "shown=0 total=9 capped=1" with a next= offering --limit=9 — relief that cannot restore rows an
    // OFFSET removed — and --offset=7 dropped six rows silently. This is a small fixed block with a cap and
    // --limit, like the decl/def partner rows above it, not a paged listing.
    const std::size_t cap   = effectiveRowCap( page.limit, int( kSituSiblingRowsShown ) );
    const std::size_t shown = sibs.paths.size() < cap ? sibs.paths.size() : cap;
    rw::emitTo( out, "        lexical siblings ({}){}{} — same directory and stem as a changed file (its header/impl partner, its test, its .inl): "
                       "NOT transitive dependents, so they are absent from the list below; lexical and static, never a graph result{}\n",
                  sibs.paths.size(),
                  " not_dependents=1",
                  situShowingNote( shown, sibs.paths.size(), "files",
                                   situNextInvocation( page.selector, sibs.paths.size() ) ).c_str(),
                  sibs.unindexedRowsFloor
                      ? " — unindexed_rows_floor=1: the crawl rows at most 500 unreadable-extension files, and it hit that cut here, "
                        "so a sibling no grammar can read may be missing and this count is a FLOOR"
                      : "" );
    for( std::size_t i = 0; i < shown; ++i )
    {
        const std::string_view rp = pathRel( sibs.paths[i] );
        rw::emitTo( out, "        {}\n", std::string_view( rp.data(), rp.size() ) );
    }
}

// SITU-NAME-CHANGED (VERB-AUDIT-2 gap 2, 11-27): the report named only the change's DEPENDENTS — "2 changed file(s)",
// then a changed_symbols= count — so "what did I change" cost an agent `git diff --stat` plus a grep for the
// functions, 4 of 4 audit repos. The changed: rows answer it first: one row per seed symbol (path:first-last
// name) with its direct-caller files outside the diff, one row per file kept whole (file-granular), every cut
// named with the call that lifts it (lesson 1: a short shape names what it leaves out).
inline constexpr std::size_t kSituChangedRowsShown   = 8;   // changed: rows; a raisable DEFAULT (--limit=N)
inline constexpr std::size_t kSituChangedCallerFiles = 3;   // direct-caller files named per seed row

// One seed's direct-caller files outside the diff, most caller symbols first, then path.
inline std::vector<std::pair<std::uint32_t, std::uint32_t>> situDirectCallerFiles( const IngestResult& ing, const Graph& g, NodeId seed,
                                                                                   const std::vector<char>& changedFile )
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> files;   // (fileId, caller symbols)
    const auto* ro = g.inEdges.rowOffsets();
    const auto* ci = g.inEdges.colIndices();
    if( seed >= g.inEdges.rows() )
    {
        return files;
    }
    for( std::uint32_t k = ro[seed]; k < ro[seed + 1]; ++k )
    {
        const NodeId c = ci[k];
        if( c >= ing.symbols.size() || c == seed )
        {
            continue;
        }
        const std::uint32_t f = ing.symbols[c].fileId;
        if( f < changedFile.size() && changedFile[f] )
        {
            continue;
        }
        const auto it = std::find_if( files.begin(), files.end(), [ f ]( const auto& e ) { return e.first == f; } );
        if( it == files.end() )
        {
            files.emplace_back( f, 1 );
        }
        else
        {
            ++it->second;
        }
    }
    std::sort( files.begin(), files.end(), [ & ]( const auto& a, const auto& b )
               { return a.second != b.second ? a.second > b.second : ing.files[a.first] < ing.files[b.first]; } );
    return files;
}

// "It worked yesterday": the edit that broke it may already be COMMITTED, and a diff vs HEAD never sees it. The
// last commit, first-parent, paths relative to the root — named on one line, never walked (the [1]-[3] sections
// stay the working-tree answer). A parentless HEAD (a root commit, a shallow clone's boundary) has no "last change"
// to name, so the line is omitted rather than listing the whole tree as changed.
inline constexpr std::size_t kSituLastCommitFilesShown   = 3;    // last commit: files named before "+K"
inline constexpr std::size_t kSituLastCommitSubjectBytes = 60;   // last commit: subject bytes before "…"

struct SituLastCommit
{
    std::string              sha7;
    std::string              subject;
    std::vector<std::string> paths;
    std::string              unread;   // why git log gave no answer ("" for a parentless HEAD: nothing to name)
    bool                     ok = false;
};

// Why a git log read gave no answer, named for the "last commit: unread (REASON)" line ("" when it did answer).
inline std::string situLastCommitUnreadReason( const GitCommandLines& r )
{
    if( !r.isStarted )
    {
        return "git did not start";
    }
    if( r.abandoned )
    {
        return "the read was abandoned";
    }
    if( r.status != 0 )
    {
        return "git log exit " + std::to_string( decodedExitCode( r.status ) );
    }
    return r.lines.empty() ? "git log printed nothing" : "";
}

// The subject as it prints inside quotes: '"' and '\\' escaped, cut to kSituLastCommitSubjectBytes. The cut is taken between
// whole source characters, so it never splits a UTF-8 sequence or an escape (`\\"` is one character: CodeRabbit #856).
inline std::string situLastCommitQuotedSubject( std::string_view subject )
{
    std::string quoted;
    std::size_t lastWhole = 0;   // quoted's size at the last character boundary that fits the cut
    bool        over      = false;
    for( std::size_t i = 0; i < subject.size(); ++i )
    {
        const char c = subject[i];
        if( ( static_cast<unsigned char>( c ) & 0xC0 ) != 0x80 && quoted.size() <= kSituLastCommitSubjectBytes )
        {
            lastWhole = quoted.size();   // a character starts here: everything before it is whole
        }
        if( c == '"' || c == '\\' )
        {
            quoted += '\\';
        }
        quoted += c;
        over = over || quoted.size() > kSituLastCommitSubjectBytes;
    }
    if( !over )
    {
        return quoted;
    }
    quoted.resize( lastWhole );
    return quoted + "…";
}

inline SituLastCommit situLastCommit( const std::string& root )
{
    SituLastCommit  out;
    const auto      r = gitCommandLines( gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root )
                                         + " log -1 -m --first-parent --relative --no-ext-diff --no-textconv --no-color --format=%h%x09%P%x09%s --name-only HEAD 2>/dev/null" );
    out.unread = situLastCommitUnreadReason( r );
    if( !out.unread.empty() )
    {
        return out;
    }
    const std::string& head = r.lines.front();
    const std::size_t  t1   = head.find( '\t' );
    const std::size_t  t2   = t1 == std::string::npos ? std::string::npos : head.find( '\t', t1 + 1 );
    if( t2 == std::string::npos || t2 == t1 + 1 )   // no parents: nothing to diff against
    {
        return out;
    }
    out.sha7    = head.substr( 0, t1 );
    out.subject = situLastCommitQuotedSubject( std::string_view( head ).substr( t2 + 1 ) );
    out.paths.assign( r.lines.begin() + 1, r.lines.end() );
    out.ok = true;
    return out;
}

inline void writeSituLastCommitLine( std::FILE* out, const std::string& root )
{
    const SituLastCommit lc = situLastCommit( root );
    if( !lc.ok )
    {
        if( !lc.unread.empty() )   // a failed read is said, never left looking like a parentless HEAD
        {
            rw::emitTo( out, "  last commit: unread ({}); a change already committed is not named here (both: --pr-context=HEAD~1)\n", lc.unread );
        }
        return;
    }
    std::string files;
    for( std::size_t i = 0; i < lc.paths.size() && i < kSituLastCommitFilesShown; ++i )
    {
        files += ( i ? ", " : ": " ) + lc.paths[i];
    }
    if( lc.paths.size() > kSituLastCommitFilesShown )
    {
        files += " +" + std::to_string( lc.paths.size() - kSituLastCommitFilesShown );   // the cut, named as a count; --pr-context=HEAD~1 lists them all
    }
    rw::emitTo( out, "  last commit: {} \"{}\" — {} file(s){}; committed, so outside this diff (both: --pr-context=HEAD~1)\n",
                lc.sha7, lc.subject, lc.paths.size(), files );
}

// One changed: row — a seed symbol, or a whole file (sym = kNoNode) when its hunks could not be located.
struct SituChangedRow
{
    std::uint32_t fileId;
    NodeId        sym;
};

// The rows in path order, then line within a file; whole-file rows first in their file (they have no line).
inline std::vector<SituChangedRow> situChangedRows( const IngestResult& ing, const SymbolChangeSet& scs )
{
    std::vector<char>           whole( ing.files.size(), 0 );
    std::vector<SituChangedRow> rows;
    for( const std::uint32_t f : scs.wholeFiles )
    {
        whole[f] = 1;
        rows.push_back( SituChangedRow{ f, kNoNode } );
    }
    for( const NodeId n : scs.changedSyms )
    {
        if( !whole[ ing.symbols[n].fileId ] )
        {
            rows.push_back( SituChangedRow{ ing.symbols[n].fileId, n } );
        }
    }
    const auto lineOf = [ & ]( const SituChangedRow& r ) { return r.sym == kNoNode ? 0u : ing.symbols[r.sym].line; };
    std::sort( rows.begin(), rows.end(), [ & ]( const SituChangedRow& a, const SituChangedRow& b )
               {
                   if( a.fileId != b.fileId )
                   {
                       return ing.files[a.fileId] < ing.files[b.fileId];
                   }
                   return lineOf( a ) != lineOf( b ) ? lineOf( a ) < lineOf( b ) : a.sym < b.sym;
               } );
    return rows;
}

// What the changed: rows read besides the change set itself.
struct SituChangeContext
{
    const IngestResult&      ing;
    const Graph&             g;
    const std::vector<char>& changedFile;
};

// `path:first-last name ← caller files` for a seed; the caller list names its cut and the call that lifts it.
template <typename PathRelFn>
inline std::string situSeedRowText( const SituChangeContext& cx, NodeId seed, PathRelFn pathRel )
{
    const Symbol&       s    = cx.ing.symbols[seed];
    const std::uint32_t last = s.loc > 1 ? s.line + s.loc - 1 : s.line;
    std::string         text = std::string( pathRel( s.fileId ) ) + ":" + std::to_string( s.line ) + "-" + std::to_string( last ) + " "
                             + ( s.scope.empty() || s.scope == s.name ? s.name : s.scope + "." + s.name );
    const auto          callers = situDirectCallerFiles( cx.ing, cx.g, seed, cx.changedFile );
    for( std::size_t c = 0; c < callers.size() && c < kSituChangedCallerFiles; ++c )
    {
        text += c == 0 ? " ← " : ", ";
        text += pathRel( callers[c].first );
    }
    if( callers.size() > kSituChangedCallerFiles )
    {
        text += " +" + std::to_string( callers.size() - kSituChangedCallerFiles ) + " (--callers=" + s.name + ")";
    }
    return text;
}

template <typename PathRelFn>
inline void writeSituChangedRows( std::FILE* out, const SituChangeContext& cx, const SymbolChangeSet& scs, PathRelFn pathRel,
                                  const SituPageArgs& page )
{
    const std::vector<SituChangedRow> rows = situChangedRows( cx.ing, scs );
    std::size_t                       nFiles = 0;
    for( std::size_t i = 0; i < rows.size(); ++i )
    {
        nFiles += ( i == 0 || rows[i].fileId != rows[i - 1].fileId ) ? 1 : 0;
    }
    const std::string wholeNote = scs.wholeFiles.empty() ? std::string() : ", " + std::to_string( scs.wholeFiles.size() ) + " kept whole";
    rw::emitTo( out, "  changed: {} file(s), {} symbol(s){} — what the diff touched; \"← f\" = direct-caller files outside the diff\n",
                nFiles, rows.size() - scs.wholeFiles.size(), wholeNote );
    std::vector<std::uint32_t> seedsInFile( cx.ing.files.size(), 0 );   // a whole-file row prints its own seed count
    for( const NodeId n : scs.changedSyms )
    {
        ++seedsInFile[ cx.ing.symbols[n].fileId ];
    }
    const std::size_t shown = std::min( rows.size(), std::size_t( effectiveRowCap( page.limit, int( kSituChangedRowsShown ) ) ) );
    for( std::size_t i = 0; i < shown; ++i )
    {
        if( rows[i].sym == kNoNode )
        {
            rw::emitTo( out, "        {} (whole file: {} symbols)\n", pathRel( rows[i].fileId ), seedsInFile[ rows[i].fileId ] );
            continue;
        }
        rw::emitTo( out, "        {}\n", situSeedRowText( cx, rows[i].sym, pathRel ) );
    }
    if( rows.size() > shown )
    {
        rw::emitTo( out, "        +{} more: {}\n", rows.size() - shown, situNextInvocation( page.selector, rows.size() ) );
    }
}

// F2: the two causes the old "(none, or no git history)" conflated, told apart by the only fact that
// separates them — how many commits the window actually contained.
// `bulkSkipped`: the window's commits the 30-file cut left out. A window whose every commit was bulk mined 0 sets, and that zero is
// the cut's, not missing history, so the line says which.
inline void writeSituEmptyCochangeLine( std::FILE* out, std::size_t coCommits, std::uint32_t bulkSkipped = 0 )
{
    if( coCommits == 0 && bulkSkipped > 0 )
    {
        rw::emitTo( out, "        (the window above held {} commits, every one over 30 indexed files and left out as bulk — this zero is NOT a "
                         "measurement of coupling)\n", bulkSkipped );
        return;
    }
    if( coCommits == 0 )
    {
        rw::emitRaw( out, "        (the window above mined 0 commits — no git history reached it, so this zero is NOT a measurement of coupling)\n" );
        return;
    }
    rw::emitTo( out, "        (none — {} commits were mined and none co-edited a file outside your diff)\n", coCommits );
}

inline void writeSituation( std::FILE* out, const std::string& root, const IngestResult& ing, const Graph& g,
                            const std::vector<char>& changedFile,
                            std::uint32_t onlyRoot = UINT32_MAX,   // multi-root §5: co-change mined within that root only
                            SituPageArgs page = {} )   // C1 F-10: sections [1] and [3] page; section [2] is the answer and never does
{
    const std::uint32_t F = std::uint32_t( ing.files.size() );

    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h) — this is
    // plain text, not XML/JSON, so there is no attribute to carry root= on; the disclosure is instead the
    // leading line printed just below, the ONE place the absolute root is spelled (honesty rule: recoverable
    // from the document, same as every structured verb's root= attribute).
    const bool         situSingleRoot = ing.realPaths.empty();
    const std::string  situRootPrefix = situSingleRoot ? rw::sarif::rootPrefixOf( root ) : std::string();
    // L-D names one kind of file the index does not hold (an unindexed .inl sibling), so the relativizer is
    // split in two: the STORED-path form is the primitive, and the fileId form is that same call.
    const auto          situPathRelStr = [ & ]( std::string_view p ) -> std::string_view
    {
        return situSingleRoot ? rw::sarif::rootRelativeUri( p, situRootPrefix ) : p;
    };
    const auto          situPathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return situPathRelStr( ing.files[ fileId ] );
    };

    std::uint32_t       nChanged = 0;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( changedFile[f] )
        {
            ++nChanged;
        }
    }
    // THE SYMBOL-GRANULAR CHANGE SET (computeSymbolChangeSet above): the seeds are the symbols the diff
    // actually touched when hunk evidence locates them, else — per file, conservatively — every symbol of the
    // file, which is exactly the pre-narrowing set. ONE implementation, shared with computeSituationFacts,
    // so this report and its MCP twin cannot disagree about what "the change" is.
    const bool                    situDiffForm = page.selector.empty();   // the git-diff form (bare --situ), not a named --situ=FILES list
    const SymbolChangeSet         scs         = computeSymbolChangeSet( root, ing, changedFile, onlyRoot, situDiffForm );   // a named --situ=FILES list is never narrowed
    const std::vector<NodeId>&    changedSyms = scs.changedSyms;

    rw::emitTo( out, "ripwire situational-awareness — {} changed file(s), {} symbols in them\n", nChanged, scs.fileSymbols );
    if( situSingleRoot )
    {
        rw::emitTo( out, "root: {}\n", root.c_str() );
    }
    // M10: this report reads git (the diff itself, plus an 18-month co-change mine below) and, before this
    // fix, carried no anchor at all — an agent quoting its numbers into a handoff had nothing checkable to
    // pin them to. Plain text, so this is a line, not an attribute; "" (non-git root) omits the line
    // entirely, same convention as every XML sibling's at= omission.
    const std::string situAtStamp = gitstamp::stampAt( root );
    if( !situAtStamp.empty() )
    {
        rw::emitTo( out, "at: {}\n", situAtStamp.c_str() );
    }
    // AF5: the --situ=FILES items this report could not use, before anything that answers for the rest — and
    // before the early return below, so a report with nothing to analyze still names what it was not given.
    writeSituUnusedBlock( out, page.unused );
    if( changedSyms.empty() )
    {
        // §L10b LOW tail: this one line used to fire for two DIFFERENT reasons under the same wording —
        // nChanged==0 (a clean working tree; git diff HEAD returned nothing) and nChanged>0 with every
        // changed file carrying no indexed symbol (doc-only / config-only edits). The zero-diff case reads
        // as though changed files exist but lack symbols, which is false when there are no changed files
        // at all. The MCP JSON twin (mcpverbs.h) already split this correctly; the CLI text form did not.
        if( nChanged == 0 )
        {
            rw::emitRaw( out, "  (0 changed files — working tree is clean, nothing to analyze)\n" );
            if( situDiffForm )
            {
                writeSituLastCommitLine( out, root );   // SITU-NAME: a clean tree's last change is the commit
            }
        }
        else
        {
            rw::emitTo( out, "  (no indexed symbols in the {} changed file(s) — nothing to analyze)\n", nChanged );
        }
        return;
    }

    // SITU-NAME: what changed, before what depends on it — on the git-diff form only: an explicit --situ=FILES list
    // already names its files (the caller typed them) and is never narrowed, so the rows would only restate it.
    if( situDiffForm )
    {
        writeSituChangedRows( out, SituChangeContext{ ing, g, changedFile }, scs, situPathRel, page );
        writeSituLastCommitLine( out, root );
    }

    // THE GRANULARITY DISCLOSURE — the honesty half of the narrowing above: a narrower answer must say what
    // narrowed it, and a fallback must say the superset is back. granularity= reads as one word (symbol /
    // file / mixed, changeGranularityLabel); the counts audit it; evidence=0 rides ONLY when no hunk evidence
    // was used — the spawn failed, or an explicit FILES list (never narrowed) skipped it (the attribute⇒clause convention the floor line's graph_unindexed= uses). Every number
    // here is exact — a zero is "none found" (no hunks located) never "none exists" (the diff held none).
    rw::emitTo( out, "  change_set: granularity={} changed_symbols={} file_symbols={} files_narrowed={} files_file_granular={} diff_hunks={} diff_hunks_located={} diff_hunks_unlocated={}{}"
                     " — seeds = symbols a diff -U0-vs-HEAD hunk overlaps (function/method body spans only); "
                     "an unlocated hunk (module-level, deletion, rename) returns its file to file-granular\n",
                   changeGranularityLabel( scs.filesNarrowed, scs.filesFileGranular ), scs.changedSyms.size(), scs.fileSymbols,
                   scs.filesNarrowed, scs.filesFileGranular, scs.hunksTotal, scs.hunksLocated, scs.hunksUnlocated,
                   scs.evidence ? "" : " evidence=0" );

    // (1) blast radius — transitive callers (everything that reaches the changed symbols), per non-changed file
    std::vector<std::uint32_t> situDepth;   // H2H-Graft F1: the SAME walk, keeping hops for the [2] rows
    const std::vector<NodeId>  reach = transitiveCallersDepth( g, changedSyms, &situDepth );
    std::vector<std::uint32_t> fileReachers( F, 0 );
    for( NodeId n : reach )
    {
        if( !changedFile[ing.symbols[n].fileId] )
        {
            ++fileReachers[ing.symbols[n].fileId];
        }
    }
    std::vector<std::uint32_t> affected;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( fileReachers[f] )
        {
            affected.push_back( f );
        }
    }
    std::sort( affected.begin(), affected.end(), [ & ]( std::uint32_t a, std::uint32_t b )
               { return fileReachers[a] != fileReachers[b] ? fileReachers[a] > fileReachers[b] : ing.files[a] < ing.files[b]; } );
    // §A3b: the row list below stays capped at 8 — --situ is a fixed report,
    // not a paging verb (§A3a is the one that migrated) — but the header now SAYS so, the same "showing N of M"
    // convention --report's god-files section already uses three lines of code away, so a reader isn't left
    // to notice on their own that 17 files summed to only 58 of 68 symbols.
    // §B3 knock-on GAP: this used to say "(showing 8; full list: --pr-context)" — but pr-context's own
    // per-file <impact> list is ALSO capped (at 20, disclosed via shown=/capped=, §B3), so it never printed
    // a "full list" either. Reworded to what pr-context actually gives: a capped list of its own, per file.
    // §B12.1: "(showing 8" carried neither a UNIT nor a remainder, so a reader who noticed the 8 rows summed
    // to 59 of the stated 69 symbols had no way to tell whether 8 counted files, symbols or something else.
    // "showing 8 of 17 files" self-explains the gap without a second sentence.
    // C1 F-10: the window is pageview.h's, so --limit=N raises the 8 and --offset=M pages it.
    const PageWindow  blastPage  = pageWindow( affected.size(), effectiveRowCap( page.limit, int( kSituBlastFilesShown ) ), page.offset );
    const std::size_t blastShown = blastPage.end - blastPage.begin;
    const std::string blastNote = situShowingNote( blastShown, affected.size(), "files",
                                                   situNextInvocation( page.selector, affected.size() ),
                                                   " prcontext_cap=20 (--pr-context's own per-file list is cut at 20 too)" );
    // R2-AF (round 2, answer-first ordering, owner-approved): the decl/def partner and lexical-sibling
    // blocks print BEFORE the [1] blast radius header line — both are LOOKUPS ("what else has to change
    // with this file", "what sits beside it"), not blast-radius members, so a reader gets the cheap answer
    // before paying for the header's counts. The blast radius line itself moves AS A WHOLE (every cap and
    // count it carries is unchanged, only its position is), and everything that reads as its own
    // continuation — the graph-count gauge line, then the affected-file rows — stays right after it,
    // exactly as before this lane. F3: the decl/def partner FIRST of the two — it is the answer to "what
    // else has to change with this file" that the dependent-symbol ranking below can never produce, because
    // a header does not depend on its own source.
    const std::vector<DeclDefPartner> situPartners = declDefPartners( ing, changedFile );
    writeSituDeclDefRows( out, situPartners, situPathRel );
    // L-D: the lexical neighbours of the changed files, which the caller walk above can never reach.
    const SituSiblings situSibs = lexicalSiblings( ing, changedFile );
    writeSituSiblingRows( out, situSibs, situPathRelStr, page );
    rw::emitTo( out, "  [1] blast radius: {} symbols across {} files transitively depend on these changes{}\n",
                  reach.size(), affected.size(), blastNote.c_str() );
    {   // H5/M15: the same floor + gauge the XML graph verbs mark, in this report's prose — through the SAME
        // fold, graphGaugeTotals, that graphGaugeAttrXml and graphGaugeAttrJson go through. PR #72 (382e66e6)
        // introduced that fold in the same commit that widened the gauge to three, precisely to stop the two
        // dialects being a clone pair — and this third copy was left hand-written three lines above the call
        // that consumes it. A fold honoured in two places out of three is the shape #72 was fixing, not an
        // exception to it.
        const auto [gaugeAmb, gaugeUnresolved] = graphGaugeTotals( g.ambOut, g.unresolvedOut );
        rw::emitTo( out, kGraphCountFloorTextLine, gaugeAmb, gaugeUnresolved, graphUnindexedTextClause( g.unindexedFiles ).c_str() );
    }
    for( std::size_t i = blastPage.begin; i < blastPage.end; ++i )
    {
        const std::string_view rp = situPathRel( affected[i] );
        rw::emitTo( out, "        {}  ({} dependent symbols)\n", std::string_view( rp.data(), rp.size() ), fileReachers[ affected[i] ] );
    }

    // (2) tests to run — the test files among the dependents (the --affected set), in EVIDENCE order
    //     (H2H-Graft F1, testmap.h::rankTestRows): a test file IN the diff first (you edited it), then the
    //     one NAMED after a changed file (the graph misses it when the test builds through a factory), then
    //     by hops ascending — the row to run first is the first row.
    const ChangedFileSplit     situSplit = splitChangedFiles( ing, changedFile );
    const std::vector<TestRow> testRows  = rankTestRows( ing, reach, situDepth, nullptr, { situSplit.src, situSplit.tests } );
    std::vector<std::uint32_t> tests;
    for( const TestRow& r : testRows )
    {
        tests.push_back( r.fileId );
    }
    // §H6 (W3FIX): this header printed the FULL count then listed at most 25 rows, silently — on the one
    // section whose sibling --test-gate calls its <t> rows "the COMPLETE obligation".
    // C1 F-10: this listing had a 25-row cap and no relief. It is the ANSWER — the rows you run, the rows
    // --test-gate exits 4 on — so it is served whole and carries no showing-note at all: there is nothing to
    // disclose when nothing can be dropped.
    // A5: order=evidence is the SAME attribute --affected's root carries for the same ordering, so the two
    // verbs name it identically; what follows is the reading of the tags the rows themselves print, which has
    // no attribute form and therefore stays as the shortest sentence that defines them.
    // A3 / third review of #219: the trailing clause named `root:` UNCONDITIONALLY. A multi-root report
    // declares no `root:` at all (see situSingleRoot above, which gates that line) and TestRunnerIndex
    // correctly keeps the absolute command there — so on that report the sentence pointed at an anchor the
    // reader could not find. That is the same defect this lane fixed in the shared run-hint clause, having
    // survived in this dialect's own heading because the heading is prose rather than the shared constant.
    // Both spellings now answer to the ONE predicate that also decides how the command is spelled
    // (testmap.h runsAreRootRelative, the same one TestRunnerIndex is constructed with), so the sentence and
    // the command cannot disagree. The order half is shared between the two forms rather than duplicated,
    // and the single-root form is byte-identical to what it was.
    static constexpr std::string_view kSituRowsOrder =
        " order=evidence: [changed] you edited it, [partner] named after a changed file, then hops asc (1 = direct); "
        "\"(n): a, b\" = n runner-less files sharing that evidence; ";
    static constexpr std::string_view kSituRunRootRel  = "a (run: …) is relative to root:\n";
    static constexpr std::string_view kSituRunAbsolute = "a (run: …) is absolute: this report spans several roots, so there is no one root to be relative to:\n";
    // PATH-FOLD (testmap.h): the rows are rendered BEFORE the heading, because the heading owes its reader the fold's
    // rule exactly when a line carries "(n folded):" — and says nothing about it otherwise, so an unfolded section is
    // byte-identical to what it was.
    static constexpr std::string_view kSituRowsFolded = "\"(n folded): d/{a,s/{b,c}}.py\" = d/a.py, d/s/b.py, d/s/c.py (braces nest; expand in order); ";
    const TestRunnerIndex     situRunners( ing, root );
    const rw::JoinedTestRows  situRows = testRowsList( situRunners, evidenceRowsOut( testRows, EvDialect::Text, situPathRel ),
                                                       TestRowShape{ RowDialect::Text, {}, "        ", /*fold=*/true }, []( std::string_view s ) { return std::string( s ); } );
    const std::string situRowsHeading =
        tests.empty() ? std::string( ": (none transitively reach these files)\n" )
                      : std::string( kSituRowsOrder ) + std::string( situRows.folded ? kSituRowsFolded : std::string_view() )
                            + std::string( rw::runsAreRootRelative( ing, root ) ? kSituRunRootRel : kSituRunAbsolute );
    rw::emitTo( out, "  [2] tests to run ({}){}", tests.size(), situRowsHeading.c_str() );
    // §P11.4: this section says "tests to run" and named files that are not commands. The runner is appended
    // where one is DERIVABLE and omitted where it is not — see testmap.h; a guessed command is worse than none.
    // E1: runner-less rows with equal evidence are ONE `[hops=N] (n): a, b` line — testmap.h's seam, the multiset unchanged
    rw::emitRaw( out, situRows.text.c_str() );
    // §B7.3: this section inherits --affected's blind spot without --affected's disclosure — a shell harness
    // runs the compiled BINARY as a subprocess, which is not a call edge, so no test/*.sh gate can EVER be
    // named above, however much of the change it exercises. Same number, same counter as --affected's
    // script_gates_unmodelled= (testmap.h), because it is literally the same blindness on the same traversal
    // — and it matters MOST on the empty listing above, which otherwise reads as "nothing tests this".
    rw::emitTo( out, "        script_gates_unmodelled={} — test/*.sh gates never appear above: script-to-binary "
                       "edges are not call edges (a path count)\n",
                  scriptGatesUnmodelledCount( ing ) );

    // (3) co-change partners NOT in the diff — "you usually edit these together; did you forget?"
    // A4-P10: mine the commit file-sets ONCE (not one `git log` popen per probed file) and answer every probe
    // from the shared sets — identical result (mining is deterministic for a fixed HEAD), no subprocess storm.
    CommitWindowCensus             coCensus;   // SITU-BULK: a commit over 30 indexed files is dropped, and the drop is disclosed below
    const auto                     coSets     = gitCommitFileSets( root, ing, "18 months ago", 30, nullptr, onlyRoot, &coCensus );
    CoCouplingCache                coCoupling( ing );   // prcontext-hoist: one include-coupling build for every probe
    const std::string              coWindow   = defaultWindowLabel( root, "18mo" );   // F2: see SituationFacts::coWindow
    const std::size_t              coCommits  = coSets.size();
    std::size_t                    changedCount = 0;   // cut-fix E: the probe's denominator
    for( std::uint32_t f = 0; f < F; ++f )
    {
        changedCount += changedFile[f] ? 1u : 0u;
    }
    const SeedPartners  merged = mergeSeedPartners( ing, changedFile, coSets, kSituCochangeProbeFiles, coCoupling, &g );
    const std::uint32_t probed = merged.probed;
    const std::vector<SeedPartner>& partners = merged.rows;   // each row prints its own together=: a percentage alone hides the count
    // §H6 (W3FIX): same undisclosed cap as [2] — 18 partners, 8 rows on this repo's own src/graph.h probe.
    // F2: window=/commits= ride on the header, so the count below is readable as a measurement — or as the
    // absence of one. --cochange, the component this composes, already emits both.
    const PageWindow  partnerPage  = pageWindow( partners.size(), effectiveRowCap( page.limit, int( kSituPartnerRowsShown ) ), page.offset );
    const std::size_t partnerShown = partnerPage.end - partnerPage.begin;
    // cut-fix E: only the first kSituCochangeProbeFiles changed files (file-id order) are probed, so on a larger diff
    // the partner count above is a FLOOR — THE TRUNCATION VOCABULARY rule 4's marker, with probed= naming how many
    // of changed_files= were read. Present only when the probe cut (a small diff is byte-identical).
    const std::string probeCut = changedCount > probed
        ? " partners_capped=\"1\" probed=\"" + std::to_string( probed ) + "\" changed_files=\"" + std::to_string( changedCount ) + "\""
        : std::string();
    // 0.6.7 shallow tail: the window was mined from THIS root's fetched history; on a depth-limited clone the line carries the
    // shallow="1" the cochange verb's root carries (the at: line's +shallow suffix names the state, this names the measurement).
    // floor=: the shared commits a partner needed (gitmine.h kCoSupportFloor) — the reason a 2-commit partner is not here
    // floor_tail="corroborated": a one-seed list also takes corroborated 2-commit partners below the floor (each row's why=)
    // SITU-BULK: commits= counts the kept sets; bulk_skipped= the commits the 30-file cut left out (present only when some were).
    const std::string bulkCut = coCensus.bulkDropped > 0 ? " bulk_skipped=\"" + std::to_string( coCensus.bulkDropped ) + "\"" : std::string();
    rw::emitTo( out, "  [3] co-change — usually edited with these but NOT in your diff ({}) window=\"{}\" commits=\"{}\" floor=\"{}\"{}{}{}{}{}:\n",
                  partners.size(), coWindow.c_str(), coCommits, kCoSupportFloor, merged.tail ? " floor_tail=\"corroborated\"" : "", bulkCut.c_str(),
                  gitstamp::shallowAttr( gitstamp::isShallow( root ) ), probeCut.c_str(),
                  situShowingNote( partnerShown, partners.size(), "files",
                                   situNextInvocation( page.selector, partners.size() ) ).c_str() );
    if( partners.empty() )
    {
        writeSituEmptyCochangeLine( out, coCommits, coCensus.bulkDropped );
    }
    for( std::size_t i = partnerPage.begin; i < partnerPage.end; ++i )
    {
        const std::string_view rp = situPathRel( partners[i].fileId );
        rw::emitTo( out, "        {}  (co-edited in {:.0f}% of commits, together={}{}{})\n", std::string_view( rp.data(), rp.size() ), partners[i].deg * 100.0,
                      partners[i].together, merged.tail ? ", why=" : "", merged.tail ? coWhyName( partners[i].why ) : std::string_view() );
    }
    // P3 (L7): the one follow-up — the gate that turns [2] into an exit code (4 while tests or the untested blast
    // radius are non-empty), on the same tree.
    rw::emitRaw( out, "  next: --test-gate\n" );
}

// ---- structured situational awareness for a DIFF (S5-D) — the same analyses as writeSituation, returned as
//      pure DATA (no JSON, no I/O) so the MCP layer can serialize it with its own escaper. The five facts the
//      situational_awareness(diff) verb reports. Each list is deterministically ordered. -------------------
struct SituationFacts
{
    std::vector<std::uint32_t>                    changed;        // the changed file ids (sorted), for context
    std::vector<std::uint32_t>                    blastRadius;    // non-changed files transitively reaching the diff (by # dependent symbols desc, path asc)
    std::vector<std::uint32_t>                    blastDependents;// §B6 M11: PARALLEL to blastRadius — how many dependent SYMBOLS each
                                                                  //   of those files contributes. It is already the sort key above, so
                                                                  //   consumers were shown an ordering whose magnitude they could not
                                                                  //   read: the CLI text report prints "(N dependent symbols)" per line
                                                                  //   and the MCP JSON emitted {"file":…} only, i.e. a blast radius with
                                                                  //   no size. Kept as a parallel array (SoA), not folded into a pair,
                                                                  //   so existing readers of blastRadius are untouched.
    std::vector<TestRow>                          testRows;       // H2H-Graft F1: the tests to run, EVIDENCE order, with why
    std::vector<std::uint32_t>                    tests;          // the same rows as file ids, same order (pre-F1 consumers)
    std::vector<std::pair<std::uint32_t, double>> forgotten;     // (file, co-change degree) usually edited together but NOT in the diff (deg desc, path asc)
    std::vector<std::uint32_t>                    forgottenTogether;   // PARALLEL to forgotten (SoA): the shared-commit count behind each degree
    std::vector<CoWhy>                            forgottenWhy;        // PARALLEL to forgotten: why each is listed (meaningful when coTail)
    bool                                          coTail = false;      // one seed: the corroborated tail applied (cochange_floor_tail)
    // F2 (round C): the WINDOW `forgotten` was mined in, and how many commits it actually saw. `forgotten`
    // is a COMPOSED number — --cochange, the component verb, refuses loudly (`commits="0" window="18mo@HEAD"`,
    // exit 1) on a tree whose window is empty, while every composing surface rendered a bare `(0)` and, in the
    // CLI report, "(none, or no git history)". That conflates "no partners found" with "the window could not
    // look", which is exactly what non-negotiable #3 forbids: a zero means "none found", never "none exists".
    // Carried on the FACTS, not re-derived per surface, so the CLI report, the MCP JSON and --handoff cannot
    // disclose it three ways or two of them forget.
    std::vector<DeclDefPartner>                   declDef;       // F3: files defining the SAME (scope, name) symbols as the changed set — the header/impl pair the transitive list cannot reach
    SituSiblings                                  siblings;      // L-D: same-directory, same-stem neighbours of the changed files — STORED spellings (an unindexed .inl has no fileId)
    std::string                                   coWindow;      // the window label its co-change was mined in ("18mo@HEAD"), empty only if never mined
    std::size_t                                   coCommits = 0; // commits that window actually contained — 0 ⇒ the zero above is not a measurement
    bool                                          shallow = false; // 0.6.7: the root is a depth-limited clone — coCommits and hotspots' churn count only the fetched commits
    std::uint32_t                                 coBulkSkipped = 0; // SITU-BULK: the window's commits over 30 indexed files, left out of coCommits and every partner
    std::vector<std::pair<std::uint32_t, std::uint64_t>> hotspots; // (changed file, cx×churn score) for high-risk changed files (score desc, path asc)
    std::vector<std::string>                      modulesTouched; // distinct TOP-LEVEL directory of each changed file (sorted)
    // THE SYMBOL-GRANULAR CHANGE SET's own facts (situ.h computeSymbolChangeSet) — carried on the FACTS, not
    // re-derived per surface, so the CLI report's change_set: line, this verb's JSON keys and --handoff
    // cannot disclose the narrowing three ways or two of them forget it. Same convention as coWindow/coCommits.
    std::size_t                                   changedSymbolCount = 0;   // the seeds the walks actually used (post-narrowing)
    std::size_t                                   fileSymbolCount    = 0;   // every symbol of every changed file (the file-granular count)
    std::size_t                                   hunksTotal         = 0;
    std::size_t                                   hunksLocated       = 0;
    std::size_t                                   hunksUnlocated     = 0;
    std::size_t                                   filesNarrowed      = 0;
    std::size_t                                   filesFileGranular  = 0;
    bool                                          hunkEvidence       = false;   // the whole-tree hunk spawn succeeded
};

inline SituationFacts computeSituationFacts( const std::string& root, const IngestResult& ing, const Graph& g,
                                             const std::vector<char>& changedFile, bool narrowByDiff = true )   // false: the mask is an explicit file list
{
    const std::uint32_t F = std::uint32_t( ing.files.size() );
    const std::uint32_t N = std::uint32_t( ing.symbols.size() );
    SituationFacts facts;

    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( changedFile[f] )
        {
            facts.changed.push_back( f );
        }
    }

    std::vector<NodeId> changedSyms;
    // The SAME symbol-granular change set the CLI report walks (writeSituation) — one implementation, both
    // arms, so the MCP payload and the text report can never seed their blast radii from different sets.
    const SymbolChangeSet scs = computeSymbolChangeSet( root, ing, changedFile, UINT32_MAX, narrowByDiff );
    changedSyms               = scs.changedSyms;
    facts.changedSymbolCount  = scs.changedSyms.size();
    facts.fileSymbolCount     = scs.fileSymbols;
    facts.hunksTotal          = scs.hunksTotal;
    facts.hunksLocated        = scs.hunksLocated;
    facts.hunksUnlocated      = scs.hunksUnlocated;
    facts.filesNarrowed       = scs.filesNarrowed;
    facts.filesFileGranular   = scs.filesFileGranular;
    facts.hunkEvidence        = scs.evidence;

    // (1) blast radius — files (non-changed) with ≥1 symbol transitively reaching the changed set, ranked by
    //     dependent-symbol count then path. (2) tests — the test files among them, in EVIDENCE order (F1).
    std::vector<std::uint32_t> factsDepth;
    const std::vector<NodeId>  reach = transitiveCallersDepth( g, changedSyms, &factsDepth );
    std::vector<std::uint32_t> fileReachers( F, 0 );
    for( NodeId n : reach )
    {
        if( !changedFile[ing.symbols[n].fileId] )
        {
            ++fileReachers[ing.symbols[n].fileId];
        }
    }
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( fileReachers[f] )
        {
            facts.blastRadius.push_back( f );
        }
    }
    std::sort( facts.blastRadius.begin(), facts.blastRadius.end(), [ & ]( std::uint32_t a, std::uint32_t b )
               { return fileReachers[a] != fileReachers[b] ? fileReachers[a] > fileReachers[b] : ing.files[a] < ing.files[b]; } );
    // §B6 M11: the magnitude behind that ordering, captured in blastRadius order (so index i of the two
    // vectors is the same file). Filled AFTER the sort — never before it, or the pairing silently rotates.
    facts.blastDependents.reserve( facts.blastRadius.size() );
    for( std::uint32_t f : facts.blastRadius )
    {
        facts.blastDependents.push_back( fileReachers[f] );
    }
    ASSUME( facts.blastDependents.size() == facts.blastRadius.size() );

    // H2H-Graft F1: evidence-ordered rows (changed test files in the diff, stem partners, then hops asc)
    const ChangedFileSplit factsSplit = splitChangedFiles( ing, changedFile );
    facts.testRows                    = rankTestRows( ing, reach, factsDepth, nullptr, { factsSplit.src, factsSplit.tests } );
    for( const TestRow& r : facts.testRows )
    {
        facts.tests.push_back( r.fileId );
    }

    // Σ cognitive complexity per changed file (the complexity axis of the hotspot signal).
    std::vector<std::uint64_t> ccxSum( F, 0 );
    for( NodeId i = 0; i < N; ++i )
    {
        ccxSum[ing.symbols[i].fileId] += ing.symbols[i].ccx;
    }

    // (3) forgotten — co-change partners NOT in the diff; (4) hotspots — changed files with high cx×churn.
    //     Both reuse cochangePartners (its outCommits = the file's churn, the second hotspot axis). Probe each
    //     changed file once (capped), deterministically.
    // A4-P10: mine the commit file-sets ONCE and answer every probe from the shared sets (was one `git log`
    // popen per probed file — up to 40 — the O(files)-subprocess storm). Deterministic for a fixed HEAD.
    CommitWindowCensus             coCensus;   // SITU-BULK: the 30-file cut's drops travel with the window (coBulkSkipped)
    const auto                     coSets = gitCommitFileSets( root, ing, "18 months ago", 30, nullptr, UINT32_MAX, &coCensus );
    CoCouplingCache                coCoupling( ing );   // prcontext-hoist: one include-coupling build for every probe
    facts.declDef  = declDefPartners( ing, changedFile );  // F3: same relationship, same rule, one implementation
    facts.siblings = lexicalSiblings( ing, changedFile );   // L-D: the same list the CLI report's [1] prints
    facts.coWindow = defaultWindowLabel( root, "18mo" );   // F2: the composed zero's window travels WITH the zero
    facts.coCommits = coSets.size();
    facts.coBulkSkipped = coCensus.bulkDropped;
    facts.shallow   = gitstamp::isShallow( root );         // 0.6.7: ...and so does its qualification (the one probe)
    const SeedPartners merged = mergeSeedPartners( ing, changedFile, coSets, /*probeCap=*/40, coCoupling, &g );
    for( const auto& [ f, commits ] : merged.seedCommits )
    {
        const std::uint64_t score = ccxSum[f] * std::uint64_t( commits );      // hotspot = complexity × churn
        if( score > 0 )
        {
            facts.hotspots.push_back( { f, score } );
        }
    }
    facts.forgotten.reserve( merged.rows.size() );
    facts.forgottenTogether.reserve( merged.rows.size() );
    for( const SeedPartner& p : merged.rows )
    {
        facts.forgotten.emplace_back( p.fileId, p.deg );
        facts.forgottenTogether.push_back( p.together );
        facts.forgottenWhy.push_back( p.why );
    }
    facts.coTail = merged.tail;
    std::sort( facts.hotspots.begin(), facts.hotspots.end(), [ & ]( const auto& a, const auto& b )
               { return a.second != b.second ? a.second > b.second : ing.files[a.first] < ing.files[b.first]; } );

    // (5) modules touched — the distinct first directory component of each changed file RELATIVE to the scan
    //     root (e.g. root/src/graph.h → "src"; root/test/foo/x.cpp → "test"), sorted. The "which subsystems did
    //     this diff hit" summary. ing.files are absolute, so we strip the root prefix first; a file directly in
    //     the root (no subdir) yields its bare filename's parent, i.e. "(root)".
    {
        std::string rootPrefix = root;
        while( rootPrefix.size() > 1 && rootPrefix.back() == '/' )
        {
            rootPrefix.pop_back(); // normalize trailing '/'
        }
        std::vector<std::string> mods;
        for( std::uint32_t f : facts.changed )
        {
            std::string_view p = ing.files[f];
            if( p.size() > rootPrefix.size() + 1 && p.compare( 0, rootPrefix.size(), rootPrefix ) == 0 && p[ rootPrefix.size() ] == '/' )
            {
                p = p.substr( rootPrefix.size() + 1 );        // → path relative to root
            }
            const std::size_t sl = p.find( '/' );
            mods.emplace_back( sl == std::string_view::npos ? std::string( "(root)" ) : std::string( p.substr( 0, sl ) ) );
        }
        rw::sortutil::sortUnique( mods );
        facts.modulesTouched = std::move( mods );
    }
    return facts;
}

// ---- --test-gate (A4-R2): TDAD-parity regression contract ----------------------------------------------------
// Packages the already-shipped --situ/--affected machinery into ONE gate-shaped contract, mirroring
// --quality-delta's convergence-loop shape: the REPORT is always printed, the EXIT CODE is the gate. Motivated
// by TDAD (arXiv 2603.17973) — giving the agent a static call-graph+test map to query cut agent-caused
// regressions 6.08%→1.82% (−70%), whereas prose instructions WITHOUT the map made agents worse. Two obligations
// for a change set (default = git diff):
//   TESTS TO RUN          — the test files that transitively reach the changed symbols (= the --affected answer).
//   UNTESTED BLAST RADIUS — the impacted (non-changed, non-test) symbols NOT reached by ANY test file.
// It reuses the situ machinery (transitiveCallers for the blast radius, isTestPath for the test partition,
// forwardReach for test coverage) — it does NOT re-implement blast-radius traversal, and it skips the co-change
// git mining (irrelevant to the gate). This gate NAMES tests; it cannot OBSERVE a run, so the exit contract is
// about the EXISTENCE of obligations, not their satisfaction: the agent loop is run the named tests, then rely
// on green tests.
struct TestGateResult
{
    std::uint32_t              changedFiles    = 0;   // # changed files (the <test-gate changed=> header)
    std::size_t                impactedSymbols = 0;   // blast-radius symbol count, non-changed files (impacted=)
    std::vector<TestRow>       testRows;              // H2H-Graft F1: tests to run in EVIDENCE order, each with why
    std::vector<std::uint32_t> tests;                 // the same rows as file ids, same order — the --affected answer
    ShellGateIndex             shellGates;            // registered shell gates with exact dependency evidence
    std::vector<NodeId>        untested;              // impacted symbols reached by NO test (ccx desc, file asc, name asc)
    std::vector<NodeId>        unresolvedTestReach;   // impacted, reachable only via declined Rust trait dispatch
    // rv-test-gate-tsjs F3: <file-scope> owners #324 excludes from `untested` above, counted rather than
    // silently dropped — a real obligation (a module scope no test reaches) must not read as exit 0 with
    // nothing to say why. Still counted in impactedSymbols; see writeTestGateReport's reconciliation note.
    std::size_t                untestedModscope = 0;
    // Declined calls (graph.h declinedCallsNaming) that could have reached a changed symbol or one in its radius: callers
    // the radius above could not walk, so a test behind one of them is in no row. declined_calls=, absent at zero.
    std::size_t                declinedCalls    = 0;
    // THE SYMBOL-GRANULAR CHANGE SET this gate's obligations seeded from (computeSymbolChangeSet) — carried on
    // the RESULT so both report dialects disclose the SAME facts (the --situ twin's change_set: line reads
    // these same numbers), and so a zero-evidence run (clean tree, explicit selector on clean files) is
    // byte-identical to the pre-narrowing report: hunksTotal==0 && filesNarrowed==0 suppresses every new
    // attribute and legend clause. Default-constructed for the callers that do not narrow (--plan-lanes'
    // per-symbol claims), whose reports therefore carry none of it — a lane's claim set is not a git diff.
    SymbolChangeSet            changeSet;
    bool                       hasObligations  = false;   // tests (including shell gates), untested or unresolved test reach
    // AF5 (owner ruling 2026-11-21, "answer, never pass"): --test-gate=FILES items that resolved to no indexed
    // file. Set by the CLI arm after the gate is computed; never part of hasObligations (exit 4 keeps its one
    // meaning) — the arm exits 6 (partial, never 0) when it is non-empty and nothing gates.
    std::vector<UnusedItem>    unused;
};

// --test-gate's exit code. AF5 (owner ruling 2026-11-21, "answer, never pass"): a list with an unusable item
// answers for the rest but NEVER exits 0 — the gate did not see the whole change. Exit 4 keeps its one meaning
// (an obligation gates; the report names the unused items beside it); otherwise 6, the --quality-delta code for
// a partial verdict ("partial, never 0"), so a script never reads a partial gate as green.
inline int testGateExitCode( const TestGateResult& r ) noexcept
{
    if( r.hasObligations )
    {
        return 4;
    }
    return r.unused.empty() ? 0 : 6;
}

// Keep non-Rust coverage file-based; Rust also has test-only code in ordinary production files.
inline bool isGateTestSymbol( const IngestResult& ing, NodeId n ) noexcept
{
    const Symbol& s = ing.symbols[n];
    return isRunnableTestFile( ing, s.fileId ) || isRunnableInlineTest( ing, n );
}

// The lane-independent half of computeTestGate: what the test files transitively call. A pure function of
// (ing, g), so a caller running the gate N times over N different change sets (--plan-lanes, N up to 16 on
// this repo's 5763 symbols) computes it ONCE and hands it in, instead of paying N redundant full forward
// traversals. Every pre-existing call site keeps its own inline computation via the default argument below,
// so their bytes are unchanged.
// A6: the seed-collection loop lives in graph.h::seedForwardReachIf. testSymbolForwardReach seeds by seedsTestCoverage
// instead — same traversal shape, deliberately different predicate (see that function's banner for why a test FILE,
// not isTestSymbol, is the right one here; isGateTestSymbol).
inline std::vector<char> testSeedForwardReach( const IngestResult& ing, const Graph& g )
{
    return seedForwardReachIf( ing, g, [&]( NodeId i ) { return isGateTestSymbol( ing, i ); } );
}

// Follow declined trait candidates without adding edges to the proven call graph.
inline std::vector<char> unresolvedRustTestReach( const IngestResult& ing, const Graph& g, std::span<const char> proven )
{
    std::vector<std::pair<NodeId, NodeId>> edges;
    for( std::size_t i = 0; i < g.declinedSiteKind.size(); ++i )
    {
        const auto list = g.declinedSiteList[i];
        if( g.declinedSiteKind[i] != DeclinedSiteKind::Iface || list == kNoDeclinedList
            || !langFacts( ing.references[g.declinedSiteRef[i]].lang ).traitImplBlocks )
        {
            continue;
        }
        for( auto e = g.declinedListOff[list]; e < g.declinedListOff[list + 1]; ++e )
        {
            edges.emplace_back( g.declinedSiteCaller[i], g.declinedListCand[e] );
        }
    }
    if( edges.empty() )
    {
        return {};
    }
    std::ranges::sort( edges );
    std::vector<char> reached( ing.symbols.size(), 0 );
    std::vector<NodeId> work;
    const auto enqueue = [ & ]( NodeId n )
    {
        if( proven[n] || reached[n] || rustTestFileRole( ing, ing.symbols[n].fileId ) == RustTestFileRole::Input )
        {
            return;
        }
        reached[n] = 1;
        work.push_back( n );
    };
    for( const auto& [ caller, target ] : edges )
    {
        if( proven[caller] )
        {
            enqueue( target );
        }
    }
    for( std::size_t i = 0; i < work.size(); ++i )
    {
        const NodeId n = work[i];
        for( auto j = g.outOff[n]; j < g.outOff[n + 1]; ++j )
        {
            enqueue( g.outTargets[j] );
        }
        auto it = rw::sortutil::lowerBound( edges.begin(), edges.end(), std::pair( n, NodeId( 0 ) ) );
        for( ; it != edges.end() && it->first == n; ++it )
        {
            enqueue( it->second );
        }
    }
    return reached;
}

struct TestGateReach
{
    std::vector<char> proven, unresolved;
};

inline TestGateReach buildTestGateReach( const IngestResult& ing, const Graph& g )
{
    auto proven = testSeedForwardReach( ing, g );
    auto unresolved = unresolvedRustTestReach( ing, g, proven );
    return { std::move( proven ), std::move( unresolved ) };
}

inline std::vector<std::uint32_t> changedFixtureReaders( const IngestResult& ing, std::span<const char> changedFile )
{
    std::vector<std::uint32_t> readers;
    for( const auto& reader : ing.rustTestInputReaders )
    {
        if( reader.inputFileId < changedFile.size() && changedFile[reader.inputFileId] )
        {
            readers.push_back( reader.readerFileId );
        }
    }
    return readers;
}

inline ChangedFileSplit splitGateChangedFiles( const IngestResult& ing, std::span<const NodeId> changedSyms )
{
    ChangedFileSplit split = splitChangedFilesOfSymbols( ing, changedSyms );
    // A changed inline test is an obligation even when its file is also a source for naming partners.
    for( NodeId n : changedSyms )
    {
        if( n >= ing.symbols.size() )
        {
            continue;
        }
        const Symbol& s = ing.symbols[n];
        if( isRunnableInlineTest( ing, n ) && !isRunnableTestFile( ing, s.fileId ) )
        {
            split.tests.push_back( s.fileId );
        }
    }
    rw::sortutil::sortUnique( split.tests );
    return split;
}

inline void collectGateImpact( const IngestResult& ing, std::span<const NodeId> reach, std::span<const char> isChangedSym,
                               std::span<const char> testReach, std::span<const char> unresolved, TestGateResult& r )
{
    for( NodeId n : reach )
    {
        if( isChangedSym[n] )
        {
            continue; // the changed symbols are the change, not its radius
        }
        ++r.impactedSymbols;
        const Symbol& s = ing.symbols[n];
        if( testReach[n] || isTestCodeFile( ing, s.fileId ) )
        {
            continue;
        }
        // #324: a <file-scope> owner can be a real caller but cannot be named by a test.
        // Count these owners in the radius without listing them as obligations.
        if( isUntestableOwner( s.kind ) )
        {
            ++r.untestedModscope;
        }
        else if( !unresolved.empty() && unresolved[n] )
        {
            r.unresolvedTestReach.push_back( n );
        }
        else
        {
            r.untested.push_back( n );
        }
    }
}

// The gate's ONE computation, expressed over an explicit CHANGED-SYMBOL set rather than a changed-FILE mask.
// `isChangedSym` is the per-node "this is the change, not its radius" mask — the file-mask form below marks
// every symbol of every changed file, which is exactly what the mask-driven loop did inline before, so that
// path is byte-identical. A caller with per-SYMBOL claims (--plan-lanes) marks only its claims, so a lane that
// owns one symbol in a 3000-line file is not charged that whole file's obligations (§7.4a).
// `coverage` is the hoisted proven and unresolved test reach, or nullptr to compute both here.
inline TestGateResult computeTestGateFor( const IngestResult& ing, const Graph& g,
                                          const std::vector<NodeId>& changedSyms, const std::vector<char>& isChangedSym,
                                          std::uint32_t changedFileCount, const TestGateReach* coverage,
                                          std::span<const char> changedFile )
{
    TestGateResult r;
    r.changedFiles = changedFileCount;
    const std::vector<std::uint32_t> fixtureReaders = changedFixtureReaders( ing, changedFile );
    if( changedSyms.empty() && fixtureReaders.empty() ) { return r; }

    // blast radius — the ONE traversal (reused, not re-implemented): everything that transitively reaches the
    // changed symbols. Coverage — the forward dual from every test-file symbol (what the tests transitively call).
    std::vector<std::uint32_t> gateDepth;   // H2H-Graft F1: hops per reached node, for the <t> rows
    const std::vector<NodeId>  reach = transitiveCallersDepth( g, changedSyms, &gateDepth );

    const auto owned = coverage ? TestGateReach{} : buildTestGateReach( ing, g );
    const auto& testReach = coverage ? *coverage : owned;

    // tests to run — EVIDENCE order (F1, testmap.h::rankTestRows; a changed test file is an obligation on its own
    // evidence — it used to be skipped as "the change"). untested — impacted, non-changed, non-test, no test reaches.
    const ChangedFileSplit gateSplit = splitGateChangedFiles( ing, changedSyms );
    collectGateImpact( ing, reach, isChangedSym, testReach.proven, testReach.unresolved, r );
    r.testRows = rankTestRows( ing, reach, gateDepth, &isChangedSym, { gateSplit.src, gateSplit.tests, fixtureReaders }, true );
    {
        std::vector<NodeId> declineTargets( changedSyms.begin(), changedSyms.end() );   // the change and its radius, as --impact counts it
        declineTargets.insert( declineTargets.end(), reach.begin(), reach.end() );
        r.declinedCalls = declinedCallsNaming( g, declineTargets );
    }
    for( const TestRow& row : r.testRows )
    {
        r.tests.push_back( row.fileId );
    }
    const auto rankRisk = [ & ]( NodeId a, NodeId b )
    {
        if( ing.symbols[a].ccx != ing.symbols[b].ccx )
        {
            return ing.symbols[a].ccx > ing.symbols[b].ccx; // riskiest first
        }
        const std::string& fa = ing.files[ing.symbols[a].fileId];
        const std::string& fb = ing.files[ing.symbols[b].fileId];
        if( fa != fb )
        {
            return fa < fb;
        }
        if( ing.symbols[a].name != ing.symbols[b].name )
        {
            return ing.symbols[a].name < ing.symbols[b].name;
        }
        return a < b;
    };
    std::sort( r.untested.begin(), r.untested.end(), rankRisk );
    std::sort( r.unresolvedTestReach.begin(), r.unresolvedTestReach.end(), rankRisk );
    r.hasObligations = !r.tests.empty() || !r.untested.empty() || !r.unresolvedTestReach.empty();
    return r;
}

// The changed-FILE form — the CLI --test-gate dispatch (verbs_change.h; the comment's old "--affected, the MCP
// test_gate verb" callers are long gone — grep says this function has exactly ONE call site). The file mask
// still decides changed= (a docs-only changed file with no symbols still counts, exactly as before), but the
// SEEDS now come through computeSymbolChangeSet — the SAME symbol-granular change set --situ walks, so the
// two siblings can never disagree about one dirty tree (an agent reading --situ's 56 tests and the gate's
// 323 obligations has no way to know which is the answer). Takes `root` for that one git spawn. When no hunk
// evidence exists for a file — clean selector runs, renames, deletions, module-level edits — its treatment is
// byte-identical to the pre-narrowing file-granular set; the disclosure attributes ride only when evidence
// shaped the answer (testGateHunkShaped).
inline TestGateResult computeTestGate( const std::string& root, const IngestResult& ing, const Graph& g, const std::vector<char>& changedFile,
                                       bool narrowByDiff = true,    // false: `changedFile` is an explicit --test-gate=FILES list, kept whole
                                       const HunkDiffAll* readHunks = nullptr )   // the working-tree hunks, when the caller already read them
{
    const std::uint32_t F = std::uint32_t( ing.files.size() );

    std::uint32_t changedFileCount = 0;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( changedFile[f] )
        {
            ++changedFileCount;
        }
    }

    const SymbolChangeSet scs = computeSymbolChangeSet( root, ing, changedFile, UINT32_MAX, narrowByDiff, readHunks );

    TestGateResult result = computeTestGateFor( ing, g, scs.changedSyms, scs.symMask, changedFileCount, nullptr, changedFile );
    result.changeSet  = scs;
    result.shellGates = buildShellGateIndex( ing, changedFile );
    result.hasObligations = result.hasObligations || !result.shellGates.obligations.empty();
    return result;
}

// Did hunk evidence shape this gate's change set? THE ONE predicate every emitter consults before spending a
// byte on the narrowing disclosure — attributes, JSON keys and both legend clauses ride together or not at
// all, so a document can never carry an attribute its legend does not define (legendcoveragecheck's class)
// and a zero-evidence run stays byte-identical to the pre-narrowing report.
inline bool testGateHunkShaped( const TestGateResult& r ) noexcept
{
    return r.changeSet.hunksTotal > 0 || r.changeSet.filesNarrowed > 0;
}

// The narrowing's root attributes, ONE builder for the XML dialect; "" when no evidence shaped the change set
// (the attribute⇒clause convention: absent means "this gate never consulted a diff", present means the reads
// in the legend clause below). Spelled diff_hunks* — NOT hunks= — because naming-calibration's root already
// carries hunks= with a different unit (§P8's same-spelling-different-meaning class: a NEW attribute gets a
// NEW name rather than joining the collision table).
inline std::string testGateGranularityAttrXml( const TestGateResult& r )
{
    if( !testGateHunkShaped( r ) )
    {
        return {};
    }
    const SymbolChangeSet& s = r.changeSet;
    return " change_granularity=\"" + std::string( changeGranularityLabel( s.filesNarrowed, s.filesFileGranular ) )
         + "\" changed_symbols=\"" + std::to_string( s.changedSyms.size() )
         + "\" file_symbols=\"" + std::to_string( s.fileSymbols )
         + "\" files_narrowed=\"" + std::to_string( s.filesNarrowed )
         + "\" files_file_granular=\"" + std::to_string( s.filesFileGranular )
         + "\" diff_hunks=\"" + std::to_string( s.hunksTotal )
         + "\" diff_hunks_located=\"" + std::to_string( s.hunksLocated )
         + "\" diff_hunks_unlocated=\"" + std::to_string( s.hunksUnlocated ) + "\"";
}

// The JSON twin's keys — same facts, same names, same gate (jsonparitycheck's class: the two dialects of one
// report cannot carry different vocabularies).
inline std::string testGateGranularityJson( const TestGateResult& r )
{
    if( !testGateHunkShaped( r ) )
    {
        return {};
    }
    const SymbolChangeSet& s = r.changeSet;
    return ",\"change_granularity\":\"" + std::string( changeGranularityLabel( s.filesNarrowed, s.filesFileGranular ) )
         + "\",\"changed_symbols\":" + std::to_string( s.changedSyms.size() )
         + ",\"file_symbols\":" + std::to_string( s.fileSymbols )
         + ",\"files_narrowed\":" + std::to_string( s.filesNarrowed )
         + ",\"files_file_granular\":" + std::to_string( s.filesFileGranular )
         + ",\"diff_hunks\":" + std::to_string( s.hunksTotal )
         + ",\"diff_hunks_located\":" + std::to_string( s.hunksLocated )
         + ",\"diff_hunks_unlocated\":" + std::to_string( s.hunksUnlocated );
}

// The changed-SYMBOL form (§7.4a). `changedSyms` need not be sorted or unique; the mask is
// derived from it here so a caller cannot hand in a mask that disagrees with its own symbol list.
inline TestGateResult computeTestGateForSymbols( const IngestResult& ing, const Graph& g,
                                                 const std::vector<NodeId>& changedSyms, const TestGateReach& coverage )
{
    const std::uint32_t N = std::uint32_t( ing.symbols.size() );
    std::vector<char>   isChangedSym( N, 0 );
    std::vector<char>   fileSeen( ing.files.size(), 0 );
    std::uint32_t       changedFileCount = 0;
    for( NodeId n : changedSyms )
    {
        if( n >= N )
        {
            continue; // out-of-range id → skip, never index past the end
        }
        isChangedSym[n] = 1;
        const std::uint32_t f = ing.symbols[n].fileId;
        if( f < fileSeen.size() && !fileSeen[f] ) { fileSeen[f] = 1; ++changedFileCount; }
    }
    return computeTestGateFor( ing, g, changedSyms, isChangedSym, changedFileCount, &coverage, fileSeen );
}

// The untested-row display DEFAULT page size. ONE definition: the XML and JSON reports must never disagree
// about how many offenders they truncated to, and two literal 25s in two emitters is exactly how that drifts
// apart. §A3a: this is now a raisable DEFAULT (via effectiveRowCap( pageLimit, kMaxUntestedRows )), not a hard
// ceiling — --test-gate joined pageview.h's paging vocabulary, so a caller with >25 offenders can walk the
// rest with --limit/--offset instead of seeing 25 of N with no disclosure that more exist.
inline constexpr std::size_t kMaxUntestedRows = 25;

// §A3a: the report emitters below are COMPUTE/EMIT split rather than
// grown-in-place — `writeTestGate`/`writeTestGateJson`/`forEachUntestedRow` took the (ing, g, changedFile)
// triple and computed + rendered in one call; the paging window needs `computeTestGate`'s result BEFORE it
// can be sized, so the emit half now takes the already-computed `TestGateResult` (computeTestGate stays the
// ONE gate decision, unchanged, still called exactly once per report). This is a genuinely better seam —
// a caller that wants the SAME gate decision rendered twice (e.g. a future --format=columnar sibling) no
// longer pays for a second blast-radius traversal — and it is also why these are NEW names rather than the
// old ones with two more parameters bolted on: main.cpp was the only caller either way, so there is no
// compatibility reason to keep the old 5-arg self-computing shape reachable and unused (which would just
// trade one quality finding for another — an unused header function is a dead-code regression, not a fix).

// Walk the untested rows in window [win.begin, win.end), handing each to the caller's formatter. Both
// --test-gate reports share this so the window, the ordering and the symbol/file lookup live in one place;
// only the printf shape differs. `win` is computed ONCE by the caller (pageWindow() over effectiveRowCap()),
// so XML and JSON can never disagree about which rows are "shown" for a given --limit/--offset.
template<class EmitRow>
inline void walkGateSymbolRows( const IngestResult& ing, std::span<const NodeId> rows, PageWindow win, EmitRow emit )
{
    for( std::size_t i = win.begin; i < win.end; ++i )
    {
        const Symbol& s = ing.symbols[ rows[i] ];
        emit( i - win.begin, s, ing.files[ s.fileId ] );
    }
}

// ONE window over the <u> rows then the <ur> rows (limit/offset count both lists as one), split back per listing; <t> rows
// are never windowed. total=/has_more=/next_offset= describe `shared`.
struct TestGateWindows
{
    PageWindow shared, untested, unresolved;
};
inline TestGateWindows testGateWindows( const TestGateResult& r, int pageLimit, int pageOffset ) noexcept
{
    const std::size_t nu = r.untested.size();
    const PageWindow  w  = pageWindow( nu + r.unresolvedTestReach.size(), effectiveRowCap( pageLimit, int( kMaxUntestedRows ) ), pageOffset );
    return { w, { std::min( w.begin, nu ), std::min( w.end, nu ) }, { std::max( w.begin, nu ) - nu, std::max( w.end, nu ) - nu } };
}

inline std::string unresolvedGateDisclosure( std::size_t total, PageWindow win, const PageSyntax& syn )
{
    if( !total )
    {
        return {};
    }
    auto attrs = syn.json ? std::format( ",\"unresolved_test_reach\":{}", total )
                          : std::format( " unresolved_test_reach=\"{}\"", total );
    attrs += secondaryCutAttrs( "unresolved_test_reach", win.end - win.begin, total, nullptr, syn );
    return attrs;
}

inline constexpr char kUnresolvedGateLegend[] =
    "unresolved_test_reach= counts <ur sym= p= l= ccx=> impacted symbols with only possible Rust trait-dispatch reach; "
    "not proven coverage or tests to run; exit 4. shown_unresolved_test_reach= and unresolved_test_reach_capped= "
    "disclose a cut; total=/has_more=/next_offset= page <u> then <ur> as one list. ";

inline bool testGateHasRows( const TestGateResult& r, std::size_t testRows ) noexcept
{
    return testRows > 0 || !r.untested.empty() || !r.unresolvedTestReach.empty();
}

inline const char* testGateFixtureLegend( std::span<const TestRow> rows ) noexcept
{
    return std::any_of( rows.begin(), rows.end(), []( const TestRow& row ) { return row.fixtureReader; } ) ? kFixtureReaderGateLegend : "";
}

// The legend both --test-gate dialects print — one string, because a sentence that exists twice is a
// sentence that will be fixed once. §B7.1/.2/.3 all land here: the two listings are named separately, the
// <t> block's page-invariance is stated (a concatenating walker would otherwise collect it once per page),
// limit=N is offered (§A10.1's raise clause, missed on the one verb that CREATES an exit-4 obligation), and
// script_gates_unmodelled= says what the walk is blind to — verbatim the sentence --affected already prints,
// because the number and the blindness are the same on both verbs.
// C2 density fix (lane/fa-legend, 2026-08-28): rewritten from full sentences to terse defined-clauses; no
// fact was dropped — see test/testgatelegendbudgetcheck.sh's honesty-marker arm. Byte ratchet is ABSOLUTE
// (never legend<=payload): an empty diff's payload is near-zero by construction, so a relative ratchet would
// be unsatisfiable on the exact case this verb exists for. The citation/marketing sentence (TDAD-parity,
// arXiv, the -70% figure) is trimmed to a parenthetical — it motivates the verb, it does not define an
// attribute, so it carries none of the honesty weight test/legendcoveragecheck.sh checks for. Exact phrases
// that MUST survive verbatim (test/testgatecheck.sh arm (g)): "UNIT: untested= here counts impacted
// SYMBOLS", "call EDGES", "defs a gate lights" — the §B12.5 cross-verb unit-collision disclosure this verb
// shares with --seams and --flip. docs/EVALS.md §5 has the measured before/after byte table.
// rv-test-gate-tsjs F3: untested_modscope=N is ALWAYS present (like changed=/impacted=/tests=/untested=
// beside it) — a reader comparing runs needs to tell "0 excluded" from "this build predates the count", and
// an absent-when-zero convention cannot. The FULL clause is still G4-gated on N>0, since it costs real bytes and
// a document with nothing excluded has nothing to explain; at N=0 a one-line definition rides instead, because the
// attribute is on the root either way and a full legend must define every attribute it prints (CodeRabbit on #331:
// the first-screen gap this used to leave was recorded in test/legendcoverage_baseline.txt, a downward-only file).
inline constexpr const char* kUntestedModscopeLegend =
    "untested_modscope=N counts <file-scope> owners excluded from untested= (#324: uncallable, so untestable) "
    "— still in impacted=, a real caller. tests= counts FILES not symbols, so impacted != "
    "tests+untested+untested_modscope in general; read this as the excluded count alone, not a sum term. ";
inline constexpr const char* kUntestedModscopeZeroLegend =
    "untested_modscope=0: no <file-scope> owner excluded from untested= (#324). ";
inline const char* untestedModscopeLegend( bool on ) noexcept { return on ? kUntestedModscopeLegend : kUntestedModscopeZeroLegend; }

// The change-set narrowing's FULL-legend clause — gated on the attributes being present (testGateHunkShaped),
// the untested_modscope pattern: a document no git-diff evidence shaped pays none of these bytes, which is
// what keeps testgatelegendbudgetcheck's clean-model.h-selector fixture and donelegendcheck's tg_empty
// ratchet untouched. The compact dialect's readings live in compactlegend.h's test-gate vocabulary (the
// present-only completeness layer assembles them from the same attributes); this clause is the --legend=full
// half of the same one-definition rule (legendcoveragecheck: no attribute without a reading where it is met).
inline constexpr const char* kTestGateGranularityLegend =
    "change_granularity=: how the change set seeded — symbol = only the symbols a git hunk (diff -U0 vs HEAD) "
    "locates inside a function/method body; file = whole changed files (a hunk no body span contains — "
    "module-level, deletion, rename — returns its file to file-granular); mixed = both. changed_symbols=/"
    "file_symbols=: the seeds vs all symbols of the changed files. files_narrowed=/files_file_granular=: "
    "files under each treatment. diff_hunks=/diff_hunks_located=/diff_hunks_unlocated=: the hunk tally; an "
    "unlocated hunk is WHY a file went file-granular. ";

inline constexpr const char* kTestGateLegend =
    "ripwire test-gate (TDAD-parity, arXiv 2603.17973, -70% agent-caused regressions): tests to run for this "
    "change + the UNTESTED blast radius; exit 4 if tests OR untested is non-empty, else run them and rely on "
    "green. shown_tests=/shown_untested= are TWO INDEPENDENT row counts: the <t> tests-to-run rows and the "
    "<u> blast-radius rows. script_gates_unmodelled= is the legacy test/*.sh "
    "corpus path count; script_gates_registered= counts suite members; script_gates_mapped= those with exact "
    "dependency evidence; script_gates_unresolved_dynamic= is the registered remainder, disclosed rather "
    "than guessed. Shell <t> rows join tests= only via evidence=script_literal (script text contains the "
    "changed path) or evidence=manifest_declared (RIPWIRE_TEST_DEPS metadata). counts_floor=1 keeps these "
    "static evidence counts honest about shell expansion and generated paths they cannot resolve; graph_ambiguous=/"
    "graph_unresolved= are the map header's ambiguous=/unresolved= (the resolver gauge: calls split over several "
    "defs / calls whose in-repo defs were all language-filtered). "
    // §B12.5 — the cross-verb UNIT collision, disclosed on each verb that spells it. Each legend was
    // locally honest and the three numbers are not comparable, which is exactly how a reader gets it wrong.
    // P3 (L7): next= defined where the reader meets it
    "next= is the one pasteable follow-up: the first <t> row's run= (a shell line), else a ripwire invocation. "
    "ccx_bar= is the cognitive-complexity bar a <u> row's ccx= is read against (quality-delta's own). "
    "UNIT: untested= here counts impacted SYMBOLS. The seams verb spells untested= over cross-directory "
    "call EDGES and the flip verb over the defs a gate lights — three different things, never compared or "
    "summed across verbs. ";

// 2026-09-02 (lane B, density round): the page-invariance and windowing contract is a rule about ROWS, and
// on the empty-diff case — a clean working tree, the shape this verb is most often called in — there are no
// rows for it to be a rule about. Split out so that case stops paying for it; shown_tests=/shown_untested=
// keep their definition above unconditionally, because both attributes are on the root even at zero and
// test/legendcoveragecheck.sh reads the root of exactly that bare run. The phrases
// test/testgatelegendbudgetcheck.sh arm (b) pins ("REPEAT VERBATIM") live here and are asserted on the
// src/model.h fixture, which has rows.
// 2026-09-04 (capture-audit wave-1 close): lane L4's M2 clause — a cut <u> window carries the paging trio
// so a loop can continue — landed in the unconditional half above and re-inflated the zero-row case
// (test/donelegendcheck.sh tg_empty, 1111 → 1428 B with the gauge sentence). It is a rule about the <u>
// rows and belongs here, where the row contract already names the window; the empty-diff case pays nothing.
// AF5 (owner ruling 2026-11-21): defined exactly when the root carries unused= (testmap.h kUnusedReasonsLegend follows it).
inline constexpr std::string_view kTestGateUnusedLegend =
    "unused=N: listed items this gate could not use, each an <unused item= reason=> row in list order; every count answers for the "
    "other items only, and the exit is never 0 while N>0: 4 when an obligation gates, else 6 (partial). ";
inline constexpr const char* kTestGateRowLegend =
    "The <t> rows are the COMPLETE obligation, never windowed, so they REPEAT VERBATIM on every page "
    "(concatenate from one page only); offset=/limit= window the <u> rows alone, default 25 (raise with "
    "limit=N, offset=M pages; a cut window carries total=/has_more=/next_offset= so a loop can continue). "
    "A <u> row is sym= at p=:l=, ccx= its cognitive complexity. ";

// M21(b): the run=/run_unknown= rule, from testmap.h's ONE constant — a rule about <t> rows, so it rides
// the row-gated legend and the zero-row report (test/donelegendcheck.sh's tg_empty ratchet) pays nothing.
inline constexpr std::string_view kTestGateRunLegend = rw::kRunHintLegendClause;

// Emit the --test-gate report as minified XML (house shape) for an ALREADY-COMPUTED gate result. Deterministic
// + xmllint-clean; the header counts are always full. §A3a: the <u> untested-row list joins pageview.h's
// paging vocabulary — `pageLimit`/`pageOffset` (default 0/0 = the historic 25-row page) window it.
//
// §B7.1: the row disclosure is the NOUN-PREFIXED form (pageview.h, THE TRUNCATION VOCABULARY rule 1 + the
// rule-6 exception), not a bare shown=. The report emits 26 rows on a default page — one <t> plus 25 <u> —
// and a single shown="25" claimed to describe all of them while measuring only the second listing. The two
// counts are now separate names, and the paging half (pagingDisclosure) attaches to the <u> then <ur> rows,
// the only ones --limit/--offset windows (testGateWindows: one window over both).
//
// P3 (L7, nextverb.h): the test-gate root's one follow-up — the FIRST runnable test's command (the row's run=),
// else the first registered shell gate's, else (an untested blast radius and no runner) the callers of its
// worst untested, then unresolved, symbol, else --situ. A shell line is what the gate exits 4 for; the agent pastes it.
// P8 (L7): the cognitive-complexity bar the <u> rows' ccx= is read against — a MIRROR of quality.h's kCcxBar
// (quality.h is included after this header; the static_assert beside kCcxBar keeps the two in step).
inline constexpr std::uint32_t kTestGateCcxBarMirror = 15;

inline std::string testGateNextInvocation( const IngestResult& ing, const TestGateResult& r, const TestRunnerIndex& runners )
{
    for( const std::uint32_t f : r.tests )
    {
        if( const std::string& cmd = runners.commandFor( f ); !cmd.empty() ) { return cmd; }
    }
    for( const ShellGateObligation& gate : r.shellGates.obligations )
    {
        if( const std::string cmd = runners.commandForScript( gate.fileId ); !cmd.empty() ) { return cmd; }
    }
    if( !r.untested.empty() && r.untested[ 0 ] < ing.symbols.size() )
    {
        return nextFlag( "--callers=", ing.symbols[ r.untested[ 0 ] ].name );
    }
    if( !r.unresolvedTestReach.empty() )
    {
        return nextFlag( "--callers=", ing.symbols[r.unresolvedTestReach.front()].name );
    }
    return "--situ";
}

inline void writeTestGateReport( std::FILE* out, const IngestResult& ing, const Graph& g, const TestGateResult& r,
                                 const std::string& root = {}, int pageLimit = 0, int pageOffset = 0 )
{
    std::vector<char> esc;
    const auto         ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
    // M12: --test-gate carried no root= and printed every <t p=> row as the raw ingest-stored path
    // ("./test/…" on a relative root) — --test-gate refuses under multi-root entirely (dispatch site), so
    // this is always single-root or the root=""/non-git degrade; rootRelativeUri's own leading-"./" strip
    // fires unconditionally, so no extra singleRoot gate is needed for the row spelling, only for whether
    // root= itself is worth printing.
    const std::string  tgRootPrefix = rw::sarif::rootPrefixOf( root );
    const auto          tgPathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rw::sarif::rootRelativeUri( ing.files[ fileId ], tgRootPrefix );
    };

    const TestGateWindows win       = testGateWindows( r, pageLimit, pageOffset );
    const PageWindow      uw        = win.untested, urw = win.unresolved;
    const std::size_t shownRows = uw.end - uw.begin;
    char              uab[ kPageDisclosureCap ];
    // r26-stamp Task A: anchor tests/untested to the commit (+dirty state) the change set was diffed against
    // — "" (omitted) when the caller passes no root (root="" ⇒ non-git-style skip, same convention as gitstamp.h).
    const std::size_t testRows = r.tests.size() + r.shellGates.obligations.size();
    // The row-contract half is emitted only when this document HAS rows for it to govern — and root= is the
    // same kind of fact: it says what the p= values are RELATIVE to, so on a zero-row document it governs
    // nothing and costs bytes a zero-row report is the least able to afford (test/donelegendcheck.sh's
    // tg_empty ratchet). Attribute and clause are therefore gated together: root= never appears without the
    // sentence defining it, which is what test/legendcoveragecheck.sh asserts.
    const bool        tgHasRows  = testGateHasRows( r, testRows );
    const std::string tgRootAttr = ( root.empty() || !tgHasRows ) ? std::string() : ( " root=\"" + ex( root ) + "\"" );
    // H2H-Graft F1: the evidence clause (testmap.h's ONE wording) rides the rows-gated half, like the run= rule.
    // #324: a module-scope owner (<file-scope>) can no longer be one of the untested rows this report prints
    // — computeTestGateFor excludes it (model.h::isUntestableOwner) before r.untested is even built, so there
    // is no t="modscope" shape left for a reader of THIS listing to meet and no legend clause to spend bytes
    // on here. (It remains a legitimate CALLER row elsewhere — --callers/--impact/--for still carry
    // rw::modScopeLegend for their own t="modscope" rows; this document has none of those, only <u> rows.)
    const std::string tgRunFirst = runFirstField( r.testRows, testRows, /*json=*/false );   // hono-20/textual-20: the run-first head
    // §P11.4: this gate EXITS 4 on the obligation, so its rows carry the command that discharges it — where
    // one is derivable. Absent run= = not derivable (testmap.h states why a fallback would be a lie).
    // PATH-FOLD: rendered before the legend, which splices the fold's sentence exactly when a row carries pf=.
    const TestRunnerIndex gateRunners( ing, root );
    const JoinedTestRows  tgRows = testRowsList( gateRunners, evidenceRowsOut( r.testRows, EvDialect::Xml, tgPathRel ), TestRowShape{ RowDialect::Xml, "t", {}, /*fold=*/true }, ex );
    const std::string tgUnused = unusedItemRowsXml( r.unused, ex );   // AF5: empty when every listed item resolved
    rw::emitTo( out, "<!-- {}{}{}{}{}{}{}{}{}{}{}-->{}", kTestGateLegend,
                  tgHasRows ? kTestGateRowLegend : "", std::string_view( kTestRowEvidenceLegend.data(), tgHasRows ? int( kTestRowEvidenceLegend.size() ) : 0 ),
                  runFirstLegend( !tgRunFirst.empty() ),   // exactly when the root carries run_first=
                  ( runHintClauseIfRows( testRows, runsAreRootRelative( ing, root ) )   // the ONE gate: this clause is about <t> rows, so an untested-only report pays nothing
                    + std::string( tgRows.folded ? rw::kPathFoldLegendClause : std::string_view() ) ),
                  untestedModscopeLegend( r.untestedModscope > 0 ),   // F3: the full clause at N>0, a one-line definition at 0
                  testGateHunkShaped( r ) ? kTestGateGranularityLegend : "",   // the change-set narrowing, defined exactly when its attributes ride
                  ( std::string( rw::graphUnindexedLegend( rw::graphGaugeClauses( g ) ) )   // #66: exactly when the root carries the attribute
                    + ( r.declinedCalls > 0 ? rw::kDeclinedCallsTestGateLegend : "" )                               // exactly when it carries declined_calls=
                    + rw::declinedCallsGateLegend( r.declinedCalls > 0 && g.gateDeclinedCalls > 0 ) ).c_str(),   // the short form above makes no
                    // claim the standard-member gate's declines would contradict, so its clause stays off this budgeted legend
                  tgUnused.empty() ? std::string() : ( std::string( kTestGateUnusedLegend ) + std::string( kUnusedReasonsLegend ) ),
                  r.unresolvedTestReach.empty() ? "" : kUnresolvedGateLegend,
                  testGateFixtureLegend( r.testRows ),
                  rw::rootRelPathsLegend( !tgRootAttr.empty() ) );
    // shown_tests= / tests_capped= are DERIVED from the rows this document actually emits, not asserted.
    // tests_capped= was the string literal "0" — a disclosure that could never become "1", so if a <t> row
    // cap were ever added the attribute would keep saying nothing was cut while something was. It is kept
    // present at 0 rather than omitted, because pageview.h rule 1 pairs shown_*/=*_capped per LISTING and its
    // sibling untested_capped="0" is pinned by test/testgatepagecheck.sh (a') and test/impactpartitioncheck.sh:
    // dropping one half of a documented pair is a new inconsistency, not a fix for this one.
    const std::size_t shownTests = r.testRows.size() + r.shellGates.obligations.size();
    rw::emitTo( out, "<test-gate changed=\"{}\" impacted=\"{}\" tests=\"{}\" untested=\"{}\" untested_modscope=\"{}\""
                       " shown_tests=\"{}\" tests_capped=\"{}\" shown_untested=\"{}\" untested_capped=\"{}\""
                       " script_gates_unmodelled=\"{}\" script_gates_registered=\"{}\" script_gates_mapped=\"{}\""
                       " script_gates_unresolved_dynamic=\"{}\" ccx_bar=\"{}\"{}{}{}{}{}{}{}{}{}{}>",
                  r.changedFiles, r.impactedSymbols, testRows, r.untested.size(), r.untestedModscope,
                  shownTests, shownTests < testRows ? 1 : 0, shownRows, shownRows < r.untested.size() ? 1 : 0,
                  scriptGatesUnmodelledCount( ing ),
                  r.shellGates.registered, r.shellGates.mapped, r.shellGates.unresolvedDynamic, kTestGateCcxBarMirror,   // P8 (L7): ccx_bar=
                  tgRunFirst.c_str(),   // hono-20: where the run-first head of the <t> rows ends; absent unless it splits
                  graphCountFloorAttrXml( g ).c_str(),   // M15: gauge + counts_floor="1", the one splice every graph-floored root shares
                  pagingDisclosure( uab, sizeof( uab ), r.untested.size() + r.unresolvedTestReach.size(), win.shared.end, pageLimit, pageOffset ),
                  gitstamp::atAttr( root ).c_str(), tgRootAttr.c_str(),
                  declinedCallsAttrXml( r.declinedCalls ).c_str(),   // callers the radius could not walk; absent at zero
                  r.unused.empty() ? std::string() : std::format( " unused=\"{}\"", r.unused.size() ),   // AF5: absent at zero
                  testGateGranularityAttrXml( r ).c_str(),   // the symbol-granular change set; absent without hunk evidence
                  unresolvedGateDisclosure( r.unresolvedTestReach.size(), urw, kXmlPageSyntax ),
                  nextAttrXml( testGateNextInvocation( ing, r, gateRunners ) ).c_str()  );   // P3 (L7)
    rw::emitRaw( out, tgRows.text.c_str() );   // E1: <g> where no runner is derivable; PATH-FOLD: pf= where the listing folds
    for( const ShellGateObligation& gate : r.shellGates.obligations )
    {
        rw::emitTo( out, "<t p=\"{}\" evidence=\"{}\" run=\"{}\"/>", ex( tgPathRel( gate.fileId ) ).c_str(), gate.evidence,
                      ex( gateRunners.commandForScript( gate.fileId ) ).c_str() );
    }
    walkGateSymbolRows( ing, r.untested, uw, [ & ]( std::size_t, const Symbol& s, const std::string& )
    {
        // M12: tgPathRel( s.fileId ), not the raw `path` walkGateSymbolRows hands in — same gap as the <t> rows above.
        // M21(b): l= — the DEFINING line. Without it a row names a symbol to test and a file to open and
        // leaves the reader to find it; the sibling that prints the same row shape, --flags --flip's
        // <u sym= p= l= ccx=>, has carried the line since it was written. Same attribute, same position.
        rw::emitTo( out, "<u sym=\"{}\" p=\"{}\" l=\"{}\" ccx=\"{}\"/>", ex( s.name ).c_str(), ex( tgPathRel( s.fileId ) ).c_str(), s.line, s.ccx );
    } );
    walkGateSymbolRows( ing, r.unresolvedTestReach, urw, [&]( std::size_t, const Symbol& s, const std::string& )
    {
        rw::emitTo( out, "<ur sym=\"{}\" p=\"{}\" l=\"{}\" ccx=\"{}\"/>", ex( s.name ).c_str(), ex( tgPathRel( s.fileId ) ).c_str(), s.line, s.ccx );
    } );
    rw::emitRaw( out, tgUnused.c_str() );   // AF5: the listed items this gate could not use, list order
    rw::emitRaw( out, "</test-gate>" );
}

template<class PathRel>
inline void writeTestGateBlastRadiusJson( std::FILE* out, const IngestResult& ing, const TestGateResult& r,
                                           PageWindow untested, PageWindow unresolved, const PathRel& pathRel )
{
    const auto emitRow = [&]( std::size_t i, const Symbol& s, const std::string& )
    {
        rw::emitTo( out, "{}{{\"sym\":\"{}\",\"p\":\"{}\",\"l\":{},\"ccx\":{}}}", i == 0 ? "" : ",",
                     jsonStr( s.name ).c_str(), jsonStr( pathRel( s.fileId ) ).c_str(), s.line, s.ccx );
    };
    rw::emitRaw( out, "],\"untested_blast_radius\":[" );
    walkGateSymbolRows( ing, r.untested, untested, emitRow );
    if( !r.unresolvedTestReach.empty() )
    {
        rw::emitRaw( out, "],\"unresolved_test_reach_symbols\":[" );
        walkGateSymbolRows( ing, r.unresolvedTestReach, unresolved, emitRow );
    }
    rw::emitRaw( out, "]}" );
}

// L2: --json sibling of writeTestGateReport — same TestGateResult in (the ONE gate decision, computed once
// by the caller), keys mirror the XML attr names (changed/impacted/tests/untested/p/sym/ccx). §A3a: the <u>
// paging disclosure mirrors the XML sibling key-for-key via pageview.h's table-selected emitter — the SAME
// window math and the SAME function as the XML sibling, punctuation only from the table, so the two reports
// can never disagree about which rows are "shown". jsonStr lives in serialize.h, already included by every
// caller of situ.h (main.cpp).
//
// §B7.1/.3: the JSON dialect MIRRORS whatever the XML says — shown_tests/tests_capped/shown_untested/
// untested_capped/script_gates_unmodelled, with the paging half attached to the <u> then <ur> rows
// (pagingDisclosure, kJsonPageSyntax). The legend a JSON caller cannot see is why the KEYS have to be
// self-describing: `shown` next to two arrays was ambiguous in a way `shown_untested` cannot be.
inline void writeTestGateReportJson( std::FILE* out, const IngestResult& ing, const Graph& g, const TestGateResult& r,
                                     const std::string& root = {}, int pageLimit = 0, int pageOffset = 0 )
{
    // r26-stamp Task A: the JSON sibling of the XML at= anchor — "at":null (never a fake sha) on a non-git root.
    const std::string atVal  = gitstamp::stampAt( root );
    const std::string atJson = atVal.empty() ? std::string( "null" ) : ( "\"" + atVal + "\"" );
    // M12: JSON sibling of the XML root=/root-relative p= fix above — same rootRelativeUri unconditional
    // leading-"./" strip, same root=""-on-a-non-git-root degrade (rw::jsonStr, not a hand quote, for root
    // itself since it can carry XML-unsafe-irrelevant but JSON-relevant bytes on an unusual path).
    const std::string  tgJRootPrefix = rw::sarif::rootPrefixOf( root );
    const auto           tgJPathRel  = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rw::sarif::rootRelativeUri( ing.files[ fileId ], tgJRootPrefix );
    };

    const TestGateWindows win       = testGateWindows( r, pageLimit, pageOffset );
    const PageWindow      uw        = win.untested, urw = win.unresolved;
    const std::size_t  shownRows = uw.end - uw.begin;
    char pageJson[ kPageDisclosureCap ];
    pagingDisclosure( pageJson, sizeof( pageJson ), r.untested.size() + r.unresolvedTestReach.size(), win.shared.end, pageLimit, pageOffset, kJsonPageSyntax );

    const std::size_t testRows = r.tests.size() + r.shellGates.obligations.size();
    // same rows-gate as the XML twin, so the two dialects disclose the SAME facts about the same run rather
    // than one carrying a root the other omits (test/mcpclidiffcheck.sh's parity question).
    const TestRunnerIndex gateRunnersJ( ing, root );   // P3 (L7): the root's next= needs the runner index before the rows
    const bool         tgJHasRows  = testGateHasRows( r, testRows );
    const std::string  tgJRootJson = ( root.empty() || !tgJHasRows ) ? std::string() : ( ",\"root\":\"" + jsonStr( root ) + "\"" );
    // The XML twin's derived pair, mirrored key-for-key: "tests_capped":false was a literal here too.
    const std::size_t shownTestsJ = r.testRows.size() + r.shellGates.obligations.size();
    rw::emitTo( out, "{{\"changed\":{},\"impacted\":{},\"tests\":{},\"untested\":{},\"untested_modscope\":{}"
                       ",\"shown_tests\":{},\"tests_capped\":{},\"shown_untested\":{},\"untested_capped\":{}"
                       ",\"script_gates_unmodelled\":{},\"script_gates_registered\":{},\"script_gates_mapped\":{}"
                       ",\"script_gates_unresolved_dynamic\":{},\"ccx_bar\":{}{}{}{}{}{},\"at\":{}{}{}{}{},\"tests_to_run\":[",
                 r.changedFiles, r.impactedSymbols, testRows, r.untested.size(), r.untestedModscope,
                 shownTestsJ, shownTestsJ < testRows ? "true" : "false", shownRows,
                 shownRows < r.untested.size() ? "true" : "false",
                 scriptGatesUnmodelledCount( ing ), r.shellGates.registered, r.shellGates.mapped, r.shellGates.unresolvedDynamic, kTestGateCcxBarMirror,
                 runFirstField( r.testRows, testRows, /*json=*/true ).c_str(),   // the XML twin's run_first=
                 graphCountFloorAttrJson( g ).c_str(),   // M15: the JSON twin's gauge + "counts_floor":true
                 rw::cstr( pageJson ),
                 testGateGranularityJson( r ).c_str(),   // the XML twin's change_granularity= family, key-for-key
                 unresolvedGateDisclosure( r.unresolvedTestReach.size(), urw, kJsonPageSyntax ),
                 atJson.c_str(), tgJRootJson.c_str(),   // M12: root= rides only when the document has rows (same gate as the XML twin)
                 declinedCallsKeyJson( r.declinedCalls ).c_str(),                // the XML twin's declined_calls=
                 unusedItemsJsonField( r.unused, []( std::string_view v ) { return std::string( jsonStr( v ) ); } ).c_str(),   // AF5: the XML twin's <unused> rows
                 nextFieldJson( testGateNextInvocation( ing, r, gateRunnersJ ) ).c_str()  );   // P3 (L7): the XML twin's next=
    const TestRunnerIndex gateRunners( ing, root );                       // §P11.4, the JSON sibling of the XML run=
    const auto            jesc = []( std::string_view s ) { return jsonStr( s ); };
    rw::emitRaw( out, testRowsJoined( gateRunners, evidenceRowsOut( r.testRows, EvDialect::Json, tgJPathRel ), TestRowShape{ RowDialect::Json, "p" }, jesc, "," ).c_str() );   // E1: the XML twin's <g>, "p" an array
    for( std::size_t i = 0; i < r.shellGates.obligations.size(); ++i )
    {
        const ShellGateObligation& gate = r.shellGates.obligations[i];
        rw::emitTo( out, "{}{{\"p\":\"{}\",\"evidence\":\"{}\",\"run\":\"{}\"}}",
                      r.tests.empty() && i == 0 ? "" : ",", jsonStr( tgJPathRel( gate.fileId ) ).c_str(), gate.evidence,
                      jsonStr( gateRunners.commandForScript( gate.fileId ) ).c_str() );
    }
    writeTestGateBlastRadiusJson( out, ing, r, uw, urw, tgJPathRel );
}

}   // namespace rw
