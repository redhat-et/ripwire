#pragma once

// forgraphpull.h — GRAPH PULL on the routed --for lens: a file the CODE links to the top-ranked files gets a
// bounded raise of the lexical score it already has.
//
// The question it answers: a change that touches the file the task names usually touches the files that call
// it, are called by it, or import it — and those files often share none of the task's words, so they rank
// 11th to 50th on text alone. The top-ranked files are the evidence the ranker is surest of; the resolved call
// graph and the resolved import graph say which other files are coupled to them.
//
// What it does differently from the five rejected lifts (bench/locbench/results/r6_expansion/gate_verdict.txt),
// in that table's own terms:
//   seed      the top-ranked files, each weighted by its score relative to #1 (r4/r6 weighted them equally);
//   edge      resolved CALL edges in both directions, COUNTED — r6 walked imports and read an edge as present or
//             absent. Imports and base/derived pairs can be weighed in by the override; the built-in weights are 0;
//   chooser   coupling: the share of a file's cross-file edges that land on the seeds (or of the seed's that land on it). r4 and r6 picked the
//             neighbour with the highest lexical score, and r4's post-mortem named that chooser as the fault.
//             A hub every file imports has a small share and is not pulled;
//   placement a raise in proportion to coupling, capped below the weakest seed. The earlier rounds wrote the
//             neighbour into a slot just under #1, above files the ranker had placed by evidence.
// A file with no positive lexical score is never raised: an edge alone is not evidence the task is about it.
//
// THE BUILT-IN SETTING IS THE NARROW ONE (measured 2026-12-11, LocBench train, multi-file instances n=38): among the files
// the text ranks 11th to 20th, the ONE with the most call edges to the top 3 files takes file slot 10; slots 1-9 are not
// touched. That gained 4 instances and lost none. The proportional raise described above (override: slot 0) gained 2 and
// lost 2 on the same instances and is not the default.
//
// RIPWIRE_NO_GRAPH_PULL turns it off (byte-identical to the ranking without this pass).
// RIPWIRE_GRAPH_PULL="<seeds>,<mul%>,<add%>,<dir%>,<syms>,<import x10>,<inheritance x10>,<share>,<slot>,<max files>,<window>,<need import>" overrides the constants below for calibration.

#include "model.h"
#include "graph.h"
#include "resolve.h"   // buildPreciseIncludeAdj — resolved file->file import/include edges
#include "siblift.h"   // siblift_detail::dirOf — the ONE "directory of a path" primitive
#include "infra/emit.h"
#include "infra/sortutil.h"   // sortUnique
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace rw
{

struct GraphPullParams
{
    std::uint32_t seeds  = 3;     // top-ranked files that pull
    std::uint32_t mulPct = 0;     // proportional mode (slot == 0): raise = score * mulPct% * coupling ...
    std::uint32_t addPct = 0;     // ... + topScore * addPct% * coupling
    std::uint32_t dirPct = 0;     // coupling a same-directory file gets from a seed with no edge to it, percent
    std::uint32_t syms   = 3;     // symbols per pulled file that are raised, best first (0 = every positive one)
    std::uint32_t impW10 = 0;     // weight of one resolved import, in tenths of a call edge (0 = imports are not read)
    std::uint32_t inhW10 = 0;     // weight of one base/derived pair, in tenths of a call edge (0 = inheritance is not read)
    std::uint32_t share  = 3;     // whose edges the coupling is a share of: 0 the pulled file's, 1 the larger of its and the seed's, 2 their geometric
                                  // mean; 3 = no share, the seed-weighted edge count itself (for choosing the most-connected file)
    // PLACEMENT instead of a proportional raise, when slot > 0: the `maxFiles` most-coupled files ranked below file slot `slot` and
    // within the first `window` files are placed AT that slot — every file above it keeps its place.
    std::uint32_t slot       = 10;  // 1-based file slot a placed file takes (0 = proportional raise, the fields above)
    std::uint32_t maxFiles   = 1;   // files placed at most (0 = 1)
    std::uint32_t window     = 20;  // only files within this many leading files are placed (0 = any)
    std::uint32_t needImport = 0;   // 1 = a placed file must also share a resolved import with a seed
};

inline constexpr std::uint32_t kGraphPullMaxSeeds     = 10;
inline constexpr std::uint32_t kGraphPullMaxPct       = 1000;
inline constexpr float         kGraphPullEdgeSmoothing = 2.0f;   // a file with one edge, to a seed, is coupled 1/3 — not 1
inline constexpr float         kGraphPullSeedCeiling  = 0.98f;   // a pulled file stops this far under the weakest seed
inline constexpr std::size_t   kGraphPullMaxSiblings  = 32;      // a base with more implementor files than this couples none of them to each other

// Twelve decimal fields, comma-separated, each capped; nullopt for anything else.
inline std::optional<GraphPullParams> graphPullParamsParse( std::string_view s )
{
    std::array<std::uint32_t, 12> v {};
    std::size_t                  field = 0;
    bool                         digit = false;
    for( const char ch : s )
    {
        if( ch == ',' )
        {
            if( !digit || ++field >= v.size() ) { return std::nullopt; }
            digit = false;
            continue;
        }
        if( !strkern::isAsciiDigit( ch ) ) { return std::nullopt; }
        v[ field ] = v[ field ] * 10 + std::uint32_t( ch - '0' );
        digit       = true;
        if( v[ field ] > kGraphPullMaxPct ) { return std::nullopt; }
    }
    if( !digit || field + 1 != v.size() || v[0] == 0 || v[0] > kGraphPullMaxSeeds || v[7] > 3 || v[8] == 1 )
    {
        return std::nullopt;
    }
    return GraphPullParams{ v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11] };
}

