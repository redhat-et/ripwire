#pragma once
// forliteralrank.h — LITERAL-SITE LIFT + TRACE-FRAME LIFT: two rank-side anchors for a --for task that is pasted issue prose.
//
// WHY. An issue quotes what the program printed: an error message (`ValueError: Order of columns does not match`), a
// docstring line, a traceback (`File "pkg/mod.py", line 12, in build`). The ranked answer reads all of it as WORDS: the
// message's words are spread over every function that shares them, and the one function whose body HOLDS the message
// byte for byte, or the frame the traceback names, ranks with the pack. forliteral.h already finds the sites of a quoted
// literal, but it prints them as a <lit> block after the ranked rows (and not at all in --format=candidates); the ranking
// itself never sees them. A pasted traceback is read by queryshape.h line by line, so a traceback whose newlines were
// folded to spaces (an issue body passed as one --for argument) names no frame at all.
//
// WHAT. Two bounded lifts on lensRank, both after the B8 mention anchor, both under its score contract (a lifted symbol
// lands strictly BELOW the current top score, a higher score is never lowered):
//   * LITERAL SITE: word runs of kLitRankMinWords+ plain words read from the task's "double-quoted" spans, `backticked`
//     spans and the text after an `Error:` / `Exception:` / `Warning:` cue (placeholders, numbers and punctuation END a
//     run: what the program interpolated is not in the source). Every run is scanned byte-exact over the indexed files in
//     ONE corpus pass (search.h grepCollectEach); a run whose sites sit in at most kLitRankMaxOwners definitions of SOURCE
//     files (filter.h pathTierOf; a test or doc site anchors nothing) lifts those definitions. A run with more owners or
//     more than kLitRankMaxSites source sites is prose, not one message, and lifts nothing.
//   * TRACE FRAME: `File "<path>", line N, in <name>` (CPython) and `at <name> (<path>:L:C)` (V8) frames, read from the
//     flat text so a folded traceback still parses. A frame's path is matched to an indexed file by its trailing path
//     components (kTraceFrameMinComponents+, the best match unique): a frame in an installed third-party package or the
//     standard library matches no indexed file and is ignored without a path-name rule. The INNERMOST in-corpus frames
//     are taken first (CPython prints the innermost last, V8 first); the frame's function in that file is lifted.
//   Only these two frame spellings: they are the ones that carry file AND function on one line and survive whitespace
//   folding unambiguously. tracein.h's line-anchored formats (compiler diagnostics, sanitizer reports) need the newline.
//
// CONTRACT.
//   * INERT WITHOUT A LITERAL OR A FRAME — no qualifying run and no frame: no scan, lensRank untouched, byte-identical.
//   * BOUNDED — at most kLitRankMaxPatterns runs and as many windows scanned (one corpus pass); kLineAnchorMaxLifts + kTraceFrameMaxLifts +
//     kLitRankMaxLifts lifts.
//   * DETERMINISTIC — runs in (bytes desc, text order); a run's owners in content-key order (graph.h symbolContentKey: path, line, name,
//     byte range; the id last), never the scan's hit order; no hashing.
//   * COMPLETE SCANS ONLY — a run whose scan is not clean (search.h GrepCollection::cleanScan: an unreadable file, a failed worker, the hit
//     budget) lifts nothing: a partial hit list can pass the owner and site limits the complete one fails. An unreadable file or a failed
//     worker is disclosed in the note (siteSkippedIncomplete); a budget cut is the too-many-hits case, prose, and needs no reason.
//   * RIPWIRE_NO_LITERAL_LIFT=1 / RIPWIRE_NO_TRACE_FRAME_LIFT=1 turn each off (the ablation switches).
// Reads file bytes through the grep verb's own reader (ranking-side: nothing here changes extraction or the cache key).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "filter.h"            // pathTierOf / isTestSymbol
#include "forinfile.h"          // kBodiedDefKinds — the kinds an edit lands in
#include "infra/emit.h"        // formatTo
#include "infra/namesplit.h"   // isIdentChar
#include "infra/sortutil.h"    // svLess — dropRepeatedRuns' text order
#include "infra/tablelookup.h" // inSet
#include "model.h"
#include "search.h"            // grepCollectEach / grepEnrich
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

