#pragma once

// qcoupling.h — the facts behind --quality-delta's coupling kind (#845): what a change did to the tree's
// file→file dependency structure, compared between the baseline and the target the way every other kind is.
//
//   new-cycle        a file-level import cycle (a strongly connected component, Tarjan 1972) that is new at the
//                    target, a file that joins an existing one, or two existing ones merged into one. GATES
//                    unless every file the change put in a cycle is test code (test scope: report-only).
//                    A cycle is the one yes/no fact in the set (pt-act's noise study on #845: 18 real merge
//                    pairs, no cycle moved), and cycles predict defects and change-proneness (Oyetoyan et al.).
//   coupling-change  Ca (afferent: who depends on it) and Ce (efferent: what it depends on) rose, at three
//                    granularities, each row saying which with at=:
//                      file    distinct in-repo files, from the same load-time graph --deps reads;
//                      dir     distinct directories, with I/A/D — src/arch.h computeModuleMetrics, --arch's numbers;
//                      module  distinct layers the repo declares in its `.ripwire_arch_rules` (the --arch grammar),
//                              because a directory is often, not always, a subsystem.
//                    REPORT-ONLY. cand="1" marks |dCa| or |dCe| >= 3, the first gating candidate #845 ruled on.
//                    A row says the change made coupling GROW on an existing unit (El Emam et al. 2001: size
//                    confounds the absolute levels, so the level alone is never the finding).
//
// A file in a language whose file edges this build does not read (LangFacts::fileEdges Unmeasured) has no row:
// its zeros would be the missing data. The answer names those languages (coupling_unread_for_lang=) instead.
//
// The baseline half (CouplingSnap) is computed from the base tree qd already ingests, in computeSnapshot, and is
// stored in the qsnap/qbase blob beside the per-symbol records: no git walk of its own. The target half is the same
// function over the target index, so both sides are one rule.
//
// SEAM (PR2): class-level coupling (CBO/RFC, type-to-type Ca/Ce) is another CouplingAt value with its own facts in
// CouplingSnap and its own pass in couplingFindings; the finding record, the row adapter and the legend already
// carry an at= that is not fixed to these three.

#include "model.h"
#include "graph.h"              // resolveStructuralIncludeAdj, rustContainmentCut, sccCycles — the --deps graph and its cycle cut
#include "arch.h"               // computeModuleMetrics (Martin Ca/Ce/I/A/D per directory), ArchRules, archLayerOf, fnv1a64
#include "lintrules.h"          // langOfPath, noFileEdgeLangBit — the languages whose file edges are not read
#include "filter.h"             // isTestPath — the test scope a new cycle is judged in
#include "infra/sortutil.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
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
    std::vector<std::uint64_t> fileHashes;      // sorted fnv1a64 of EVERY file's relative path: "the file existed"
    std::vector<CouplingDir>   dirs;            // sorted by path
    std::uint32_t              unreadLangs = 0; // bit i = Lang( i ): languages of non-test files whose edges are not read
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
    const std::string_view rel = relForHash( path, root );
    return rel.empty() ? std::string( "." ) : std::string( rel );
}

