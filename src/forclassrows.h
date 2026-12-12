#pragma once

// forclassrows.h — CLASS ROWS YIELD (sprint073 round 2, 2026-12-11): a CONTAINER row in the head of a routed --for
// answer gives its slot to a definition the reader can edit, and stays in the answer just below the head.
//
// A class / struct / interface row (the container of a type's members, impl blocks included) that ranks in the top
// `window` rows says WHERE the code is, not which body changes: on issue-shaped tasks the edit lands in one of its
// member functions, and every container row in the head is one slot fewer for a function. This pass rebuilds the order
// of the head, walking the ranked rows once:
//   - a container row in the head whose file has already appeared above it leaves the head (the file is still shown);
//   - a container row that is its FILE'S FIRST row is replaced by a definition of the same file from lower down — its
//     best-ranked member function (a function/method inside its byte span, or scoped to its name) first, else (mode
//     `tail` only) the file's best-ranked other function — so the file's first appearance keeps its place;
//   - a container with no such replacement keeps its slot.
// Where the container goes: mode `tail` and `member` put every yielded container directly below the head (rank
// window+1, window+2, … in their own order), so it is still in the answer; mode `after` puts it directly after the row
// that replaced it (it stays in the head, one place down). Mode `member` and `after` yield only to a member function.
//
// What it cannot do, by construction:
//   - reorder FILES: every file's first row keeps its position relative to every other file's first row;
//   - drop a row or add one: the head is a permutation of the rows that were already there, and every score is one the
//     list already held (the head's own scores, reassigned in the new order) — rows below the rebuilt prefix keep theirs;
//   - move anything the words never touched: only positive-score rows take part.
// The answer says so when it fires (classRowsNote): a reordered answer is never silent.
//
// EXPERIMENT, OFF unless RIPWIRE_CLASSROWS="<mode>,<window>[,<minChars>]" parses (mode tail|member|after, window 1-40,
// minChars 0-100000: a task shorter than this is a query, not an issue, and is left alone; default 200). Unset, `0` or
// malformed: off, and the rank is byte-identical to what it was before this header existed.

#include "forinfile.h"    // isTypeRowKind — the container kinds the class-member ladder already keys on
#include "infra/emit.h"   // rw::emitTo / rw::formatTo
#include "model.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

enum class ClassRowsMode : std::uint8_t { Off, Tail, Member, After };

struct ClassRowsParams
{
    ClassRowsMode mode     = ClassRowsMode::Off;
    std::size_t   window   = 0;     // the head: rows 1..window
    std::size_t   minChars = 0;     // tasks shorter than this are left alone
    bool          on() const noexcept { return mode != ClassRowsMode::Off && window > 0; }
};

inline constexpr std::size_t kClassRowsMaxWindow       = 40;
inline constexpr std::size_t kClassRowsMaxMinChars     = 100000;
inline constexpr std::size_t kClassRowsDefaultMinChars = 200;
inline constexpr std::size_t kClassRowsScan            = 2000;   // replacements come from the best 2000 positive rows

// "<mode>,<window>[,<minChars>]" — Off for anything malformed or out of range (never a clamp-and-guess).
inline ClassRowsParams classRowsParamsParse( std::string_view s )
{
    const std::size_t c1 = s.find( ',' );
    if( c1 == std::string_view::npos )
    {
        return {};
    }
    const std::string_view m = s.substr( 0, c1 );
    ClassRowsParams        p;
    if( m == "tail" ) { p.mode = ClassRowsMode::Tail; }
    else if( m == "member" ) { p.mode = ClassRowsMode::Member; }
    else if( m == "after" ) { p.mode = ClassRowsMode::After; }
    else { return {}; }
    std::string_view rest = s.substr( c1 + 1 );
    const std::size_t c2 = rest.find( ',' );
    const auto number = []( std::string_view d, std::size_t cap, std::size_t& v ) -> bool
    {
        if( d.empty() ) { return false; }
        v = 0;
        for( const char c : d )
        {
            if( c < '0' || c > '9' ) { return false; }
            v = v * 10 + std::size_t( c - '0' );
            if( v > cap ) { return false; }
        }
        return true;
    };
    p.minChars = kClassRowsDefaultMinChars;
    if( !number( rest.substr( 0, c2 ), kClassRowsMaxWindow, p.window ) || p.window == 0 )
    {
        return {};
    }
    if( c2 != std::string_view::npos && !number( rest.substr( c2 + 1 ), kClassRowsMaxMinChars, p.minChars ) )
    {
        return {};
    }
    return p;
}

