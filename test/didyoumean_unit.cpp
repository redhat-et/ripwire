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
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
// Full OSA matrix, independent of the matcher's masks, band and rolling rows.
bool matchesOracle( std::string_view a, std::string_view b )
{
    const auto lower = []( char c ) { return rw::strkern::asciiLower( c ); };
    std::vector<int> matrix( ( a.size() + 1 ) * ( b.size() + 1 ) );
    const auto dp = [ & ]( std::size_t i, std::size_t j ) -> int& { return matrix[i * ( b.size() + 1 ) + j]; };
    for( std::size_t i = 0; i <= a.size(); ++i ) { dp( i, 0 ) = int( i ); }
    for( std::size_t j = 0; j <= b.size(); ++j ) { dp( 0, j ) = int( j ); }
    for( std::size_t i = 1; i <= a.size(); ++i )
    {
        const char ai = lower( a[i - 1] );
        for( std::size_t j = 1; j <= b.size(); ++j )
        {
            const char bj = lower( b[j - 1] );
            int& d = dp( i, j );
            d = std::min( { dp( i - 1, j ) + 1, dp( i, j - 1 ) + 1, dp( i - 1, j - 1 ) + ( ai != bj ) } );
            if( i > 1 && j > 1 && ai == lower( b[j - 2] ) && bj == lower( a[i - 2] ) ) { d = std::min( d, dp( i - 2, j - 2 ) + 1 ); }
        }
    }
    const int truth = matrix.back();
    for( int limit : { -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 63, 64, 100, std::numeric_limits<int>::max() } )
    {
        if( rw::boundedEditDistance( a, b, limit ) != ( truth <= limit ? truth : limit + 1 ) ) { return false; }
    }
    return true;
}

std::string mutate( std::minstd_rand& rng, std::string s, int edits )
{
    constexpr std::string_view chars = "aB_`{~\x01\x7f\xc3\xa9";
    for( int e = 0; e < edits; ++e )
    {
        const auto op = rng() % 4;
        if( op == 0 && !s.empty() ) { s.erase( rng() % s.size(), 1 ); }
        else if( op == 1 )
        {
            const auto pos = rng() % ( s.size() + 1 );
            s.insert( pos, 1, chars[rng() % chars.size()] );
        }
        else if( op == 2 && !s.empty() ) { s[rng() % s.size()] = chars[rng() % chars.size()]; }
        else if( s.size() >= 2 )
        {
            const auto p = rng() % ( s.size() - 1 );
            std::swap( s[p], s[p + 1] );
        }
    }
    return s;
}

// minstd_rand uses the same Lehmer sequence. Both original seeds started at seed + 1.
bool checkOracleSmallAlphabet()
{
    std::minstd_rand rng( 0x1108A11Eu + 1 );
    const auto token = [ & ]
    {
        constexpr std::array pieces{ "a", "A", "b", "B", "z", "Z", "_", "`", "{", "~", "@", "[", "\x01", "\x7f", "\xc3\xa9", "\xc3\x89" };
        std::string s;
        for( auto n = rng() % 14; n > 0; --n ) { s += pieces[rng() % pieces.size()]; }
        return s;
    };
    for( int t = 0; t < 240; ++t )
    {
        const auto a = token();
        if( !matchesOracle( a, t % 2 == 0 ? mutate( rng, a, int( rng() % 5 ) ) : token() ) ) { return false; }
    }
    return true;
}

bool checkOracleTargetedBoundaries()
{
    constexpr std::pair<std::string_view, std::string_view> pairs[] = {
        { "ab", "ba" }, { "abcd", "bacd" }, { "abcd", "abdc" }, { "abcdef", "bcdefg" }, { "123456", "abcdef" },
        { "`{~\x01\x7f", "a`{~\x01\x7f" }, { "\xc3\xa9xyz", "\xc3\x89xzy" }, { "abcde", "abedc" },
        { "0123456789abcdefghij", "0123456789abcdefghij" }, { "0123456789", "abcdefghij" }
    };
    return std::ranges::all_of( pairs, []( auto pair ) { return matchesOracle( pair.first, pair.second ); } );
}

