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
#include "lintrules.h"         // lintdetail::trim, indentOf — the one line trim and blank run
#include "infra/namesplit.h"   // namesplit::isIdentStart — an attribute name's first byte
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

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

// The byte past the block comment that opens at `t[ at ]` (`/*`), npos when it never closes. Rust's block comments nest
// (`/* a /* b */ c */` is one comment), so in its form an inner `/*` needs its own `*/`; the other forms close at the first `*/`.
inline std::size_t pastBlockComment( std::string_view t, std::size_t at, DecoratorForm form ) noexcept
{
    const bool nests = form == DecoratorForm::HashBracket;
    int        depth = 1;
    for( std::size_t k = at + 2; k + 1 < t.size(); ++k )
    {
        if( nests && t[ k ] == '/' && t[ k + 1 ] == '*' )
        {
            ++depth;
            ++k;
        }
        else if( t[ k ] == '*' && t[ k + 1 ] == '/' )
        {
            ++k;
            if( --depth == 0 )
            {
                return k + 1;
            }
        }
    }
    return std::string_view::npos;
}

// A Rust raw string whose opening `"` is `t[ at ]`: `r"…"`, `r#"…"#`, `br##"…"##`. No escapes inside: it closes at the first
// `"` followed by as many `#` as opened it. The byte past it; npos when it never closes; `at` when `t[ at ]` opens no raw string.
inline std::size_t pastRawString( std::string_view t, std::size_t at ) noexcept
{
    std::size_t k = at;
    while( k > 0 && t[ k - 1 ] == '#' )
    {
        --k;
    }
    const std::size_t hashes = at - k;
    const bool        isRaw  = k > 0 && t[ k - 1 ] == 'r' && ( k < 2 || !namesplit::isIdentChar( t[ k - 2 ] ) || ( t[ k - 2 ] == 'b' && ( k < 3 || !namesplit::isIdentChar( t[ k - 3 ] ) ) ) );
    if( !isRaw )
    {
        return at;
    }
    for( std::size_t q = t.find( '"', at + 1 ); q != std::string_view::npos; q = t.find( '"', q + 1 ) )
    {
        std::size_t run = 0;
        while( run < hashes && q + 1 + run < t.size() && t[ q + 1 + run ] == '#' )
        {
            ++run;
        }
        if( run == hashes )
        {
            return q + 1 + hashes;
        }
    }
    return std::string_view::npos;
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
        return pastBlockComment( t, at, form );
    }
    if( c == '"' && form == DecoratorForm::HashBracket )
    {
        const std::size_t raw = pastRawString( t, at );
        if( raw != at )
        {
            return raw;
        }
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

// What follows an attribute that ends where `rest` starts: nothing or a comment (Whole), code (Leads), or more text that may
// be one more attribute (`rest` is left at it, and the result is NotDecorator).
inline LineShape afterAttribute( std::string_view& rest, DecoratorForm form ) noexcept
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
            return LineShape::NotDecorator;
        }
        const std::size_t past = pastQuoted( rest, 0, form );
        if( past == 0 || past == std::string_view::npos )
        {
            return LineShape::Leads;   // a `*` line with no opening, or a comment that never closes
        }
        rest.remove_prefix( past );
    }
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
// left out. A quote that does not close on the line is read as code: the line may end a string that opened above it, and
// then `unclosed` says the line's brackets may be a string's bytes. So does a Rust string followed by `#` (`a "b"#)]`): its
// closing `"#` ends a raw string opened above, whose first `"` was a byte of the raw string.
struct LineCode
{
    int  balance  = 0;
    char last     = '\0';
    bool unclosed = false;
};
inline LineCode lineCodeOf( std::string_view t, DecoratorForm form ) noexcept
{
    LineCode code;
    for( std::size_t at = 0; at < t.size(); )
    {
        const std::size_t past = pastQuoted( t, at, form );
        if( past != at && past != std::string_view::npos )
        {
            code.unclosed = code.unclosed || ( form == DecoratorForm::HashBracket && t[ at ] == '"' && past < t.size() && t[ past ] == '#' );
            code.last     = t[ at ] == '/' ? code.last : t[ at ];
            at        = past;
            continue;
        }
        code.unclosed = code.unclosed || past == std::string_view::npos;
        code.balance += bracketStep( t[ at ] );
        code.last     = t[ at ] == ' ' || t[ at ] == '\t' ? code.last : t[ at ];
        ++at;
    }
    return code;
}

