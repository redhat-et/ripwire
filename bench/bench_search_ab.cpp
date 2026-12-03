// Interleaved A/B microbenchmark: std::lower_bound versus the house ordered search (src/infra/sortutil.h), by table BYTE
// size and key type. It is the evidence behind sortutil.h's kernel choice: branchless for cheap (integer) keys, the
// classic bisection for text, and no prefetch variant.
//
// Method (the owner's 12-02 protocol for a shared, loaded machine):
//   - every cell runs N >= 15 TRIALS; each trial times every arm once, in a freshly shuffled order, so drift and other
//     lanes' builds hit all arms alike;
//   - one timing = >= 1M lookups over keys precomputed outside the timed loop; every result is folded into a checksum the
//     program prints, so nothing is dead code;
//   - reported per arm: MIN over trials (the uncontended estimate — interference only ever slows a trial), median, IQR;
//   - load1 is logged per cell;
//   - SELF-CHECK: `house` is the by-key-type kernel src/ calls, so its min must sit within 15 % of the min of the kernel
//     it selects (branchless for u32, bisect for text); a cell where it does not is flagged `!`, and a table with any
//     flag is not to be trusted.
//
// Arms (ns per lookup):
//   std        std::lower_bound — svLess for text, as src/ called it before the house search
//   branchless the house branchless kernel, forced
//   bisect     the house classic (branchy) bisection, forced
//   prefetch   BENCH-LOCAL: branchless + a prefetch of both next probes (algorithmica's x86 variant) — kept here as the
//              evidence it was dropped on; re-run it on an x86 host before reviving it
//   house      what src/ calls: rw::sortutil::lowerBound, kernel chosen by key type
//   prefix     TEXT ONLY, BENCH-LOCAL: a parallel array of 8-byte big-endian prefixes, svCompare only where prefixes tie
//              (table bytes then include the prefix array: 24n instead of 16n) — the STRING-STORAGE card's evidence
//
// Build: c++ -O3 -mcpu=apple-m1 -std=c++23 bench/bench_search_ab.cpp src/infra/diagnostics.cpp -Isrc -Isrc/infra -Ithird_party -o /tmp/ripwire_search_ab
// Run:   /tmp/ripwire_search_ab [trials=15] [maxLog2Bytes=27] [queries=1000000]

#include "infra/sortutil.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <stdlib.h>   // getloadavg

