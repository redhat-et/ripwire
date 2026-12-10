// forroute.h — RT1 (owner decision 2026-11-18, "Accept V1, start RT1"): which --for questions a targeted verb answers.
//
// THE RULE, AND WHERE IT CAME FROM. Lane P1 (results/P1_VERBROUTE_1118) fixed two text-only rules before running any verb on a
// held-out question, in rules.py, and this file transcribes them; it adds nothing and tunes nothing:
//   rule E (the symbol): every backtick span of the question that is an identifier path (`a`, `a.b`, `a::b`, `a#b`) AND looks
//          like code (contains _ :: . or #, or has a lower-to-upper step) is a candidate; the LAST candidate is the symbol.
//          No candidate: no route. On P1's 49 cells E named 23 of 23 named symbols right and invented none.
//   rule R (the kind), case-insensitive, first match wins, only when E found a symbol:
//          1 transitive    — transitive | hops?\b | up to (two|three|\d) | level by level | call levels | \btrace\b | depends? on
//          2 direct-radius — blast radius | what breaks | at risk | affected | must change | have to change | which files
//          3 who-calls     — \bcall(s|ed|ers?)?\b
//          else the question stays on --for. R read the kind right on 21 of 21 routed cells.
// The kind picks the verb one to one: transitive → --impact, direct-radius → --uses, who-calls → --callers.
//
// HOW FAITHFUL THE TRANSCRIPTION IS. rules.py runs Python `re` on str (Unicode). Two readings here are narrower, both on
// non-ASCII text only: \b and \w treat a UTF-8 code point as a word character unless it is Latin-1 punctuation
// (U+00A0-U+00BF, U+00D7, U+00F7) or General Punctuation (U+2000-U+206F: dashes, quotes, ellipsis), and re.I's two non-ASCII
// folds (the Kelvin sign to k, the long s to s) are not made. results/RT1_ROUTE_1118 checks this file against rules.py on every
// question of the development and confirmation sets.
//
// RT3 (results/RT3_VETOES_1119, frozen in its PREREG.md) — three kinds the RT2 rule sent to the wrong verb:
//   PATH veto     a call-path / call-chain question ("the call chain from A to B", "which call path from main") is not a radius
//                 or a 1-hop-callers question: no route (asksPath).
//   LITERAL veto  a double-quoted literal outside every backtick span (an error string, a printed message): no route — the
//                 answer needs where the literal is built first (quotesLiteral).
//   bare blast radius  HELD (owner ruling 2026-11-19: off until IMB1, --impact ⊇ --uses, lands and T5h measures it). When on,
//                 "blast radius" with no who-calls and no where-used word is TRANSITIVE (→ --impact); with one it stays
//                 direct-radius (→ --uses). Off (kBareBlastRadiusOn = false): every "blast radius" is direct-radius, as RT2 had it.
// A vetoed question is answered as every unrouted question is: the --for answer, byte for byte.
// R1 (lane R1, 2026-11-23) — an apply/invoke word ("apply", "invoke" and their forms) is a where-used cue unless "how do|does|did"
// leads it in its sentence: "how does rake invoke the task … `multitask` …" asks how the actor works, and the backticked symbol is
// not what is invoked. "where is `X` invoked", "what invokes `X`", a passive "how is `X` applied" still route (howDoBefore).
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <optional>
#include <utility>
#include <vector>

#include "infra/namesplit.h"   // isIdentChar — the ASCII word byte
#include "infra/tablelookup.h" // isOneOf — is a word one of a table
#include "lexical.h"           // routeLower — the ASCII-lowered task
#include "lookupwidenswitch.h" // lookupWidenOn — HOW-NOT-DEFS-ROUTE's switch (rule 2's multi-part guard)

