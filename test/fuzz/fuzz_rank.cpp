#include "graph.h"
#include "infra/csrverify.h"
#include "pagerank.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace
{

inline constexpr std::size_t kReductionBlockSize = 1024;
inline constexpr std::size_t kMaxFuzzNodes = 2048;
inline constexpr std::size_t kMaxFuzzEdgesPerNode = 16;

// Derived IEEE-754 probability-mass bounds for PageRank (issue #1137).
//
// Let u_d = 2^-53 (binary64 unit roundoff), u_f = 2^-24 (binary32 unit roundoff),
// and B = 1024 (kReductionBlockSize in src/pagerank.cpp).
//
// The block reduction depth over N non-negative entries is:
//   D_red(N) = min(N, B) + ceil(N / B)
//
// Because every edge weight, out-degree, teleport entry, and rank entry is
// non-negative, there is no subtractive cancellation (Higham Theorem 4.2).
// In each power iteration with damping factor alpha in [0, 1):
//   - initial/input teleport normalization drift <= (N + 3) * u_d
//   - dangling mass reduction + teleportScale   <= (D_red(N) + 2) * u_d
//   - wOutDeg promotion/sum + division          <= (dOutMax + 1) * u_d
//   - in-edge CSR gather (prod + sum)           <= (dInMax + 1) * u_d
//   - final affine combination per node         <= 4 * u_d
//   eta(N, dOutMax, dInMax, alpha) =
//     ((N + 3) + alpha * (dOutMax + dInMax + D_red(N) + 6) + 4) * u_d
//
// Each iteration contracts prior mass drift by alpha while injecting
// (1 - alpha) * sum(teleport). Summing the geometric series gives a bound
// valid for ANY iteration count K >= 1 (converged or stopped early), plus
// N * u_d for summing the returned rank vector in double:
//   doubleMassBound(N, dOutMax, dInMax, alpha) =
//     eta(N, dOutMax, dInMax, alpha) / (1 - alpha) + N * u_d
//
// Narrowing rankDouble[i] to float(rankDouble[i]) in rankGraphTeleport
// perturbs each normal entry by at most u_f * r_i and each subnormal/underflow
// entry by at most 2^-150, plus N * u_d for summing promoted entries in double:
//   floatMassBound(N, dOutMax, dInMax, alpha) =
//     u_f * (1.0 + doubleMassBound) + doubleMassBound + N * u_d + N * 2^-150
double reductionDepth( std::size_t nodeCount ) noexcept
{
    if( nodeCount == 0 )
    {
        return 0.0;
    }
    const std::size_t withinBlock = std::min( nodeCount, kReductionBlockSize );
    const std::size_t blockCount = ( nodeCount + kReductionBlockSize - 1 ) / kReductionBlockSize;
    return double( withinBlock + blockCount );
}

double doubleMassBound( std::size_t nodeCount, std::size_t maxOutDegree, std::size_t maxInDegree, double alpha ) noexcept
{
    const double uDouble = std::ldexp( 1.0, -53 );
    const double dRed = reductionDepth( nodeCount );
    const double eta = ( ( double( nodeCount ) + 3.0 )
                         + alpha * ( double( maxOutDegree ) + double( maxInDegree ) + dRed + 6.0 )
                         + 4.0 )
                       * uDouble;
    return eta / ( 1.0 - alpha ) + double( nodeCount ) * uDouble;
}

double floatMassBound( std::size_t nodeCount, std::size_t maxOutDegree, std::size_t maxInDegree, double alpha ) noexcept
{
    const double uDouble = std::ldexp( 1.0, -53 );
    const double uFloat = std::ldexp( 1.0, -24 );
    const double subnormalFloor = std::ldexp( 1.0, -150 );
    const double dBound = doubleMassBound( nodeCount, maxOutDegree, maxInDegree, alpha );
    return uFloat * ( 1.0 + dBound ) + dBound + double( nodeCount ) * ( uDouble + subnormalFloor );
}

struct Stats
{
    std::size_t corpusFiles = 0;
    std::size_t graphsChecked = 0;
    std::size_t nonConvergedChecks = 0;
    double maxDoubleErr = 0.0;
    double maxDoubleBound = 0.0;
    double maxDoubleRatio = 0.0;
    std::size_t worstDoubleNodes = 0;
    double maxFloatErr = 0.0;
    double maxFloatBound = 0.0;
    double maxFloatRatio = 0.0;
    std::size_t worstFloatNodes = 0;

    void recordDouble( double err, double bound, std::size_t nodeCount ) noexcept
    {
        if( err > maxDoubleErr )
        {
            maxDoubleErr = err;
            maxDoubleBound = bound;
            worstDoubleNodes = nodeCount;
        }
        const double ratio = bound > 0.0 ? err / bound : 0.0;
        if( ratio > maxDoubleRatio )
        {
            maxDoubleRatio = ratio;
        }
    }

    void recordFloat( double err, double bound, std::size_t nodeCount ) noexcept
    {
        if( err > maxFloatErr )
        {
            maxFloatErr = err;
            maxFloatBound = bound;
            worstFloatNodes = nodeCount;
        }
        const double ratio = bound > 0.0 ? err / bound : 0.0;
        if( ratio > maxFloatRatio )
        {
            maxFloatRatio = ratio;
        }
    }
};

struct ByteCursor
{
    std::span<const std::uint8_t> data;
    std::size_t pos = 0;

    std::uint8_t nextU8() noexcept
    {
        if( data.empty() )
        {
            return 0;
        }
        if( pos >= data.size() )
        {
            // Deterministic mixing so short corpus inputs still drive varied topologies.
            const std::uint8_t prev = data[pos % data.size()];
            ++pos;
            return std::uint8_t( ( prev * 131u + pos * 17u + 0x5Au ) & 0xFFu );
        }
        return data[pos++];
    }

    std::uint32_t nextU32() noexcept
    {
        std::uint32_t value = 0;
        for( int shift = 0; shift < 32; shift += 8 )
        {
            value |= std::uint32_t( nextU8() ) << shift;
        }
        return value;
    }
};

struct TestGraph
{
    rw::Graph graph;
    std::vector<double> teleportDouble;
    std::vector<float> teleportFloat;
    std::size_t maxOutDegree = 0;
    std::size_t maxInDegree = 0;
    std::string label;
};

struct DirectedEdge
{
    std::uint32_t from = 0;
    std::uint32_t to = 0;
    float weight = 1.0f;
};

TestGraph assembleGraph( std::size_t nodeCount, std::span<const DirectedEdge> edges,
                         std::vector<float> teleportRaw, std::vector<float> priorWeight,
                         const std::string& label )
{
    TestGraph out;
    out.label = label;
    out.graph.wOutDeg.assign( nodeCount, 0.0 );
    out.graph.priorWeight = std::move( priorWeight );

    if( nodeCount == 0 )
    {
        out.graph.inEdges = sparseCsr<float>( 0, 0, 0 );
        return out;
    }

    // Deduplicate/sort edges by (to, from) so the in-edge CSR is canonical and valid.
    std::vector<DirectedEdge> clean;
    clean.reserve( edges.size() );
    for( const DirectedEdge& e : edges )
    {
        if( e.from < nodeCount && e.to < nodeCount && e.from != e.to && std::isfinite( e.weight ) && e.weight > 0.0f )
        {
            clean.push_back( e );
        }
    }
    std::sort( clean.begin(), clean.end(), []( const DirectedEdge& a, const DirectedEdge& b )
    {
        if( a.to != b.to )
        {
            return a.to < b.to;
        }
        return a.from < b.from;
    } );

    // Coalesce parallel edges by summing in float (matching finite positive edge weights).
    std::vector<DirectedEdge> merged;
    merged.reserve( clean.size() );
    for( const DirectedEdge& e : clean )
    {
        if( !merged.empty() && merged.back().to == e.to && merged.back().from == e.from )
        {
            const float sum = merged.back().weight + e.weight;
            if( std::isfinite( sum ) && sum > 0.0f )
            {
                merged.back().weight = sum;
            }
        }
        else
        {
            merged.push_back( e );
        }
    }

    // Build in-edge CSR and per-source degree sums from promoted float edge weights (matches buildGraph).
    std::vector<std::size_t> inDeg( nodeCount, 0 );
    std::vector<std::size_t> outDeg( nodeCount, 0 );
    for( const DirectedEdge& e : merged )
    {
        ++inDeg[e.to];
        ++outDeg[e.from];
        out.graph.wOutDeg[e.from] += double( e.weight );
    }

    for( std::size_t i = 0; i < nodeCount; ++i )
    {
        out.maxInDegree = std::max( out.maxInDegree, inDeg[i] );
        out.maxOutDegree = std::max( out.maxOutDegree, outDeg[i] );
    }

    sparseCsr<float> csr( nodeCount, nodeCount, merged.size() );
    std::uint32_t* rowOffsets = csr.rowOffsets();
    std::uint32_t* colIndices = csr.colIndices();
    float* values = csr.values();

    rowOffsets[0] = 0;
    std::size_t edgeIdx = 0;
    std::size_t mergeIdx = 0;
    for( std::size_t target = 0; target < nodeCount; ++target )
    {
        while( mergeIdx < merged.size() && merged[mergeIdx].to == target )
        {
            colIndices[edgeIdx] = merged[mergeIdx].from;
            values[edgeIdx] = merged[mergeIdx].weight;
            ++edgeIdx;
            ++mergeIdx;
        }
        rowOffsets[target + 1] = std::uint32_t( edgeIdx );
    }
    out.graph.inEdges = std::move( csr );

    // Normalize teleportDouble in double to satisfy pageRankDouble's unit-mass precondition.
    if( teleportRaw.size() != nodeCount )
    {
        teleportRaw.assign( nodeCount, 1.0f );
    }
    double tpSum = 0.0;
    for( const float v : teleportRaw )
    {
        tpSum += double( v );
    }
    if( !( tpSum > 0.0 ) || !std::isfinite( tpSum ) )
    {
        teleportRaw.assign( nodeCount, 1.0f );
        tpSum = double( nodeCount );
    }

    out.teleportFloat = std::move( teleportRaw );
    out.teleportDouble.resize( nodeCount, 0.0 );
    const double invTpSum = 1.0 / tpSum;
    for( std::size_t i = 0; i < nodeCount; ++i )
    {
        out.teleportDouble[i] = double( out.teleportFloat[i] ) * invTpSum;
    }
    return out;
}

float pickEdgeWeight( ByteCursor& cur, std::uint8_t weightMode ) noexcept
{
    static constexpr std::array<float, 12> kWeightTable{
        0.1f, 0.2f, 0.3f, 0.5f, 1.0f, 1.5f, 2.0f, 1e-5f, 1e-3f, 1e2f, 1e4f, 1e5f
    };
    const std::uint8_t sel = cur.nextU8();
    switch( weightMode % 4 )
    {
    case 0:
        return 1.0f;
    case 1:
        return kWeightTable[sel % 3]; // fractional 0.1f, 0.2f, 0.3f
    case 2:
        return kWeightTable[sel % kWeightTable.size()]; // multi-scale 1e-5f..1e5f
    default:
        return 0.0625f * float( 1u + ( sel % 64u ) );
    }
}

std::vector<float> buildTeleport( ByteCursor& cur, std::size_t nodeCount, std::uint8_t teleportMode )
{
    std::vector<float> tp( nodeCount, 0.0f );
    if( nodeCount == 0 )
    {
        return tp;
    }
    switch( teleportMode % 4 )
    {
    case 0: // uniform
        std::fill( tp.begin(), tp.end(), 1.0f / float( nodeCount ) );
        break;
    case 1: // single-hot
        tp[cur.nextU32() % nodeCount] = 1.0f;
        break;
    case 2: // extreme skew (orders of magnitude)
        {
            const std::size_t hot = cur.nextU32() % nodeCount;
            for( std::size_t i = 0; i < nodeCount; ++i )
            {
                tp[i] = ( i == hot ) ? 1.0f : ( ( i % 2 == 0 ) ? 1e-6f : 1e-9f );
            }
        }
        break;
    default: // random positive weights
        {
            bool anyPos = false;
            for( std::size_t i = 0; i < nodeCount; ++i )
            {
                const std::uint8_t b = cur.nextU8();
                tp[i] = ( b % 5 == 0 ) ? 0.0f : float( 1u + b ) * 1e-3f;
                anyPos = anyPos || ( tp[i] > 0.0f );
            }
            if( !anyPos )
            {
                tp[0] = 1.0f;
            }
        }
        break;
    }
    return tp;
}

TestGraph decodeGraph( std::span<const std::uint8_t> bytes, const std::string& label )
{
    ByteCursor cur{ bytes, 0 };
    const std::uint8_t sizeBucket = cur.nextU8();
    const std::uint8_t topoMode = cur.nextU8();
    const std::uint8_t weightMode = cur.nextU8();
    const std::uint8_t teleportMode = cur.nextU8();
    const std::uint8_t priorMode = cur.nextU8();

    std::size_t nodeCount = 0;
    switch( sizeBucket % 5 )
    {
    case 0:
        nodeCount = 0;
        break;
    case 1:
        nodeCount = 1;
        break;
    case 2:
        nodeCount = 2 + ( cur.nextU8() % 63 ); // 2..64
        break;
    case 3:
        nodeCount = 65 + ( cur.nextU32() % 448 ); // 65..512
        break;
    default:
        nodeCount = 1025 + ( cur.nextU32() % ( kMaxFuzzNodes - 1024 ) ); // 1025..2048
        break;
    }

    std::vector<DirectedEdge> edges;
    if( nodeCount >= 2 )
    {
        switch( topoMode % 6 )
        {
        case 0: // all-dangling
            break;
        case 1: // partial-dangling (first half points forward; second half dangling)
            {
                const std::size_t active = std::max<std::size_t>( 1, nodeCount / 2 );
                for( std::size_t u = 0; u < active; ++u )
                {
                    const std::uint32_t v = std::uint32_t( ( u + 1 + ( cur.nextU32() % ( nodeCount - 1 ) ) ) % nodeCount );
                    edges.push_back( { std::uint32_t( u ), v, pickEdgeWeight( cur, weightMode ) } );
                }
            }
            break;
        case 2: // star / hub
            {
                const std::uint32_t hub = cur.nextU32() % std::uint32_t( nodeCount );
                const bool inward = ( cur.nextU8() & 1u ) != 0;
                for( std::uint32_t u = 0; u < nodeCount; ++u )
                {
                    if( u == hub )
                    {
                        continue;
                    }
                    const float w = pickEdgeWeight( cur, weightMode );
                    if( inward )
                    {
                        edges.push_back( { u, hub, w } );
                    }
                    else
                    {
                        edges.push_back( { hub, u, w } );
                    }
                }
            }
            break;
        case 3: // cycle / chain
            {
                const bool closeCycle = ( cur.nextU8() & 1u ) != 0;
                for( std::size_t u = 0; u + 1 < nodeCount; ++u )
                {
                    edges.push_back( { std::uint32_t( u ), std::uint32_t( u + 1 ), pickEdgeWeight( cur, weightMode ) } );
                }
                if( closeCycle )
                {
                    edges.push_back( { std::uint32_t( nodeCount - 1 ), 0u, pickEdgeWeight( cur, weightMode ) } );
                }
            }
            break;
        case 4: // sparse random
            {
                const std::size_t maxPerNode = std::min( nodeCount - 1, kMaxFuzzEdgesPerNode );
                const std::size_t avgEdges = std::min<std::size_t>( nodeCount * 4, 4096 );
                edges.reserve( avgEdges );
                for( std::size_t i = 0; i < avgEdges; ++i )
                {
                    const std::uint32_t u = cur.nextU32() % std::uint32_t( nodeCount );
                    std::uint32_t v = cur.nextU32() % std::uint32_t( nodeCount );
                    if( u == v )
                    {
                        v = ( v + 1 ) % std::uint32_t( nodeCount );
                    }
                    if( maxPerNode > 0 )
                    {
                        edges.push_back( { u, v, pickEdgeWeight( cur, weightMode ) } );
                    }
                }
            }
            break;
        default: // dense small graph (capped at 48 nodes to keep runtime fast)
            {
                const std::size_t denseLimit = std::min<std::size_t>( nodeCount, 48 );
                edges.reserve( denseLimit * ( denseLimit - 1 ) );
                for( std::size_t u = 0; u < denseLimit; ++u )
                {
                    for( std::size_t v = 0; v < denseLimit; ++v )
                    {
                        if( u != v && ( cur.nextU8() % 3 != 0 ) )
                        {
                            edges.push_back( { std::uint32_t( u ), std::uint32_t( v ), pickEdgeWeight( cur, weightMode ) } );
                        }
                    }
                }
            }
            break;
        }
    }

    std::vector<float> teleportRaw = buildTeleport( cur, nodeCount, teleportMode );
    std::vector<float> priorWeight;
    if( nodeCount > 0 && ( priorMode % 3 ) != 0 )
    {
        priorWeight.resize( nodeCount, 1.0f );
        if( ( priorMode % 3 ) == 1 )
        {
            for( std::size_t i = 0; i < nodeCount; ++i )
            {
                priorWeight[i] = float( 1u + ( cur.nextU8() % 16u ) ) * 0.25f;
            }
        }
        else
        {
            // Mix zeros with positive weights to exercise biasPrior's sparse weighting path.
            for( std::size_t i = 0; i < nodeCount; ++i )
            {
                priorWeight[i] = ( cur.nextU8() % 4 == 0 ) ? 0.0f : float( 1u + ( cur.nextU8() % 8u ) );
            }
        }
    }

    return assembleGraph( nodeCount, edges, std::move( teleportRaw ), std::move( priorWeight ), label );
}

bool checkGraph( const TestGraph& tg, bool expectNonConverged, Stats& stats, std::string& errorOut )
{
    const std::size_t nodeCount = tg.graph.wOutDeg.size();
    if( !rw::verifyCsr( tg.graph.inEdges, nodeCount ) )
    {
        errorOut = tg.label + ": verifyCsr failed";
        return false;
    }

    // Arm 1: rw::pageRankDouble at shipped defaults (alpha = 0.85, tolerance = 1e-6, maxIterationCount = 100).
    const rw::PageRankConfig shipped{};
    std::vector<double> rankDouble( nodeCount, 0.0 );
    const rw::PageRankRun run = rw::pageRankDouble( tg.graph.inEdges, tg.graph.wOutDeg, tg.teleportDouble, rankDouble, shipped );

    if( nodeCount == 0 )
    {
        if( run.iterationCount != 0 || !run.hasConverged || !rankDouble.empty() )
        {
            errorOut = tg.label + ": empty graph violated pageRankDouble contract";
            return false;
        }
    }
    else
    {
        double sumDouble = 0.0;
        for( std::size_t i = 0; i < nodeCount; ++i )
        {
            const double v = rankDouble[i];
            if( !std::isfinite( v ) || v < 0.0 )
            {
                std::ostringstream oss;
                oss << tg.label << ": pageRankDouble invalid entry rank[" << i << "]=" << v;
                errorOut = oss.str();
                return false;
            }
            sumDouble += v;
        }
        const double errDouble = std::fabs( sumDouble - 1.0 );
        const double boundDouble = doubleMassBound( nodeCount, tg.maxOutDegree, tg.maxInDegree, shipped.alpha );
        stats.recordDouble( errDouble, boundDouble, nodeCount );
        if( errDouble > boundDouble )
        {
            std::ostringstream oss;
            oss << std::setprecision( 12 ) << tg.label << ": pageRankDouble mass error " << errDouble
                << " exceeded derived bound " << boundDouble << " (N=" << nodeCount
                << ", maxOut=" << tg.maxOutDegree << ", maxIn=" << tg.maxInDegree
                << ", sum=" << sumDouble << ")";
            errorOut = oss.str();
            return false;
        }
        if( expectNonConverged )
        {
            if( run.hasConverged || run.iterationCount != 1 )
            {
                std::ostringstream oss;
                oss << tg.label << ": expected pageRankDouble non-convergence at 1 iter, got converged="
                    << run.hasConverged << " iters=" << run.iterationCount;
                errorOut = oss.str();
                return false;
            }
        }
        else if( !run.hasConverged )
        {
            std::ostringstream oss;
            oss << tg.label << ": pageRankDouble failed to converge at shipped defaults (iters="
                << run.iterationCount << ")";
            errorOut = oss.str();
            return false;
        }
    }

    // Arm 2: rw::rankGraphTeleport (float-narrowed vector consumed by the rest of ripwire).
    const rw::RankedGraph ranked = rw::rankGraphTeleport( tg.graph, tg.teleportFloat );
    if( nodeCount == 0 )
    {
        if( ranked.iterationCount != 0 || !ranked.hasConverged || !ranked.rank.empty() )
        {
            errorOut = tg.label + ": empty graph violated rankGraphTeleport contract";
            return false;
        }
    }
    else
    {
        double sumFloat = 0.0;
        for( std::size_t i = 0; i < nodeCount; ++i )
        {
            const float v = ranked.rank[i];
            if( !std::isfinite( v ) || v < 0.0f )
            {
                std::ostringstream oss;
                oss << tg.label << ": rankGraphTeleport invalid entry rank[" << i << "]=" << v;
                errorOut = oss.str();
                return false;
            }
            sumFloat += double( v );
        }
        const double errFloat = std::fabs( sumFloat - 1.0 );
        const double boundFloat = floatMassBound( nodeCount, tg.maxOutDegree, tg.maxInDegree, double( 0.85f ) );
        stats.recordFloat( errFloat, boundFloat, nodeCount );
        if( errFloat > boundFloat )
        {
            std::ostringstream oss;
            oss << std::setprecision( 12 ) << tg.label << ": rankGraphTeleport float mass error " << errFloat
                << " exceeded derived bound " << boundFloat << " (N=" << nodeCount
                << ", maxOut=" << tg.maxOutDegree << ", maxIn=" << tg.maxInDegree
                << ", sum=" << sumFloat << ")";
            errorOut = oss.str();
            return false;
        }
        if( expectNonConverged )
        {
            if( ranked.hasConverged || ranked.iterationCount != 1 )
            {
                std::ostringstream oss;
                oss << tg.label << ": expected rankGraphTeleport non-convergence at 1 iter, got converged="
                    << ranked.hasConverged << " iters=" << ranked.iterationCount;
                errorOut = oss.str();
                return false;
            }
            ++stats.nonConvergedChecks;
        }
        else if( !ranked.hasConverged )
        {
            std::ostringstream oss;
            oss << tg.label << ": rankGraphTeleport failed to converge at shipped defaults (iters="
                << ranked.iterationCount << ")";
            errorOut = oss.str();
            return false;
        }
    }

    ++stats.graphsChecked;
    return true;
}

bool decodeAndCheck( std::span<const std::uint8_t> bytes, const std::string& label, Stats& stats, std::string& errorOut )
{
    const TestGraph tg = decodeGraph( bytes, label );
    return checkGraph( tg, false, stats, errorOut );
}

std::vector<TestGraph> buildBoundaryGraphs()
{
    std::vector<TestGraph> out;

    // 1. Empty graph
    out.push_back( assembleGraph( 0, {}, {}, {}, "boundary:empty" ) );

    // 2. Single node (dangling)
    out.push_back( assembleGraph( 1, {}, { 1.0f }, {}, "boundary:single-node" ) );

    // 3. All dangling (3 nodes, skewed teleport)
    out.push_back( assembleGraph( 3, {}, { 1.0f, 1e-6f, 1e-9f }, {}, "boundary:all-dangling-skewed" ) );

    // 4. Partial dangling (2-node: 0 -> 1, 1 dangling)
    {
        const std::array<DirectedEdge, 1> edges{ DirectedEdge{ 0, 1, 1.0f } };
        out.push_back( assembleGraph( 2, edges, { 0.5f, 0.5f }, {}, "boundary:partial-dangling-2" ) );
    }

    // 5. Fractional weights 0.1f + 0.2f
    {
        const std::array<DirectedEdge, 2> edges{ DirectedEdge{ 0, 1, 0.1f }, DirectedEdge{ 0, 2, 0.2f } };
        out.push_back( assembleGraph( 3, edges, { 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f }, {}, "boundary:fractional-0.1-0.2" ) );
    }

    // 6. Star/hub (32 nodes pointing to hub 0, single-hot teleport on leaf 31)
    {
        std::vector<DirectedEdge> edges;
        std::vector<float> tp( 32, 0.0f );
        tp[31] = 1.0f;
        for( std::uint32_t u = 1; u < 32; ++u )
        {
            edges.push_back( { u, 0u, 1.0f } );
        }
        out.push_back( assembleGraph( 32, edges, std::move( tp ), {}, "boundary:star-hub-single-hot" ) );
    }

    // 7. Multi-block boundary N = 1024, 1025, 2048 (crosses kReductionBlockSize = 1024)
    for( const std::size_t n : { std::size_t( 1024 ), std::size_t( 1025 ), std::size_t( 2048 ) } )
    {
        std::vector<DirectedEdge> edges;
        std::vector<float> tp( n, 1e-6f );
        std::vector<float> pw( n, 1.0f );
        tp[0] = 1.0f;
        edges.reserve( n * 2 );
        for( std::size_t u = 0; u < n; ++u )
        {
            if( u % 5 != 0 ) // mix dangling nodes with linked nodes
            {
                edges.push_back( { std::uint32_t( u ), std::uint32_t( ( u + 1 ) % n ), ( u % 2 == 0 ) ? 0.1f : 100.0f } );
                edges.push_back( { std::uint32_t( u ), std::uint32_t( ( u + 7 ) % n ), 1e-3f } );
            }
            pw[u] = float( 1u + ( u % 7u ) ) * 0.5f;
        }
        out.push_back( assembleGraph( n, edges, std::move( tp ), std::move( pw ),
                                      "boundary:multiblock-" + std::to_string( n ) ) );
    }

    // 8. Non-trivial cycle with multi-scale edge weights and biased priorWeight
    {
        std::vector<DirectedEdge> edges;
        std::vector<float> tp( 16, 0.0f );
        std::vector<float> pw( 16, 0.0f );
        for( std::uint32_t u = 0; u < 16; ++u )
        {
            edges.push_back( { u, ( u + 1 ) % 16, ( u % 2 == 0 ) ? 1e-5f : 1e5f } );
            tp[u] = float( 1u + u );
            pw[u] = ( u % 3 == 0 ) ? 0.0f : float( 1u + ( u % 5u ) );
        }
        out.push_back( assembleGraph( 16, edges, std::move( tp ), std::move( pw ), "boundary:multiscale-prior" ) );
    }

    return out;
}

std::vector<TestGraph> buildNonConvergingGraphs()
{
    std::vector<TestGraph> out;
    // Two-node graph with 0 -> 1 and asymmetric teleport takes > 1 iteration to reach 1e-6.
    {
        const std::array<DirectedEdge, 1> edges{ DirectedEdge{ 0, 1, 1.0f } };
        out.push_back( assembleGraph( 2, edges, { 0.9f, 0.1f }, {}, "nonconv:2-node" ) );
    }

    // 32-node directed cycle with single-hot teleport takes many iterations to spread mass.
    {
        std::vector<DirectedEdge> edges;
        std::vector<float> tp( 32, 0.0f );
        tp[0] = 1.0f;
        for( std::uint32_t u = 0; u < 32; ++u )
        {
            edges.push_back( { u, ( u + 1 ) % 32, 1.0f } );
        }
        out.push_back( assembleGraph( 32, edges, std::move( tp ), {}, "nonconv:32-cycle" ) );
    }

    // Multi-block 1025-node cycle with skewed teleport and prior weights.
    {
        std::vector<DirectedEdge> edges;
        std::vector<float> tp( 1025, 1e-6f );
        std::vector<float> pw( 1025, 1.0f );
        tp[0] = 1.0f;
        for( std::uint32_t u = 0; u < 1025; ++u )
        {
            edges.push_back( { u, ( u + 1 ) % 1025, 1.0f } );
            pw[u] = float( 1u + ( u % 5u ) );
        }
        out.push_back( assembleGraph( 1025, edges, std::move( tp ), std::move( pw ), "nonconv:1025-cycle" ) );
    }
    return out;
}

} // namespace

