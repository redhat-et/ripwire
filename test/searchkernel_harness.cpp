// searchkernel_harness.cpp — differential test of the house ordered search (src/infra/sortutil.h: lowerBound, upperBound,
// equalRange, binarySearch) against std::. Driven by test/searchkernelcheck.sh under the full G1 sanitizer set.
//
// Every shape runs THREE ways — the by-key-type choice production calls, the branchless kernel forced, and the
// bisect kernel forced — so both kernels are proven exact on every shape, whichever one the key type picks. Shapes: integer keys (u32, u64, signed with negatives, a C array through
// pointers), text keys (std::string_view and std::string under the default comparator, svLess explicit, a char-array
// key), a member projection, std::pair under its default operator<, heterogeneous one-sided comparators, and a
// descending comparator. Sizes 0..96 exhaustively, then random sizes to ~10^5; values drawn from a narrow range so
// runs of duplicates are the norm; keys below, inside and above the table.
//
// The std ORACLE never uses a default comparator on text: libstdc++'s string compare subtracts sizes and the
// sanitizer leg aborts on it (sortutil.h's svCompare note). svLess is the same order, so the oracle is unchanged.
//
// Prints one PASS line per arm with its case count; exits 1 on the first mismatch and 1 if any arm ran zero cases.

#include "harnesscommon.h"   // DeterministicRng — libc++'s mt19937 trips the unsigned-shift check under G1
#include "infra/sortutil.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

namespace su = rw::sortutil;
namespace sd = rw::sortutil::search_detail;
using sd::Variant;

std::size_t g_failures = 0;

void fail( const char* arm, const char* op, std::size_t n, std::size_t keyIndex, long want, long got )
{
    if( g_failures++ < 20 )
    {
        std::printf( "FAIL %s %s n=%zu key#%zu want=%ld got=%ld\n", arm, op, n, keyIndex, want, got );
    }
}

// One arm: compares all four operations for every key, in all three variants, against the std oracle.
// `oracleLess` is what std:: is handed (iterator form, so comp( elem, key ) and comp( key, elem ) must both work);
// `houseComp`/`proj` are what the house kernel is handed (the call-site shape under test).
template<class T, class Key, class OracleLess, class HouseComp, class Proj>
std::size_t checkAll( const char* arm, const std::vector<T>& table, const std::vector<Key>& keys, OracleLess oracleLess, HouseComp houseComp, Proj proj )
{
    std::size_t cases = 0;
    const T*    first = table.data();
    const std::size_t n = table.size();
    for( std::size_t k = 0; k < keys.size(); ++k )
    {
        const Key& key = keys[ k ];
        const long wantLo = long( std::lower_bound( table.begin(), table.end(), key, oracleLess ) - table.begin() );
        const long wantHi = long( std::upper_bound( table.begin(), table.end(), key, oracleLess ) - table.begin() );
        const auto [ eqLo, eqHi ] = std::equal_range( table.begin(), table.end(), key, oracleLess );
        const bool wantHas = std::binary_search( table.begin(), table.end(), key, oracleLess );
        if( long( eqLo - table.begin() ) != wantLo || long( eqHi - table.begin() ) != wantHi )
        {
            fail( arm, "oracle-self", n, k, wantLo, long( eqLo - table.begin() ) );
        }

        const auto runVariant = [ & ]< Variant V >( const char* op )
        {
            HouseComp c = houseComp;
            Proj      p = proj;
            const long lo = long( sd::lowerBoundN<V>( first, n, key, c, p ) - first );
            const long hi = long( sd::upperBoundN<V>( first, n, key, c, p ) - first );
            const auto [ rLo, rHi ] = sd::equalRangeN<V>( first, n, key, c, p );
            const bool has = sd::binarySearchN<V>( first, n, key, c, p );
            if( lo != wantLo ) { fail( arm, op, n, k, wantLo, lo ); }
            if( hi != wantHi ) { fail( arm, op, n, k, wantHi, hi ); }
            if( long( rLo - first ) != wantLo || long( rHi - first ) != wantHi ) { fail( arm, op, n, k, wantLo * 100000 + wantHi, long( rLo - first ) * 100000 + long( rHi - first ) ); }
            if( has != wantHas ) { fail( arm, op, n, k, wantHas, has ); }
        };
        runVariant.template operator()< Variant::Branchless >( "branchless" );
        runVariant.template operator()< Variant::Bisect >( "bisect" );
        runVariant.template operator()< Variant::ByKey >( "by-key" );

        // the public spellings: iterator form and range form must agree with the oracle too
        if( long( su::lowerBound( table.begin(), table.end(), key, houseComp, proj ) - table.begin() ) != wantLo ) { fail( arm, "iter-lb", n, k, wantLo, -1 ); }
        if( long( su::upperBound( table.begin(), table.end(), key, houseComp, proj ) - table.begin() ) != wantHi ) { fail( arm, "iter-ub", n, k, wantHi, -1 ); }
        if( su::binarySearch( table.begin(), table.end(), key, houseComp, proj ) != wantHas ) { fail( arm, "iter-bs", n, k, wantHas, -1 ); }
        if( long( su::lowerBound( table, key, houseComp, proj ) - table.begin() ) != wantLo ) { fail( arm, "range-lb", n, k, wantLo, -1 ); }
        if( long( su::upperBound( table, key, houseComp, proj ) - table.begin() ) != wantHi ) { fail( arm, "range-ub", n, k, wantHi, -1 ); }
        const auto er = su::equalRange( table, key, houseComp, proj );
        if( long( er.begin() - table.begin() ) != wantLo || long( er.end() - table.begin() ) != wantHi ) { fail( arm, "range-er", n, k, wantLo, -1 ); }
        if( su::binarySearch( table, key, houseComp, proj ) != wantHas ) { fail( arm, "range-bs", n, k, wantHas, -1 ); }
        ++cases;
    }
    return cases;
}

