#pragma once
// pygetattr.h — may a package's module `__getattr__` (PEP 562) answer `from p import x`? Read from the text of p/__init__.py.
// graph.h pythonPackageMayBindMember asks it before a submodule p/x.py may bind `from p import x`: Python's import system calls
// the package's `__getattr__` for a name its namespace lacks (hasattr) and loads the submodule only when that raises AttributeError.
//
// pythonGetattrMayAnswer is false (the submodule binds) only when BOTH hold:
//   1. every module-level `def __getattr__(name)` returns only under a NAME TEST — `if name == "lit":`, `if name in CONST:` (CONST a
//      module-scope display of string literals that nothing writes) or `if name in ("a", "b"):` — and its fall-through path ends in
//      `raise AttributeError…` (directly, or as the `else:` of a chain of name tests);
//   2. x appears nowhere in the file as an identifier or inside a string literal or comment (so no name test can match it).
// and none of three shapes that make the hook answer every name, or raise something else, is present (CR #1023): a `yield` in a hook
// body (a generator never raises), `AttributeError` named outside a `raise` / `except` line (`AttributeError = RuntimeError`), or
// `__getattr__` bound by a line other than its `def` (`__getattr__ = lambda key: ...`, an import, `del`, `global`).
// Anything else, anything this reader does not follow (a one-line def, a nested def, `match`, a test with `or`, a string with an
// escape), is read as "may answer": the caller keeps today's refusal.

#include "infra/namesplit.h"   // isIdentChar / isIdentStart / stripQuotePair / containsWordBoundedBy — identifier bytes, quote strip, word scan
#include "infra/shellword.h"   // trimView — the one whitespace trim
#include "infra/strkern.h"   // kTrim* — the whitespace skips and trims

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <vector>

