#pragma once

// qcoupling.h — the facts behind --quality-delta's coupling kind (#845): what a change did to the tree's
// file→file dependency structure, compared between the baseline and the target the way every other kind is.
//
//   new-cycle        a file-level import cycle (a strongly connected component, Tarjan 1972) that is new at the
//                    target, a file that joins an existing one, or two existing ones merged into one. REPORT-ONLY
//                    (owner 12-15, COUPLING-NARROW-A: untested at PR time, so it never gates). A cycle is the one
//                    yes/no fact in the set (pt-act's noise study on #845: 18 real merge pairs, no cycle moved),
//                    and cycles predict defects and change-proneness (Oyetoyan et al.). Each finding says whether
//                    the cycle SPANS AREAS (cycleSpansAreas: two of its files in directories neither of which holds
//                    the other) and whether it CROSSES NEWLY (it spans, and no baseline cycle it grew from did: a
//                    fresh cycle, a join or a merge that made two areas cyclic); the kind (qdkind_coupling.h) prints
//                    a row only for a cycle that crosses newly and counts the rest: in layered repos 12-46 % of files already sit in a cycle, and the 8 standing cycles a
//                    blind labeller read (tmp/orch-1215/fable-coupling RESULTS.md) were all idiomatic and all
//                    inside one area.
//   coupling-change  Ca (afferent: who depends on it) and Ce (efferent: what it depends on) rose, at three
//                    granularities, each row saying which with at=, in this order:
//                      class   the PRIMARY level (owner 12-02): distinct other types, from the proven call edges between
//                              their members (couplingClassesOf), with cbo= (Chidamber & Kemerer 1994: the coupled types
//                              as one set) and rfc= (its methods plus the distinct methods they call). Only for a type
//                              that existed at the baseline;
//                      file    distinct in-repo files, from the same load-time graph --deps reads;
//                      dir     distinct directories, with I/A/D — src/arch.h computeModuleMetrics, --arch's numbers;
//                    REPORT-ONLY. cand="1" marks |dCa| or |dCe| >= 3, the first gating candidate #845 ruled on.
//                    A row says the change made coupling GROW on an existing unit (El Emam et al. 2001: size
//                    confounds the absolute levels, so the level alone is never the finding). The kind folds
//                    these findings into a root count unless coupling is the only kind selected (owner 12-15:
//                    0 of 998 replayed coupling-change rows were acted on).
//
// A file in a language whose file edges this build does not read (LangFacts::fileEdges Unmeasured) has no row:
// its zeros would be the missing data. The answer names those languages (coupling_unread_for_lang=) instead: beside a coupling
// row, or with no row when the change touched one of their files (couplingUnreadTouched), so a clean answer pays nothing.
//
// The baseline half (CouplingSnap) is computed from the base tree qd already ingests, in computeSnapshot, and is
// stored in the qsnap/qbase blob beside the per-symbol records: no git walk of its own. The target half is the same
// function over the target index, so both sides are one rule. The class facts need the call graph, so Facts::coupling (read
// by coupling_kind::record and ::judge, qdkind_coupling.h) adds them with couplingClassesOf beside it.
//
// SEAM: a further granularity is another CouplingAt value with its own facts in CouplingSnap and its own pass in
// couplingFindings, as at="class" was added; the finding record, the row adapter and the legend carry any at=.