namespace rw
{

inline constexpr std::size_t kLitRankMinWords    = 3;     // a run shorter than this is a phrase any file holds
inline constexpr std::size_t kLitRankMinBytes    = 16;
inline constexpr std::size_t kLitRankMaxSpan     = 400;   // a quoted span longer than this is a pasted block, read run by run all the same, but its close is not looked for further
inline constexpr std::size_t kLitRankCueBytes    = 160;   // text read after an Error:/Exception:/Warning: cue
inline constexpr std::size_t kLitRankMaxPatterns = 6;     // whole runs scanned, longest first; and as many of their one-word-shorter windows
inline constexpr std::size_t kLitRankMaxRawHits  = 64;    // a run with more sites corpus-wide (any tier) is prose
inline constexpr std::size_t kLitRankMaxSites    = 6;     // ...and so is one with more SOURCE sites than this
inline constexpr std::size_t kLitRankMaxOwners   = 3;     // definitions one run may lift
inline constexpr std::size_t kLitRankMaxLifts    = 4;     // definitions all runs together may lift
inline constexpr std::size_t kTraceFrameMaxFrames     = 32;   // frames read from the text
inline constexpr std::size_t kTraceFrameMaxLifts      = 3;    // innermost in-corpus frames lifted
inline constexpr std::size_t kTraceFrameMinComponents = 2;    // trailing path components a frame path and an indexed file must share (dir/file.ext)
inline constexpr std::size_t kLineAnchorMaxAnchors    = 16;   // `path#L..` / `path:N` marks read from the text
inline constexpr std::size_t kLineAnchorMaxPerAnchor  = 3;    // definitions one mark may lift (a range can touch several functions)
inline constexpr std::size_t kLineAnchorMaxLifts      = 6;    // definitions all marks together may lift
inline constexpr std::uint32_t kLineAnchorMaxSpan     = 400;  // a longer range is read as its first lines
inline constexpr float       kLitRankGapStep     = 0.05f; // slot i lands at top*(1 - step*(i+1)): mention.h kMentionTopGapStep's ladder

namespace litrank_detail
{

using rw::namesplit::isIdentChar;

inline bool isPlainWordByte( char c ) noexcept
{
    return strkern::isAsciiAlpha( c ) || c == '\'' || c == '-';
}

// The word runs of one span: maximal sequences of plain words (letters, ' and -) joined by single spaces. A word may end in
// one of . , : ; ! ? — the run ends after it, the punctuation is not part of it. Anything else (a digit, a bracket, a path, a
// placeholder the program filled in) ends the run before that word.
inline void wordRunsOf( std::string_view span, std::vector<std::string>& out )
{
    std::string run;
    std::size_t words = 0;
    const auto flush = [ & ]()
    {
        if( words >= kLitRankMinWords && run.size() >= kLitRankMinBytes )   // duplicates go once, after collection (dropRepeatedRuns)
        {
            out.push_back( run );
        }
        run.clear();
        words = 0;
    };
    std::size_t i = 0;
    while( i < span.size() )
    {
        while( i < span.size() && ( span[i] == ' ' || span[i] == '\t' || span[i] == '\n' || span[i] == '\r' ) )
        {
            ++i;
        }
        std::size_t e = i;
        while( e < span.size() && span[e] != ' ' && span[e] != '\t' && span[e] != '\n' && span[e] != '\r' )
        {
            ++e;
        }
        if( e == i )
        {
            break;
        }
        std::string_view tok = span.substr( i, e - i );
        i = e;
        bool endsRun = false;
        if( tok.size() > 1 && std::string_view( ".,:;!?" ).find( tok.back() ) != std::string_view::npos )
        {
            tok.remove_suffix( 1 );
            endsRun = true;
        }
        const bool plain = !tok.empty() && std::ranges::all_of( tok, isPlainWordByte ) && std::ranges::any_of( tok, []( char c ) { return c != '\'' && c != '-'; } );
        if( !plain )
        {
            flush();
            continue;
        }
        if( !run.empty() )
        {
            run += ' ';
        }
        run += tok;
        ++words;
        if( endsRun )
        {
            flush();
        }
    }
    flush();
}

// Each distinct run once, at its first appearance, the order otherwise unchanged. Sort-based, O(n log n) in the runs: a large
// task (an MCP paste) can quote thousands of spans, and a scan of every earlier run per run was quadratic before the
// kLitRankMaxPatterns cut that follows.
inline void dropRepeatedRuns( std::vector<std::string>& runs )
{
    std::vector<std::size_t> byText( runs.size() );
    std::iota( byText.begin(), byText.end(), std::size_t{ 0 } );
    std::ranges::stable_sort( byText, [ & ]( std::size_t a, std::size_t b ) { return rw::sortutil::svLess( runs[a], runs[b] ); } );
    std::vector<char> repeat( runs.size(), 0 );
    for( std::size_t k = 1; k < byText.size(); ++k )
    {
        repeat[ byText[k] ] = runs[ byText[k] ] == runs[ byText[k - 1] ] ? 1 : 0;
    }
    std::size_t kept = 0;
    for( std::size_t k = 0; k < runs.size(); ++k )
    {
        if( repeat[k] == 0 )
        {
            if( kept != k )   // a self-move leaves the string valid but unspecified: libc++ and libstdc++ both empty it, and an
            {                 // empty pattern matches at every offset (PR #1038 review: every run before the first repeat went blank)
                runs[kept] = std::move( runs[k] );
            }
            ++kept;
        }
    }
    runs.resize( kept );
}

// The task's literal spans: "double-quoted", `backticked` (a run of backticks opens and closes), and the text after a cue.
inline std::vector<std::string> literalRunsOf( std::string_view task )
{
    std::vector<std::string> runs;
    std::size_t i = 0;
    while( i < task.size() )
    {
        const char q = task[i];
        if( q != '"' && q != '`' )
        {
            ++i;
            continue;
        }
        std::size_t open = i;
        while( open < task.size() && task[open] == q )
        {
            ++open;
        }
        const std::size_t close = task.find( q, open );
        if( close == std::string_view::npos || close - open > kLitRankMaxSpan )
        {
            i = open;
            continue;
        }
        wordRunsOf( task.substr( open, close - open ), runs );
        i = close;
        while( i < task.size() && task[i] == q )
        {
            ++i;
        }
    }
    for( const std::string_view cue : { std::string_view( "Error: " ), std::string_view( "Exception: " ), std::string_view( "Warning: " ), std::string_view( "error: " ) } )
    {
        for( std::size_t at = task.find( cue ); at != std::string_view::npos; at = task.find( cue, at + cue.size() ) )
        {
            wordRunsOf( task.substr( at + cue.size(), kLitRankCueBytes ), runs );
        }
    }
    dropRepeatedRuns( runs );
    // longest first (the most specific message), text order within a length: a stable sort keeps appearance order
    const auto longestFirst = []( const std::string& a, const std::string& b ) { return a.size() > b.size(); };
    std::ranges::stable_sort( runs, longestFirst );
    if( runs.size() > kLitRankMaxPatterns )
    {
        runs.resize( kLitRankMaxPatterns );
    }
    // WINDOWS: a run of 4+ words also stands as itself minus its first word and minus its last one. What the program printed and what
    // the source spells differ at the edges (a plural, an interpolated word that happens to be a plain one), so the whole run can miss
    // where a window hits. Windows are scanned in the same pass, after every whole run, under the same site and owner bounds.
    std::vector<std::string> windows;
    for( const std::string& run : runs )
    {
        const std::size_t firstSpace = run.find( ' ' ), lastSpace = run.rfind( ' ' );
        if( std::ranges::count( run, ' ' ) + 1 <= std::ptrdiff_t( kLitRankMinWords ) )
        {
            continue;
        }
        for( const std::string& w : { run.substr( 0, lastSpace ), run.substr( firstSpace + 1 ) } )
        {
            if( w.size() >= kLitRankMinBytes && std::ranges::find( runs, w ) == runs.end() && std::ranges::find( windows, w ) == windows.end() )
            {
                windows.push_back( w );
            }
        }
    }
    std::ranges::stable_sort( windows, longestFirst );
    if( windows.size() > kLitRankMaxPatterns )
    {
        windows.resize( kLitRankMaxPatterns );
    }
    runs.insert( runs.end(), windows.begin(), windows.end() );
    return runs;
}

struct TraceFrame
{
    std::string_view path;
    std::string_view name;
};

inline bool isFramePathByte( char c ) noexcept
{
    return isIdentChar( c ) || c == '/' || c == '\\' || c == '.' || c == '-' || c == ':' || c == '@' || c == '+';
}

// Frames in INNERMOST-FIRST order. CPython: `File "<path>", line <N>, in <name>` (innermost last in the text). V8: `at <name> (<path>:L:C)`
// (innermost first). Read from the flat text: neither spelling needs a line start.
inline std::vector<TraceFrame> traceFramesOf( std::string_view task )
{
    std::vector<TraceFrame> py, v8;
    constexpr std::string_view kPyOpen = "File \"", kPyLine = "\", line ", kPyIn = ", in ";
    for( std::size_t at = task.find( kPyOpen ); at != std::string_view::npos && py.size() < kTraceFrameMaxFrames; at = task.find( kPyOpen, at + 1 ) )
    {
        const std::size_t pathAt = at + kPyOpen.size();
        const std::size_t close  = task.find( '"', pathAt );
        if( close == std::string_view::npos || task.substr( close, kPyLine.size() ) != kPyLine )
        {
            continue;
        }
        std::size_t p = close + kPyLine.size();
        const std::size_t digitsAt = p;
        while( p < task.size() && strkern::isAsciiDigit( task[p] ) )
        {
            ++p;
        }
        if( p == digitsAt || task.substr( p, kPyIn.size() ) != kPyIn )
        {
            continue;
        }
        p += kPyIn.size();
        std::size_t e = p;
        while( e < task.size() && isIdentChar( task[e] ) )
        {
            ++e;
        }
        if( e > p )
        {
            py.push_back( { task.substr( pathAt, close - pathAt ), task.substr( p, e - p ) } );
        }
    }
    constexpr std::string_view kAt = " at ";
    for( std::size_t at = task.find( kAt ); at != std::string_view::npos && v8.size() < kTraceFrameMaxFrames; at = task.find( kAt, at + 1 ) )
    {
        std::size_t p = at + kAt.size();
        std::size_t e = p;
        while( e < task.size() && ( isIdentChar( task[e] ) || task[e] == '.' || task[e] == '$' ) )
        {
            ++e;
        }
        if( e == p || task.substr( e, 2 ) != " (" )
        {
            continue;
        }
        const std::size_t pathAt = e + 2;
        std::size_t       pe     = pathAt;
        while( pe < task.size() && isFramePathByte( task[pe] ) )
        {
            ++pe;
        }
        if( pe >= task.size() || task[pe] != ')' )
        {
            continue;
        }
        // <path>:L:C — cut the two numeric fields off the end
        std::string_view path = task.substr( pathAt, pe - pathAt );
        std::size_t      cuts = 0;
        while( cuts < 2 )
        {
            const std::size_t colon = path.rfind( ':' );
            if( colon == std::string_view::npos || colon + 1 >= path.size() || !std::ranges::all_of( path.substr( colon + 1 ), []( char c ) { return strkern::isAsciiDigit( c ); } ) )
            {
                break;
            }
            path = path.substr( 0, colon );
            ++cuts;
        }
        if( cuts == 0 )
        {
            continue;
        }
        std::string_view name = task.substr( p, e - p );
        if( const std::size_t dot = name.rfind( '.' ); dot != std::string_view::npos )
        {
            name = name.substr( dot + 1 );   // Class.method: the method is the definition's own name
        }
        if( !name.empty() )
        {
            v8.push_back( { path, name } );
        }
    }
    std::ranges::reverse( py );   // CPython prints the innermost frame last
    py.insert( py.end(), v8.begin(), v8.end() );
    return py;
}

// Trailing path components `a` and `b` share ('/' and '\\' both separate).
inline std::size_t sharedTailComponents( std::string_view a, std::string_view b ) noexcept
{
    const auto isSep = []( char c ) { return c == '/' || c == '\\'; };
    std::size_t shared = 0;
    while( !a.empty() && !b.empty() )
    {
        std::size_t la = a.size(), lb = b.size();
        while( la > 0 && !isSep( a[la - 1] ) ) { --la; }
        while( lb > 0 && !isSep( b[lb - 1] ) ) { --lb; }
        if( a.substr( la ) != b.substr( lb ) || a.size() == la )
        {
            break;
        }
        ++shared;
        a = a.substr( 0, la > 0 ? la - 1 : 0 );
        b = b.substr( 0, lb > 0 ? lb - 1 : 0 );
    }
    return shared;
}

inline constexpr std::uint32_t kNoFrameFile = 0xFFFFFFFFu;

// The ONE indexed file a frame path names: the most trailing components shared, at least kTraceFrameMinComponents, no tie.
inline std::uint32_t frameFileOf( const IngestResult& ing, std::string_view framePath )
{
    std::uint32_t best = kNoFrameFile;
    std::size_t   bestShared = 0;
    bool          tied = false;
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        const std::size_t shared = sharedTailComponents( framePath, rootRelPath( ing, f ) );
        if( shared < kTraceFrameMinComponents || shared < bestShared )
        {
            continue;
        }
        tied = shared == bestShared;
        if( !tied )
        {
            best = f;
            bestShared = shared;
        }
    }
    return tied ? kNoFrameFile : best;
}

inline float topScoreOf( const std::vector<float>& lensRank ) noexcept
{
    float top = 0.0f;
    for( const float s : lensRank )
    {
        top = std::max( top, s );
    }
    return top > 0.0f ? top : 1.0f;
}

struct LineAnchor
{
    std::string_view path;
    std::uint32_t    first = 0;   // 1-based, inclusive
    std::uint32_t    last  = 0;
};

inline std::uint32_t readDigits( std::string_view s, std::size_t& p ) noexcept
{
    std::uint32_t v = 0;
    std::size_t   n = 0;
    while( p < s.size() && strkern::isAsciiDigit( s[p] ) && n < 7 )
    {
        v = v * 10u + std::uint32_t( s[p] - '0' );
        ++p;
        ++n;
    }
    return n == 0 ? 0u : v;
}

// The path token left of a line mark: identifier bytes and `/\.-:@+%~`. A walk that reaches the previous mark it measured stops
// there (that mark's own start is already known; a mark at or right of the current one is never reached), so a colon-dense run
// (`x:1x:1x:1…`, a log or minified-JSON paste) is walked once in all, not once per colon: linear, and the same path as the plain walk.
struct PathLeftWalk
{
    std::string_view task;
    std::size_t      prevMark  = std::string_view::npos;
    std::size_t      prevStart = 0;

