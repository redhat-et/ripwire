#pragma once
// learnedtrees.h — A LEARNED TREE TABLE, READ BACK. The generic piece behind --explain-model (the compiled table printed as nested
// if/else, with what each feature is and how much it moves) and --explain-rank (why each row a learned pass scored sits where it does).
// Nothing here knows which stage a table serves: stage 2 (forstage2learn.h), the LTR rerank (forltrrerank.h) and any later table of the
// same shape hand it a LearnedTrees and a LearnedTreesInfo naming their own features.
//
// THE SHAPE (ripwire.*_trees/v1). A node is (feature, threshold): go left when the feature value is <= the float32 whose bit pattern is
// the threshold, else right; a negative child -1-L is leaf L. A row's score starts at llround( f[initFeature] * initWeight ) and adds the
// leaf each tree reaches; leaves are int64 fixed point (value * 2^leafShift), summed in int64 in tree order.
//
// ATTRIBUTION (path-based, Saabas). Every node is given the mean of its subtree's leaves (int64, truncated toward zero). Along a row's
// path through a tree, each split credits the feature it tests with mean(child taken) - mean(node). The credits telescope, so per tree
// the leaf reached = the root's mean + the credits on its path, EXACTLY, in integers, and a row's score = start + Σ root means + Σ credits.
// The score is exact; the split of it among features is the approximation (a split's effect lands on the feature it tests, and two
// features that only matter together are not told apart).
//
// THE FILE (ripwire.<stage>_trees/v1, a table read at run time: RIPWIRE_STAGE2_MODEL, RIPWIRE_LTR_MODEL): the schema line, then
// whitespace-separated integers: F (the table reads the first F features), the leaf shift, the start's feature and fixed-point weight,
// T trees, N nodes, L leaves; then T roots, N nodes as (feature, threshold bits, left, right), L leaves. parseLearnedTrees holds it to
// the stage's LearnedTreesBounds and rejects (nullopt) anything outside them; the caller reports and discloses the rejection.
//
// PRECONDITION: a table its loader validated (parseLearnedTrees / learnedTreesWellFormed, the compiled tables' static_asserts): acyclic, every child
// and feature index in range. DETERMINISTIC: integer arithmetic throughout; floats are printed in their shortest round-trip form.
#include "docparse.h"         // readWholeFile: a run-time table file
#include "infra/emit.h"       // emitTo: the unusable-file notice
#include "infra/namesplit.h" // forEachRunOf: a table file's tokens
#include "serialize.h"        // escapeXml: every name, path and note the read-back prints

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{
// A regression-tree ensemble (the shape above).
struct LearnedTrees
{
    std::uint32_t              leafShift   = 0;
    std::uint32_t              initFeature = 0;
    std::int64_t               initWeight  = 0;
    std::vector<std::int32_t>  root;
    std::vector<std::uint32_t> feature;
    std::vector<std::uint32_t> threshold;
    std::vector<std::int32_t>  left;
    std::vector<std::int32_t>  right;
    std::vector<std::int64_t>  leaf;
};

// A compiled table (the generated header's arrays, whatever their element widths) as a LearnedTrees: every value unchanged.
template <class Roots, class Features, class Thresholds, class Children, class Leaves>
LearnedTrees learnedTreesFrom( std::uint32_t leafShift, std::uint32_t initFeature, std::int64_t initWeight, const Roots& root, const Features& feature,
                               const Thresholds& threshold, const Children& left, const Children& right, const Leaves& leaf )
{
    return LearnedTrees { .leafShift   = leafShift,
                          .initFeature = initFeature,
                          .initWeight  = initWeight,
                          .root        = std::vector<std::int32_t>( root.begin(), root.end() ),
                          .feature     = std::vector<std::uint32_t>( feature.begin(), feature.end() ),
                          .threshold   = std::vector<std::uint32_t>( threshold.begin(), threshold.end() ),
                          .left        = std::vector<std::int32_t>( left.begin(), left.end() ),
                          .right       = std::vector<std::int32_t>( right.begin(), right.end() ),
                          .leaf        = std::vector<std::int64_t>( leaf.begin(), leaf.end() ) };
}

// What a run-time table file of one stage may hold (THE FILE above).
struct LearnedTreesBounds
{
    std::string_view schema;     // the first line, e.g. "ripwire.stage2_trees/v1"
    std::uint32_t    featMin  = 0;   // F, the features the table reads, is in [featMin, featMax]
    std::uint32_t    featMax  = 0;
    std::uint32_t    maxShift = 0;   // the leaf shift
    std::uint32_t    maxTrees = 0;
    std::uint32_t    maxNodes = 0;
    std::uint32_t    maxDepth = 0;   // a tree reaches its leaves within this many steps
};

// The bound a score's two parts are each held within: the start (learnedTreesStart) and the sum of the leaves. Their sum stays inside
// ±2^53: no int64 overflow, and exact as a double where a score is held as one.
inline constexpr std::int64_t kLearnedPartMax = std::int64_t( 1 ) << 52;

// Every tree reaches its leaves within b.maxDepth steps, through children that exist, testing features below b.featMax. Each node
// belongs to one path (a forest, not a DAG): a table whose nodes are shared would make this walk, and prediction's own, expand
// every path through them (4096 roots over one 16-node chain is half a billion visits). Every leaf is small enough that the
// sum over b.maxTrees of them stays within kLearnedPartMax (CodeRabbit #1071), and the start's fixed-point weight is within it too
// (CodeRabbit #1074: a weight of 2^63-1 passed every structural check and overflowed the start).
inline bool learnedLeavesSummable( const LearnedTrees& m, const LearnedTreesBounds& b )
{
    const std::int64_t leafMax = kLearnedPartMax / std::int64_t( std::max( b.maxTrees, 1u ) );
    return m.initWeight >= -kLearnedPartMax && m.initWeight <= kLearnedPartMax
        && std::ranges::none_of( m.leaf, [&]( std::int64_t x ) { return x < -leafMax || x > leafMax; } );
}
inline bool learnedTreesWellFormed( const LearnedTrees& m, const LearnedTreesBounds& b )
{
    const std::size_t         nodes = m.feature.size();
    std::vector<std::uint8_t> visited( nodes, 0 );
    for( const std::int32_t r : m.root )
    {
        std::vector<std::pair<std::int32_t, std::uint32_t>> stack { { r, 0u } };
        while( !stack.empty() )
        {
            const auto [k, depth] = stack.back();
            stack.pop_back();
            if( k < 0 )
            {
                if( std::size_t( -1 - std::int64_t( k ) ) >= m.leaf.size() )
                {
                    return false;
                }
                continue;
            }
            if( std::size_t( k ) >= nodes || depth >= b.maxDepth || m.feature[std::size_t( k )] >= b.featMax || visited[std::size_t( k )] != 0 )
            {
                return false;
            }
            visited[std::size_t( k )] = 1;
            stack.push_back( { m.left[std::size_t( k )], depth + 1 } );
            stack.push_back( { m.right[std::size_t( k )], depth + 1 } );
        }
    }
    return true;
}

namespace learnedtreesdetail
{
// The whitespace-separated integers of `body`; nullopt when a token is not a whole int64.
inline std::optional<std::vector<std::int64_t>> treeIntegers( std::string_view body )
{
    std::vector<std::int64_t> v;
    bool                      numeric = true;
    namesplit::forEachRunOf( body, []( std::string_view t, std::size_t i ) { return t[i] != ' ' && t[i] != '\t' && t[i] != '\n' && t[i] != '\r'; },
                             [&]( std::string_view tok, std::size_t )
                             {
                                 std::int64_t x      = 0;
                                 const auto   parsed = std::from_chars( tok.data(), tok.data() + tok.size(), x );
                                 numeric             = numeric && parsed.ec == std::errc() && parsed.ptr == tok.data() + tok.size();
                                 v.push_back( x );
                             } );
    return numeric ? std::optional<std::vector<std::int64_t>>( std::move( v ) ) : std::nullopt;
}

inline bool within( std::int64_t x, std::int64_t hi ) noexcept { return x >= 0 && x <= hi; }
inline bool fitsI32( std::int64_t x ) noexcept { return x >= -std::int64_t( std::numeric_limits<std::int32_t>::max() ) && x <= std::numeric_limits<std::int32_t>::max(); }

// The count line — F, the leaf shift, the start's feature, T, N, L — is within `b`, and exactly T + 4N + L integers follow it.
inline bool treeCountsFit( const std::vector<std::int64_t>& v, const LearnedTreesBounds& b )
{
    return v.size() >= 7 && v[0] >= std::int64_t( b.featMin ) && v[0] <= std::int64_t( b.featMax ) && within( v[1], b.maxShift ) && within( v[2], v[0] - 1 )
        && within( v[4], b.maxTrees ) && within( v[5], b.maxNodes ) && within( v[6], std::int64_t( b.maxNodes ) + b.maxTrees )
        && v.size() == std::size_t( 7 + v[4] + 4 * v[5] + v[6] );
}

// The T roots and N nodes that follow the count line, into `m`; false when a field is out of range.
inline bool fillTreeNodes( const std::vector<std::int64_t>& v, LearnedTrees& m )
{
    std::size_t at = 7;
    for( std::int64_t t = 0; t < v[4]; ++t, ++at )
    {
        if( !fitsI32( v[at] ) )
        {
            return false;
        }
        m.root.push_back( std::int32_t( v[at] ) );
    }
    for( std::int64_t n = 0; n < v[5]; ++n, at += 4 )
    {
        if( !within( v[at], v[0] - 1 ) || !within( v[at + 1], std::numeric_limits<std::uint32_t>::max() ) || !fitsI32( v[at + 2] ) || !fitsI32( v[at + 3] ) )
        {
            return false;
        }
        m.feature.push_back( std::uint32_t( v[at] ) );
        m.threshold.push_back( std::uint32_t( v[at + 1] ) );
        m.left.push_back( std::int32_t( v[at + 2] ) );
        m.right.push_back( std::int32_t( v[at + 3] ) );
    }
    m.leaf.assign( v.begin() + std::ptrdiff_t( at ), v.end() );
    return true;
}
} // namespace learnedtreesdetail

// A table file (THE FILE above) held to `b`; nullopt when its schema line, a count or a field is outside them.
inline std::optional<LearnedTrees> parseLearnedTrees( std::string_view text, const LearnedTreesBounds& b )
{
    const std::size_t eol = text.find( '\n' );
    if( eol == std::string_view::npos || text.substr( 0, eol ) != b.schema )
    {
        return std::nullopt;
    }
    const std::optional<std::vector<std::int64_t>> v = learnedtreesdetail::treeIntegers( text.substr( eol + 1 ) );
    if( !v || !learnedtreesdetail::treeCountsFit( *v, b ) )
    {
        return std::nullopt;
    }
    LearnedTrees m { .leafShift = std::uint32_t( ( *v )[1] ), .initFeature = std::uint32_t( ( *v )[2] ), .initWeight = ( *v )[3], .root = {}, .feature = {},
                     .threshold = {}, .left = {}, .right = {}, .leaf = {} };
    return learnedtreesdetail::fillTreeNodes( *v, m ) && learnedLeavesSummable( m, b ) && learnedTreesWellFormed( m, b ) ? std::optional<LearnedTrees>( std::move( m ) ) : std::nullopt;
}

// A run-time table named by an environment variable (RIPWIRE_STAGE2_MODEL, RIPWIRE_LTR_MODEL): set=false when it is unset or empty. A
// set file that cannot be read or is outside `b` comes back with no trees, reported on stderr (`instead` says what runs in its place);
// the caller DISCLOSEs it into its own answer.
struct LearnedTreesFromEnv
{
    bool                        set = false;
    std::optional<LearnedTrees> trees;
};
inline LearnedTreesFromEnv learnedTreesFromEnv( const char* var, const LearnedTreesBounds& b, std::string_view instead )
{
    const char* path = std::getenv( var );
    if( path == nullptr || *path == '\0' )
    {
        return {};
    }
    const std::optional<std::string> text = docparse::detail::readWholeFile( path );
    LearnedTreesFromEnv              r { .set = true, .trees = text ? parseLearnedTrees( *text, b ) : std::nullopt };
    if( !r.trees )
    {
        const std::string features = b.featMin == b.featMax ? std::format( "{}", b.featMin ) : std::format( "{} to {}", b.featMin, b.featMax );
        rw::emitTo( stderr, "ripwire: {}: {} is unreadable or not a {} file of {} features — {}\n", var, path, b.schema, features, instead );
    }
    return r;
}

// A row's start: llround( f[initFeature] * initWeight ), held within ±kLearnedPartMax. A validated weight is within it, but the feature
// value is the row's own, so the product is clamped before it is rounded (llround of a value outside int64 is unspecified, and the
// leaves added after it would overflow); a NaN product starts at 0. No table this repo trains comes near the bound.
inline std::int64_t learnedTreesStart( const LearnedTrees& m, const float* f ) noexcept
{
    const double p = double( f[m.initFeature] ) * double( m.initWeight );
    return std::isnan( p ) ? 0 : std::llround( std::clamp( p, -double( kLearnedPartMax ), double( kLearnedPartMax ) ) );
}

// A row's score: the start, then each tree's leaf, in int64 fixed point in tree order. PRECONDITION: a validated table, and f holds at
// least the features it reads.
inline std::int64_t learnedTreesPredict( const LearnedTrees& m, const float* f ) noexcept
{
    std::int64_t sum = learnedTreesStart( m, f );
    for( const std::int32_t r : m.root )
    {
        std::int32_t k = r;
        while( k >= 0 )
        {
            const std::size_t n = std::size_t( k );
            k                   = f[m.feature[n]] <= std::bit_cast<float>( m.threshold[n] ) ? m.left[n] : m.right[n];
        }
        sum += m.leaf[std::size_t( -1 - std::int64_t( k ) )];
    }
    return sum;
}

inline constexpr std::string_view kExplainModelSchema = "ripwire.explain_model/v1";
inline constexpr std::string_view kExplainRankSchema  = "ripwire.explain_rank/v1";

// What --explain-model prints about a table besides the trees.
struct LearnedTreesInfo
{
    std::string_view                  table;          // the --explain-model= value: "stage2", "ltr", ...
    std::string_view                  schema;         // the table text's schema line, e.g. "ripwire.stage2_trees/v1"
    std::string_view                  digest;         // sha256[:16] of the table text the generated header was made from
    std::string_view                  trainingNote;   // how the table was trained; "" = the header records none
    std::span<const std::string_view> names;          // feature names, by index
    std::span<const std::string_view> meanings;       // one line per feature, by index; empty = the code states none
    std::string                       extraAttrs;     // table-specific root attributes, ` k="v"` each, already escaped
    std::string_view                  extraLegend;    // the legend clause defining extraAttrs ("" when there are none)
    std::string_view                  offSwitch;      // the setting that turns the pass off, e.g. "RIPWIRE_STAGE2=0"
    std::string_view                  swapSwitch;     // the variable that loads another table at run time ("" = none)
};

namespace learnedtrees
{
// XML attribute text, through the one escaper every answer uses (serialize.h escapeXml).
inline std::string attr( std::string_view v )
{
    std::vector<char> buf;
    return std::string( escapeXml( v, buf ) );
}

// The value a fixed-point integer stands for, signed, at 4 decimals (q / 2^shift is exact in a double for every q a table holds).
inline std::string fixedText( std::int64_t q, std::uint32_t shift )
{
    return std::format( "{:+.4f}", std::ldexp( double( q ), -int( shift ) ) );
}

// A child's value: a leaf's own, or the node's subtree mean.
inline std::int64_t childMean( const LearnedTrees& m, std::span<const std::int64_t> mean, std::int32_t c ) noexcept
{
    return c < 0 ? m.leaf[std::size_t( -1 - std::int64_t( c ) )] : mean[std::size_t( c )];
}

inline std::size_t leafIndex( std::int32_t c ) noexcept { return std::size_t( -1 - std::int64_t( c ) ); }
} // namespace learnedtrees

// --explain-rank, when the pass scored nothing: the block says so plainly, and why. `whyXml` is attribute text, already escaped.
inline std::string stage2ExplainSkippedXml( std::string_view whyXml )
{
    return std::format( "<stage2_explain schema=\"{}\" ran=\"0\" why=\"{}\"><!-- stage2_explain: schema= this block's format; ran=0 means no learned stage-2 pass scored "
                        "this answer's rows, so nothing here moved because of it; why= says what stopped it. --></stage2_explain>",
                        kExplainRankSchema, whyXml );
}
inline std::string stage2ExplainSkipped( std::string_view why )
{
    return stage2ExplainSkippedXml( learnedtrees::attr( why ) );
}

// Every node's mean of its subtree's leaves (int64, truncated toward zero), by node index — post-order on an explicit stack.
inline std::vector<std::int64_t> learnedTreesNodeMeans( const LearnedTrees& m )
{
    const std::size_t         n = m.feature.size();
    std::vector<std::int64_t> sum( n, 0 ), count( n, 0 ), mean( n, 0 );
    std::vector<char>         done( n, 0 );
    std::vector<std::int32_t> stack;
    for( const std::int32_t r : m.root )
    {
        if( r >= 0 )
        {
            stack.push_back( r );
        }
        while( !stack.empty() )
        {
            const std::size_t u = std::size_t( stack.back() );
            if( done[u] )
            {
                stack.pop_back();
                continue;
            }
            const std::int32_t kids[2]  = { m.left[u], m.right[u] };
            bool               resolved = true;
            for( const std::int32_t c : kids )
            {
                if( c >= 0 && !done[std::size_t( c )] )
                {
                    stack.push_back( c );
                    resolved = false;
                }
            }
            if( !resolved )
            {
                continue;
            }
            stack.pop_back();
            for( const std::int32_t c : kids )
            {
                sum[u] += c < 0 ? m.leaf[learnedtrees::leafIndex( c )] : sum[std::size_t( c )];
                count[u] += c < 0 ? 1 : count[std::size_t( c )];
            }
            mean[u] = sum[u] / count[u];   // count >= 2: every node has two children
            done[u] = 1;
        }
    }
    return mean;
}

// One row through the table: its exact score and the per-feature credits that, with start and base, sum to it.
struct TreeAttribution
{
    std::int64_t              start = 0;   // learnedTreesStart: llround( f[initFeature] * initWeight ), held within ±kLearnedPartMax
    std::int64_t              base  = 0;   // Σ over trees of the root's subtree mean (the same for every row)
    std::int64_t              score = 0;   // start + Σ leaves reached: the table's prediction
    std::vector<std::int64_t> credit;      // by feature: Σ over the splits on the row's paths that test it of mean(child taken) - mean(node)
};

inline TreeAttribution learnedTreesAttribute( const LearnedTrees& m, std::span<const std::int64_t> mean, const float* f, std::size_t featCount )
{
    TreeAttribution a;
    a.credit.assign( featCount, 0 );
    a.start = learnedTreesStart( m, f );
    a.score = a.start;
    for( const std::int32_t r : m.root )
    {
        std::int32_t k = r;
        a.base += learnedtrees::childMean( m, mean, k );
        while( k >= 0 )
        {
            const std::size_t  n    = std::size_t( k );
            const std::int32_t next = f[m.feature[n]] <= std::bit_cast<float>( m.threshold[n] ) ? m.left[n] : m.right[n];
            a.credit[m.feature[n]] += learnedtrees::childMean( m, mean, next ) - mean[n];
            k = next;
        }
        a.score += m.leaf[learnedtrees::leafIndex( k )];
    }
    return a;
}

// The `k` largest credits by |credit| (ties: lower feature index first; a zero credit is never listed) as `name=value:+delta` separated
// by spaces, and the sum of every other credit.
struct TopCredits
{
    std::string  text;
    std::int64_t rest = 0;
};
inline TopCredits learnedTreesTopCredits( const TreeAttribution& a, std::span<const std::string_view> names, const float* f, std::uint32_t leafShift, std::size_t k )
{
    std::vector<std::uint32_t> idx;
    for( std::uint32_t i = 0; i < a.credit.size(); ++i )
    {
        if( a.credit[i] != 0 )
        {
            idx.push_back( i );
        }
    }
    const auto mag = [ & ]( std::uint32_t i ) { return a.credit[i] < 0 ? -a.credit[i] : a.credit[i]; };
    std::ranges::sort( idx, [ & ]( std::uint32_t x, std::uint32_t y ) { return mag( x ) != mag( y ) ? mag( x ) > mag( y ) : x < y; } );
    TopCredits out;
    for( std::size_t j = 0; j < idx.size(); ++j )
    {
        if( j >= k )
        {
            out.rest += a.credit[idx[j]];
            continue;
        }
        const std::string value = std::format( "{:.4g}", f[idx[j]] );
        out.text += std::format( "{}{}={}:{}", j == 0 ? "" : " ", names[idx[j]], value == "-0" ? "0" : value,   // -0 (-ln 1) reads as 0
                                 learnedtrees::fixedText( a.credit[idx[j]], leafShift ) );
    }
    return out;
}

namespace learnedtrees
{
// One subtree as nested <if>/<else>/<leaf>, depth-first, then-branch first (bounded by the loader's depth check).
inline void appendSubtree( std::string& out, const LearnedTrees& m, std::span<const std::string_view> names, std::int32_t k )
{
    if( k < 0 )
    {
        const std::int64_t q = m.leaf[leafIndex( k )];
        std::format_to( std::back_inserter( out ), "<leaf v=\"{}\" q=\"{}\"/>", fixedText( q, m.leafShift ), q );
        return;
    }
    const std::size_t n = std::size_t( k );
    std::format_to( std::back_inserter( out ), "<if f=\"{}\" le=\"{}\">", attr( names[m.feature[n]] ), std::bit_cast<float>( m.threshold[n] ) );
    appendSubtree( out, m, names, m.left[n] );
    out += "<else>";
    appendSubtree( out, m, names, m.right[n] );
    out += "</else></if>";
}
} // namespace learnedtrees

// --explain-model: the whole table as one minified XML document (schema ripwire.explain_model/v1), self-defining legend inside.
inline std::string renderLearnedTreesXml( const LearnedTreesInfo& info, const LearnedTrees& m )
{
    using learnedtrees::attr;
    const std::vector<std::int64_t> mean = learnedTreesNodeMeans( m );
    std::vector<std::uint32_t>      splits( info.names.size(), 0 );
    std::vector<std::int64_t>       swing( info.names.size(), 0 );
    for( std::size_t n = 0; n < m.feature.size(); ++n )
    {
        const std::int64_t d = learnedtrees::childMean( m, mean, m.left[n] ) - learnedtrees::childMean( m, mean, m.right[n] );
        splits[m.feature[n]] += 1;
        swing[m.feature[n]] += d < 0 ? -d : d;
    }
    std::string out;
    std::format_to( std::back_inserter( out ),
                    "<model schema=\"{}\" table=\"{}\" trees_schema=\"{}\" sha=\"{}\" trees=\"{}\" nodes=\"{}\" leaves=\"{}\" features=\"{}\" leaf_shift=\"{}\" "
                    "init_feature=\"{}\" init_weight=\"{}\"{} off=\"{}\"",
                    kExplainModelSchema, attr( info.table ), attr( info.schema ), attr( info.digest ), m.root.size(), m.feature.size(), m.leaf.size(),
                    info.names.size(), m.leafShift, attr( info.names[m.initFeature] ), learnedtrees::fixedText( m.initWeight, m.leafShift ), info.extraAttrs,
                    attr( info.offSwitch ) );
    if( !info.swapSwitch.empty() )
    {
        std::format_to( std::back_inserter( out ), " swap=\"{}\"", attr( info.swapSwitch ) );
    }
    out += ">";
    std::format_to( std::back_inserter( out ),
                    "<!-- model: the learned tree table compiled into this binary, read back. Root: schema= this answer's format; table= which table; "
                    "trees_schema= the format of the table text it was generated from; sha= the first 16 hex digits of that text's sha256; trees= nodes= "
                    "leaves= its counts; features= the feature vector's length; leaf_shift= leaves are integers q standing for q / 2^leaf_shift; "
                    "init_feature= and init_weight= every row's score starts at that feature's value times that weight;{} off= the setting that turns "
                    "the pass off; swap= the variable that loads another table at run time (a file, or hand for the hand blend). train: how the table "
                    "was trained. feats: the features, by index. f: one feature: i= its index, n= its name, m= what it measures, splits= how many nodes test it, swing= the sum over "
                    "those nodes of the gap between the mean leaf value of the two subtrees (score units: how far the feature moves scores), unused=1 "
                    "no node tests it. trees: the trees, in summing order. t: one tree, i= its place in summing order, base= the mean of its leaves. if: one node; f= the feature it tests, "
                    "le= the threshold (float32, shortest round-trip digits); the first child is taken when the value is at most le, else the else "
                    "child. leaf: v= the value it adds to the score (4 decimals), q= the exact integer. A row's score is the start plus the leaf each "
                    "tree reaches, summed as integers. -->",
                    info.extraLegend.empty() ? std::string() : std::format( " {};", info.extraLegend ) );
    std::format_to( std::back_inserter( out ), "<train>{}</train><feats>", attr( info.trainingNote.empty() ? "not recorded" : info.trainingNote ) );
    for( std::size_t i = 0; i < info.names.size(); ++i )
    {
        std::format_to( std::back_inserter( out ), "<f i=\"{}\" n=\"{}\"", i, attr( info.names[i] ) );
        if( i < info.meanings.size() )
        {
            std::format_to( std::back_inserter( out ), " m=\"{}\"", attr( info.meanings[i] ) );
        }
        if( splits[i] == 0 )
        {
            out += " splits=\"0\" unused=\"1\"/>";
            continue;
        }
        std::format_to( std::back_inserter( out ), " splits=\"{}\" swing=\"{:.4f}\"/>", splits[i], std::ldexp( double( swing[i] ), -int( m.leafShift ) ) );
    }
    out += "</feats><trees>";
    for( std::size_t t = 0; t < m.root.size(); ++t )
    {
        std::format_to( std::back_inserter( out ), "<t i=\"{}\" base=\"{}\">", t, learnedtrees::fixedText( learnedtrees::childMean( m, mean, m.root[t] ), m.leafShift ) );
        learnedtrees::appendSubtree( out, m, info.names, m.root[t] );
        out += "</t>";
    }
    out += "</trees></model>\n";
    return out;
}
} // namespace rw