bool checkOracleHeapFallback()
{
    std::minstd_rand rng( 0x1108BEEFu + 1 );
    for( std::size_t t = 0; t <= 20; ++t )
    {
        std::string a( 250 + t, 'a' );
        for( std::size_t i = 0; i < a.size(); ++i ) { a[i] = char( 'a' + ( i * 7 + t ) % 26 ); }
        auto b = mutate( rng, a, int( t % 6 ) );
        if( t % 3 == 0 && b.size() >= 256 ) { std::swap( b[254], b[255] ); }
        if( t % 4 == 0 && !b.empty() ) { b[0] = rw::strkern::asciiUpper( b[0] ); }
        if( !matchesOracle( a, b ) ) { return false; }
    }
    return true;
}

bool checkLateTies()
{
    // The first two are one edit away and match six raw bytes. Folding extends the second prefix to eight.
    // The third matches all nine but costs two edits: an over-limit sentinel must not look like a tie.
    constexpr std::array<std::string_view, 3> names = { "parseAagh", "parseArGs", "parseArghXY" };
    const auto got = rw::nearestNameByEditDistance( names, "parseARgh", 3, std::identity{} );
    if( got != "parseArGs" ) { return false; }

    // All three basenames are one edit away. The smallest full path comes second, not first or last.
    rw::IngestResult ing;
    ing.files = { "z/map.h", "a/mat.h", "m/man.h" };
    return rw::nearestIndexedFile( ing, "z/max.h" ) == "a/mat.h";
}

bool suggests( std::string_view typed, std::string_view name, int limit )
{
    return !rw::nearestNameByEditDistance( std::array{ name }, typed, limit, std::identity{} ).empty();
}

bool checkNameLimits()
{
    // At zero the miss sentinel is 1, not a one-edit match. Zero-cost convention changes still qualify.
    return !suggests( "parse", "parse", -1 ) && !suggests( "parse", "parses", 0 ) && !suggests( "parse", "_parses", 0 )
        && suggests( "parse", "parses", 1 ) && suggests( "parse", "_Parse", 0 ) && !suggests( "abc", "___abd", 3 )
        && suggests( "abcd", "___abce", 3 ) && !suggests( "cache_evict", "evictCachx", 3 )
        && !suggests( "alpha_beta_cat", "beta_alpha_cot", 3 ) && !suggests( "alpha_beta_cats", "beta_alpha_cat", 3 )
        && suggests( "alpha_beta_cats", "beta_alpha_cots", 3 ) && !suggests( "alpha_beta_cats", "beta_alpha_cots", 0 )
        && !suggests( "ab_xyz", "xyz_ab", 3 ) && suggests( "abc_xyz", "xyz_abc", 3 )
        && !suggests( "wxyy_ab_c", "ab_c_wxyz", 3 ) && suggests( "wxyy_ab_cd", "ab_cd_wxyz", 3 )
        && suggests( "zeta_zeta_omega", "omega_beta_zeta", 3 ) && !suggests( "zeta_zeta_omega", "omega_beta_beta", 3 );
}

bool checkConnectors()
{
    constexpr std::array<std::pair<std::string_view, std::string_view>, 10> inverses = { {
        { "str2int", "int2str" }, { "str2int", "int_2_str" }, { "bytesPerSecond", "second_per_bytes" }, { "leftVsRight", "right_vs_left" },
        { "alpha_to_beta", "betaToAlpha" }, { "alpha_from_beta", "betaFromAlpha" }, { "alpha_into_beta", "betaIntoAlpha" },
        { "alpha_of_beta", "betaOfAlpha" }, { "alpha_per_beta", "beta_per_alphx" }, { "alpha_vs_beta", "beta_vs_alphx" }
    } };
    for( const auto& [ a, b ] : inverses )
    {
        if( suggests( b, a, 3 ) || suggests( a, b, 3 ) ) { return false; }
    }
    constexpr std::array<std::string_view, 3> names = { "vec2_normalize", "atan2_fast", "str_2_int" };
    return rw::nearestNameByEditDistance( names, "normalize_vec2", 3, std::identity{} ) == "vec2_normalize"
        && rw::nearestNameByEditDistance( names, "fast_atan2", 3, std::identity{} ) == "atan2_fast"
        && rw::nearestNameByEditDistance( names, "int_2_str", 3, std::identity{} ) == "str_2_int";
}