    std::string_view operator()( std::size_t mark )
    {
        std::size_t b = mark;
        while( b > 0 && ( isIdentChar( task[b - 1] ) || std::string_view( "/\\.-:@+%~" ).find( task[b - 1] ) != std::string_view::npos ) )
        {
            if( b - 1 == prevMark )
            {
                b = prevStart;   // task[prevMark] is in the path class too: the walk would go on exactly as it did from there
                break;
            }
            --b;
        }
        prevMark  = mark;
        prevStart = b;
        return task.substr( b, mark - b );
    }
};

// The last `.` and the last `/` or `\` left of a cursor that only moves right: whether a path token holds both is then a
// comparison, not a rescan of the token. The colon marks of a dense run (`x:1x:1…`) walk ever-longer path prefixes; re-finding
// the two bytes in each was quadratic (PR #1038 review). Every byte is read once in all.
struct PathMarksSeen
{
    std::string_view task;
    std::size_t      cursor  = 0;
    std::size_t      lastDot = std::string_view::npos;
    std::size_t      lastSep = std::string_view::npos;

    void advanceTo( std::size_t at ) noexcept
    {
        for( ; cursor < at; ++cursor )
        {
            const char c = task[cursor];
            lastDot      = c == '.' ? cursor : lastDot;
            lastSep      = c == '/' || c == '\\' ? cursor : lastSep;
        }
    }