namespace rw
{

namespace pygetattr
{

// one logical Python line: its indentation (the leading blank count of its first physical line) and its text without that indentation,
// up to (not including) the newline that ends it; a bracket, an open string or a backslash continuation joins physical lines
struct LogicalLine
{
    std::size_t      indent = 0;
    std::string_view text;
};

// the index just past the string literal that opens at src[i] (a quote byte): a one-line string ends at its closing quote or its line's end,
// a triple-quoted one at its closing triple; a backslash escapes the next byte
inline std::size_t pastString( std::string_view src, std::size_t i )
{
    const char        q      = src[ i ];
    const std::size_t n      = src.size();
    const bool        triple = i + 2 < n && src[ i + 1 ] == q && src[ i + 2 ] == q;
    const auto        closes = [ & ]( std::size_t at ) { return src[ at ] == q && ( !triple || ( at + 2 < n && src[ at + 1 ] == q && src[ at + 2 ] == q ) ); };
    for( i += triple ? 3 : 1; i < n; ++i )
    {
        if( src[ i ] == '\\' )
        {
            ++i;
        }
        else if( closes( i ) )
        {
            return i + ( triple ? 3 : 1 );
        }
        else if( !triple && src[ i ] == '\n' )
        {
            return i;   // an unterminated one-line string ends with its line
        }
    }
    return n;
}

// the index of the newline that ends the logical line starting at src[i] (src.size() at the end): a newline inside brackets or a string,
// or after a backslash, continues it; a comment runs to its line's end
inline std::size_t logicalLineEnd( std::string_view src, std::size_t i )
{
    int depth = 0;
    while( i < src.size() )
    {
        const char c = src[ i ];
        if( c == '#' )
        {
            i = std::min( src.find( '\n', i ), src.size() );
            continue;
        }
        if( c == '"' || c == '\'' )
        {
            i = pastString( src, i );
            continue;
        }
        if( c == '\n' && depth == 0 )
        {
            return i;
        }
        depth += ( c == '(' || c == '[' || c == '{' ) ? 1 : ( ( c == ')' || c == ']' || c == '}' ) && depth > 0 ) ? -1 : 0;
        i += ( c == '\\' && i + 1 < src.size() && src[ i + 1 ] == '\n' ) ? 2 : 1;
    }
    return i;
}

// the logical lines of `src`, blank and comment-only ones dropped
inline std::vector<LogicalLine> logicalLines( std::string_view src )
{
    std::vector<LogicalLine> out;
    for( std::size_t i = 0; i < src.size(); )
    {
        const std::size_t start = std::min( strkern::kTrimBlank.firstNot( src, i ), src.size() );
        const std::size_t end   = logicalLineEnd( src, start );
        const std::string_view text = shellword::trimView( src.substr( start, end - start ) );
        if( !text.empty() && text.front() != '#' )
        {
            out.push_back( LogicalLine{ start - i, text } );
        }
        i = end + 1;
    }
    return out;
}

// does `text` start with keyword `kw` (followed by a non-identifier byte or the end)?
inline bool startsWithWord( std::string_view text, std::string_view kw )
{
    return text.starts_with( kw ) && ( text.size() == kw.size() || !namesplit::isIdentChar( text[ kw.size() ] ) );
}

// does identifier `word` occur in `text` as a whole identifier run (anywhere: code, string literal or comment)?
inline bool hasIdentWord( std::string_view text, std::string_view word )
{
    return namesplit::containsWordBoundedBy( text, word, namesplit::isIdentChar );
}

// is `s` exactly one quoted string literal with no escape and no prefix (`"x"`, `'x'`)?
inline bool plainStringLiteral( std::string_view s )
{
    const std::string_view inner = namesplit::stripQuotePair( s );
    return inner.size() + 2 == s.size() && inner.find_first_of( "\\\"'\n" ) == std::string_view::npos;
}

// is `s` a bracketed display holding only plain string literals, commas, colons and blanks (`("a", "b")`, `{"a": "m:x"}`)? Two literals
// with no comma or colon between them are ONE string (implicit concatenation: `("_o" "ps")` is "_ops"), and a parenthesized literal with
// no comma is a string, not a tuple (`name in ("ab_cd")` is a SUBSTRING test): neither is a display of names.
inline bool literalDisplay( std::string_view s )
{
    if( s.size() < 2 || std::string_view( "([{" ).find( s.front() ) == std::string_view::npos || s.back() != ")]}"[ std::string_view( "([{" ).find( s.front() ) ] )
    {
        return false;
    }
    const bool paren = s.front() == '(';
    s = s.substr( 1, s.size() - 2 );
    bool needSep = false, literals = false, comma = false;
    for( std::size_t i = 0; i < s.size(); )
    {
        const char c = s[ i ];
        if( c == '"' || c == '\'' )
        {
            const std::size_t close = s.find( c, i + 1 );
            if( needSep || close == std::string_view::npos || !plainStringLiteral( s.substr( i, close - i + 1 ) ) )
            {
                return false;
            }
            i = close + 1;
            needSep = literals = true;
        }
        else if( c == ',' || c == ':' )
        {
            comma   = comma || c == ',';
            needSep = false;
            ++i;
        }
        else if( c == ' ' || c == '\t' || c == '\n' || c == '\r' )
        {
            ++i;
        }
        else
        {
            return false;
        }
    }
    return !( paren && literals && !comma );
}

// does `ident` have exactly one module-scope assignment in `lines`, `CONST = {...}` / `CONST: dict[str, str] = {...}`, whose value is a
// literalDisplay (and no other module-scope line starting with it)?
inline bool assignedOnceAsDisplay( const std::vector<LogicalLine>& lines, std::string_view ident )
{
    std::size_t assigned = 0;
    for( const LogicalLine& l : lines )
    {
        if( l.indent != 0 || !startsWithWord( l.text, ident ) )
        {
            continue;
        }
        std::string_view rest = shellword::trimView( l.text.substr( ident.size() ) );
        rest = rest.starts_with( ':' ) ? rest.substr( std::min( rest.find( '=' ), rest.size() ) ) : rest;   // past an annotation
        if( !rest.starts_with( '=' ) || rest.starts_with( "==" ) || !literalDisplay( shellword::trimView( rest.substr( 1 ) ) ) )
        {
            return false;
        }
        ++assigned;
    }
    return assigned == 1;
}

// is the whole-word occurrence of a name at src[at, end) a READ: `in NAME`, or `NAME[...]` not followed by an assignment (`=`, `+=`, …)
// and not after `del`; or the line-initial module-scope assignment assignedOnceAsDisplay already read?
inline bool useIsRead( std::string_view src, std::size_t at, std::size_t end )
{
    if( at == 0 || src[ at - 1 ] == '\n' )
    {
        return true;
    }
    const std::string_view before = shellword::trimView( src.substr( 0, at ) );
    const auto             endsWithWord = [ & ]( std::string_view w )
    {
        return before.ends_with( w ) && ( before.size() == w.size() || !namesplit::isIdentChar( before[ before.size() - w.size() - 1 ] ) );
    };
    if( endsWithWord( "in" ) )
    {
        return true;
    }
    const std::size_t close = end < src.size() && src[ end ] == '[' ? src.find( ']', end ) : std::string_view::npos;
    if( close == std::string_view::npos || endsWithWord( "del" ) )
    {
        return false;
    }
    const std::string_view after = shellword::trimView( src.substr( close + 1, 3 ) );
    const std::size_t      eq    = after.find( '=' );
    return eq == std::string_view::npos || ( eq + 1 < after.size() && after[ eq + 1 ] == '=' ) || ( eq > 0 && ( after[ eq - 1 ] == '=' || after[ eq - 1 ] == '!' ) );
}

// is `ident` a module-scope constant display of plain string literals that the file never writes again? Its one module-scope assignment
// is a literalDisplay (assignedOnceAsDisplay), and every other whole-word occurrence of the identifier is a read (useIsRead): a method call
// (`CONST.update(...)`), `del`, `global`, an item assignment or a second assignment is not.
inline bool constLiteralContainer( std::string_view src, const std::vector<LogicalLine>& lines, std::string_view ident )
{
    if( !assignedOnceAsDisplay( lines, ident ) )
    {
        return false;
    }
    std::size_t uses = 0;
    for( std::size_t at = src.find( ident ); at != std::string_view::npos; at = src.find( ident, at + 1 ) )
    {
        const std::size_t end = at + ident.size();
        if( ( at > 0 && namesplit::isIdentChar( src[ at - 1 ] ) ) || ( end < src.size() && namesplit::isIdentChar( src[ end ] ) ) )
        {
            continue;   // part of a longer identifier
        }
        if( !useIsRead( src, at, end ) )
        {
            return false;
        }
        ++uses;
    }
    return uses > 1;
}

// is the condition of `if <cond>:` / `elif <cond>:` a NAME TEST of parameter `param`: `param == "lit"`, `"lit" == param`,
// `param in CONST` (constLiteralContainer) or `param in <literal display>`?
inline bool nameTest( std::string_view src, const std::vector<LogicalLine>& lines, std::string_view header, std::string_view param )
{
    std::string_view cond = header;
    for( std::string_view kw : { std::string_view( "if" ), std::string_view( "elif" ) } )
    {
        if( startsWithWord( cond, kw ) )
        {
            cond.remove_prefix( kw.size() );
            break;
        }
    }
    if( !cond.ends_with( ':' ) )
    {
        return false;
    }
    cond = shellword::trimView( cond.substr( 0, cond.size() - 1 ) );
    if( const std::size_t eq = cond.find( "==" ); eq != std::string_view::npos )
    {
        const std::string_view lhs = shellword::trimView( cond.substr( 0, eq ) );
        const std::string_view rhs = shellword::trimView( cond.substr( eq + 2 ) );
        return ( lhs == param && plainStringLiteral( rhs ) ) || ( rhs == param && plainStringLiteral( lhs ) );
    }
    if( !startsWithWord( cond, param ) )
    {
        return false;
    }
    std::string_view rest = shellword::trimView( cond.substr( param.size() ) );
    if( !startsWithWord( rest, "in" ) )
    {
        return false;
    }
    rest = shellword::trimView( rest.substr( 2 ) );
    if( literalDisplay( rest ) )
    {
        return true;
    }
    for( char c : rest )
    {
        if( !namesplit::isIdentChar( c ) )
        {
            return false;
        }
    }
    return !rest.empty() && namesplit::isIdentStart( rest.front() ) && constLiteralContainer( src, lines, rest );
}

// the end of the block that opens after header line `h`: the first line past it indented no deeper than h
inline std::size_t blockEnd( const std::vector<LogicalLine>& lines, std::size_t h, std::size_t end )
{
    std::size_t e = h + 1;
    while( e < end && lines[ e ].indent > lines[ h ].indent ) { ++e; }
    return e;
}

struct GetattrBody
{
    std::string_view                src;
    const std::vector<LogicalLine>& lines;
    std::string_view                param;

