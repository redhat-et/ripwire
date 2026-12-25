#pragma once
// questionclass.h — T4 CLASS-SIGNAL, report-only: does a --for question read as "where is X defined"?
//
// WHY. A lookup answer that knows its question asks for a definition can say so on its root (class="where-defined"), and an
// agent (or a later page-1 rule) can key on it. The class is a CUE RULE over the question's words, nothing else: no index,
// no route, no model.
//
// WHICH RULE. The frozen stage-0 rule (FABLE-NEXT-SET P0-4, work/rule.py sha256 5b4ff5ba…, ver=1) plus the P0-4b v2 guards
// (b/rule2.py), ported clause for clause. Only ONE class is printed: where-defined held 61/65 on 344 unseen DEV questions under
// the frozen rule (Wilson lower bound 85 %) and 72/74 under v2; every other class fell to 20-26 % precision there, so it prints
// nothing — never a guessed class. The rest of the rule runs only because v2's guards read v1's verdict (a question v1 calls
// who-calls is never where-defined, and v2 can turn a where-defined verdict into how-it-works). The class set below is that
// rule's, so a later card can open another class by measurement without re-porting it.
//
// WHAT IT READS. The question as typed, ASCII-lowercased. `\b` is Python's ASCII reading (a word character is [A-Za-z0-9_]);
// a non-ASCII byte is not a word character (curly quotes and dashes are not; a non-ASCII letter would be — the questions the
// rule was measured on carry none inside a cue word).
#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "forroute.h"          // detail::isBoundary / occursWhere — Python's \b (the rule is Python re, Unicode \w); lexical.h routeLower
#include "infra/shellword.h"  // trimView — strip both ends
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