    // both bytes lie at or right of `start` (and left of the cursor)
    bool bothFrom( std::size_t start ) const noexcept
    {
        return lastDot != std::string_view::npos && lastSep != std::string_view::npos && lastDot >= start && lastSep >= start;
    }
};

// `<path>#L<a>`, `<path>#L<a>-L<b>`, `<path>#L<a>-<b>` (a forge link's line fragment, with or without the URL in front) and
// `<path>:<a>` (a compiler's or a grep's spelling), in text order. The path is the token left of the mark; which indexed file it
// names is decided by frameFileOf, so a URL's host, repository and ref segments in front of the path cost nothing.
inline std::vector<LineAnchor> lineAnchorsOf( std::string_view task )
{
    std::vector<LineAnchor> out;
    PathLeftWalk            pathLeftOf{ task };
    for( std::size_t at = task.find( "#L" ); at != std::string_view::npos && out.size() < kLineAnchorMaxAnchors; at = task.find( "#L", at + 1 ) )
    {
        std::size_t         p     = at + 2;
        const std::uint32_t first = readDigits( task, p );
        std::uint32_t       last  = first;
        if( first == 0 )
        {
            continue;
        }
        if( p < task.size() && task[p] == '-' )
        {
            std::size_t q = p + 1;
            if( q < task.size() && task[q] == 'L' )
            {
                ++q;
            }
            if( const std::uint32_t b = readDigits( task, q ); b >= first )
            {
                last = b;
            }
        }
        if( const std::string_view path = pathLeftOf( at ); !path.empty() )
        {
            out.push_back( { path, first, std::min( last, first + kLineAnchorMaxSpan ) } );
        }
    }
    PathMarksSeen marks{ task };
    for( std::size_t at = task.find( ':' ); at != std::string_view::npos && out.size() < kLineAnchorMaxAnchors; at = task.find( ':', at + 1 ) )
    {
        marks.advanceTo( at );
        std::size_t         p     = at + 1;
        const std::uint32_t first = readDigits( task, p );
        if( first == 0 || at == 0 || !isIdentChar( task[at - 1] ) )
        {
            continue;
        }
        const std::string_view path = pathLeftOf( at );
        if( marks.bothFrom( at - path.size() ) )
        {
            out.push_back( { path, first, first } );
        }
    }
    return out;
}

}   // namespace litrank_detail