namespace rw::forroute
{

enum class RouteKind : std::uint8_t
{
    None,           // the question stays on --for
    Transitive,     // → --impact
    DirectRadius,   // → --uses
    WhoCalls,       // → --callers
    WhereUsed,      // → --uses (RT2)
    WhereDefined,   // → --defs (S2 SUBJECT-ROUTE: the question asks where its subject is defined)
    FindLiteral,    // → --grep (S2 SUBJECT-ROUTE: the question asks where a quoted text is, and names no symbol)
    AffectedTests,  // → --affected (#934: the question names an indexed file and asks which tests to run when it changes)
};

// One row per routed kind, indexed by RouteKind: its name and the verb flag that answers it, spelled as a selector flag takes it.
struct KindRow
{
    std::string_view name;
    std::string_view verbFlag;
};
inline constexpr KindRow kKindRows[] =
{
    { "", "" },                           // None
    { "transitive", "--impact=" },        // Transitive
    { "direct-radius", "--uses=" },       // DirectRadius
    { "who-calls", "--callers=" },        // WhoCalls
    { "where-used", "--uses=" },          // WhereUsed
    { "where-defined", "--defs=" },       // WhereDefined
    { "find-literal", "--grep=" },        // FindLiteral
    { "affected-tests", "--affected=" },  // AffectedTests
};
static_assert( std::size( kKindRows ) == std::size_t( RouteKind::AffectedTests ) + 1, "one row per RouteKind, in enum order" );
// The call-graph kinds (rule R's): their answers are call edges, which W2's evidence (partialwarn.h) reads. The S2 and affected-tests kinds are not.
[[nodiscard]] constexpr bool isCallGraphKind( RouteKind k ) noexcept
{
    return k != RouteKind::None && k != RouteKind::WhereDefined && k != RouteKind::FindLiteral && k != RouteKind::AffectedTests;
}
[[nodiscard]] constexpr std::string_view kindName( RouteKind k ) noexcept { return kKindRows[ std::size_t( k ) ].name; }
[[nodiscard]] constexpr std::string_view verbFlag( RouteKind k ) noexcept { return kKindRows[ std::size_t( k ) ].verbFlag; }

namespace detail
{
[[nodiscard]] constexpr bool isAsciiAlpha( char c ) noexcept { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ); }
[[nodiscard]] constexpr bool isAsciiDigit( char c ) noexcept { return c >= '0' && c <= '9'; }
[[nodiscard]] constexpr bool isIdentHead( char c ) noexcept { return isAsciiAlpha( c ) || c == '_' || c == '$'; }
[[nodiscard]] constexpr bool isIdentTail( char c ) noexcept { return isIdentHead( c ) || isAsciiDigit( c ); }

// Python's \w at byte `at` of `s` (see the header for the non-ASCII reading). A continuation byte reads as its code point's lead.
[[nodiscard]] inline bool isWordAt( std::string_view s, std::size_t at ) noexcept
{
    const auto c = static_cast<unsigned char>( s[ at ] );
    if( c < 0x80 )
    {
        return rw::namesplit::isIdentChar( char( c ) );
    }
    std::size_t lead = at;
    while( lead > 0 && ( static_cast<unsigned char>( s[ lead ] ) & 0xC0u ) == 0x80u )
    {
        --lead;
    }
    const auto b0 = static_cast<unsigned char>( s[ lead ] );
    const auto b1 = lead + 1 < s.size() ? static_cast<unsigned char>( s[ lead + 1 ] ) : 0u;
    const auto b2 = lead + 2 < s.size() ? static_cast<unsigned char>( s[ lead + 2 ] ) : 0u;
    if( b0 == 0xC2u && b1 >= 0xA0u && b1 <= 0xBFu )
    {
        return false;   // U+00A0-U+00BF: no-break space, Latin-1 punctuation and signs
    }
    if( b0 == 0xC3u && ( b1 == 0x97u || b1 == 0xB7u ) )
    {
        return false;   // U+00D7 ×, U+00F7 ÷
    }
    if( b0 == 0xE2u && ( b1 == 0x80u || b1 == 0x81u ) && b2 >= 0x80u )
    {
        return false;   // U+2000-U+207F: General Punctuation (dashes, quotes, ellipsis) and the super/subscript head
    }
    return true;
}
// A \b between bytes at-1 and at.
[[nodiscard]] inline bool isBoundary( std::string_view s, std::size_t at ) noexcept
{
    const bool before = at > 0 && isWordAt( s, at - 1 );
    const bool after  = at < s.size() && isWordAt( s, at );
    return before != after;
}

// IDENT.fullmatch: [A-Za-z_$][A-Za-z0-9_$]* ( (::|.|#) [A-Za-z_$][A-Za-z0-9_$]* )*
[[nodiscard]] inline bool isIdentPath( std::string_view s ) noexcept
{
    std::size_t i = 0;
    for( ;; )
    {
        if( i >= s.size() || !isIdentHead( s[ i ] ) )
        {
            return false;
        }
        ++i;
        while( i < s.size() && isIdentTail( s[ i ] ) )
        {
            ++i;
        }
        if( i == s.size() )
        {
            return true;
        }
        if( s.substr( i, 2 ) == "::" )
        {
            i += 2;
        }
        else if( s[ i ] == '.' || s[ i ] == '#' )
        {
            ++i;
        }
        else
        {
            return false;
        }
    }
}

// rules.py codeish: _ :: . # anywhere, or a lower-to-upper step.
[[nodiscard]] inline bool isCodeShaped( std::string_view s ) noexcept
{
    if( s.find_first_of( "_.#" ) != std::string_view::npos || s.find( "::" ) != std::string_view::npos )
    {
        return true;
    }
    for( std::size_t i = 0; i + 1 < s.size(); ++i )
    {
        if( s[ i ] >= 'a' && s[ i ] <= 'z' && s[ i + 1 ] >= 'A' && s[ i + 1 ] <= 'Z' )
        {
            return true;
        }
    }
    return false;
}

// Does `word` occur in `lq` at an offset `okAt` accepts? The one walk every cue test below shares.
template <class OkAt>
[[nodiscard]] inline bool occursWhere( std::string_view lq, std::string_view word, OkAt okAt )
{
    // anyField's fields are the text between occurrences: each field that a separator follows ends where one occurrence begins
    return rw::namesplit::anyField( lq, word, true, [ & ]( std::string_view field )
    {
        const std::size_t at = std::size_t( field.data() - lq.data() ) + field.size();
        return at < lq.size() && okAt( at );
    } );
}
// `word` with \b after it, and also before it when `before` (`hops?\b` and `depends? on` are unanchored on the left).
[[nodiscard]] inline bool hasBoundedWord( std::string_view lq, std::string_view word, bool before )
{
    return occursWhere( lq, word, [ & ]( std::size_t at ) { return ( !before || isBoundary( lq, at ) ) && isBoundary( lq, at + word.size() ); } );
}
// Does any cue occur in `lq` at all? `wholeWord` (S2's word lists): only as a whole word, \b on both sides, so "defines" is not read
// inside "undefined" nor "hop" inside "shop".
[[nodiscard]] inline bool hasAnyCue( std::string_view lq, std::span<const std::string_view> cues, bool wholeWord = false )
{
    return std::ranges::any_of( cues, [ & ]( std::string_view cue ) { return wholeWord ? hasBoundedWord( lq, cue, true ) : lq.find( cue ) != std::string_view::npos; } );
}
// `\bcall(s|ed|ers?)?\b`: a \b before "call" and after one of its suffixes (the empty one included).
[[nodiscard]] inline bool hasCallWord( std::string_view lq )
{
    // `static` is load-bearing, not tidiness: this table is odr-used from INSIDE the lambda below, and MSVC (cl) rejects a
    // lambda's access to an enclosing function's automatic constexpr table with C2326 where clang-cl and gcc accept it.
    // Static storage duration is never captured, so the divergence cannot arise. Do not drop the `static`.
    static constexpr std::string_view kSuffixes[] = { "s", "ed", "ers", "er", "" };
    return occursWhere( lq, "call", [ & ]( std::size_t at )
    {
        return isBoundary( lq, at ) && std::ranges::any_of( kSuffixes, [ & ]( std::string_view suf )
        {
            return lq.substr( at + 4, suf.size() ) == suf && isBoundary( lq, at + 4 + suf.size() );
        } );
    } );
}

[[nodiscard]] inline bool isTransitive( std::string_view lq ) noexcept
{
    constexpr std::string_view kPlain[] = { "transitive", "level by level", "call levels", "depend on", "depends on" };
    if( hasAnyCue( lq, kPlain ) )
    {
        return true;
    }
    if( hasBoundedWord( lq, "hop", false ) || hasBoundedWord( lq, "hops", false ) )
    {
        return true;
    }
    const bool upTo = occursWhere( lq, "up to ", [ & ]( std::size_t at )
    {
        const std::string_view rest = lq.substr( at + 6 );
        return rest.starts_with( "two" ) || rest.starts_with( "three" ) || ( !rest.empty() && isAsciiDigit( rest[ 0 ] ) );
    } );
    return upTo || occursWhere( lq, "trace", [ & ]( std::size_t at ) { return isBoundary( lq, at ) && isBoundary( lq, at + 5 ); } );
}

// The first non-space byte after `lq[at, at+len)` when that word is bounded on both sides; npos when it is not.
[[nodiscard]] inline std::size_t afterBoundedWord( std::string_view lq, std::size_t at, std::size_t len )
{
    if( !isBoundary( lq, at ) || !isBoundary( lq, at + len ) )
    {
        return std::string_view::npos;
    }
    std::size_t k = at + len;
    while( k < lq.size() && ( lq[ k ] == ' ' || lq[ k ] == '\t' || lq[ k ] == '\n' || lq[ k ] == '\r' || lq[ k ] == '\f' || lq[ k ] == '\v' ) )
    {
        ++k;
    }
    return k;
}

// \bused\b(?!\s+by\b): "used", unless it is passive "used by X" (that names the user, not where the subject is used).
[[nodiscard]] inline bool hasUsedNotBy( std::string_view lq )
{
    return occursWhere( lq, "used", [ & ]( std::size_t at )
    {
        const std::size_t k = afterBoundedWord( lq, at, 4 );
        return k != std::string_view::npos && ( k == at + 4 || !( lq.substr( k, 2 ) == "by" && isBoundary( lq, k + 2 ) ) );
    } );
}

// Where the sentence that `from` sits in ends: the first '?', or the first '.' followed by whitespace or the end — a '.' inside a
// dotted name (`Application.initialize`) does not end it (Python's (?:[^?.]|\.(?!\s|$))*). npos: the text's end.
[[nodiscard]] inline bool endsSentenceAt( std::string_view lq, std::size_t i ) noexcept
{
    const bool spaceNext = i + 1 == lq.size() || lq[ i + 1 ] == ' ' || lq[ i + 1 ] == '\t' || lq[ i + 1 ] == '\n' || lq[ i + 1 ] == '\r'
                        || lq[ i + 1 ] == '\f' || lq[ i + 1 ] == '\v';
    return lq[ i ] == '?' || ( lq[ i ] == '.' && spaceNext );
}
[[nodiscard]] inline std::size_t sentenceEnd( std::string_view lq, std::size_t from )
{
    for( std::size_t i = from; i < lq.size(); ++i )
    {
        if( endsSentenceAt( lq, i ) )
        {
            return i;
        }
    }
    return std::string_view::npos;
}
// Where the sentence that `at` sits in begins: just after the last sentence end (sentenceEnd's reading) before `at`; 0 if none.
[[nodiscard]] inline std::size_t sentenceStart( std::string_view lq, std::size_t at )
{
    for( std::size_t i = at; i > 0; --i )
    {
        if( endsSentenceAt( lq, i - 1 ) )
        {
            return i;
        }
    }
    return 0;
}

// `word`, bounded on both sides, at an offset in [from, the end of from's sentence).
[[nodiscard]] inline bool wordInSentence( std::string_view lq, std::size_t from, std::string_view word )
{
    const std::size_t      stop = sentenceEnd( lq, from );
    const std::string_view span = lq.substr( from, stop == std::string_view::npos ? std::string_view::npos : stop - from );
    return occursWhere( span, word, [ & ]( std::size_t at ) { return isBoundary( lq, from + at ) && isBoundary( lq, from + at + word.size() ); } );
}

// R1 (the rake-12 everyday question): "how does rake invoke the task … `multitask` …" asks how the ACTOR works; the backticked
// symbol is not what gets invoked, so --uses on it drops the answer. True when "how" + do|does|did precedes `at` in its sentence;
// a passive "how is `X` invoked", "where is `X` applied" and "what invokes `X`" stay where-used.
[[nodiscard]] inline bool howDoBefore( std::string_view lq, std::size_t at )
{
    const std::size_t      from = sentenceStart( lq, at );
    const std::string_view head = lq.substr( from, at - from );
    return occursWhere( head, "how", [ & ]( std::size_t h )
    {
        const std::size_t k = afterBoundedWord( head, h, 3 );
        if( k == std::string_view::npos || k == h + 3 )
        {
            return false;   // not the word "how", or no space after it
        }
        static constexpr std::string_view kAux[] = { "does", "did", "do" };
        return std::ranges::any_of( kAux, [ & ]( std::string_view aux ) { return head.substr( k, aux.size() ) == aux && isBoundary( head, k + aux.size() ); } );
    } );
}

// rule R2's where-used cues (RT2; see the header for the pattern this transcribes).
[[nodiscard]] inline bool isWhereUsed( std::string_view lq )
{
    constexpr std::string_view kWords[] = { "usage", "usages", "reference", "references", "referenced", "referencing", "pass", "passes",
                                            "passed", "passing" };
    if( std::ranges::any_of( kWords, [ & ]( std::string_view w ) { return hasBoundedWord( lq, w, true ); } ) )
    {
        return true;
    }
    // R1: an apply/invoke word cues where-used unless "how do|does|did" leads it in its sentence (howDoBefore).
    constexpr std::string_view kActWords[] = { "apply", "applies", "applied", "invoke", "invokes", "invoked" };
    if( std::ranges::any_of( kActWords, [ & ]( std::string_view w )
        {
            return occursWhere( lq, w, [ & ]( std::size_t at ) { return isBoundary( lq, at ) && isBoundary( lq, at + w.size() ) && !howDoBefore( lq, at ); } );
        } ) )
    {
        return true;
    }
    if( occursWhere( lq, "decorat", [ & ]( std::size_t at ) { return isBoundary( lq, at ); } ) )
    {
        return true;
    }
    if( hasUsedNotBy( lq ) )
    {
        return true;
    }
    // \bwhere is\b[^?]*\buse: "use" with a \b before it, after "where is" and before any '?'
    return occursWhere( lq, "where is", [ & ]( std::size_t at )
    {
        if( !isBoundary( lq, at ) || !isBoundary( lq, at + 8 ) )
        {
            return false;
        }
        const std::size_t q    = lq.find( '?', at + 8 );
        const std::string_view rest = lq.substr( at + 8, q == std::string_view::npos ? std::string_view::npos : q - at - 8 );
        const std::size_t base = at + 8;
        return occursWhere( rest, "use", [ & ]( std::size_t u ) { return isBoundary( lq, base + u ); } );
    } );
}

// \b(does|do|did)\b S \bcall\b starting at `from`, within one sentence.
[[nodiscard]] inline bool auxThenCall( std::string_view lq, std::size_t from )
{
    const std::size_t      stop = sentenceEnd( lq, from );
    const std::string_view span = lq.substr( from, stop == std::string_view::npos ? std::string_view::npos : stop - from );
    return std::ranges::any_of( std::array<std::string_view, 3>{ "does", "do", "did" }, [ & ]( std::string_view aux )
    {
        return occursWhere( span, aux, [ & ]( std::size_t at )
        {
            const std::size_t a = from + at;
            return isBoundary( lq, a ) && isBoundary( lq, a + aux.size() ) && wordInSentence( lq, a + aux.size(), "call" );
        } );
    } );
}

// \bwhat\s+(?!calls\b)\S S \bcalls\b: "what X calls" — never "what calls X".
[[nodiscard]] inline bool whatSubjectCalls( std::string_view lq )
{
    return occursWhere( lq, "what", [ & ]( std::size_t at )
    {
        const std::size_t k = afterBoundedWord( lq, at, 4 );
        if( k == std::string_view::npos || k == at + 4 || k >= lq.size() )
        {
            return false;   // not the word "what", no space after it, or nothing after the space
        }
        const bool callsNext = lq.substr( k, 5 ) == "calls" && isBoundary( lq, k + 5 );
        return !callsNext && wordInSentence( lq, k + 1, "calls" );
    } );
}

// RT2-V: does the question ask what X CALLS (its callees)? See the header for the pattern this transcribes.
[[nodiscard]] inline bool asksCallees( std::string_view lq )
{
    if( hasBoundedWord( lq, "callee", true ) || hasBoundedWord( lq, "callees", true ) )
    {
        return true;
    }
    for( const std::string_view aux : { std::string_view( "what does" ), std::string_view( "what do" ), std::string_view( "what did" ) } )
    {
        if( occursWhere( lq, aux, [ & ]( std::size_t at ) { return isBoundary( lq, at ) && isBoundary( lq, at + aux.size() ) && wordInSentence( lq, at + aux.size(), "call" ); } ) )
        {
            return true;
        }
    }
    if( occursWhere( lq, "which", [ & ]( std::size_t at ) { return isBoundary( lq, at ) && isBoundary( lq, at + 5 ) && auxThenCall( lq, at + 5 ); } ) )
    {
        return true;
    }
    return whatSubjectCalls( lq );
}

// RT3 BARE BLAST RADIUS (class B): "blast radius" with no who-calls word (\bcall(s|ed|ers?)?\b) and no where-used cue is the
// TRANSITIVE radius (→ --impact). A question that names the direct relation ("every file that calls it", "decorates a class
// with it") keeps the direct-radius kind (→ --uses), as RT2 confirmed it.
// HELD (owner 2026-11-19): rule B is off until IMB1 lands and T5h measures it. Re-enable by setting this to true.
inline constexpr bool kBareBlastRadiusOn = false;
[[nodiscard]] inline bool isBareBlastRadius( std::string_view lq )
{
    return lq.find( "blast radius" ) != std::string_view::npos && !hasCallWord( lq ) && !isWhereUsed( lq );
}

// RT3 PATH veto (class A): a question that asks for a call PATH between two points — not a radius, not 1-hop callers:
//   \b(call|code|execution)[- ]?(chain|path)s?\b | \b(chain|path)s?\s+(from|between)\b
// Does one of `words` start at lq[k] and end on a \b?
[[nodiscard]] inline bool wordStartsAt( std::string_view lq, std::size_t k, std::span<const std::string_view> words )
{
    return std::ranges::any_of( words, [ & ]( std::string_view w ) { return lq.substr( k, w.size() ) == w && isBoundary( lq, k + w.size() ); } );
}
inline constexpr std::string_view kPathNouns[] = { "chains", "chain", "paths", "path" };
// \b(call|code|execution)[- ]?(chain|path)s?\b
[[nodiscard]] inline bool headThenPathNoun( std::string_view lq )
{
    return std::ranges::any_of( std::array<std::string_view, 3>{ "call", "code", "execution" }, [ & ]( std::string_view head )
    {
        return occursWhere( lq, head, [ & ]( std::size_t at )
        {
            const std::size_t k = at + head.size();
            const std::size_t n = k < lq.size() && ( lq[ k ] == '-' || lq[ k ] == ' ' ) ? k + 1 : k;
            return isBoundary( lq, at ) && wordStartsAt( lq, n, kPathNouns );
        } );
    } );
}
// \b(chain|path)s?\s+(from|between)\b
[[nodiscard]] inline bool pathNounThenPrep( std::string_view lq )
{
    // `static` is load-bearing for the same reason as kSuffixes above: odr-used inside a nested lambda, which trips MSVC C2326.
    static constexpr std::string_view kPreps[] = { "from", "between" };
    return std::ranges::any_of( kPathNouns, [ & ]( std::string_view noun )
    {
        return occursWhere( lq, noun, [ & ]( std::size_t at )
        {
            const std::size_t k = afterBoundedWord( lq, at, noun.size() );
            return k != std::string_view::npos && k != at + noun.size() && wordStartsAt( lq, k, kPreps );   // the bounded word, then whitespace
        } );
    } );
}
[[nodiscard]] inline bool asksPath( std::string_view lq )
{
    return headThenPathNoun( lq ) || pathNounThenPrep( lq );
}

// rule R's direct-radius cues: plain substrings.
inline constexpr std::string_view kDirectRadiusCues[] = { "blast radius", "what breaks", "at risk", "affected", "must change", "have to change", "which files" };
} // namespace detail

