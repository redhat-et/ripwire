#pragma once

// querytemplate.h — strip issue-TEMPLATE scaffolding out of a long pasted --for query. A pure pre-pass over
// the query text: no corpus, no I/O, no scores.
//
// A pasted issue often spends most of its bytes on the tracker's own form rather than on the problem: a
// checklist of ticked `- [x] I have searched …` boxes, `<!-- instructions to the reporter -->` comments, and
// an environment collector's dump of version numbers. None of that names the code to change, and the
// repository's OWN meta files (the issue template, the contributing guide, the env-collector script) are
// written in exactly that vocabulary — so left in, the form outranks the problem.
//
// queryshape.h answers "is this text form-shaped" (a verdict the document tier reads). This header answers
// the other half: "which BYTES of it are form", and returns the query without them. It is deliberately
// STRUCTURAL — markdown markers and number density, never a vocabulary of template phrases — so it carries
// no natural-language or tracker-specific word list and cannot be fitted to one project's template.
//
// The text is cut into segments at four inline markers (inline, because callers routinely collapse the
// query's newlines to spaces, so "at a line start" is not something this pass may rely on):
//   <!-- … -->        a comment                    → dropped only when `-->` closes it and the opener is outside an
//                                                    inline `code` run; an unterminated or backticked `<!--` is prose
//                                                    ("HTML comments <!-- inside a script block…") and drops nothing
//   - [ ] / - [x]     a task-list item             → dropped, up to the next marker
//   # … ######        a heading, opening a section → dropped only when it is a bare label whose whole
//                                                    section was dropped (a checklist's own heading)
//   ``` … ```         a fenced block               → kept, unless it is a version dump (below)
// and any segment after the first that is a KEYED listing dense in version-shaped numbers
// (`PyTorch version: 2.3 … OS: … Python version: 3.10.12`) is a collector dump and is dropped, with the bare
// labels of its section. The first segment — the title, by construction of an issue paste — is never dropped.
//
// CONSERVATISM: the pass does nothing at all (returns empty → the caller keeps its own bytes) unless the
// query is long AND at least one segment was dropped, so a short or marker-free query ranks byte-for-byte
// as before. It also refuses to return a remainder too short to be a query.

