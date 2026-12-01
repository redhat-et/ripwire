#pragma once

// significance.h — QD-SIGNIFICANCE SIG-0: the evidence model for every --quality-delta row, computed and DUMPED, applied to nothing.
//
// A row makes three claims: (a) the shape is there (the detector), (b) this change made it (origin=, the minor tiers), (c) fixing
// it is worth it. This header holds the facts for (c), on three ordinal axes per row:
//   Magnitude  M0 marginal | M1 material | M2 large   — size against the kind's bar, the idiom, the tangle inputs that rose
//   Exposure   X0 off-product (a fold role of the kind) | X1 product | X2 reached (fan-in >= kReusedHelperMinFanin, or reached
//              from an entry point)
//   Certainty  C0 the detector took a named fallback | C1 decided from stated facts
// and the cause the design's rule (DESIGN.md section 3.2, first match wins) WOULD name. SIG-0 changes no tier, no count, no byte
// of any answer: RIPWIRE_QD_EVIDENCE=dump writes one line per row to stderr (a side channel, never the answer), for the blind-label
// join (tools/sig_join.py, on file + symbol + kind). Later lanes (SIG-1..5) apply the rule per kind behind their own switch.
//
// ABSENT IS NEUTRAL. A fact this build does not have (churn, scaling-loop reach, the clone baseline sketch, the declined-call
// neighbour, an unresolved row symbol, a graph without an in-edge CSR) reads M1 / X1 / C1 and fires no step; the dump prints it as
// "-" so the join can tell "no" from "not known".
//
// COST (the hoisting rule: loop-invariant work once per graph). Built once when the dump is on: the fan-in vector (4 B per
// symbol, one pass over the in-edge CSR), the entry reach (1 B per symbol, one BFS from the product `main` definitions), the
// (file, line) symbol index (4 B per symbol, one sort) and the root-relative path index (one sort over the files). Per row: two
// binary searches, one role read (cached per file) and one walk of the row symbol's own in-edges. Nothing runs when the dump
// is off.