namespace
{

namespace su = rw::sortutil;
namespace sd = rw::sortutil::search_detail;

struct Rng
{
    std::uint64_t s;
    std::uint64_t next()
    {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return s * 2685821657736338717ull;
    }
};

using Clock = std::chrono::steady_clock;

double load1()
{
    double l[ 3 ] = {};
    return getloadavg( l, 3 ) > 0 ? l[ 0 ] : -1.0;
}

struct Arm
{
    const char*                   name;
    std::function<std::size_t()> run;     // performs all queries, returns the checksum
    std::vector<double>           ns;     // ns per lookup, one per trial
    std::size_t                   checksum = 0;
};

struct Stats
{
    double min, med, iqr;
};

Stats statsOf( std::vector<double> v )
{
    std::sort( v.begin(), v.end() );
    const auto at = [ & ]( double q ) { return v[ std::size_t( q * double( v.size() - 1 ) + 0.5 ) ]; };
    return { v.front(), at( 0.5 ), at( 0.75 ) - at( 0.25 ) };
}

std::size_t g_checksum = 0;
int         g_flagged  = 0;

// Runs every arm `trials` times in shuffled order and prints one table row. Returns nothing; prints the row.
void runCell( std::size_t bytes, std::size_t n, std::size_t queries, int trials, std::vector<Arm>& arms, Rng& rng, bool text )
{
    std::vector<std::size_t> order( arms.size() );
    for( std::size_t i = 0; i < order.size(); ++i ) { order[ i ] = i; }
    const double loadBefore = load1();
    for( int t = 0; t < trials; ++t )
    {
        for( std::size_t i = order.size(); i > 1; --i )
        {
            std::swap( order[ i - 1 ], order[ rng.next() % i ] );
        }
        for( std::size_t a : order )
        {
            const auto t0 = Clock::now();
            const std::size_t sum = arms[ a ].run();
            const auto t1 = Clock::now();
            arms[ a ].ns.push_back( double( std::chrono::duration_cast<std::chrono::nanoseconds>( t1 - t0 ).count() ) / double( queries ) );
            arms[ a ].checksum = sum;
        }
    }
    // every arm computes the same lower bounds (prefix included), so the checksums must agree
    for( const Arm& a : arms )
    {
        if( a.checksum != arms[ 0 ].checksum )
        {
            std::printf( "CHECKSUM MISMATCH %s %zu vs %zu\n", a.name, a.checksum, arms[ 0 ].checksum );
            std::exit( 1 );
        }
    }
    g_checksum ^= arms[ 0 ].checksum;
    std::vector<Stats> st;
    for( const Arm& a : arms ) { st.push_back( statsOf( a.ns ) ); }
    // arms: 0 std, 1 branchless, 2 bisect, 3 prefetch, 4 house, [5 prefix]; house runs branchless for u32, bisect for text
    const double chosen = text ? st[ 2 ].min : st[ 1 ].min;
    const bool   flag   = st[ 4 ].min > chosen * 1.15 || st[ 4 ].min < chosen / 1.15;
    g_flagged += flag ? 1 : 0;
    std::printf( "| %zu | %zu |", bytes, n );
    for( const Stats& s : st ) { std::printf( " %.1f (%.1f ±%.1f) |", s.min, s.med, s.iqr ); }
    std::printf( " %.2f | %.2f | %.2f | %.2f |", st[ 1 ].min / st[ 0 ].min, st[ 2 ].min / st[ 0 ].min, st[ 3 ].min / st[ 1 ].min, st[ 4 ].min / st[ 0 ].min );
    if( text ) { std::printf( " %.2f |", st[ 5 ].min / st[ 0 ].min ); }
    std::printf( " %s | %.1f |\n", flag ? "!" : "ok", loadBefore );
    std::fflush( stdout );
}

// ── the dropped prefetch variant, bench-local: branchless + a prefetch of both possible next probes ──
template<class T, class Less>
std::size_t lowerBoundPrefetch( const T* first, std::size_t len, const T& key, Less less )
{
    const T* base = first;
    if( len == 0 )
    {
        return 0;
    }
    while( len > 1 )
    {
        const std::size_t half = len / 2;
        len -= half;
        __builtin_prefetch( base + len / 2, 0, 3 );
        __builtin_prefetch( base + half + len / 2, 0, 3 );
        base += RW_UNPREDICTABLE( less( base[ half - 1 ], key ) ) ? half : 0;
    }
    return std::size_t( base - first ) + std::size_t( less( *base, key ) );
}

// ── the SoA text index measured here (kept in the bench, not src/, unless it wins) ──
std::uint64_t prefixOf( std::string_view s )
{
    std::uint64_t p = 0;
    for( std::size_t i = 0; i < 8; ++i )
    {
        p = ( p << 8 ) | ( i < s.size() ? std::uint64_t( static_cast<unsigned char>( s[ i ] ) ) : 0u );
    }
    return p;
}

struct PrefixTable
{
    std::vector<std::uint64_t>    prefix;
    std::vector<std::string_view> text;