// The first byte at or past `at` that is no blank: TypeScript and Dart allow blanks between a decorator's name and its arguments.
inline std::size_t pastBlanks( std::string_view t, std::size_t at ) noexcept
{
    return at + lintdetail::indentOf( t.substr( at ) );
}

// `@Annotation<T>( .. )` (Dart, TypeScript; `@Annotation<T> ( .. )` too): the byte where the argument list opens when one follows
// a type-argument list at `at`, so the bracket group starts there; `at` otherwise.
inline std::size_t pastTypeArguments( std::string_view t, std::size_t at ) noexcept
{
    int depth = 0;
    for( std::size_t k = at; k < t.size(); ++k )
    {
        depth += t[ k ] == '<' ? 1 : ( t[ k ] == '>' ? -1 : 0 );
        if( depth <= 0 )
        {
            const std::size_t open = pastBlanks( t, k + 1 );
            return depth == 0 && k > at && open < t.size() && t[ open ] == '(' ? open : at;
        }
    }
    return at;
}

// Where the trimmed line `t`'s attribute name ends — the byte its bracket group may start at — or 0 when `t` starts no
// attribute of `form`.
inline std::size_t decoratorNameEnd( std::string_view t, DecoratorForm form ) noexcept
{
    const auto isCapsByte = []( char c ) { return strkern::isAsciiUpper( c ) || strkern::isAsciiDigit( c ) || c == '_'; };
    const auto isPathByte = []( char c ) { return namesplit::isIdentChar( c ) || c == '$' || c == '.' || c == ':'; };
    std::size_t at = 0;
    switch( form )
    {
        case DecoratorForm::AtSigil:
        {
            if( t.size() > 1 && t[ 0 ] == '@' && t[ 1 ] == '(' )
            {
                return 1;   // TypeScript `@(expr)`: a parenthesized decorator expression, its bracket group at once
            }
            at = t.size() > 1 && t[ 0 ] == '@' && ( namesplit::isIdentStart( t[ 1 ] ) || t[ 1 ] == '$' ) ? 2 : 0;
            while( at != 0 && at < t.size() && isPathByte( t[ at ] ) )
            {
                ++at;
            }
            return at != 0 ? pastTypeArguments( t, at ) : 0;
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
            return !isCode && at >= 3 && strkern::isAsciiUpper( t[ 0 ] ) && ( at == t.size() || t[ at ] == '(' ) ? at : 0;
        }
        case DecoratorForm::None: return 0;
    }
    return 0;
}

// A C#-style `[Name`: the Bracket form's attribute, which has no name before its bracket.
inline bool opensBracketAttribute( std::string_view t, DecoratorForm form ) noexcept
{
    return form == DecoratorForm::Bracket && t.size() > 2 && t[ 0 ] == '[' && namesplit::isIdentStart( t[ 1 ] );
}

// Whether the trimmed text `t` starts an attribute of `form`.
inline bool startsAttribute( std::string_view t, DecoratorForm form ) noexcept
{
    return opensBracketAttribute( t, form ) || decoratorNameEnd( t, form ) != 0;
}

// The shape of the trimmed text `t` in the language's own attribute form: one line, or the lines from the one that opens an
// attribute down to the definition. Whole then says every byte of it is an attribute or a comment.
// One attribute after another is a loop, not a recursion: a line of many attributes costs no stack.
inline LineShape decoratorShape( std::string_view t, DecoratorForm form ) noexcept
{
    for( bool first = true;; first = false )
    {
        const bool  isBracket = opensBracketAttribute( t, form );
        std::size_t at        = decoratorNameEnd( t, form );
        if( at == 0 && !isBracket )
        {
            return first ? LineShape::NotDecorator : LineShape::Leads;   // after an attribute, text that is no attribute is code
        }
        const std::size_t open = pastBlanks( t, at );   // `@dec ()` is `@dec()`
        if( open < t.size() && ( t[ open ] == '(' || t[ open ] == '[' ) )   // else a bare name: `@property`, `@Injectable @Other`, `@override int x()`
        {
            at = open;
            int  depth  = 0;
            bool closed = false;
            for( ; at < t.size() && !closed; ++at )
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
                closed = step < 0 && depth == 0;
            }
            if( !closed )
            {
                return LineShape::Opens;
            }
        }
        t.remove_prefix( at );
        const LineShape after = afterAttribute( t, form );
        if( after != LineShape::NotDecorator )
        {
            return after;
        }
    }
}

