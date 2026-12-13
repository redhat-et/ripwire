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
// rows 8 → +7/-0. ON by default as kMultiGoldDefault (below); RIPWIRE_MULTIGOLD="<rows>,<window>,<closePct>,<minClose>"
// overrides it, and RIPWIRE_MULTIGOLD=0 turns it off (the rank is then byte-identical to what it was before this header existed).

#include "infra/emit.h"
#include "mention.h"      // parseCappedCsvPair — the shared "<a>,<b>" env grammar
#include "model.h"
#include <algorithm>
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

// "<rows>,<window>,<closePct>,<minClose>" — all zero (off) for anything malformed or out of range. Two "<a>,<b>" halves
// through the shared parser (mention.h parseCappedCsvPair), split at the second comma.
inline MultiGoldParams multiGoldParamsParse( std::string_view s )
{
    const std::size_t first  = s.find( ',' );
    const std::size_t second = first == std::string_view::npos ? std::string_view::npos : s.find( ',', first + 1 );
    if( second == std::string_view::npos )
    {
        return {};
    }
    const auto [ rows, window ]      = parseCappedCsvPair( s.substr( 0, second ), kMultiGoldMaxRows, kMultiGoldMaxWindow );
    const auto [ closePct, minClose ] = parseCappedCsvPair( s.substr( second + 1 ), 100, kMultiGoldMaxWindow );
    if( rows < 2 || window < rows || closePct < 1 || minClose < 1 || minClose > window )
    {
        return {};
    }
    return { std::uint32_t( rows ), std::uint32_t( window ), std::uint32_t( closePct ), std::uint32_t( minClose ) };
}

// The built-in default, measured on R2-TUNE (243 LocBench issues, round-2 sprint 2026-12-11): fn@10 +8/-0, every file metric
// unchanged. Turned on at round-2 integration; the 300-byte task floor below keeps short agent queries byte-identical.
inline constexpr std::string_view kMultiGoldDefault = "8,50,75,3";

// Unset: the built-in default above. "0": off. Anything else that does not parse is reported (config feedback, every build
// flavour) and is off.
inline MultiGoldParams multiGoldParams()
{
    const char* const      env   = std::getenv( "RIPWIRE_MULTIGOLD" );
    const std::string_view value = env ? std::string_view( env ) : kMultiGoldDefault;
    const MultiGoldParams  p     = value == "0" ? MultiGoldParams{} : multiGoldParamsParse( value );
    if( p.rows == 0 && value != "0" )
    {
        rw::emitTo( stderr, "ripwire: RIPWIRE_MULTIGOLD is set but malformed or out of range (want \"<rows 2-10>,<window rows-200>,<close% 1-100>,<min close 1-window>\", or 0) — multi-gold concentration OFF\n" );
    }
    return p;
}

// A task shorter than this many bytes is left alone even when the pass is on: a few words cannot hit several definitions of one
// file as evidence of several edits, and a short agent query keeps the answer it always had. RIPWIRE_MULTIGOLD_MINTASK=<bytes>
// overrides it (0 = no minimum). Every one of the pass's R2-TUNE flips had a task of 762 bytes or more.
inline constexpr std::size_t kMultiGoldMinTaskBytes = 300;

inline bool multiGoldTaskLongEnough( std::string_view task )
{
    const char* const env = std::getenv( "RIPWIRE_MULTIGOLD_MINTASK" );
    std::size_t       min = kMultiGoldMinTaskBytes;
    if( env )
    {
        const auto [ parsed, ignored ] = parseCappedCsvPair( std::string( env ) + ",0", 100000, 0 );
        min                            = ( parsed > 0 || std::string_view( env ) == "0" ) ? parsed : kMultiGoldMinTaskBytes;
    }
    return task.size() >= min;
}

struct MultiGoldInfo
{
    std::uint32_t close = 0;   // close definitions the top file held (0 when the gate was not met)
    std::uint32_t moved = 0;   // rows placed below the top file's best row
};