    // does any line of block [b, e) rebind the parameter (`name = name.lower()`, `name += …`, `a, name = …`, a walrus, a `for` / `as` /
    // `del` / `global` target)? A name test then reads the new value, which the file's spelling of x no longer bounds.
    bool rebindsParam( std::size_t b, std::size_t e ) const
    {
        for( std::size_t i = b; i < e; ++i )
        {
            const std::string_view t = lines[ i ].text;
            if( !hasIdentWord( t, param ) )
            {
                continue;
            }
            if( t.find( ":=" ) != std::string_view::npos || startsWithWord( t, "for" ) || startsWithWord( t, "del" ) || startsWithWord( t, "global" )
                || startsWithWord( t, "nonlocal" ) || t.find( " as " ) != std::string_view::npos )
            {
                return true;
            }
            for( std::size_t at = t.find( '=' ); at != std::string_view::npos; at = t.find( '=', at + 1 ) )
            {
                const char prev = at > 0 ? t[ at - 1 ] : ' ';
                const char next = at + 1 < t.size() ? t[ at + 1 ] : ' ';
                if( next == '=' || prev == '=' || prev == '!' || prev == '<' || prev == '>' )
                {
                    ++at;   // a comparison (`==`, `!=`, `<=`, `>=`), never an assignment
                    continue;
                }
                if( hasIdentWord( t.substr( 0, at ), param ) )
                {
                    return true;   // `name = …`, `name += …`, `a, name = …` (and, conservatively, `d[name] = …`)
                }
                break;
            }
        }
        return false;
    }

