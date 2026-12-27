#pragma once

// forclassrows.h — CLASS ROWS YIELD (sprint073 round 2, 2026-12-11): a CONTAINER row in the head of a routed --for
// answer gives its slot to a definition the reader can edit, and stays in the answer just below the head.
//
// A class / struct / interface row (the container of a type's members; keyed on the symbol KIND, never the id) in the top
// `window` rows says WHERE the code is, not which body changes: on issue-shaped tasks the edit lands in one of its
// member functions, and every container row in the head is one slot fewer for a function. This pass rebuilds the order
// of the head, walking the ranked rows once:
//   - a container row in the head whose file has already appeared above it leaves the head (the file is still shown);
//   - a container row that is its FILE'S FIRST row is replaced by a definition of the same file from lower down — its
//     best-ranked member function (a function/method definition, never a bodyless declaration, inside its byte span or
//     scoped to its name) first, else (mode `tail` only) the file's best-ranked other function definition — so the file's first appearance keeps its place;
//   - a container with no such replacement keeps its slot, and so does a container whose symbol the task NAMES (mention.h
//     namedSymbols: a written Scope.name, or a bare identifier — backticked or not — that is the index's only symbol of that name).
// Where the container goes: mode `tail` and `member` put every yielded container directly below the head (rank
// window+1, window+2, … in their own order), so it is still in the answer; mode `after` puts it directly after the row
// that replaced it (it stays in the head, one place down). Mode `member` and `after` yield only to a member function.
//
// What it cannot do, by construction:
//   - reorder FILES: every file's first row keeps its position relative to every other file's first row;
//   - drop a row or add one: the head is a permutation of the rows that were already there, and every score is one the
//     list already held (the head's own scores, reassigned in the new order) — rows below the rebuilt prefix keep theirs,
//     except that one tied with the prefix's last row is lowered by the smallest float step so it stays below it;
//   - move anything the words never touched: only positive-score rows take part.
// The answer says so when it fires (classRowsNote): a reordered answer is never silent.
//
// ON by default as tail,10 (sprint073 round 3: LocBench all 560 fn@10 +12/-0 measured, file@10 and module@10 unchanged; SFML
// cppbench unchanged on every file metric). RIPWIRE_CLASSROWS="<mode>,<window>[,<minChars>]" overrides it (mode
// tail|member|after, window 1-40, minChars 0-100000: a task shorter than this is a query, not an issue, and is left alone;
// default 200). `0`: off, and the rank is byte-identical to what it was before this header existed; malformed: reported, off.

#include "forinfile.h"    // kTypeRowKinds — the container kinds the class-member ladder already keys on
#include "forrowsignal.h" // lowerRowsTiedWithPrefix — the shared tie step after a prefix rebuild
#include "infra/emit.h"   // rw::emitTo / rw::formatTo
#include "model.h"
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <span>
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
inline constexpr std::string_view kClassRowsDefault    = "tail,10";   // the default when RIPWIRE_CLASSROWS is unset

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
            if( !strkern::isAsciiDigit( c ) ) { return false; }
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
    const char*            env  = std::getenv( "RIPWIRE_CLASSROWS" );
    const std::string_view knob = env ? std::string_view( env ) : kClassRowsDefault;
    const ClassRowsParams  p    = knob == "0" ? ClassRowsParams{} : classRowsParamsParse( knob );
    if( knob != "0" && !p.on() )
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
// is `s` a member function of the container `cls` (same rules as applyClassMemberLift: a definition, never a bodyless declaration)
inline bool isMemberOf( const Symbol& s, const Symbol& cls ) noexcept
{
    const bool fn     = ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && isDefinitionNotDeclaration( s );
    const bool inside = s.sigStartByte > cls.sigStartByte && s.sigStartByte < cls.endByte;
    return fn && s.fileId == cls.fileId && ( inside || ( !s.scope.empty() && s.scope == cls.name ) );
}

// The positive rows in list order (score desc, id asc), the best kClassRowsScan of them.
inline std::vector<NodeId> rankedRows( const std::vector<float>& rank )
{
    std::vector<NodeId> order;
    for( NodeId i = 0; i < rank.size(); ++i )
    {
        if( rank[i] > 0.f ) { order.push_back( i ); }
    }
    const auto        byScore = [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; };
    const std::size_t scan    = std::min( kClassRowsScan, order.size() );
    std::partial_sort( order.begin(), order.begin() + std::ptrdiff_t( scan ), order.end(), byScore );
    order.resize( scan );
    return order;
}

// Walks `order` once and writes the new head order into `out`; see the header comment for the rules.
struct HeadBuilder
{
    const IngestResult&        ing;
    const std::vector<NodeId>& order;
    const ClassRowsParams&     p;
    std::size_t                W;
    std::span<const NodeId>    named;         // id ascending: rows the task names never yield (set by applyClassRows)
    std::vector<char>          used;          // by position in `order`
    std::vector<char>          fileShown;
    std::vector<NodeId>        out;
    std::vector<NodeId>        deferred;      // yielded containers waiting for the head to fill
    std::size_t                lastTouched = 0;   // every position > lastTouched is still in its own place
    ClassRowsInfo              info;

    HeadBuilder( const IngestResult& g, const std::vector<NodeId>& o, const ClassRowsParams& pp, std::size_t w )
        : ing( g ), order( o ), p( pp ), W( w ), used( o.size(), 0 ), fileShown( g.files.size(), 0 )
    {
    }

