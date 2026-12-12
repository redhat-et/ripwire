#pragma once

// formultigold.h — MULTI-GOLD CONCENTRATION on the routed --for lens (sprint073 round 2, 2026-12-11).
//
// The question it answers: when is a task a "many edits in ONE file" task, so the top-ranked file should take more of
// the leading rows, rather than a "one function" task whose leading rows are better spent on other files?
//
// The discriminator is the lexical evidence itself: the top-ranked file holds at least `minClose` definitions whose
// own LEXICAL score (the routed ranker's score, before any lift pass) is within `closePct` percent of the best lexical
// score among the first `window` rows. A task whose words hit several definitions of one file about as hard as they
// hit anything is about that file's several definitions; a task with one sharp hit in it is not.
//
// What it does when that holds: the top file's next best function rows (in the list's own order, type rows skipped,
// at most `rows` of the file in all, counting its best row; only rows already within the first `window`) are placed
// directly below the file's best row, ahead of every other file's rows.
//
// What it cannot do, by construction:
//   - reorder FILES: the top file is already the first file, every other file keeps its relative place;
//   - change row 1, or invent evidence: only rows already ranked within the window move, and only upward;
//   - reorder the top file's own rows: they keep the list's order.
//
// SIMULATED on the stored R2-TUNE base rows (243 issues, fn@10, reorder of the top 50): window 50, close 75%, min 3,
// rows 8 → +7/-0. EXPERIMENT, OFF unless RIPWIRE_MULTIGOLD="<rows>,<window>,<closePct>,<minClose>" parses in range
// (the rank is then byte-identical to what it was before this header existed). RIPWIRE_MULTIGOLD=0 is off too.

#include "infra/emit.h"
#include "model.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

struct MultiGoldParams
{
    std::uint32_t rows     = 0;    // top-file rows that lead the list, its best row included; 0 = off
    std::uint32_t window   = 0;   // leading rows read for the gate and eligible to move
    std::uint32_t closePct = 0;   // a definition is "close" when its lexical score >= closePct% of the window's best
    std::uint32_t minClose = 0;   // the gate: the top file holds at least this many close definitions
};

inline constexpr std::uint32_t kMultiGoldMaxRows   = 10;
inline constexpr std::uint32_t kMultiGoldMaxWindow = 200;

// "<rows>,<window>,<closePct>,<minClose>" — all zero (off) for anything malformed or out of range.
inline MultiGoldParams multiGoldParamsParse( std::string_view s )
{
    std::array<std::uint32_t, 4> v {};
    std::size_t                  field = 0;
    bool                         digit = false;
    for( const char c : s )
    {
        if( c == ',' )
        {
            if( !digit || ++field >= v.size() )
            {
                return {};
            }
            digit = false;
            continue;
        }
        if( c < '0' || c > '9' )
        {
            return {};
        }
        v[field] = v[field] * 10 + std::uint32_t( c - '0' );
        digit    = true;
        if( v[field] > 1000 )
        {
            return {};
        }
    }
    if( field != 3 || !digit || v[0] < 2 || v[0] > kMultiGoldMaxRows || v[1] < v[0] || v[1] > kMultiGoldMaxWindow || v[2] < 1 || v[2] > 100 || v[3] < 1
        || v[3] > v[1] )
    {
        return {};
    }
    return { v[0], v[1], v[2], v[3] };
}

inline MultiGoldParams multiGoldParams()
{
    const char* env = std::getenv( "RIPWIRE_MULTIGOLD" );
    if( !env || std::string_view( env ) == "0" )
    {
        return {};
    }
    const MultiGoldParams p = multiGoldParamsParse( std::string_view( env ) );
    if( p.rows == 0 )
    {
        rw::emitTo( stderr, "ripwire: RIPWIRE_MULTIGOLD is set but malformed or out of range (want \"<rows 2-10>,<window rows-200>,<close% 1-100>,<min close 1-window>\", or 0) — multi-gold concentration OFF\n" );
    }
    return p;
}