    // does any line of block [b, e) say `yield`? The hook is then a generator: calling it returns a generator object for EVERY name
    // and never raises, whatever its body tests.
    bool yields( std::size_t b, std::size_t e ) const
    {
        return std::any_of( lines.begin() + std::ptrdiff_t( b ), lines.begin() + std::ptrdiff_t( e ),
                            []( const LogicalLine& l ) { return hasIdentWord( l.text, "yield" ); } );
    }

    // does block [b, e) return (or yield, or define a nested def or class) anywhere outside an `if` / `elif` name test?
    bool unguardedReturn( std::size_t b, std::size_t e ) const
    {
        for( std::size_t i = b; i < e; )
        {
            const std::string_view t    = lines[ i ].text;
            const std::size_t      next = blockEnd( lines, i, e );
            const bool             header = t.ends_with( ':' ) && next > i + 1;
            if( ( startsWithWord( t, "if" ) || startsWithWord( t, "elif" ) ) && header && nameTest( src, lines, t, param ) )
            {
                i = next;   // runs only for a name the file spells: never for x (check 2)
                continue;
            }
            if( startsWithWord( t, "return" ) || startsWithWord( t, "yield" ) || startsWithWord( t, "def" ) || startsWithWord( t, "async" )
                || startsWithWord( t, "class" ) || startsWithWord( t, "lambda" ) || ( !header && t.find( ':' ) != std::string_view::npos
                                                                                       && ( hasIdentWord( t, "return" ) || hasIdentWord( t, "yield" ) ) ) )
            {
                return true;   // also a one-line compound statement (`if c: return x`)
            }
            if( header && unguardedReturn( i + 1, next ) )
            {
                return true;
            }
            i = header ? next : i + 1;
        }
        return false;
    }