// LINE ANCHOR lift: a `path#L120-L140` link fragment or a `path:120` location names LINES; the definitions of that file whose line
// span holds them are what the text points at. Per anchor: the innermost definition holding the first line, then the other functions
// and methods the range touches, in line order (kLineAnchorMaxPerAnchor). A link pinned to another commit can be off by the lines
// that changed in between: nothing here corrects for it (the lift is to the definition holding that line in the INDEXED tree), which
// is why a lifted row lands below the top score like every other anchor and is never the answer by itself. Returns the definitions lifted.
inline std::uint32_t applyLineAnchorLift( const IngestResult& ing, std::string_view task, std::vector<float>& lensRank )
{
    if( std::getenv( "RIPWIRE_NO_LINE_ANCHOR_LIFT" ) || lensRank.size() != ing.symbols.size() )
    {
        return 0;
    }
    const std::vector<litrank_detail::LineAnchor> anchors = litrank_detail::lineAnchorsOf( task );
    if( anchors.empty() )
    {
        return 0;
    }
    const float         top    = litrank_detail::topScoreOf( lensRank );
    const float         target = top * ( 1.0f - kLitRankGapStep );
    std::vector<NodeId> taken;
    std::uint32_t       lifted = 0;
    for( const litrank_detail::LineAnchor& a : anchors )
    {
        if( taken.size() >= kLineAnchorMaxLifts )
        {
            break;
        }
        const std::uint32_t f = litrank_detail::frameFileOf( ing, a.path );
        if( f == litrank_detail::kNoFrameFile )
        {
            continue;
        }
        // the definitions of the file touching [first, last]: innermost holder of the first line first, then by line
        NodeId              inner = kNoNode;
        std::vector<NodeId> touching;
        for( const Symbol& s : ing.symbols )
        {
            if( s.fileId != f || notLexRanked( s ) || !rw::inSet( kBodiedDefKinds, s.kind ) || s.loc == 0 )
            {
                continue;
            }
            const std::uint32_t end = s.line + s.loc - 1;
            if( s.line <= a.first && a.first <= end && ( inner == kNoNode || s.loc < ing.symbols[inner].loc ) )
            {
                inner = s.id;
            }
            if( ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && s.line <= a.last && a.first <= end )
            {
                touching.push_back( s.id );
            }
        }
        std::ranges::sort( touching, [ & ]( NodeId x, NodeId y ) { return ing.symbols[x].line != ing.symbols[y].line ? ing.symbols[x].line < ing.symbols[y].line : x < y; } );
        if( inner != kNoNode )
        {
            touching.insert( touching.begin(), inner );
        }
        std::size_t perAnchor = 0;
        for( const NodeId id : touching )
        {
            if( perAnchor >= kLineAnchorMaxPerAnchor || taken.size() >= kLineAnchorMaxLifts )
            {
                break;
            }
            if( std::ranges::find( taken, id ) != taken.end() )
            {
                continue;
            }
            taken.push_back( id );
            ++perAnchor;
            if( lensRank[id] < target )
            {
                lensRank[id] = target;
                ++lifted;
            }
        }
    }
    return lifted;
}

