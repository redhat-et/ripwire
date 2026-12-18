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
// RIPWIRE_LTR_MODEL=<file> (a dev surface, like RIPWIRE_STAGE2_MODEL): another table of the same features read at run time, a
// ripwire.ltr_trees/v1 file (learnedtrees.h THE FILE; bench/ltr/gen_header.py --text writes one). It reorders the same compiled head
// (kLtrRerankRows rows; RIPWIRE_LTR_ROWS=N, 1..kLtrMaxRerankRows, sets another head for a table trained on R=N — the file does not
// carry R). A file that cannot be read or fails validation, or a RIPWIRE_LTR_ROWS that is not a whole number in range, is reported on
// stderr and the pass is OFF for that call — the ranking is the one RIPWIRE_LTR=0 gives — and the note says so (DISCLOSE), so a broken
// experiment never passes for one that ran.
// DETERMINISTIC: the feature vector is ltrFeatureRows (forltrfeatures.h) — the code the training dump ran, so there is no train/serve
// skew; a tree compares the feature float to a float32 threshold bit pattern; the start value and every leaf are fixed point, summed in
// int64 in tree order. The scoring loop allocates nothing.
#include "forltrfeatures.h"
#include "forrowfeatures.h"
#include "infra/Diagnostics.h" // DISCLOSE: an unusable RIPWIRE_LTR_MODEL table turns the pass off and the note names it
#include "infra/emit.h"        // emitTo: the malformed-switch and unusable-table notices
#include "infra/envnumber.h"
#include "learnedtrees.h" // LearnedTrees, parseLearnedTrees, learnedTreesPredict: a run-time table
#include "ltrmodel_gen.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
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

inline constexpr std::string_view kLtrModelSchema = "ripwire.ltr_trees/v1";
inline constexpr std::uint32_t    kLtrMaxTrees    = 4096;      // a RIPWIRE_LTR_MODEL table's bounds (the compiled one is far inside them)
inline constexpr std::uint32_t    kLtrMaxNodes    = 1u << 20;
inline constexpr std::uint32_t    kLtrMaxTreeDepth = 16;
inline constexpr std::uint32_t    kLtrMaxLeafShift = 30;
inline constexpr std::uint32_t    kLtrMaxRerankRows = 200;   // RIPWIRE_LTR_ROWS's range: the rows the feature dump trains on
inline constexpr LearnedTreesBounds kLtrTreeBounds { .schema   = kLtrModelSchema,
                                                     .featMin  = std::uint32_t( kLtrFeatureCount ),
                                                     .featMax  = std::uint32_t( kLtrFeatureCount ),
                                                     .maxShift = kLtrMaxLeafShift,
                                                     .maxTrees = kLtrMaxTrees,
                                                     .maxNodes = kLtrMaxNodes,
                                                     .maxDepth = kLtrMaxTreeDepth };
static_assert( ltrmodel::kLtrRerankRows >= 1 && ltrmodel::kLtrRerankRows <= kLtrMaxRerankRows, "the compiled head is within RIPWIRE_LTR_ROWS's range" );
static_assert( ltrmodel::kLtrTreeCount <= kLtrMaxTrees && ltrmodel::kLtrFeature.size() <= kLtrMaxNodes && ltrmodel::kLtrLeafShift <= int( kLtrMaxLeafShift ),
               "the compiled table is within the bounds a run-time table is held to" );

// Which table orders the head.
enum class LtrScorer : std::uint8_t
{
    Compiled,       // ltrmodel_gen.h: the default
    File,           // RIPWIRE_LTR_MODEL=<file>: a table read at run time (dev)
    FileUnusable,   // RIPWIRE_LTR_MODEL=<file> or RIPWIRE_LTR_ROWS unusable: reported on stderr; the pass is off for the call and the note says so
};