// A line that starts with `*/`, closing a block comment opened above, and then holds code: ` */ const X: u32 = 1;`. A bare `*/`
// (the end of the doc above) holds none. In Rust, whose block comments nest, the `*/` may close an inner comment only: a later
// `*/` outside any comment on the line closes the outer one, so the text before it is still comment, and code after the
// last such close is code (` */ still outer */ const X: u32 = 1;`). The line alone does not say how deep the comment was:
// reading text after a close as code may miss a doc, never take one from another item.
inline bool codeAfterCommentClose( std::string_view t, DecoratorForm form ) noexcept
{
    const bool nests = form == DecoratorForm::HashBracket;
    bool       code  = false;
    for( std::size_t at = 2; at < t.size(); )
    {
        if( nests && t.substr( at ).starts_with( "*/" ) )
        {
            code  = false;   // an outer comment closes here: what came before was inside it
            at   += 2;
            continue;
        }
        const std::size_t past = pastQuoted( t, at, form );
        if( past == std::string_view::npos )
        {
            return code || t[ at ] != '/';   // a comment that runs on below is no code; a string that does is
        }
        if( past != at )
        {
            code = code || t[ at ] != '/';   // a string is code, a comment is not
            at   = past;
            continue;
        }
        code = code || ( t[ at ] != ' ' && t[ at ] != '\t' && t[ at ] != '\r' );
        ++at;
    }
    return code;
}

// A line that opens with block comments and then holds code: `/* before */ const LIMIT: u32 = 1;`, or that closes one and then
// holds code (codeAfterCommentClose).
inline bool codeAfterComments( std::string_view t, DecoratorForm form ) noexcept
{
    if( t.starts_with( "*/" ) )
    {
        return codeAfterCommentClose( t, form );
    }
    if( !t.starts_with( "/*" ) )
    {
        return false;   // ` * text`: the inside of a block comment, not code
    }
    while( t.starts_with( "/*" ) )
    {
        const std::size_t past = pastBlockComment( t, 0, form );
        if( past == std::string_view::npos )
        {
            return false;   // the comment runs on below
        }
        t = lintdetail::trim( t.substr( past ) );
    }
    return !t.empty() && !t.starts_with( "//" );
}

// A comment line that is not a doc comment and is whole on its line: `// note`, `/* note */`. Not `///`, `//!`, `/**`,
// `/*!` or a `*` continuation line: those may be the doc itself.
// Every byte of the line is such a comment: `/* a */ const X = 1; /* b */` holds code and is not one.
inline bool isPlainCommentLine( std::string_view t, DecoratorForm form ) noexcept
{
    for( ;; )
    {
        if( t.starts_with( "//" ) )
        {
            return !t.starts_with( "///" ) && !t.starts_with( "//!" );
        }
        if( !t.starts_with( "/*" ) || t.starts_with( "/**" ) || t.starts_with( "/*!" ) )
        {
            return false;
        }
        const std::size_t past = pastBlockComment( t, 0, form );
        if( past == std::string_view::npos )
        {
            return false;   // a block comment that runs on below
        }
        t = lintdetail::trim( t.substr( past ) );
        if( t.empty() )
        {
            return true;
        }
    }
}

// The line that opens the block comment over several lines whose last line, `close` (trimmed, ending in `*/`), starts at
// `closeLs`, when that comment is an ordinary one: a `/*` (not `/**` or `/*!`) at the start of its line whose comment ends
// exactly where `close` does, so every line between is inside it. npos when the opener is a doc comment or not found. Each
// line read counts against `guard`; when the limit comes first, or a line is longer than kMaxDecoratorLineBytes, the start of
// the line not read, with `guard` at the limit. `docToo`: a doc comment's opener (`/**`, `/*!`) is returned too.
template<class LineStartFn>
inline std::size_t plainBlockCommentOpen( const std::string& src, std::size_t closeLs, std::string_view close, DecoratorForm form,
                                          LineStartFn&& lineStartOf, int& guard, bool docToo = false ) noexcept
{
    const std::size_t closeEnd = static_cast<std::size_t>( close.data() + close.size() - src.data() );
    for( std::size_t cur = closeLs; cur > 0; )
    {
        if( ++guard >= kMaxDecoratorLines )
        {
            return cur;
        }
        const std::size_t ls = lineStartOf( cur - 1 );
        if( cur - 1 - ls > kMaxDecoratorLineBytes )
        {
            guard = kMaxDecoratorLines;   // a minified line is never scanned, inside a comment or not
            return cur;
        }
        const std::string_view t  = lintdetail::trim( std::string_view( src ).substr( ls, cur - 1 - ls ) );
        const std::size_t      at = static_cast<std::size_t>( t.data() - src.data() );
        if( t.starts_with( "/*" ) && pastBlockComment( std::string_view( src ).substr( at, closeEnd - at ), 0, form ) == closeEnd - at )
        {
            return !docToo && ( t.starts_with( "/**" ) || t.starts_with( "/*!" ) ) ? std::string_view::npos : ls;
        }
        cur = ls;
    }
    return std::string_view::npos;
}

