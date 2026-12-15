#pragma once

// decoratorrun.h — what an attribute or decorator line is, and the run of them between a definition and the doc comment above
// it (redhat-et/ripwire#1031). Rust writes `/// doc` then `#[derive( .. )]` then the item; TypeScript writes `/** doc */` then
// `@Component({ .. })` over several lines then the class. The doc readers (serialize.h symbolDocRead, lexindex.h docFieldVia)
// stop at the first line that is not a comment, so they read past this run first, in the languages whose grammar leaves it
// outside the definition's span (LangFacts::attributesAboveDef). decoratorShape is THE classifier of one line, in the language's
// LangFacts::decoratorForm: cloneidiom.h's registry marker reads it too. No rule here names a language.
//
// Lexical, and bounded: a line longer than kMaxDecoratorLineBytes, or more than kMaxDecoratorLines lines, ends the run, and
// the run then says so (DecoratorRun::cut) so a caller can tell "the scan stopped" from "no doc". An attribute over several
// lines is found from its last line up, then read FORWARD from the line that opens it, so a bracket in a string, a template
// string or a comment, and a blank line in its arguments, do not end it. What the reading gets wrong (a template string nested
// in another, a JavaScript regex literal holding a quote) is a miss, never a doc taken from another item: the text from the
// opening line down must be attributes and comments only. A line is part of the run only when nothing but more attributes or a comment follows on it, so
// `#[derive(Clone)] #[repr(C)]` is two attributes and `@Input() caption: string;` is a property, not a decorator of the
// method below it. An ordinary comment between two attributes is read past; a doc comment there (`///`, `/**`) is the
// doc, so the run stops below it.

#include "langfacts.h"         // DecoratorForm
#include "lintrules.h"         // lintdetail::trim — the one line trim
#include "infra/namesplit.h"   // namesplit::isIdentStart — an attribute name's first byte

#include <algorithm>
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

inline bool startsComment( std::string_view t ) noexcept
{
    return t.starts_with( "//" ) || t.starts_with( "/*" ) || t.starts_with( '*' );
}

// The byte past the string, character or comment that opens at `t[ at ]`; `at` when none opens there; npos when it never closes.
// A `'` is a string in the `@x` languages, where one left open on its line is an apostrophe; in Rust it is a character literal
// or else a lifetime.
inline std::size_t pastQuoted( std::string_view t, std::size_t at, DecoratorForm form ) noexcept
{
    const char c = t[ at ];
    if( t.substr( at ).starts_with( "//" ) )
    {
        return std::min( t.find( '\n', at ), t.size() );
    }
    if( t.substr( at ).starts_with( "/*" ) )
    {
        const std::size_t close = t.find( "*/", at + 2 );
        return close == std::string_view::npos ? close : close + 2;
    }
    const bool isLifetime = c == '\'' && form == DecoratorForm::HashBracket && !( at + 2 < t.size() && ( t[ at + 1 ] == '\\' || t[ at + 2 ] == '\'' ) );
    if( isLifetime || ( c != '"' && c != '\'' && c != '`' ) )
    {
        return at;
    }
    for( std::size_t k = at + 1; k < t.size(); ++k )
    {
        if( t[ k ] == c )
        {
            return k + 1;
        }
        if( c == '\'' && t[ k ] == '\n' )
        {
            return at;
        }
        k += t[ k ] == '\\' ? 1 : 0;   // the escaped byte is not a close
    }
    return c == '\'' ? at : std::string_view::npos;
}