    void flushIfFull()
    {
        if( out.size() >= W && !deferred.empty() )
        {
            out.insert( out.end(), deferred.begin(), deferred.end() );
            deferred.clear();
        }
    }

    void place( std::size_t k )
    {
        used[k] = 1;
        out.push_back( order[k] );
        fileShown[ ing.symbols[ order[k] ].fileId ] = 1;
        lastTouched = std::max( lastTouched, k );
        flushIfFull();
    }

    // the best not-yet-placed replacement for the container at position i: a member first, else (tail) any same-file function
    std::size_t replacementFor( std::size_t i ) const
    {
        const Symbol&     cls      = ing.symbols[ order[i] ];
        const std::size_t none     = order.size();
        std::size_t       fallback = none;
        for( std::size_t k = i + 1; k < order.size(); ++k )
        {
            const Symbol& s = ing.symbols[ order[k] ];
            if( used[k] || s.fileId != cls.fileId || rw::inSet( kTypeRowKinds, s.kind ) )
            {
                continue;
            }
            if( isMemberOf( s, cls ) )
            {
                return k;
            }
            const bool fn = ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && isDefinitionNotDeclaration( s );
            if( p.mode == ClassRowsMode::Tail && fallback == none && fn )
            {
                fallback = k;
            }
        }
        return fallback;
    }

    // the container at position i: yield (true) or keep its slot (false)
    bool tryYield( std::size_t i )
    {
        if( rw::sortutil::binarySearch( named.begin(), named.end(), order[i] ) )
        {
            ++info.kept;   // the task names it: it is the answer's subject, not a pointer to one
            return false;
        }
        const bool        shown   = fileShown[ ing.symbols[ order[i] ].fileId ] != 0;
        const bool        freeTail = shown && p.mode == ClassRowsMode::Tail;   // tail: a file already shown needs no stand-in
        const std::size_t r       = freeTail ? order.size() : replacementFor( i );
        if( r == order.size() && !freeTail )
        {
            ++info.kept;
            return false;
        }
        used[i]     = 1;
        lastTouched = std::max( lastTouched, i );
        ++info.yielded;
        info.replaced += shown ? 0u : 1u;
        if( r < order.size() )
        {
            place( r );
        }
        if( p.mode == ClassRowsMode::After || out.size() >= W )
        {
            out.push_back( order[i] );   // directly after its stand-in (after), or the head filled on the stand-in itself
            flushIfFull();
        }
        else
        {
            deferred.push_back( order[i] );
        }
        return true;
    }

    void run()
    {
        for( std::size_t i = 0; i < order.size(); ++i )
        {
            if( used[i] )
            {
                continue;
            }
            if( out.size() < W && rw::inSet( kTypeRowKinds, ing.symbols[ order[i] ].kind ) && tryYield( i ) )
            {
                continue;
            }
            if( out.size() >= W && deferred.empty() && i > lastTouched )
            {
                break;   // past the head and past every row pulled up: the rest of the list is unchanged
            }
            place( i );
        }
        out.insert( out.end(), deferred.begin(), deferred.end() );
        deferred.clear();
    }
};

// out is a permutation of order[0 .. out.size()-1]: hand those rows' scores out again in the new order, strictly
// decreasing so the (score desc, id asc) sort reproduces it; a row past the prefix tied with its last row stays past it.
inline void reassignScores( std::vector<float>& rank, const std::vector<NodeId>& order, const std::vector<NodeId>& out )
{
    std::vector<float> scores( out.size() );
    for( std::size_t k = 0; k < out.size(); ++k )
    {
        scores[k] = rank[ order[k] ];
    }
    std::vector<char> placed( rank.size(), 0 );
    for( std::size_t k = 0; k < out.size(); ++k )
    {
        const bool tie = k > 0 && scores[k] >= rank[ out[k - 1] ];
        rank[ out[k] ] = tie ? std::nextafter( rank[ out[k - 1] ], 0.f ) : scores[k];
        placed[ out[k] ] = 1;
    }
    if( !out.empty() )
    {
        lowerRowsTiedWithPrefix( rank, std::move( placed ), rank[ out.back() ] );
    }
}
} // namespace classrows_detail

// Rebuild the head of `rank` (size == ing.symbols.size()). Returns what moved; all zero = the rank is untouched. `named` (id
// ascending): the symbols the task names (mention.h MentionBoostInfo::namedSymbols) — a named container keeps its slot.
inline ClassRowsInfo applyClassRows( const IngestResult& ing, std::vector<float>& rank, const ClassRowsParams& p, std::span<const NodeId> named = {} )
{
    if( !p.on() || rank.size() != ing.symbols.size() || rank.empty() )
    {
        return {};
    }
    const std::vector<NodeId> order = classrows_detail::rankedRows( rank );
    const std::size_t         W     = std::min( p.window, order.size() );
    const auto                head  = std::span<const NodeId>( order ).first( W );
    if( std::none_of( head.begin(), head.end(), [ & ]( NodeId n ) { return rw::inSet( kTypeRowKinds, ing.symbols[n].kind ); } ) )
    {
        return {};
    }
    classrows_detail::HeadBuilder b( ing, order, p, W );
    b.named = named;
    b.run();
    if( b.info.yielded > 0 )
    {
        classrows_detail::reassignScores( rank, order, b.out );
    }
    return b.info;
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