namespace detail
{
// A span's trailing "()" or "!" (a call or a Rust macro spelling) is not part of the symbol.
[[nodiscard]] constexpr std::string_view trimCallSuffix( std::string_view span ) noexcept
{
    if( span.ends_with( "()" ) )
    {
        span.remove_suffix( 2 );
    }
    else if( span.ends_with( '!' ) )
    {
        span.remove_suffix( 1 );
    }
    return span;
}
// re.findall(r"`([^`\n]+)`"): each span, leftmost first; the scan resumes after a match, and a backtick that opens nothing is skipped.
template <class OnSpan>
inline void forEachBacktickSpan( std::string_view q, OnSpan onSpan )
{
    for( std::size_t i = q.find( '`' ); i != std::string_view::npos; )
    {
        const std::size_t j = q.find_first_of( "`\n", i + 1 );
        if( j != std::string_view::npos && q[ j ] == '`' && j > i + 1 )
        {
            onSpan( q.substr( i + 1, j - i - 1 ) );
            i = q.find( '`', j + 1 );
        }
        else
        {
            i = q.find( '`', i + 1 );
        }
    }
}
// The question with each backtick span (re.findall's spans, backticks included) blanked to one space.
[[nodiscard]] inline std::string withoutBacktickSpans( std::string_view q )
{
    std::string out;
    std::size_t from = 0;
    forEachBacktickSpan( q, [ & ]( std::string_view span )
    {
        const std::size_t open = std::size_t( span.data() - q.data() ) - 1;
        out.append( q.substr( from, open - from ) );
        out += ' ';
        from = open + span.size() + 2;
    } );
    out.append( q.substr( from ) );
    return out;
}
inline constexpr std::string_view kAsciiSpace = " \t\n\r\f\v";   // Python's \s on the ASCII range
// RT3 LITERAL veto (class C): a double-quoted span — straight "…" or curly “…” — with a non-space byte, outside every backtick
// span (a quote inside `code` is code). The answer needs where the literal is built first, which no call-graph verb lists.
// Python: re.search(r'"[^"]*\S[^"]*"|“[^”]*\S[^”]*”', re.sub(r"`[^`\n]+`", " ", q)); \S is ASCII-whitespace-only here.
[[nodiscard]] inline bool quotesLiteral( std::string_view q )
{
    const std::string t = withoutBacktickSpans( q );
    const std::string_view v( t );
    // straight quotes: each quote closes at the next one; an all-space pair fails and its closer is tried as an opener
    for( std::size_t i = v.find( '"' ); i != std::string_view::npos; )
    {
        const std::size_t j = v.find( '"', i + 1 );
        if( j == std::string_view::npos )
        {
            break;
        }
        if( v.substr( i + 1, j - i - 1 ).find_first_not_of( kAsciiSpace ) != std::string_view::npos )
        {
            return true;
        }
        i = j;
    }
    // curly quotes: U+201C opens, the next U+201D closes
    constexpr std::string_view kOpen = "\xE2\x80\x9C", kClose = "\xE2\x80\x9D";
    for( std::size_t i = v.find( kOpen ); i != std::string_view::npos; i = v.find( kOpen, i + kOpen.size() ) )
    {
        const std::size_t j = v.find( kClose, i + kOpen.size() );
        if( j == std::string_view::npos )
        {
            break;
        }
        if( v.substr( i + kOpen.size(), j - i - kOpen.size() ).find_first_not_of( kAsciiSpace ) != std::string_view::npos )
        {
            return true;
        }
    }
    return false;
}
} // namespace detail