inline ClassRowsParams classRowsParams()
{
    const char* env = std::getenv( "RIPWIRE_CLASSROWS" );
    if( !env || std::string_view( env ) == "0" )
    {
        return {};
    }
    const ClassRowsParams p = classRowsParamsParse( std::string_view( env ) );
    if( !p.on() )
    {
        rw::emitTo( stderr, "ripwire: RIPWIRE_CLASSROWS is set but malformed or out of range (want \"<tail|member|after>,<window 1-40>[,<minChars 0-100000>]\", or 0) — class-rows pass OFF\n" );
    }
    return p;
}

struct ClassRowsInfo
{
    std::uint32_t yielded  = 0;   // container rows that gave up their head slot
    std::uint32_t replaced = 0;   // of those, the file's first row, replaced by a same-file definition
    std::uint32_t kept     = 0;   // containers in the head that stayed (file's first row, nothing to yield to)
};

namespace classrows_detail
{
// is `m` a member function of the container `cls` (same rules as applyClassMemberLift)
inline bool isMemberOf( const Symbol& s, const Symbol& cls ) noexcept
{
    const bool fn     = s.kind == SymKind::Function || s.kind == SymKind::Method;
    const bool inside = s.sigStartByte > cls.sigStartByte && s.sigStartByte < cls.endByte;
    return fn && s.fileId == cls.fileId && ( inside || ( !s.scope.empty() && s.scope == cls.name ) );
}
} // namespace classrows_detail