#ifdef RIPWIRE_RANK_FUZZ_LIBFUZZER

extern "C" int LLVMFuzzerTestOneInput( const std::uint8_t* data, std::size_t size )
{
    Stats stats;
    std::string error;
    if( !decodeAndCheck( std::span<const std::uint8_t>( data, size ), "libfuzzer", stats, error ) )
    {
        std::cerr << "FAIL: " << error << "\n";
        std::abort();
    }
    return 0;
}

#else

int main( int argc, char** argv )
{
    Stats stats;
    std::string error;

    if( argc >= 2 && std::strcmp( argv[1], "--expect-non-converged" ) == 0 )
    {
        for( const TestGraph& tg : buildNonConvergingGraphs() )
        {
            if( !checkGraph( tg, true, stats, error ) )
            {
                std::cerr << "FAIL: " << error << "\n";
                return 1;
            }
        }
        if( stats.nonConvergedChecks == 0 )
        {
            std::cerr << "FAIL: zero non-convergence checks ran\n";
            return 1;
        }
        std::cout << std::setprecision( 6 )
                  << "OK: non_converged=" << stats.nonConvergedChecks
                  << " graphs=" << stats.graphsChecked
                  << " max_double_err=" << stats.maxDoubleErr
                  << " max_double_bound=" << stats.maxDoubleBound
                  << " max_float_err=" << stats.maxFloatErr
                  << " max_float_bound=" << stats.maxFloatBound
                  << "\n";
        return 0;
    }

    std::filesystem::path corpusDir;
    if( argc >= 2 )
    {
        corpusDir = argv[1];
    }
#ifdef RIPWIRE_RANK_FUZZ_CORPUS
    else
    {
        corpusDir = RIPWIRE_RANK_FUZZ_CORPUS;
    }
#endif

    if( corpusDir.empty() || !std::filesystem::exists( corpusDir ) || !std::filesystem::is_directory( corpusDir ) )
    {
        std::cerr << "FAIL: corpus directory missing: " << corpusDir.string() << "\n";
        return 1;
    }

    std::vector<std::filesystem::path> files;
    for( const auto& entry : std::filesystem::directory_iterator( corpusDir ) )
    {
        if( entry.is_regular_file() )
        {
            files.push_back( entry.path() );
        }
    }
    std::sort( files.begin(), files.end() );

    if( files.empty() )
    {
        std::cerr << "FAIL: corpus directory is empty (zero inputs replayed): " << corpusDir.string() << "\n";
        return 1;
    }

    for( const std::filesystem::path& file : files )
    {
        std::ifstream in( file, std::ios::binary );
        if( !in )
        {
            std::cerr << "FAIL: could not read corpus file: " << file.string() << "\n";
            return 1;
        }
        const std::vector<char> raw( ( std::istreambuf_iterator<char>( in ) ), std::istreambuf_iterator<char>() );
        std::vector<std::uint8_t> bytes( raw.size() );
        for( std::size_t i = 0; i < raw.size(); ++i )
        {
            bytes[i] = static_cast<std::uint8_t>( raw[i] );
        }
        ++stats.corpusFiles;
        if( !decodeAndCheck( bytes, "corpus:" + file.filename().string(), stats, error ) )
        {
            std::cerr << "FAIL: " << error << "\n";
            return 1;
        }
    }

    for( const TestGraph& tg : buildBoundaryGraphs() )
    {
        if( !checkGraph( tg, false, stats, error ) )
        {
            std::cerr << "FAIL: " << error << "\n";
            return 1;
        }
    }

    if( stats.corpusFiles == 0 || stats.graphsChecked == 0 )
    {
        std::cerr << "FAIL: premise failed (replayed=" << stats.corpusFiles
                  << ", graphs=" << stats.graphsChecked << ")\n";
        return 1;
    }

    std::cout << std::setprecision( 6 )
              << "OK: replayed=" << stats.corpusFiles
              << " graphs=" << stats.graphsChecked
              << " max_double_err=" << stats.maxDoubleErr
              << " max_double_bound=" << stats.maxDoubleBound
              << " max_double_ratio=" << stats.maxDoubleRatio
              << " worst_double_n=" << stats.worstDoubleNodes
              << " max_float_err=" << stats.maxFloatErr
              << " max_float_bound=" << stats.maxFloatBound
              << " max_float_ratio=" << stats.maxFloatRatio
              << " worst_float_n=" << stats.worstFloatNodes
              << "\n";
    return 0;
}

#endif
