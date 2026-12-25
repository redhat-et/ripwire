#pragma once
// title_cover — stage 2's 31st column (bench/learned/INPUTS_FROM_MISSES.md §3, §9, §10; pre-registered and passed on Loc-Bench dev-B,
// 2026-12-17). Per neighbourhood row: the share of the row's name-and-qualifier words that the task's FIRST LINE spells, loosely, each
// word weighted by its rarity among the candidates. The Python reference is bench/learned/inputs_from_misses/ifm_signals.py
// (`signals( … )["title_cover"]`), restated with the binary's word-bag rule in bench/learned/inputs_from_misses/ifm_title.py, which
// test/stage2titlecheck.sh holds this file to, float32 bit for bit.
//
//   title      the task's first line that holds a non-blank character, after `<!-- … -->` comments are replaced by a space and lines of
//              an unticked Markdown checkbox (`- [ ] …`) are emptied. A task with no newline is its own title.
//   words      a string's ASCII identifier runs, split at '_', then into case/digit runs ([A-Z]+ before [A-Z][a-z] | [A-Z]?[a-z]+ |
//              [A-Z]+ | [0-9]+), lowercased; a word counts when it has 2+ characters and is not all digits.
//   row bag    the words of the row's qualified name (scope + name, `.__init__` dropped), of its file's stem (the name before the last
//              '.') and of its last two directories, as a set.
//   loosely    equal; or one is a prefix of the other, the shorter at least 4 letters and at least half the longer; or they share a
//              prefix of at least 5 letters that is at least 60% of the longer.
//   rarity     ln( n / df ) over the candidates' bags: the first 200 rows of the first-pass order and the neighbourhood rows.
//   value      sum of the rarity of the bag's words some title word loosely equals, over the sum of the bag's rarity (0 when that is 0).
#include "infra/sortutil.h"
#include "infra/shellword.h" // trimView: the C locale's ASCII whitespace, the reference's \s
#include "infra/strkern.h"   // strkern::asciiLower / lowerAsciiCopy — the house A-Z fold (one place per feature family)

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw::stage2title
{
inline constexpr std::size_t kTitleCandidateRows = 200;   // ifm_screen.compact: the first 200 first-pass rows, plus the block

// --for's title rule (docs/COMMANDS.md --for): the task's first newline ends its title. Every ranker reads the task with that one newline
// as a space, the bytes a whitespace-collapsing harness has always sent, so every ranker before stage 2 reads `title\nbody` as `title body`;
// only title_cover reads the break (and so, since the compiled table reads column 31, only stage 2's order can differ). The fold is the lens
// ranking's (computeLensRankingFor, on its own copy) for every surface alike: the task a surface echoes and continues is never rewritten.

// The text the rankers read: `task` with its first newline as a space.
inline std::string rankText( std::string_view task )
{
    std::string text( task );
    if( const std::size_t nl = text.find( '\n' ); nl != std::string::npos )
    {
        text[nl] = ' ';
    }
    return text;
}

inline bool isUpperA( char c ) noexcept { return c >= 'A' && c <= 'Z'; }
inline bool isLowerA( char c ) noexcept { return c >= 'a' && c <= 'z'; }
inline bool isDigitA( char c ) noexcept { return c >= '0' && c <= '9'; }

// `<!-- … -->` (the earliest close after each open; an open with no close stays) replaced by one space.
inline std::string dropComments( std::string_view text )
{
    std::string out;
    out.reserve( text.size() );
    std::size_t at = 0;
    while( at < text.size() )
    {
        const std::size_t open = text.find( "<!--", at );
        if( open == std::string_view::npos )
        {
            break;
        }
        const std::size_t close = text.find( "-->", open + 4 );
        if( close == std::string_view::npos )
        {
            break;
        }
        out.append( text.substr( at, open - at ) ).push_back( ' ' );
        at = close + 3;
    }
    out.append( text.substr( at ) );
    return out;
}

// A line holding only an unticked checkbox item: optional blanks, '-' or '*', optional blanks, '[', one blank, ']'.
inline bool isUntickedBox( std::string_view line )
{
    const std::string_view item = shellword::trimView( line );
    if( item.empty() || ( item[0] != '-' && item[0] != '*' ) )
    {
        return false;
    }
    const std::string_view box = shellword::trimView( item.substr( 1 ) );
    return box.size() >= 3 && box[0] == '[' && std::isspace( static_cast<unsigned char>( box[1] ) ) && box[2] == ']';
}

// The title: see the banner.
inline std::string titleLine( std::string_view task )
{
    const std::string clean = dropComments( task );
    std::size_t       from  = 0;
    while( from <= clean.size() )
    {
        std::size_t end = clean.find( '\n', from );
        end             = end == std::string::npos ? clean.size() : end;
        const std::string_view line( clean.data() + from, end - from );
        if( !isUntickedBox( line ) && !shellword::trimView( line ).empty() )
        {
            return std::string( line );
        }
        from = end + 1;
    }
    return {};
}

// Where the case/digit run of `p` that starts at `k` ends: [A-Z]+ before [A-Z][a-z] (the run's last capital starts the next word) |
// [A-Z]?[a-z]+ | [A-Z]+ | [0-9]+.
inline std::size_t caseRunEnd( std::string_view p, std::size_t k ) noexcept
{
    const auto runOf = [p]( std::size_t e, bool ( *in )( char ) noexcept )
    {
        while( e < p.size() && in( p[e] ) )
        {
            ++e;
        }
        return e;
    };
    if( isLowerA( p[k] ) )
    {
        return runOf( k, isLowerA );
    }
    if( !isUpperA( p[k] ) )
    {
        return runOf( k, isDigitA );
    }
    const std::size_t e = runOf( k, isUpperA );
    if( e == p.size() || !isLowerA( p[e] ) )
    {
        return e;
    }
    return e - k >= 2 ? e - 1 : runOf( e, isLowerA );
}

// The words of `s` (banner: "words"), appended to `out`, good ones only.
inline void appendWords( std::string_view s, std::vector<std::string>& out )
{
    const auto isWordChar = []( char c ) { return isUpperA( c ) || isLowerA( c ) || isDigitA( c ) || c == '_'; };
    const auto keep       = [&out]( std::string_view p, std::size_t a, std::size_t b )
    {
        if( b - a < 2 )
        {
            return;
        }
        std::string w( p.substr( a, b - a ) );
        if( std::ranges::all_of( w, isDigitA ) )
        {
            return;
        }
        strkern::lowerAsciiInPlace( w );
        out.push_back( std::move( w ) );
    };
    std::size_t i = 0;
    while( i < s.size() )
    {
        if( !isWordChar( s[i] ) )
        {
            ++i;
            continue;
        }
        std::size_t j = i;
        while( j < s.size() && isWordChar( s[j] ) )
        {
            ++j;
        }
        // one identifier run [i, j), split at '_' into parts, each part cut into case/digit runs
        for( std::size_t a = i; a < j; )
        {
            std::size_t b = a;
            while( b < j && s[b] != '_' )
            {
                ++b;
            }
            const std::string_view p = s.substr( a, b - a );
            for( std::size_t k = 0; k < p.size(); )
            {
                const std::size_t e = caseRunEnd( p, k );
                keep( p, k, e );
                k = e;
            }
            a = b + 1;
        }
        i = j;
    }
}

inline bool looseEq( std::string_view a, std::string_view b ) noexcept
{
    if( a == b )
    {
        return true;
    }
    const std::size_t lo = std::min( a.size(), b.size() ), hi = std::max( a.size(), b.size() );
    if( lo < 4 )
    {
        return false;
    }
    std::size_t c = 0;
    while( c < lo && a[c] == b[c] )
    {
        ++c;
    }
    return ( c == lo && 2 * lo >= hi ) || ( c >= 5 && double( c ) >= 0.6 * double( hi ) );
}

// A row's bag (banner: "row bag"), sorted and unique.
inline std::vector<std::string> rowBag( std::string_view relPath, std::string_view scope, std::string_view name )
{
    std::vector<std::string> bag;
    std::string              q = scope.empty() ? std::string( name ) : std::string( scope ).append( "." ).append( name );
    if( q.ends_with( ".__init__" ) )
    {
        q.resize( q.size() - 9 );
    }
    appendWords( q, bag );
    const std::size_t      slash = relPath.rfind( '/' );
    const std::string_view fname = slash == std::string_view::npos ? relPath : relPath.substr( slash + 1 );
    const std::size_t      dot   = fname.rfind( '.' );
    appendWords( dot == std::string_view::npos ? fname : fname.substr( 0, dot ), bag );
    if( slash != std::string_view::npos )
    {
        const std::string_view dirs = relPath.substr( 0, slash );
        const std::size_t      s1   = dirs.rfind( '/' );
        appendWords( s1 == std::string_view::npos ? dirs : dirs.substr( s1 + 1 ), bag );
        if( s1 != std::string_view::npos )
        {
            const std::string_view up = dirs.substr( 0, s1 );
            const std::size_t      s2 = up.rfind( '/' );
            appendWords( s2 == std::string_view::npos ? up : up.substr( s2 + 1 ), bag );
        }
    }
    std::ranges::sort( bag );
    bag.erase( std::unique( bag.begin(), bag.end() ), bag.end() );
    return bag;
}

// The column: `bags` holds every candidate's bag (banner: "rarity"); `rows` the indices into `bags` of the neighbourhood rows, in their
// order. Returns one value per entry of `rows`.
inline std::vector<float> titleCover( std::string_view task, const std::vector<std::vector<std::string>>& bags, std::span<const std::uint32_t> rows )
{
    std::vector<std::string> title;
    appendWords( titleLine( task ), title );
    std::ranges::sort( title );
    title.erase( std::unique( title.begin(), title.end() ), title.end() );
    // document frequency over the bags: every bag word, counted once per bag
    std::vector<std::string_view> all;
    for( const auto& b : bags )
    {
        all.insert( all.end(), b.begin(), b.end() );
    }
    std::ranges::sort( all );
    const double       n   = double( bags.size() );
    const auto         idf = [&]( std::string_view t )
    {
        const auto [lo, hi] = rw::sortutil::equalRange( all, t );
        return std::log( n / double( hi - lo ) );
    };
    std::vector<float> out;
    out.reserve( rows.size() );
    for( const std::uint32_t r : rows )
    {
        double tot = 0.0, hit = 0.0;
        for( const std::string& t : bags[r] )
        {
            const double w = idf( t );
            tot += w;
            if( std::ranges::any_of( title, [&t]( const std::string& u ) { return looseEq( t, u ); } ) )
            {
                hit += w;
            }
        }
        out.push_back( tot > 0.0 ? float( hit / tot ) : 0.0f );
    }
    return out;
}
} // namespace rw::stage2title