// Table sizes: every size 0..96 (all the halving-tail shapes), then random sizes up to ~10^5.
std::vector<std::size_t> sizes( DeterministicRng& rng )
{
    std::vector<std::size_t> out;
    for( std::size_t n = 0; n <= 96; ++n )
    {
        out.push_back( n );
    }
    for( std::size_t n : { 127u, 128u, 129u, 255u, 256u, 1023u, 1024u, 1025u, 4095u, 65535u, 65536u, 100000u } )
    {
        out.push_back( n );
    }
    for( int i = 0; i < 24; ++i )
    {
        out.push_back( 97 + std::size_t( rng.next() % ( 100000 - 97 ) ) );
    }
    return out;
}

// Keys for one table: every distinct value (hits, including the duplicate runs), the neighbours of each sampled value
// (misses between runs), and the extremes below and above the table.
template<class V>
std::vector<V> keysFor( const std::vector<V>& sortedValues, DeterministicRng& rng, V below, V above )
{
    std::vector<V> keys{ below, above };
    if( sortedValues.empty() )
    {
        return keys;
    }
    const std::size_t want = std::min<std::size_t>( sortedValues.size(), 64 );
    for( std::size_t i = 0; i < want; ++i )
    {
        keys.push_back( sortedValues[ std::size_t( rng.next() % sortedValues.size() ) ] );
    }
    keys.push_back( sortedValues.front() );
    keys.push_back( sortedValues.back() );
    return keys;
}

struct Row
{
    std::uint32_t key = 0;
    std::uint32_t payload = 0;
};

std::string textOf( std::uint64_t v )
{
    // short and long strings sharing prefixes, so length ties and prefix ties both occur; one byte >= 0x80 to pin
    // unsigned-byte order
    std::string s = "k" + std::to_string( v % 97 );
    if( v % 3 == 0 )
    {
        s += "_suffix_" + std::to_string( v );
    }
    if( v % 11 == 0 )
    {
        s += char( 0xC3 );
    }
    return s;
}

// The tables in src/ that prove sortedness at compile time also search at compile time: keep the kernel constexpr.
constexpr std::array<std::string_view, 5> kConstTable{ "alpha", "beta", "delta", "gamma", "zeta" };
static_assert( su::binarySearch( kConstTable, std::string_view( "delta" ), su::svLess ) );
static_assert( !su::binarySearch( kConstTable, std::string_view( "epsilon" ) ) );
static_assert( su::lowerBound( kConstTable.begin(), kConstTable.end(), std::string_view( "c" ), su::svLess ) - kConstTable.begin() == 2 );
static_assert( su::upperBound( kConstTable, std::string_view( "zeta" ) ) == kConstTable.end() );
constexpr std::array<int, 6> kConstInts{ 1, 3, 3, 3, 7, 9 };
static_assert( su::equalRange( kConstInts, 3 ).size() == 3 );
static_assert( su::lowerBound( kConstInts, 0 ) == kConstInts.begin() );
static_assert( su::lowerBound( kConstInts, 10 ) == kConstInts.end() );

}   // namespace