#include "infra/profileScope.h"   // PROFILE_SCOPE_DESCRIBE — compiled out unless -DRIPWIRE_PROFILE=ON
#include "model.h"
#include "graph.h"              // resolveStructuralIncludeAdj, rustContainmentCut, sccCycles — the --deps graph and its cycle cut
#include "arch.h"               // computeModuleMetrics (Martin Ca/Ce/I/A/D per directory), fnv1a64
#include "lintrules.h"          // langOfPath, noFileEdgeLangBit — the languages whose file edges are not read
#include "filter.h"             // isTestPath — the test scope a new cycle is judged in
#include "clones.h"             // langBit — a Lang as one bit of a language mask
#include "infra/sortutil.h"
#include "qsnapio.h"            // qsnapPut / qsnapGet / qsnapCountFits: the blob primitives quality.h writes with
#include "defectshape.h"        // defectshape::detail::capList — a cycle's file list, the defect rows' list form
#include "docparse.h"           // docparse::detail::readWholeFile — an unread-language file's bytes, for its language's digest

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw::quality
{

// ── the baseline record ──────────────────────────────────────────────────────────────────────────────────────────
// One directory's facts as computeModuleMetrics computed them; the I/A/D ratios are re-derived from these counts.
struct CouplingDir
{
    std::string   path;            // root-relative directory, "." for the root
    std::uint32_t ca = 0;
    std::uint32_t ce = 0;
    std::uint32_t totalTypes    = 0;
    std::uint32_t abstractTypes = 0;
    bool          unknown       = false;   // a file here is in a no-edge language (ModuleMetric::couplingUnknown)
};

// A tree's coupling facts, root-relative and sorted, so a base tree and a target tree compare by path.
struct CouplingSnap
{
    bool                       known = false;   // computed by a binary that records it (a sidecar or an older blob: false)
    std::vector<std::string>   paths;           // sorted: every file with at least one in-repo edge
    std::vector<std::uint64_t> edges;           // sorted unique ( from << 32 | to ), indices into paths, from != to
    std::vector<std::uint64_t> cut;             // sorted: the edges a Rust `mod x;` draws (containment), left out of cycles
    std::vector<std::uint64_t> deferred;        // v45 (#995), sorted: the edges whose every directive is a Python import that does not
                                                //   run at module load (TYPE_CHECKING arm, function body), left out of cycles
    std::vector<std::uint64_t> fileHashes;      // sorted fnv1a64 of EVERY file's relative path: "the file existed"
    std::vector<CouplingDir>   dirs;            // sorted by path
    std::uint32_t              unreadLangs = 0; // bit i = Lang( i ): languages of non-test files whose edges are not read
    std::vector<std::uint64_t> unreadDigest;    // v44, parallel to unreadLangs' set bits (lowest first): those files' paths + bytes
    // at="class" (couplingClassesOf): the type graph, method→method and method→type call edges rolled up to the owning types
    bool                       classKnown = false;     // recorded by a binary that computes it (false = not recorded)
    std::vector<std::string>   classIds;               // sorted "path\x1fname": every non-test type with an owner fact
    std::vector<std::uint32_t> classRfc;               // parallel: C&K RFC = distinct own methods + distinct methods they call
    std::vector<std::uint64_t> classEdges;             // sorted unique ( from << 32 | to ), indices into classIds, from != to
    std::uint32_t              classUnreadLangs = 0;   // bit i = Lang( i ): has types but no method was mapped to an owner
    std::uint32_t              classNameEdges   = 0;   // cross-type call edges left out: bound by name alone, split or inferred
    std::vector<std::uint32_t> classLine;              // NEVER SERIALIZED: parallel to classIds, the type's 1-based line (the row locator)
};

inline std::uint64_t packCouplingEdge( std::uint32_t from, std::uint32_t to ) noexcept
{
    return ( std::uint64_t( from ) << 32 ) | to;
}
inline std::uint32_t couplingEdgeFrom( std::uint64_t e ) noexcept { return std::uint32_t( e >> 32 ); }
inline std::uint32_t couplingEdgeTo( std::uint64_t e ) noexcept { return std::uint32_t( e & 0xFFFFFFFFu ); }

// A path as the coupling records spell it: root-relative, "." for the root directory itself.
inline std::string couplingRel( std::string_view path, std::string_view root )
{
    std::string rel( relForHash( path, root ) );
    if( rel.empty() )
    {
        rel = ".";
    }
    return rel;
}

// The digest of each unread language's non-test files (CouplingSnap::unreadDigest): every such file's path and bytes, folded
// in path order, one word per set bit of `langs`. Two trees whose digests differ for a language changed one of its files, and
// that change's coupling is unknown (coupling_unread_for_lang= on an answer with no coupling row). An unreadable file folds a
// fixed word, so it still counts as present.
inline std::vector<std::uint64_t> unreadLangDigests( const IngestResult& ing, const std::vector<std::string>& rel, std::uint32_t langs )
{
    std::vector<std::uint64_t> perLang( 32, 0 );
    for( std::uint32_t f = 0; f < rel.size(); ++f )
    {
        const std::uint32_t bit = isTestPath( rel[f] ) ? 0u : noFileEdgeLangBit( langOfPath( ing.files[f] ) );
        if( bit == 0 )
        {
            continue;
        }
        const std::optional<std::string> bytes = docparse::detail::readWholeFile( diskPath( ing, f ) );
        std::uint64_t&                   d     = perLang[ std::countr_zero( bit ) ];
        const std::uint64_t              words[3] = { d, fnv1a64( rel[f] ), bytes ? fnv1a64( *bytes ) : ~std::uint64_t( 0 ) };
        d = fnv1a64( std::string_view( reinterpret_cast<const char*>( words ), sizeof( words ) ) );
    }
    std::vector<std::uint64_t> out;
    for( std::uint32_t l = 0; l < 32; ++l )
    {
        if( ( ( langs >> l ) & 1u ) != 0 )
        {
            out.push_back( perLang[l] );
        }
    }
    return out;
}

// The unread languages whose files a change touched: a digest that differs, or a language on one side only. Both sides must
// be recorded (known); a baseline without the record answers through coupling_base= instead.
inline std::uint32_t couplingUnreadTouched( const CouplingSnap& base, const CouplingSnap& now ) noexcept
{
    const auto digestOf = []( const CouplingSnap& s, std::uint32_t l )
    {
        const std::uint32_t below = s.unreadLangs & ( ( std::uint32_t( 1 ) << l ) - 1 );
        return s.unreadDigest[ std::popcount( below ) ];
    };
    std::uint32_t touched = base.unreadLangs ^ now.unreadLangs;
    for( std::uint32_t both = base.unreadLangs & now.unreadLangs; both != 0; both &= both - 1 )
    {
        const std::uint32_t l = std::uint32_t( std::countr_zero( both ) );
        touched |= digestOf( base, l ) != digestOf( now, l ) ? std::uint32_t( 1 ) << l : 0u;
    }
    return touched;
}

// COUPLING-NARROW-A: the edges (file-id space) out of a DECLARATION file (LangFacts::api.declarationFiles, TS `.d.ts`), mapped by
// `toSlot` into `deferred`: the file is types only, erased at compile time, so what it imports closes no cycle at runtime.
template <class ToSlot>
inline void appendDeclarationFileEdges( const IngestResult& ing, const std::vector<std::string>& rel, const std::vector<std::uint64_t>& rawEdges,
                                        ToSlot&& toSlot, std::vector<std::uint64_t>& deferred )
{
    for( const std::uint64_t e : rawEdges )
    {
        const std::uint32_t    f    = couplingEdgeFrom( e );
        const std::string_view decl = langFacts( langOfPath( ing.files[f] ) ).api.declarationFiles;
        if( !decl.empty() && rel[f].ends_with( decl ) )
        {
            deferred.push_back( toSlot( e ) );
        }
    }
}

// The coupling facts of one indexed tree. Edges are the LOAD-TIME graph --deps and --arch read (lazy imports out,
// un-deduped occurrences folded to one), so a row here and a number there agree.
inline CouplingSnap couplingSnapOf( const IngestResult& ing, std::string_view root )
{
    PROFILE_SCOPE_DESCRIBE( "qcoupling: couplingSnapOf (file graph + directory rollup)" );
    CouplingSnap snap;
    snap.known = true;
    const std::uint32_t        fileCount = std::uint32_t( ing.files.size() );
    const StructuralIncludeAdj sa        = resolveStructuralIncludeAdj( ing );
    const ContainmentCut       contain   = rustContainmentCut( ing, sa.adj );
    const rw::FileAdjacency&   cycleAdj  = contain.of( sa.adj );

    // file id → its relative path; ids of files that carry an edge, in path order
    std::vector<std::string> rel( fileCount );
    snap.fileHashes.reserve( fileCount );
    for( std::uint32_t f = 0; f < fileCount; ++f )
    {
        rel[f] = couplingRel( ing.files[f], root );
        snap.fileHashes.push_back( fnv1a64( rel[f] ) );
        if( !isTestPath( rel[f] ) )
        {
            snap.unreadLangs |= noFileEdgeLangBit( langOfPath( ing.files[f] ) );
        }
    }
    rw::sortutil::sortUnique( snap.fileHashes );
    snap.unreadDigest = unreadLangDigests( ing, rel, snap.unreadLangs );

    std::vector<std::uint64_t> rawEdges, keptEdges;   // in FILE-id space first
    const std::uint32_t        rows = std::uint32_t( std::min<std::size_t>( sa.adj.size(), fileCount ) );
    for( std::uint32_t f = 0; f < rows; ++f )
    {
        for( const std::uint32_t g : sa.adj[f] )
        {
            if( g < fileCount && g != f )
            {
                rawEdges.push_back( packCouplingEdge( f, g ) );
            }
        }
        if( contain.pairs > 0 )
        {
            for( const std::uint32_t g : cycleAdj[f] )
            {
                if( g < fileCount && g != f )
                {
                    keptEdges.push_back( packCouplingEdge( f, g ) );
                }
            }
        }
    }
    rw::sortutil::sortUnique( rawEdges );
    rw::sortutil::sortUnique( keptEdges );

    // re-index to path order over the files that carry an edge
    std::vector<std::uint32_t> touched;
    for( const std::uint64_t e : rawEdges )
    {
        touched.push_back( couplingEdgeFrom( e ) );
        touched.push_back( couplingEdgeTo( e ) );
    }
    rw::sortutil::sortUnique( touched );
    std::sort( touched.begin(), touched.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return rel[a] < rel[b]; } );
    std::vector<std::uint32_t> slotOf( fileCount, 0 );
    snap.paths.reserve( touched.size() );
    for( const std::uint32_t f : touched )
    {
        slotOf[f] = std::uint32_t( snap.paths.size() );
        snap.paths.push_back( rel[f] );
    }
    const auto toSlots = [ & ]( std::uint64_t e ) { return packCouplingEdge( slotOf[ couplingEdgeFrom( e ) ], slotOf[ couplingEdgeTo( e ) ] ); };
    snap.edges.reserve( rawEdges.size() );
    for( const std::uint64_t e : rawEdges )
    {
        snap.edges.push_back( toSlots( e ) );
    }
    std::sort( snap.edges.begin(), snap.edges.end() );
    snap.deferred.resize( sa.deferredPairs.size() );   // file-id space, the packCouplingEdge packing; every one is a raw edge
    std::transform( sa.deferredPairs.begin(), sa.deferredPairs.end(), snap.deferred.begin(), toSlots );
    appendDeclarationFileEdges( ing, rel, rawEdges, toSlots, snap.deferred );
    rw::sortutil::sortUnique( snap.deferred );
    if( contain.pairs > 0 )
    {
        // the cut edges = the raw edges the containment rule left out
        std::vector<std::uint64_t> cutIds;
        std::set_difference( rawEdges.begin(), rawEdges.end(), keptEdges.begin(), keptEdges.end(), std::back_inserter( cutIds ) );
        for( const std::uint64_t e : cutIds )
        {
            snap.cut.push_back( toSlots( e ) );
        }
        std::sort( snap.cut.begin(), snap.cut.end() );
    }

    // the directory rollup, exactly --arch's
    for( const ModuleMetric& mm : computeModuleMetrics( ing, sa.adj ) )
    {
        snap.dirs.push_back( { couplingRel( mm.path, root ), mm.ca, mm.ce, mm.totalTypes, mm.abstractTypes, mm.couplingUnknown } );
    }
    std::sort( snap.dirs.begin(), snap.dirs.end(), []( const CouplingDir& a, const CouplingDir& b ) { return a.path < b.path; } );
    return snap;
}