// TRACE FRAME lift. Returns the definitions lifted.
inline std::uint32_t applyTraceFrameLift( const IngestResult& ing, std::string_view task, std::vector<float>& lensRank )
{
    if( std::getenv( "RIPWIRE_NO_TRACE_FRAME_LIFT" ) || lensRank.size() != ing.symbols.size() )
    {
        return 0;
    }
    const std::vector<litrank_detail::TraceFrame> frames = litrank_detail::traceFramesOf( task );
    if( frames.empty() )
    {
        return 0;
    }
    const float            top = litrank_detail::topScoreOf( lensRank );
    std::vector<NodeId>    taken;
    std::uint32_t          lifted = 0;
    for( const litrank_detail::TraceFrame& fr : frames )
    {
        if( taken.size() >= kTraceFrameMaxLifts )
        {
            break;
        }
        const std::uint32_t f = litrank_detail::frameFileOf( ing, fr.path );
        if( f == litrank_detail::kNoFrameFile )
        {
            continue;
        }
        // the frame's function in that file: the best-scored definition of that name (id asc on a tie)
        NodeId best = kNoNode;
        for( const Symbol& s : ing.symbols )
        {
            if( s.fileId != f || notLexRanked( s ) || s.name != fr.name || ( s.kind != SymKind::Function && s.kind != SymKind::Method ) )
            {
                continue;
            }
            if( best == kNoNode || lensRank[s.id] > lensRank[best] )
            {
                best = s.id;
            }
        }
        if( best == kNoNode || std::ranges::find( taken, best ) != taken.end() )
        {
            continue;
        }
        const float target = top * ( 1.0f - kLitRankGapStep * float( taken.size() + 1 ) );
        taken.push_back( best );
        if( lensRank[best] < target )
        {
            lensRank[best] = target;
            ++lifted;
        }
    }
    return lifted;
}