#include "quality.h"     // Regression, rowGates, the bars, isFixturePath / isTestScriptPath / isVendoredPath, displaySym
#include "filter.h"      // isTestPath, pathTierOf, hasDirSegment
#include "forliteral.h"  // lit_detail::isGeneratedOrDataPath, lit_detail::isSecondaryPath
#include "graph.h"       // fanInFromInEdges, seedForwardReachIf
#include "ingest.h"      // isMinifiedHealth
#include "infra/emit.h"  // emitTo / emitRaw
#include "infra/enumcount.h"  // enumCountIsExact — kCauseCount / kTierCount proved exact beside their enums
#include "btree.hpp"     // gtl btree_map — the path index (house rule: never std::map)

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{
namespace significance
{

// ── file role: ONE function, one enum (DESIGN 2.1). The existing predicates are its inputs and stay as they are. ──────────
enum class FileRole : std::uint8_t { Product = 0, Test, Fixture, Bench, Example, Generated, Vendored, BuildScript, Docs };
inline constexpr std::size_t                                kRoleCount = 9;
inline constexpr std::array<std::string_view, kRoleCount> kRoleNames = { "product", "test", "fixture", "bench", "example",
                                                                         "generated", "vendored", "build-script", "docs" };
inline constexpr std::string_view roleName( FileRole r ) noexcept { return kRoleNames[ static_cast<std::size_t>( r ) ]; }

using RoleMask = std::uint16_t;
inline constexpr RoleMask roleBit( FileRole r ) noexcept { return RoleMask( 1u << static_cast<unsigned>( r ) ); }

// Build files by basename, then by extension. No predicate spelled these before; a row here is a file a build tool reads.
inline constexpr std::array<std::string_view, 15> kBuildScriptNames = { "CMakeLists.txt", "Makefile", "GNUmakefile", "makefile", "meson.build",
                                                                        "build.rs", "setup.py", "conanfile.py", "SConstruct", "BUILD",
                                                                        "BUILD.bazel", "WORKSPACE", "build.gradle", "build.gradle.kts", "Rakefile" };
inline constexpr std::array<std::string_view, 4>  kBuildScriptExts  = { ".cmake", ".mk", ".bzl", ".gradle" };

inline bool isBuildScriptPath( std::string_view rel ) noexcept
{
    const std::size_t      slash = rel.rfind( '/' );
    const std::string_view base  = slash == std::string_view::npos ? rel : rel.substr( slash + 1 );
    return std::find( kBuildScriptNames.begin(), kBuildScriptNames.end(), base ) != kBuildScriptNames.end()
        || std::any_of( kBuildScriptExts.begin(), kBuildScriptExts.end(), [ base ]( std::string_view e ) { return base.ends_with( e ); } );
}

// `rel` is root-relative (relForHash). Precedence, first match: vendored (upstream's shape, whatever it looks like), generated
// (a generated/data name, or a minified body), docs (a prose extension: pathTierOf's own first test), fixture, test (isTestPath
// covers isTestScriptPath), bench (pathTierOf's remaining test-or-bench directories), example (isSecondaryPath), build script,
// product. `health` is null when the file's parse health is not recorded.
inline FileRole fileRoleOf( std::string_view rel, const FileHealth* health, const std::vector<std::string>& vendoredPrefixes ) noexcept
{
    if( quality::isVendoredPath( rel, vendoredPrefixes ) )
    {
        return FileRole::Vendored;
    }
    if( lit_detail::isGeneratedOrDataPath( rel ) || ( health != nullptr && isMinifiedHealth( *health ) ) )
    {
        return FileRole::Generated;
    }
    const PathTier tier = pathTierOf( rel );
    if( tier == PathTier::Doc )
    {
        return FileRole::Docs;
    }
    if( quality::isFixturePath( rel ) || hasDirSegment( rel, "testdata/" ) )
    {
        return FileRole::Fixture;
    }
    if( isTestPath( rel ) )
    {
        return FileRole::Test;
    }
    if( tier == PathTier::TestOrBench )
    {
        return FileRole::Bench;   // bench/ or benches/: the fixture and test reasons were taken above
    }
    if( lit_detail::isSecondaryPath( rel ) )
    {
        return FileRole::Example;
    }
    return isBuildScriptPath( rel ) ? FileRole::BuildScript : FileRole::Product;
}

// ── the per-row evidence: 4 bytes, transient ─────────────────────────────────────────────────────────────────────────────
// Both name tables are INDEXED by their enum (the dump's cause=/base=/would= fields), so neither extent may be a literal:
// an appended enumerator would read one past the end. Each is sized by its enum's count, the count is proved exact beside
// the enum (infra/enumcount.h asks the compiler whether count-1 names an enumerator and count does not), and the table's
// DEDUCED size is asserted against it, so an append that misses a name is a compile error rather than a read past the end.
enum class Cause : std::uint8_t { None = 0, Role, Idiom, Unsure, Margin, SmallFixed, SmallAuthored, LengthOnly, ReachNone };
inline constexpr std::size_t kCauseCount = static_cast<std::size_t>( Cause::ReachNone ) + 1;
static_assert( enumCountIsExact<Cause, kCauseCount>(), "kCauseCount must name the LAST Cause — move it with the append" );
inline constexpr auto kCauseNames = std::to_array<std::string_view>( { "none", "role", "idiom", "unsure", "margin", "small:fixed", "small:authored",
                                                                       "length-only", "reach:none" } );
static_assert( kCauseNames.size() == kCauseCount, "kCauseNames is indexed by Cause — one name per enumerator" );

enum class Tier : std::uint8_t { Gate = 0, Show, Report, Fold };
inline constexpr std::size_t kTierCount = static_cast<std::size_t>( Tier::Fold ) + 1;
static_assert( enumCountIsExact<Tier, kTierCount>(), "kTierCount must name the LAST Tier — move it with the append" );
inline constexpr auto kTierNames = std::to_array<std::string_view>( { "gate", "show", "report", "fold" } );
static_assert( kTierNames.size() == kTierCount, "kTierNames is indexed by Tier — one name per enumerator" );

struct RowEvidence
{
    std::uint8_t magnitude = 1;   // 0 marginal, 1 material, 2 large
    std::uint8_t exposure  = 1;   // 0 off-product, 1 product, 2 reached
    std::uint8_t certainty = 1;   // 0 the detector fell back, 1 decided
    std::uint8_t cause     = 0;   // Cause: the step of DESIGN 3.2 that WOULD fire (None = today's tier stands)
};
static_assert( sizeof( RowEvidence ) == 4, "DESIGN section 0 row 5: 4 transient bytes per row" );

// The kind's column of DESIGN 2.3: the roles its rows fold in, and whether exposure (reach) can demote it. A kind not listed
// folds nowhere and uses no reach (absent is neutral).
struct KindSignals
{
    std::string_view kind;
    RoleMask         foldRoles;
    RoleMask         newOnlyFoldRoles;   // roles that fold only a new-function row (complexity, verbosity: test and bench)
    bool             usesReach;
};
inline constexpr RoleMask kFixGenVend = roleBit( FileRole::Fixture ) | roleBit( FileRole::Generated ) | roleBit( FileRole::Vendored );
inline constexpr RoleMask kAllNonProduct = RoleMask( ( 1u << kRoleCount ) - 1u ) & RoleMask( ~roleBit( FileRole::Product ) );
inline constexpr KindSignals kKindSignals[] = {
    { "api-surface",                roleBit( FileRole::Vendored ) | roleBit( FileRole::Generated ), 0, true },
    { "complexity",                 kFixGenVend, roleBit( FileRole::Test ) | roleBit( FileRole::Bench ), false },
    { "dead-code",                  kFixGenVend | roleBit( FileRole::Example ), 0, false },
    { "defect-shape",               kFixGenVend, 0, false },   // vacuous-assert / zero-evidence: fixture + vendored only (defectFoldRoles)
    { "duplication",                kFixGenVend, 0, false },   // + a test-to-test pair (every member in a test file)
    { "error-masking",              kFixGenVend, 0, false },
    { "nesting",                    kFixGenVend, 0, false },
    { "new-clone-of-reused-helper", kFixGenVend, 0, false },
    { "params",                     kFixGenVend, 0, true },
    { "short-horizon-churn",        kAllNonProduct, 0, false },
    { "tangle",                     kFixGenVend | roleBit( FileRole::Test ) | roleBit( FileRole::Bench ), 0, false },
    { "verbosity",                  kFixGenVend, roleBit( FileRole::Test ) | roleBit( FileRole::Bench ), false },
};
inline bool isCloneKind( std::string_view kind ) noexcept { return kind == "duplication" || kind == "new-clone-of-reused-helper"; }

// The test-only defect facets fold nowhere in a test file (they exist only there).
inline RoleMask defectFoldRoles( std::string_view facet ) noexcept
{
    return facet == "vacuous-assert" || facet == "zero-evidence" ? RoleMask( roleBit( FileRole::Fixture ) | roleBit( FileRole::Vendored ) ) : kFixGenVend;
}

// The bar a numeric row is judged against (tangle in tenths, as its was/now are), 0 for a kind without one.
inline std::uint32_t barOf( std::string_view kind ) noexcept
{
    if( kind == "tangle" )
    {
        return kTangleBar10;
    }
    const quality::MaterialityBar* mb = quality::findRowByKind( std::begin( quality::kMaterialityBars ), std::end( quality::kMaterialityBars ), kind );
    return mb != nullptr ? mb->bar : 0u;
}
inline constexpr std::uint32_t kSigMarginDiv = 3;   // DESIGN 7: the margin band is bar + bar / 3 (ccx <= 19, loc <= 79)

// A tangle row's why= ("nest 3->6, deep 0->39 lines, steer 1->2, 120->180 lines"): the inputs that ROSE, comma-joined, "lines-only"
// when line count is the only change that rose, "" when why= holds no was->now pair (a new function lists single values).
inline std::string tangleRoseOf( std::string_view why )
{
    std::string rose;
    bool        anyPair = false, linesRose = false;
    while( !why.empty() )
    {
        const std::size_t      comma = why.find( ", " );
        const std::string_view seg   = why.substr( 0, comma );
        why                          = comma == std::string_view::npos ? std::string_view() : why.substr( comma + 2 );
        const std::size_t      arrow = seg.find( "->" );
        if( arrow == std::string_view::npos )
        {
            continue;
        }
        anyPair                      = true;
        const std::size_t      sp    = seg.rfind( ' ', arrow );
        const std::string_view label = sp == std::string_view::npos ? std::string_view( "lines" ) : seg.substr( 0, sp );
        const std::string_view wasT  = sp == std::string_view::npos ? seg.substr( 0, arrow ) : seg.substr( sp + 1, arrow - sp - 1 );
        std::string_view       nowT  = seg.substr( arrow + 2 );
        nowT                         = nowT.substr( 0, nowT.find( ' ' ) );
        const auto num = []( std::string_view t ) { std::uint32_t v = 0; for( char c : t ) { if( c < '0' || c > '9' ) { break; } v = v * 10u + std::uint32_t( c - '0' ); } return v; };
        if( num( nowT ) <= num( wasT ) )
        {
            continue;
        }
        if( label == "lines" )
        {
            linesRose = true;
            continue;
        }
        rose += rose.empty() ? "" : ",";
        rose += label;
    }
    if( !anyPair )
    {
        return {};
    }
    return rose.empty() ? ( linesRose ? "lines-only" : "none" ) : rose;
}

// ── once per graph ─────────────────────────────────────────────────────────────────────────────────────────────────────
struct EvidenceContext
{
    const IngestResult&                         ing;
    const Graph&                                g;
    std::string_view                            deltaRoot;
    std::vector<std::string>                    vendoredPrefixes;
    std::vector<std::uint32_t>                  fanIn;        // empty = no in-edge CSR (fan-in absent, neutral)
    std::vector<char>                           entryReach;   // 1 = reached from a product `main`; empty = no seed
    std::size_t                                 entrySeeds = 0;
    std::vector<NodeId>                         byFileLine;   // symbol ids sorted by (fileId, line, id)
    gtl::btree_map<std::string, std::uint32_t>  fileByRel;    // root-relative path -> fileId
    std::vector<std::uint8_t>                   roleByFile;   // FileRole, 0xFF = not read yet

    EvidenceContext( const IngestResult& i, const Graph& gr, std::string_view root, std::string_view configRoot )
        : ing( i ), g( gr ), deltaRoot( root ), vendoredPrefixes( quality::vendoredPathPrefixes( configRoot ) ), roleByFile( i.files.size(), 0xFF )
    {
        if( g.inEdges.rowOffsets() != nullptr )
        {
            fanIn = fanInFromInEdges( ing, g );
        }
        const auto isEntrySeed = [ & ]( NodeId n )
        {
            const Symbol& s = ing.symbols[n];
            return s.name == "main" && ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && roleOfFile( s.fileId ) == FileRole::Product;
        };
        for( NodeId n = 0; n < NodeId( ing.symbols.size() ); ++n )
        {
            entrySeeds += isEntrySeed( n ) ? 1u : 0u;
        }
        if( entrySeeds != 0 && !g.outOff.empty() )
        {
            entryReach = seedForwardReachIf( ing, g, isEntrySeed );
        }
        byFileLine.resize( ing.symbols.size() );
        for( NodeId n = 0; n < NodeId( byFileLine.size() ); ++n )
        {
            byFileLine[n] = n;
        }
        std::sort( byFileLine.begin(), byFileLine.end(), [ & ]( NodeId a, NodeId b )
                   { const Symbol &x = ing.symbols[a], &y = ing.symbols[b]; return x.fileId != y.fileId ? x.fileId < y.fileId : x.line != y.line ? x.line < y.line : a < b; } );
        for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
        {
            fileByRel.emplace( std::string( relForHash( ing.files[f], deltaRoot ) ), f );
        }
    }

    FileRole roleOfFile( std::uint32_t f )
    {
        if( f >= roleByFile.size() )
        {
            return FileRole::Product;
        }
        if( roleByFile[f] == 0xFF )
        {
            const FileHealth* h = f < ing.fileHealth.size() ? &ing.fileHealth[f] : nullptr;
            roleByFile[f]       = static_cast<std::uint8_t>( fileRoleOf( relForHash( ing.files[f], deltaRoot ), h, vendoredPrefixes ) );
        }
        return static_cast<FileRole>( roleByFile[f] );
    }
    // the role of a root-relative path; one the index does not hold (a clone member path) is read from the path alone
    FileRole roleOfRel( const std::string& rel )
    {
        const auto indexed = fileByRel.find( rel );
        return indexed != fileByRel.end() ? roleOfFile( indexed->second ) : fileRoleOf( rel, nullptr, vendoredPrefixes );
    }
    // The row's symbol: a definition starting on the row's line (the one whose canonical id the row names first, when several do),
    // else the innermost definition spanning it (a defect-shape site row names its site's line). kNoNode = not resolved.
    NodeId symbolAt( std::uint32_t f, std::uint32_t line, std::string_view firstSym ) const
    {
        const auto lo = std::lower_bound( byFileLine.begin(), byFileLine.end(), std::pair{ f, line }, [ & ]( NodeId n, std::pair<std::uint32_t, std::uint32_t> k )
                                          { const Symbol& s = ing.symbols[n]; return s.fileId != k.first ? s.fileId < k.first : s.line < k.second; } );
        NodeId exact = kNoNode;
        for( auto it = lo; it != byFileLine.end() && ing.symbols[*it].fileId == f && ing.symbols[*it].line == line; ++it )
        {
            if( exact == kNoNode || ( *it < g.canonId.size() && g.canonId[*it] == firstSym ) )
            {
                exact = *it;
            }
        }
        if( exact != kNoNode )
        {
            return exact;
        }
        NodeId inner = kNoNode;
        for( auto it = lo; it != byFileLine.begin(); )
        {
            --it;
            const Symbol& s = ing.symbols[*it];
            if( s.fileId != f )
            {
                break;
            }
            if( s.loc != 0 && s.line + s.loc - 1u >= line && ( inner == kNoNode || s.loc < ing.symbols[inner].loc ) )
            {
                inner = *it;
            }
        }
        return inner;
    }
};

// ── per row ────────────────────────────────────────────────────────────────────────────────────────────────────────────
// Every raw fact the axes were read from. "-" in the dump = absent (not known), never "no".
struct RowFacts
{
    FileRole      role          = FileRole::Product;   // the row's file (a clone row: its first member's)
    bool          located       = false;   // the row has a path that names an indexed file
    NodeId        node          = kNoNode;
    std::int64_t  fanIn         = -1;      // -1 = absent
    std::int64_t  fanInOther    = -1;      // in-edges from definitions in other files
    int           entry         = -1;      // 1 reached from a product main, 0 not, -1 absent (no seed or no graph)
    std::uint32_t bar           = 0;
    std::string   rose;                    // tangle: the inputs that rose (tangleRoseOf)
    std::string   memberRoles;             // clones: each member path's role, comma-joined
    RoleMask      memberRoleSet = 0;       // clones: the roles of every member (0 = no member paths)
};

// `evidence` is spelled out rather than abbreviated to `ev`: in this codebase `ev` names a Symbol's ESSENTIAL complexity, and
// essentialcxcheck's no-ranking arm reads a member access spelled `ev` anywhere outside the emitters as "Symbol::ev is read
// here". A member abbreviated that way would both read as the wrong quantity and blind that gate to a real Symbol::ev read in
// this file, which is the one thing SIG-0 must never do.
struct RowJudgement
{
    RowEvidence evidence;
    RowFacts    facts;
    Tier        base     = Tier::Show;
    Tier        wouldBe  = Tier::Show;
    std::string because;   // the cause with its argument ("role:test", "idiom:one-statement"), "" when None
};

// Where the row is and what reaches it: its file's role, its symbol, fan-in (all and from other files), entry reach, member roles.
inline RowFacts rowFactsOf( const quality::Regression& r, EvidenceContext& cx )
{
    RowFacts            f;
    const auto indexed = cx.fileByRel.find( r.path );   // "" (no locator) is never an indexed path
    f.located          = indexed != cx.fileByRel.end();
    f.role             = r.path.empty() ? FileRole::Product : cx.roleOfRel( r.path );
    f.bar                    = barOf( r.kind );
    if( f.located )
    {
        f.node = cx.symbolAt( indexed->second, r.line, std::string_view( r.sym ).substr( 0, r.sym.find( ' ' ) ) );
    }
    if( f.node != kNoNode && f.node < cx.fanIn.size() )
    {
        f.fanIn                = cx.fanIn[ f.node ];
        const auto*  ro        = cx.g.inEdges.rowOffsets();
        const auto*  ci        = cx.g.inEdges.colIndices();
        std::int64_t other     = 0;
        for( auto k = ro[ f.node ]; k < ro[ f.node + 1 ]; ++k )
        {
            other += ci[k] < cx.ing.symbols.size() && cx.ing.symbols[ ci[k] ].fileId != cx.ing.symbols[ f.node ].fileId ? 1 : 0;
        }
        f.fanInOther = other;
    }
    if( f.node != kNoNode && !cx.entryReach.empty() )
    {
        f.entry = f.node < cx.entryReach.size() && cx.entryReach[ f.node ] != 0 ? 1 : 0;
    }
    if( isCloneKind( r.kind ) )
    {
        for( const std::string& p : r.memberPaths )
        {
            const FileRole mr = cx.roleOfRel( p );
            f.memberRoles += f.memberRoles.empty() ? "" : ",";
            f.memberRoles += roleName( mr );
            f.memberRoleSet |= roleBit( mr );
        }
    }
    return f;
}

// The roles in which this row's kind folds (DESIGN 2.3): the kind's own, the new-function-only ones on a new row, a defect facet's.
inline RoleMask foldRolesOf( const quality::Regression& r, const KindSignals* ks ) noexcept
{
    if( r.kind == "defect-shape" )
    {
        return defectFoldRoles( r.facet );
    }
    if( ks == nullptr )
    {
        return 0;
    }
    return r.isNewSymbol ? RoleMask( ks->foldRoles | ks->newOnlyFoldRoles ) : ks->foldRoles;
}

// Exposure, and the role a fold would name ("" = no fold). A clone row folds only when EVERY member is in a fold role (a
// product member keeps it, as the vendored clone exemption reads), or every member is in a test file (a test-to-test pair).
inline std::pair<std::uint8_t, std::string> exposureOf( const quality::Regression& r, const RowFacts& f, RoleMask fold )
{
    const RoleMask   roles = isCloneKind( r.kind ) && f.memberRoleSet != 0 ? f.memberRoleSet : roleBit( f.role );
    const bool       product = ( roles & roleBit( FileRole::Product ) ) != 0;
    if( !product && ( roles & RoleMask( ~fold ) ) == 0 )
    {
        return { 0, std::string( roleName( f.role ) ) };
    }
    if( isCloneKind( r.kind ) && roles == roleBit( FileRole::Test ) )
    {
        return { 0, "test-pair" };
    }
    const bool reached = f.fanIn >= std::int64_t( quality::kReusedHelperMinFanin ) || f.entry == 1;
    return { std::uint8_t( reached && f.role == FileRole::Product ? 2 : 1 ), {} };
}

// Magnitude: 0 marginal (the margin band of a new function, bar + 1 parameters with no similar run, a tangle rise by lines alone,
// a clone the idiom check names), 2 large (the ceiling, 4x the bar, monster growth), else 1. Kinds with no magnitude read 1.
inline std::uint8_t magnitudeOf( const quality::Regression& r, const RowFacts& f ) noexcept
{
    if( r.kind == "complexity" || r.kind == "verbosity" )
    {
        const bool large = r.ceiling != 0 || r.now >= quality::newSymbolCeiling( f.bar ) || ( r.kind == "complexity" && r.facet == quality::kMonsterFacet );
        return large ? 2 : r.isNewSymbol && r.now < f.bar + f.bar / kSigMarginDiv ? 0 : 1;
    }
    if( r.kind == "params" )
    {
        return r.now == quality::kParamBar + 1u && r.facet.empty() ? 0 : 1;
    }
    if( r.kind == "tangle" )
    {
        return !r.isNewSymbol && f.rose == "lines-only" ? 0 : 1;
    }
    if( isCloneKind( r.kind ) )
    {
        return r.facet.empty() ? 1 : 0;   // idiom= set: a listed shape (cloneidiom.h)
    }
    return 1;
}

// THE RULE (DESIGN 3.2), first match wins, demote-only: the cause and the tier it WOULD give. Computed, never applied in SIG-0.
inline std::pair<Cause, Tier> ruleStepOf( const quality::Regression& r, const RowEvidence& evidence, const KindSignals* ks,
                                          bool reachMeasured ) noexcept
{
    if( evidence.exposure == 0 )
    {
        return { Cause::Role, Tier::Fold };
    }
    if( isCloneKind( r.kind ) && !r.facet.empty() )
    {
        return { Cause::Idiom, Tier::Fold };
    }
    if( evidence.certainty == 0 )
    {
        return { Cause::Unsure, Tier::Report };
    }
    if( evidence.magnitude == 0 )
    {
        return { r.kind == "tangle" ? Cause::LengthOnly : Cause::Margin, Tier::Report };
    }
    // reachMeasured is required by ABSENT IS NEUTRAL at the top of this file: a fact this build does not have fires NO step.
    // exposure cannot carry the distinction -- `reached` is false for a MEASURED entry=0 and for an ABSENT entry=-1 alike, so both
    // read X1, and RowEvidence is size-locked at 4 bytes (DESIGN section 0 row 5) with no room for a fourth signal. Without this
    // guard a product library with no main (entry stays -1) had its seven-parameter low-fan-in rows reported cause=reach:none
    // would=report, asserting reach was measured and found absent when it was never measured at all. CodeRabbit on #910.
    if( ks != nullptr && ks->usesReach && reachMeasured && evidence.magnitude == 1 && evidence.exposure == 1 )
    {
        return { Cause::ReachNone, Tier::Report };
    }
    return { Cause::None, Tier::Show };
}

inline RowJudgement judgeRow( const quality::Regression& r, EvidenceContext& cx )
{
    RowJudgement       j;
    const KindSignals* ks = quality::findRowByKind( std::begin( kKindSignals ), std::end( kKindSignals ), r.kind );
    j.base                = quality::rowGates( r ) ? Tier::Gate : Tier::Show;
    j.facts               = rowFactsOf( r, cx );
    if( r.kind == "tangle" )
    {
        j.facts.rose = tangleRoseOf( r.why );
    }
    auto [ exposure, foldRole ] = exposureOf( r, j.facts, foldRolesOf( r, ks ) );
    j.evidence.exposure         = exposure;
    j.evidence.magnitude        = magnitudeOf( r, j.facts );
    j.evidence.certainty        = 1;   // no named fallback is wired into a row yet (DESIGN 2.3's C0 facts are later lanes')
    const auto [ cause, tier ]  = ruleStepOf( r, j.evidence, ks, j.facts.entry >= 0 );   // entry == -1 is ABSENT, never a measured "not reached"
    j.evidence.cause            = static_cast<std::uint8_t>( cause );
    j.wouldBe                   = cause == Cause::None ? j.base : tier;
    j.because                   = cause == Cause::None  ? std::string()
                                : cause == Cause::Role  ? "role:" + foldRole
                                : cause == Cause::Idiom ? "idiom:" + r.facet
                                                        : std::string( kCauseNames[ static_cast<std::size_t>( cause ) ] );
    return j;
}

// ── the dump ───────────────────────────────────────────────────────────────────────────────────────────────────────────
// The switch: RIPWIRE_QD_EVIDENCE=dump, exactly; any other value (or none) is off, and then nothing below runs.

// A value with no tab, newline or backslash in it (the line is TSV of key=value).
inline void appendField( std::string& line, std::string_view key, std::string_view value )
{
    line += '\t';
    line += key;
    line += '=';
    if( value.empty() )
    {
        line += '-';
        return;
    }
    for( char c : value )
    {
        line += c == '\t' ? std::string_view( "\\t" ) : c == '\n' ? std::string_view( "\\n" ) : c == '\\' ? std::string_view( "\\\\" ) : std::string_view( &c, 1 );
    }
}
inline std::string countText( std::int64_t v ) { return v < 0 ? std::string( "-" ) : std::to_string( v ); }

// One header line, then one line per row in the answer's order:
//   qd-evidence v=1 rows=N fanin=ok|absent entry_seeds=K
//   qd-evidence-row kind= sym= p= key= facet= origin= sev= base= M= X= C= cause= would= role= node= fan_in= fan_in_other= entry=
//                   churn= was= now= bar= ceiling= rose= member_roles= ccx= loc= params=
// `rows` are the answer's rows (in scope, after the ack ratchet). `configRoot` is the repository (its .ripwire_config).
inline void dumpEvidenceWhenAsked( std::FILE* out, const std::vector<quality::Regression>& rows, const IngestResult& ing, const Graph& g,
                                   std::string_view deltaRoot, std::string_view configRoot )
{
    const char* const mode = std::getenv( "RIPWIRE_QD_EVIDENCE" );
    if( mode == nullptr || std::string_view( mode ) != "dump" )
    {
        return;
    }
    EvidenceContext cx( ing, g, deltaRoot, configRoot );
    emitTo( out, "qd-evidence\tv=1\trows={}\tfanin={}\tentry_seeds={}\n", rows.size(), cx.fanIn.empty() ? "absent" : "ok", cx.entrySeeds );
    for( const quality::Regression& r : rows )
    {
        const RowJudgement j = judgeRow( r, cx );
        std::string        line( "qd-evidence-row" );
        appendField( line, "kind", r.kind );
        appendField( line, "sym", quality::displaySym( r.sym, deltaRoot ) );
        appendField( line, "p", r.path.empty() ? std::string() : r.path + ":" + std::to_string( r.line ) );
        appendField( line, "key", std::format( "{:016x}", r.key ) );
        appendField( line, "facet", r.facet );
        appendField( line, "origin", r.isNewSymbol ? ( r.isMoved ? "moved" : "new-symbol" ) : "preexisting" );
        appendField( line, "sev", r.isMinor ? "minor" : "major" );
        appendField( line, "base", kTierNames[ static_cast<std::size_t>( j.base ) ] );
        appendField( line, "M", std::to_string( j.evidence.magnitude ) );
        appendField( line, "X", std::to_string( j.evidence.exposure ) );
        appendField( line, "C", std::to_string( j.evidence.certainty ) );
        appendField( line, "cause", j.because.empty() ? std::string( "none" ) : j.because );
        appendField( line, "would", kTierNames[ static_cast<std::size_t>( j.wouldBe ) ] );
        appendField( line, "role", roleName( j.facts.role ) );
        appendField( line, "node", j.facts.node == kNoNode ? std::string() : std::to_string( j.facts.node ) );
        appendField( line, "fan_in", countText( j.facts.fanIn ) );
        appendField( line, "fan_in_other", countText( j.facts.fanInOther ) );
        appendField( line, "entry", countText( j.facts.entry ) );
        appendField( line, "churn", "" );   // not read in SIG-0 (absent in ref-pair mode; DESIGN Q3: an ordering key)
        appendField( line, "was", quality::rowValueText( r, r.was ) );
        appendField( line, "now", quality::rowValueText( r, r.now ) );
        appendField( line, "bar", j.facts.bar == 0 ? std::string() : quality::metricValueText( r.kind, j.facts.bar ) );
        appendField( line, "ceiling", r.ceiling == 0 ? std::string() : std::to_string( r.ceiling ) );
        appendField( line, "rose", j.facts.rose );
        appendField( line, "member_roles", j.facts.memberRoles );
        const Symbol* s = j.facts.node == kNoNode ? nullptr : &ing.symbols[ j.facts.node ];
        appendField( line, "ccx", s == nullptr ? std::string() : std::to_string( s->ccx ) );
        appendField( line, "loc", s == nullptr ? std::string() : std::to_string( s->loc ) );
        appendField( line, "params", s == nullptr ? std::string() : std::to_string( s->params ) );
        line += '\n';
        emitRaw( out, line.c_str() );
    }
}

}   // namespace significance
}   // namespace rw