// ── at="class": the type graph ───────────────────────────────────────────────────────────────────────────────────
// A type is a class, struct or interface symbol outside test scope. Its members are the callables (methods, and Python's
// functions) it owns, found the way --metrics' lcom4 groups them (graph.h fillQMetricsLcom4: the member's scope names a type
// in the same file), widened twice: a member defined apart from its type (a C++ .cpp, a Rust impl or Go method in another
// file) names a type no other type of that name shares (one resolution, never a guess between two), and a member with no scope (TypeScript methods) belongs to the innermost type
// whose span holds it. Edges are the call graph's, read only where the resolver PROVED the target: a via="name" edge (the
// receiver unproven), a split arm and an inferred one-implementor edge are left out and counted (classNameEdges), since
// counting them lets a common method name couple unrelated types. Test code is out of the graph: a test calling a type is
// not the coupling a design review asks about.
namespace couplingclass
{
// what a symbol kind is to the type graph: a type, a member a type can own, or neither (a declarative table, one row per kind)
enum class TypeRole : std::uint8_t { None, Type, Member };
inline constexpr TypeRole kTypeRoleByKind[] = {
    TypeRole::Member,   // Function (Python's methods are functions with a class scope)
    TypeRole::Member,   // Method
    TypeRole::Type,     // Class
    TypeRole::Type,     // Struct
    TypeRole::Type,     // Interface
    TypeRole::None,     // Var
    TypeRole::None,     // Section
    TypeRole::None,     // Macro
    TypeRole::None,     // Field
    TypeRole::None,     // Other
    TypeRole::None,     // ModuleScope
    TypeRole::None,     // NamedType
    TypeRole::None,     // Alias
    TypeRole::None,     // FuncType
};
static_assert( std::size( kTypeRoleByKind ) == kSymKindCount, "kTypeRoleByKind: one row per SymKind" );
inline TypeRole typeRole( SymKind k ) noexcept
{
    return kTypeRoleByKind[ static_cast<std::size_t>( k ) ];
}
// the languages whose members are often defined in another file than their type (a .cpp, an impl block in another module,
// a Go method beside its package's type, a Swift/Kotlin extension, a C# partial class): a member whose scope names no type
// in its own file belongs to the one type of that name in the tree, when there is exactly one
inline constexpr std::uint32_t kMembersApartLangs = langBit( Lang::Cpp ) | langBit( Lang::C ) | langBit( Lang::ObjC ) | langBit( Lang::Rust ) | langBit( Lang::Go )
                                                  | langBit( Lang::Swift ) | langBit( Lang::Kotlin ) | langBit( Lang::CSharp );
// the last segment of a scope ("ns::Outer::Inner" or "pkg.Outer" -> the innermost name)
inline std::string_view lastScopeSegment( std::string_view scope ) noexcept
{
    const std::size_t colon = scope.rfind( "::" );
    const std::size_t dot   = scope.rfind( '.' );
    std::size_t       cut   = std::string_view::npos;
    if( colon != std::string_view::npos )
    {
        cut = colon + 2;
    }
    if( dot != std::string_view::npos && ( cut == std::string_view::npos || dot + 1 > cut ) )
    {
        cut = dot + 1;
    }
    return cut == std::string_view::npos ? scope : scope.substr( cut );
}
// a type's display name: its scope when the scope already ends in the name (Python spells a class's scope as itself),
// else scope::name, else the bare name
inline std::string typeName( const Symbol& s )
{
    if( s.scope.empty() || s.scope == s.name )
    {
        return std::string( s.name );
    }
    if( lastScopeSegment( s.scope ) == std::string_view( s.name ) )
    {
        return std::string( s.scope );
    }
    return std::string( s.scope ) + "::" + std::string( s.name );
}
// true when the edge's target was proven: not via="name", not a markdown link, not a split arm, not an inferred implementor
inline bool isProvenEdge( const Graph& g, std::size_t e ) noexcept
{
    const std::uint8_t kind = e < g.outNameOnly.size() ? edgeKindByte( g.outNameOnly[ e ] ) : std::uint8_t( 0 );
    if( kind == kEdgeName || kind == kEdgeLink )
    {
        return false;
    }
    return !( e < g.outProv.size() && ( g.outProv[ e ] == kProvSplit || g.outProv[ e ] == kProvImpl ) );
}
} // namespace couplingclass