// Rule E2: the symbol the question names, or "" (no route): the last code-shaped span, else the last identifier span.
// QSUBJECT: one of the question-subject binders card S1 lists; the single place is now questionsubject.h (readSubject +
// bindSubject, report-only for now as subject=). S2 switches this binder over to it; until then the two may read a question differently.
[[nodiscard]] inline std::string extractSymbol( std::string_view q )
{
    std::string_view codeShaped, plain;
    detail::forEachBacktickSpan( q, [ & ]( std::string_view raw )
    {
        const std::string_view span = detail::trimCallSuffix( raw );
        if( detail::isIdentPath( span ) )
        {
            ( detail::isCodeShaped( span ) ? codeShaped : plain ) = span;
        }
    } );
    return std::string( codeShaped.empty() ? plain : codeShaped );
}

// Rule R2: the question's kind by its wording alone.
[[nodiscard]] inline RouteKind kindOf( std::string_view q )
{
    const std::string lq = rw::routeLower( q );   // re.I on these all-ASCII patterns
    if( detail::isTransitive( lq ) )
    {
        return RouteKind::Transitive;
    }
    if( detail::kBareBlastRadiusOn && detail::isBareBlastRadius( lq ) )
    {
        return RouteKind::Transitive;   // RT3: a bare "blast radius" is the transitive radius
    }
    if( detail::hasAnyCue( lq, detail::kDirectRadiusCues ) )
    {
        return RouteKind::DirectRadius;
    }
    if( detail::isWhereUsed( lq ) )
    {
        return RouteKind::WhereUsed;
    }
    if( detail::hasCallWord( lq ) )
    {
        return RouteKind::WhoCalls;
    }
    return RouteKind::None;
}

