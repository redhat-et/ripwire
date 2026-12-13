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

inline bool ltrRerankOn() noexcept
{
    return !readEnvNumber( "RIPWIRE_LTR" ).isZero();
}
// Does this call rerank? (the routed path, an issue-sized task, the switch on)
inline bool ltrRerankApplies( bool routeOn, std::string_view task ) noexcept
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
    std::uint32_t moved = 0;
    float prev = std::numeric_limits<float>::infinity();
    for( std::size_t k = 0; k < n; ++k )
    {
        const float v = scores[k] < prev ? scores[k] : std::nextafter( prev, -std::numeric_limits<float>::infinity() );
        rank[rows.ids[perm[k]]] = v;
        prev = v;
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