// The pass's parameters; nullopt = off. A set-but-rejected override is reported and the pass runs on its constants.
inline std::optional<GraphPullParams> graphPullParams()
{
    if( std::getenv( "RIPWIRE_NO_GRAPH_PULL" ) )
    {
        return std::nullopt;
    }
    const char* env = std::getenv( "RIPWIRE_GRAPH_PULL" );
    if( !env )
    {
        return GraphPullParams{};
    }
    if( const std::optional<GraphPullParams> p = graphPullParamsParse( env ) )
    {
        return p;
    }
    rw::emitTo( stderr, "ripwire: RIPWIRE_GRAPH_PULL is set but malformed or out of range (want \"<seeds 1-{}>,<mul%>,<add%>,<dir%>,<syms>,<import weight x10>,<inheritance weight x10>,<share 0-3>,<slot>,<max files>,<window>,<need import 0-1>\", each at most {}) — the built-in values are used\n",
                kGraphPullMaxSeeds, kGraphPullMaxPct );
    return GraphPullParams{};
}

// Whether the pass will run on this process's environment — the caller turns MaxScore pruning off when it does,
// because a raise multiplies a symbol's score and a pruned score is not that symbol's score.
inline bool graphPullOn()
{
    return !std::getenv( "RIPWIRE_NO_GRAPH_PULL" );
}

struct GraphPullInfo
{
    std::uint32_t fileCount   = 0;   // files with at least one symbol raised
    std::uint32_t symbolCount = 0;   // symbols whose score rose
};