// A symbol's final name segment (after the last ::, . or #): the spelling fallback when the verb refuses the full path.
[[nodiscard]] inline std::string_view lastSegment( std::string_view sym ) noexcept
{
    using rw::namesplit::afterLast;   // each cut keeps only what follows its separator, so the three compose to "after the last of any"
    return afterLast( afterLast( afterLast( sym, "::" ), "." ), "#" );
}

struct RouteDecision
{
    RouteKind   kind = RouteKind::None;
    std::string sym;   // rule E's symbol; empty with kind None
};

// Both rules: a route only when E names a symbol AND R reads a kind.
[[nodiscard]] inline RouteDecision decide( std::string_view q )
{
    const std::string lq = rw::routeLower( q );
    if( detail::asksCallees( lq ) )
    {
        return {};   // RT2-V: a callees question is never routed (the header)
    }
    if( detail::asksPath( lq ) || detail::quotesLiteral( q ) )
    {
        return {};   // RT3: a call-path question, or one that quotes a literal, is never routed (the --for answer, byte for byte)
    }
    RouteDecision d;
    d.sym = extractSymbol( q );
    if( d.sym.empty() )
    {
        return {};
    }
    d.kind = kindOf( q );
    if( d.kind == RouteKind::None )
    {
        return {};
    }
    return d;
}

// ── S2 SUBJECT-ROUTE (card S2, TERMINAL-P1 stage 0 §1.6): the route reads the question's SUBJECT (questionsubject.h), not rule E ──
// WHY. On 105 lookup questions (stage 0 §1.1, MEASURED on main 2fd57ecfb) rule E bound 36; 32 named a symbol E did not take (a keyword
// or a kind word beside the name, an import statement, several-definitions wording, a name with no code shape, an extra clause), 8
// took the wrong verb or symbol, and 16 had no route for their class. QSUBJECT reads the subject in one place; this rule decides with
// it. forroute.h knows no index, so the caller binds the subject (verbs_forroute.h routeDecisionFor) and hands it in here.
//   1. The callees and call-path vetoes stand (RT2-V, RT3).
//   2. WHERE-DEFINED. A bound symbol, the first class cue "where is/are/does" and a definition word (defined, declared, implemented,
//      located, lives). With no call-graph kind in the wording: --defs on the subject (every definition it binds: several-definitions
//      wording needs nothing more). When the question asks for the import or re-export chain (the subject came from an import
//      statement, or it says import / re-export / hop; no other class cue leads), NO route, whatever kind its wording reads: the --for answer, whose <reexports> block is the chain (stage 0
//      §1.5: the bare name loses 13 of 45 re-export items). Before S2 such a question went to --impact / --uses on "hops" / "uses".
//      A QUALIFIED subject (`utils.formatDate`, `Wrong.leaf`) is not routed either: it asks which module path proves the qualifier,
//      and the --for answer's <reexports> and <shortkey> rows prove it, --defs does not (barrelshortkeycheck C3-C5; all 30 subjects
//      the 105 lookups routed to --defs were plain names).
//   3. FIND-LITERAL. No bound symbol and a QUOTED text (straight or curly double quotes) on a where-is / produced / find question:
//      --grep on that text. Before S2 the RT3 LITERAL veto sent every quoted question to the ranked page (14.9 KB where --grep answers
//      in 1.9 KB with complete="1"). A grep that finds nothing is refused like a verb that binds nothing: the --for answer.
//   4. Otherwise rule R's kind, as before, on rule E's symbol when E reads one the question does not exclude (E named 23 of 23 right
//      on P1's cells; on the 105 lookups QSUBJECT's one wrong reading was a call-graph question E read right), else on the subject:
//      the negated namesake ("the `parseBody` utility (src/utils/body.ts), as opposed to the `HonoRequest.parseBody` method"), a
//      keyword in the span (`struct grid_cell`), a call expression (`createSegmentGroupFromRoute(route)`), which E reads as nothing or
//      as the excluded name. The RT3 LITERAL veto stands for these kinds. A question one of the #635 graph forms reads (`callers of
//      X`, `common callers of A and B`, `path from A to B`: lexical.h parseGraphSubject) keeps its --for answer and the graph block in
//      it: the subject would route `common callers of A and B` to --impact on A alone (forroutecheck m1).
// SPELLED, AS RULE E ASKS. Rules 2 and 4 route on the subject only when the question spells it in a backtick span (rule E's own
// premise for a symbol). An unbackticked name is read from prose, where the subject is often the actor ("how parse_config calls
// helper", "what does Injector.loadProvider invoke": --callers / --uses on it answers the reverse question) or one clause of
// several ("Where is barrier_interval_ms defined and what reads it?"). Every subject the 105 lookups routed on (30 --defs, 5 rule-4
// subjects) was backticked; the unbackticked ones reddened c1stamp, mcpstamp, anchorhonesty H2, fnslot M1/F4, fordecltwin n5,
// forregrow R2/L1, mention vii and slotbase V on the first full CI run (46594939930).
// Off (--qsubject=report|off): decide(q), byte for byte.
struct QuestionSubject
{
    std::string      symbol;            // the bound symbol's selector; "" when none bound
    std::string      literal;           // a quoted text, when the subject is one (no symbol)
    std::string_view cue;               // QSUBJECT's first class cue: where-defined | who-calls | radius | dead | literal | ""
    bool             reexport = false;  // the subject came from an import statement, or the file the question scopes it to only uses it
    bool             qualified = false; // the subject is spelled with a qualifier (`Owner.name`, `mod::name`, `pkg.name`)
    bool             graphForm = false; // a #635 graph form reads the question (its block answers it on the --for page)
    std::vector<std::string> negatives; // the names the question excludes ("as opposed to the `X` method")
};

