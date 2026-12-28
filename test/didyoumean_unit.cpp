// Compare the bounded matcher with a full OSA matrix, then check the read and edit tie-breaks.

#include "didyoumean.h"
#include "forgiven.h"
#include "infra/emit.h"
#include "infra/strkern.h"
#include "mcpedit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

int gCases    = 0;
int gFailures = 0;

struct LehmerRng
{
    std::uint64_t state;
    explicit LehmerRng( std::uint64_t seed ) noexcept : state( seed % 2147483646ull + 1ull ) {}
    std::uint32_t next() noexcept
    {
        state = ( state * 48271ull ) % 2147483647ull;
        return static_cast<std::uint32_t>( state );
    }
};

void recordCase( const char* label, bool ok )
{
    ++gCases;
    if( !ok ) { ++gFailures; }
    rw::emitTo( stdout, "  {}  {}\n", ok ? "PASS" : "FAIL", label );
}

// Plain unbanded Optimal String Alignment oracle over ASCII-lowercased bytes.
int oracleOsa( std::string_view a, std::string_view b )
{
    const std::size_t      n = a.size(), m = b.size(), cols = m + 1;
    std::vector<int>       dp( ( n + 1 ) * cols, 0 );
    for( std::size_t i = 0; i <= n; ++i ) { dp[i * cols] = int( i ); }
    for( std::size_t j = 0; j <= m; ++j ) { dp[j] = int( j ); }
    for( std::size_t i = 1; i <= n; ++i )
    {
        const char ai = rw::strkern::asciiLower( a[i - 1] );
        for( std::size_t j = 1; j <= m; ++j )
        {
            const char bj   = rw::strkern::asciiLower( b[j - 1] );
            const int  cost = ai == bj ? 0 : 1;
            int        val  = std::min( { dp[( i - 1 ) * cols + j] + 1, dp[i * cols + ( j - 1 )] + 1, dp[( i - 1 ) * cols + ( j - 1 )] + cost } );
            if( i > 1 && j > 1 && ai == rw::strkern::asciiLower( b[j - 2] ) && rw::strkern::asciiLower( a[i - 2] ) == bj )
            {
                val = std::min( val, dp[( i - 2 ) * cols + ( j - 2 )] + 1 );
            }
            dp[i * cols + j] = val;
        }
    }
    return dp[n * cols + m];
}

bool agreesWithOracle( std::string_view a, std::string_view b, int lim, int truth )
{
    const int want = truth <= lim ? truth : lim + 1;
    const int got  = rw::boundedEditDistance( a, b, lim );
    return got == want;
}

std::string makeSmallToken( LehmerRng& rng, std::size_t len )
{
    static constexpr std::array<std::string_view, 16> kPieces = {
        "a", "A", "b", "B", "z", "Z", "_", "`", "{", "~", "@", "[", "\x01", "\x7f", "\xc3\xa9", "\xc3\x89"
    };
    std::string out;
    out.reserve( len * 2 );
    for( std::size_t i = 0; i < len; ++i ) { out += kPieces[rng.next() % kPieces.size()]; }
    return out;
}

std::string mutateToken( LehmerRng& rng, std::string s, int edits )
{
    static constexpr std::array<char, 10> kChars = { 'a', 'B', '_', '`', '{', '~', '\x01', '\x7f', '\xc3', '\xa9' };
    for( int e = 0; e < edits; ++e )
    {
        const unsigned op = rng.next() % 4u;
        if( op == 0 && !s.empty() ) { s.erase( rng.next() % s.size(), 1 ); }
        else if( op == 1 )
        {
            const std::size_t pos = rng.next() % ( s.size() + 1 );
            s.insert( pos, 1, kChars[rng.next() % kChars.size()] );
        }
        else if( op == 2 && !s.empty() ) { s[rng.next() % s.size()] = kChars[rng.next() % kChars.size()]; }
        else if( s.size() >= 2 )
        {
            const std::size_t p = rng.next() % ( s.size() - 1 );
            std::swap( s[p], s[p + 1] );
        }
    }
    return s;
}