namespace couplingclass
{
// The types of a tree (non-test class/struct/interface symbols) and the type that owns each symbol.
struct Owners
{
    std::vector<char>                           testFile;      // per file: 1 = test scope, out of the graph
    std::vector<NodeId>                         typeSyms;      // the type symbols, in symbol order
    std::vector<std::vector<NodeId>>            typesInFile;   // per file: its type symbols
    std::vector<std::pair<std::string, NodeId>> byName;        // sorted (bare name, type symbol): the defined-apart fallback
    std::vector<NodeId>                         ownerSym;      // per symbol: the owning type (a type owns itself), kNoNode = none
    std::uint32_t                               typedLangs = 0, ownedLangs = 0;
};

// The one type of that name in the tree, or kNoNode when there is none or more than one (no guess between two).
inline NodeId uniqueTypeNamed( const Owners& o, std::string_view name )
{
    const auto lo = rw::sortutil::lowerBound( o.byName.begin(), o.byName.end(), name, []( const std::pair<std::string, NodeId>& a, std::string_view b ) { return rw::sortutil::svLess( a.first, b ); } );
    if( lo == o.byName.end() || lo->first != name || ( lo + 1 != o.byName.end() && ( lo + 1 )->first == name ) )
    {
        return kNoNode;
    }
    return lo->second;
}

// The type that owns member `s`: its scope names a type in the same file (lcom4's rule), else — defined apart — the one type of
// that name in the tree, else the innermost type in its file whose span holds it.
inline NodeId ownerOfMember( const Owners& o, const IngestResult& ing, const Symbol& s )
{
    if( !s.scope.empty() )
    {
        const std::string_view seg = lastScopeSegment( s.scope );
        for( const NodeId t : o.typesInFile[ s.fileId ] )
        {
            if( std::string_view( ing.symbols[t].name ) == seg )
            {
                return t;
            }
        }
        const NodeId apart = ( kMembersApartLangs & langBit( s.lang ) ) != 0 ? uniqueTypeNamed( o, seg ) : kNoNode;
        if( apart != kNoNode )
        {
            return apart;   // `int Store::get()` in a .cpp, an `impl Store` or a Go method in another file
        }
    }
    NodeId        owner = kNoNode;
    std::uint32_t span  = 0xFFFFFFFFu;
    for( const NodeId t : o.typesInFile[ s.fileId ] )
    {
        const Symbol& ts = ing.symbols[t];
        if( t != s.id && ts.sigStartByte <= s.sigStartByte && s.endByte <= ts.endByte && ts.endByte - ts.sigStartByte < span )
        {
            owner = t;
            span  = ts.endByte - ts.sigStartByte;
        }
    }
    return owner;
}

inline Owners ownersOf( const IngestResult& ing, std::string_view root )
{
    Owners            o;
    const std::size_t fileCount = ing.files.size();
    o.testFile.assign( fileCount, 0 );
    for( std::size_t f = 0; f < fileCount; ++f )
    {
        o.testFile[f] = isTestPath( relForHash( ing.files[f], root ) ) ? 1 : 0;
    }
    o.typesInFile.resize( fileCount );
    o.ownerSym.assign( ing.symbols.size(), kNoNode );
    const auto inScope = [ & ]( const Symbol& s ) { return s.fileId < fileCount && o.testFile[ s.fileId ] == 0; };
    for( const Symbol& s : ing.symbols )
    {
        if( typeRole( s.kind ) == TypeRole::Type && inScope( s ) )
        {
            o.typeSyms.push_back( s.id );
            o.typesInFile[ s.fileId ].push_back( s.id );
            o.byName.emplace_back( std::string( s.name ), s.id );
            o.ownerSym[ s.id ] = s.id;
            o.typedLangs |= langBit( s.lang );
        }
    }
    std::sort( o.byName.begin(), o.byName.end() );
    for( const Symbol& s : ing.symbols )
    {
        const NodeId owner = typeRole( s.kind ) == TypeRole::Member && inScope( s ) ? ownerOfMember( o, ing, s ) : kNoNode;
        if( owner != kNoNode )
        {
            o.ownerSym[ s.id ] = owner;
            o.ownedLangs |= langBit( ing.symbols[ owner ].lang );
        }
    }
    return o;
}

inline constexpr std::uint32_t kNoSlot = 0xFFFFFFFFu;

// snap.classIds (sorted identities "path\x1fname") and classLine; returns each type symbol's slot (two symbols of one identity,
// a re-opened type, share one).
inline std::vector<std::uint32_t> assignClassSlots( CouplingSnap& snap, const IngestResult& ing, const Owners& o, std::string_view root )
{
    std::vector<std::pair<std::string, NodeId>> ids;
    ids.reserve( o.typeSyms.size() );
    for( const NodeId t : o.typeSyms )
    {
        ids.emplace_back( couplingRel( ing.files[ ing.symbols[t].fileId ], root ) + '\x1f' + typeName( ing.symbols[t] ), t );
    }
    std::sort( ids.begin(), ids.end() );
    std::vector<std::uint32_t> slotOfType( ing.symbols.size(), kNoSlot );
    for( const auto& [ id, t ] : ids )
    {
        if( snap.classIds.empty() || snap.classIds.back() != id )
        {
            snap.classIds.push_back( id );
            snap.classLine.push_back( ing.symbols[t].line );
        }
        slotOfType[t] = std::uint32_t( snap.classIds.size() - 1 );
    }
    return slotOfType;
}

// snap.classEdges, classNameEdges and classRfc from the call graph: each proven edge rolled up to (owning type, owning type),
// and RFC's response set per type: its own member names plus the distinct members it calls.
inline void rollUpClassEdges( CouplingSnap& snap, const IngestResult& ing, const Graph& g, const Owners& o, const std::vector<std::uint32_t>& slotOfType )
{
    const std::size_t symbolCount = ing.symbols.size();
    const auto        slotOf      = [ & ]( NodeId sym ) { return o.ownerSym[sym] != kNoNode ? slotOfType[ o.ownerSym[sym] ] : kNoSlot; };
    const auto        memberKey   = [ & ]( NodeId sym ) -> std::uint64_t
    {
        const std::uint32_t slot = slotOf( sym );
        const std::uint64_t name = fnv1a64( ing.symbols[sym].name ) & 0xFFFFFFFFu;   // a declaration and its definition are one method
        return slot != kNoSlot ? ( std::uint64_t( 1 ) << 63 ) | ( std::uint64_t( slot ) << 32 ) | name : ( std::uint64_t( ing.symbols[sym].fileId ) << 32 ) | name;
    };
    std::vector<std::vector<std::uint64_t>> response( snap.classIds.size() );
    const std::size_t                       outRows = g.outOff.empty() ? 0 : std::min( symbolCount, g.outOff.size() - 1 );
    for( NodeId a = 0; a < outRows; ++a )
    {
        const std::uint32_t from     = slotOf( a );
        const bool          isMember = typeRole( ing.symbols[a].kind ) == TypeRole::Member;
        if( from == kNoSlot )
        {
            continue;
        }
        if( isMember )
        {
            response[from].push_back( memberKey( a ) );
        }
        for( std::uint32_t e = g.outOff[a]; e < g.outOff[ std::size_t( a ) + 1 ]; ++e )
        {
            const NodeId b = g.outTargets[e];
            if( b >= symbolCount || o.testFile[ ing.symbols[b].fileId ] != 0 )
            {
                continue;
            }
            const std::uint32_t to       = slotOf( b );
            const bool          crossing = to != kNoSlot && to != from;
            if( !isProvenEdge( g, e ) )
            {
                snap.classNameEdges += crossing ? 1u : 0u;
                continue;
            }
            if( isMember && typeRole( ing.symbols[b].kind ) == TypeRole::Member )
            {
                response[from].push_back( memberKey( b ) );
            }
            if( crossing )
            {
                snap.classEdges.push_back( packCouplingEdge( from, to ) );
            }
        }
    }
    rw::sortutil::sortUnique( snap.classEdges );
    snap.classRfc.resize( response.size() );
    for( std::size_t c = 0; c < response.size(); ++c )
    {
        rw::sortutil::sortUnique( response[c] );
        snap.classRfc[c] = std::uint32_t( response[c].size() );
    }
}
} // namespace couplingclass

// The class facts of one indexed tree into `snap` (its class* fields). `g` is that tree's call graph.
inline void couplingClassesOf( CouplingSnap& snap, const IngestResult& ing, const Graph& g, std::string_view root )
{
    PROFILE_SCOPE_DESCRIBE( "qcoupling: couplingClassesOf (class-level coupling)" );
    const couplingclass::Owners        owners     = couplingclass::ownersOf( ing, root );
    const std::vector<std::uint32_t>   slotOfType = couplingclass::assignClassSlots( snap, ing, owners, root );
    couplingclass::rollUpClassEdges( snap, ing, g, owners, slotOfType );
    snap.classKnown       = true;
    snap.classUnreadLangs = owners.typedLangs & ~owners.ownedLangs;
}

// ── the blob form (appended to the qsnap blob; quality.h serializeSnapshot / deserializeSnapshot) ──────────────────
// Every field through the blob's own primitives (qsnapio.h). A text is a u32 length then its bytes; a word list is a u32
// count then its u64s, sorted, and an index word's two halves are bounded by the list it indexes.
inline void appendCouplingBlob( std::string& buf, const CouplingSnap& s )
{
    const auto text = [ &buf ]( std::string_view t )
    {
        qsnapPut( buf, std::uint32_t( t.size() ) );
        buf.append( t );
    };
    const auto words = [ &buf ]( const std::vector<std::uint64_t>& v )
    {
        qsnapPut( buf, std::uint32_t( v.size() ) );
        for( const std::uint64_t x : v )
        {
            qsnapPut( buf, x );
        }
    };
    qsnapPut( buf, std::uint8_t( s.known ? 1 : 0 ) );
    qsnapPut( buf, s.unreadLangs );
    qsnapPut( buf, std::uint32_t( s.paths.size() ) );
    for( const std::string& p : s.paths )
    {
        text( p );
    }
    words( s.edges );
    words( s.cut );
    words( s.deferred );   // v45 (#995)
    words( s.fileHashes );
    for( const std::uint64_t d : s.unreadDigest )   // v44: one per unreadLangs bit, so no count
    {
        qsnapPut( buf, d );
    }
    qsnapPut( buf, std::uint32_t( s.dirs.size() ) );
    for( const CouplingDir& d : s.dirs )
    {
        text( d.path );
        qsnapPut( buf, d.ca );
        qsnapPut( buf, d.ce );
        qsnapPut( buf, d.totalTypes );
        qsnapPut( buf, d.abstractTypes );
        qsnapPut( buf, std::uint8_t( d.unknown ? 1 : 0 ) );
    }
    // v44: the class facts (classLine is the target's locator, never stored)
    qsnapPut( buf, std::uint8_t( s.classKnown ? 1 : 0 ) );
    qsnapPut( buf, s.classUnreadLangs );
    qsnapPut( buf, s.classNameEdges );
    qsnapPut( buf, std::uint32_t( s.classIds.size() ) );
    for( std::size_t c = 0; c < s.classIds.size(); ++c )
    {
        text( s.classIds[c] );
        qsnapPut( buf, s.classRfc[c] );
    }
    words( s.classEdges );
}

