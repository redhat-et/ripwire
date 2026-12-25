#pragma once

// expandwindow.h — THE DEFAULT WINDOW ON A LONG --expand BODY (lane EXPAND-WINDOW, 0.7.1, owner 12-04).
//
// WHY. A one-definition `--expand=NAME` printed the whole body, however long. Measured in the 12-01 session forensics
// (SESSION_TOKENS_LEARNINGS.md): 93 calls, mean 5.7 KB, max 18.5 KB; agents piped the answer through `head` on 41 of
// the 93, and an answer is re-sent about 6 times over the rest of a session. So the default now serves a WINDOW of a
// long body: its head, then only its STRUCTURE — and says, on the answer, exactly what it left out and the one call
// that prints it.
//
// THE WINDOW (stage 0: tmp/orch-1204/expand-window/RESULT.md, 40 symbols in C++, Python/C and JS). A body of at most
// kExpandWindowOverLines lines rides whole, byte-identical. A longer one keeps
//   * lines 1..kExpandWindowHeadLines — the signature (wrapper prefix included) and the setup the agents' `head` read;
//   * every STRUCTURAL line after the head: a decision line (a branch, loop, return, throw/raise, yield, a C-family
//     `#if`/`#else`/`#endif`, a `let x = match …` and its `=>` arms) or a nested definition's head — the INDEX's child
//     symbols (their start lines, any language, keyword or not: a TS method, a C++ member function) plus a keyword
//     test for what the index does not hold (a local lambda) — capped at kExpandWindowMaxStructLines, the
//     shallowest-indented first when over, the LAST structural line always among them (the tail exit);
//   * the last line (the closing brace of a braced body);
//   * every elided run shorter than kExpandWindowMinGapLines (its marker would cost more than its text).
// Each elided run becomes ONE marker line, indented like the first non-blank line it replaces: `... lines A-B elided`, A-B
// counted 1-based within the def's own body — the coordinates the `--expand=SYM:A-B` slice selector takes, so a
// marker pastes straight into it.
//
// WHAT THIS IS NOT. A keyword test on a line of text, not a parse: a `return` inside a string or a comment-free macro
// can be kept, a branch spelled without a keyword (a C `?:`, a table dispatch) is not. That is the right trade for a
// presentation window whose every gap is disclosed and one call from whole; it is not a control-flow claim.

#include "infra/Diagnostics.h"   // EXPECTS / ENSURES
#include "infra/namesplit.h"     // isIdentChar, containsWordBoundedBy — the ONE identifier-byte test and word walk
#include "infra/tablelookup.h"   // isOneOf — the ONE "is this word in that table" test
#include "infra/strkern.h"   // kTrim* — the whitespace skips and trims

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

inline constexpr std::uint32_t kExpandWindowOverLines      = 80;   // a body of at most this many lines rides whole
inline constexpr std::uint32_t kExpandWindowHeadLines      = 40;   // the head every window keeps (signature included)
inline constexpr std::uint32_t kExpandWindowMaxStructLines = 80;   // structural lines kept past the head, at most
inline constexpr std::uint32_t kExpandWindowMinGapLines    = 3;    // an elided run shorter than this rides as text
static_assert( kExpandWindowHeadLines + 1 < kExpandWindowOverLines, "a windowed body always has lines past its head" );

// A windowed body: `text` is what the CDATA carries. isWindowed is false (and `text` empty) when the body rides whole —
// it is short, or the window would elide nothing.
struct WindowedBody
{
    std::string   text;
    std::uint32_t shownLines = 0;   // the body lines `text` carries (marker lines not counted)
    std::uint32_t totalLines = 0;   // the def's own line count, the T of lines="lo-hi/T"
    bool          isWindowed = false;
};