// The coupling facts of one indexed tree. Edges are the LOAD-TIME graph --deps and --arch read (lazy imports out,
// un-deduped occurrences folded to one), so a row here and a number there agree.
inline CouplingSnap couplingSnapOf( const IngestResult& ing, std::string_view root )
{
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

// ── the blob form (appended to the qsnap blob; quality.h serializeSnapshot / deserializeSnapshot) ──────────────────
namespace couplingblob
{
template <class T>
inline void put( std::string& buf, T v )
{
    buf.append( reinterpret_cast<const char*>( &v ), sizeof( T ) );
}
template <class T>
inline bool get( const char*& p, const char* end, T& out )
{
    if( end - p < static_cast<std::ptrdiff_t>( sizeof( T ) ) )
    {
        return false;
    }
    std::memcpy( &out, p, sizeof( T ) );
    p += sizeof( T );
    return true;
}
inline void putText( std::string& buf, std::string_view s )
{
    put( buf, std::uint32_t( s.size() ) );
    buf.append( s );
}
inline bool getText( const char*& p, const char* end, std::string& out )
{
    std::uint32_t n = 0;
    if( !get( p, end, n ) || std::uint64_t( end - p ) < n )
    {
        return false;
    }
    out.assign( p, n );
    p += n;
    return true;
}
inline void putWords( std::string& buf, const std::vector<std::uint64_t>& v )
{
    put( buf, std::uint32_t( v.size() ) );
    for( const std::uint64_t x : v )
    {
        put( buf, x );
    }
}
// `limit` bounds an index word's two halves (an edge names two paths); 0 = a plain word
inline bool getWords( const char*& p, const char* end, std::vector<std::uint64_t>& v, std::uint64_t limit )
{
    std::uint32_t n = 0;
    if( !get( p, end, n ) || std::uint64_t( end - p ) / sizeof( std::uint64_t ) < n )
    {
        return false;
    }
    v.resize( n );
    for( std::uint64_t& x : v )
    {
        if( !get( p, end, x ) || ( limit != 0 && ( couplingEdgeFrom( x ) >= limit || couplingEdgeTo( x ) >= limit ) ) )
        {
            return false;
        }
    }
    return std::is_sorted( v.begin(), v.end() );
}
} // namespace couplingblob

inline void appendCouplingBlob( std::string& buf, const CouplingSnap& s )
{
    using namespace couplingblob;
    put( buf, std::uint8_t( s.known ? 1 : 0 ) );
    put( buf, s.unreadLangs );
    put( buf, std::uint32_t( s.paths.size() ) );
    for( const std::string& p : s.paths )
    {
        putText( buf, p );
    }
    putWords( buf, s.edges );
    putWords( buf, s.cut );
    putWords( buf, s.fileHashes );
    put( buf, std::uint32_t( s.dirs.size() ) );
    for( const CouplingDir& d : s.dirs )
    {
        putText( buf, d.path );
        put( buf, d.ca );
        put( buf, d.ce );
        put( buf, d.totalTypes );
        put( buf, d.abstractTypes );
        put( buf, std::uint8_t( d.unknown ? 1 : 0 ) );
    }
}

// false on any short or malformed record (the caller rejects the whole blob, the qsnap way)
inline bool readCouplingBlob( const char*& p, const char* end, CouplingSnap& s )
{
    using namespace couplingblob;
    std::uint8_t  known = 0;
    std::uint32_t pathCount = 0, dirCount = 0;
    if( !get( p, end, known ) || !get( p, end, s.unreadLangs ) || !get( p, end, pathCount ) || std::uint64_t( end - p ) / sizeof( std::uint32_t ) < pathCount )
    {
        return false;
    }
    s.known = known != 0;
    s.paths.resize( pathCount );
    for( std::string& path : s.paths )
    {
        if( !getText( p, end, path ) )
        {
            return false;
        }
    }
    if( !getWords( p, end, s.edges, pathCount ) || !getWords( p, end, s.cut, pathCount ) || !getWords( p, end, s.fileHashes, 0 ) || !get( p, end, dirCount )
        || std::uint64_t( end - p ) / ( sizeof( std::uint32_t ) * 5 ) < dirCount )
    {
        return false;
    }
    s.dirs.resize( dirCount );
    for( CouplingDir& d : s.dirs )
    {
        std::uint8_t unknown = 0;
        if( !getText( p, end, d.path ) || !get( p, end, d.ca ) || !get( p, end, d.ce ) || !get( p, end, d.totalTypes ) || !get( p, end, d.abstractTypes )
            || !get( p, end, unknown ) )
        {
            return false;
        }
        d.unknown = unknown != 0;
    }
    return true;
}

// ── the comparison ───────────────────────────────────────────────────────────────────────────────────────────────
enum class CouplingAt : std::uint8_t { File, Dir, Module };   // PR2 adds Class
inline constexpr std::string_view couplingAtName( CouplingAt at ) noexcept
{
    switch( at )
    {
        case CouplingAt::File:   return "file";
        case CouplingAt::Dir:    return "dir";
        case CouplingAt::Module: return "module";
    }
    UNREACHABLE( "every CouplingAt is named above" );
}
inline constexpr std::string_view kCouplingNewCycle      = "new-cycle";
inline constexpr std::string_view kCouplingChange        = "coupling-change";
inline constexpr std::uint32_t    kCouplingCandidateDelta = 3;   // #845 ruling: |dCa| or |dCe| >= 3 is the first gating candidate
inline constexpr std::size_t      kCouplingCycleShown     = 8;   // a cycle row lists at most this many members, then +N

// One coupling finding, independent of the row type (quality.h adapts it to a Regression).
struct CouplingFinding
{
    std::string_view facet;          // kCouplingNewCycle | kCouplingChange
    std::string      unit;           // the file, directory or module (new-cycle: the first file the change put in the cycle)
    std::uint32_t    was = 0;        // coupling-change: Ca+Ce at the baseline; new-cycle: the largest baseline cycle it grew from
    std::uint32_t    now = 0;        // coupling-change: Ca+Ce now; new-cycle: the cycle's size now
    std::uint64_t    key = 0;        // the ack identity
    bool             isNew      = false;   // the unit did not exist at the baseline
    bool             reportOnly = false;   // sev="minor": every coupling-change row, and a new-cycle in test scope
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
    return ca + ce == 0 ? 0.0 : double( ce ) / double( ca + ce );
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
    const auto it = std::lower_bound( sorted.begin(), sorted.end(), p, []( const std::string& a, std::string_view b ) { return a < b; } );
    return it != sorted.end() && *it == p ? int( it - sorted.begin() ) : -1;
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
        const bool      existed = std::binary_search( base.fileHashes.begin(), base.fileHashes.end(), fnv1a64( units[u] ) )
                               || std::binary_search( baseSorted.begin(), baseSorted.end(), units[u] );
        if( changeFinding( CouplingAt::File, units[u], was.ca[u], was.ce[u], is.ca[u], is.ce[u], !existed, f ) )
        {
            markCandidate( f, was.ca[u], was.ce[u], is.ca[u], is.ce[u] );
            out.push_back( std::move( f ) );
        }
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
        const auto it = std::lower_bound( base.dirs.begin(), base.dirs.end(), d.path, []( const CouplingDir& a, const std::string& b ) { return a.path < b; } );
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

// at="module": the layers `.ripwire_arch_rules` declares, matched against the root-relative path (archLayerOf, --arch's rule)
inline void appendModuleFindings( const CouplingSnap& base, const std::vector<std::string>& basePaths, const CouplingSnap& now, const ArchRules& rules,
                                  std::vector<CouplingFinding>& out )
{
    const int  layerCount = int( rules.layerNames.size() );
    const auto counts     = [ & ]( const CouplingSnap& s, const std::vector<std::string>& paths )
    {
        std::vector<int> layerOf( paths.size() );
        for( std::size_t i = 0; i < paths.size(); ++i )
        {
            layerOf[i] = archLayerOf( rules, paths[i] );
        }
        std::vector<std::pair<int, int>> ue;
        for( const std::uint64_t e : s.edges )
        {
            ue.emplace_back( layerOf[ couplingEdgeFrom( e ) ], layerOf[ couplingEdgeTo( e ) ] );
        }
        return unitCounts( ue, layerCount );
    };
    const UnitCounts was = counts( base, basePaths );
    const UnitCounts is  = counts( now, now.paths );
    for( int m = 0; m < layerCount; ++m )
    {
        CouplingFinding f;
        if( changeFinding( CouplingAt::Module, rules.layerNames[ std::size_t( m ) ], was.ca[m], was.ce[m], is.ca[m], is.ce[m], false, f ) )
        {
            markCandidate( f, was.ca[m], was.ce[m], is.ca[m], is.ce[m] );
            out.push_back( std::move( f ) );
        }
    }
}

// The non-trivial SCCs of a snapshot (containment edges out, as --deps), as sorted lists of path strings.
inline std::vector<std::vector<std::string>> cyclesOf( const CouplingSnap& s, const std::vector<std::string>& paths )
{
    std::vector<std::uint32_t> from, to;
    for( const std::uint64_t e : s.edges )
    {
        if( !std::binary_search( s.cut.begin(), s.cut.end(), e ) )
        {
            from.push_back( couplingEdgeFrom( e ) );
            to.push_back( couplingEdgeTo( e ) );
        }
    }
    const rw::FileAdjacency                  adj = rw::FileAdjacency::fromEdges( std::uint32_t( paths.size() ), from, to, /*dedup=*/true );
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

inline std::string joinListed( const std::vector<std::string>& v )
{
    std::string out;
    for( std::size_t i = 0; i < v.size() && i < kCouplingCycleShown; ++i )
    {
        out += i == 0 ? "" : " ";
        out += v[i];
    }
    if( v.size() > kCouplingCycleShown )
    {
        out += " +" + std::to_string( v.size() - kCouplingCycleShown );
    }
    return out;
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
    for( const std::vector<std::string>& cycle : cyclesOf( now, now.paths ) )
    {
        std::vector<std::string> joined;
        std::vector<int>         grewFrom;
        for( const std::string& p : cycle )
        {
            const auto it = std::lower_bound( cycleOfPath.begin(), cycleOfPath.end(), p, []( const std::pair<std::string, int>& a, const std::string& b ) { return a.first < b; } );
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
        f.was        = largestWas;
        f.now        = std::uint32_t( cycle.size() );
        f.reportOnly = std::all_of( judged.begin(), judged.end(), []( const std::string& p ) { return isTestPath( p ); } );
        std::string identity( "coupling\x1fnew-cycle" );
        for( const std::string& p : cycle )
        {
            identity += '\x1f';
            identity += p;
        }
        f.key = fnv1a64( identity );
        f.attrs.emplace_back( "cycle", joinListed( cycle ) );
        if( !joined.empty() && grewFrom.size() > 0 )
        {
            f.attrs.emplace_back( "joined", joinListed( joined ) );
        }
        if( grewFrom.size() >= 2 )
        {
            f.attrs.emplace_back( "merged", std::to_string( grewFrom.size() ) );
        }
        if( f.reportOnly )
        {
            f.attrs.emplace_back( "scope", "test" );
        }
        out.push_back( std::move( f ) );
    }
}
} // namespace couplingdetail

// The repo's declared modules: `.ripwire_arch_rules` at the target root, read only when it is a regular file (a link is not
// followed). `state` is "" when there is none, "read" when its layers were loaded, "unread" when it is present and unusable.
struct CouplingModules
{
    ArchRules   rules;
    std::string state;
};
inline constexpr std::string_view kCouplingRulesFile = ".ripwire_arch_rules";
inline CouplingModules couplingModulesAt( std::string_view root )
{
    CouplingModules        out;
    std::error_code        ec;
    const std::filesystem::path path = std::filesystem::path( root.empty() ? std::string_view( "." ) : root ) / std::string( kCouplingRulesFile );
    const auto             st   = std::filesystem::symlink_status( path, ec );
    if( ec || !std::filesystem::exists( st ) )
    {
        return out;
    }
    if( !std::filesystem::is_regular_file( st ) )
    {
        out.state = "unread";
        return out;
    }
    out.rules = parseArchRules( path.string() );
    out.state = out.rules.loaded && !out.rules.layerNames.empty() ? "read" : "unread";
    return out;
}

// Every coupling finding of the target against the baseline. `renamedFrom` (Snapshot::renamedFrom: the git rename record)
// re-spells a baseline file at its current path, so a renamed file is the same unit and a renamed cycle member is not "new".
template <class RenameMap>
inline std::vector<CouplingFinding> couplingFindings( const CouplingSnap& base, const CouplingSnap& now, const CouplingModules& modules, const RenameMap& renamedFrom )
{
    std::vector<CouplingFinding> out;
    if( !base.known || !now.known )
    {
        return out;
    }
    std::vector<std::string> basePaths = base.paths;   // re-spelled at the current paths; order changes, so edges re-map below
    if( !renamedFrom.empty() )
    {
        std::vector<std::pair<std::string, std::string>> earlierToNow;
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
            const auto it = std::lower_bound( earlierToNow.begin(), earlierToNow.end(), p, []( const std::pair<std::string, std::string>& a, const std::string& b ) { return a.first < b; } );
            if( it != earlierToNow.end() && it->first == p )
            {
                p = it->second;
            }
        }
    }
    couplingdetail::appendCycleFindings( base, basePaths, now, out );
    couplingdetail::appendFileFindings( base, basePaths, now, out );
    couplingdetail::appendDirFindings( base, now, out );
    if( modules.state == "read" )
    {
        couplingdetail::appendModuleFindings( base, base.paths, now, modules.rules, out );
    }
    return out;
}

} // namespace rw::quality
