#pragma once

// forrowsignal.h — ROW-SIGNAL SLOT SWAP (sprint073 round 2, 2026-12-11): the routed --for lens's top 10 rows give the slots a
// function-level answer cannot use to the function rows of the top files whose NAMES carry a query word.
//
// The measurement it rests on (LocBench R2-TUNE, the round-2 base binary's own row-feature dump, forrowfeatures.h): inside the
// top 10, class rows and data rows (variables, fields, doc sections, module scope) were never the edited function (0 of 530),
// and a function row in a file ranked 3rd or lower whose name holds none of the query's words was one 2% of the time — less than
// a function row ranked 11th to 50th in one of the top 3 files whose name holds a query word (4–8%). Soft re-scores built from
// the same evidence (file pooling, term coverage, lexical share, call distance to the head) did not separate the rows; this
// membership swap is the one reorder that gained without a loss in simulation.
//
// What it does: read the leading `window` rows (score desc, id asc). A row in the first kRowSignalSlots YIELDS when it is
//   - a data row (any kind that is not a function, method, macro, class, struct or interface), or
//   - a class / struct / interface row, unless `classes` is 0, or
//   - a function / method / macro row whose file ranks `weakFile` or lower and whose name holds no query word, or whose file
//     ranks kRowSignalDeepFile or lower;
// a row ranked past the slots TAKES a slot when it is a function / method / macro in a file ranked `strongFile` or better whose
// name holds at least one query word. The lowest-ranked m yielders trade places with the best-ranked m takers (m = the smaller
// count): the window's own scores are handed out again in the new order, so no score leaves the window and nothing outside it moves
// (a row past the window tied with its last row is lowered by the smallest float step, so it stays past it: lowerRowsTiedWithPrefix).
//
// What it cannot do, by construction:
//   - invent a row: both sides are rows the ranker already scored into the window;
//   - reorder the slots it keeps: the new top slots keep the ranker's order among themselves, takers last;
//   - drop a file from the window: a yielding row moves just below the slots, ahead of every row that stayed below them.
// A yielding row that was its file's best row can move that file's first appearance below the slots (keepFirst = 1 forbids
// it, and a taker carrying its file past another file's first appearance, so the file order is then exactly the ranker's). A function or class row whose symbol the task names (mention.h namedSymbols) never yields; a named data row (a variable,
// constant or field the task describes) still may, since the edit lands in a function.
// Routed conceptual route only; tasks shorter than `minChars` are untouched.
//
// RIPWIRE_ROWSIGNAL=0 turns it off (byte-identical to the ranking without this pass).
// RIPWIRE_ROWSIGNAL="<weakFile>,<strongFile>,<window>,<classes 0-1>,<keepFirst 0-1>,<minChars>" overrides the constants below.

#include "infra/emit.h"   // rw::emitTo — a rejected RIPWIRE_ROWSIGNAL is config feedback, reported in every build flavour
#include "infra/sortutil.h" // binarySearch — the named-row test
#include "lexical.h"      // LexTermEvidence: the per-symbol name-field query-term mask
#include "model.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <system_error>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{

struct RowSignalParams
{
    std::uint32_t weakFile   = 3;     // a function row in this file rank or lower, with no query word in its name, yields its slot
    std::uint32_t strongFile = 3;     // a function row in this file rank or better, with a query word in its name, may take one
    std::uint32_t window     = 50;    // rows read: the leading `window` by (score desc, id asc); 0 = off
    std::uint32_t classes    = 1;     // 1 = class / struct / interface rows in the slots yield too (round 3: on, beside the class-rows pass; fn@10 +1 over it alone)
    std::uint32_t keepFirst  = 0;     // 1 = a file's best row never yields (the file order stays exactly the ranker's)
    std::uint32_t minChars   = 120;   // shorter tasks are left alone
};

inline constexpr std::uint32_t kRowSignalSlots     = 10;    // the top slots a function-level answer is read at
inline constexpr std::uint32_t kRowSignalDeepFile  = 6;     // a function row in this file rank or lower yields whatever its name holds
inline constexpr std::uint32_t kRowSignalMaxWindow = 200;
inline constexpr std::uint32_t kRowSignalMaxChars  = 100000;

// Six decimal fields, comma-separated, each in range; nullopt for anything else (a field past kRowSignalMaxChars is out of range,
// never clamped: the caller reports the rejected value and runs the built-in constants).
inline std::optional<RowSignalParams> rowSignalParamsParse( std::string_view s )
{
    std::array<std::uint32_t, 6> v {};
    std::size_t                  got   = 0;
    bool                         atEnd = false;
    while( got < v.size() && !atEnd )
    {
        const std::size_t comma = s.find( ',' );
        const std::string_view piece = s.substr( 0, comma );
        const auto [ end, ec ] = std::from_chars( piece.data(), piece.data() + piece.size(), v[got] );
        if( piece.empty() || ec != std::errc {} || end != piece.data() + piece.size() || v[got] > kRowSignalMaxChars )
        {
            return std::nullopt;
        }
        ++got;
        atEnd = comma == std::string_view::npos;
        s.remove_prefix( atEnd ? s.size() : comma + 1 );
    }
    const bool shapeOk = got == v.size() && atEnd;
    if( !shapeOk || v[0] == 0 || v[1] == 0 || v[2] <= kRowSignalSlots || v[2] > kRowSignalMaxWindow || v[3] > 1 || v[4] > 1 )
    {
        return std::nullopt;
    }
    return RowSignalParams { v[0], v[1], v[2], v[3], v[4], v[5] };
}