namespace expandwindow_detail
{

// A line opening with one of these words (after its indentation and any closing brackets) decides or leaves.
inline constexpr std::array<std::string_view, 30> kDecisionLead {
    "if", "else", "elif", "elsif", "unless", "until", "switch", "case", "when", "for", "foreach", "while", "do", "loop", "match",
    "select", "guard", "return", "throw", "raise", "try", "catch", "except", "finally", "rescue", "ensure", "break", "continue",
    "goto", "yield" };
// …and one of these bound to a name decides too: Rust's `let r = match x {`, `let v = if c {`, `let n = loop {`.
inline constexpr std::array<std::string_view, 3> kBoundDecision { "= match ", "= if ", "= loop " };
// A C-family preprocessor conditional, `#` then the directive with no space (a Python comment is `# …`): a branch.
inline constexpr std::array<std::string_view, 6> kPreprocessorBranch { "if", "ifdef", "ifndef", "elif", "else", "endif" };
// …and a line holding one of these anywhere, as a whole word, leaves the function (`if( x ) { return y; }`, `x || throw`).
inline constexpr std::array<std::string_view, 5> kExitWord { "return", "throw", "raise", "co_return", "co_yield" };
// A line opening with one of these (after the modifiers below) starts a nested definition.
inline constexpr std::array<std::string_view, 7> kDefinitionLead { "def", "class", "function", "fn", "func", "struct", "lambda" };
inline constexpr std::array<std::string_view, 6> kDefinitionModifier { "export", "async", "pub", "static", "private", "public" };

// The width of a line's leading blanks (a tab counts one): the indentation a marker copies and the structural cap ranks by.
inline std::size_t indentWidth( std::string_view line ) noexcept
{
    return strkern::kTrimBlank.skip( line );
}

// The identifier that opens `rest`, or "" when `rest` does not open with one.
inline std::string_view leadingWord( std::string_view rest ) noexcept
{
    return rest.substr( 0, std::size_t( std::find_if_not( rest.begin(), rest.end(), namesplit::isIdentChar ) - rest.begin() ) );
}

// A match arm: ` => ` outside every bracket (Rust `Some(x) => …`, Scala/PHP alike) — a JS callback `map(x => …)` is inside one.
inline bool isArrowArm( std::string_view rest ) noexcept
{
    int depth = 0;
    for( std::size_t i = 0; i + 3 < rest.size(); ++i )
    {
        const char c = rest[i];
        depth += ( c == '(' || c == '[' || c == '{' ) ? 1 : ( c == ')' || c == ']' || c == '}' ) ? -1 : 0;
        if( depth == 0 && rest.substr( i, 4 ) == " => " )
        {
            return true;
        }
    }
    return false;
}

// `default:` is a switch arm; a parameter or field named default is not.
inline bool isDefaultArm( std::string_view rest ) noexcept
{
    if( !rest.starts_with( "default" ) )
    {
        return false;
    }
    const std::size_t colon = strkern::kTrimBlank.firstNot( rest, 7 );
    return colon != std::string_view::npos && rest[colon] == ':';
}

// A nested definition's head: a definition keyword after any modifiers, or a lambda bound to a name (C++ `auto f = [ & ](`,
// JS `const f = (x) => {`).
inline bool isDefinitionHead( std::string_view rest ) noexcept
{
    std::string_view word = leadingWord( rest );
    while( isOneOf( word, kDefinitionModifier ) )
    {
        rest = rest.substr( word.size() );
        rest.remove_prefix( strkern::kTrimBlank.skip( rest ) );
        word = leadingWord( rest );
    }
    return isOneOf( word, kDefinitionLead ) || rest.ends_with( "=> {" ) || ( rest.find( "= [" ) < rest.find( "](" ) && rest.contains( "](" ) );
}

}   // namespace expandwindow_detail

// Is this line part of the body's STRUCTURE (see THE WINDOW above)? A comment line never is; a CRLF line reads as its LF twin.
inline bool isWindowStructuralLine( std::string_view line ) noexcept
{
    using namespace expandwindow_detail;
    if( line.ends_with( '\r' ) )
    {
        line.remove_suffix( 1 );
    }
    std::string_view rest = line.substr( indentWidth( line ) );
    if( rest.starts_with( "#" ) )
    {
        return isOneOf( leadingWord( rest.substr( 1 ) ), kPreprocessorBranch );
    }
    if( rest.starts_with( "//" ) || rest.starts_with( "/*" ) || rest.starts_with( "*" ) )
    {
        return false;
    }
    rest.remove_prefix( std::min( rest.find_first_not_of( "})] \t" ), rest.size() ) );   // `} else {`, `} catch( … )`
    const auto wordAnywhere = [ & ]( std::string_view w ) { return namesplit::containsWordBoundedBy( rest, w, namesplit::isIdentChar ); };
    const auto bound = [ & ]( std::string_view b ) { return rest.contains( b ); };
    return isOneOf( leadingWord( rest ), kDecisionLead ) || isDefaultArm( rest ) || isDefinitionHead( rest ) || isArrowArm( rest )
        || std::any_of( kExitWord.begin(), kExitWord.end(), wordAnywhere ) || std::any_of( kBoundDecision.begin(), kBoundDecision.end(), bound );
}