bool checkTierOrder()
{
    constexpr std::string_view typed = "alpha_beta_cache";
    constexpr std::array<std::string_view, 6> want = { typed, "alphaBetaCache", "alpha_beta_caches", "beta_alpha_cache", "alpha_beta_cachxx", "beta_alpha_cachx" };
    auto names = want;
    for( int pass = 0; pass < 2; ++pass )
    {
        for( std::size_t k = 1; k <= want.size(); ++k )
        {
            const auto top = rw::topNameRanks( names, typed, 3, k, std::identity{} );
            if( !std::ranges::equal( top, std::span( want ).first( k ), {}, &rw::NameRank::name ) ) { return false; }
        }
        std::ranges::reverse( names );
    }
    return true;
}

bool checkLongFoldedTie()
{
    // Equal lengths and a long differing span: the length bound and prefix alone cannot break this tie.
    const std::string body( 16384, 'a' );
    const std::string typed = "_____" + body + "_____", closer = "---__" + body + "__---", farther = "_----" + body + "----_";
    std::array<std::string_view, 2> names = { farther, closer };
    const auto project = []( std::string_view name ) { return std::string( name ); };
    for( int pass = 0; pass < 2; ++pass )
    {
        const auto ranks = rw::topNameRanks( names, std::string( typed ), 3, 2, project );
        if( ranks.size() != 2 || ranks[0].name != closer || ranks[0].score.rawDist != 6 || ranks[1].score.rawDist != 8 ) { return false; }
        if( rw::nearestNameByEditDistance( names, typed, 3, project ) != closer ) { return false; }
        std::ranges::reverse( names );
    }
    return true;
}

// The raw pass under a folded-equal tie tries a narrow band first and only widens to the separator
// count: a long shared body with few separators stays cheap (CodeRabbit on #1104), and a dense but
// close pair is not made to pay the full matrix (CodeRabbit on #1187: "_a_a_..." against "-a_a_..."
// has distance 2, not the 2,004 separators).
bool checkFoldedRawBandStartsAtSeparators()
{
    const std::string body( 1900, 'a' );
    const std::string typed = "_____" + body + "_____";
    // Folded-equal with separators on both sides, so completeScore takes the rawDistance path with an
    // unlimited tie cap on the first candidate. Four separator substitutions and four removals: raw dist 8.
    const std::string cand = "_--" + body + "--_";
    rw::NameQuery query( typed );
    const auto score = query.score( cand, 3 );
    if( score.tier != rw::NameMatchTier::FoldedExact || score.rawDist != 8 ) { return false; }
    for( int i = 0; i < 100; ++i ) { if( query.score( cand, 3 ).rawDist != 8 ) { return false; } }

    // Dense separators, small true distance: a wide first band would make this a full-matrix pass.
    std::string dense;
    for( int i = 0; i < 1000; ++i ) { dense += "a_"; }
    const std::string denseTyped = "_" + dense + "_", denseCand = "-" + dense + "-";
    rw::NameQuery denseQuery( denseTyped );
    const auto denseScore = denseQuery.score( denseCand, 3 );
    return denseScore.tier == rw::NameMatchTier::FoldedExact && denseScore.rawDist == 2;
}

bool checkNearestNamesDuplicates()
{
    using enum rw::SymKind;
    rw::IngestResult ing;
    ing.symbols = { { .kind = Function, .name = "parseArgs" }, { .kind = Method, .name = "parseArgs" }, { .kind = Section, .name = "parseArgg" },
                    { .kind = Function, .name = "parseArg" }, { .kind = Function, .name = "parseArg" }, { .kind = Function, .name = "parseArgz" },
                    { .kind = Function, .name = "parseArga" }, { .kind = Function, .name = "parsArgs" }, { .kind = Function, .name = "completelyDifferent" } };
    const std::vector<std::string> want = { "parseArg", "parseArga", "parseArgs" };
    return rw::mcpedit::nearestNames( ing, "parseArgh", 3 ) == want && rw::mcpedit::nearestNames( ing, "parseArgh", 0 ).empty();
}