namespace graphpull_detail
{
// The edges between each file and each seed file, and each file's cross-file edge total.
struct Coupling
{
    std::size_t        seeds = 0;
    std::vector<float> toSeed;   // files x seeds, row-major: the edges between that file and that seed, either direction
    std::vector<float> total;    // per file: its cross-file edges, each direction counted
    std::vector<char>  importsSeed;   // per file: 1 = a resolved import joins it and a seed (filled only when imports are read)
};

inline void addEdge( Coupling& c, const std::vector<std::int32_t>& seedOf, std::uint32_t fromFile, std::uint32_t toFile, float w )
{
    if( fromFile == toFile )
    {
        return;
    }
    c.total[ fromFile ] += w;
    c.total[ toFile ] += w;
    if( seedOf[ toFile ] >= 0 )
    {
        c.toSeed[ fromFile * c.seeds + std::size_t( seedOf[ toFile ] ) ] += w;
    }
    if( seedOf[ fromFile ] >= 0 )
    {
        c.toSeed[ toFile * c.seeds + std::size_t( seedOf[ fromFile ] ) ] += w;
    }
}

// File `f`'s coupling to the seeds, in [0,1] (share 3: an edge count): its edges to each seed as a share of its own edges, of that seed's, or of both
// (GraphPullParams::share), each seed weighted by its score relative to #1.
inline float couplingOf( const Coupling& c, std::span<const std::uint32_t> seedFiles, const std::vector<float>& fileBest, std::uint32_t f, std::uint32_t share )
{
    float own = 0.f, theirs = 0.f, both = 0.f, count = 0.f;
    for( std::size_t s = 0; s < c.seeds; ++s )
    {
        const float e = c.toSeed[ f * c.seeds + s ];
        if( e <= 0.f )
        {
            continue;
        }
        const float w        = fileBest[ seedFiles[s] ] / fileBest[ seedFiles[0] ];
        const float ownEdges = c.total[f] + kGraphPullEdgeSmoothing;
        const float seedEdges = c.total[ seedFiles[s] ] + kGraphPullEdgeSmoothing;
        own   += w * e / ownEdges;
        theirs = std::max( theirs, w * e / seedEdges );
        both  += w * e / std::sqrt( ownEdges * seedEdges );
        count += w * e;
    }
    return share == 0 ? own : share == 1 ? std::max( own, theirs ) : share == 2 ? std::min( both, 1.f ) : count;
}

inline Coupling couplingToSeeds( const IngestResult& ing, const Graph& g, const std::vector<std::int32_t>& seedOf, std::size_t seeds, const GraphPullParams& p )
{
    const std::size_t F = ing.files.size();
    const std::size_t N = ing.symbols.size();
    Coupling          c{ seeds, std::vector<float>( F * seeds, 0.f ), std::vector<float>( F, 0.f ), std::vector<char>( F, 0 ) };
    for( std::size_t u = 0; u + 1 < g.outOff.size() && u < N; ++u )
    {
        for( std::uint32_t e = g.outOff[u]; e < g.outOff[u + 1] && e < g.outTargets.size(); ++e )
        {
            const NodeId v = g.outTargets[e];
            if( v < N && ing.symbols[u].fileId < F && ing.symbols[v].fileId < F )
            {
                addEdge( c, seedOf, ing.symbols[u].fileId, ing.symbols[v].fileId, 1.0f );
            }
        }
    }
    // Inheritance: a derived type's file and its base's file, at an import's weight; and the files implementing ONE base, to
    // each other, at a call's weight — parallel implementations change together and never call one another.
    const float inhW = float( p.inhW10 ) / 10.f;
    for( std::size_t b = 0; inhW > 0.f && b < g.implementors.size() && b < N; ++b )
    {
        std::vector<std::uint32_t> files;
        for( const NodeId d : g.implementors[b] )
        {
            if( d < N && ing.symbols[d].fileId < F && ing.symbols[d].fileId != ing.symbols[b].fileId )
            {
                files.push_back( ing.symbols[d].fileId );
            }
        }
        rw::sortutil::sortUnique( files );
        for( std::size_t i = 0; i < files.size() && ing.symbols[b].fileId < F; ++i )
        {
            addEdge( c, seedOf, files[i], ing.symbols[b].fileId, inhW );
            for( std::size_t j = i + 1; j < files.size() && files.size() <= kGraphPullMaxSiblings; ++j )
            {
                addEdge( c, seedOf, files[i], files[j], 1.0f );
            }
        }
    }
    if( p.impW10 == 0 && p.needImport == 0 )
    {
        return c;
    }
    const rw::FileAdjacency adj = buildPreciseIncludeAdj( ing );
    for( std::uint32_t f = 0; f < F && f < adj.size(); ++f )
    {
        for( const std::uint32_t to : adj[f] )
        {
            if( to < F && to != f )
            {
                c.importsSeed[f]  = c.importsSeed[f] || seedOf[to] >= 0;
                c.importsSeed[to] = c.importsSeed[to] || seedOf[f] >= 0;
                addEdge( c, seedOf, f, to, float( p.impW10 ) / 10.f );
            }
        }
    }
    return c;
}

// Raise `fileId`'s best `syms` positive symbols by `factor`, their order kept. Returns how many rose.
inline std::uint32_t raiseFileSymbols( std::vector<float>& lensRank, const std::vector<std::vector<NodeId>>& fileSyms, std::uint32_t fileId, float factor,
                                       std::uint32_t syms )
{
    std::vector<std::pair<float, NodeId>> best;
    for( const NodeId k : fileSyms[ fileId ] )
    {
        best.emplace_back( lensRank[k], k );
    }
    std::sort( best.begin(), best.end(), []( const auto& a, const auto& b ) { return a.first != b.first ? a.first > b.first : a.second < b.second; } );
    const std::size_t n = syms == 0 ? best.size() : std::min<std::size_t>( syms, best.size() );
    for( std::size_t k = 0; k < n; ++k )
    {
        lensRank[ best[k].second ] = best[k].first * factor;
    }
    return std::uint32_t( n );
}

// PLACEMENT (GraphPullParams::slot): the most-coupled files ranked below file slot `slot` take that slot; the files above it are untouched.
inline bool placeMostCoupled( std::vector<float>& lensRank, const std::vector<std::vector<NodeId>>& fileSyms, const std::vector<float>& fileBest,
                              const std::vector<std::uint32_t>& byBest, const Coupling& c, const GraphPullParams& p, GraphPullInfo* info )
{
    const std::size_t slot = p.slot;   // 1-based, >= 2
    if( byBest.size() <= slot || c.seeds >= slot )
    {
        return false;
    }
    const std::span<const std::uint32_t>           seedFiles( byBest.data(), c.seeds );
    const std::size_t                              last = p.window > 0 ? std::min<std::size_t>( p.window, byBest.size() ) : byBest.size();
    std::vector<std::pair<float, std::size_t>>     cand;   // (coupling, rank index)
    for( std::size_t r = slot; r < last; ++r )
    {
        const float coupling = couplingOf( c, seedFiles, fileBest, byBest[r], p.share );
        if( coupling > 0.f && ( p.needImport == 0 || c.importsSeed[ byBest[r] ] ) )
        {
            cand.emplace_back( coupling, r );
        }
    }
    std::sort( cand.begin(), cand.end(), []( const auto& a, const auto& b ) { return a.first != b.first ? a.first > b.first : a.second < b.second; } );
    const float       target = ( fileBest[ byBest[ slot - 2 ] ] + fileBest[ byBest[ slot - 1 ] ] ) / 2.f;   // between the files at slot-1 and slot
    const std::size_t n      = std::min<std::size_t>( std::max<std::uint32_t>( p.maxFiles, 1 ), cand.size() );
    bool              moved  = false;
    for( std::size_t k = 0; k < n; ++k )
    {
        const std::uint32_t f = byBest[ cand[k].second ];
        if( target <= fileBest[f] )
        {
            continue;
        }
        const std::uint32_t raised = raiseFileSymbols( lensRank, fileSyms, f, target / fileBest[f], p.syms );
        moved = moved || raised > 0;
        if( info && raised > 0 )
        {
            ++info->fileCount;
            info->symbolCount += raised;
        }
    }
    return moved;
}
} // namespace graphpull_detail