namespace detail
{
// "defined", "declared", "implemented", "located", "lives" (and their base forms): the question asks where a definition is.
inline constexpr std::string_view kDefinitionWords[] = { "defined", "define", "defines", "declared", "declare", "declares", "implemented",
                                                         "implement", "implements", "located", "lives", "live" };
// The words that ask for the import or re-export chain rather than the definition alone.
inline constexpr std::string_view kReexportWords[] = { "import", "imports", "imported", "importing", "re-export", "re-exports", "re-exported",
                                                       "reexport", "reexports", "reexported", "hop", "hops" };
// The question quotes `literal` in double quotes (straight or curly), outside backticks: the text is the thing asked for.
[[nodiscard]] inline bool quotesExactly( std::string_view q, std::string_view literal )
{
    const std::string t = withoutBacktickSpans( q );
    const std::string_view v( t );
    for( const auto& [ open, close ] : { std::pair<std::string_view, std::string_view>{ "\"", "\"" }, { "\xE2\x80\x9C", "\xE2\x80\x9D" } } )
    {
        const std::string quoted = std::string( open ) + std::string( literal ) + std::string( close );
        if( v.find( quoted ) != std::string_view::npos )
        {
            return true;
        }
    }
    return false;
}

// The question spells `sym` (its last name segment, after any `path:` scope or `Owner.` / `ns::` / `#` qualifier) as a whole word
// inside a backtick span, ASCII case aside (rule 2 reads the lowered question): `struct grid_cell`, `(*terraform.Context).Plan`,
// `createSegmentGroupFromRoute(route)` spell theirs.
[[nodiscard]] inline bool spelledInBackticks( std::string_view q, std::string_view sym )
{
    const std::size_t cut  = sym.find_last_of( ":.#" );
    const std::string name = rw::routeLower( cut == std::string_view::npos ? sym : sym.substr( cut + 1 ) );
    const std::string lq   = rw::routeLower( q );
    bool              seen = false;
    forEachBacktickSpan( lq, [ & ]( std::string_view span )
    {
        seen = seen || ( !name.empty() && occursWhere( span, name, [ & ]( std::size_t at ) { return isBoundary( span, at ) && isBoundary( span, at + name.size() ); } ) );
    } );
    return seen;
}

} // namespace detail

// HOW-NOT-DEFS-ROUTE and the lookup widening's guards (owner 12-04; EXPLORE-CAP stage 0 Q3, tmp/orch-1204/explore-cap/scripts/q3_widen.py,
// transcribed): a question that asks MORE than one terminal thing. Rule 2 below (whereDefinedRule), the routed stop (verbs_forroute.h)
// and lookupgate.h's class read the same function, so they cannot drift; it lives here rather than in lookupgate.h because lookupgate.h
// includes this file (through questionclass.h). Each guard is read on the ASCII-lowered question with its backtick spans and path-shaped
// tokens blanked (guardText: "Where is `which` defined?" and "… defined in src/trace/a.h?" name one part; REV-071 F5):
//   G1  two or more wh-words (where which what how why who when), counted as occurrences
//   G2  how | why | path from | call chain | chain from | flow | lowest common | trace | thread request | step from
//   G5  a wh-word after the definition word nearest the subject (the first one after the first backtick span, else the first one):
//       "the `RunDebugLocators` RPC message defined, and where does the DAP store register and handle it" (nl5-zed-06) names one
//       wh-word, and its second part is not a definition; "In the live server, where is `X` defined?" reads `defined`, not `live`
// MEASURED (stage 0): the 0.7.1 question-text arm served 5 wrong stops (a routed --defs "Nothing more to find" while the question's other
// parts were missing: mf2-axum-02, mf2-pydantic-09, cu-09, cu-10, cu-15); G1/G2 alone take all 5 off the route.
inline constexpr std::string_view kWhWords[] = { "where", "which", "what", "how", "why", "who", "when" };
inline constexpr std::string_view kHowWords[] = { "how", "why", "path from", "call chain", "chain from", "flow", "lowest common", "trace",
                                                  "thread request", "step from" };