// v47: the unread languages' digests, one per set bit of the already-read unreadLangs (no count of their own)
inline bool readUnreadDigests( const char*& p, const char* end, CouplingSnap& s )
{
    const std::uint32_t digestCount = std::uint32_t( std::popcount( s.unreadLangs ) );   // at most 32
    if( !qsnapCountFits( p, end, digestCount, sizeof( std::uint64_t ) ) )
    {
        return false;
    }
    s.unreadDigest.resize( digestCount );
    return std::all_of( s.unreadDigest.begin(), s.unreadDigest.end(), [ &p, end ]( std::uint64_t& d ) { return qsnapGet( p, end, d ); } );
}

// false on any short or malformed record (the caller rejects the whole blob, the qsnap way)
inline bool readCouplingBlob( const char*& p, const char* end, CouplingSnap& s )
{
    const auto text = [ &p, end ]( std::string& out )
    {
        std::uint32_t n = 0;
        if( !qsnapGet( p, end, n ) || std::uint64_t( end - p ) < n )
        {
            return false;
        }
        out.assign( p, n );
        p += n;
        return true;
    };
    // `entryCount` is the size of the index an edge word's two halves name (a zero-entry index admits no edge);
    // nullopt = a plain word (a file hash), any value
    const auto words = [ &p, end ]( std::vector<std::uint64_t>& v, std::optional<std::uint32_t> entryCount )
    {
        std::uint32_t n = 0;
        if( !qsnapGet( p, end, n ) || !qsnapCountFits( p, end, n, sizeof( std::uint64_t ) ) )
        {
            return false;
        }
        v.resize( n );
        for( std::uint64_t& x : v )
        {
            if( !qsnapGet( p, end, x )
                || ( entryCount && !VALIDATE( couplingEdgeFrom( x ) < *entryCount && couplingEdgeTo( x ) < *entryCount, "a cached coupling edge names two entries of its index" ) ) )
            {
                return false;
            }
        }
        return std::is_sorted( v.begin(), v.end() );
    };
    std::uint8_t  known = 0, classKnown = 0;
    std::uint32_t pathCount = 0, dirCount = 0, classCount = 0;
    if( !qsnapGet( p, end, known ) || !qsnapGet( p, end, s.unreadLangs ) || !qsnapGet( p, end, pathCount )
        || !qsnapCountFits( p, end, pathCount, sizeof( std::uint32_t ) ) )
    {
        return false;
    }
    s.known = known != 0;
    s.paths.resize( pathCount );
    if( !std::all_of( s.paths.begin(), s.paths.end(), text ) || !words( s.edges, pathCount ) || !words( s.cut, pathCount ) || !words( s.deferred, pathCount )
        || !words( s.fileHashes, std::nullopt )
        || !readUnreadDigests( p, end, s ) || !qsnapGet( p, end, dirCount ) || !qsnapCountFits( p, end, dirCount, sizeof( std::uint32_t ) * 5 ) )
    {
        return false;
    }
    s.dirs.resize( dirCount );
    for( CouplingDir& d : s.dirs )
    {
        std::uint8_t unknown = 0;
        if( !text( d.path ) || !qsnapGet( p, end, d.ca ) || !qsnapGet( p, end, d.ce ) || !qsnapGet( p, end, d.totalTypes ) || !qsnapGet( p, end, d.abstractTypes )
            || !qsnapGet( p, end, unknown ) || !VALIDATE( d.abstractTypes <= d.totalTypes, "a cached coupling directory counts no more abstract types than types" )
            || !VALIDATE( d.ca < dirCount && d.ce < dirCount, "a cached coupling directory couples with fewer directories than the record holds" ) )
        {
            return false;
        }
        d.unknown = unknown != 0;
    }
    if( !qsnapGet( p, end, classKnown ) || !qsnapGet( p, end, s.classUnreadLangs ) || !qsnapGet( p, end, s.classNameEdges ) || !qsnapGet( p, end, classCount )
        || !qsnapCountFits( p, end, classCount, sizeof( std::uint32_t ) * 2 ) )
    {
        return false;
    }
    s.classKnown = classKnown != 0;
    s.classIds.resize( classCount );
    s.classRfc.resize( classCount );
    for( std::uint32_t c = 0; c < classCount; ++c )
    {
        if( !text( s.classIds[c] ) || !VALIDATE( s.classIds[c].find( '\x1f' ) != std::string::npos, "a cached class id holds the path-name separator" )
            || !qsnapGet( p, end, s.classRfc[c] ) || ( c > 0 && !( s.classIds[c - 1] < s.classIds[c] ) ) )
        {
            return false;
        }
    }
    return words( s.classEdges, classCount );
}

// ── the comparison ───────────────────────────────────────────────────────────────────────────────────────────────
enum class CouplingAt : std::uint8_t { Class, File, Dir };   // the emit order: class first, the primary level
inline constexpr std::string_view couplingAtName( CouplingAt at ) noexcept
{
    switch( at )
    {
        case CouplingAt::Class:  return "class";
        case CouplingAt::File:   return "file";
        case CouplingAt::Dir:    return "dir";
    }
    UNREACHABLE( "every CouplingAt is named above" );
}
inline constexpr std::string_view kCouplingNewCycle      = "new-cycle";
inline constexpr std::string_view kCouplingChange        = "coupling-change";
inline constexpr std::uint32_t    kCouplingCandidateDelta = 3;   // #845 ruling: |dCa| or |dCe| >= 3 is the first gating candidate

// One coupling finding, independent of the row type (quality.h adapts it to a Regression).
struct CouplingFinding
{
    std::string_view facet;          // kCouplingNewCycle | kCouplingChange
    std::string      unit;           // the type, file or directory (new-cycle: the first file the change put in the cycle)
    std::string      path;           // the root-relative file --scope matches: at="class" the type's (the row's p= locator), at="file" and
                                     //   new-cycle the unit's own; "" for dir
    std::uint32_t    line = 0;       // at="class": the type's 1-based line
    std::uint8_t     rank = 0;       // the emit order within the kind: 0 new-cycle, then 1 + CouplingAt
    std::uint32_t    was = 0;        // coupling-change: Ca+Ce at the baseline; new-cycle: the largest baseline cycle it grew from
    std::uint32_t    now = 0;        // coupling-change: Ca+Ce now; new-cycle: the cycle's size now
    std::uint64_t    key = 0;        // the ack identity
    bool             isNew      = false;   // the unit did not exist at the baseline
    bool             reportOnly = false;   // sev="minor": every coupling finding (owner 12-15: new-cycle is report-only too)
    bool             spansAreas    = false;   // new-cycle: cycleSpansAreas — two of its files in directories neither of which holds the other
    bool             crossesNewly  = false;   // new-cycle: spansAreas, and no baseline cycle it grew from (joined=, merged=) spanned areas
    std::vector<std::pair<std::string_view, std::string>> attrs;   // the row's tail, in emit order
};

