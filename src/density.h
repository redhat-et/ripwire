#pragma once

// density.h — --metrics' dens="O/D/L/W": how much each code line of a function or method carries (lane3 quality-b, plan Q7).
//
// Four numbers per definition, over its CODE LINES: a line carrying a token other than the grouping and separator punctuation
// ( ) [ ] { } , ; so a brace alone on its line is not a line of code and Allman reads like K&R (test/densitycheck.sh arm B).
//   O  operators per code line    punctuation operators (not grouping/separators, and not ':', which is block syntax in Python
//                                 and a label or slice far more often than the ternary's half), plus the word operators and/or/not
//                                 where the language reserves them (clones.h cloneKindIn), so `a and b` counts like `a && b`
//   D  decisions per code line    cx - 1: the cyclomatic count the row already carries, not a second classifier
//   L  literal-bearing share      code lines carrying a number or string literal, over all code lines
//   W  longest line               characters on the definition's longest physical line, comments included; a tab is one
//
// A LENS, NEVER A GATE, AND DENSITY, NEVER "READABILITY". The readability literature does not support a static score as a
// measure of understanding (readability.h's header has the references), and these four are counts per line, nothing more.
// They are size-normalised by construction; how much they say beyond size was measured on local corpora (the lane memo
// lane3-quality-b-2026-12-18.md: Spearman rho against LLOC and partial rho against later churn controlling for LLOC).
//
// SPAN. The whole definition [sigStartByte, endByte), signature included, as readability.h measures it. A definition with no
// body (endByte <= sigEndByte) is not measured. COST. Only the files that hold a printed row are read, each once, so the lens
// costs what the page shows, not what the repository holds.

#include "model.h"
#include "infra/sortutil.h"   // lowerBound / binarySearch — the house ordered search (test/searchcallcheck.sh)
#include "clones.h"             // scanCodeTokens, cloneKindIn, stringAwareScanOptions — THE one code scanner
#include "docparse.h"           // docparse::detail::readWholeFile — the canonical whole-file read
#include "infra/Diagnostics.h"  // DISCLOSE

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

struct DensityFacts
{
    std::uint32_t codeLines    = 0;   // 0: nothing measured, the row carries no dens=
    std::uint32_t operators    = 0;
    std::uint32_t literalLines = 0;
    std::uint32_t longestLine  = 0;
};

// The printed rows' facts, sorted by id; `unread` lists the rows whose file could not be read again (dens_unread="1").
struct DensityTable
{
    std::vector<NodeId>       ids;
    std::vector<DensityFacts> facts;
    std::vector<NodeId>       unread;

    const DensityFacts* find( NodeId id ) const noexcept
    {
        const auto at = rw::sortutil::lowerBound( ids.begin(), ids.end(), id );
        return at != ids.end() && *at == id ? &facts[ std::size_t( at - ids.begin() ) ] : nullptr;
    }
    bool isUnread( NodeId id ) const noexcept { return rw::sortutil::binarySearch( unread.begin(), unread.end(), id ); }
};

