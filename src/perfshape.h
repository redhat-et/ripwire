// perfshape.h — the text predicates behind --quality-delta's `perf-shape` kind (the fifteenth).
//
// perf-shape is a HINT kind: a row says the change added a shape that costs at run time or at upgrade time, inside a
// symbol the change touched. It never gates and is never a verdict (qdkind_perfshape.h perfshape_kind::judge). Each row names its
// rule in rule=. The rules are principles with per-language shape tables, not a C++ rule with ports:
//
//   deprecated-call — a call the change ADDED to an in-repo symbol whose own declaration is marked deprecated.
//                     Shipped here, every language with a marker row below.
//   (later, in kPerfRuleNames' reserved order: alloc-in-loop, node-container, double-lookup — see the lane report.)
//
// This header answers one question for deprecated-call: is THIS definition marked deprecated? The marker is read from
// the definition's own signature span and from the attribute / decorator / doc-comment lines directly above it — never
// from a body comment, never from another symbol's lines.
//
// STATED FLOORS (the row count is a floor, never a total):
//   - the marker must sit on a definition ripwire indexes. A C/C++ prototype marked in a header whose definition in
//     the .cpp is unmarked is not seen.
//   - a callee is matched by NAME: a name with one marked and one unmarked definition is skipped, never guessed. When
//     every marked definition of a name is a free function, a call written on a receiver counts only if the receiver's
//     root is a name the caller's file imports. A deprecated METHOD is still bound by name alone: a same-named method
//     of a type defined outside the tree reads as a call to it.
//   - a marker inside a double-quoted string is not a marker; a one-line declaration directly above (ending `;`, `{`
//     or `}`) is never read as the next definition's lead-in.
//   - Python's `warnings.warn( ..., DeprecationWarning )` counts only as a statement at the body's own indentation
//     (a warn under an `if` deprecates an argument or a path, not the function).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "infra/namesplit.h"   // isIdentChar — the ONE ASCII identifier-byte test
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