// The shape of a line whose attribute ends where `rest` starts: what follows is nothing, a comment, one more attribute, or code.
inline LineShape decoratorShape( std::string_view t, DecoratorForm form ) noexcept;
inline LineShape suffixShape( std::string_view rest, DecoratorForm form ) noexcept
{
    for( ;; )
    {
        rest.remove_prefix( std::min( rest.find_first_not_of( " \t\r\n" ), rest.size() ) );
        if( rest.empty() )
        {
            return LineShape::Whole;
        }
        if( !startsComment( rest ) )
        {
            break;
        }
        const std::size_t past = pastQuoted( rest, 0, form );
        if( past == 0 || past == std::string_view::npos )
        {
            return LineShape::Leads;   // a `*` line with no opening, or a comment that never closes
        }
        rest.remove_prefix( past );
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

// One line's code, read on its own: its opening brackets minus its closing ones, and its last byte, strings and comments
// left out. A quote that does not close on the line is read as code: the line may end a string that opened above it.
struct LineCode
{
    int  balance = 0;
    char last    = '\0';
};
inline LineCode lineCodeOf( std::string_view t, DecoratorForm form ) noexcept
{
    LineCode code;
    for( std::size_t at = 0; at < t.size(); )
    {
        const std::size_t past = pastQuoted( t, at, form );
        if( past != at && past != std::string_view::npos )
        {
            code.last = t[ at ] == '/' ? code.last : t[ at ];
            at        = past;
            continue;
        }
        code.balance += bracketStep( t[ at ] );
        code.last     = t[ at ] == ' ' || t[ at ] == '\t' ? code.last : t[ at ];
        ++at;
    }
    return code;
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

// The shape of the trimmed text `t` in the language's own attribute form: one line, or the lines from the one that opens an
// attribute down to the definition. Whole then says every byte of it is an attribute or a comment.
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
        const std::size_t past = pastQuoted( t, at, form );
        if( past == std::string_view::npos )
        {
            return LineShape::Opens;   // a string or comment runs on below
        }
        if( past != at )
        {
            at = past - 1;
            continue;
        }
        const int step = bracketStep( t[ at ] );
        depth += step;
        if( step < 0 && depth == 0 )
        {
            return suffixShape( t.substr( at + 1 ), form );
        }
    }
    return LineShape::Opens;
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

// The search for the line that opens the attribute whose last line is read: from below, `end` is the byte past that last line.
struct OpenGroup
{
    std::size_t end     = 0;       // 0: no attribute is being searched
    int         balance = 0;       // of the lines read since, each on its own (lineCodeOf)
    bool        isCode  = false;   // the brackets balanced at a line that opens no attribute: a call or a body, most likely

    bool isOpen() const noexcept { return end != 0; }
};

// Read one line of the search, [lineStart, ..) trimmed to `t`. True when it opens the attribute: the text from it to group.end
// is attributes and comments only. A line that balances the brackets but is not that opening does not stop the search, since
// lineCodeOf misreads a line inside a template string; it only settles that a limit reached later hid no attribute.
inline bool opensGroup( const std::string& src, std::size_t lineStart, std::string_view t, DecoratorForm form, OpenGroup& group ) noexcept
{
    using namespace decoratorrun;
    if( decoratorShape( t, form ) == LineShape::Opens
        && decoratorShape( lintdetail::trim( std::string_view( src ).substr( lineStart, group.end - lineStart ) ), form ) == LineShape::Whole )
    {
        return true;
    }
    group.balance += lineCodeOf( t, form ).balance;
    group.isCode   = group.isCode || group.balance >= 0;
    return false;
}

// `lineStartOf( pos )` is the start of the line holding byte pos, as lexindex.h docFieldVia takes it. A line whose code ends in
// `)` or `]` and closes more brackets than it opens may end an attribute over several lines: the search for its opening line
// starts there (OpenGroup). Plain comment lines between two attributes are read past (they do not move `top` until an
// attribute above them does). A blank line ends the run, except inside an attribute.
template<class LineStartFn>
inline DecoratorRun decoratorRunVia( const std::string& src, std::size_t defStart, DecoratorForm form, LineStartFn&& lineStartOf ) noexcept
{
    using namespace decoratorrun;
    const std::size_t own = lineStartOf( std::min( defStart, src.size() ) );
    DecoratorRun      run{ .top = own };
    OpenGroup         group;
    std::size_t       cur   = own;
    int               guard = 0;
    // whether a limit that stops the scan here may have hidden the doc: an attribute is above the def, and none is half read
    const auto mayHideDoc = [ & ]() noexcept { return group.isOpen() ? !group.isCode : run.top < own; };
    for( ; form != DecoratorForm::None && cur > 0 && guard < kMaxDecoratorLines; ++guard )
    {
        const std::size_t le = cur - 1;   // the '\n' ending the line above
        const std::size_t ls = lineStartOf( le );
        if( le - ls > kMaxDecoratorLineBytes )
        {
            run.cut = mayHideDoc();
            return run;
        }
        const std::string_view t = lintdetail::trim( std::string_view( src ).substr( ls, le - ls ) );
        if( group.isOpen() )
        {
            if( opensGroup( src, ls, t, form, group ) )
            {
                run.top = ls;
                group   = {};
            }
            cur = ls;
            continue;
        }
        if( isPlainCommentLine( t ) && run.top < own )
        {
            cur = ls;   // `// note` between two attributes: read past it; `top` moves only with the next attribute
            continue;
        }
        if( t.empty() || startsComment( t ) )
        {
            return run;
        }
        if( decoratorShape( t, form ) == LineShape::Whole )
        {
            run.top = ls;
            cur     = ls;
            continue;
        }
        const LineCode code = lineCodeOf( t, form );
        if( code.balance >= 0 || ( code.last != ')' && code.last != ']' ) )
        {
            return run;   // code, not the last line of an attribute
        }
        group = { .end = cur, .balance = code.balance };
        cur   = ls;
    }
    run.cut = guard == kMaxDecoratorLines && cur > 0 && mayHideDoc();   // the line budget ran out with lines still above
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