namespace couplingdetail
{
// distinct Ca/Ce per unit over an edge list whose ends are already mapped to unit ids (-1 = no unit)
struct UnitCounts
{
    std::vector<std::uint32_t> ca, ce;
};
inline UnitCounts unitCounts( const std::vector<std::pair<int, int>>& unitEdges, int unitCount )
{
    std::vector<std::uint64_t> pairs;
    pairs.reserve( unitEdges.size() );
    for( const auto& [ a, b ] : unitEdges )
    {
        if( a >= 0 && b >= 0 && a != b )
        {
            pairs.push_back( packCouplingEdge( std::uint32_t( a ), std::uint32_t( b ) ) );
        }
    }
    rw::sortutil::sortUnique( pairs );
    UnitCounts c{ std::vector<std::uint32_t>( std::size_t( unitCount ), 0 ), std::vector<std::uint32_t>( std::size_t( unitCount ), 0 ) };
    for( const std::uint64_t e : pairs )
    {
        ++c.ce[ couplingEdgeFrom( e ) ];
        ++c.ca[ couplingEdgeTo( e ) ];
    }
    return c;
}

inline std::string ratio2( double v )
{
    const int hundredths = int( v * 100.0 + 0.5 );
    std::string out = std::to_string( hundredths / 100 ) + ".";
    out += char( '0' + ( hundredths / 10 ) % 10 );
    out += char( '0' + hundredths % 10 );
    return out;
}
inline std::string countMove( std::uint32_t was, std::uint32_t now )
{
    return std::to_string( was ) + ".." + std::to_string( now );
}
inline std::string ratioMove( double was, double now )
{
    return ratio2( was ) + ".." + ratio2( now );
}
inline double instability( std::uint32_t ca, std::uint32_t ce ) noexcept
{
    const std::uint64_t degree = std::uint64_t( ca ) + ce;   // 64-bit: two u32 counts cannot wrap
    return degree == 0 ? 0.0 : double( ce ) / double( degree );
}
inline std::uint32_t absDiff( std::uint32_t a, std::uint32_t b ) noexcept
{
    return a > b ? a - b : b - a;
}

// The coupling-change finding for one unit, or false when neither Ca nor Ce rose.
inline bool changeFinding( CouplingAt at, std::string_view unit, std::uint32_t ca0, std::uint32_t ce0, std::uint32_t ca1, std::uint32_t ce1, bool isNew,
                           CouplingFinding& out )
{
    if( ca1 <= ca0 && ce1 <= ce0 )
    {
        return false;
    }
    out.facet = kCouplingChange;
    out.unit  = std::string( unit );
    out.was   = ca0 + ce0;
    out.now   = ca1 + ce1;
    out.isNew = isNew;
    out.reportOnly = true;   // sev="minor": coupling-change never gates, so it is never counted as a major preexisting-worse row
    out.rank       = std::uint8_t( 1 + std::uint8_t( at ) );
    out.key   = fnv1a64( std::string( "coupling\x1f" ) + std::string( couplingAtName( at ) ) + '\x1f' + std::string( unit ) );
    out.attrs.emplace_back( "at", std::string( couplingAtName( at ) ) );
    out.attrs.emplace_back( "ca", countMove( ca0, ca1 ) );
    out.attrs.emplace_back( "ce", countMove( ce0, ce1 ) );
    out.attrs.emplace_back( "i", ratioMove( instability( ca0, ce0 ), instability( ca1, ce1 ) ) );
    return true;
}
inline void markCandidate( CouplingFinding& f, std::uint32_t ca0, std::uint32_t ce0, std::uint32_t ca1, std::uint32_t ce1 )
{
    if( absDiff( ca0, ca1 ) >= kCouplingCandidateDelta || absDiff( ce0, ce1 ) >= kCouplingCandidateDelta )
    {
        f.attrs.emplace_back( "cand", "1" );
    }
}

inline int indexOfPath( const std::vector<std::string>& sorted, std::string_view p )
{
    const std::string* hit = rw::sortutil::findSorted( sorted, p, rw::sortutil::svLess );
    return hit != nullptr ? int( hit - sorted.data() ) : -1;
}

// at="file": per path, distinct in-repo files on each side
inline void appendFileFindings( const CouplingSnap& base, const std::vector<std::string>& basePaths, const CouplingSnap& now, std::vector<CouplingFinding>& out )
{
    std::vector<std::string> units = basePaths;
    units.insert( units.end(), now.paths.begin(), now.paths.end() );
    rw::sortutil::sortUnique( units );
    const int  unitCount = int( units.size() );
    const auto mapEdges  = [ & ]( const CouplingSnap& s, const std::vector<std::string>& paths )
    {
        std::vector<int> unitOf( paths.size() );
        for( std::size_t i = 0; i < paths.size(); ++i )
        {
            unitOf[i] = indexOfPath( units, paths[i] );
        }
        std::vector<std::pair<int, int>> ue;
        ue.reserve( s.edges.size() );
        for( const std::uint64_t e : s.edges )
        {
            ue.emplace_back( unitOf[ couplingEdgeFrom( e ) ], unitOf[ couplingEdgeTo( e ) ] );
        }
        return unitCounts( ue, unitCount );
    };
    const UnitCounts         was = mapEdges( base, basePaths );
    const UnitCounts         is  = mapEdges( now, now.paths );
    std::vector<std::string> baseSorted = basePaths;   // re-spelled paths are no longer in order
    std::sort( baseSorted.begin(), baseSorted.end() );
    for( int u = 0; u < unitCount; ++u )
    {
        CouplingFinding f;
        const bool      existed = rw::sortutil::binarySearch( base.fileHashes.begin(), base.fileHashes.end(), fnv1a64( units[u] ) )
                               || rw::sortutil::binarySearch( baseSorted.begin(), baseSorted.end(), units[u] );
        if( changeFinding( CouplingAt::File, units[u], was.ca[u], was.ce[u], is.ca[u], is.ce[u], !existed, f ) )
        {
            markCandidate( f, was.ca[u], was.ce[u], is.ca[u], is.ce[u] );
            f.path = units[u];   // --scope reads the row's path: without it a src/ file row was out of every scope
            out.push_back( std::move( f ) );
        }
    }
}

// at="class": per type that existed at the baseline, distinct types on each side (ca/ce), their union (cbo, Chidamber & Kemerer)
// and the response set (rfc). A row when any of the four rose; a new type has none (El Emam et al. 2001: report growth on an
// existing unit, never a level). `baseIds` are the baseline identities re-spelled at their current paths.
struct ClassCounts
{
    std::vector<std::uint32_t> ca, ce, cbo;
};
inline ClassCounts classCounts( const std::vector<std::uint64_t>& edges, std::uint32_t classCount )
{
    ClassCounts                c{ std::vector<std::uint32_t>( classCount, 0 ), std::vector<std::uint32_t>( classCount, 0 ), std::vector<std::uint32_t>( classCount, 0 ) };
    std::vector<std::uint64_t> neighbours;   // ( c << 32 | other ), both directions, for cbo's union
    neighbours.reserve( edges.size() * 2 );
    for( const std::uint64_t e : edges )
    {
        ++c.ce[ couplingEdgeFrom( e ) ];
        ++c.ca[ couplingEdgeTo( e ) ];
        neighbours.push_back( e );
        neighbours.push_back( packCouplingEdge( couplingEdgeTo( e ), couplingEdgeFrom( e ) ) );
    }
    rw::sortutil::sortUnique( neighbours );
    for( const std::uint64_t n : neighbours )
    {
        ++c.cbo[ couplingEdgeFrom( n ) ];
    }
    return c;
}
inline void appendClassFindings( const CouplingSnap& base, const std::vector<std::string>& baseIds, const CouplingSnap& now, std::vector<CouplingFinding>& out )
{
    std::vector<std::pair<std::string_view, std::uint32_t>> wasAt;   // sorted (identity now, baseline slot)
    wasAt.reserve( baseIds.size() );
    for( std::uint32_t c = 0; c < baseIds.size(); ++c )
    {
        wasAt.emplace_back( baseIds[c], c );
    }
    std::sort( wasAt.begin(), wasAt.end(), []( const std::pair<std::string_view, std::uint32_t>& a, const std::pair<std::string_view, std::uint32_t>& b )
               { return rw::sortutil::svLess( a.first, b.first ) || ( a.first == b.first && a.second < b.second ); } );
    const ClassCounts was = classCounts( base.classEdges, std::uint32_t( base.classIds.size() ) );
    const ClassCounts is  = classCounts( now.classEdges, std::uint32_t( now.classIds.size() ) );
    for( std::uint32_t c = 0; c < now.classIds.size(); ++c )
    {
        const std::string& id = now.classIds[c];
        const auto it = rw::sortutil::lowerBound( wasAt.begin(), wasAt.end(), std::string_view( id ), []( const std::pair<std::string_view, std::uint32_t>& a, std::string_view b ) { return rw::sortutil::svLess( a.first, b ); } );
        if( it == wasAt.end() || it->first != id )
        {
            continue;   // a new type: no row
        }
        const std::uint32_t b = it->second;
        if( is.ca[c] <= was.ca[b] && is.ce[c] <= was.ce[b] && is.cbo[c] <= was.cbo[b] && now.classRfc[c] <= base.classRfc[b] )
        {
            continue;
        }
        const std::size_t sep = id.find( '\x1f' );
        CouplingFinding   f;
        f.facet      = kCouplingChange;
        f.unit       = id.substr( sep + 1 );
        f.path       = id.substr( 0, sep );
        f.line       = c < now.classLine.size() ? now.classLine[c] : 0;
        f.was        = was.ca[b] + was.ce[b];
        f.now        = is.ca[c] + is.ce[c];
        f.reportOnly = true;
        f.rank       = std::uint8_t( 1 + std::uint8_t( CouplingAt::Class ) );
        f.key        = fnv1a64( std::string( "coupling\x1f" "class\x1f" ) + id );
        f.attrs.emplace_back( "at", std::string( couplingAtName( CouplingAt::Class ) ) );
        f.attrs.emplace_back( "ca", countMove( was.ca[b], is.ca[c] ) );
        f.attrs.emplace_back( "ce", countMove( was.ce[b], is.ce[c] ) );
        f.attrs.emplace_back( "i", ratioMove( instability( was.ca[b], was.ce[b] ), instability( is.ca[c], is.ce[c] ) ) );
        f.attrs.emplace_back( "cbo", countMove( was.cbo[b], is.cbo[c] ) );
        f.attrs.emplace_back( "rfc", countMove( base.classRfc[b], now.classRfc[c] ) );
        markCandidate( f, was.ca[b], was.ce[b], is.ca[c], is.ce[c] );
        out.push_back( std::move( f ) );
    }
}

// at="dir": computeModuleMetrics' numbers on each side; a directory with a no-edge language has no row (its zeros may be missing data)
inline void appendDirFindings( const CouplingSnap& base, const CouplingSnap& now, std::vector<CouplingFinding>& out )
{
    for( const CouplingDir& d : now.dirs )
    {
        if( d.unknown )
        {
            continue;
        }
        const auto it = rw::sortutil::lowerBound( base.dirs.begin(), base.dirs.end(), d.path, []( const CouplingDir& a, const std::string& b ) { return a.path < b; } );
        const bool existed = it != base.dirs.end() && it->path == d.path;
        if( existed && it->unknown )
        {
            continue;
        }
        const CouplingDir was = existed ? *it : CouplingDir{};
        CouplingFinding   f;
        if( !changeFinding( CouplingAt::Dir, d.path, was.ca, was.ce, d.ca, d.ce, !existed, f ) )
        {
            continue;
        }
        const auto abstractness = []( const CouplingDir& x ) { return x.totalTypes == 0 ? 0.0 : double( x.abstractTypes ) / double( x.totalTypes ); };
        const auto distance     = [ & ]( const CouplingDir& x ) { const double v = abstractness( x ) + instability( x.ca, x.ce ) - 1.0; return v < 0 ? -v : v; };
        f.attrs.emplace_back( "a", ratioMove( abstractness( was ), abstractness( d ) ) );
        f.attrs.emplace_back( "d", ratioMove( distance( was ), distance( d ) ) );
        markCandidate( f, was.ca, was.ce, d.ca, d.ce );
        out.push_back( std::move( f ) );
    }
}

// The cycle graph of a snapshot: its edges minus the containment cut (as --deps) and, unless `withDeferred`, minus the
// deferred edges (#995: an import that does not run at module load closes no cycle at runtime).
inline rw::FileAdjacency cycleAdjOf( const CouplingSnap& s, std::uint32_t pathCount, bool withDeferred )
{
    std::vector<std::uint32_t> from, to;
    for( const std::uint64_t e : s.edges )
    {
        if( !rw::sortutil::binarySearch( s.cut.begin(), s.cut.end(), e )
            && ( withDeferred || !rw::sortutil::binarySearch( s.deferred.begin(), s.deferred.end(), e ) ) )
        {
            from.push_back( couplingEdgeFrom( e ) );
            to.push_back( couplingEdgeTo( e ) );
        }
    }
    return rw::FileAdjacency::fromEdges( pathCount, from, to, /*dedup=*/true );
}

// #995: the deferred edges that close a cycle — both ends in one SCC of the graph WITH the deferred edges — as sorted
// "from\x1fto" path pairs, so a baseline and a target compare by path.
inline std::vector<std::string> deferredCycleEdges( const CouplingSnap& s, const std::vector<std::string>& paths )
{
    std::vector<std::string> out;
    if( s.deferred.empty() )
    {
        return out;
    }
    constexpr std::uint32_t    kNoComp = ~std::uint32_t( 0 );
    std::vector<std::uint32_t> compOf( paths.size(), kNoComp );
    std::uint32_t              compId = 0;
    for( const std::vector<std::uint32_t>& comp : sccCycles( cycleAdjOf( s, std::uint32_t( paths.size() ), /*withDeferred=*/true ) ) )
    {
        for( const std::uint32_t f : comp )
        {
            compOf[f] = compId;
        }
        ++compId;
    }
    for( const std::uint64_t e : s.deferred )
    {
        const std::uint32_t from = couplingEdgeFrom( e ), to = couplingEdgeTo( e );
        if( !rw::sortutil::binarySearch( s.cut.begin(), s.cut.end(), e ) && compOf[from] != kNoComp && compOf[from] == compOf[to] )
        {
            out.push_back( paths[from] + '\x1f' + paths[to] );
        }
    }
    std::sort( out.begin(), out.end() );
    return out;
}

// #995: into *out (when non-null), the deferred cycle-closing edges at the target that the baseline did not have.
inline void countNewDeferredCycleEdges( const CouplingSnap& base, const std::vector<std::string>& basePaths, const CouplingSnap& now, std::uint32_t* out )
{
    if( out == nullptr )
    {
        return;
    }
    const std::vector<std::string> was = deferredCycleEdges( base, basePaths ), isNow = deferredCycleEdges( now, now.paths );
    std::vector<std::string>       fresh;
    std::set_difference( isNow.begin(), isNow.end(), was.begin(), was.end(), std::back_inserter( fresh ) );
    *out = std::uint32_t( fresh.size() );
}

// The non-trivial SCCs of a snapshot (containment and deferred edges out), as sorted lists of path strings.
inline std::vector<std::vector<std::string>> cyclesOf( const CouplingSnap& s, const std::vector<std::string>& paths )
{
    const rw::FileAdjacency                  adj = cycleAdjOf( s, std::uint32_t( paths.size() ), /*withDeferred=*/false );
    std::vector<std::vector<std::string>>    out;
    for( const std::vector<std::uint32_t>& comp : sccCycles( adj ) )
    {
        std::vector<std::string> members;
        members.reserve( comp.size() );
        for( const std::uint32_t f : comp )
        {
            members.push_back( paths[f] );
        }
        std::sort( members.begin(), members.end() );
        out.push_back( std::move( members ) );
    }
    std::sort( out.begin(), out.end() );
    return out;
}

// `outer` is `inner` or one of its ancestors. The repo root ("") is an area of its own: it holds only itself, so a root module
// (index.ts, app.py) in a cycle with a file under src/ spans two areas.
inline bool couplingDirHolds( std::string_view outer, std::string_view inner ) noexcept
{
    return inner == outer || ( !outer.empty() && inner.size() > outer.size() && inner.starts_with( outer ) && inner[ outer.size() ] == '/' );
}

// COUPLING-NARROW-A (owner 12-15): a cycle SPANS AREAS when two of its files sit in directories neither of which holds the other
// (src/ui/ and src/db/). A cycle inside one directory, or down one branch of the tree (src/a.rs and src/a/b.rs: a Rust child
// module under its parent; pkg/__init__.py and pkg/sub/m.py: a Python subpackage under its package), stays in one area. The
// directories of a one-area cycle form a chain, so every one of them holds the deepest: a directory that does not is the
// second area. Language-free: it reads paths only.
inline bool cycleSpansAreas( const std::vector<std::string>& cycle ) noexcept
{
    std::string_view deepest;
    for( const std::string& p : cycle )
    {
        const std::string_view d = includerDir( p );
        deepest                  = d.size() > deepest.size() ? d : deepest;
    }
    return std::any_of( cycle.begin(), cycle.end(), [ deepest ]( const std::string& p ) { return !couplingDirHolds( includerDir( p ), deepest ); } );
}

// COUPLING-NARROW-A: per baseline cycle (spelled at the rename-mapped `basePaths`), whether it already spanned two areas, judged
// at its BASELINE paths: a rename that moved a member across areas (src/ui/b.h -> src/db/b.h) must not make the old one-area
// cycle read as one that already crossed.
inline std::vector<char> baselineCyclesSpanAreas( const CouplingSnap& base, const std::vector<std::string>& basePaths, const std::vector<std::vector<std::string>>& wasCycles )
{
    std::vector<std::pair<std::string, std::string>> atBasePath;   // sorted (path as matched, baseline path)
    atBasePath.reserve( basePaths.size() );
    for( std::size_t i = 0; i < basePaths.size() && i < base.paths.size(); ++i )
    {
        atBasePath.emplace_back( basePaths[ i ], base.paths[ i ] );
    }
    std::sort( atBasePath.begin(), atBasePath.end() );
    std::vector<char> spans( wasCycles.size() );
    std::transform( wasCycles.begin(), wasCycles.end(), spans.begin(), [ & ]( const std::vector<std::string>& c )
    {
        std::vector<std::string> original( c );
        for( std::string& p : original )
        {
            const auto it = rw::sortutil::lowerBound( atBasePath.begin(), atBasePath.end(), p, []( const std::pair<std::string, std::string>& a, const std::string& b ) { return a.first < b; } );
            p = it != atBasePath.end() && it->first == p ? it->second : p;
        }
        return char( cycleSpansAreas( original ) );
    } );
    return spans;
}

// new-cycle: a target cycle with a file no baseline cycle held, or one that merges two baseline cycles
inline void appendCycleFindings( const CouplingSnap& base, const std::vector<std::string>& basePaths, const CouplingSnap& now, std::vector<CouplingFinding>& out )
{
    const std::vector<std::vector<std::string>> wasCycles = cyclesOf( base, basePaths );
    std::vector<std::pair<std::string, int>>    cycleOfPath;   // sorted: a baseline cyclic file → its baseline cycle
    for( int c = 0; c < int( wasCycles.size() ); ++c )
    {
        for( const std::string& p : wasCycles[ std::size_t( c ) ] )
        {
            cycleOfPath.emplace_back( p, c );
        }
    }
    std::sort( cycleOfPath.begin(), cycleOfPath.end() );
    const std::vector<char> wasSpans = baselineCyclesSpanAreas( base, basePaths, wasCycles );
    for( const std::vector<std::string>& cycle : cyclesOf( now, now.paths ) )
    {
        std::vector<std::string> joined;
        std::vector<int>         grewFrom;
        for( const std::string& p : cycle )
        {
            const auto it = rw::sortutil::lowerBound( cycleOfPath.begin(), cycleOfPath.end(), p, []( const std::pair<std::string, int>& a, const std::string& b ) { return a.first < b; } );
            if( it != cycleOfPath.end() && it->first == p )
            {
                grewFrom.push_back( it->second );
            }
            else
            {
                joined.push_back( p );
            }
        }
        rw::sortutil::sortUnique( grewFrom );
        if( joined.empty() && grewFrom.size() < 2 )
        {
            continue;   // the same cycle, or a cycle that only lost files
        }
        std::uint32_t largestWas = 0;
        for( const int c : grewFrom )
        {
            largestWas = std::max( largestWas, std::uint32_t( wasCycles[ std::size_t( c ) ].size() ) );
        }
        // judged on the files the change put into a cycle; a merge of two old cycles is judged on all of them
        const std::vector<std::string>& judged = joined.empty() ? cycle : joined;
        CouplingFinding f;
        f.facet      = kCouplingNewCycle;
        f.unit       = judged.front();
        f.path       = judged.front();   // --scope reads the row's path: without it a new src/ cycle was out of scope=src/ (and gated nothing)
        f.was        = largestWas;
        f.now        = std::uint32_t( cycle.size() );
        f.reportOnly = true;   // owner 12-15 (COUPLING-NARROW-A): untested at PR time, so it never gates
        f.spansAreas   = cycleSpansAreas( cycle );
        f.crossesNewly = f.spansAreas && std::none_of( grewFrom.begin(), grewFrom.end(), [ & ]( int c ) { return wasSpans[ std::size_t( c ) ]; } );
        const bool testScope = std::all_of( judged.begin(), judged.end(), []( const std::string& p ) { return isTestPath( p ); } );
        std::string identity( "coupling\x1fnew-cycle" );
        for( const std::string& p : cycle )
        {
            identity += '\x1f';
            identity += p;
        }
        f.key = fnv1a64( identity );
        f.attrs.emplace_back( "cycle", defectshape::detail::capList( cycle ) );
        if( !joined.empty() && grewFrom.size() > 0 )
        {
            f.attrs.emplace_back( "joined", defectshape::detail::capList( joined ) );
        }
        if( grewFrom.size() >= 2 )
        {
            f.attrs.emplace_back( "merged", std::to_string( grewFrom.size() ) );
        }
        if( testScope )
        {
            f.attrs.emplace_back( "scope", "test" );
        }
        out.push_back( std::move( f ) );
    }
}
} // namespace couplingdetail