bool checkOracleSmallAlphabet()
{
    static constexpr std::array<int, 14> kLimits = { -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 63, 64, 100, std::numeric_limits<int>::max() };
    LehmerRng                            rng( 0x1108A11Eu );
    for( int t = 0; t < 240; ++t )
    {
        const std::string a = makeSmallToken( rng, rng.next() % 14 );
        const std::string b = ( t % 2 == 0 ) ? mutateToken( rng, a, int( rng.next() % 5 ) ) : makeSmallToken( rng, rng.next() % 14 );
        const int         truth = oracleOsa( a, b );
        for( const int lim : kLimits )
        {
            if( !agreesWithOracle( a, b, lim, truth ) ) { return false; }
        }
    }
    return true;
}

bool checkOracleTargetedBoundaries()
{
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 10> kPairs = { {
        { "ab", "ba" },
        { "abcd", "bacd" },
        { "abcd", "abdc" },
        { "abcdef", "bcdefg" },
        { "123456", "abcdef" },
        { "`{~\x01\x7f", "a`{~\x01\x7f" },
        { "\xc3\xa9xyz", "\xc3\x89xzy" },
        { "abcde", "abedc" },
        { "0123456789abcdefghij", "0123456789abcdefghij" },
        { "0123456789", "abcdefghij" },
    } };
    for( const auto& [ a, b ] : kPairs )
    {
        const int truth = oracleOsa( a, b );
        for( int lim = -1; lim <= 12; ++lim )
        {
            if( !agreesWithOracle( a, b, lim, truth ) ) { return false; }
        }
    }
    return true;
}

bool checkOracleHeapFallback()
{
    static constexpr std::array<int, 10> kLimits = { -1, 0, 1, 2, 3, 4, 8, 63, 64, 100 };
    LehmerRng                            rng( 0x1108BEEFu );
    for( int t = 0; t < 21; ++t )
    {
        const std::size_t len = 250 + std::size_t( t );
        std::string       a( len, 'a' );
        for( std::size_t i = 0; i < len; ++i ) { a[i] = char( 'a' + ( ( i * 7 + std::size_t( t ) ) % 26 ) ); }
        std::string b = mutateToken( rng, a, t % 6 );
        if( t % 3 == 0 && b.size() >= 256 ) { std::swap( b[254], b[255] ); }
        if( t % 4 == 0 && !b.empty() ) { b[0] = rw::strkern::asciiUpper( b[0] ); }
        const int truth = oracleOsa( a, b );
        for( const int lim : kLimits )
        {
            if( !agreesWithOracle( a, b, lim, truth ) ) { return false; }
        }
    }
    return true;
}

bool checkLatePrefixTie()
{
    // The first two are one edit away and match six raw bytes. Folding extends the second prefix to eight.
    // The third matches all nine but costs two edits: an over-limit sentinel must not look like a tie.
    constexpr std::array<std::string_view, 3> names = { "parseAagh", "parseArGs", "parseArghXY" };
    const auto got = rw::nearestNameByEditDistance( names.begin(), names.end(), "parseARgh", 3, std::identity{} );
    return got == "parseArGs";
}

bool checkNearestNamesDuplicates()
{
    rw::IngestResult ing;
    const auto       add = [ & ]( const char* name, rw::SymKind kind )
    {
        rw::Symbol s;
        s.name = name;
        s.kind = kind;
        ing.symbols.push_back( std::move( s ) );
    };
    add( "parseArgs", rw::SymKind::Function );
    add( "parseArgs", rw::SymKind::Method );
    add( "parseArgg", rw::SymKind::Section );
    add( "parseArg", rw::SymKind::Function );
    add( "parseArg", rw::SymKind::Function );
    add( "parseArgz", rw::SymKind::Function );
    add( "parseArga", rw::SymKind::Function );   // The top three are full. This tie must evict parseArgz.
    add( "parsArgs", rw::SymKind::Function );
    add( "completelyDifferent", rw::SymKind::Function );

    const std::vector<std::string> got  = rw::mcpedit::nearestNames( ing, "parseArgh", 3 );
    const std::vector<std::string> want = { "parseArg", "parseArga", "parseArgs" };
    return got == want && rw::mcpedit::nearestNames( ing, "parseArgh", 0 ).empty();
}