// What applyLiteralSiteLift did: the definitions it lifted, and whether it skipped a run because the scan read only part of the corpus (an
// unreadable file or a failed worker) — the reason the note carries, since a skipped run leaves the ranking as RIPWIRE_NO_LITERAL_LIFT would.
// A flag, not a count: every run and window shares the one corpus pass, so one unreadable file leaves them all short alike.
struct LiteralSiteLiftResult
{
    std::uint32_t lifted            = 0;
    bool          skippedIncomplete = false;
};

namespace litrank_detail
{
// symbolContentKey's order (graph.h contentKeyBefore, restated here so this header need not pull in graph.h): path, line, name, then the
// byte range, the id only for two symbols the key cannot tell apart.
inline bool ownerBefore( const IngestResult& ing, NodeId a, NodeId b )
{
    const Symbol& x = ing.symbols[ a ];
    const Symbol& y = ing.symbols[ b ];
    return std::tuple( std::string_view( ing.files[ x.fileId ] ), x.line, std::string_view( x.name ), x.sigStartByte, x.endByte, a )
           < std::tuple( std::string_view( ing.files[ y.fileId ] ), y.line, std::string_view( y.name ), y.sigStartByte, y.endByte, b );
}
}   // namespace litrank_detail

namespace litrank_detail
{
// One clean run's owners: the source definitions holding its hits, in content-key order (ownerBefore). Empty when the run is prose — more
// than kLitRankMaxOwners owners or kLitRankMaxSites source sites — or no source definition holds it.
inline std::vector<NodeId> literalOwnersOf( const IngestResult& ing, const GrepCollection& c )
{
    std::vector<NodeId> owners;
    std::size_t         sourceSites = 0;
    for( const GrepHit& h : grepEnrich( ing, std::span<const GrepRawHit>( c.raw ) ) )
    {
        if( pathTierOf( rootRelPath( ing, h.fileId ) ) != PathTier::Source )
        {
            continue;
        }
        ++sourceSites;
        if( h.enclosingId == kNoNode || h.enclosingId >= ing.symbols.size() || notLexRanked( ing.symbols[h.enclosingId] ) || isTestSymbol( ing, h.enclosingId ) )
        {
            continue;
        }
        if( std::ranges::find( owners, h.enclosingId ) == owners.end() )
        {
            owners.push_back( h.enclosingId );
        }
    }
    if( owners.size() > kLitRankMaxOwners || sourceSites > kLitRankMaxSites )
    {
        return {};
    }
    std::ranges::sort( owners, [ & ]( NodeId a, NodeId b ) { return ownerBefore( ing, a, b ); } );
    return owners;
}
}   // namespace litrank_detail