// Every coupling finding of the target against the baseline. `renamedFrom` (Snapshot::renamedFrom: the git rename record)
// re-spells a baseline file at its current path, so a renamed file is the same unit and a renamed cycle member is not "new".
// `deferredOut` (#995, optional): the deferred edges that close a cycle at the target and did not at the baseline — the edges
// the new-cycle judgment set aside (the root's coupling_deferred_edges=).
template <class RenameMap>
inline std::vector<CouplingFinding> couplingFindings( const CouplingSnap& base, const CouplingSnap& now, const RenameMap& renamedFrom,
                                                      std::uint32_t* deferredOut = nullptr )
{
    std::vector<CouplingFinding> out;
    if( !base.known || !now.known )
    {
        return out;
    }
    std::vector<std::string>                         basePaths = base.paths;   // re-spelled at the current paths; order changes, so edges re-map below
    std::vector<std::pair<std::string, std::string>> earlierToNow;             // sorted (earlier path, current path)
    if( !renamedFrom.empty() )
    {
        for( const auto& [ current, earlier ] : renamedFrom )
        {
            for( const std::string& e : earlier )
            {
                earlierToNow.emplace_back( e, current );
            }
        }
        std::sort( earlierToNow.begin(), earlierToNow.end() );
        for( std::string& p : basePaths )
        {
            const auto it = rw::sortutil::lowerBound( earlierToNow.begin(), earlierToNow.end(), p, []( const std::pair<std::string, std::string>& a, const std::string& b ) { return a.first < b; } );
            if( it != earlierToNow.end() && it->first == p )
            {
                p = it->second;
            }
        }
    }
    couplingdetail::appendCycleFindings( base, basePaths, now, out );
    couplingdetail::countNewDeferredCycleEdges( base, basePaths, now, deferredOut );
    if( base.classKnown && now.classKnown )
    {
        std::vector<std::string> baseIds = base.classIds;   // "path\x1fname", the path re-spelled like basePaths
        for( std::string& id : baseIds )
        {
            const std::size_t      sep  = id.find( '\x1f' );
            const std::string_view path = std::string_view( id ).substr( 0, sep );
            const auto it = rw::sortutil::lowerBound( earlierToNow.begin(), earlierToNow.end(), path, []( const std::pair<std::string, std::string>& x, std::string_view y ) { return rw::sortutil::svLess( x.first, y ); } );
            if( it != earlierToNow.end() && it->first == path )
            {
                id = it->second + id.substr( sep );
            }
        }
        couplingdetail::appendClassFindings( base, baseIds, now, out );
    }
    couplingdetail::appendFileFindings( base, basePaths, now, out );
    couplingdetail::appendDirFindings( base, now, out );
    return out;
}

} // namespace rw::quality