    // does the path that skips every name test end block [b, e) in `raise AttributeError`? Its last statement is that raise, or the
    // `else:` of an if / elif chain whose every test is a name test and whose own block ends that way.
    bool endsInAttributeError( std::size_t b, std::size_t e ) const
    {
        if( b >= e )
        {
            return false;
        }
        const std::size_t indent = lines[ b ].indent;
        std::size_t       last   = e;
        for( std::size_t i = b; i < e; ++i )
        {
            last = lines[ i ].indent == indent ? i : last;
        }
        const std::string_view t = lines[ last ].text;
        if( startsWithWord( t, "raise" ) )
        {
            return shellword::trimView( t.substr( 5 ) ).starts_with( "AttributeError" )
                && !namesplit::isIdentChar( shellword::trimView( t.substr( 5 ) ).substr( 14 ).empty() ? ' ' : shellword::trimView( t.substr( 5 ) )[ 14 ] );
        }
        if( t != "else:" )
        {
            return false;
        }
        for( std::size_t i = last; i-- > b; )
        {
            if( lines[ i ].indent != indent )
            {
                continue;
            }
            const std::string_view h = lines[ i ].text;
            if( !nameTest( src, lines, h, param ) )
            {
                return false;
            }
            if( startsWithWord( h, "if" ) )
            {
                return endsInAttributeError( last + 1, e );
            }
        }
        return false;
    }
};

// does the file name `AttributeError` on a line that is not a `raise` or an `except` clause (`AttributeError = RuntimeError`, an
// import, `except E as AttributeError`)? The hook's `raise AttributeError` may then raise something else, which the import system
// does not turn into a submodule load.
inline bool namesAttributeErrorOutsideRaise( const std::vector<LogicalLine>& lines )
{
    return std::any_of( lines.begin(), lines.end(), []( const LogicalLine& l )
    {
        if( !hasIdentWord( l.text, "AttributeError" ) )
        {
            return false;
        }
        const std::size_t as = l.text.rfind( " as " );
        return startsWithWord( l.text, "except" ) ? as != std::string_view::npos && hasIdentWord( l.text.substr( as ), "AttributeError" )
                                                  : !startsWithWord( l.text, "raise" );
    } );
}

// does a line other than a `def __getattr__` header bind `__getattr__` (an assignment, `globals()["__getattr__"] = …`, an import,
// `del`, `global`, a `for` / `as` target)? The hook the reader follows may then not be the one Python calls.
inline bool rebindsHookElsewhere( std::string_view src, const std::vector<LogicalLine>& lines )
{
    const GetattrBody hook{ src, lines, "__getattr__" };
    for( std::size_t i = 0; i < lines.size(); ++i )
    {
        const std::string_view t = lines[ i ].text;
        if( startsWithWord( t, "def" ) || !hasIdentWord( t, "__getattr__" ) )
        {
            continue;
        }
        if( startsWithWord( t, "import" ) || startsWithWord( t, "from" ) || hook.rebindsParam( i, i + 1 ) )
        {
            return true;
        }
    }
    return false;
}

// may the module `__getattr__` of the package whose __init__.py text is `src` answer `member` (see the file comment)? True unless proven not.
inline bool pythonGetattrMayAnswer( std::string_view src, std::string_view member )
{
    if( member.empty() || hasIdentWord( src, member ) )
    {
        return true;   // check 2: a name test, a re-export, a MODULE_ATTRS key or a comment may name it
    }
    const std::vector<LogicalLine> lines = logicalLines( src );
    if( namesAttributeErrorOutsideRaise( lines ) || rebindsHookElsewhere( src, lines ) )
    {
        return true;
    }
    bool                           any   = false;
    for( std::size_t i = 0; i < lines.size(); ++i )
    {
        std::string_view t = lines[ i ].text;
        if( !startsWithWord( t, "def" ) || !hasIdentWord( t.substr( 0, t.find( '(' ) ), "__getattr__" ) )
        {
            continue;
        }
        any = true;
        const std::size_t open = t.find( '(' );
        std::size_t       p    = open == std::string_view::npos ? t.size() : open + 1;
        while( p < t.size() && ( t[ p ] == ' ' || t[ p ] == '\t' || t[ p ] == '\n' ) ) { ++p; }
        std::size_t q = p;
        while( q < t.size() && namesplit::isIdentChar( t[ q ] ) ) { ++q; }
        const std::size_t end = blockEnd( lines, i, lines.size() );
        if( q == p || !t.ends_with( ':' ) || end == i + 1 )
        {
            return true;   // no parameter read, or a one-line def: not followed
        }
        const GetattrBody body{ src, lines, t.substr( p, q - p ) };
        if( body.yields( i + 1, end ) || body.rebindsParam( i + 1, end ) || body.unguardedReturn( i + 1, end ) || !body.endsInAttributeError( i + 1, end ) )
        {
            return true;
        }
    }
    return !any;
}

}   // namespace pygetattr

}   // namespace rw
