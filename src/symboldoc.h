#pragma once

// symboldoc.h — the doc text of one definition, for --graph-query doc( SET, "RE" ): the comment right above it, read past
// the attribute and decorator lines between the two (Rust `#[derive( .. )]`, `@Component({ .. })` written over several lines,
// C# `[Serializable]`), and a leading docstring (Python). Which lines are attributes is LangFacts::decoratorForm, so no rule
// names a language here. docCommentBefore alone stops at the first attribute line (redhat-et/ripwire#1031); this reads past
// them for doc() only, so no other answer changes. Lexical: a bracket inside a string in a decorator's arguments can end
// the run early, and then the doc above it is not read (a miss, never a wrong match).

#include "model.h"
#include "langfacts.h"   // DecoratorForm, LangFacts::leadingDocstring, pythonDocstringQuote
#include "serialize.h"   // docCommentBefore
#include "docparse.h"    // docparse::detail::readWholeFile

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{
namespace symboldocdetail
{

inline constexpr std::size_t kMaxDocstringBytes = 400;   // docCommentBefore keeps 200; a docstring's first lines say what it is
inline constexpr int         kMaxDecoratorLines = 64;    // a decorator longer than this is not read past

inline std::size_t lineStartOf( const std::string& src, std::size_t at ) noexcept
{
    std::size_t ls = std::min( at, src.size() );
    while( ls > 0 && src[ ls - 1 ] != '\n' )
    {
        --ls;
    }
    return ls;
}

inline std::string_view trimmed( std::string_view t ) noexcept
{
    while( !t.empty() && ( t.front() == ' ' || t.front() == '\t' ) )
    {
        t.remove_prefix( 1 );
    }
    while( !t.empty() && ( t.back() == ' ' || t.back() == '\t' || t.back() == '\r' ) )
    {
        t.remove_suffix( 1 );
    }
    return t;
}

// Does the trimmed line `t` open an attribute or decorator, in the language's own form?
inline bool opensDecorator( std::string_view t, DecoratorForm form ) noexcept
{
    switch( form )
    {
        case DecoratorForm::AtSigil:     return t.starts_with( '@' );
        case DecoratorForm::HashBracket: return t.starts_with( "#[" );
        case DecoratorForm::Bracket:     return t.starts_with( '[' );
        case DecoratorForm::CapsMacro:
        {
            const std::size_t paren = t.find( '(' );
            return paren != std::string_view::npos && paren > 0
                && std::all_of( t.begin(), t.begin() + std::ptrdiff_t( paren ), []( char c ) { return ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_'; } );
        }
        case DecoratorForm::None:        return false;
    }
    return false;
}

// Opening brackets minus closing ones on one line.
inline int bracketBalance( std::string_view t ) noexcept
{
    int balance = 0;
    for( const char c : t )
    {
        balance += ( c == '(' || c == '[' || c == '{' ) ? 1 : ( c == ')' || c == ']' || c == '}' ) ? -1 : 0;
    }
    return balance;
}

}   // namespace symboldocdetail

// The start of the run of attribute and decorator lines directly above the line holding `defStart`; that line's own start
// when there is none. A decorator over several lines is taken whole: lines whose brackets close more than they open are
// held until the line that opens the decorator balances them.
inline std::size_t decoratorRunStart( const std::string& src, std::size_t defStart, DecoratorForm form ) noexcept
{
    using namespace symboldocdetail;
    std::size_t top     = lineStartOf( src, defStart );
    std::size_t cur     = top;
    int         balance = 0;   // of the lines held since the last decorator start
    for( int guard = 0; form != DecoratorForm::None && cur > 0 && guard < kMaxDecoratorLines; ++guard )
    {
        const std::size_t      ls = lineStartOf( src, cur - 1 );
        const std::string_view t  = trimmed( std::string_view( src ).substr( ls, cur - 1 - ls ) );
        if( t.empty() || ( balance == 0 && ( t.starts_with( "//" ) || t.starts_with( "/*" ) || t.starts_with( '*' ) ) ) )
        {
            break;
        }
        balance += bracketBalance( t );
        if( opensDecorator( t, form ) && balance >= 0 )
        {
            top     = ls;
            balance = 0;
        }
        else if( balance >= 0 )
        {
            break;   // code, not the inside of a decorator
        }
        cur = ls;
    }
    return top;
}

// A leading docstring (LangFacts::leadingDocstring): the string literal that is the body's first statement. "" when none.
inline std::string leadingDocstringOf( const std::string& src, const Symbol& s )
{
    if( !langFacts( s.lang ).leadingDocstring || s.sigEndByte >= s.endByte || s.endByte > src.size() )
    {
        return {};
    }
    std::size_t p = s.sigEndByte;
    while( p < s.endByte && ( src[ p ] == ' ' || src[ p ] == '\t' || src[ p ] == '\r' || src[ p ] == '\n' || src[ p ] == ':' ) )
    {
        ++p;
    }
    const std::string_view rest( src.data() + p, s.endByte - p );
    const std::string_view quote = pythonDocstringQuote( rest );
    if( quote.empty() )
    {
        return {};
    }
    const std::size_t from  = rest.find( quote ) + quote.size();
    const std::size_t close = rest.find( quote, from );
    if( close == std::string_view::npos )
    {
        return {};
    }
    std::string doc( rest.substr( from, std::min( close - from, symboldocdetail::kMaxDocstringBytes ) ) );
    std::replace_if( doc.begin(), doc.end(), []( char c ) { return c == '\n' || c == '\r' || c == '\t'; }, ' ' );
    return doc;
}

// The doc text doc() matches: the comment above the definition (past its attributes), then its docstring.
inline std::string symbolDocText( const std::string& src, const Symbol& s )
{
    std::string doc = docCommentBefore( src, s.sigStartByte );
    if( doc.empty() )
    {
        const std::size_t top = decoratorRunStart( src, s.sigStartByte, langFacts( s.lang ).decoratorForm );
        if( top < symboldocdetail::lineStartOf( src, s.sigStartByte ) )
        {
            doc = docCommentBefore( src, top );
        }
    }
    const std::string docstring = leadingDocstringOf( src, s );
    if( !docstring.empty() )
    {
        doc += doc.empty() ? docstring : " " + docstring;
    }
    return doc;
}

// Reads each file once, for every doc() a query asks. nullopt when the symbol's file could not be read.
class SymbolDocReader
{
public:
    explicit SymbolDocReader( const IngestResult& ing ) : m_ing( ing ), m_state( ing.files.size(), kUnread ), m_bytes( ing.files.size() ) {}

    std::optional<std::string> of( NodeId id )
    {
        if( id >= m_ing.symbols.size() || m_ing.symbols[ id ].fileId >= m_ing.files.size() )
        {
            return std::string();
        }
        const Symbol&       s = m_ing.symbols[ id ];
        const std::uint32_t f = s.fileId;
        if( m_state[ f ] == kUnread )
        {
            std::optional<std::string> bytes = docparse::detail::readWholeFile( diskPath( m_ing, f ) );
            m_state[ f ] = bytes ? kRead : kFailed;
            m_bytes[ f ] = std::move( bytes ).value_or( std::string() );
        }
        if( m_state[ f ] == kFailed )
        {
            return std::nullopt;
        }
        return symbolDocText( m_bytes[ f ], s );
    }

private:
    enum : std::uint8_t { kUnread, kRead, kFailed };
    const IngestResult&       m_ing;
    std::vector<std::uint8_t> m_state;
    std::vector<std::string>  m_bytes;
};

}   // namespace rw