// The definition words G5 and the routed stop read the question's parts from: rule 2's verbs and the widening's nouns.
inline constexpr std::string_view kDefinitionNouns[] = { "definition", "definitions", "declaration", "declarations" };
namespace detail
{
// Every maximal run of \w bytes of `lq` (isWordAt), left to right.
template <class Word>
inline void forEachWord( std::string_view lq, Word&& word )
{
    std::size_t at = 0;
    while( at < lq.size() )
    {
        if( !isWordAt( lq, at ) )
        {
            ++at;
            continue;
        }
        const std::size_t from = at;
        while( at < lq.size() && isWordAt( lq, at ) )
        {
            ++at;
        }
        word( lq.substr( from, at - from ), from );
    }
}
// A source-file name: a '/' in it, or a source extension (lookupgate.h's widening reads the same table).
[[nodiscard]] inline bool pathShaped( std::string_view token )
{
    if( token.find( '/' ) != std::string_view::npos )
    {
        return true;
    }
    static constexpr std::string_view kExt[] = { ".h", ".hpp", ".c", ".cc", ".cpp", ".cu", ".cuh", ".py", ".ts", ".tsx", ".js", ".go", ".rs", ".rb", ".java", ".cs" };
    const std::string lower = rw::routeLower( token );
    return std::ranges::any_of( kExt, [ & ]( std::string_view e ) { return lower.ends_with( e ); } );
}
// The placeholders guardText leaves: one \w word each, which no word table spells.
inline constexpr std::string_view kCodeMark = "_code_";
inline constexpr std::string_view kPathMark = "_path_";
// `lq` with each backtick span replaced by kCodeMark and each whitespace-separated path-shaped token (trailing .,;:?!) kept) by kPathMark:
// the words inside a name or a scope are not the question's words.
[[nodiscard]] inline std::string guardText( std::string_view lq )
{
    std::string spans;
    std::size_t done = 0;
    forEachBacktickSpan( lq, [ & ]( std::string_view span )
    {
        const auto open = std::size_t( span.data() - lq.data() ) - 1;
        spans.append( lq.substr( done, open - done ) ).append( " " ).append( kCodeMark ).append( " " );
        done = open + span.size() + 2;
    } );
    spans.append( lq.substr( done ) );
    std::string out;
    for( std::size_t at = 0; at < spans.size(); )
    {
        const std::size_t end = std::min( spans.find_first_of( " \t\n\r\f\v", at ), spans.size() );
        std::string_view  tok = std::string_view( spans ).substr( at, end - at );
        std::size_t       keep = tok.size();
        while( keep > 0 && std::string_view( ".,;:?!)" ).find( tok[ keep - 1 ] ) != std::string_view::npos )
        {
            --keep;
        }
        if( keep > 0 && pathShaped( tok.substr( 0, keep ) ) )
        {
            out.append( kPathMark ).append( tok.substr( keep ) );
        }
        else
        {
            out.append( tok );
        }
        if( end < spans.size() )
        {
            out.push_back( spans[ end ] );
        }
        at = end + 1;
    }
    return out;
}
[[nodiscard]] inline bool definitionWord( std::string_view w )
{
    return rw::isOneOf( w, kDefinitionWords ) || rw::isOneOf( w, kDefinitionNouns );
}
// G5 on guardText `g`: a wh-word after the definition word nearest the subject.
[[nodiscard]] inline bool whAfterDefinition( std::string_view g )
{
    const std::size_t code   = g.find( kCodeMark );
    const std::size_t from   = code == std::string_view::npos ? 0 : code + kCodeMark.size();
    std::size_t       defEnd = std::string_view::npos;
    const auto        firstDefinition = [ & ]( std::size_t base )
    {
        forEachWord( g.substr( base ), [ & ]( std::string_view w, std::size_t at )
        {
            defEnd = defEnd == std::string_view::npos && definitionWord( w ) ? base + at + w.size() : defEnd;
        } );
    };
    firstDefinition( from );
    if( defEnd == std::string_view::npos && from > 0 )
    {
        firstDefinition( 0 );
    }
    bool wh = false;
    if( defEnd != std::string_view::npos )
    {
        forEachWord( g.substr( defEnd ), [ & ]( std::string_view w, std::size_t ) { wh = wh || rw::isOneOf( w, kWhWords ); } );
    }
    return wh;
}
} // namespace detail
// G1, G2 or G5 on the ASCII-lowered question `lq`.
[[nodiscard]] inline bool multiPartQuestion( std::string_view lq )
{
    const std::string g  = detail::guardText( lq );
    std::size_t       wh = 0;
    detail::forEachWord( g, [ & ]( std::string_view w, std::size_t ) { wh += rw::isOneOf( w, kWhWords ) ? 1 : 0; } );
    return wh >= 2 || detail::hasAnyCue( g, kHowWords, /*wholeWord=*/true ) || detail::whAfterDefinition( g );
}

// DEFS-ROUTE-NOSTOP (owner 12-04; REV-071 F2): the ASCII-lowered question asks where its subject is defined and NOTHING else — a positive
// test, so a part before the definition word ("Is `X` exported, and where is it defined?") or a second sentence ("… defined? Does it
// handle …") is never read as one part. On guardText, after an optional leading locative clause ("In the live server, ") and the
// closing ?/./!: every word is filler, a kind noun, `where`/`which`, a definition word or a placeholder, with at least one definition word
// and one backtick name, at most one wh-word, no other punctuation; then an optional scope (in|inside|within|under + at most 4 words, no
// wh-word, conjunction or verb among them). A routed where-defined answer is a stop page only on such a question.
namespace detail
{
inline constexpr std::string_view kOnePartFiller[] = {
    "where", "which", "is", "are", "s", "was", "were", "does", "do", "can", "i", "we", "find", "the", "a", "an", "its", "this", "that",
    "of", "file", "files", "header", "exactly", "actually", "originally", "function", "functions", "method", "methods", "class",
    "classes", "struct", "structs", "type", "types", "enum", "enums", "interface", "trait", "macro", "variable", "constant", "const",
    "field", "member", "property", "module", "message", "signal", "kernel", "symbol", "template", "alias", "typedef", "namespace", "def",
    "fn", "constructor", "operator", "global", "decorator", "hook", "component", "object", "value", "attribute", "rpc" };
inline constexpr std::string_view kScopeWords[] = { "in", "inside", "within", "under" };
inline constexpr std::string_view kScopeStops[] = { "and", "or", "plus", "also", "but", "then", "that", "does", "do", "did", "is", "are",
                                                    "was", "were", "can", "could", "should", "would", "will", "it", "they", "not" };
} // namespace detail
namespace detail
{
// The one clause asksDefinitionOnly reads: guardText after a leading locative clause ("in the live server, ") and without the closing
// ?/./!; nullopt when any other punctuation is left (a second sentence, a list, a parenthesis: another part).
[[nodiscard]] inline std::optional<std::string> oneClause( std::string_view lq )
{
    std::string       g     = guardText( lq );
    const std::size_t comma = g.find( ',' );
    if( comma != std::string::npos && std::ranges::any_of( kScopeWords, [ & ]( std::string_view lead ) { return g.starts_with( std::string( lead ) + " " ); } ) )
    {
        g.erase( 0, comma + 1 );
    }
    while( !g.empty() && std::string_view( " \t\n\r\f\v?.!" ).find( g.back() ) != std::string_view::npos )
    {
        g.pop_back();
    }
    for( std::size_t at = 0; at < g.size(); ++at )
    {
        if( !isWordAt( g, at ) && std::string_view( " \t\n\r\f\v'-" ).find( g[ at ] ) == std::string_view::npos )
        {
            return std::nullopt;
        }
    }
    return g;
}
// What the words of one clause hold: wh-words, definition words, backtick names, and whether any word is outside the one-part forms.
struct ClauseWords
{
    std::size_t wh = 0, defs = 0, codes = 0, scopeWords = 0;
    bool        inScope = false, other = false;
    void read( std::string_view w )
    {
        wh += rw::isOneOf( w, kWhWords ) ? 1 : 0;
        if( inScope )   // the scope: at most 4 words, none a wh-word, conjunction or verb
        {
            other = other || rw::isOneOf( w, kWhWords ) || rw::isOneOf( w, kScopeStops ) || ++scopeWords > 4;
            return;
        }
        const bool definition = definitionWord( w );
        defs += definition ? 1 : 0;
        codes += w == kCodeMark ? 1 : 0;
        inScope = defs > 0 && rw::isOneOf( w, kScopeWords );
        other   = other || !( inScope || definition || w == kCodeMark || w == kPathMark || rw::isOneOf( w, kOnePartFiller ) );
    }
};
} // namespace detail
[[nodiscard]] inline bool asksDefinitionOnly( std::string_view lq )
{
    const std::optional<std::string> clause = detail::oneClause( lq );
    if( !clause )
    {
        return false;
    }
    detail::ClauseWords words;
    detail::forEachWord( *clause, [ & ]( std::string_view w, std::size_t ) { words.read( w ); } );
    return !words.other && words.wh <= 1 && words.defs > 0 && words.codes > 0;
}