// LITERAL SITE lift.
inline LiteralSiteLiftResult applyLiteralSiteLift( const IngestResult& ing, std::string_view task, std::vector<float>& lensRank )
{
    if( std::getenv( "RIPWIRE_NO_LITERAL_LIFT" ) || lensRank.size() != ing.symbols.size() )
    {
        return {};
    }
    const std::vector<std::string> runs = litrank_detail::literalRunsOf( task );
    if( runs.empty() )
    {
        return {};
    }
    const std::vector<GrepCollection> found = grepCollectEach( ing, std::span<const std::string>( runs ), /*regex=*/false, /*noPrefilter=*/false );
    const float           top = litrank_detail::topScoreOf( lensRank );
    std::vector<NodeId>   taken;
    LiteralSiteLiftResult result;
    for( std::size_t r = 0; r < found.size() && taken.size() < kLitRankMaxLifts; ++r )
    {
        const GrepCollection& c = found[r];
        if( c.raw.size() > kLitRankMaxRawHits || c.isBudgetReached )
        {
            continue;   // prose, not one message: lifts nothing whatever the rest of the corpus holds
        }
        if( !c.cleanScan() )
        {
            result.skippedIncomplete = true;   // an unreadable file or a failed worker: the hits are a floor, the owner and site limits unprovable
            continue;
        }
        if( c.raw.empty() )
        {
            continue;
        }
        for( const NodeId id : litrank_detail::literalOwnersOf( ing, c ) )
        {
            if( taken.size() >= kLitRankMaxLifts )
            {
                break;
            }
            if( std::ranges::find( taken, id ) != taken.end() )
            {
                continue;
            }
            const float target = top * ( 1.0f - kLitRankGapStep * float( taken.size() + 1 ) );
            taken.push_back( id );
            if( lensRank[id] < target )
            {
                lensRank[id] = target;
                ++result.lifted;
            }
        }
    }
    return result;
}

// The three lifts in order (line, frame, literal site) and the note computeLensRanking appends to its mention note: "" when `off` (the
// unrouted path, or --no-mention-boost) or when nothing moved and every literal scan read the whole corpus. A literal scan that missed a
// file adds its own bracket: the lift was skipped, and the reader is told why.
inline std::string applyTextAnchorLifts( const IngestResult& ing, std::string_view task, std::vector<float>& lensRank, bool off )
{
    if( off )
    {
        return {};
    }
    const std::uint32_t lineLifts  = applyLineAnchorLift( ing, task, lensRank );
    const std::uint32_t frameLifts = applyTraceFrameLift( ing, task, lensRank );
    const auto [ siteLifts, siteSkippedIncomplete ] = applyLiteralSiteLift( ing, task, lensRank );
    std::string note;
    if( lineLifts + frameLifts + siteLifts != 0 )
    {
        char nb[ 240 ];
        rw::formatTo( nb, sizeof( nb ), " [literal anchor: {} definition{} at a linked line + {} traceback frame{} + {} holding a quoted message, lifted below the top score]",
                      lineLifts, lineLifts == 1 ? "" : "s", frameLifts, frameLifts == 1 ? "" : "s", siteLifts );
        note += nb;
    }
    if( siteSkippedIncomplete )
    {
        note += " [literal anchor: quoted messages not lifted, the scan missed a file]";
    }
    return note;
}

}   // namespace rw