bool checkPlainOrderSpecialFloats()
{
    using F = std::numeric_limits<float>;
    constexpr float nan = F::quiet_NaN(), inf = F::infinity(), tiny = F::denorm_min();
    const std::vector<float> rank = { 0.0f, -0.0f, nan, 1.5f, inf, -2.0f, -inf, tiny, -tiny, 1.5f, nan, inf, -inf };
    const auto po = rw::given_detail::plainOrder( rank );
    const std::vector<rw::NodeId> want = { 4, 11, 3, 9, 7, 0, 1, 2, 10, 8, 5, 6, 12 };
    if( po.order != want || po.pos.size() != rank.size() ) { return false; }
    for( std::size_t j = 0; j < want.size(); ++j )
    {
        if( po.pos[want[j]] != j ) { return false; }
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

    const rw::Graph g;
    const std::vector<rw::NodeId> pool = { 0, 1, 2 };
    const auto pw = poolWords( ing, pool, { 3, 4, 5 } );
    SiteScan scan{ ing, g, pool, pw, std::vector<std::uint32_t>( 6 ), std::vector<rw::NodeId>( 3, SiteScan::kUnread ) };
    std::vector<float> rel( 3 );
    const auto scores = [ & ]( float second ) { return rel[0] == 1.0f && rel[1] == second && std::abs( rel[2] - 0.70710678f ) <= 1e-6f; };
    scan.scoreSite( 0, 3, rel );
    if( !scores( 0.0f ) ) { return false; }
    scan.scoreSite( 1, 4, rel );
    if( scan.why != std::vector<std::uint8_t>{ 0, rw::kLikelyText, rw::kLikelyText } ) { return false; }
    scan.scoreSite( 2, 5, rel );
    if( !scores( 1.0f ) || scan.why != std::vector<std::uint8_t>( 3, 0 ) ) { return false; }

    // Switch row 1 to token 0 so the six rows give document frequencies 4 and 2. Check the raw cosine before the site maximum cancels a common factor.
    ing.lexTokenIds[1] = 0;
    const auto weighted = poolWords( ing, pool, { 3, 4, 5 } );
    std::vector<float> body, siteWeight;
    weighted.scoreBodies( pool.size(), pool.size(), body, siteWeight );
    // Site 3 has only token 0. Row 2 has both: cos = a / hypot(a, b) for a = ln(7/4.5), b = ln(7/2.5).
    return std::abs( body[2] - 0.39434701f ) <= 1e-6f;
}

int gCases    = 0;
int gFailures = 0;

void recordCase( const char* label, bool ok )
{
    ++gCases;
    if( !ok ) { ++gFailures; }
    rw::emitTo( stdout, "  {}  {}\n", ok ? "PASS" : "FAIL", label );
}

}   // namespace

int main()
{
    recordCase( "(U) boundedEditDistance matches unbanded OSA oracle on mixed-case/edge-ASCII/UTF-8 fuzz", checkOracleSmallAlphabet() );
    recordCase( "(U) boundedEditDistance matches oracle on band/transposition/mask/early-exit boundaries", checkOracleTargetedBoundaries() );
    recordCase( "(U) boundedEditDistance matches oracle across 250-270 byte heap fallback", checkOracleHeapFallback() );
    recordCase( "(U) edit-distance ties favor a longer folded name prefix or the smallest indexed path", checkLateTies() );
    recordCase( "(U) zero edit budget rejects sentinels and short words cannot carry swap typos", checkNameLimits() );
    recordCase( "(U) directional words and infix 2 block reorders but numeric suffixes do not", checkConnectors() );
    recordCase( "(U) all six tiers retain their order for every k in either scan direction", checkTierOrder() );
    recordCase( "(U) long folded ties compare true raw distances before prefixes in either order", checkLongFoldedTie() );
    recordCase( "(U) nearestNames excludes headings, deduplicates and replaces a full-list tie", checkNearestNamesDuplicates() );
    recordCase( "(U) folded-equal raw distance stays exact and starts at the separator count", checkFoldedRawBandStartsAtSeparators() );
    recordCase( "(U) plainOrder ranks infinities and subnormals and keeps NaNs with signed zeros", checkPlainOrderSpecialFloats() );
    recordCase( "(U) site scans isolate word weights and retain the best relation", checkSiteBodyScores() );
    rw::emitTo( stdout, "didyoumean_unit: {} case(s), {} failed\n", gCases, gFailures );
    return gFailures == 0 && gCases > 0 ? 0 : 1;
}
