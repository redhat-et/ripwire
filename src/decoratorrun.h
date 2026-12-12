#pragma once

// decoratorrun.h — the run of attribute and decorator lines between a definition and the doc comment above it
// (redhat-et/ripwire#1031). Rust writes `/// doc` then `#[derive( .. )]` then the item; TypeScript writes `/** doc */` then
// `@Component({ .. })` over several lines then the class. The doc readers (serialize.h docCommentBefore, lexindex.h
// docCommentStartVia) stop at the first line that is not a comment, so they read past this run first. Which lines are
// attributes is LangFacts::decoratorForm, so no rule here names a language.
//
// Lexical, and bounded: a line longer than kMaxDecoratorLineBytes, or more than kMaxDecoratorLines lines, ends the run, and
// the run then says so (DecoratorRun::cut) so a caller can tell "the scan stopped" from "no doc". A bracket inside a string
// in a decorator's arguments can end it early. Either way the doc above is then not read: a miss, never a doc taken from
// another item. A line is an attribute only when nothing but more attributes or a comment follows it on that line, so
// `#[derive(Clone)] #[repr(C)]` is two attributes and `@Input() caption: string;` is a property, not a decorator of the
// method below it. An ordinary comment between two attributes is read past; a doc comment there (`///`, `/**`) is the
// doc, so the run stops below it.

#include "langfacts.h"         // DecoratorForm
#include "infra/shellword.h"   // trimView — the one ASCII-whitespace trim the line reads go through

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

using shellword::trimView;

enum class LineShape : std::uint8_t
{
    NotDecorator,
    Whole,   // one whole attribute, or several, nothing else after them: `#[derive(Clone)]`, `@property`, `[Serializable]`
    Opens,   // an attribute whose bracket group runs on below: `@Component({`, `#[derive(`
};

// What follows an attribute on its own line: nothing, a comment, or one more attribute. `rest` is untrimmed.
inline LineShape decoratorShape( std::string_view t, DecoratorForm form ) noexcept;
inline LineShape suffixShape( std::string_view rest, DecoratorForm form ) noexcept
{
    rest = trimView( rest );
    if( rest.empty() || rest.starts_with( "//" ) )
    {
        return LineShape::Whole;
    }
    if( rest.starts_with( "/*" ) )
    {
        const std::size_t close = rest.find( "*/", 2 );
        return close != std::string_view::npos && trimView( rest.substr( close + 2 ) ).empty() ? LineShape::Whole : LineShape::NotDecorator;
    }
    return decoratorShape( rest, form );   // `@Input() caption: string;` → `caption: string;` → NotDecorator
}

// +1 for an opening bracket, -1 for a closing one, 0 for any other byte.
inline constexpr int bracketStep( char c ) noexcept
{
    switch( c )
    {
        case '(': case '[': case '{': return 1;
        case ')': case ']': case '}': return -1;
        default:                      return 0;
    }
}

// Opening brackets minus closing ones on one line.
inline int bracketBalance( std::string_view t ) noexcept
{
    int balance = 0;
    for( const char c : t )
    {
        balance += bracketStep( c );
    }
    return balance;
}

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
    if( t[ at ] == ' ' || t[ at ] == '\t' )
    {
        return suffixShape( t.substr( at ), form );   // `@Injectable @Other`, `@property // note`
    }
    if( t[ at ] != '(' && t[ at ] != '[' )
    {
        return LineShape::NotDecorator;
    }
    int depth = 0;
    for( ; at < t.size(); ++at )
    {
        const int step = bracketStep( t[ at ] );
        depth += step;
        if( step < 0 && depth == 0 )
        {
            return suffixShape( t.substr( at + 1 ), form );   // `@Input() caption: string;` is a property
        }
    }
    return LineShape::Opens;
}

inline bool startsComment( std::string_view t ) noexcept
{
    return t.starts_with( "//" ) || t.starts_with( "/*" ) || t.starts_with( '*' );
}

