#pragma once

// namesplit.h — the ONE balanced-trailing-group scanner for qualified/templated NAME strings.
//
// WHY THIS EXISTS (H4, W1 verdict). Two unrelated surfaces
// need to strip a trailing balanced `<…>` (or `(…)`) group off a name spelling:
//   * tracelocus.h — a demangled stack frame (`make<Foo,Bar>(int) const` → `make`) before the symbol lookup.
//   * ingest.cpp   — the C++ qualified-call re-split, where the scope half of `numeric_limits<std::size_t>::max`
//                    must lose its template arguments before `immediateScope()` takes its last `::` segment
//                    (otherwise the qualifier extracts as the garbage `size_t>` and the canonical tier misses).
// ingest.cpp cannot include tracelocus.h (that header pulls graph.h + serialize.h — the whole model), so the
// scanner lives here, in a leaf header whose only dependency is Diagnostics.h. Duplicating it was the
// alternative and is exactly the clone class `--quality-delta` flags.
//
// tracelocus.h keeps its `tracelocus_detail::stripTrailingGroup` / `stripTemplateArgs` spellings via
// using-declarations, so every existing call site and its gates stay BYTE-IDENTICAL — this hoist moved code,
// it did not change behaviour.

#include "Diagnostics.h" // ASSUME — the depth invariant below
#include "strkern.h"     // isAsciiAlnum / isAsciiAlpha — the byte classes isIdentChar / isIdentStart are built on

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace rw
{
namespace namesplit
{

// ---- the ONE ASCII identifier-character pair ----
// Same reason as the scanner below: several leaf surfaces need "is this byte part of an identifier" and
// each one that spells it itself is a clone --quality-delta correctly flags (mention.h's isIdentChar and
// pattern.h's metavariable scanner were the two that collided). Deliberately ASCII-only: every caller is
// scanning a NAME SPELLING it produced or a pattern the user typed, not arbitrary Unicode source.
// The byte classes underneath are strkern's (section 2b); this pair is the identifier layer on top of them, and the one
// definition every per-file isIdent/isWord copy forwards to.
inline constexpr bool isIdentChar( char c ) noexcept { return strkern::isAsciiAlnum( c ) || c == '_'; }

// ...and the same minus the digits: what may START an identifier.
inline constexpr bool isIdentStart( char c ) noexcept { return strkern::isAsciiAlpha( c ) || c == '_'; }

// The ONE "is this whole spelling an ASCII identifier" test: a start byte, then identifier bytes (a Go type name, a parameter).
inline bool isIdentifier( std::string_view s ) noexcept
{
    return !s.empty() && isIdentStart( s.front() ) && std::ranges::find_if_not( s, &isIdentChar ) == s.end();
}

// True when `s` starts with an ASCII identifier start (`[A-Za-z_]`) and every remaining byte is an ASCII
// identifier byte (`isIdentChar`), one of `extraChars` (e.g. `".-"` for config keys in skillscan.h, `".:-"`
// for shell function names in shstatus.h), or — when `allowNonAscii` is true — a non-ASCII byte (`>= 0x80`,
// matching Python's `\w` in shstatus.h::Parser::isFuncName). Shared so the two do not duplicate the
// start-and-tail check (--quality-delta's duplication kind).
inline bool isIdentWithExtra( std::string_view s, std::string_view extraChars, bool allowNonAscii = false ) noexcept
{
    if( s.empty() || !isIdentStart( s.front() ) )
    {
        return false;
    }
    return std::all_of( s.begin() + 1, s.end(), [extraChars, allowNonAscii]( char c ) noexcept
                        { return isIdentChar( c ) || ( allowNonAscii && static_cast<unsigned char>( c ) >= 0x80 ) || extraChars.find( c ) != std::string_view::npos; } );
}

// The ONE "is this word spelled like an identifier" test: an interior underscore (snake_case, SCREAMING_CASE —
// an '_' past the first byte with at least one byte after it) or a lower-to-upper step (camelCase, PascalCase
// compounds). Plain English words fail both, which is what lets a caller treat a match as the writer's intent to
// name code rather than a coincidence of vocabulary. Shared by the --for route chooser (lexical.h chooseForRanker)
// and the named-identifier mention anchor (mention.h) so the two can never disagree about what counts.
inline bool hasIdentifierShape( std::string_view w ) noexcept
{
    for( std::size_t k = 1; k < w.size(); ++k )
    {
        const char c = w[k];
        if( strkern::isAsciiUpper( c ) && strkern::isAsciiLower( w[k - 1] ) )
        {
            return true;
        }
        if( c == '_' && k + 1 < w.size() )
        {
            return true;
        }
    }
    return false;
}

// rv-test-gate-tsjs: the ONE "find `word` in `text`, bounded on both sides by a byte `isWordByte` says NO
// to" scan — planlint.h::containsWholeWord and jsrunner.h::detail::matchesWord both needed exactly this
// walk (--quality-delta's duplication kind found the pair), over two DIFFERENT boundary predicates
// (identifier bytes only, vs. identifier bytes plus '-' for a hyphenated CLI/npm token like
// "jest-report-cleaner.js", which the two callers genuinely disagree about) — the WALK is shared, the
// predicate stays each caller's own, the same shape src/infra/dirwalk.h already uses for its own pair.
template<class IsWordByte>
inline bool containsWordBoundedBy( std::string_view text, std::string_view word, IsWordByte isWordByte )
{
    std::size_t pos = 0;
    while( ( pos = text.find( word, pos ) ) != std::string_view::npos )
    {
        const bool leftOk = pos == 0 || !isWordByte( text[pos - 1] );
        const std::size_t end = pos + word.size();
        const bool rightOk = end >= text.size() || !isWordByte( text[end] );
        if( leftOk && rightOk )
        {
            return true;
        }
        ++pos;
    }
    return false;
}

// The ONE "every maximal run of bytes `inRun( text, i )` accepts" walk, left to right: onRun( run, from ). forroute.h's forEachWord
// (UTF-8-aware \w), shstatus.h's boundedIdents (\w bytes) and the LTR task tokens (identifier bytes) all walk it; the predicate stays
// each caller's own (it takes the position, so a multi-byte reading can look back to its lead byte).
template<class InRun, class OnRun>
inline void forEachRunOf( std::string_view text, InRun inRun, OnRun&& onRun )
{
    std::size_t i = 0;
    while( i < text.size() )
    {
        if( !inRun( text, i ) )
        {
            ++i;
            continue;
        }
        const std::size_t from = i;
        while( i < text.size() && inRun( text, i ) )
        {
            ++i;
        }
        onRun( text.substr( from, i - from ), from );
    }
}

// the head of `f` before its trailing BALANCED `open…close` group, or `f` unchanged when there is no such
// group or stripping it would eat the name itself. ONE scan for both delimiter pairs (call signatures and
// template arguments), so the two strippers below can never drift apart. Guards, in order: nothing to strip
// (`<module>`, `(int)` alone); an `->` tail; and an `operator` name whose delimiters ARE the name
// (`operator()`, `operator<`, `operator<<`).
// THE LOOP SHAPE IS LOAD-BEARING, not style. This was written as `for( std::size_t i = f.size(); i-- > 0; )`
// — the classic reverse-scan idiom — whose FINAL test decrements 0 and wraps `i` to SIZE_MAX. That wrap is a
// well-defined unsigned overflow in C++, but `-fsanitize=integer` reports it, and the G1 stack runs with
// `-fno-sanitize-recover=all`, so the process ABORTS. It only fires when the scan runs off the front, i.e.
// on an UNBALANCED trailing group — which a C++ operator name supplies routinely: a demangled frame
// `nsx::ops::operator>(S const&, S const&)` reduces to `nsx::ops::operator>`, whose trailing `>` has no
// opener. Measured before the fix: the sanitizer build aborted with exit 134 on that frame.
// The `cursor`/`index` split below cannot wrap: cursor is only decremented while it is strictly positive.
inline std::string_view stripTrailingGroup( std::string_view f, char open, char close ) noexcept
{
    if( f.empty() || f.back() != close )
    {
        return f;
    }

    std::size_t depth = 0;
    for( std::size_t cursor = f.size(); cursor > 0; )
    {
        const std::size_t i = --cursor;
        if( f[i] == close )
        {
            ++depth;
        }
        else if( f[i] == open )
        {
            ASSUME( depth > 0 ); // depth is seeded by f.back() == close
            if( --depth != 0 )
            {
                continue;
            }
            const std::string_view head = f.substr( 0, i );
            if( head.empty() || head.back() == '-' )
            {
                return f;
            }
            return head.size() >= 8 && head.substr( head.size() - 8 ) == "operator" ? f : head;
        }
    }
    return f;
}

// drop a trailing balanced `<…>` template-argument group: `make<Foo,Bar>` -> `make`.
inline std::string_view stripTemplateArgs( std::string_view f ) noexcept { return stripTrailingGroup( f, '<', '>' ); }

/// A "…" / '…' literal with backslash escapes, opened at s[openIndex]: the index of the byte that closes it (its quote), or of the
/// newline that ends its line unterminated (a scan resumes on the next line: a lone quote in broken code masks nothing past it),
/// or npos when `s` ends inside it. ingest.cpp's ObjC header sniff and quality.h's documentation line rule (a Clojure docstring).
inline std::size_t skipQuoted( std::string_view s, std::size_t openIndex, char quote ) noexcept
{
    for( std::size_t i = openIndex + 1; i < s.size(); ++i )
    {
        if( s[i] == '\\' )
        {
            ++i; // the escaped byte, a quote included
            continue;
        }
        if( s[i] == quote || s[i] == '\n' )
        {
            return i;
        }
    }
    return std::string_view::npos;
}

/// Strip exactly one matched `'...'`/`"..."` pair from `text` — the ONE quote-strip
/// ingest_relations.h::importSpecifierText (a TS/JS/Python import/require specifier) and
/// jsrunner.h::isNodeTestStringLiteral (#60's node:test import/require check) both apply to a `string`
/// node's own span text, kept once rather than duplicated in each (measured: --quality-delta's
/// duplication kind). Any other shape — no matching quote pair, an unquoted identifier, an empty span —
/// is returned unchanged.
inline std::string_view stripQuotePair( std::string_view text ) noexcept
{
    if( text.size() >= 2 && ( text.front() == '\'' || text.front() == '"' ) && text.back() == text.front() )
    {
        return text.substr( 1, text.size() - 2 );
    }
    return text;
}

// Index of the last `::` in `text` that sits at TEMPLATE-ARGUMENT DEPTH ZERO, or npos when there is none.
// Scanned in reverse (the LAST top-level separator is the one that splits name from scope), tracking `<`/`>`
// nesting so a `::` inside template arguments never splits: `tmplFn<a::B>` has NO top-level separator, while
// `numeric_limits<std::size_t>::max` has exactly one — at the `::` before `max`.
// PRECONDITION: `text` carries no trailing operator name. Depth is clamped at zero, which makes an
// operator spelling merely IGNORED rather than balanced — that is enough for `operator<<` and NOT enough for
// the `>` family, whose unmatched `>` would leave the depth pinned above zero and hide every separator. The
// caller checks operatorNameStart() first; do not weaken that ordering.
// Moved from ingest_names.h (QUAL-NS-CALL-BIND): resolve.h's canonical index splits a C-family scope by it too.
// The loop counts a 1-based CURSOR down to zero rather than the classic `for( i = n; i-- > 0; )`: that idiom
// wraps `i` to SIZE_MAX on its final test, which `-fsanitize=integer` reports as an unsigned-integer
// overflow (observed on this very function before this shape — the G1 build caught it on the fixture).
inline std::size_t lastTopLevelScopeSep( std::string_view text ) noexcept
{
    std::size_t angleDepth = 0;
    for( std::size_t cursor = text.size(); cursor > 0; --cursor )
    {
        const std::size_t charIndex = cursor - 1;
        const char c = text[charIndex];
        if( c == '>' )
        {
            ++angleDepth;
        }
        else if( c == '<' && angleDepth > 0 )
        {
            --angleDepth;
        }
        else if( c == ':' && angleDepth == 0 && charIndex > 0 && text[charIndex - 1] == ':' )
        {
            return charIndex - 1; // index of the FIRST ':' of the pair
        }
    }
    return std::string_view::npos;
}

/// The text after the LAST `sep`, or all of `text` when `sep` does not occur — the ONE "base name" cut, for a path
/// (`sep` "/": `a/b/c.h` -> `c.h`) and for a qualified name (`sep` "::": `ns::Foo::bar` -> `bar`). mention.h's
/// baseNameOf, ingest_names.h's immediateScope, skillscan.h's NetFlowScan::noteRead and layout.h's lastSegment each
/// spelled it themselves, and --quality-delta flags that as a duplication clone (0.6.6). `at + sep.size()` is taken
/// only when `sep` was found, so the npos wrap -fsanitize=integer traps cannot occur.
inline std::string_view afterLast( std::string_view text, std::string_view sep ) noexcept
{
    EXPECTS( !sep.empty(), "an empty separator has no last occurrence to cut after" );
    const std::size_t at = text.rfind( sep );
    if( at != std::string_view::npos )
    {
        text.remove_prefix( at + sep.size() );
    }
    return text;
}

/// The first `n` '/'-separated components of a path (n >= 1; the whole path when it has fewer): `a/b/c`, 2 -> `a/b`.
/// testmap.h's package directory of a test file and forskeleton.h's directory row of a file both take this prefix.
inline std::string_view leadingComponents( std::string_view p, std::size_t n ) noexcept
{
    EXPECTS( n >= 1, "zero leading components is the empty prefix, which no caller asks for" );
    std::size_t end = 0; // one past the last '/' consumed
    for( std::size_t i = 0; i < n; ++i )
    {
        end = p.find( '/', end );
        if( end == std::string_view::npos )
        {
            return p;
        }
        ++end;
    }
    return p.substr( 0, end - 1 );
}

/// `text` without its trailing bytes from `blanks`, empty when every byte is one — the ONE right-trim to a set. Spelled as
/// `substr( 0, find_last_not_of( blanks ) + 1 )` it reads npos + 1 == 0 on an all-blank line: right in Release, an abort under
/// -fsanitize=integer (llvm-project's reST docs stopped the G1 build that way). npos is tested here, never wrapped.
inline std::string_view trimTrailing( std::string_view text, std::string_view blanks ) noexcept
{
    const std::size_t last = text.find_last_not_of( blanks );
    return text.substr( 0, last == std::string_view::npos ? 0 : last + 1 );
}

/// Visits the `sep`-separated fields of `text` in order until `stop` returns true, and says whether it did: `a::b` at "::" ->
/// a, b; an empty field before the first separator or between two is visited. The empty field after a TRAILING separator (and
/// the one field of "") is visited only with `visitTrailingEmpty`: a scope path's last segment (`a::` -> a, "") is one, a word
/// list's trailing space ends it. skillscan.h's takesValue and aliashop.h's scope splitters each spelled this loop themselves,
/// and --quality-delta flags that as a duplication clone (XF-ALIAS-HOP).
template<class Stop>
inline bool anyField( std::string_view text, std::string_view sep, bool visitTrailingEmpty, Stop stop )
{
    EXPECTS( !sep.empty(), "an empty separator splits nothing" );
    for( std::size_t from = 0; from < text.size() || ( visitTrailingEmpty && from == text.size() ); )
    {
        const std::size_t cut = std::min( text.find( sep, from ), text.size() );
        if( stop( text.substr( from, cut - from ) ) )
        {
            return true;
        }
        from = cut + sep.size();
    }
    return false;
}

/// Is `field` one of the `sep`-separated fields of `text` (anyField's fields, the trailing empty one per `visitTrailingEmpty`)?
inline bool hasField( std::string_view text, std::string_view sep, std::string_view field, bool visitTrailingEmpty )
{
    return anyField( text, sep, visitTrailingEmpty, [&]( std::string_view f )
                     { return f == field; } );
}

/// The `sep`-separated fields of `text` appended to `out` (anyField's fields, no trailing empty one: `a::b::c` -> a, b, c; ""
/// adds nothing).
template<class Out>
inline void appendFields( std::string_view text, std::string_view sep, Out& out )
{
    anyField( text, sep, /*visitTrailingEmpty=*/false, [&]( std::string_view f )
              {
                  out.emplace_back( f );
                  return false; } );
}

} // namespace namesplit
} // namespace rw