    std::size_t lowerBound( std::string_view key, std::uint64_t kp ) const
    {
        const std::uint64_t* const first = prefix.data();
        const std::uint64_t*       base  = first;
        std::size_t                len   = prefix.size();
        if( len == 0 )
        {
            return 0;
        }
        const auto less = [ & ]( const std::uint64_t* at )
        {
            const std::uint64_t p = *at;
            return p < kp || ( p == kp && su::svLess( text[ std::size_t( at - first ) ], key ) );
        };
        while( len > 1 )
        {
            const std::size_t half = len / 2;
            len -= half;
            base += RW_UNPREDICTABLE( less( base + half - 1 ) ) ? half : 0;
        }
        return std::size_t( base - first ) + std::size_t( less( base ) );
    }
};

void benchU32( int trials, int maxLog2, std::size_t queries )
{
    std::printf( "\n## u32 keys (table bytes = 4n). Cells: min (median ±IQR) ns/lookup over %d shuffled trials of %zu lookups\n", trials, queries );
    std::printf( "| bytes | n | std | branchless | bisect | prefetch | house | branchless/std | bisect/std | prefetch/branchless | house/std | self-check | load1 |\n|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|:-:|---:|\n" );
    Rng rng{ 0x9E3779B97F4A7C15ull };
    for( int lg = 10; lg <= maxLog2; ++lg )
    {
        const std::size_t n = ( std::size_t( 1 ) << lg ) / sizeof( std::uint32_t );
        std::vector<std::uint32_t> t( n );
        for( auto& v : t ) { v = std::uint32_t( rng.next() ); }
        std::sort( t.begin(), t.end() );
        std::vector<std::uint32_t> keys( queries );
        for( auto& k : keys ) { k = std::uint32_t( rng.next() ); }
        std::vector<Arm> arms;
        arms.push_back( { "std", [ & ] { std::size_t s = 0; for( auto k : keys ) { s += std::size_t( std::lower_bound( t.begin(), t.end(), k ) - t.begin() ); } return s; } } );
        arms.push_back( { "branchless", [ & ] { std::size_t s = 0; std::less<> c; std::identity p; for( auto k : keys ) { s += std::size_t( sd::lowerBoundN<sd::Variant::Branchless>( t.data(), n, k, c, p ) - t.data() ); } return s; } } );
        arms.push_back( { "bisect", [ & ] { std::size_t s = 0; std::less<> c; std::identity p; for( auto k : keys ) { s += std::size_t( sd::lowerBoundN<sd::Variant::Bisect>( t.data(), n, k, c, p ) - t.data() ); } return s; } } );
        arms.push_back( { "prefetch", [ & ] { std::size_t s = 0; for( auto k : keys ) { s += lowerBoundPrefetch( t.data(), n, k, std::less<>{} ); } return s; } } );
        arms.push_back( { "house", [ & ] { std::size_t s = 0; for( auto k : keys ) { s += std::size_t( su::lowerBound( t.begin(), t.end(), k ) - t.begin() ); } return s; } } );
        runCell( n * 4, n, queries, trials, arms, rng, false );
    }
}

void benchText( int trials, int maxLog2, std::size_t queries )
{
    std::printf( "\n## string_view keys (table bytes = 16n; the prefix arm adds 8n). Cells: min (median ±IQR) ns/lookup over %d shuffled trials of %zu lookups\n", trials, queries );
    std::printf( "| bytes | n | std+svLess | branchless | bisect | prefetch | house | prefix | branchless/std | bisect/std | prefetch/branchless | house/std | prefix/std | self-check | load1 |\n|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|:-:|---:|\n" );
    Rng rng{ 0xD1B54A32D192ED03ull };
    // identifier-like keys with shared stems, as symbol and path tables have
    static const char* kStems[] = { "get", "set", "src/", "src/infra/", "rw::sortutil::", "handle", "m_", "test_" };
    for( int lg = 10; lg <= maxLog2 - 1; ++lg )
    {
        const std::size_t n = ( std::size_t( 1 ) << lg ) / sizeof( std::string_view );
        std::vector<std::string> pool( n );
        for( auto& s : pool )
        {
            const std::uint64_t r = rng.next();
            s = std::string( kStems[ r % 8 ] ) + std::to_string( ( r >> 8 ) % ( n * 4 + 1 ) ) + ( ( r >> 40 ) % 3 == 0 ? "Impl" : "" );
        }
        std::sort( pool.begin(), pool.end(), su::svLess );
        std::vector<std::string_view> t( pool.begin(), pool.end() );
        PrefixTable pt;
        pt.text = t;
        for( auto s : t ) { pt.prefix.push_back( prefixOf( s ) ); }
        // a distinct-key pool much smaller than `queries` keeps memory sane; the query sequence indexes into it
        const std::size_t distinct = std::min<std::size_t>( queries, 1u << 18 );
        std::vector<std::string> keyPool( distinct );
        for( std::size_t i = 0; i < distinct; ++i )
        {
            const std::uint64_t r = rng.next();
            keyPool[ i ] = ( r & 1 ) ? std::string( t[ ( r >> 1 ) % n ] ) : std::string( kStems[ r % 8 ] ) + std::to_string( ( r >> 8 ) % ( n * 4 + 1 ) );
        }
        std::vector<std::string_view> keys( queries );
        std::vector<std::uint64_t>    keyPrefix( queries );
        for( std::size_t i = 0; i < queries; ++i )
        {
            keys[ i ]      = keyPool[ rng.next() % distinct ];
            keyPrefix[ i ] = prefixOf( keys[ i ] );   // precomputed, like the keys: the arm times the search only
        }
        std::vector<Arm> arms;
        arms.push_back( { "std", [ & ] { std::size_t s = 0; for( auto k : keys ) { s += std::size_t( std::lower_bound( t.begin(), t.end(), k, su::svLess ) - t.begin() ); } return s; } } );
        arms.push_back( { "branchless", [ & ] { std::size_t s = 0; auto c = su::svLess; std::identity p; for( auto k : keys ) { s += std::size_t( sd::lowerBoundN<sd::Variant::Branchless>( t.data(), n, k, c, p ) - t.data() ); } return s; } } );
        arms.push_back( { "bisect", [ & ] { std::size_t s = 0; auto c = su::svLess; std::identity p; for( auto k : keys ) { s += std::size_t( sd::lowerBoundN<sd::Variant::Bisect>( t.data(), n, k, c, p ) - t.data() ); } return s; } } );
        arms.push_back( { "prefetch", [ & ] { std::size_t s = 0; for( auto k : keys ) { s += lowerBoundPrefetch( t.data(), n, k, su::svLess ); } return s; } } );
        arms.push_back( { "house", [ & ] { std::size_t s = 0; for( auto k : keys ) { s += std::size_t( su::lowerBound( t.begin(), t.end(), k, su::svLess ) - t.begin() ); } return s; } } );
        arms.push_back( { "prefix", [ & ] { std::size_t s = 0; for( std::size_t i = 0; i < keys.size(); ++i ) { s += pt.lowerBound( keys[ i ], keyPrefix[ i ] ); } return s; } } );
        runCell( n * 16, n, queries, trials, arms, rng, true );
    }
}

}   // namespace

int main( int argc, char** argv )
{
    const int         trials  = argc > 1 ? std::atoi( argv[ 1 ] ) : 15;
    const int         maxLog2 = argc > 2 ? std::atoi( argv[ 2 ] ) : 27;
    const std::size_t queries = argc > 3 ? std::size_t( std::atoll( argv[ 3 ] ) ) : 1000000;
    std::printf( "search A/B: trials=%d queries=%zu load1=%.1f\n", trials, queries, load1() );
    benchU32( trials, maxLog2, queries );
    benchText( trials, maxLog2, queries );
    std::printf( "\nchecksum=%zu flagged_cells=%d (%s)\n", g_checksum, g_flagged, g_flagged == 0 ? "table trusted" : "table NOT trusted: house strayed >15% from the kernel it selects" );
    return 0;
}