namespace expandwindow_detail
{

// The [begin, end) byte span of each line of `body` (end excludes its '\n'); a body has count('\n') + 1 lines, the
// sliceBodyLines convention, so a body ending in '\n' has an empty last line.
inline std::vector<std::string_view> splitLines( std::string_view body )
{
    std::vector<std::string_view> lines;
    std::size_t                   start = 0;
    for( std::size_t nl = body.find( '\n' ); nl != std::string_view::npos; nl = body.find( '\n', start ) )
    {
        lines.push_back( body.substr( start, nl - start ) );
        start = nl + 1;
    }
    lines.push_back( body.substr( start ) );
    return lines;
}

// The indentation a marker replacing lines [from, to) copies: its first non-blank line's (a run opening on a blank line
// would otherwise print at column 0 — "the function ended" in Python); the next line's when the run is all blank.
inline std::string_view markerIndent( const std::vector<std::string_view>& lines, std::size_t from, std::size_t to )
{
    for( std::size_t i = from; i < lines.size(); ++i )
    {
        if( i >= to || strkern::kTrimBlankCr.firstNot( lines[i] ) != std::string_view::npos )
        {
            return lines[i].substr( 0, indentWidth( lines[i] ) );
        }
    }
    return {};
}

// Which lines the window keeps: the head, the structural lines (keyword-tested, plus `nestedHeads` — the 0-based lines
// the index's child definitions start on; capped, shallowest first, the last structural line always kept), the last
// line, then every gap shorter than kExpandWindowMinGapLines.
inline std::vector<char> keptLines( const std::vector<std::string_view>& lines, std::span<const std::uint32_t> nestedHeads = {} )
{
    const std::size_t total = lines.size();
    std::vector<char> keep( total, 0 );
    std::fill( keep.begin(), keep.begin() + std::ptrdiff_t( std::min<std::size_t>( kExpandWindowHeadLines, total ) ), 1 );
    keep.back() = 1;
    std::vector<char> nested( total, 0 );
    for( const std::uint32_t i : nestedHeads )
    {
        nested[std::min<std::size_t>( i, total - 1 )] = 1;
    }
    std::vector<std::size_t> structural;
    for( std::size_t i = kExpandWindowHeadLines; i + 1 < total; ++i )
    {
        if( nested[i] != 0 || isWindowStructuralLine( lines[i] ) )
        {
            structural.push_back( i );
        }
    }
    if( structural.size() > kExpandWindowMaxStructLines )
    {
        const std::size_t lastStructural = structural.back();   // the tail exit, whatever its depth
        std::stable_sort( structural.begin(), structural.end(),
                          [ & ]( std::size_t a, std::size_t b ) { return indentWidth( lines[a] ) < indentWidth( lines[b] ); } );
        structural.resize( kExpandWindowMaxStructLines );
        if( std::find( structural.begin(), structural.end(), lastStructural ) == structural.end() )
        {
            structural.back() = lastStructural;
        }
    }
    for( const std::size_t i : structural )
    {
        keep[i] = 1;
    }
    for( std::size_t i = 0; i < total; )
    {
        std::size_t runEnd = i;
        while( runEnd < total && keep[runEnd] == 0 )
        {
            ++runEnd;
        }
        if( runEnd - i < kExpandWindowMinGapLines )
        {
            std::fill( keep.begin() + std::ptrdiff_t( i ), keep.begin() + std::ptrdiff_t( runEnd ), 1 );
        }
        i = runEnd + 1;
    }
    return keep;
}

}   // namespace expandwindow_detail

// The window of `body` (THE WINDOW above), or isWindowed=false when the body rides whole. `nestedHeads`: the 0-based body
// lines the index's child definitions start on (packBodies' nestedDefinitionLines), kept as structure.
inline WindowedBody windowLongBody( std::string_view body, std::span<const std::uint32_t> nestedHeads = {} )
{
    using namespace expandwindow_detail;
    const std::vector<std::string_view> lines = splitLines( body );
    WindowedBody                        out;
    out.totalLines = std::uint32_t( lines.size() );
    if( lines.size() <= kExpandWindowOverLines )
    {
        return out;
    }
    const std::vector<char> keep = keptLines( lines, nestedHeads );
    out.text.reserve( body.size() / 2 );
    for( std::size_t i = 0; i < lines.size(); )
    {
        if( i > 0 )
        {
            out.text += '\n';
        }
        if( keep[i] != 0 )
        {
            out.text += lines[i];
            ++out.shownLines;
            ++i;
            continue;
        }
        std::size_t runEnd = i;
        while( runEnd < lines.size() && keep[runEnd] == 0 )
        {
            ++runEnd;
        }
        out.text += markerIndent( lines, i, runEnd );
        out.text += "... lines " + std::to_string( i + 1 ) + "-" + std::to_string( runEnd ) + " elided";
        if( lines[runEnd - 1].ends_with( '\r' ) )
        {
            out.text += '\r';   // a CRLF body keeps one line ending throughout
        }
        i = runEnd;
    }
    // a window that elides nothing, or whose markers outweigh the short lines they replace, is not served
    out.isWindowed = out.shownLines < out.totalLines && out.text.size() < body.size();
    if( !out.isWindowed )
    {
        out.text.clear();
        out.shownLines = out.totalLines;
    }
    ENSURES( !out.isWindowed || out.shownLines > kExpandWindowHeadLines, "a window keeps its head" );
    return out;
}

}   // namespace rw