bool checkPlainOrderSpecialFloats()
{
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const float pinf = std::numeric_limits<float>::infinity();
    const float ninf = -std::numeric_limits<float>::infinity();
    const float dmin = std::numeric_limits<float>::denorm_min();
    const std::vector<float> rank = {
        0.0f, -0.0f, qnan, 1.5f, pinf, -2.0f, ninf, dmin, -dmin, 1.5f, qnan, pinf, ninf
    };
    const rw::given_detail::PlainOrder po = rw::given_detail::plainOrder( rank );
    // Expected order: +inf(4,11), 1.5(3,9), +denorm(7), zero/NaN bucket(0,1,2,10), -denorm(8), -2.0(5), -inf(6,12).
    const std::vector<rw::NodeId> want = { 4, 11, 3, 9, 7, 0, 1, 2, 10, 8, 5, 6, 12 };
    if( po.order != want || po.pos.size() != rank.size() ) { return false; }
    for( std::size_t j = 0; j < po.order.size(); ++j )
    {
        if( po.pos[po.order[j]] != std::uint32_t( j ) ) { return false; }
    }
    return true;
}

bool checkSiteBodyScores()
{
    using namespace rw::given_detail;
    rw::IngestResult ing;
    ing.symbols.resize( 6 );
    for( rw::NodeId i = 0; i < ing.symbols.size(); ++i ) { ing.symbols[i].fileId = i; }
    ing.hasLexStats        = true;
    ing.lexTokenDict       = { rw::lexSubtokenHash( "alpha", 5 ), rw::lexSubtokenHash( "beta", 4 ) };
    std::ranges::sort( ing.lexTokenDict );
    ing.lexTokenRowOffsets = { 0, 1, 2, 4, 5, 6, 6 };
    ing.lexTokenIds        = { 0, 1, 0, 1, 0, 1 };
    ing.symbols[2].name    = "alpha_alpha_beta";   // Name hits must not count twice.

    const rw::Graph               g;
    const std::vector<rw::NodeId> pool = { 0, 1, 2 };
    const PoolWords               pw   = poolWords( ing, pool, { 3, 4, 5 } );
    SiteScan scan{ ing, g, pool, pw, std::vector<std::uint32_t>( 6 ), std::vector<rw::NodeId>( 3, SiteScan::kUnread ) };
    std::vector<float> rel( 3 );
    // Equal document frequencies: the two-word row shares 1/sqrt(2) with each nonempty site.
    scan.scoreSite( 0, 3, rel );
    if( rel[0] != 1.0f || rel[1] != 0.0f || std::abs( rel[2] - 0.70710678f ) > 1e-6f ) { return false; }
    scan.scoreSite( 1, 4, rel );
    if( scan.why[0] != 0 || scan.why[1] != rw::kLikelyText || scan.why[2] != rw::kLikelyText ) { return false; }
    scan.scoreSite( 2, 5, rel );
    return rel[0] == 1.0f && rel[1] == 1.0f && std::abs( rel[2] - 0.70710678f ) <= 1e-6f
        && scan.why == std::vector<std::uint8_t>( 3, 0 );
}

}   // namespace

int main()
{
    recordCase( "(U) boundedEditDistance matches unbanded OSA oracle on mixed-case/edge-ASCII/UTF-8 fuzz", checkOracleSmallAlphabet() );
    recordCase( "(U) boundedEditDistance matches oracle on band/transposition/mask/early-exit boundaries", checkOracleTargetedBoundaries() );
    recordCase( "(U) boundedEditDistance matches oracle across 250-270 byte heap fallback", checkOracleHeapFallback() );
    recordCase( "(U) nearestNameByEditDistance prefers a later, longer mixed-case prefix", checkLatePrefixTie() );
    recordCase( "(U) nearestNames excludes headings, deduplicates and replaces a full-list tie", checkNearestNamesDuplicates() );
    recordCase( "(U) plainOrder ranks infinities and subnormals and keeps NaNs with signed zeros", checkPlainOrderSpecialFloats() );
    recordCase( "(U) site scans isolate word weights and retain the best relation", checkSiteBodyScores() );
    rw::emitTo( stdout, "didyoumean_unit: {} case(s), {} failed\n", gCases, gFailures );
    return gFailures == 0 && gCases > 0 ? 0 : 1;
}