// The pass's parameters; nullopt = off. A set-but-rejected override is reported and the pass runs on its constants.
inline std::optional<RowSignalParams> rowSignalParams()
{
    const char* env = std::getenv( "RIPWIRE_ROWSIGNAL" );
    if( !env )
    {
        return RowSignalParams {};
    }
    if( std::string_view( env ) == "0" )
    {
        return std::nullopt;
    }
    if( const std::optional<RowSignalParams> p = rowSignalParamsParse( env ) )
    {
        return p;
    }
    rw::emitTo( stderr, "ripwire: RIPWIRE_ROWSIGNAL is set but malformed or out of range (want \"0\" or \"<weakFile 1+>,<strongFile 1+>,<window {}-{}>,<classes 0-1>,<keepFirst 0-1>,<minChars>\") — the built-in values are used\n",
                kRowSignalSlots + 1, kRowSignalMaxWindow );
    return RowSignalParams {};
}

// After a pass hands a rebuilt prefix of the list strictly decreasing scores ending at `floor`, a row OUTSIDE that prefix that
// still scores >= floor (a tie with the prefix's last rows, or one a nextafter step passed) would sort above the rebuilt rows.
// Each such row, in list order (score desc, id asc), is lowered one nextafter step below the row before it, so the rebuilt
// prefix keeps its place and the rows past it keep their own order. `placed[i]` != 0 marks the prefix. Rows not tied with
// it keep their scores; nothing turns zero or negative unless the prefix floor itself was the smallest positive float.
inline void lowerRowsTiedWithPrefix( std::vector<float>& rank, std::vector<char> placed, float floor )
{
    for( ;; )
    {
        std::vector<NodeId> tied;
        for( NodeId i = 0; i < rank.size(); ++i )
        {
            if( placed[i] == 0 && rank[i] > 0.0f && rank[i] >= floor )
            {
                tied.push_back( i );
            }
        }
        if( tied.empty() )
        {
            return;
        }
        std::sort( tied.begin(), tied.end(), [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
        for( const NodeId i : tied )
        {
            floor   = std::nextafter( floor, 0.0f );
            rank[i] = floor;
            placed[i] = 1;
        }
    }
}

struct RowSignalInfo
{
    std::uint32_t swapped = 0;   // slots that changed hands (rows that yielded = rows that took one)
};

namespace rowsignal_detail
{
enum class RowClass : std::uint8_t
{
    Callable,   // function, method, macro: what a function-level answer is made of
    Container,  // class, struct, interface
    Data,       // every other kind: variables, fields, doc sections, module scope, type names
};
inline RowClass rowClass( SymKind k ) noexcept
{
    const bool callable  = k == SymKind::Function || k == SymKind::Method || k == SymKind::Macro;
    const bool container = k == SymKind::Class || k == SymKind::Struct || k == SymKind::Interface;
    return callable ? RowClass::Callable : container ? RowClass::Container : RowClass::Data;
}
// Whether any query word is in the symbol's name field (the lexical pass's own name mask).
inline bool nameHoldsQueryWord( const LexTermEvidence& ev, NodeId id ) noexcept
{
    const std::size_t w = ev.maskWords;
    if( w == 0 || id >= ev.symbolCount || ev.nameMask.size() < ( std::size_t( id ) + 1 ) * w )
    {
        return false;
    }
    const std::uint64_t* m = ev.nameMask.data() + std::size_t( id ) * w;
    return std::any_of( m, m + w, []( std::uint64_t word ) { return word != 0; } );
}
} // namespace rowsignal_detail

// The swap. Returns how many slots changed hands (0: the rank is untouched). `named` (id ascending): the symbols the task names
// (mention.h MentionBoostInfo::namedSymbols) — such a row never yields its slot unless it is a data row.
inline RowSignalInfo applyRowSignalSwap( const IngestResult& ing, const LexTermEvidence& ev, std::vector<float>& rank, const RowSignalParams& p,
                                         std::span<const NodeId> named = {} )
{
    using namespace rowsignal_detail;
    RowSignalInfo info;
    const std::size_t n = std::min( rank.size(), ing.symbols.size() );
    std::vector<NodeId> top;
    for( NodeId i = 0; i < n; ++i )
    {
        if( rank[i] > 0.0f )
        {
            top.push_back( i );
        }
    }
    const std::size_t w = std::min<std::size_t>( p.window, top.size() );
    if( w <= kRowSignalSlots )
    {
        return info;
    }
    const auto ahead = [&]( NodeId a, NodeId b ) { return rank[a] > rank[b] || ( rank[a] == rank[b] && a < b ); };
    std::partial_sort( top.begin(), top.begin() + std::ptrdiff_t( w ), top.end(), ahead );
    top.resize( w );

    // 1-based file rank by first appearance, and whether the row is its file's first.
    std::vector<std::uint32_t> seenFiles;   // at most `window` entries: a linear scan is the cheap lookup
    std::vector<std::uint32_t> fileRank( w, 0 );
    std::vector<char>          fileFirst( w, 0 );
    for( std::size_t k = 0; k < w; ++k )
    {
        const std::uint32_t f   = ing.symbols[top[k]].fileId;
        const auto          hit = std::ranges::find( seenFiles, f );
        fileFirst[k]            = hit == seenFiles.end() ? 1 : 0;
        if( hit == seenFiles.end() )
        {
            seenFiles.push_back( f );
        }
        fileRank[k] = std::uint32_t( std::ranges::find( seenFiles, f ) - seenFiles.begin() ) + 1;
    }
    const auto yields = [&]( std::size_t k )
    {
        const RowClass c = rowClass( ing.symbols[top[k]].kind );
        if( ( p.keepFirst != 0 && fileFirst[k] != 0 ) || ( c != RowClass::Data && rw::sortutil::binarySearch( named.begin(), named.end(), top[k] ) ) )
        {
            return false;   // the file's best row under keepFirst, or a function / class row the task names
        }
        if( c != RowClass::Callable )
        {
            return c == RowClass::Data || p.classes != 0;
        }
        return fileRank[k] >= kRowSignalDeepFile || ( fileRank[k] >= p.weakFile && !nameHoldsQueryWord( ev, top[k] ) );
    };
    // keepFirst: a taker whose file first appears past the slots moves that file's first appearance into them, so it may take one
    // only when no other file first appears between the slots and it (file rank at most one past the slots' last file)
    const std::uint32_t slotFiles = *std::max_element( fileRank.begin(), fileRank.begin() + kRowSignalSlots );
    const auto takes = [&]( std::size_t k )
    {
        const bool keepsFileOrder = p.keepFirst == 0 || fileRank[k] <= slotFiles + 1;
        return keepsFileOrder && rowClass( ing.symbols[top[k]].kind ) == RowClass::Callable && fileRank[k] <= p.strongFile && nameHoldsQueryWord( ev, top[k] );
    };
    std::vector<std::size_t> yielders, takers;
    for( std::size_t k = 0; k < kRowSignalSlots; ++k )
    {
        if( yields( k ) )
        {
            yielders.push_back( k );
        }
    }
    for( std::size_t k = kRowSignalSlots; k < w; ++k )
    {
        if( takes( k ) )
        {
            takers.push_back( k );
        }
    }
    const std::size_t m = std::min( yielders.size(), takers.size() );
    if( m == 0 )
    {
        return info;
    }
    std::vector<char> inSlots( w, 0 );
    std::fill( inSlots.begin(), inSlots.begin() + kRowSignalSlots, char( 1 ) );
    for( std::size_t j = yielders.size() - m; j < yielders.size(); ++j )
    {
        inSlots[yielders[j]] = 0;
    }
    for( std::size_t j = 0; j < m; ++j )
    {
        inSlots[takers[j]] = 1;
    }
    std::vector<NodeId> order;
    order.reserve( w );
    for( const char want : { char( 1 ), char( 0 ) } )
    {
        for( std::size_t k = 0; k < w; ++k )
        {
            if( inSlots[k] == want )
            {
                order.push_back( top[k] );
            }
        }
    }
    // The window's own scores, highest first, handed out in the new order — strictly decreasing, so the (score, id) tie-break
    // cannot undo a move. Every value stays positive and no higher than the score it replaces.
    std::vector<float> scores( w );
    for( std::size_t k = 0; k < w; ++k )
    {
        scores[k] = rank[top[k]];
    }
    float             prev = 0.0f;
    std::vector<char> placed( rank.size(), 0 );
    for( std::size_t k = 0; k < w; ++k )
    {
        const float v  = k == 0 ? scores[0] : std::min( scores[k], std::nextafter( prev, 0.0f ) );
        rank[order[k]] = v;
        placed[order[k]] = 1;
        prev           = v;
    }
    lowerRowsTiedWithPrefix( rank, std::move( placed ), prev );   // a row past the window tied with its last row stays past it
    info.swapped = std::uint32_t( m );
    return info;
}

// The header note for a swap ("" when nothing moved).
inline std::string rowSignalNote( const RowSignalInfo& info )
{
    if( info.swapped == 0 )
    {
        return {};
    }
    char nb[ 260 ];
    rw::formatTo( nb, sizeof( nb ), " [row signal: {} top-{} slot{} held by a class/data row or a weak-file function row whose name has no query word went to the best function row{} of the top files whose name{} one (RIPWIRE_ROWSIGNAL=0 turns it off)]",
                  info.swapped, kRowSignalSlots, info.swapped == 1 ? "" : "s", info.swapped == 1 ? "" : "s", info.swapped == 1 ? " has" : "s have" );
    return nb;
}

} // namespace rw