// Where the scan goes on above the comment line `t` (at `ls`) between two attributes: `ls` for an ordinary comment whole on
// its line (`// note`, `/* note */`), the opener's line for an ordinary block comment over several lines whose last line `t`
// is (` */`, `   continued */`: no `/*` on it, so its `*/` closes a comment opened above); npos when `t` is no such comment,
// so the run stops there.
template<class LineStartFn>
inline std::size_t plainCommentAbove( const std::string& src, std::size_t ls, std::string_view t, DecoratorForm form,
                                      LineStartFn&& lineStartOf, int& guard ) noexcept
{
    if( isPlainCommentLine( t, form ) )
    {
        return ls;
    }
    const bool closesBlock = ( t.starts_with( '*' ) || t.find( "/*" ) == std::string_view::npos ) && t.ends_with( "*/" )
                             && !codeAfterComments( t, form );
    return closesBlock ? plainBlockCommentOpen( src, ls, t, form, lineStartOf, guard ) : std::string_view::npos;
}

// A line `t` (at `ls`) that starts with `*` is code unless it ends in `*/` and a `/*` above it (doc or not) closes exactly
// there: `*previous() { yield 1; }` (a generator method) is code, so the doc above it is that method's; ` */` ends a doc.
// A comment whose opener is past the line limit is read as one (the doc readers stop at their own limits).
template<class LineStartFn>
inline bool starLineIsCode( const std::string& src, std::size_t ls, std::string_view t, DecoratorForm form, LineStartFn&& lineStartOf,
                            int guard ) noexcept
{
    return t.starts_with( '*' )
           && ( !t.ends_with( "*/" ) || plainBlockCommentOpen( src, ls, t, form, lineStartOf, guard, /*docToo=*/true ) == std::string_view::npos );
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
    bool        unsure  = false;   // a line read holds a quote that does not close on it: the balance may count a string's
                                   //   brackets (a raw string over several lines), so it settles nothing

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
    const LineCode code = lineCodeOf( t, form );
    group.balance += code.balance;
    group.unsure   = group.unsure || code.unclosed;
    group.isCode   = group.isCode || ( !group.unsure && group.balance >= 0 );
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
            // an oversized line that starts an attribute, directly above the def, may hide the doc above it too; a code line not
            run.cut = mayHideDoc() || ( !group.isOpen() && startsAttribute( lintdetail::trim( std::string_view( src ).substr( ls, kMaxDecoratorLineBytes ) ), form ) );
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
        // `// note` or a `/* .. */` over several lines between two attributes: read past it; `top` moves only with the next attribute
        const std::size_t note = run.top < own ? plainCommentAbove( src, ls, t, form, lineStartOf, guard ) : std::string_view::npos;
        if( note != std::string_view::npos )
        {
            cur = note;   // a block comment's lines counted against the limit as they were read: at it, the loop ends below
            continue;
        }
        if( startsComment( t ) && ( codeAfterComments( t, form ) || starLineIsCode( src, ls, t, form, lineStartOf, guard ) ) )
        {
            return DecoratorRun{ .top = own };   // `/* a */ const X = 1;` or `*gen() {}` above the run: the comment above is X's, so the run has no doc above it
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
        group = { .end = cur, .balance = code.balance, .unsure = code.unclosed };
        cur   = ls;
    }
    run.cut = guard >= kMaxDecoratorLines && cur > 0 && mayHideDoc();   // the line budget ran out with lines still above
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