// Rebuild the head of `rank` (size == ing.symbols.size()). Returns what moved; all zero = the rank is untouched.
inline ClassRowsInfo applyClassRows( const IngestResult& ing, std::vector<float>& rank, const ClassRowsParams& p )
{
    ClassRowsInfo     info;
    const std::size_t N = ing.symbols.size();
    if( !p.on() || rank.size() != N || N == 0 )
    {
        return info;
    }
    std::vector<NodeId> order;
    for( NodeId i = 0; i < N; ++i )
    {
        if( rank[i] > 0.f ) { order.push_back( i ); }
    }
    const auto        byScore = [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; };
    const std::size_t scan    = std::min( kClassRowsScan, order.size() );
    std::partial_sort( order.begin(), order.begin() + std::ptrdiff_t( scan ), order.end(), byScore );
    order.resize( scan );
    const std::size_t W = std::min( p.window, order.size() );
    if( W == 0 )
    {
        return info;
    }
    bool anyContainer = false;
    for( std::size_t k = 0; k < W; ++k )
    {
        anyContainer = anyContainer || isTypeRowKind( ing.symbols[ order[k] ].kind );
    }
    if( !anyContainer )
    {
        return info;
    }

    std::vector<char>   used( scan, 0 );                      // by position in `order`
    std::vector<char>   fileShown( ing.files.size(), 0 );
    std::vector<NodeId> out;
    std::vector<NodeId> deferred;
    std::size_t         lastTouched = 0;                      // the rebuilt prefix is order[0 .. lastTouched]
    const bool          memberOnly  = p.mode != ClassRowsMode::Tail;
    // the best not-yet-placed replacement for the container at position i: a member first, else (tail) any same-file function
    const auto replacementFor = [ & ]( std::size_t i ) -> std::size_t
    {
        const Symbol& cls      = ing.symbols[ order[i] ];
        std::size_t   fallback = scan;
        for( std::size_t k = i + 1; k < scan; ++k )
        {
            const Symbol& s = ing.symbols[ order[k] ];
            if( used[k] || s.fileId != cls.fileId || isTypeRowKind( s.kind ) )
            {
                continue;
            }
            if( classrows_detail::isMemberOf( s, cls ) )
            {
                return k;
            }
            if( !memberOnly && fallback == scan && ( s.kind == SymKind::Function || s.kind == SymKind::Method ) )
            {
                fallback = k;
            }
        }
        return fallback;
    };
    const auto place = [ & ]( std::size_t k )
    {
        used[k] = 1;
        out.push_back( order[k] );
        fileShown[ ing.symbols[ order[k] ].fileId ] = 1;
        lastTouched = std::max( lastTouched, k );
        if( out.size() == W && !deferred.empty() )
        {
            out.insert( out.end(), deferred.begin(), deferred.end() );
            deferred.clear();
        }
    };
    for( std::size_t i = 0; i < scan; ++i )
    {
        if( used[i] )
        {
            continue;
        }
        const Symbol& s = ing.symbols[ order[i] ];
        if( out.size() < W && isTypeRowKind( s.kind ) )
        {
            const bool        shown = fileShown[ s.fileId ] != 0;
            const std::size_t r     = ( shown && p.mode == ClassRowsMode::Tail ) ? scan : replacementFor( i );
            if( r < scan || ( shown && p.mode == ClassRowsMode::Tail ) )
            {
                used[i] = 1;
                lastTouched = std::max( lastTouched, i );
                ++info.yielded;
                info.replaced += shown ? 0u : 1u;
                if( r < scan )
                {
                    place( r );
                }
                if( p.mode == ClassRowsMode::After )
                {
                    out.push_back( order[i] );   // directly after its member: still in the head, one place down
                    if( out.size() >= W && !deferred.empty() )
                    {
                        out.insert( out.end(), deferred.begin(), deferred.end() );
                        deferred.clear();
                    }
                }
                else if( out.size() >= W )
                {
                    out.push_back( order[i] );   // the head filled on the replacement itself: the container is next
                }
                else
                {
                    deferred.push_back( order[i] );
                }
                continue;
            }
            ++info.kept;
        }
        if( out.size() >= W && deferred.empty() && i > lastTouched )
        {
            break;   // past the head and past every row pulled up: the rest of the list is unchanged
        }
        place( i );
    }
    out.insert( out.end(), deferred.begin(), deferred.end() );
    if( info.yielded == 0 )
    {
        return info;
    }
    // the rebuilt prefix holds exactly the rows of order[0 .. P-1]; hand their scores out again in the new order,
    // strictly decreasing so the (score desc, id asc) sort reproduces it
    const std::size_t  P = out.size();
    std::vector<float> scores( P );
    for( std::size_t k = 0; k < P; ++k )
    {
        scores[k] = rank[ order[k] ];
    }
    for( std::size_t k = 0; k < P; ++k )
    {
        float v = scores[k];
        if( k > 0 && v >= rank[ out[k - 1] ] )
        {
            v = std::nextafter( rank[ out[k - 1] ], 0.f );
        }
        rank[ out[k] ] = v;
    }
    return info;
}

inline std::string classRowsNote( const ClassRowsInfo& info, const ClassRowsParams& p )
{
    if( info.yielded == 0 )
    {
        return {};
    }
    char nb[ 260 ];
    if( p.mode == ClassRowsMode::After )
    {
        rw::formatTo( nb, sizeof( nb ), " [class rows: {} container row{} (class/struct/interface) placed directly after {} best-ranked member function]",
                      info.yielded, info.yielded == 1 ? "" : "s", info.yielded == 1 ? "its" : "their" );
    }
    else
    {
        rw::formatTo( nb, sizeof( nb ), " [class rows: {} container row{} (class/struct/interface) moved from the top {} to just below it, {} replaced by a definition of the same file; file order unchanged]",
                      info.yielded, info.yielded == 1 ? "" : "s", p.window, info.replaced );
    }
    return nb;
}

} // namespace rw