namespace rw::qclass
{

enum class QClass : unsigned char
{
    Other,
    Orient,
    Edit,
    DeadCode,
    HowItWorks,
    FindLiteral,
    BlastRadius,
    WhoCalls,
    WhereDefined,
};

namespace detail
{
// `\s` (ASCII): the bytes Python's str.strip() and `\s` agree on for the questions measured
inline constexpr std::string_view kSpace = " \t\n\r\f\v";
// \b at byte offset `i` of `s`: a word character on exactly one side (Python's reading, non-ASCII letters included)
inline bool boundary( std::string_view s, std::size_t i ) noexcept
{
    return rw::forroute::detail::isBoundary( s, i );
}
// the first position at or after `from` where `w` sits with the PATTERN `\bw` (lead) and / or `w\b` (tail) holding, or npos
inline std::size_t firstAt( std::string_view s, std::string_view w, bool lead, bool tail, std::size_t from = 0 ) noexcept
{
    for( std::size_t at = s.find( w, from ); at != std::string_view::npos; at = s.find( w, at + 1 ) )
    {
        if( ( !lead || boundary( s, at ) ) && ( !tail || boundary( s, at + w.size() ) ) )
        {
            return at;
        }
    }
    return std::string_view::npos;
}
// does `s` hold `w` where `\bw` (lead) and / or `w\b` (tail) holds?
inline bool hasAt( std::string_view s, std::string_view w, bool lead, bool tail ) noexcept
{
    return firstAt( s, w, lead, tail ) != std::string_view::npos;
}
// `\b(w1|w2|...)\b`
template<std::size_t N>
inline bool anyWord( std::string_view s, const std::array<std::string_view, N>& words ) noexcept
{
    return std::ranges::any_of( words, [ & ]( std::string_view w ) { return hasAt( s, w, true, true ); } );
}
// the first position at or after `from` where `\bw\b` matches, or npos
inline std::size_t wordAt( std::string_view s, std::string_view w, std::size_t from = 0 ) noexcept
{
    return firstAt( s, w, true, true, from );
}
// `^\s*` then the rest at the first non-space byte
inline std::string_view afterLeadingSpace( std::string_view s ) noexcept
{
    return s.substr( std::min( s.find_first_not_of( kSpace ), s.size() ) );
}

// rule.py transitive(l)
inline bool transitive( std::string_view l ) noexcept
{
    for( const std::string_view c : { "transitive", "level by level", "call levels", "depend on", "depends on" } )
    {
        if( l.contains( c ) )
        {
            return true;
        }
    }
    // \bhops?\b or hops?\b: "hop" or "hops" with a boundary after (the second pattern has no lead boundary, so it subsumes the first)
    for( std::size_t at = l.find( "hop" ); at != std::string_view::npos; at = l.find( "hop", at + 1 ) )
    {
        if( boundary( l, at + 3 ) || ( at + 3 < l.size() && l[at + 3] == 's' && boundary( l, at + 4 ) ) )
        {
            return true;
        }
    }
    // up to (two|three|\d)
    for( std::size_t at = l.find( "up to " ); at != std::string_view::npos; at = l.find( "up to ", at + 1 ) )
    {
        const std::string_view rest = l.substr( at + 6 );
        if( rest.starts_with( "two" ) || rest.starts_with( "three" ) || ( !rest.empty() && strkern::isAsciiDigit( rest[0] ) ) )
        {
            return true;
        }
    }
    return hasAt( l, "trace", true, true );
}
// rule.py where_used(l)
inline bool whereUsed( std::string_view l ) noexcept
{
    static constexpr std::array<std::string_view, 10> kUse{ "usage", "usages", "reference", "references", "referenced", "referencing",
                                                            "pass", "passes", "passed", "passing" };
    if( anyWord( l, kUse ) )
    {
        return true;
    }
    static constexpr std::array<std::string_view, 6> kApply{ "apply", "applies", "applied", "invoke", "invokes", "invoked" };
    static constexpr std::array<std::string_view, 3> kHowDo{ "how does", "how did", "how do" };
    if( anyWord( l, kApply ) && !anyWord( l, kHowDo ) )
    {
        return true;
    }
    if( hasAt( l, "decorat", true, false ) )
    {
        return true;
    }
    // \bused\b(?!\s+by\b)
    for( std::size_t at = wordAt( l, "used" ); at != std::string_view::npos; at = wordAt( l, "used", at + 1 ) )
    {
        std::size_t j = at + 4;
        std::size_t k = j;
        while( k < l.size() && kSpace.contains( l[k] ) )
        {
            ++k;
        }
        const bool byFollows = k > j && l.substr( k ).starts_with( "by" ) && boundary( l, k + 2 );
        if( !byFollows )
        {
            return true;
        }
    }
    // \bwhere is\b[^?]*\buse, in ONE pass (CodeRabbit #866: a rescan per phrase was quadratic on pasted text): a whole-word "where is"
    // arms the match from its end, a '?' after that disarms it, and a "use" at a word start while armed is the match
    std::size_t armedFrom = std::string_view::npos;
    for( std::size_t i = 0; i < l.size(); ++i )
    {
        const std::string_view rest = l.substr( i );
        if( armedFrom != std::string_view::npos && i >= armedFrom )
        {
            if( l[i] == '?' )
            {
                armedFrom = std::string_view::npos;
            }
            else if( rest.starts_with( "use" ) && boundary( l, i ) )
            {
                return true;
            }
        }
        if( armedFrom == std::string_view::npos && rest.starts_with( "where is" ) && boundary( l, i ) && boundary( l, i + 8 ) )
        {
            armedFrom = i + 8;
        }
    }
    return false;
}
// rule.py call_word(l): \bcall(s|ed|ers?)?\b
inline bool callWord( std::string_view l ) noexcept
{
    static constexpr std::array<std::string_view, 5> kCall{ "call", "calls", "called", "caller", "callers" };
    return anyWord( l, kCall );
}
enum class Kind : unsigned char { None, Transitive, DirectRadius, WhereUsed, WhoCalls };
inline Kind kindOf( std::string_view l ) noexcept
{
    if( transitive( l ) )
    {
        return Kind::Transitive;
    }
    for( const std::string_view c : { "blast radius", "what breaks", "at risk", "affected", "must change", "have to change", "which files" } )
    {
        if( l.contains( c ) )
        {
            return Kind::DirectRadius;
        }
    }
    if( whereUsed( l ) )
    {
        return Kind::WhereUsed;
    }
    return callWord( l ) ? Kind::WhoCalls : Kind::None;
}
// `(chain|path)s?\b` at byte k
inline bool chainOrPathAt( std::string_view l, std::size_t k ) noexcept
{
    for( const std::string_view tail : { "chain", "path" } )
    {
        if( !l.substr( k ).starts_with( tail ) )
        {
            continue;
        }
        const std::size_t e = k + tail.size();
        if( boundary( l, e ) || ( e < l.size() && l[e] == 's' && boundary( l, e + 1 ) ) )
        {
            return true;
        }
    }
    return false;
}
// `\b(call|code|execution)[- ]?(chain|path)s?\b`
inline bool callPathPhrase( std::string_view l )
{
    for( const std::string_view head : { "call", "code", "execution" } )
    {
        const bool hit = rw::forroute::detail::occursWhere( l, head, [ & ]( std::size_t at )
        {
            if( !boundary( l, at ) )
            {
                return false;
            }
            const std::size_t j   = at + head.size();
            const bool        sep = j < l.size() && ( l[j] == '-' || l[j] == ' ' );
            return chainOrPathAt( l, j ) || ( sep && chainOrPathAt( l, j + 1 ) );
        } );
        if( hit )
        {
            return true;
        }
    }
    return false;
}
// `\s+(from|between)\b` at byte e
inline bool fromOrBetweenAfterSpace( std::string_view l, std::size_t e ) noexcept
{
    std::size_t k = e;
    while( k < l.size() && kSpace.contains( l[k] ) )
    {
        ++k;
    }
    if( k == e )
    {
        return false;   // \s+ needs one
    }
    for( const std::string_view w : { "from", "between" } )
    {
        if( l.substr( k ).starts_with( w ) && boundary( l, k + w.size() ) )
        {
            return true;
        }
    }
    return false;
}
// `\b(chain|path)s?\s+(from|between)\b`
inline bool pathFromPhrase( std::string_view l )
{
    for( const std::string_view head : { "chain", "path" } )
    {
        const bool hit = rw::forroute::detail::occursWhere( l, head, [ & ]( std::size_t at )
        {
            if( !boundary( l, at ) )
            {
                return false;
            }
            const std::size_t e = at + head.size();
            return fromOrBetweenAfterSpace( l, e ) || ( e < l.size() && l[e] == 's' && fromOrBetweenAfterSpace( l, e + 1 ) );
        } );
        if( hit )
        {
            return true;
        }
    }
    return false;
}
// rule.py asks_path(l): \b(call|code|execution)[- ]?(chain|path)s?\b | \b(chain|path)s?\s+(from|between)\b
inline bool asksPath( std::string_view l )
{
    return callPathPhrase( l ) || pathFromPhrase( l );
}
// rule.py quotes_literal(q): a backtick span blanked, then "…\S…" or “…\S…” (Python: [^"]* crosses newlines)
inline bool quotesLiteral( std::string_view q )
{
    std::string t;
    t.reserve( q.size() );
    for( std::size_t i = 0; i < q.size(); ++i )
    {
        if( q[i] == '`' )
        {
            std::size_t j = i + 1;
            while( j < q.size() && q[j] != '`' && q[j] != '\n' )
            {
                ++j;
            }
            if( j < q.size() && q[j] == '`' && j > i + 1 )
            {
                t += ' ';
                i = j;
                continue;
            }
        }
        t += q[i];
    }
    const auto pairWithInk = [ & ]( std::string_view open, std::string_view close )
    {
        for( std::size_t a = t.find( open ); a != std::string::npos; a = t.find( open, a + 1 ) )
        {
            const std::size_t from = a + open.size();
            const std::size_t b    = t.find( close, from );
            if( b == std::string::npos )
            {
                return false;
            }
            for( std::size_t k = from; k < b; ++k )
            {
                if( !kSpace.contains( t[k] ) )
                {
                    return true;
                }
            }
            // re.search moves the open quote forward: a blank pair "…" lets the closing quote open the next try
        }
        return false;
    };
    return pairWithInk( "\"", "\"" ) || pairWithInk( "\xE2\x80\x9C", "\xE2\x80\x9D" );
}
// rule.py has_symbol(q): `[^`\n]+`
inline bool hasSymbol( std::string_view q ) noexcept
{
    for( std::size_t i = q.find( '`' ); i != std::string_view::npos; i = q.find( '`', i + 1 ) )
    {
        std::size_t j = i + 1;
        while( j < q.size() && q[j] != '`' && q[j] != '\n' )
        {
            ++j;
        }
        if( j < q.size() && q[j] == '`' && j > i + 1 )
        {
            return true;
        }
    }
    return false;
}
// the line `text[ls, end)`: the earliest end of a cue word on it, then an outcome word at or after that end
inline bool errorRaisedOnLine( std::string_view text, std::size_t ls ) noexcept
{
    std::size_t from = std::string_view::npos;
    for( const std::string_view a : { "error", "string", "message", "text" } )
    {
        if( const std::size_t at = wordAt( text, a, ls ); at != std::string_view::npos )
        {
            from = std::min( from, at + a.size() );
        }
    }
    return from != std::string_view::npos
        && ( wordAt( text, "raised", from ) != std::string_view::npos || wordAt( text, "produced", from ) != std::string_view::npos );
}
// `\b(error|string|message|text)\b.*\b(raised|produced)\b` (. stops at a newline). One pass per line: the earliest end of a cue word
// on the line is the only start that matters (any later cue's outcome follows it too), so a line of repeated cue words with no
// outcome word is read once, never once per cue (CodeRabbit #866).
inline bool errorRaised( std::string_view l ) noexcept
{
    for( std::size_t ls = 0; ls <= l.size(); )
    {
        const std::size_t nl = std::min( l.find( '\n', ls ), l.size() );
        if( errorRaisedOnLine( l.substr( 0, nl ), ls ) )   // absolute offsets: \b sees the '\n' before the line
        {
            return true;
        }
        ls = nl + 1;
    }
    return false;
}
}   // namespace detail

// rule.py classify(q, ver=1), the frozen rule
inline QClass classifyV1( std::string_view q )
{
    using namespace detail;
    const std::string      lower = rw::routeLower( q );
    const std::string_view l     = lower;
    if( hasAt( l, "orient me", true, true ) )
    {
        return QClass::Orient;
    }
    // \b(i want to|i need to|i'd like to) (add|write|create|implement|build) — no boundary after the verb, as written
    for( const std::string_view lead : { "i want to ", "i need to ", "i'd like to " } )
    {
        for( std::size_t at = l.find( lead ); at != std::string_view::npos; at = l.find( lead, at + 1 ) )
        {
            const std::string_view rest = l.substr( at + lead.size() );
            if( boundary( l, at ) && ( rest.starts_with( "add" ) || rest.starts_with( "write" ) || rest.starts_with( "create" ) || rest.starts_with( "implement" )
                                       || rest.starts_with( "build" ) ) )
            {
                return QClass::Edit;
            }
        }
    }
    if( l.contains( "which files define" ) || l.contains( "where do tests" ) || l.contains( "where do its tests" ) )
    {
        return QClass::Edit;
    }
    static constexpr std::array<std::string_view, 6> kOrient{ "map of this", "orient me", "entry point", "entry points", "where do i start", "where should i start" };
    if( anyWord( l, kOrient ) )
    {
        return QClass::Orient;
    }
    if( hasAt( l, "never called", true, true ) || hasAt( l, "never used", true, true ) || l.contains( "dead code" ) || l.contains( "nothing uses" )
        || hasAt( l, "unused", true, true ) || l.contains( "no callers" ) )
    {
        return QClass::DeadCode;
    }
    if( asksPath( l ) )
    {
        return QClass::HowItWorks;
    }
    Kind k = kindOf( l );
    if( quotesLiteral( q ) || hasAt( l, "find every place", true, true ) || errorRaised( l ) )
    {
        return QClass::FindLiteral;
    }
    static constexpr std::array<std::string_view, 4> kBlast{ "safe to", "which test files", "what depends", "blast radius" };
    if( k == Kind::Transitive || k == Kind::DirectRadius || anyWord( l, kBlast ) )
    {
        return QClass::BlastRadius;
    }
    if( k == Kind::WhereUsed && !hasSymbol( q ) )   // ver 1: a where-used cue needs a bound code-spelled subject
    {
        k = Kind::None;
    }
    if( k == Kind::WhoCalls || k == Kind::WhereUsed )
    {
        return QClass::WhoCalls;
    }
    const std::string_view lead = afterLeadingSpace( l );
    if( ( ( lead.starts_with( "where is" ) && boundary( lead, 8 ) ) || ( lead.starts_with( "where are" ) && boundary( lead, 9 ) ) )
        || hasAt( l, "defined", true, true ) )
    {
        return QClass::WhereDefined;
    }
    for( const std::string_view w : { "how", "why", "what happens" } )
    {
        if( lead.starts_with( w ) && boundary( lead, w.size() ) )
        {
            return QClass::HowItWorks;
        }
    }
    return QClass::Other;
}

namespace detail
{
// The bytes of the whitespace character at byte `i` of UTF-8 `s` as Python's str.split() reads it (str.isspace: the ASCII kSpace, the
// separators \x1c-\x1f, U+0085, U+00A0, U+1680, U+2000-U+200A, U+2028, U+2029, U+202F, U+205F, U+3000); 0 when it is not one.
inline std::size_t splitSpaceAt( std::string_view s, std::size_t i ) noexcept
{
    const auto b = [ & ]( std::size_t k ) { return i + k < s.size() ? static_cast<unsigned char>( s[i + k] ) : 0u; };
    const unsigned c0 = b( 0 );
    if( c0 < 0x80 )
    {
        return ( kSpace.contains( char( c0 ) ) || ( c0 >= 0x1c && c0 <= 0x1f ) ) ? 1 : 0;
    }
    if( c0 == 0xc2 )
    {
        return b( 1 ) == 0x85 || b( 1 ) == 0xa0 ? 2 : 0;
    }
    const unsigned c1 = b( 1 );
    const unsigned c2 = b( 2 );
    const bool     ws = ( c0 == 0xe1 && c1 == 0x9a && c2 == 0x80 )                                                        // U+1680
                     || ( c0 == 0xe2 && c1 == 0x80 && ( ( c2 >= 0x80 && c2 <= 0x8a ) || c2 == 0xa8 || c2 == 0xa9 || c2 == 0xaf ) )   // U+2000-200A 2028 2029 202F
                     || ( c0 == 0xe2 && c1 == 0x81 && c2 == 0x9f )                                                           // U+205F
                     || ( c0 == 0xe3 && c1 == 0x80 && c2 == 0x80 );                                                          // U+3000
    return ws ? 3 : 0;
}
// len(l.split()): Python splits on Unicode whitespace (CodeRabbit #866: words joined by U+00A0 counted as one), so this does too
inline std::size_t wordCount( std::string_view l ) noexcept
{
    std::size_t words  = 0;
    bool        inWord = false;
    for( std::size_t i = 0; i < l.size(); )
    {
        const std::size_t space = splitSpaceAt( l, i );
        words += ( space == 0 && !inWord ) ? 1 : 0;
        inWord = space == 0;
        i += space == 0 ? 1 : space;
    }
    return words;
}
// `^what does\b.*\bcalls?\s*\??$` — forward callees, not callers
inline bool asksForwardCalls( std::string_view l ) noexcept
{
    if( !( l.starts_with( "what does" ) && boundary( l, 9 ) ) )
    {
        return false;
    }
    std::string_view t = l;
    if( t.ends_with( '?' ) )
    {
        t.remove_suffix( 1 );
    }
    while( !t.empty() && kSpace.contains( t.back() ) )
    {
        t.remove_suffix( 1 );
    }
    std::size_t at = std::string_view::npos;
    if( t.ends_with( "calls" ) && t.size() >= 5 && boundary( t, t.size() - 5 ) )
    {
        at = t.size() - 5;
    }
    else if( t.ends_with( "call" ) && t.size() >= 4 && boundary( t, t.size() - 4 ) )
    {
        at = t.size() - 4;
    }
    return at != std::string_view::npos && at >= 9 && l.substr( 9, at - 9 ).find( '\n' ) == std::string_view::npos;
}
// `\bwhich .{0,40}\b(runs|handles|performs|finally)\b` (`.` stops at a newline)
inline bool whichRuns( std::string_view l ) noexcept
{
    return rw::forroute::detail::occursWhere( l, "which ", [ & ]( std::size_t at )
    {
        if( !boundary( l, at ) )
        {
            return false;
        }
        // `.{0,40}` counts CHARACTERS (Python str), not bytes: the gap walks UTF-8 code points (a continuation byte 10xxxxxx joins
        // the one before it), up to 40 of them and never across a newline (CodeRabbit #866: 25 x `é` is 26 characters, 51 bytes)
        std::size_t k = at + 6;
        for( std::size_t chars = 0;; ++chars )
        {
            for( const std::string_view w : { "runs", "handles", "performs", "finally" } )
            {
                if( boundary( l, k ) && l.substr( k ).starts_with( w ) && boundary( l, k + w.size() ) )
                {
                    return true;
                }
            }
            if( chars == 40 || k >= l.size() || l[k] == '\n' )
            {
                return false;
            }
            ++k;
            while( k < l.size() && ( static_cast<unsigned char>( l[k] ) & 0xC0u ) == 0x80u )
            {
                ++k;
            }
        }
    } );
}
// a chain / mechanism question: each hop, call path, common caller, "actually runs", which … runs
inline bool asksChain( std::string_view l ) noexcept
{
    static constexpr std::array<std::string_view, 7> kChainWords{ "each hop", "every hop", "call path", "call chain", "chain of", "lowest", "common caller" };
    for( const std::string_view w : kChainWords )
    {
        // \b(each|every) hop\b | \bcall (path|chain)\b | \bchain of\b | \blowest\b | \bcommon caller (no tail boundary)
        if( hasAt( l, w, true, w != "common caller" ) )
        {
            return true;
        }
    }
    static constexpr std::array<std::string_view, 6> kActually{ "actually run", "actually runs", "actually invoke", "actually invokes", "actually implemented",
                                                                "actually defined" };
    return anyWord( l, kActually ) || whichRuns( l );
}
// `\b(what|how|which|where|why|when|whose)\b` matches, left to right without overlap
inline std::size_t interrogatives( std::string_view l ) noexcept
{
    static constexpr std::array<std::string_view, 7> kInt{ "what", "how", "which", "where", "why", "when", "whose" };
    std::size_t ints = 0;
    for( std::size_t i = 0; i < l.size(); )
    {
        std::size_t step = 1;
        if( boundary( l, i ) && rw::namesplit::isIdentChar( l[i] ) )
        {
            for( const std::string_view w : kInt )
            {
                if( l.substr( i ).starts_with( w ) && boundary( l, i + w.size() ) )
                {
                    ++ints;
                    step = w.size();
                    break;
                }
            }
        }
        i += step;
    }
    return ints;
}
// rule2's lookup guard: a forward-call, chain or multi-part question that v1 read as a lookup is how-it-works (a literal search
// stays one unless two interrogatives ask more); nullopt: the guard does not fire
inline std::optional<QClass> lookupGuard( std::string_view l, QClass base, std::size_t words )
{
    if( asksForwardCalls( l ) || asksChain( l ) )
    {
        return QClass::HowItWorks;
    }
    const std::size_t ints = interrogatives( l );
    if( words > 38 || ints >= 3 || ( ints >= 2 && !l.starts_with( "where is" ) ) )
    {
        return ( base != QClass::FindLiteral || ints >= 2 ) ? QClass::HowItWorks : base;
    }
    return std::nullopt;
}
}   // namespace detail

// b/rule2.py classify(q): v1 plus the generic pre-guards (multi-part, forward-call, count, how-do-I questions)
inline QClass classifyV2( std::string_view q )
{
    using namespace detail;
    const std::string      lower = rw::routeLower( q );
    const std::string_view l     = rw::shellword::trimView( lower );
    const QClass           base  = classifyV1( q );
    if( l.starts_with( "how many" ) && boundary( l, 8 ) )
    {
        return QClass::Other;
    }
    for( const std::string_view w : { "how do i", "how can i", "how should i" } )
    {
        if( l.starts_with( w ) && boundary( l, w.size() ) )
        {
            return QClass::Edit;
        }
    }
    const std::size_t words  = wordCount( l );
    const bool        lookup = base == QClass::WhoCalls || base == QClass::BlastRadius || base == QClass::FindLiteral || base == QClass::WhereDefined;
    if( lookup )
    {
        if( const std::optional<QClass> guarded = lookupGuard( l, base, words ) )
        {
            return *guarded;
        }
    }
    // `^where (does|do)\b` with no other class, a short question: where something comes from
    if( base == QClass::Other && l.starts_with( "where " ) && words <= 22 )
    {
        const std::string_view rest = l.substr( 6 );
        if( ( rest.starts_with( "does" ) && boundary( rest, 4 ) ) || ( rest.starts_with( "do" ) && boundary( rest, 2 ) ) )
        {
            return QClass::WhereDefined;
        }
    }
    return base;
}

// THE ONE PRINTED CLASS: v2 says where-defined
inline bool questionIsWhereDefined( std::string_view q )
{
    return classifyV2( q ) == QClass::WhereDefined;
}

}   // namespace rw::qclass