namespace detail
{

// Rule 2: a where-defined question on a bound subject. nullopt: the rule does not apply (rule 3 and 4 decide); an empty decision:
// NO route (the chain is the answer: the --for page with <reexports>; "hops" no longer reads as transitive here); else --defs, on a
// subject the question spells in backticks.
[[nodiscard]] inline std::optional<RouteDecision> whereDefinedRule( std::string_view lq, RouteKind kind, const QuestionSubject& s )
{
    const bool whereCue = s.cue == "where-defined" || s.cue.empty();   // "where `X` is defined" reads no cue: no other cue leads
    if( s.symbol.empty() || !whereCue || !hasAnyCue( lq, kDefinitionWords, /*wholeWord=*/true ) )
    {
        return std::nullopt;
    }
    // the re-export chain first (REV-071 F1): "where is `X` defined and which re-export hops …" is multi-part AND names the chain, and
    // the chain's answer is the ranked page with <reexports> and next= — never rule 4's transitive route, which "hops" would pick
    if( s.reexport || hasAnyCue( lq, kReexportWords, /*wholeWord=*/true ) )
    {
        return RouteDecision{};
    }
    const bool widen = rw::lookupwiden::lookupWidenOn();
    // HOW-NOT-DEFS-ROUTE: a question that asks more than where the subject is defined keeps the ranked page (rules 3-4 still read it;
    // a page they route is served without stop=, verbs_forroute.h assembleRoutedHead)
    if( widen && multiPartQuestion( lq ) )
    {
        return std::nullopt;
    }
    // the kind is read off the question's own words (F5): a `trace` / `flow` segment of a scope path or a backtick name picks none
    kind = widen ? kindOf( guardText( lq ) ) : kind;
    if( kind == RouteKind::None && s.cue == "where-defined" && !s.qualified && spelledInBackticks( lq, s.symbol ) )
    {
        return RouteDecision{ RouteKind::WhereDefined, s.symbol };
    }
    return std::nullopt;
}

// Rule 3: a quoted text and no bound symbol, on a where-is / literal question, that the question quotes as written.
[[nodiscard]] inline bool findLiteralRule( std::string_view q, const QuestionSubject& s )
{
    return s.symbol.empty() && !s.literal.empty() && ( s.cue == "where-defined" || s.cue == "literal" ) && quotesExactly( q, s.literal );
}

// Rule 4's symbol: rule E's unless the question excludes it, else the subject when the question spells it in backticks (never on
// a #635 graph form, whose block answers it).
[[nodiscard]] inline std::string ruleFourSymbol( std::string_view q, const QuestionSubject& s )
{
    std::string e = extractSymbol( q );
    if( !e.empty() && std::ranges::find( s.negatives, e ) == s.negatives.end() )
    {
        return e;
    }
    return s.graphForm || !spelledInBackticks( q, s.symbol ) ? std::string() : s.symbol;
}
} // namespace detail

// Rules 1-4 above. `s` is what QSUBJECT read and bound for `q`.
[[nodiscard]] inline RouteDecision decideWithSubject( std::string_view q, const QuestionSubject& s )
{
    const std::string lq = rw::routeLower( q );
    if( detail::asksCallees( lq ) || detail::asksPath( lq ) )
    {
        return {};
    }
    const RouteKind kind = kindOf( q );
    if( const std::optional<RouteDecision> where = detail::whereDefinedRule( lq, kind, s ) )
    {
        return *where;
    }
    if( detail::findLiteralRule( q, s ) )
    {
        return { RouteKind::FindLiteral, s.literal };
    }
    if( detail::quotesLiteral( q ) || kind == RouteKind::None )
    {
        return {};
    }
    RouteDecision d{ kind, detail::ruleFourSymbol( q, s ) };
    return d.sym.empty() ? RouteDecision{} : d;
}

namespace detail
{
inline constexpr std::string_view kTestWords[] = { "test", "tests", "testing" };
inline constexpr std::string_view kChangeWords[] = {
    "change", "changes", "changed", "changing", "edit", "edits", "edited", "editing",
    "modify", "modifies", "modified", "modifying", "touch", "touches", "touched", "touching" };

[[nodiscard]] inline std::string_view trimPathToken( std::string_view tok ) noexcept
{
    const std::size_t first = tok.find_first_not_of( "([{\"'`" );
    if( first == std::string_view::npos )
    {
        return {};
    }
    const std::size_t last = tok.find_last_not_of( ".,;:?!)]}\"'`" );
    if( last == std::string_view::npos || last < first )
    {
        return {};
    }
    tok = tok.substr( first, last - first + 1 );
    while( tok.starts_with( "./" ) )
    {
        tok.remove_prefix( 2 );
    }
    return tok;
}
[[nodiscard]] inline bool hasFileExtension( std::string_view tok ) noexcept
{
    const std::size_t dot = tok.rfind( '.' );
    if( dot == 0 || dot == std::string_view::npos )
    {
        return false;
    }
    const std::size_t extLen = tok.size() - dot - 1;
    return extLen >= 1 && extLen <= 10 && tok.find_first_not_of( "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", dot + 1 ) == std::string_view::npos;
}
} // namespace detail

// #934: whether the question asks which tests to run for a changed file, respecting the existing
// callees, call-path and quoted-literal vetoes. Checked on guardText so words inside a file path
// (e.g. `tests/foo.py`) never self-trigger the test or change cue.
[[nodiscard]] inline bool asksAffectedTests( std::string_view q )
{
    const std::string lq = rw::routeLower( q );
    if( detail::asksCallees( lq ) || detail::asksPath( lq ) || detail::quotesLiteral( q ) )
    {
        return false;
    }
    const std::string g = detail::guardText( lq );
    return detail::hasAnyCue( g, detail::kTestWords, /*wholeWord=*/true )
        && detail::hasAnyCue( g, detail::kChangeWords, /*wholeWord=*/true );
}

// #934: path-shaped spans (backticked or bare) in `q`, strictly in source order with duplicates
// dropped. The caller checks which candidate names an indexed file.
[[nodiscard]] inline std::vector<std::string> extractFilePaths( std::string_view q )
{
    std::vector<std::string>             paths;
    std::unordered_set<std::string_view> seen;
    for( std::size_t at = 0; at < q.size(); )
    {
        const std::size_t      end = std::min( q.find_first_of( " \t\n\r\f\v", at ), q.size() );
        const std::string_view tok = detail::trimPathToken( q.substr( at, end - at ) );
        at                         = end + 1;
        if( tok.empty() || ( !detail::pathShaped( tok ) && !detail::hasFileExtension( tok ) ) )
        {
            continue;
        }
        if( seen.insert( tok ).second )
        {
            paths.emplace_back( tok );
        }
    }
    return paths;
}

} // namespace rw::forroute