namespace density_detail
{

inline bool isGroupingPunct( std::string_view token ) noexcept
{
    return token.size() == 1 && std::string_view( "()[]{},;" ).find( token[0] ) != std::string_view::npos;
}

inline bool isOperatorToken( std::string_view token, CodeTokenKind kind, Lang lang ) noexcept
{
    if( kind == CodeTokenKind::Punctuation )
    {
        return !isGroupingPunct( token ) && token != ":";
    }
    return cloneKindIn( token, kind, lang ) == CodeTokenKind::Keyword && ( token == "and" || token == "or" || token == "not" );
}

// Characters on the longest physical line touching [a, b): from the start of a's line to the end of the line holding b's last
// byte (a trailing comment after the closing brace is on that line; a b at the start of a line adds nothing of it), UTF-8
// continuation bytes not counted.
inline std::uint32_t longestLineChars( std::string_view src, std::size_t a, std::size_t b ) noexcept
{
    std::size_t at = std::min( a, src.size() );
    while( at > 0 && src[ at - 1 ] != '\n' )
    {
        --at;
    }
    std::size_t end = std::min( b, src.size() );
    if( end > at && src[ end - 1 ] != '\n' )
    {
        end = std::min( src.size(), src.find( '\n', end ) );
    }
    std::uint32_t longest = 0;
    std::uint32_t width   = 0;
    for( ; at < end; ++at )
    {
        const unsigned char c = static_cast<unsigned char>( src[ at ] );
        if( c == '\n' )
        {
            longest = std::max( longest, width );
            width   = 0;
        }
        else if( c != '\r' && ( c & 0xC0u ) != 0x80u )
        {
            ++width;
        }
    }
    return std::max( longest, width );
}

// Lines first..last not yet counted, given `next`, the first line no earlier token counted (tokens arrive in source order).
inline std::uint32_t newLines( std::uint32_t first, std::uint32_t last, std::uint32_t& next ) noexcept
{
    if( last < next )
    {
        return 0;
    }
    const std::uint32_t added = last + 1 - std::max( first, next );
    next                      = last + 1;
    return added;
}

// One definition's counts. Each token counts every physical line it covers (a multiline string is one token over several lines),
// each line once. The scanner reads `lang`'s own comment and string rules (stringAwareScanOptions): a Python `'…'` is a string
// and its `//` is floor division, which the byte-wise scan emits as `/` `/` (or `/` `/=`) and is counted here as ONE operator.
inline DensityFacts measure( const std::string& src, const Symbol& s )
{
    DensityFacts  f;
    std::size_t   at          = s.sigStartByte;
    std::uint32_t line        = 0;
    std::uint32_t nextCode    = 0;
    std::uint32_t nextLit     = 0;
    std::size_t   slashEnd    = std::string::npos;   // the end of the last lone `/` token, to fold a `//` into one operator
    scanCodeTokens( src, s.sigStartByte, s.endByte, stringAwareScanOptions( s.lang, true ),
                    [ & ]( std::string_view token, CodeTokenKind kind )
                    {
                        const std::size_t off = std::size_t( token.data() - src.data() );
                        line += std::uint32_t( std::count( src.begin() + std::ptrdiff_t( at ), src.begin() + std::ptrdiff_t( off ), '\n' ) );
                        at = off;
                        if( isGroupingPunct( token ) )
                        {
                            return;
                        }
                        const std::uint32_t last = line + std::uint32_t( std::count( token.begin(), token.end(), '\n' ) );
                        f.codeLines += newLines( line, last, nextCode );
                        if( kind == CodeTokenKind::Number || kind == CodeTokenKind::String )
                        {
                            f.literalLines += newLines( line, last, nextLit );
                        }
                        const bool secondSlash = kind == CodeTokenKind::Punctuation && token.front() == '/' && off == slashEnd;
                        slashEnd               = kind == CodeTokenKind::Punctuation && token == "/" ? off + 1 : std::string::npos;
                        f.operators += !secondSlash && isOperatorToken( token, kind, s.lang ) ? 1u : 0u;
                    } );
    f.longestLine = longestLineChars( src, s.sigStartByte, s.endByte );
    return f;
}

// The DISCLOSE sink for one file read: a file the index holds that cannot be read again (or has shrunk under the extents the
// index recorded) leaves its rows unmeasured, and each says so with dens_unread="1".
struct FileRead
{
    bool unread = false;
    enum class DisclosureWhy : std::uint8_t { FileUnread };
    void disclose( DisclosureWhy ) noexcept { unread = true; }
};

}   // namespace density_detail

// Measure every function and method with a body in the files that hold a row of `printed` (overload rows and stem rows live in
// those same files). Symbols are numbered in file order, so one pass reads each such file once.
inline DensityTable computeDensity( const IngestResult& ing, std::span<const NodeId> printed )
{
    std::vector<char> wanted( ing.files.size(), 0 );
    for( const NodeId id : printed )
    {
        if( id < ing.symbols.size() && ing.symbols[ id ].fileId < wanted.size() )
        {
            wanted[ ing.symbols[ id ].fileId ] = 1;
        }
    }
    DensityTable                     table;
    std::uint32_t                    loadedFile = UINT32_MAX;
    std::optional<std::string>       bytes;
    density_detail::FileRead         read;
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        const Symbol& s = ing.symbols[ i ];
        if( s.fileId >= wanted.size() || wanted[ s.fileId ] == 0 || ( s.kind != SymKind::Function && s.kind != SymKind::Method )
            || s.endByte <= s.sigEndByte )
        {
            continue;
        }
        if( s.fileId != loadedFile )
        {
            loadedFile = s.fileId;
            bytes      = docparse::detail::readWholeFile( diskPath( ing, s.fileId ) );
            read       = {};
            if( !bytes )
            {
                DISCLOSE( read, density_detail::FileRead::DisclosureWhy::FileUnread, "density: an indexed file could not be read again" );
            }
        }
        if( read.unread || s.endByte > bytes->size() )
        {
            table.unread.push_back( NodeId( i ) );
            continue;
        }
        table.ids.push_back( NodeId( i ) );
        table.facts.push_back( density_detail::measure( *bytes, s ) );
    }
    return table;
}

// The row's dens= (XML) or "dens" (JSON), "" when the row was not measured; dens_unread when its file could not be read.
inline std::string densityAttr( const DensityTable& table, const Symbol& s, NodeId id, bool json )
{
    if( const DensityFacts* f = table.find( id ); f != nullptr && f->codeLines > 0 )
    {
        const double      lines     = double( f->codeLines );
        const double      decisions = s.cx > 0 ? double( s.cx - 1 ) : 0.0;
        const std::string value     = std::format( "{:.1f}/{:.2f}/{:.2f}/{}", double( f->operators ) / lines, decisions / lines,
                                                   double( f->literalLines ) / lines, f->longestLine );
        return json ? ",\"dens\":\"" + value + "\"" : " dens=\"" + value + "\"";
    }
    if( table.isUnread( id ) )
    {
        return json ? ",\"dens_unread\":true" : " dens_unread=\"1\"";
    }
    return {};
}

}   // namespace rw