// Apply the pull to lensRank (size == ing.symbols.size()). Returns true if any score rose.
inline bool applyGraphPull( const IngestResult& ing, const Graph& g, std::vector<float>& lensRank, const GraphPullParams& p, GraphPullInfo* info = nullptr )
{
    using namespace graphpull_detail;
    const std::size_t F = ing.files.size();
    if( p.seeds == 0 || lensRank.size() != ing.symbols.size() || lensRank.empty() || F < 2 )
    {
        return false;
    }
    std::vector<float>               fileBest( F, 0.f );
    std::vector<std::vector<NodeId>> fileSyms( F );
    for( std::size_t i = 0; i < lensRank.size(); ++i )
    {
        const std::uint32_t f = ing.symbols[i].fileId;
        if( lensRank[i] > 0.f && f < F )
        {
            fileBest[f] = std::max( fileBest[f], lensRank[i] );
            fileSyms[f].push_back( NodeId( i ) );
        }
    }
    std::vector<std::uint32_t> byBest;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( fileBest[f] > 0.f )
        {
            byBest.push_back( f );
        }
    }
    if( byBest.size() < 2 )
    {
        return false;
    }
    std::sort( byBest.begin(), byBest.end(), [ & ]( const std::uint32_t a, const std::uint32_t b ) { return fileBest[a] != fileBest[b] ? fileBest[a] > fileBest[b] : a < b; } );

    const std::size_t  nSeeds   = std::min<std::size_t>( p.seeds, byBest.size() - 1 );
    const float        topScore = fileBest[ byBest[0] ];
    const float        ceiling  = fileBest[ byBest[ nSeeds - 1 ] ] * kGraphPullSeedCeiling;
    std::vector<std::int32_t> seedOf( F, -1 );
    for( std::size_t s = 0; s < nSeeds; ++s )
    {
        seedOf[ byBest[s] ] = std::int32_t( s );
    }
    const Coupling                       c = couplingToSeeds( ing, g, seedOf, nSeeds, p );
    const std::span<const std::uint32_t> seedFiles( byBest.data(), nSeeds );

    bool moved = false;
    if( p.slot > 0 )
    {
        return placeMostCoupled( lensRank, fileSyms, fileBest, byBest, c, p, info );
    }
    for( std::size_t r = nSeeds; r < byBest.size(); ++r )   // rank order: deterministic, and no raise reads another raise
    {
        const std::uint32_t f = byBest[r];
        float coupling = couplingOf( c, seedFiles, fileBest, f, p.share );
        if( p.dirPct > 0 && coupling <= 0.f )
        {
            for( std::size_t s = 0; s < nSeeds; ++s )
            {
                if( siblift_detail::dirOf( ing.files[f] ) == siblift_detail::dirOf( ing.files[ byBest[s] ] ) )
                {
                    coupling = std::max( coupling, fileBest[ byBest[s] ] / topScore * float( p.dirPct ) / 100.f );
                }
            }
        }
        if( coupling <= 0.f )
        {
            continue;
        }
        const float raised = std::min( fileBest[f] * ( 1.f + coupling * float( p.mulPct ) / 100.f ) + topScore * coupling * float( p.addPct ) / 100.f, ceiling );
        if( raised <= fileBest[f] )
        {
            continue;
        }
        const std::uint32_t n = raiseFileSymbols( lensRank, fileSyms, f, raised / fileBest[f], p.syms );
        moved = moved || n > 0;
        if( info && n > 0 )
        {
            ++info->fileCount;
            info->symbolCount += n;
        }
    }
    return moved;
}

} // namespace rw