struct MultiGoldInfo
{
    std::uint32_t close = 0;   // close definitions the top file held (0 when the gate was not met)
    std::uint32_t moved = 0;   // rows placed below the top file's best row
};

// `lex` is the score vector as the routed ranker left it, before any lift pass; `rank` is the final one. Both size N.
inline MultiGoldInfo applyMultiGold( const IngestResult& ing, const std::vector<float>& lex, std::vector<float>& rank, const MultiGoldParams& p )
{
    const std::size_t N = ing.symbols.size();
    if( p.rows == 0 || rank.size() != N || lex.size() != N || N == 0 )
    {
        return {};
    }
    std::vector<NodeId> order;
    for( NodeId i = 0; i < N; ++i )
    {
        if( rank[i] > 0.f )
        {
            order.push_back( i );
        }
    }
    if( order.size() < 2 )
    {
        return {};
    }
    const auto        byScore = [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; };
    const std::size_t w       = std::min<std::size_t>( p.window, order.size() );
    std::partial_sort( order.begin(), order.begin() + std::ptrdiff_t( w ), order.end(), byScore );
    order.resize( w );

    const NodeId        head  = order.front();
    const std::uint32_t topF  = ing.symbols[head].fileId;
    float               bestL = 0.f;
    for( const NodeId i : order )
    {
        bestL = std::max( bestL, lex[i] );
    }
    if( !( bestL > 0.f ) )
    {
        return {};
    }
    const float   floorL = bestL * float( p.closePct ) / 100.f;
    std::uint32_t close  = 0;
    for( const NodeId i : order )
    {
        if( ing.symbols[i].fileId == topF && lex[i] >= floorL )
        {
            ++close;
        }
    }
    if( close < p.minClose )
    {
        return {};
    }

    // the top file's function rows in list order, at most `rows` counting the head when the head is one of them
    const auto isFnRow = [ & ]( NodeId i )
    {
        const SymKind k = ing.symbols[i].kind;
        return k != SymKind::Class && k != SymKind::Struct && k != SymKind::Interface;
    };
    std::vector<NodeId> lead;
    std::vector<char>   led( N, 0 );
    const std::size_t   headSlots = isFnRow( head ) ? 1 : 0;
    for( const NodeId i : order )
    {
        if( i != head && ing.symbols[i].fileId == topF && isFnRow( i ) && lead.size() + headSlots < p.rows )
        {
            lead.push_back( i );
            led[i] = 1;
        }
    }
    // the best score of any row that is neither the head nor led — inside the window or past it
    float below = 0.f;
    for( NodeId i = 0; i < N; ++i )
    {
        if( i != head && !led[i] )
        {
            below = std::max( below, rank[i] );
        }
    }
    const float top = rank[head];
    if( lead.empty() || !( top > below ) )
    {
        return {};   // nothing to lead, or the head ties the next row: no slot exists strictly between them
    }
    MultiGoldInfo info;
    info.close        = close;
    const float span  = top - below;
    const float steps = float( lead.size() + 1 );
    for( std::size_t j = 0; j < lead.size(); ++j )
    {
        const float slot = top - span * float( j + 1 ) / steps;
        if( slot > rank[ lead[j] ] )
        {
            rank[ lead[j] ] = slot;
            ++info.moved;
        }
    }
    return info;
}

inline std::string multiGoldNote( const MultiGoldInfo& info, const MultiGoldParams& p )
{
    if( info.moved == 0 )
    {
        return {};
    }
    char nb[ 260 ];
    rw::formatTo( nb, sizeof( nb ), " [multi-gold: the top file holds {} definitions within {}% of the best lexical score; {} more of its rows placed directly below its best row (RIPWIRE_MULTIGOLD={},{},{},{})]",
                  info.close, p.closePct, info.moved, p.rows, p.window, p.closePct, p.minClose );
    return nb;
}

} // namespace rw
