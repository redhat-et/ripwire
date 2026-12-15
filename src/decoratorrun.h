#pragma once

// decoratorrun.h — what an attribute or decorator line is, and the run of them between a definition and the doc comment above
// it (redhat-et/ripwire#1031). Rust writes `/// doc` then `#[derive( .. )]` then the item; TypeScript writes `/** doc */` then
// `@Component({ .. })` over several lines then the class. The doc readers (serialize.h symbolDocRead, lexindex.h docFieldVia)
// stop at the first line that is not a comment, so they read past this run first, in the languages whose grammar leaves it
// outside the definition's span (LangFacts::attributesAboveDef). decoratorShape is THE classifier of one line, in the language's
// LangFacts::decoratorForm: cloneidiom.h's registry marker reads it too. No rule here names a language.
//
// Lexical, and bounded: a line longer than kMaxDecoratorLineBytes, or more than kMaxDecoratorLines lines, ends the run, and
// the run then says so (DecoratorRun::cut) so a caller can tell "the scan stopped" from "no doc". A bracket inside a string
// in a decorator's arguments can end it early. Either way the doc above is then not read: a miss, never a doc taken from
// another item. A line is part of the run only when nothing but more attributes or a comment follows on it, so
// `#[derive(Clone)] #[repr(C)]` is two attributes and `@Input() caption: string;` is a property, not a decorator of the
// method below it. An ordinary comment between two attributes is read past; a doc comment there (`///`, `/**`) is the
// doc, so the run stops below it.

#include "langfacts.h"         // DecoratorForm
#include "lintrules.h"         // lintdetail::trim — the one line trim
#include "infra/namesplit.h"   // namesplit::isIdentStart — an attribute name's first byte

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

enum class LineShape : std::uint8_t
{
    NotDecorator,
    Whole,    // one attribute or several, nothing but a comment after them: `#[derive(Clone)]`, `@property`, `[Serializable]`
    Opens,    // an attribute whose bracket group runs on below: `@Component({`, `#[derive(`
    Leads,    // an attribute, then code on the same line: `@Input() caption: string;`, `@Get("/x") public Foo bar() {`
};

// The shape of a line whose attribute ends where `rest` starts: what follows is nothing, a comment, one more attribute, or code.
inline LineShape decoratorShape( std::string_view t, DecoratorForm form ) noexcept;
inline LineShape suffixShape( std::string_view rest, DecoratorForm form ) noexcept
{
    rest = lintdetail::trim( rest );
    if( rest.starts_with( "/*" ) )
    {
        const std::size_t close = rest.find( "*/", 2 );
        rest                    = close == std::string_view::npos ? rest : lintdetail::trim( rest.substr( close + 2 ) );
    }
    if( rest.empty() || rest.starts_with( "//" ) )
    {
        return LineShape::Whole;
    }
    const LineShape next = decoratorShape( rest, form );
    return next == LineShape::NotDecorator ? LineShape::Leads : next;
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

// Where the trimmed line `t`'s attribute name ends — the byte its bracket group may start at — or 0 when `t` starts no
// attribute of `form`.
inline std::size_t decoratorNameEnd( std::string_view t, DecoratorForm form ) noexcept
{
    const auto isCapsByte = []( char c ) { return ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_'; };
    const auto isPathByte = []( char c ) { return namesplit::isIdentChar( c ) || c == '$' || c == '.' || c == ':'; };
    std::size_t at = 0;
    switch( form )
    {
        case DecoratorForm::AtSigil:
        {
            at = t.size() > 1 && t[ 0 ] == '@' && namesplit::isIdentStart( t[ 1 ] ) ? 2 : 0;
            while( at != 0 && at < t.size() && isPathByte( t[ at ] ) )
            {
                ++at;
            }
            return at;
        }
        case DecoratorForm::HashBracket: return t.starts_with( "#[" ) ? 1 : 0;
        case DecoratorForm::Bracket:     return 0;   // no name before the bracket: decoratorShape reads it
        case DecoratorForm::CapsMacro:
        {
            while( at < t.size() && isCapsByte( t[ at ] ) )
            {
                ++at;
            }
            // a line ending in `;`, `{` or `}` is a statement or a head with its body, not a macro alone on its line
            const bool isCode = t.ends_with( ';' ) || t.ends_with( '{' ) || t.ends_with( '}' );
            return !isCode && at >= 3 && t[ 0 ] >= 'A' && t[ 0 ] <= 'Z' && ( at == t.size() || t[ at ] == '(' ) ? at : 0;
        }
        case DecoratorForm::None: return 0;
    }
    return 0;
}

// The shape of the trimmed line `t` in the language's own attribute form.
inline LineShape decoratorShape( std::string_view t, DecoratorForm form ) noexcept
{
    const bool  isBracket = form == DecoratorForm::Bracket && t.size() > 2 && t[ 0 ] == '[' && namesplit::isIdentStart( t[ 1 ] );
    std::size_t at        = decoratorNameEnd( t, form );
    if( at == 0 && !isBracket )
    {
        return LineShape::NotDecorator;
    }
    if( at == t.size() || ( t[ at ] != '(' && t[ at ] != '[' ) )
    {
        return suffixShape( t.substr( at ), form );   // a bare name: `@property`, `@Injectable @Other`, `@override int x()`
    }
    int depth = 0;
    for( ; at < t.size(); ++at )
    {
        const int step = bracketStep( t[ at ] );
        depth += step;
        if( step < 0 && depth == 0 )
        {
            return suffixShape( t.substr( at + 1 ), form );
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

// `lineStartOf( pos )` is the start of the line holding byte pos, as lexindex.h docFieldVia takes it. An attribute over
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
        const std::string_view t = lintdetail::trim( std::string_view( src ).substr( ls, le - ls ) );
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

// The form the doc readers read past in `lang`: none where the span holds its attributes or the form is a guess.
inline DecoratorForm docAttributeForm( Lang lang ) noexcept
{
    const LangFacts& facts = langFacts( lang );
    return facts.attributesAboveDef ? facts.decoratorForm : DecoratorForm::None;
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

// lineStartAt over one text, as the `lineStartOf` the readers take: a back-scan, for one definition at a time, not a whole file.
struct LineStartScan
{
    const std::string& src;

    std::size_t operator()( std::size_t at ) const noexcept { return lineStartAt( src, at ); }
};

}   // namespace rw
