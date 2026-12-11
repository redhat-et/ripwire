#pragma once

// decoratorrun.h — the run of attribute and decorator lines between a definition and the doc comment above it
// (redhat-et/ripwire#1031). Rust writes `/// doc` then `#[derive( .. )]` then the item; TypeScript writes `/** doc */` then
// `@Component({ .. })` over several lines then the class. The doc readers (serialize.h docCommentBefore, lexindex.h
// docCommentStartVia) stop at the first line that is not a comment, so they read past this run first. Which lines are
// attributes is LangFacts::decoratorForm, so no rule here names a language.
//
// Lexical, and bounded: a line longer than kMaxDecoratorLineBytes, or more than kMaxDecoratorLines lines, ends the run; a
// bracket inside a string in a decorator's arguments can end it early. Either way the doc above is then not read: a miss,
// never a doc taken from another item. A line is an attribute only when nothing follows it on that line, so
// `@Input() caption: string;` is a property, not a decorator of the method below it.

#include "langfacts.h"   // DecoratorForm

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace rw
{
namespace decoratorrun
{

inline constexpr int         kMaxDecoratorLines     = 64;    // a decorator longer than this is not read past
inline constexpr std::size_t kMaxDecoratorLineBytes = 512;   // a longer line ends the run: a minified line is never scanned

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

inline constexpr bool isOpenBracket( char c ) noexcept  { return c == '(' || c == '[' || c == '{'; }
inline constexpr bool isCloseBracket( char c ) noexcept { return c == ')' || c == ']' || c == '}'; }

// Opening brackets minus closing ones on one line.
inline int bracketBalance( std::string_view t ) noexcept
{
    int balance = 0;
    for( const char c : t )
    {
        balance += isOpenBracket( c ) ? 1 : isCloseBracket( c ) ? -1 : 0;
    }
    return balance;
}

enum class LineShape : std::uint8_t
{
    NotDecorator,
    Whole,   // one whole attribute, nothing after it: `#[derive(Clone)]`, `@property`, `[Serializable]`
    Opens,   // an attribute whose bracket group runs on below: `@Component({`, `#[derive(`
};

// The shape of the trimmed line `t` in the language's own attribute form.
inline LineShape decoratorShape( std::string_view t, DecoratorForm form ) noexcept
{
    const auto isWordByte = []( char c ) { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_' || c == '$'; };
    std::size_t at = 0;   // where the attribute's bracket group starts, once its name is read
    switch( form )
    {
        case DecoratorForm::AtSigil:
        {
            if( !t.starts_with( '@' ) )
            {
                return LineShape::NotDecorator;
            }
            at = 1;
            while( at < t.size() && ( isWordByte( t[ at ] ) || t[ at ] == '.' || t[ at ] == ':' ) )
            {
                ++at;
            }
            if( at == 1 )
            {
                return LineShape::NotDecorator;
            }
            break;
        }
        case DecoratorForm::HashBracket:
        {
            if( !t.starts_with( "#[" ) )
            {
                return LineShape::NotDecorator;
            }
            at = 1;
            break;
        }
        case DecoratorForm::Bracket:
        {
            if( !t.starts_with( '[' ) )
            {
                return LineShape::NotDecorator;
            }
            break;
        }
        case DecoratorForm::CapsMacro:
        {
            while( at < t.size() && ( ( t[ at ] >= 'A' && t[ at ] <= 'Z' ) || ( t[ at ] >= '0' && t[ at ] <= '9' ) || t[ at ] == '_' ) )
            {
                ++at;
            }
            if( at == 0 || at >= t.size() || t[ at ] != '(' )
            {
                return LineShape::NotDecorator;
            }
            break;
        }
        case DecoratorForm::None:
        {
            return LineShape::NotDecorator;
        }
    }
    if( at == t.size() )
    {
        return LineShape::Whole;   // a bare name: `@property`
    }
    if( t[ at ] != '(' && t[ at ] != '[' )
    {
        return LineShape::NotDecorator;
    }
    int depth = 0;
    for( ; at < t.size(); ++at )
    {
        if( isOpenBracket( t[ at ] ) )
        {
            ++depth;
        }
        else if( isCloseBracket( t[ at ] ) && --depth == 0 )
        {
            return at + 1 == t.size() ? LineShape::Whole : LineShape::NotDecorator;   // `@Input() caption: string;` is a property
        }
    }
    return LineShape::Opens;
}

inline bool startsComment( std::string_view t ) noexcept
{
    return t.starts_with( "//" ) || t.starts_with( "/*" ) || t.starts_with( '*' );
}

}   // namespace decoratorrun

// The start of the run of attribute and decorator lines directly above the line holding `defStart`; that line's own start
// (lineStartOf( defStart )) when there is none. `lineStartOf( pos )` is the start of the line holding byte pos, as
// lexindex.h docCommentStartVia takes it. An attribute over several lines is read from its last line up: a line that ends
// in `)` or `]` and closes more brackets than it opens starts a hold, and the line that opens the attribute ends it.
template<class LineStartFn>
inline std::size_t decoratorRunStartVia( const std::string& src, std::size_t defStart, DecoratorForm form, LineStartFn&& lineStartOf ) noexcept
{
    using namespace decoratorrun;
    if( defStart > src.size() )
    {
        defStart = src.size();
    }
    std::size_t top     = lineStartOf( defStart );
    std::size_t cur     = top;
    int         balance = 0;   // of the lines held since the last attribute
    for( int guard = 0; form != DecoratorForm::None && cur > 0 && guard < kMaxDecoratorLines; ++guard )
    {
        const std::size_t le = cur - 1;   // the '\n' ending the line above
        const std::size_t ls = lineStartOf( le );
        if( le - ls > kMaxDecoratorLineBytes )
        {
            break;
        }
        const std::string_view t = trimmed( std::string_view( src ).substr( ls, le - ls ) );
        if( t.empty() )
        {
            break;
        }
        if( balance == 0 )
        {
            if( startsComment( t ) )
            {
                break;
            }
            if( decoratorShape( t, form ) == LineShape::Whole )
            {
                top = ls;
                cur = ls;
                continue;
            }
            if( t.back() != ')' && t.back() != ']' )
            {
                break;   // code, not the last line of an attribute
            }
            balance = bracketBalance( t );
            if( balance >= 0 )
            {
                break;
            }
            cur = ls;
            continue;
        }
        balance += bracketBalance( t );
        if( balance > 0 )
        {
            break;
        }
        if( balance == 0 )
        {
            if( decoratorShape( t, form ) != LineShape::Opens )
            {
                break;   // the held lines were code, not an attribute
            }
            top = ls;
        }
        cur = ls;
    }
    return top;
}

// The start of the line holding byte `at` (0 on the first line).
inline std::size_t lineStartAt( const std::string& src, std::size_t at ) noexcept
{
    std::size_t ls = at < src.size() ? at : src.size();
    while( ls > 0 && src[ ls - 1 ] != '\n' )
    {
        --ls;
    }
    return ls;
}

// decoratorRunStartVia with a back-scan for line starts: for one definition at a time, not a whole file.
inline std::size_t decoratorRunStart( const std::string& src, std::size_t defStart, DecoratorForm form ) noexcept
{
    return decoratorRunStartVia( src, defStart, form, [ & ]( std::size_t pos ) noexcept { return lineStartAt( src, pos ); } );
}

}   // namespace rw