namespace rw::perfshape
{

// The rule names, in the order their counts are packed (one saturating byte each, low byte first) in
// Snapshot::perfShapeBySym. Appending a rule keeps every stored value readable; reordering does not.
inline constexpr std::array<std::string_view, 1> kPerfRuleNames = { { "deprecated-call" } };
inline constexpr std::size_t kMaxPerfRules = 4;   // a u32 holds four byte counters
static_assert( kPerfRuleNames.size() <= kMaxPerfRules, "one byte per rule in a u32" );

inline constexpr std::uint32_t perfRuleCount( std::uint32_t packed, std::size_t ruleIndex ) noexcept
{
    return ( packed >> ( 8u * std::uint32_t( ruleIndex ) ) ) & 0xFFu;
}

// Add one hit of `ruleIndex`, saturating at 255 (a symbol past that many is beyond any reading of the count).
inline constexpr std::uint32_t perfRuleBump( std::uint32_t packed, std::size_t ruleIndex ) noexcept
{
    return perfRuleCount( packed, ruleIndex ) >= 0xFFu ? packed : packed + ( 1u << ( 8u * std::uint32_t( ruleIndex ) ) );
}

// The deprecation markers, compared against text with every space and tab removed (so `__attribute__ (( deprecated`
// and `@available( *, deprecated` match one spelling each). Case-sensitive: `@Deprecated` (Java, Kotlin, Scala, Dart,
// PHP 8 `#[Deprecated`) and `@deprecated` (JSDoc, Javadoc, Doxygen, Python's decorator, PHPDoc) are two rows.
inline constexpr std::string_view kDeprecationMarkers[] = {
    "[[deprecated",                 // C++14, C23
    "__attribute__((deprecated",    // GNU C/C++/ObjC
    "__attribute__((__deprecated__",
    "__declspec(deprecated",        // MSVC
    ")__deprecated",                // Apple's macro after the parameter list: `void f() __deprecated;` (never a name holding it)
    "__deprecated_msg(",
    "DEPRECATED_ATTRIBUTE",         // ObjC
    "@Deprecated",                  // Java, Kotlin, Scala, Dart, Groovy
    "@deprecated",                  // JSDoc / Javadoc / Doxygen / PHPDoc tag, Python `@deprecated` (PEP 702), Dart
    "\\deprecated",                 // Doxygen's backslash form
    "#[deprecated",                 // Rust
    "#[Deprecated",                 // PHP 8.4
    "[Obsolete",                    // C#, F#, VB
    "[System.Obsolete",
    "@available(*,deprecated",      // Swift
    "@Deprecated(",                 // Kotlin with a message (covered by the bare row; kept for the reader)
    "//Deprecated:",                // Go: the `// Deprecated:` doc paragraph gopls and staticcheck read
    "@deprecated(",                 // Elixir `@deprecated "..."` is covered by the bare row; Dart's call form too
    "{-#DEPRECATED",                // Haskell
    "^:deprecated",                 // Clojure metadata
    "--@deprecated",                // Lua LS
};

inline bool hasDeprecationMarker( std::string_view text )
{
    if( text.find( "eprecat" ) == std::string_view::npos && text.find( "Obsolete" ) == std::string_view::npos
        && text.find( "DEPRECAT" ) == std::string_view::npos )
    {
        return false;   // the cheap reject: every marker row holds one of these three
    }
    // dense = the text without spaces and tabs and without the CONTENTS of double-quoted strings (a string ends at its
    // line's end at the latest): `msg = "@deprecated"` is a default value, not a marker, and every marker row is code.
    std::string dense;
    dense.reserve( text.size() );
    bool inString = false;
    for( std::size_t i = 0; i < text.size(); ++i )
    {
        const char c = text[i];
        if( c == '\n' )
        {
            inString = false;
        }
        else if( inString )
        {
            if( c == '\\' )
            {
                ++i;   // an escaped byte never closes the string
            }
            else if( c == '"' )
            {
                inString = false;
                dense.push_back( c );
            }
            continue;
        }
        else if( c == '"' )
        {
            inString = true;
        }
        if( c != ' ' && c != '\t' )
        {
            dense.push_back( c );
        }
    }
    for( const std::string_view marker : kDeprecationMarkers )
    {
        if( dense.find( marker ) != std::string::npos )
        {
            return true;
        }
    }
    // Swift's long form: `@available( iOS, deprecated: 13.0 )` — an @available whose own argument list names deprecated
    const std::size_t avail = dense.find( "@available(" );
    if( avail != std::string::npos )
    {
        const std::size_t close = dense.find( ')', avail );
        const std::size_t dep   = dense.find( "deprecated", avail );
        return dep != std::string::npos && ( close == std::string::npos || dep < close );
    }
    return false;
}

// True when a line (already left-trimmed, no trailing blanks) can belong to the lead-in of the declaration below it: a
// comment line, or a line that is ONLY attributes / annotations / decorators / a template header. A line that itself
// ends a declaration or opens a body (`;`, `{`, `}`) is another symbol's line — `[[deprecated]] int old( int );` directly
// above an unmarked definition marks nothing below it. (A one-line expression-bodied declaration that ends in none of
// those, Kotlin's `@Deprecated("x") fun a() = b()`, is still read as a lead-in: a stated floor.)
inline bool isLeadInLine( std::string_view line ) noexcept
{
    static constexpr std::string_view kCommentStarts[] = { "//", "/*", "*", "--", "{-" };
    for( const std::string_view start : kCommentStarts )
    {
        if( line.starts_with( start ) )
        {
            return true;
        }
    }
    static constexpr std::string_view kAttributeStarts[] = { "@", "#[", "[", "template", "__attribute__", "__declspec", "^" };
    for( const std::string_view start : kAttributeStarts )
    {
        if( line.starts_with( start ) )
        {
            return !line.empty() && line.back() != ';' && line.back() != '{' && line.back() != '}';
        }
    }
    return false;
}

// The lead-in lines directly above byte `sigStart`: walks up line by line while isLeadInLine holds. Returns the span's
// first byte (== the start of sigStart's own line when nothing leads in).
inline std::size_t leadInStart( std::string_view src, std::size_t sigStart ) noexcept
{
    if( sigStart > src.size() )
    {
        return src.size();
    }
    std::size_t lineStart = sigStart == 0 ? std::string_view::npos : src.rfind( '\n', sigStart - 1 );
    lineStart = lineStart == std::string_view::npos ? 0 : lineStart + 1;
    std::size_t first = lineStart;
    while( first > 0 )
    {
        const std::size_t prevEnd   = first - 1;   // the '\n' that ends the line above
        std::size_t       prevStart = prevEnd == 0 ? std::string_view::npos : src.rfind( '\n', prevEnd - 1 );
        prevStart = prevStart == std::string_view::npos ? 0 : prevStart + 1;
        const std::string_view line = src.substr( prevStart, prevEnd - prevStart );
        const std::size_t      text = line.find_first_not_of( " \t\r" );
        const std::size_t      last = line.find_last_not_of( " \t\r" );
        if( text == std::string_view::npos || !isLeadInLine( line.substr( text, last - text + 1 ) ) )
        {
            break;
        }
        first = prevStart;
    }
    return first;
}

// Python only: a `warnings.warn( ..., DeprecationWarning )` (or PendingDeprecationWarning) statement written at the
// body's OWN indentation — the indentation of the body's first statement. `src` is the file and [bodyStart, defEnd) the
// body: the scan starts at the first whole line at or after bodyStart (bodyStart's own line when only blanks precede it
// there — ingest ends a Python signature at the first statement, not at the colon). A line inside a triple-quoted
// string, or one that opens one (a docstring showing the old usage), is text, not a statement. The warn must be among
// the body's LEADING statements: only a docstring, comments and imports may precede it. A function that does work first
// and warns later (gettext's _as_int2: `try: return index( n )`, then a warn about a non-integer argument) is not marked.
inline bool pythonBodyWarnsDeprecated( std::string_view src, std::size_t bodyStart, std::size_t defEnd )
{
    if( bodyStart >= defEnd || defEnd > src.size() || src.substr( bodyStart, defEnd - bodyStart ).find( "DeprecationWarning" ) == std::string_view::npos )
    {
        return false;
    }
    const std::size_t prevNewline = bodyStart == 0 ? std::string_view::npos : src.rfind( '\n', bodyStart - 1 );
    const std::size_t ownLine     = prevNewline == std::string_view::npos ? 0 : prevNewline + 1;
    const bool        ownLineIsBody = src.substr( ownLine, bodyStart - ownLine ).find_first_not_of( " \t" ) == std::string_view::npos;
    std::size_t lineStart = ownLine;
    if( !ownLineIsBody )
    {
        const std::size_t next = src.find( '\n', bodyStart );
        lineStart = next == std::string_view::npos ? defEnd : next + 1;
    }
    std::size_t bodyIndent = std::string_view::npos;
    bool        inWarn     = false;   // inside a wrapped warnings.warn statement at body indentation
    bool        inTriple   = false;   // inside a triple-quoted string that an earlier line opened
    const auto tripleCount = []( std::string_view line )
    {
        std::size_t count = 0;
        for( const std::string_view quote : { std::string_view( "\"\"\"" ), std::string_view( "'''" ) } )
        {
            for( std::size_t at = line.find( quote ); at != std::string_view::npos; at = line.find( quote, at + 3 ) )
            {
                ++count;
            }
        }
        return count;
    };
    while( lineStart < defEnd )
    {
        const std::size_t      newline = src.find( '\n', lineStart );
        const std::size_t      lineEnd = ( newline == std::string_view::npos || newline > defEnd ) ? defEnd : newline;
        const std::string_view line    = src.substr( lineStart, lineEnd - lineStart );
        const std::size_t      indent  = line.find_first_not_of( " \t\r" );
        const bool wasInTriple = inTriple;
        const std::size_t triples = tripleCount( line );
        inTriple = ( triples % 2 == 1 ) ? !inTriple : inTriple;
        if( wasInTriple || triples != 0 )
        {
            if( indent != std::string_view::npos && bodyIndent == std::string_view::npos )
            {
                bodyIndent = indent;   // a docstring's opening line still sets the body's indentation
            }
            inWarn = false;
        }
        else if( indent != std::string_view::npos && line[indent] != '#' )
        {
            if( bodyIndent == std::string_view::npos )
            {
                bodyIndent = indent;
            }
            if( indent <= bodyIndent )
            {
                const std::string_view stmt = line.substr( indent );
                inWarn = indent == bodyIndent && stmt.starts_with( "warnings.warn" );
                if( !inWarn && !stmt.starts_with( "import " ) && !stmt.starts_with( "from " ) )
                {
                    return false;   // real work runs first: a later warn is about an argument or a path, not the function
                }
            }
            if( inWarn && line.find( "DeprecationWarning" ) != std::string_view::npos )
            {
                return true;
            }
        }
        lineStart = lineEnd + 1;
    }
    return false;
}

// Is the definition named `name`, whose signature is [sigStart, sigEnd) and whose whole span ends at defEnd, marked
// deprecated? The marker must sit where a marker of the DEFINITION sits: in the lead-in lines, in the signature before the
// name (`[[deprecated]] int f(`, `@Deprecated fun f(`), or after the parameter list's last `)` (`void f() __deprecated`).
// The parameter list itself is not read: `f( info: { /** @deprecated unused */ inputs?: string[] } )` deprecates a
// parameter, not f. A signature that does not spell the name (an operator, a constructor keyword) is read up to its
// first `(`. `isPython` adds the body-warn reading. Spans past the file are "not marked" (a stale span proves nothing).
inline bool defMarkedDeprecated( std::string_view src, std::string_view name, std::size_t sigStart, std::size_t sigEnd, std::size_t defEnd, bool isPython )
{
    if( sigStart > sigEnd || sigEnd > defEnd || defEnd > src.size() )
    {
        return false;
    }
    const std::string_view sig    = src.substr( sigStart, sigEnd - sigStart );
    std::size_t            nameAt = name.empty() ? std::string_view::npos : sig.find( name );
    if( nameAt == std::string_view::npos )
    {
        nameAt = sig.find( '(' );
    }
    const std::size_t prefixEnd = nameAt == std::string_view::npos ? sig.size() : nameAt;
    const std::size_t from      = leadInStart( src, sigStart );
    if( hasDeprecationMarker( src.substr( from, sigStart + prefixEnd - from ) ) )
    {
        return true;
    }
    const std::size_t lastClose = sig.rfind( ')' );
    if( lastClose != std::string_view::npos && lastClose >= prefixEnd && hasDeprecationMarker( sig.substr( lastClose ) ) )
    {
        return true;
    }
    return isPython && pythonBodyWarnsDeprecated( src, sigEnd, defEnd );
}

// ── the call site's receiver ───────────────────────────────────────────────────────────────────────────────
// A call is bound to a deprecated name by NAME. When every marked definition of that name is a FREE function, a call
// written on a receiver (`n.to_bytes( 4 )`) is a method of some other type — on cpython 22 of 50 sampled hits were
// int.to_bytes read as the deprecated urllib.parse.to_bytes — unless the receiver is a module or package the caller's
// file imports (`urllib.parse.splitquery( x )`, Go's `httpclient.UserAgentString()`).
enum class CallReceiver : unsigned char { None, Imported, Other };

inline bool isIdentByte( char c ) noexcept
{
    return namesplit::isIdentChar( c ) || c == '$';   // the house ASCII identifier byte, plus JS/PHP's `$`
}

// True when a line of `src` that reads as an import (import / from / use / require / a Go import-block path) names `root`
// as a whole word, or as the last segment of a quoted path.
inline bool fileImportsName( std::string_view src, std::string_view root )
{
    if( root.empty() )
    {
        return false;
    }
    for( std::size_t at = src.find( root ); at != std::string_view::npos; at = src.find( root, at + 1 ) )
    {
        const std::size_t end = at + root.size();
        if( ( at > 0 && isIdentByte( src[at - 1] ) ) || ( end < src.size() && isIdentByte( src[end] ) ) )
        {
            continue;
        }
        const std::size_t prevNewline = at == 0 ? std::string_view::npos : src.rfind( '\n', at - 1 );
        const std::size_t lineStart   = prevNewline == std::string_view::npos ? 0 : prevNewline + 1;
        const std::size_t newline     = src.find( '\n', at );
        const std::string_view whole  = src.substr( lineStart, ( newline == std::string_view::npos ? src.size() : newline ) - lineStart );
        const std::size_t text        = whole.find_first_not_of( " \t" );
        const std::string_view line   = text == std::string_view::npos ? std::string_view() : whole.substr( text );
        const bool importWord = line.starts_with( "import " ) || line.starts_with( "from " ) || line.starts_with( "use " )
                             || line.find( "require(" ) != std::string_view::npos || line.find( " import " ) != std::string_view::npos;
        const bool quotedTail = end < src.size() && src[end] == '"' && at > 0 && ( src[at - 1] == '/' || src[at - 1] == '"' );   // "a/b/root"
        const bool goAlias    = text != std::string_view::npos && at == lineStart + text && end + 1 < src.size() && src[end] == ' ' && src[end + 1] == '"';
        if( importWord || quotedTail || goAlias )
        {
            return true;
        }
    }
    return false;
}

// One past the last byte before `at` that is no blank: 0 when there is none.
inline std::size_t endBeforeBlanks( std::string_view src, std::size_t at )
{
    while( at > 0 && ( src[at - 1] == ' ' || src[at - 1] == '\t' || src[at - 1] == '\n' || src[at - 1] == '\r' ) )
    {
        --at;
    }
    return at;
}

// A name written as a literal key, `table["old"]( x )` (#375), has a quote on both sides and `[` before the first: one past the
// receiver in front of that bracket. npos for a name written any other way.
inline std::size_t keyedReceiverEnd( std::string_view src, std::size_t hit, std::size_t nameEnd )
{
    const char quote = hit > 0 ? src[hit - 1] : '\0';
    if( ( quote != '"' && quote != '\'' && quote != '`' ) || nameEnd >= src.size() || src[nameEnd] != quote )
    {
        return std::string_view::npos;
    }
    const std::size_t bracketEnd = endBeforeBlanks( src, hit - 1 );
    if( bracketEnd == 0 || src[bracketEnd - 1] != '[' )
    {
        return std::string_view::npos;
    }
    const std::size_t end = endBeforeBlanks( src, bracketEnd - 1 );
    return end > 1 && src[end - 1] == '.' && src[end - 2] == '?' ? end - 1 : end;   // `table?.["old"]( x )`: the '?' goes below
}

// The receiver of the call to `name` written in [at, limit): `at` is the reference's own offset and `limit` the end of
// the calling definition. A call whose name is not found there reads as None — kept, never dropped.
inline CallReceiver receiverOfCall( std::string_view src, std::size_t at, std::size_t limit, std::string_view name )
{
    limit = limit > src.size() ? src.size() : limit;
    if( at >= limit || name.empty() )
    {
        return CallReceiver::None;
    }
    const std::string_view window = src.substr( at, limit - at );
    std::size_t            hit    = std::string_view::npos;
    for( std::size_t pos = window.find( name ); pos != std::string_view::npos; pos = window.find( name, pos + 1 ) )
    {
        const std::size_t absolute = at + pos;
        const std::size_t end      = absolute + name.size();
        if( ( absolute == 0 || !isIdentByte( src[absolute - 1] ) ) && ( end >= src.size() || !isIdentByte( src[end] ) ) )
        {
            hit = absolute;
            break;
        }
    }
    if( hit == std::string_view::npos || hit == 0 )
    {
        return CallReceiver::None;
    }
    const std::size_t before = endBeforeBlanks( src, hit );   // one past the byte being read
    const std::size_t keyed  = keyedReceiverEnd( src, hit, hit + name.size() );
    const bool        dot    = before > 0 && src[before - 1] == '.';
    const bool        arrow  = before > 1 && src[before - 1] == '>' && src[before - 2] == '-';
    if( !dot && !arrow && keyed == std::string_view::npos )
    {
        return CallReceiver::None;   // bare, or `::`-qualified: a scope, not a value
    }
    if( arrow )
    {
        return CallReceiver::Other;   // a pointer is never a module
    }
    std::size_t chainEnd = dot ? before - 1 : keyed;   // the '.', or the '['
    if( chainEnd > 0 && ( src[chainEnd - 1] == '?' || src[chainEnd - 1] == '!' ) )
    {
        --chainEnd;
    }
    std::size_t chainStart = chainEnd;
    while( chainStart > 0 && ( isIdentByte( src[chainStart - 1] ) || src[chainStart - 1] == '.' ) )
    {
        --chainStart;
    }
    const std::string_view chain = src.substr( chainStart, chainEnd - chainStart );
    if( chain.empty() || chain.front() == '.' || strkern::isAsciiDigit( chain.front() ) )
    {
        return CallReceiver::Other;   // `f( x ).name`, `a[ i ].name`, `( 0 ).name`: an expression's value
    }
    return fileImportsName( src, chain.substr( 0, chain.find( '.' ) ) ) ? CallReceiver::Imported : CallReceiver::Other;
}

}   // namespace rw::perfshape