// A comment line that is not a doc comment and is whole on its line: `// note`, `/* note */`. Not `///`, `//!`, `/**`,
// `/*!` or a `*` continuation line: those may be the doc itself.
inline bool isPlainCommentLine( std::string_view t ) noexcept
{
    if( t.starts_with( "//" ) )
    {
        return !t.starts_with( "///" ) && !t.starts_with( "//!" );
    }
    if( t.starts_with( "/*" ) && !t.starts_with( "/**" ) && !t.starts_with( "/*!" ) )
    {
        return t.size() >= 4 && t.ends_with( "*/" );
    }
    return false;
}

}   // namespace decoratorrun

// The run of attribute and decorator lines directly above the line holding `defStart`. `top` is the run's first line start;
// that line's own start (lineStartOf( defStart )) when there is none. `cut` is true when a limit (kMaxDecoratorLines lines,
// kMaxDecoratorLineBytes a line) ended the scan inside or at the edge of a run, so the doc above it was not looked for: a
// caller must not report that as "no doc".
struct DecoratorRun
{
    std::size_t top = 0;
    bool        cut = false;
};

// `lineStartOf( pos )` is the start of the line holding byte pos, as lexindex.h attributedDocStartVia takes it. An attribute over
// several lines is read from its last line up: a line that ends in `)` or `]` and closes more brackets than it opens starts a
// hold, and the line that opens the attribute ends it. Plain comment lines between two attributes are read past (they do not
// move `top` until an attribute above them does).
template<class LineStartFn>
inline DecoratorRun decoratorRunVia( const std::string& src, std::size_t defStart, DecoratorForm form, LineStartFn&& lineStartOf ) noexcept
{
    using namespace decoratorrun;
    if( defStart > src.size() )
    {
        defStart = src.size();
    }
    DecoratorRun      run;
    const std::size_t own     = lineStartOf( defStart );
    std::size_t       cur     = own;
    int               balance = 0;   // of the lines held since the last attribute
    run.top                   = own;
    int guard                 = 0;
    for( ; form != DecoratorForm::None && cur > 0 && guard < kMaxDecoratorLines; ++guard )
    {
        const std::size_t le = cur - 1;   // the '\n' ending the line above
        const std::size_t ls = lineStartOf( le );
        if( le - ls > kMaxDecoratorLineBytes )
        {
            run.cut = run.top < own || balance != 0;   // a long line inside or above a run: the doc above was not looked for
            return run;
        }
        const std::string_view t = trimView( std::string_view( src ).substr( ls, le - ls ) );
        if( t.empty() )
        {
            return run;
        }
        if( balance == 0 )
        {
            if( isPlainCommentLine( t ) && run.top < own )
            {
                cur = ls;   // `// note` between two attributes: read past it; `top` moves only with the next attribute
                continue;
            }
            if( startsComment( t ) )
            {
                return run;
            }
            if( decoratorShape( t, form ) == LineShape::Whole )
            {
                run.top = ls;
                cur     = ls;
                continue;
            }
            if( t.back() != ')' && t.back() != ']' )
            {
                return run;   // code, not the last line of an attribute
            }
            balance = bracketBalance( t );
            if( balance >= 0 )
            {
                return run;
            }
            cur = ls;
            continue;
        }
        balance += bracketBalance( t );
        if( balance > 0 )
        {
            return run;
        }
        if( balance == 0 )
        {
            if( decoratorShape( t, form ) != LineShape::Opens )
            {
                return run;   // the held lines were code, not an attribute
            }
            run.top = ls;
        }
        cur = ls;
    }
    run.cut = guard == kMaxDecoratorLines && cur > 0;   // the line budget ran out with lines still above
    return run;
}

template<class LineStartFn>
inline std::size_t decoratorRunStartVia( const std::string& src, std::size_t defStart, DecoratorForm form, LineStartFn&& lineStartOf ) noexcept
{
    return decoratorRunVia( src, defStart, form, lineStartOf ).top;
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


}   // namespace rw
