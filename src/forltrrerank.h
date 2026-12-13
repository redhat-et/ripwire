#pragma once
// forltrrerank.h — LTR-RERANK: a learned reranker for the routed --for ranking. A LambdaMART tree ensemble trained offline on Loc-Bench
// (bench/ltr/: train, data lock, generator) and compiled into ltrmodel_gen.h reorders the ranked head of an issue-sized task. ON by
// default; RIPWIRE_LTR=0 turns it off, and the ranking is then byte-identical to the one before this pass.
//
// WHEN: the routed path, a task of kLtrMinTaskChars bytes or more (the training queries are pasted issues; 95% are 227+ characters, so a
// short agent query is outside what the model has seen and is left alone).
// WHAT MOVES: the head — the top ltrmodel::kLtrRerankRows rows of positive final score — and only among themselves. The head's own scores
// are handed back as a strictly decreasing sequence in the model's order (its values are the old ones, each nudged one float step below
// its predecessor where two were equal), so a row outside the head keeps its place and every reader of the score distribution (weak=,
// the adaptive cliff, the file page) reads the same values within a float step.
// DETERMINISTIC: the feature vector is ltrFeatureRows (forltrfeatures.h) — the code the training dump ran, so there is no train/serve
// skew; a tree compares the feature float to a float32 threshold bit pattern; the start value and every leaf are fixed point, summed in
// int64 in tree order. The scoring loop allocates nothing.
#include "forltrfeatures.h"
#include "forrowfeatures.h"
#include "infra/emit.h" // emitTo: the malformed-switch notice
#include "infra/envnumber.h"
#include "ltrmodel_gen.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{
static_assert( ltrmodel::kLtrFeatureCountTrained == kLtrFeatureCount, "the compiled model reads the feature vector forltrfeatures.h builds" );
static_assert( ltrmodel::kLtrInitFeature < kLtrFeatureCount, "the residual start reads a feature of the vector" );

inline constexpr std::size_t kLtrMinTaskChars = 200;

// RIPWIRE_LTR: unset (or any whole number but 0) = on; 0 = off. A value that is not a whole number (`off`, `false`) is reported on
// stderr and turns the reranker OFF, as every other ranking switch's malformed value does: it was set to change the default.
inline bool ltrRerankOn()
{
    const EnvNumber e = readEnvNumber( "RIPWIRE_LTR" );
    if( e.set && !e.parsed )
    {
        rw::emitTo( stderr, "ripwire: RIPWIRE_LTR is set but malformed (want 0 to turn it off, unset to keep it on) — learned rerank OFF\n" );
        return false;
    }
    return !e.isZero();
}
// Does this call rerank? (the routed path, an issue-sized task, the switch on)
inline bool ltrRerankApplies( bool routeOn, std::string_view task )
{
    return routeOn && task.size() >= kLtrMinTaskChars && ltrRerankOn();
}

// The ensemble's score of one feature row, in 2^kLtrLeafShift fixed point.
inline std::int64_t ltrPredict( const float* f ) noexcept
{
    std::int64_t sum = std::llround( double( f[ltrmodel::kLtrInitFeature] ) * double( ltrmodel::kLtrInitWeightFixed ) );
    for( std::uint32_t t = 0; t < ltrmodel::kLtrTreeCount; ++t )
    {
        std::int32_t k = ltrmodel::kLtrRoot[t];
        while( k >= 0 )
        {
            const std::size_t n = std::size_t( k );
            const float thr = std::bit_cast<float>( ltrmodel::kLtrThreshold[n] );
            k = f[ltrmodel::kLtrFeature[n]] <= thr ? ltrmodel::kLtrLeft[n] : ltrmodel::kLtrRight[n];
        }
        sum += ltrmodel::kLtrLeaf[std::size_t( -1 - k )];
    }
    return sum;
}

// The capture the feature vector reads (the lexical score, the tier, each lift stage): armed here when no ROW-FEATURE-DUMP armed it.
// Returns true when this call armed it (the caller then releases it with ltrReleaseCapture).
inline bool ltrArmCapture()
{
    if( rowFeatures().armed )
    {
        return false;
    }
    armRowFeaturesCapture();
    return true;
}
inline void ltrReleaseCapture( bool owned )
{
    if( owned )
    {
        rowFeatures() = RowFeatureRecorder {};
    }
}