// The table and its scorer. Also the DISCLOSE sink of the unusable-file case: it marks the scorer, and the answer's note names it.
struct LtrTable
{
    std::optional<LearnedTrees> trees;   // nullopt with Compiled: the compiled table
    LtrScorer                   scorer   = LtrScorer::Compiled;
    std::uint32_t               headRows = ltrmodel::kLtrRerankRows;   // RIPWIRE_LTR_ROWS

    enum class DisclosureWhy : std::uint8_t
    {
        ModelUnusable,   // the RIPWIRE_LTR_MODEL file is unreadable or fails validation
        RowsUnusable,    // RIPWIRE_LTR_ROWS is not a whole number in 1..kLtrMaxRerankRows
    };
    void disclose( DisclosureWhy ) noexcept { scorer = LtrScorer::FileUnusable; }
};

// RIPWIRE_LTR_MODEL: unset (or empty) = the compiled table; <file> = that table, or (reported on stderr and disclosed in the note) no
// rerank when the file is unreadable or malformed. Read only when the pass applies (ltrRerankApplies), so RIPWIRE_LTR=0 reads nothing.
inline LtrTable ltrTable()
{
    const LearnedTreesFromEnv e = learnedTreesFromEnv( "RIPWIRE_LTR_MODEL", kLtrTreeBounds, "learned rerank OFF" );
    LtrTable                  t { e.trees, e.set ? LtrScorer::File : LtrScorer::Compiled };
    if( e.set && !t.trees )
    {
        DISCLOSE( t, LtrTable::DisclosureWhy::ModelUnusable, "RIPWIRE_LTR_MODEL: the table file is unusable; the learned rerank is off and the note names it" );
    }
    const EnvNumber rows = readEnvNumber( "RIPWIRE_LTR_ROWS" );
    if( rows.set && rows.parsed && rows.value >= 1 && rows.value <= kLtrMaxRerankRows )
    {
        t.headRows = std::uint32_t( rows.value );
    }
    else if( rows.set )
    {
        rw::emitTo( stderr, "ripwire: RIPWIRE_LTR_ROWS is \"{}\", not a whole number of head rows in 1-{} — learned rerank OFF\n", rows.text, kLtrMaxRerankRows );
        DISCLOSE( t, LtrTable::DisclosureWhy::RowsUnusable, "RIPWIRE_LTR_ROWS: out of range or malformed; the learned rerank is off and the note names it" );
    }
    return t;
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

// Reorder the head of `rank` by the table. Returns how many head rows changed place. PRECONDITION: table.scorer is not FileUnusable.
inline std::uint32_t applyLtrRerank( const IngestResult& ing, const Graph& g, std::string_view task, const LexTermEvidence& evidence, bool routeNameExact,
                                     const LtrTable& table, std::vector<float>& rank )
{
    const LtrRows rows = ltrFeatureRows( ing, g,
                                         LtrInputs { .task = task, .finalRank = rank, .rec = rowFeatures(), .evidence = evidence, .routeNameExact = routeNameExact,
                                                     .headRows = table.headRows, .collectExtras = false } );
    const std::size_t n = rows.ids.size();
    if( n < 2 )
    {
        return 0;
    }
    std::vector<std::int64_t> pred( n );
    for( std::size_t r = 0; r < n; ++r )
    {
        const float* f = rows.feats.data() + r * kLtrFeatureCount;
        pred[r]        = table.trees ? learnedTreesPredict( *table.trees, f ) : ltrPredict( f );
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

inline std::string ltrRerankNote( std::uint32_t moved, const LtrTable& table )
{
    if( table.scorer == LtrScorer::FileUnusable )
    {
        return " [learned rerank OFF: the RIPWIRE_LTR_MODEL table or RIPWIRE_LTR_ROWS is unusable (stderr names it); ranked as with RIPWIRE_LTR=0]";
    }
    return moved == 0 ? std::string()
                      : std::format( " [learned rerank: reordered {} of the top {} rows by {} (RIPWIRE_LTR=0 turns it off)]", moved, table.headRows,
                                     table.scorer == LtrScorer::File ? "the tree table in RIPWIRE_LTR_MODEL" : "a trained tree table" );
}
} // namespace rw
