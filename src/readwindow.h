// readwindow.h — READ-WINDOW-NUDGE (0.7.2, lane read-window-nudge, 2026-12-05): is a read window much wider than the code it
// sits in? The decision behind hooks/ripwire-read-window.sh, served as the range form of the at flag (--at=FILE:A-B).
//
// WHY. READ-CENSUS (12-04) found agents read code mostly through Bash `sed -n A,Bp`, and about a third of C++ windows ask for
// more than 3x the function they land in: the largest Read-side lever (about 1.4 % of session P-llmd). Ranges printed on
// answers did not fix it (agents stayed inside a given range 5.9 % of the time), so the owner asked for the nudge AT the read
// (12-05). This file decides whether a window is wide and what to name instead; the hook only parses the tool call.
//
// THE RULE (stage 0, tmp/orch-1205/read-window-nudge/RESULT.md: fires on 10.9 % of replayed code reads). Window [first, last],
// W lines, anchor m = its middle line. Functions are the indexed Function/Method definitions of the file, a definition's lines
// being its own start line through the line of its last byte (the at flag's l= and el=).
//   1. m inside a function: the innermost one, L lines. Wide when W > 3L and W - L >= 40.        -> "fn=NAME S-E"
//   2. m inside none: the outermost functions overlapping the window. One to three of them, T lines in all: wide when W > 3T
//      and W - T >= 40 (more than three is an inventory read and stays silent).                -> "fn=A S-E, fn=B S-E"
// Silent: a narrow window, no function in it, a file the index does not hold, a window past the end of the file, a window
// that is the whole file (line 1 through the last line: there is no part of it the reader picked).
//
// THE TEXT is one line, built here so the hook stays a parser. It names lines, not offsets: a Read and a sed both take them.
#pragma once

#include "infra/emit.h"   // rw::emitTo — the range form prints its one line
#include "infra/sortutil.h"   // rw::sortutil::upperBound — the house ordered search (searchcallcheck)
#include "graph.h"   // resolveAtSeed / AtSeed / AtFault: the file resolution and line table the at flag already uses
#include <algorithm>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rw::readwindow
{

inline constexpr std::uint32_t kWideFactor      = 3;    // a window wider than 3x its function(s) is wide ...
inline constexpr std::uint32_t kMinExcessLines  = 40;   // ... when the extra is at least 40 lines (stage 0 floor)
inline constexpr std::size_t   kMaxListed       = 3;    // a window over more functions than this is an inventory read

struct Window
{
    std::string_view file;
    std::uint32_t    first = 0;   // 1-based, inclusive
    std::uint32_t    last  = 0;
};

// FILE:A-B, 1 <= A <= B. nullopt for any other shape (the at flag's FILE:LINE form among them).
inline std::optional<Window> parseRangeSpec( std::string_view spec )
{
    const std::size_t colon = spec.rfind( ':' );
    if( colon == std::string_view::npos || colon == 0 )
    {
        return std::nullopt;
    }
    const std::string_view tail = spec.substr( colon + 1 );
    const std::size_t      dash = tail.find( '-' );
    if( dash == std::string_view::npos )
    {
        return std::nullopt;
    }
    const auto number = []( std::string_view digits ) -> std::uint32_t
    {
        std::uint32_t value = 0;
        if( digits.empty() || digits.size() > 9 )
        {
            return 0;
        }
        for( const char c : digits )
        {
            if( c < '0' || c > '9' )
            {
                return 0;
            }
            value = value * 10u + std::uint32_t( c - '0' );
        }
        return value;
    };
    const std::uint32_t first = number( tail.substr( 0, dash ) );
    const std::uint32_t last  = number( tail.substr( dash + 1 ) );
    if( first == 0 || last < first )
    {
        return std::nullopt;
    }
    return Window{ spec.substr( 0, colon ), first, last };
}

struct FnLines
{
    std::string_view name;
    std::uint32_t    first = 0;
    std::uint32_t    last  = 0;
    std::uint32_t    count() const noexcept { return last - first + 1; }
};

// The file's indexed functions and methods as line spans (start line, line of the last byte).
inline std::vector<FnLines> functionLines( const IngestResult& ing, const AtSeed& seed )
{
    const auto lineOfByte = [ & ]( std::uint32_t byte ) -> std::uint32_t
    {
        const auto it = rw::sortutil::upperBound( seed.lineStarts, byte );
        return std::uint32_t( it - seed.lineStarts.begin() );
    };
    std::vector<FnLines> out;
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId != seed.fileId || ( s.kind != SymKind::Function && s.kind != SymKind::Method ) || s.line == 0 )
        {
            continue;
        }
        const std::uint32_t last = lineOfByte( s.endByte > 0 ? s.endByte - 1 : 0 );
        out.push_back( FnLines{ s.name, s.line, std::max( last, s.line ) } );
    }
    return out;
}

inline bool isWide( std::uint32_t windowLines, std::uint32_t codeLines ) noexcept
{
    return windowLines > kWideFactor * codeLines && windowLines - codeLines >= kMinExcessLines;
}