// The best score of a row outside the head (-inf when every row is in it).
inline float ltrOutsideBest( const std::vector<float>& rank, const std::vector<NodeId>& head )
{
    std::vector<char> inHead( rank.size(), 0 );
    for( const NodeId id : head )
    {
        inHead[id] = 1;
    }
    float best = -std::numeric_limits<float>::infinity();
    for( std::size_t i = 0; i < rank.size(); ++i )
    {
        best = inHead[i] == 0 && rank[i] > best ? rank[i] : best;
    }
    return best;
}

// The scores the head takes in its new order, place k first: the head's own k-th score, stepped one float below the place above it on a
// tie so the new order is strict (the final sort breaks ties by id), then lifted from the bottom so that every place stays strictly above
// `outsideBest`. Without the lift a run of tied head rows stepped below a row outside the head that shares their score, and the sort let
// that row in (PR #1042 review: 70 tied rows lost 20 of the head). With no tie at the boundary the lift changes nothing.
inline std::vector<float> ltrHeadScores( const std::vector<float>& scores, float outsideBest )
{
    const std::size_t n = scores.size();
    std::vector<float> v( n );
    float prev = std::numeric_limits<float>::infinity();
    for( std::size_t k = 0; k < n; ++k )
    {
        v[k] = scores[k] < prev ? scores[k] : std::nextafter( prev, -std::numeric_limits<float>::infinity() );
        prev = v[k];
    }
    float floor = outsideBest;
    for( auto it = v.rbegin(); it != v.rend(); ++it )   // bottom place first
    {
        *it = *it > floor ? *it : std::nextafter( floor, std::numeric_limits<float>::infinity() );
        floor = *it;
    }
    return v;
}

// Reorder the head of `rank` by the model. Returns how many head rows changed place.
inline std::uint32_t applyLtrRerank( const IngestResult& ing, const Graph& g, std::string_view task, const LexTermEvidence& evidence, bool routeNameExact,
                                     std::vector<float>& rank )
{
    const LtrRows rows = ltrFeatureRows( ing, g,
                                         LtrInputs { .task = task, .finalRank = rank, .rec = rowFeatures(), .evidence = evidence, .routeNameExact = routeNameExact,
                                                     .headRows = ltrmodel::kLtrRerankRows, .collectExtras = false } );
    const std::size_t n = rows.ids.size();
    if( n < 2 )
    {
        return 0;
    }
    std::vector<std::int64_t> pred( n );
    for( std::size_t r = 0; r < n; ++r )
    {
        pred[r] = ltrPredict( rows.feats.data() + r * kLtrFeatureCount );
    }
    // the head arrives in (score desc, id asc) order; the new order is (prediction desc, old place asc)
    std::vector<std::uint32_t> perm( n );
    for( std::uint32_t r = 0; r < n; ++r )
    {
        perm[r] = r;
    }
    std::ranges::sort( perm, [&]( std::uint32_t a, std::uint32_t b ) { return pred[a] != pred[b] ? pred[a] > pred[b] : a < b; } );
    std::vector<float> scores( n );
    for( std::size_t r = 0; r < n; ++r )
    {
        scores[r] = rank[rows.ids[r]];
    }
    const std::vector<float> v = ltrHeadScores( scores, ltrOutsideBest( rank, rows.ids ) );
    std::uint32_t moved = 0;
    for( std::size_t k = 0; k < n; ++k )
    {
        rank[rows.ids[perm[k]]] = v[k];
        moved += perm[k] != k ? 1u : 0u;
    }
    return moved;
}

inline std::string ltrRerankNote( std::uint32_t moved )
{
    return moved == 0 ? std::string()
                      : std::format( " [learned rerank: reordered {} of the top {} rows by a trained tree table (RIPWIRE_LTR=0 turns it off)]", moved,
                                     ltrmodel::kLtrRerankRows );
}
} // namespace rw