int main()
{
    DeterministicRng rng{ 0x5EA2C4u };
    std::size_t total = 0;
    std::size_t armsRun = 0;

    const auto report = [ & ]( const char* arm, std::size_t cases )
    {
        std::printf( "%s %s cases=%zu\n", cases > 0 ? "PASS" : "FAIL", arm, cases );
        if( cases == 0 )
        {
            ++g_failures;
        }
        total += cases;
        ++armsRun;
    };

    std::size_t cU32 = 0, cU64 = 0, cI64 = 0, cArr = 0, cSv = 0, cSvExplicit = 0, cStr = 0, cLit = 0, cProj = 0, cPair = 0, cHetero = 0, cDesc = 0;
    for( std::size_t n : sizes( rng ) )
    {
        // duplicate-heavy: values from a range ~n/4 wide (at least 3), so most values repeat
        const std::uint64_t span = std::max<std::uint64_t>( 3, n / 4 ) + 1;
        const auto val = [ & ]( DeterministicRng& g ) { return g.next() % span; };

        std::vector<std::uint32_t> u32( n );
        for( auto& v : u32 ) { v = std::uint32_t( val( rng ) ) * 2 + 1; }   // odd only, so even keys miss
        std::sort( u32.begin(), u32.end() );
        auto k32 = keysFor<std::uint32_t>( u32, rng, 0u, 0xFFFFFFFFu );
        for( std::uint32_t i = 0; i < 8; ++i ) { k32.push_back( std::uint32_t( val( rng ) ) * 2 ); }
        cU32 += checkAll( "u32", u32, k32, std::less<>{}, std::less<>{}, std::identity{} );

        std::vector<std::uint64_t> u64( n );
        for( auto& v : u64 ) { v = ( val( rng ) << 33 ) | 1u; }
        std::sort( u64.begin(), u64.end() );
        cU64 += checkAll( "u64", u64, keysFor<std::uint64_t>( u64, rng, 0u, ~std::uint64_t( 0 ) ), std::less<>{}, std::ranges::less{}, std::identity{} );

        std::vector<std::int64_t> i64( n );
        for( auto& v : i64 ) { v = std::int64_t( val( rng ) ) - std::int64_t( n / 8 ); }
        std::sort( i64.begin(), i64.end() );
        cI64 += checkAll( "i64-negative", i64, keysFor<std::int64_t>( i64, rng, INT64_MIN, INT64_MAX ), std::less<>{}, std::less<>{}, std::identity{} );

        std::vector<std::string_view> sv;
        std::vector<std::string> owned( n );
        for( auto& s : owned ) { s = textOf( val( rng ) ); }
        std::sort( owned.begin(), owned.end(), su::svLess );
        sv.assign( owned.begin(), owned.end() );
        std::vector<std::string_view> svKeys = keysFor<std::string_view>( sv, rng, std::string_view( "" ), std::string_view( "\xFF\xFF" ) );
        std::vector<std::string> missOwned;
        for( int i = 0; i < 6; ++i ) { missOwned.push_back( textOf( val( rng ) ) + "x" ); missOwned.push_back( "k" ); }
        for( const auto& m : missOwned ) { svKeys.push_back( m ); }
        cSv += checkAll( "sv-default-comp", sv, svKeys, su::svLess, std::ranges::less{}, std::identity{} );
        cSvExplicit += checkAll( "sv-svLess", sv, svKeys, su::svLess, su::svLess, std::identity{} );
        cStr += checkAll( "string-table-sv-key", owned, svKeys, []( std::string_view a, std::string_view b ) { return su::svLess( a, b ); }, std::less<>{},
                          std::identity{} );

        // a char-array literal key against a string_view table under the default comparator (externalnames.h shape)
        {
            std::vector<const char*> lits{ "k1", "k42", "k5_suffix_5", "zz" };
            std::size_t c = 0;
            for( const char* lit : lits )
            {
                const std::vector<std::string_view> one{ std::string_view( lit ) };
                c += checkAll( "sv-literal-key", sv, one, su::svLess, std::less<>{}, std::identity{} );
            }
            cLit += c;
        }

        std::vector<Row> rows( n );
        for( std::size_t i = 0; i < n; ++i ) { rows[ i ] = Row{ std::uint32_t( val( rng ) ), std::uint32_t( i ) }; }
        std::stable_sort( rows.begin(), rows.end(), []( const Row& a, const Row& b ) { return a.key < b.key; } );
        std::vector<std::uint32_t> rowKeys;
        for( const Row& r : rows ) { rowKeys.push_back( r.key ); }
        struct RowOracle
        {
            bool operator()( const Row& r, std::uint32_t k ) const { return r.key < k; }
            bool operator()( std::uint32_t k, const Row& r ) const { return k < r.key; }
        };
        cProj += checkAll( "member-projection", rows, keysFor<std::uint32_t>( rowKeys, rng, 0u, 0xFFFFFFFFu ), RowOracle{}, std::ranges::less{}, &Row::key );
        cHetero += checkAll( "heterogeneous-comp", rows, keysFor<std::uint32_t>( rowKeys, rng, 0u, 0xFFFFFFFFu ), RowOracle{}, RowOracle{}, std::identity{} );

        std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs( n );
        for( auto& p : pairs ) { p = { std::uint32_t( val( rng ) ), std::uint32_t( val( rng ) % 4 ) }; }
        std::sort( pairs.begin(), pairs.end() );
        auto pairKeys = keysFor<std::pair<std::uint32_t, std::uint32_t>>( pairs, rng, { 0u, 0u }, { 0xFFFFFFFFu, 0u } );
        for( std::uint32_t i = 0; i < 6; ++i ) { pairKeys.push_back( { std::uint32_t( val( rng ) ), 0u } ); }
        cPair += checkAll( "pair-default", pairs, pairKeys, std::less<>{}, std::less<>{}, std::identity{} );

        std::vector<std::uint32_t> desc = u32;
        std::reverse( desc.begin(), desc.end() );
        cDesc += checkAll( "descending-greater", desc, k32, std::greater<>{}, std::greater<>{}, std::identity{} );

        // a C array through raw pointers (the std::begin( kTable ) shape)
        if( n <= 96 )
        {
            std::uint32_t arr[ 97 ] = {};
            std::copy( u32.begin(), u32.end(), arr );
            std::size_t c = 0;
            for( std::uint32_t key : k32 )
            {
                const std::uint32_t* lo = su::lowerBound( arr, arr + n, key );
                const std::uint32_t* stdLo = std::lower_bound( arr, arr + n, key );
                const bool has = su::binarySearch( arr, arr + n, key );
                if( lo != stdLo || has != std::binary_search( arr, arr + n, key ) ) { fail( "c-array", "ptr", n, c, long( stdLo - arr ), long( lo - arr ) ); }
                ++c;
            }
            cArr += c;
        }
    }

    report( "u32", cU32 );
    report( "u64", cU64 );
    report( "i64-negative", cI64 );
    report( "c-array", cArr );
    report( "sv-default-comp", cSv );
    report( "sv-svLess", cSvExplicit );
    report( "string-table-sv-key", cStr );
    report( "sv-literal-key", cLit );
    report( "member-projection", cProj );
    report( "pair-default", cPair );
    report( "heterogeneous-comp", cHetero );
    report( "descending-greater", cDesc );

    // the key-type choice itself: integer and pair keys take the branchless kernel, text and struct keys the bisect one
    static_assert( sd::isCheapKey<std::uint32_t> && sd::isCheapKey<std::int64_t> && sd::isCheapKey<const std::uint64_t&> );
    static_assert( sd::isCheapKey<std::pair<std::uint32_t, std::uint32_t>> && sd::isCheapKey<const Row*> );
    static_assert( !sd::isCheapKey<std::string_view> && !sd::isCheapKey<std::string> && !sd::isCheapKey<Row> );
    std::printf( "searchkernel: arms=%zu total_cases=%zu failures=%zu\n", armsRun, total, g_failures );
    return g_failures == 0 && total > 0 ? 0 : 1;
}