namespace multigold_detail
{
// The first `window` positive rows, in the list's own order (score desc, id asc).
inline std::vector<NodeId> leadingWindow( const std::vector<float>& rank, std::size_t window )
{
    std::vector<NodeId> order;
    for( NodeId i = 0; i < rank.size(); ++i )
    {
        if( rank[i] > 0.f )
        {
            order.push_back( i );
        }
    }
    const std::size_t w = std::min( window, order.size() );
    std::partial_sort( order.begin(), order.begin() + std::ptrdiff_t( w ), order.end(),
                       [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
    order.resize( w );
    return order;
}

// How many of the window's rows in file `f` score lexically within closePct% of the window's best lexical score.
inline std::uint32_t closeCount( const IngestResult& ing, const std::vector<float>& lex, const std::vector<NodeId>& order, std::uint32_t f, std::uint32_t closePct )
{
    float bestL = 0.f;
    for( const NodeId i : order )
    {
        bestL = std::max( bestL, lex[i] );
    }
    const float   floorL = bestL * float( closePct ) / 100.f;
    std::uint32_t close  = 0;
    for( const NodeId i : order )
    {
        close += ( bestL > 0.f && ing.symbols[i].fileId == f && lex[i] >= floorL ) ? 1u : 0u;
    }
    return close;
}

inline bool isFunctionRow( const IngestResult& ing, NodeId i ) noexcept
{
    const SymKind k = ing.symbols[i].kind;
    return k != SymKind::Class && k != SymKind::Struct && k != SymKind::Interface;
}

// Raise each led row to a slot strictly between the head and the best row that is neither (inside the window or past it), in
// order. Returns how many rose; 0 when the head ties that row (no slot exists strictly between them).
inline std::uint32_t placeBelowHead( std::vector<float>& rank, NodeId head, const std::vector<NodeId>& lead )
{
    std::vector<char> led( rank.size(), 0 );
    for( const NodeId i : lead )
    {
        led[i] = 1;
    }
    float below = 0.f;
    for( NodeId i = 0; i < rank.size(); ++i )
    {
        below = ( i != head && !led[i] ) ? std::max( below, rank[i] ) : below;
    }
    const float top = rank[head];
    if( lead.empty() || !( top > below ) )
    {
        return 0;
    }
    const float   span  = top - below;
    const float   steps = float( lead.size() + 1 );
    std::uint32_t moved = 0;
    for( std::size_t j = 0; j < lead.size(); ++j )
    {
        const float slot = top - span * float( j + 1 ) / steps;
        if( slot > rank[ lead[j] ] )
        {
            rank[ lead[j] ] = slot;
            ++moved;
        }
    }
    return moved;
}
} // namespace multigold_detail

// `lex` is the score vector as the routed ranker left it, before any lift pass; `rank` is the final one. Both size N.
inline MultiGoldInfo applyMultiGold( const IngestResult& ing, const std::vector<float>& lex, std::vector<float>& rank, const MultiGoldParams& p )
{
    const std::size_t N = ing.symbols.size();
    if( p.rows == 0 || rank.size() != N || lex.size() != N || N == 0 )
    {
        return {};
    }
    const std::vector<NodeId> order = multigold_detail::leadingWindow( rank, p.window );
    if( order.size() < 2 )
    {
        return {};
    }
    const NodeId        head  = order.front();
    const std::uint32_t topF  = ing.symbols[head].fileId;
    const std::uint32_t close = multigold_detail::closeCount( ing, lex, order, topF, p.closePct );
    if( close < p.minClose )
    {
        return {};
    }
    // the top file's function rows in list order, at most `rows` counting the head when the head is one of them
    const std::size_t   headSlots = multigold_detail::isFunctionRow( ing, head ) ? 1 : 0;
    std::vector<NodeId> lead;
    for( const NodeId i : order )
    {
        if( i != head && ing.symbols[i].fileId == topF && multigold_detail::isFunctionRow( ing, i ) && lead.size() + headSlots < p.rows )
        {
            lead.push_back( i );
        }
    }
    MultiGoldInfo info;
    info.moved = multigold_detail::placeBelowHead( rank, head, lead );
    info.close = info.moved > 0 ? close : 0;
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