#include "infra/jsonesc.h"   // isJsonWs — the same four whitespace bytes (space, tab, LF, CR)
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{
namespace querytemplate
{

inline constexpr std::size_t kMinQueryBytes    = 200;   // shorter than this is a phrase, not a pasted issue
inline constexpr std::size_t kMinKeptBytes     = 12;    // a remainder under this is no query — keep the original
inline constexpr std::size_t kMinVersionTokens = 4;     // a dump lists several versions, a sentence names one or two
inline constexpr std::size_t kWordsPerVersion  = 14;    // … at least one word in fourteen is such a number
inline constexpr std::size_t kMaxLabelWords    = 16;    // a heading segment longer than this carries section prose
inline constexpr std::size_t kMaxItemWords     = 32;    // a task-list item is a sentence; past this it has run into the body

enum class SegKind : std::uint8_t { Text, Heading, Checkbox, Comment, Fence };

struct Segment
{
    SegKind     kind  = SegKind::Text;
    std::size_t begin = 0;
    std::size_t end   = 0;
    bool        drop  = false;
    bool        dump  = false;   // a version dump — its section's bare labels go with it
};

namespace detail
{

using rw::isJsonWs;
inline bool isSpace( char c ) noexcept { return isJsonWs( c ); }
inline bool isDigit( char c ) noexcept { return strkern::isAsciiDigit( c ); }

inline bool atTokenStart( std::string_view t, std::size_t i ) noexcept { return i == 0 || isSpace( t[i - 1] ); }
inline bool atTokenEnd( std::string_view t, std::size_t i ) noexcept { return i >= t.size() || isSpace( t[i] ); }

// `- [ ]` / `- [x]` / `* [X]` as a token of its own → the marker's length, else 0.
inline std::size_t checkboxAt( std::string_view t, std::size_t i ) noexcept
{
    constexpr std::size_t kLen = 5;
    if( i + kLen > t.size() || !atTokenStart( t, i ) || !atTokenEnd( t, i + kLen ) )
    {
        return 0;
    }
    const bool bullet = ( t[i] == '-' || t[i] == '*' ) && t[i + 1] == ' ' && t[i + 2] == '[' && t[i + 4] == ']';
    const bool mark   = t[i + 3] == ' ' || t[i + 3] == 'x' || t[i + 3] == 'X';
    return ( bullet && mark ) ? kLen : 0;
}

// A run of 1..6 `#` as a token of its own → its length, else 0.
inline std::size_t headingAt( std::string_view t, std::size_t i ) noexcept
{
    if( t[i] != '#' || !atTokenStart( t, i ) )
    {
        return 0;
    }
    std::size_t n = 0;
    while( i + n < t.size() && t[i + n] == '#' )
    {
        ++n;
    }
    return ( n <= 6 && i + n < t.size() && isSpace( t[i + n] ) ) ? n : 0;
}

// The end of a bracketed span opened at `i` (`open` is there): just past the next `close`, or the end of the text.
inline std::size_t spanEnd( std::string_view t, std::size_t i, std::string_view open, std::string_view close ) noexcept
{
    const std::size_t e = t.find( close, i + open.size() );
    return e == std::string_view::npos ? t.size() : e + close.size();
}

// A run of one or two backticks at `i` (an inline `code` delimiter; three or more open a fence) → its length, else 0.
inline std::size_t inlineTickRunAt( std::string_view t, std::size_t i ) noexcept
{
    std::size_t n = 0;
    while( i + n < t.size() && t[i + n] == '`' )
    {
        ++n;
    }
    return n <= 2 ? n : 0;
}

// the positions that open a whitespace-separated word
inline std::size_t wordCount( std::string_view s ) noexcept
{
    return std::size_t( std::ranges::count_if( std::views::iota( std::size_t{ 0 }, s.size() ),
                                               [ s ]( std::size_t i ) noexcept { return !isSpace( s[i] ) && atTokenStart( s, i ); } ) );
}

// digits '.' digits — `2.3`, the head of `3.10.12`; counted non-overlapping, left to right.
inline std::size_t versionTokenCount( std::string_view s ) noexcept
{
    std::size_t count = 0;
    for( std::size_t i = 0; i < s.size(); )
    {
        if( !isDigit( s[i] ) )
        {
            ++i;
            continue;
        }
        std::size_t j = i;
        while( j < s.size() && isDigit( s[j] ) )
        {
            ++j;
        }
        if( j + 1 < s.size() && s[j] == '.' && isDigit( s[j + 1] ) )
        {
            ++count;
            ++j;
            while( j < s.size() && isDigit( s[j] ) )
            {
                ++j;
            }
        }
        i = j;
    }
    return count;
}

// `key:` tokens — a word of two or more bytes ending in a colon. A collector prints one per line it writes.
inline std::size_t keyTokenCount( std::string_view s ) noexcept
{
    std::size_t count = 0;
    for( std::size_t i = 1; i < s.size(); ++i )
    {
        count += ( s[i] == ':' && !isSpace( s[i - 1] ) && atTokenEnd( s, i + 1 ) ) ? 1u : 0u;
    }
    return count;
}

// A version dump is KEYED: several version numbers, at least as many `key:` labels as numbers, and dense.
// The key test is what keeps a traceback (interpreter paths carry `python3.10`), a log excerpt (IP addresses,
// timestamps) and a results table out — all number-dense, none of them key: value listings.
inline bool isVersionDump( std::string_view s ) noexcept
{
    const std::size_t versions = versionTokenCount( s );
    return versions >= kMinVersionTokens && keyTokenCount( s ) >= versions && versions * kWordsPerVersion >= wordCount( s );
}

// One pass over a task-list item's text, opened at `begin`, up to the next marker at `end`: where its first sentence ends
// (0: none after its first two words) and where its kMaxItemWords-th word stops it (`end`: it has no more words than that).
struct ItemScan
{
    std::size_t sentenceEnd = 0;
    std::size_t capEnd      = 0;
};
inline ItemScan scanItem( std::string_view t, std::size_t begin, std::size_t end ) noexcept
{
    std::size_t words = 0, sentenceEnd = 0, capEnd = end;
    for( std::size_t i = begin; i < end; ++i )
    {
        if( isSpace( t[i] ) || !atTokenStart( t, i ) )
        {
            continue;
        }
        if( ++words > kMaxItemWords )
        {
            capEnd = i;
            break;
        }
        const char before = i >= begin + 2 ? t[i - 2] : ' ';
        if( sentenceEnd == 0 && words > 2 && ( before == '.' || before == '?' || before == '!' ) )
        {
            sentenceEnd = i;
        }
    }
    return { sentenceEnd, capEnd };
}

// Where the task-list item opened at `begin` really ends, given that the next marker is at `end`. The caller's
// newlines are usually gone, so the LAST item of a list has no line end and would otherwise swallow the issue
// body that follows it: an item longer than kMaxItemWords stops at its first sentence end, or at that many words.
inline std::size_t itemEnd( std::string_view t, std::size_t begin, std::size_t end ) noexcept
{
    const auto [ sentenceEnd, capEnd ] = scanItem( t, begin, end );
    if( capEnd == end )
    {
        return end;
    }
    return sentenceEnd != 0 ? sentenceEnd : capEnd;
}

// The list's FINAL item (no checkbox follows it) stops at its line end when the newline survived, else at its first sentence
// end whatever its length: a short body after it ("- [x] I searched. The parser crashes …") is the issue, not the item.
inline std::size_t finalItemEnd( std::string_view t, std::size_t begin, std::size_t end ) noexcept
{
    if( const std::size_t nl = t.substr( begin, end - begin ).find( '\n' ); nl != std::string_view::npos )
    {
        return begin + nl;
    }
    const auto [ sentenceEnd, capEnd ] = scanItem( t, begin, end );
    return sentenceEnd != 0 ? sentenceEnd : capEnd;
}

// Where a task-list item opened at `begin` ends, given the next marker at `end` and that marker's kind.
inline std::size_t checkboxItemEnd( std::string_view t, std::size_t begin, std::size_t end, SegKind next ) noexcept
{
    return next == SegKind::Checkbox ? itemEnd( t, begin, end ) : finalItemEnd( t, begin, end );
}

// The inline `code` state after a backtick run of `ticks`: outside a span (0) the run opens one; inside, only a run of the
// opening length closes it, and any other run is text (``a ` b`` keeps its lone backtick).
inline std::size_t nextOpenTicks( std::size_t openTicks, std::size_t ticks ) noexcept
{
    if( openTicks == 0 )
    {
        return ticks;
    }
    return ticks == openTicks ? 0 : openTicks;
}

// The first `-->` at or after a position, remembered across calls: a search from `p` that found `c` answers every later start up
// to `c`, and one that found none answers every later start. Each `<!--` of a task asks with a growing start, so unclosed openers
// no longer each rescan the same tail (PR #1038 review: openers × query length).
struct CloserCache
{
    std::string_view t;
    std::size_t      from   = std::string_view::npos;
    std::size_t      closer = std::string_view::npos;

    std::size_t after( std::size_t start ) noexcept
    {
        if( from != std::string_view::npos && start >= from && ( closer == std::string_view::npos || start <= closer ) )
        {
            return closer;
        }
        from   = start;
        closer = t.find( "-->", start );
        return closer;
    }
};

// A comment opens at `i`: `<!--` that a later `-->` closes, outside an inline `code` run. An unterminated opener is prose
// ("HTML comments <!-- inside a script block …") and must not swallow the rest of the task; a backticked one is quoted markup.
inline bool commentAt( std::string_view t, std::size_t i, bool inlineCode, CloserCache& closers ) noexcept
{
    return !inlineCode && t.substr( i, 4 ) == "<!--" && closers.after( i + 4 ) != std::string_view::npos;
}

inline std::vector<Segment> segment( std::string_view t )
{
    std::vector<Segment> segs;
    SegKind              kind  = SegKind::Text;
    std::size_t          start = 0;
    const auto cut = [&]( std::size_t end, SegKind next )
    {
        const std::size_t item = kind == SegKind::Checkbox ? checkboxItemEnd( t, start, end, next ) : end;
        if( item < end )
        {
            segs.push_back( { SegKind::Checkbox, start, item, false } );
            kind  = SegKind::Text;
            start = item;
        }
        if( end > start )
        {
            segs.push_back( { kind, start, end, false } );
        }
        kind  = next;
        start = end;
    };
    // The backtick run that opened the inline `code` span the cursor is in, 0 outside one: a `<!--` inside is quoted markup, never
    // a comment. Only a run of the same length closes it, so ``a ` b`` keeps its lone backtick as text (PR #1038 review).
    std::size_t openTicks = 0;
    CloserCache closers{ t };
    for( std::size_t i = 0; i < t.size(); )
    {
        const bool fence = t.substr( i, 3 ) == "```";
        if( const std::size_t ticks = fence ? 0 : inlineTickRunAt( t, i ); ticks > 0 )
        {
            openTicks = nextOpenTicks( openTicks, ticks );
            i += ticks;
            continue;
        }
        const bool comment = !fence && commentAt( t, i, openTicks != 0, closers );
        if( fence || comment )
        {
            const std::size_t end = fence ? spanEnd( t, i, "```", "```" ) : spanEnd( t, i, "<!--", "-->" );
            cut( i, fence ? SegKind::Fence : SegKind::Comment );
            cut( end, SegKind::Text );
            i         = end;
            openTicks = 0;   // a code span never runs across a fence or a comment
            continue;
        }
        const std::size_t box  = checkboxAt( t, i );
        const std::size_t head = box == 0 ? headingAt( t, i ) : 0;
        if( box + head > 0 )
        {
            cut( i, box > 0 ? SegKind::Checkbox : SegKind::Heading );
            i += box + head;
            continue;
        }
        ++i;
    }
    cut( t.size(), SegKind::Text );
    return segs;
}

inline bool bareLabel( std::string_view t, const Segment& s ) noexcept
{
    return wordCount( t.substr( s.begin, s.end - s.begin ) ) <= kMaxLabelWords;
}

// One section — the heading segment at `first` and its body up to `last`. Two things go beyond what was
// already marked: the heading, when it is a bare label and its whole body went (a checklist's own heading);
// and, in a section that holds a version dump, every bare label around the dump (the heading, a placeholder
// fence, a closing tag) — an environment section is its dump, and what is left of it names only the collector.
inline void markSection( std::string_view t, std::vector<Segment>& segs, std::size_t first, std::size_t last )
{
    std::size_t dropped = 0;
    bool        hasDump = false;
    for( std::size_t k = first; k < last; ++k )
    {
        dropped += ( k > first && segs[k].drop ) ? 1u : 0u;
        hasDump = hasDump || segs[k].dump;
    }
    const std::size_t body = last - first - 1;
    for( std::size_t k = first; k < last; ++k )
    {
        const bool emptied = k == first && body > 0 && dropped == body;
        if( !segs[k].drop && ( hasDump || emptied ) && bareLabel( t, segs[k] ) )
        {
            segs[k].drop = true;
        }
    }
}

// Mark what is form: every checkbox item and comment, every later segment that is a version dump, and then
// what markSection adds per section. The segments before the first heading (the title) are no section.
// → whether anything was marked.
inline bool markBoilerplate( std::string_view t, std::vector<Segment>& segs )
{
    bool any = false;
    for( std::size_t i = 0; i < segs.size(); ++i )
    {
        Segment& s = segs[i];
        s.dump = i > 0 && isVersionDump( t.substr( s.begin, s.end - s.begin ) );
        s.drop = s.dump || s.kind == SegKind::Checkbox || s.kind == SegKind::Comment;
        any    = any || s.drop;
    }
    for( std::size_t i = 0; any && i < segs.size(); )
    {
        std::size_t next = i + 1;
        while( next < segs.size() && segs[next].kind != SegKind::Heading )
        {
            ++next;
        }
        if( segs[i].kind == SegKind::Heading )
        {
            markSection( t, segs, i, next );
        }
        i = next;
    }
    return any;
}

} // namespace detail

// The task the rankers read: the stripped text when the pass applied (`stripped` non-empty), else the caller's own bytes.
inline std::string_view taskAfterStrip( const std::string& stripped, std::string_view raw ) noexcept
{
    return stripped.empty() ? raw : std::string_view( stripped );
}

// The query with its template scaffolding removed, or EMPTY when the pass does not apply (short query, no
// form segment found, or nothing worth keeping) — the caller then ranks its own bytes unchanged.
inline std::string stripBoilerplate( std::string_view query )
{
    if( query.size() < kMinQueryBytes )
    {
        return {};
    }
    std::vector<Segment> segs = detail::segment( query );
    if( !detail::markBoilerplate( query, segs ) )
    {
        return {};
    }
    std::string out;
    out.reserve( query.size() );
    for( const Segment& s : segs )
    {
        if( s.drop )
        {
            continue;
        }
        if( !out.empty() && !detail::isSpace( out.back() ) && !detail::isSpace( query[s.begin] ) )
        {
            out.push_back( ' ' );   // a dropped span must not weld its two neighbours into one word
        }
        out.append( query.substr( s.begin, s.end - s.begin ) );
    }
    while( !out.empty() && detail::isSpace( out.back() ) )
    {
        out.pop_back();
    }
    return out.size() >= kMinKeptBytes ? out : std::string{};
}

} // namespace querytemplate
} // namespace rw