// Rule 1's function: the innermost one enclosing `line` (latest start; on a tie the shorter), or nullptr.
inline const FnLines* innermostAt( const std::vector<FnLines>& fns, std::uint32_t line )
{
    const FnLines* innermost = nullptr;
    for( const FnLines& f : fns )
    {
        const bool encloses = f.first <= line && line <= f.last;
        const bool inner    = innermost == nullptr || f.first > innermost->first
                              || ( f.first == innermost->first && f.last < innermost->last );
        if( encloses && inner )
        {
            innermost = &f;
        }
    }
    return innermost;
}

// Rule 2's functions: those overlapping [first, last] that no longer overlapping function contains, in line order.
inline std::vector<FnLines> outermostOverlapping( const std::vector<FnLines>& fns, std::uint32_t first, std::uint32_t last )
{
    std::vector<FnLines> overlapping;
    std::copy_if( fns.begin(), fns.end(), std::back_inserter( overlapping ),
                  [ & ]( const FnLines& f ) { return f.first <= last && f.last >= first; } );
    std::vector<FnLines> outermost;
    for( const FnLines& f : overlapping )
    {
        const auto containsF = [ & ]( const FnLines& g ) { return &g != &f && g.first <= f.first && f.last <= g.last && g.count() > f.count(); };
        if( std::none_of( overlapping.begin(), overlapping.end(), containsF ) )
        {
            outermost.push_back( f );
        }
    }
    std::sort( outermost.begin(), outermost.end(), []( const FnLines& a, const FnLines& b ) { return a.first < b.first; } );
    return outermost;
}

// The functions to name for a window, empty when it is not wide (rule 1, else rule 2 above).
inline std::vector<FnLines> suggestion( const std::vector<FnLines>& fns, std::uint32_t first, std::uint32_t last )
{
    const std::uint32_t windowLines = last - first + 1;
    if( const FnLines* innermost = innermostAt( fns, first + ( last - first ) / 2 ) )
    {
        return isWide( windowLines, innermost->count() ) ? std::vector<FnLines>{ *innermost } : std::vector<FnLines>{};
    }
    std::vector<FnLines> outermost = outermostOverlapping( fns, first, last );
    if( outermost.empty() || outermost.size() > kMaxListed )
    {
        return {};
    }
    std::uint32_t codeLines = 0;
    for( const FnLines& f : outermost )
    {
        codeLines += f.count();
    }
    return isWide( windowLines, codeLines ) ? outermost : std::vector<FnLines>{};
}

// The one line the hook shows, or "" when there is nothing to say.
inline std::string nudgeText( const std::vector<FnLines>& named, std::uint32_t first, std::uint32_t last )
{
    if( named.empty() )
    {
        return {};
    }
    std::string list;
    std::uint32_t codeLines = 0;
    for( const FnLines& f : named )
    {
        list += std::format( "{}fn={} {}-{}", list.empty() ? "" : ", ", f.name, f.first, f.last );
        codeLines += f.count();
    }
    const std::uint32_t windowLines = last - first + 1;
    if( named.size() == 1 )
    {
        return std::format( "ripwire: lines {}-{} ({} lines) are {}x the function they sit in, {}; read {}-{} unless you need the rest.",
                            first, last, windowLines, windowLines / codeLines, list, named[0].first, named[0].last );
    }
    return std::format( "ripwire: lines {}-{} ({} lines) hold {} functions, {} ({} lines); read those unless you need the rest.",
                        first, last, windowLines, named.size(), list, codeLines );
}

// The whole decision for the at flag's range form: "" when silent (narrow, no function, unindexed, past the end).
// Resolution is the at flag's own (resolveAtSeed at the window's first line): the same file matching, the same line table.
inline std::string decide( const IngestResult& ing, const Window& w )
{
    const AtSeed seed = resolveAtSeed( ing, std::string( w.file ) + ":" + std::to_string( w.first ) );
    if( seed.fault != AtFault::None && seed.fault != AtFault::NoCoverer && seed.fault != AtFault::SiblingTie )
    {
        return {};
    }
    const std::uint32_t last = std::min( w.last, seed.fileLines );   // a Read limit past the end returns fewer lines
    if( last < w.first || ( w.first == 1 && last == seed.fileLines ) )
    {
        return {};   // past the end, or the whole file (a head/limit that reaches EOF): no window to judge, as a whole-file Read
    }
    return nudgeText( suggestion( functionLines( ing, seed ), w.first, last ), w.first, last );
}

// The at flag's range form, whole: true when `spec` is FILE:A-B, after printing the line (or nothing); false for any other
// spec, which the line form then answers or refuses as before.
inline bool answerRangeSpec( const IngestResult& ing, std::string_view spec )
{
    const std::optional<Window> window = parseRangeSpec( spec );
    if( !window )
    {
        return false;
    }
    if( const std::string nudge = decide( ing, *window ); !nudge.empty() )
    {
        rw::emitTo( stdout, "{}\n", nudge );
    }
    return true;
}

}   // namespace rw::readwindow
