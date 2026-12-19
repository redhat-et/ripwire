#pragma once

#include "platform.h"
#include "Diagnostics.h"   // ASSUME — sortedIntersectSize's sortedness precondition
#include "radixSort.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <ranges>
#include <string>
#include <type_traits>
#include <utility>
#include <string_view>
#include <vector>

namespace rw::sortutil
{

// SORTING AND SEARCHING std::string_view: ALWAYS THROUGH THIS, NEVER THROUGH operator<.
// libstdc++'s string_view three-way compare computes `n1 - n2` on size_type and lets it wrap
// (bits/string_view.h, _S_compare). That wrap is well-defined C++, but the G1 sanitizer stack runs
// -fsanitize=integer, which REPORTS it, and -fno-sanitize-recover=all turns the report into an abort.
// libc++ computes the same answer without the subtraction and never reports — so a default-comparator
// std::sort / std::binary_search / std::lower_bound over string_view is green on macOS (including the
// macOS ASan leg) and kills EVERY run on the Linux sanitizer leg the moment two compared views differ
// in length. That is not hypothetical: it took main red at 69a17f9 with `unsigned integer overflow:
// 3 - 17` raised from inside std::binary_search over the external-name veto's table.
//
// svLess is the SAME total order operator< defines, so a table already sorted under operator< stays
// sorted under this, and any container may switch to it without re-ordering. It is constexpr because
// the tables that use it prove their own sortedness in a static_assert, and std::memcmp cannot be used
// in a constant expression. test/portablebuildcheck.sh arm #6 keeps the default comparator from
// coming back.
// The three-way form, for an operator<=> over text (infra/internedtext.h): the same order, and no size subtraction.
constexpr std::strong_ordering svCompare( std::string_view a, std::string_view b ) noexcept
{
    const std::size_t n = a.size() < b.size() ? a.size() : b.size();
    for( std::size_t i = 0; i < n; ++i )
    {
        // char_traits<char>::compare is memcmp, so the order is UNSIGNED-byte order. Comparing as plain
        // char would sort a byte >= 0x80 before 'a' on a signed-char target and silently reorder a table.
        const unsigned char ca = static_cast<unsigned char>( a[ i ] );
        const unsigned char cb = static_cast<unsigned char>( b[ i ] );
        if( ca != cb )
        {
            return ca <=> cb;
        }
    }
    return a.size() <=> b.size();
}
constexpr bool svLess( std::string_view a, std::string_view b ) noexcept { return svCompare( a, b ) < 0; }

// Sort `values` and drop repeats: the sort-then-erase(unique) pair, spelled once. The de-dup is operator==, so
// `less` must group exactly the elements == calls equal (operator<, or svLess for text, per the note above).
template< class Container, class Less = std::less<> >
inline void sortUnique( Container& values, Less less = {} )
{
    std::sort( values.begin(), values.end(), less );
    values.erase( std::unique( values.begin(), values.end() ), values.end() );
}

// |a ∩ b| over two SORTED sequences, compared by operator< only. Duplicates are consumed pairwise, so this is a MULTISET
// intersection over a sequence with repeats (crossref's line lane: a line repeated twice on one side and once on the other
// counts once) and a plain set intersection over unique ones (crossref's sketches, --partition's surfaces, qdnamesake's
// subtoken and callee sets).
template< class T >
inline std::size_t sortedIntersectSize( const std::vector<T>& a, const std::vector<T>& b )
{
    // SORTEDNESS is this whole family's precondition — an unsorted input does not fail loudly, it silently
    // under-counts the intersection and quietly shifts a verdict. Free in release (__builtin_assume).
    ASSUME( std::is_sorted( a.begin(), a.end() ) );
    ASSUME( std::is_sorted( b.begin(), b.end() ) );
    std::size_t hit = 0, i = 0, j = 0;
    while( i < a.size() && j < b.size() )
    {
        if( a[i] < b[j] )
        {
            ++i;
        }
        else if( b[j] < a[i] )
        {
            ++j;
        }
        else
        {
            ++hit;
            ++i;
            ++j;
        }
    }
    return hit;
}

// ── ORDERED SEARCH: the house lower/upper bound, equal range and membership test ───────────────────────────────────
// EVERY search over a sorted sequence in src/ goes through these four (test/searchcallcheck.sh keeps std::lower_bound /
// upper_bound / equal_range / binary_search, plain or std::ranges::, from coming back). Same contracts as std, exactly:
// lowerBound = the first element not less than key (end when all are less; duplicates → the first of them), upperBound =
// the first element greater than key, equalRange = [lowerBound, upperBound), binarySearch = lowerBound lands on an
// equivalent element. Two call shapes, each matching its std twin argument for argument:
//   iterator form  lowerBound( first, last, key [, comp [, proj]] )   — comp( elem, key ) as std::lower_bound calls it
//   range form     lowerBound( range, key [, comp [, proj]] )         — std::ranges::lower_bound's shape
// so a call site migrates by renaming, and a heterogeneous comparator that compiled against std compiles here.
//
// TWO KERNELS, chosen at compile time by the KEY type (MEASURED on the M2 by bench/bench_search_ab.cpp; the tables and
// the method are in the lane's RESULT.md):
//
//   BRANCHLESS — for a cheap key (arithmetic, enum, pointer, or a std::pair of those). algorithmica.org's
//   hpc/data-structures/binary-search branchless variant, NOT Eytzinger (the tables stay in sorted order): halve the
//   remaining length every step and advance the base by `half` when the probe is still left of the answer. The
//   advance is a conditional select (csel on arm64, cmov on x86-64 — RW_UNPREDICTABLE keeps x86 clang from turning it
//   back into a branch), so a lookup costs ceil(log2 n) dependent loads and no mispredictions; the last step
//   `base += pred( *base )` turns "the last candidate" into std's answer (it is what makes n == 1 and "all less → end"
//   come out right). u32 keys on the M2: 0.45-0.92x std::lower_bound from 1 KB to 128 MB tables.
//
//   BISECT — for every other key (text, structs): the classic branchy halving std::lower_bound itself runs. A text
//   compare is a memcmp whose latency dwarfs a mispredict, and the branchy loop lets the core speculate the next
//   compare; the branchless loop serialises them and measured 1.0-1.27x SLOWER than std over svLess. So text stays on
//   the std algorithm — owned here, the same speed.
//
// No prefetch variant: prefetching both next probes (algorithmica's x86 win) measured 1.07-1.74x SLOWER than the
// plain branchless loop on the M2 at every table size from 1 KB to 128 MB, so it was dropped rather than dispatched.
//
// TEXT ORDER: when the comparator is the default (std::less<> / std::ranges::less) and a side of the compare is a
// std::string or std::string_view, the kernel compares with svLess instead — the SAME total order operator< defines,
// without libstdc++'s size subtraction (see svCompare above), so a default-comparator text search is sanitizer-safe.
namespace search_detail
{

template<class T>
inline constexpr bool isStdText = std::is_same_v<std::remove_cvref_t<T>, std::string> || std::is_same_v<std::remove_cvref_t<T>, std::string_view>;

template<class Comp>
inline constexpr bool isDefaultLess = std::is_same_v<Comp, std::less<>> || std::is_same_v<Comp, std::ranges::less>;

template<class T>
inline constexpr bool isScalarKey = std::is_arithmetic_v<T> || std::is_enum_v<T> || std::is_pointer_v<T>;

// A key whose compare is a few integer instructions: the branchless kernel's domain.
template<class T>
struct CheapKey : std::bool_constant<isScalarKey<std::remove_cvref_t<T>>>
{
};
template<class A, class B>
struct CheapKey<std::pair<A, B>> : std::bool_constant<isScalarKey<std::remove_cv_t<A>> && isScalarKey<std::remove_cv_t<B>>>
{
};
template<class T>
inline constexpr bool isCheapKey = CheapKey<std::remove_cvref_t<T>>::value;

// The comparator the kernel actually calls: the caller's, or svLess when the default would compare text.
template<class Comp>
struct HouseLess
{
    [[no_unique_address]] Comp comp;

    template<class A, class B>
    constexpr bool operator()( const A& a, const B& b ) const
    {
        if constexpr( isDefaultLess<std::remove_cvref_t<Comp>> && ( isStdText<A> || isStdText<B> ) && std::is_convertible_v<const A&, std::string_view> &&
                      std::is_convertible_v<const B&, std::string_view> )
        {
            return svLess( std::string_view( a ), std::string_view( b ) );
        }
        else
        {
            return static_cast<bool>( std::invoke( comp, a, b ) );
        }
    }
};

// The first position in [base, base + len) where `pred` is false, `pred` partitioned true-then-false. Branchless.
template<class It, class Pred>
constexpr It partitionPointBranchless( It base, std::size_t len, Pred& pred )
{
    using Diff = std::iter_difference_t<It>;
    if( len == 0 )
    {
        return base;
    }
    while( len > 1 )
    {
        const std::size_t half = len / 2;
        len -= half;
        const bool right = pred( base[ Diff( half - 1 ) ] );
        if( std::is_constant_evaluated() )
        {
            base += right ? Diff( half ) : Diff( 0 );
        }
        else
        {
            base += RW_UNPREDICTABLE( right ) ? Diff( half ) : Diff( 0 );   // a select, not a branch (platform.h)
        }
    }
    return base + Diff( pred( *base ) );
}

// The same partition point by the classic branchy bisection (std::lower_bound's own loop).
template<class It, class Pred>
constexpr It partitionPointBisect( It first, std::size_t len, Pred& pred )
{
    using Diff = std::iter_difference_t<It>;
    while( len > 0 )
    {
        const std::size_t half = len / 2;
        const It          mid  = first + Diff( half );
        if( pred( *mid ) )
        {
            first = mid + Diff( 1 );
            len -= half + 1;
        }
        else
        {
            len = half;
        }
    }
    return first;
}

// Which kernel a search runs: chosen by key type (production), or one forced (the differential test proves both exact
// on every shape, whichever the key type would pick).
enum class Variant : std::uint8_t { ByKey, Branchless, Bisect };

template<Variant V, class Key, class It, class Pred>
constexpr It runPartition( It base, std::size_t len, Pred& pred )
{
    if constexpr( V == Variant::Branchless || ( V == Variant::ByKey && isCheapKey<Key> ) )
    {
        return partitionPointBranchless( base, len, pred );
    }
    else
    {
        return partitionPointBisect( base, len, pred );
    }
}

template<Variant V, class It, class Key, class Comp, class Proj>
constexpr It lowerBoundN( It first, std::size_t len, const Key& key, Comp& comp, Proj& proj )
{
    const HouseLess<Comp&> less{ comp };
    auto pred = [ & ]( const auto& elem ) { return less( std::invoke( proj, elem ), key ); };
    return runPartition<V, Key>( first, len, pred );
}

template<Variant V, class It, class Key, class Comp, class Proj>
constexpr It upperBoundN( It first, std::size_t len, const Key& key, Comp& comp, Proj& proj )
{
    const HouseLess<Comp&> less{ comp };
    auto pred = [ & ]( const auto& elem ) { return !less( key, std::invoke( proj, elem ) ); };
    return runPartition<V, Key>( first, len, pred );
}

template<Variant V, class It, class Key, class Comp, class Proj>
constexpr std::pair<It, It> equalRangeN( It first, std::size_t len, const Key& key, Comp& comp, Proj& proj )
{
    const It lo = lowerBoundN<V>( first, len, key, comp, proj );
    const std::size_t done = std::size_t( lo - first );
    return { lo, upperBoundN<V>( lo, len - done, key, comp, proj ) };
}

template<Variant V, class It, class Key, class Comp, class Proj>
constexpr bool binarySearchN( It first, std::size_t len, const Key& key, Comp& comp, Proj& proj )
{
    const It at = lowerBoundN<V>( first, len, key, comp, proj );
    const HouseLess<Comp&> less{ comp };
    return at != first + std::iter_difference_t<It>( len ) && !less( key, std::invoke( proj, *at ) );
}

template<class It>
constexpr std::size_t spanOf( It first, It last )
{
    return std::size_t( last - first );
}

}   // namespace search_detail

// ── iterator form: std::lower_bound( first, last, key, comp ) and friends, plus an optional projection ──
template<std::random_access_iterator It, class Key, class Comp = std::less<>, class Proj = std::identity>
constexpr It lowerBound( It first, It last, const Key& key, Comp comp = {}, Proj proj = {} )
{
    return search_detail::lowerBoundN<search_detail::Variant::ByKey>( first, search_detail::spanOf( first, last ), key, comp, proj );
}

template<std::random_access_iterator It, class Key, class Comp = std::less<>, class Proj = std::identity>
constexpr It upperBound( It first, It last, const Key& key, Comp comp = {}, Proj proj = {} )
{
    return search_detail::upperBoundN<search_detail::Variant::ByKey>( first, search_detail::spanOf( first, last ), key, comp, proj );
}

template<std::random_access_iterator It, class Key, class Comp = std::less<>, class Proj = std::identity>
constexpr std::pair<It, It> equalRange( It first, It last, const Key& key, Comp comp = {}, Proj proj = {} )
{
    return search_detail::equalRangeN<search_detail::Variant::ByKey>( first, search_detail::spanOf( first, last ), key, comp, proj );
}

template<std::random_access_iterator It, class Key, class Comp = std::less<>, class Proj = std::identity>
constexpr bool binarySearch( It first, It last, const Key& key, Comp comp = {}, Proj proj = {} )
{
    return search_detail::binarySearchN<search_detail::Variant::ByKey>( first, search_detail::spanOf( first, last ), key, comp, proj );
}

// ── range form: std::ranges::lower_bound( range, key, comp, proj ) and friends ──
template<std::ranges::random_access_range R, class Key, class Comp = std::ranges::less, class Proj = std::identity>
constexpr std::ranges::borrowed_iterator_t<R> lowerBound( R&& range, const Key& key, Comp comp = {}, Proj proj = {} )
{
    const auto first = std::ranges::begin( range );
    return search_detail::lowerBoundN<search_detail::Variant::ByKey>( first, std::size_t( std::ranges::distance( range ) ), key, comp, proj );
}

template<std::ranges::random_access_range R, class Key, class Comp = std::ranges::less, class Proj = std::identity>
constexpr std::ranges::borrowed_iterator_t<R> upperBound( R&& range, const Key& key, Comp comp = {}, Proj proj = {} )
{
    const auto first = std::ranges::begin( range );
    return search_detail::upperBoundN<search_detail::Variant::ByKey>( first, std::size_t( std::ranges::distance( range ) ), key, comp, proj );
}

template<std::ranges::random_access_range R, class Key, class Comp = std::ranges::less, class Proj = std::identity>
constexpr std::ranges::borrowed_subrange_t<R> equalRange( R&& range, const Key& key, Comp comp = {}, Proj proj = {} )
{
    const auto [ lo, hi ] = search_detail::equalRangeN<search_detail::Variant::ByKey>( std::ranges::begin( range ),
                                                                                          std::size_t( std::ranges::distance( range ) ), key, comp, proj );
    return { lo, hi };
}

template<std::ranges::random_access_range R, class Key, class Comp = std::ranges::less, class Proj = std::identity>
constexpr bool binarySearch( R&& range, const Key& key, Comp comp = {}, Proj proj = {} )
{
    return search_detail::binarySearchN<search_detail::Variant::ByKey>( std::ranges::begin( range ), std::size_t( std::ranges::distance( range ) ), key,
                                                                          comp, proj );
}

// The element of `sorted` (ascending by `proj` under `less`) whose projection equals `key`, nullptr when none: the
// lowerBound-then-equality pair, spelled once.
template< class Range, class Key, class Less = std::ranges::less, class Proj = std::identity >
inline auto findSorted( Range& sorted, const Key& key, Less less = {}, Proj proj = {} ) -> decltype( &*std::ranges::begin( sorted ) )
{
    const auto it = lowerBound( sorted, key, less, proj );
    return it != std::ranges::end( sorted ) && std::invoke( proj, *it ) == key ? &*it : nullptr;
}

inline bool lessByScoreDescId( const std::vector<float>& scores, std::uint32_t a, std::uint32_t b ) noexcept
{
    if( scores[a] != scores[b] )
    {
        return scores[a] > scores[b];
    }
    return a < b;
}

template<class KeyOf>
inline void radixSortUint32ByKey( std::vector<std::uint32_t>& values, std::vector<std::uint32_t>& scratch, KeyOf keyOf )
{
    const std::size_t count = values.size();
    if( count < 2 )
    {
        return;
    }
    scratch.resize( count );
    radix::sortKeySmall( values.data(), scratch.data(), count, keyOf );
}

inline std::uint32_t nonNegativeFloatDescKey( float value ) noexcept
{
    std::uint32_t bits = std::bit_cast<std::uint32_t>( value );
    if( ( bits & 0x7fffffffu ) == 0u )
    {
        bits = 0u;   // bitwise normalization survives the global no-signed-zeros fast-math contract
    }
    return ~bits;
}

// Deterministic descending radix sort for nonnegative finite float magnitudes. This avoids libc++'s
// bitset-partition implementation, whose internal unsigned-negation idiom trips the full integer sanitizer.
inline void radixSortNonNegativeFloatsDesc( std::vector<float>& values )
{
    const std::size_t count = values.size();
    if( count < 2 )
    {
        return;
    }

    std::vector<float> scratch( count );
    radix::sortKeySmall( values.data(), scratch.data(), count, []( float value ) noexcept { return nonNegativeFloatDescKey( value ); } );
}

// Sort ids by `(scores[id] desc, id asc)`. PageRank/HITS/BM25-style score vectors are nonnegative finite
// floats, so their IEEE bits are already an ascending numeric key; bitwise-not flips that into descending
// order. Stable radix preserves the id-ascending tie-break after the optional id pre-pass.
inline void radixSortByScoreDescId( std::vector<std::uint32_t>& order, const std::vector<float>& scores, std::vector<std::uint32_t>& scratch )
{
    constexpr std::size_t kRadixThreshold = 2048;
    const std::size_t count = order.size();
    if( count < kRadixThreshold )
    {
        std::sort( order.begin(), order.end(), [ &scores ]( std::uint32_t a, std::uint32_t b ) noexcept { return lessByScoreDescId( scores, a, b ); } );
        return;
    }

    bool idsInRange = true;
    bool canUseFloatBits = true;
    for( std::uint32_t id : order )
    {
        if( id >= scores.size() || !std::isfinite( scores[ id ] ) || scores[ id ] < 0.0f )
        {
            idsInRange = id < scores.size();
            canUseFloatBits = false;
            break;
        }
    }
    if( !idsInRange )
    {
        std::sort( order.begin(), order.end() );
        return;
    }
    if( !canUseFloatBits )
    {
        std::sort( order.begin(), order.end(), [ &scores ]( std::uint32_t a, std::uint32_t b ) noexcept { return lessByScoreDescId( scores, a, b ); } );
        return;
    }

    bool isAlreadySorted = true;
    for( std::size_t i = 1; i < count; ++i )
    {
        if( lessByScoreDescId( scores, order[ i ], order[ i - 1 ] ) )
        {
            isAlreadySorted = false;
            break;
        }
    }
    if( isAlreadySorted )
    {
        return;
    }

    bool isIdSorted = true;
    for( std::size_t i = 1; i < count; ++i )
    {
        if( order[ i ] < order[ i - 1 ] )
        {
            isIdSorted = false;
            break;
        }
    }
    if( !isIdSorted )
    {
        radixSortUint32ByKey( order, scratch, []( std::uint32_t id ) noexcept { return id; } );
    }

    radixSortUint32ByKey( order, scratch, [ &scores ]( std::uint32_t id ) noexcept { return nonNegativeFloatDescKey( scores[ id ] ); } );
}

inline void radixSortByScoreDescId( std::vector<std::uint32_t>& order, const std::vector<float>& scores )
{
    std::vector<std::uint32_t> scratch;
    radixSortByScoreDescId( order, scores, scratch );
}

template<class Edge>
inline bool lessByFromTo( const Edge& a, const Edge& b ) noexcept
{
    if( a.from != b.from )
    {
        return a.from < b.from;
    }
    return a.to < b.to;
}

// Stable LSD radix for graph edge records with uint32-compatible `from` and `to` members.
// This is intentionally narrow: use it for dense POD edge lists, not string-heavy records.
template<class Edge>
inline void radixSortByFromTo( std::vector<Edge>& values, std::vector<Edge>& scratch )
{
    constexpr std::size_t kRadixThreshold = 2048;
    const std::size_t count = values.size();
    if( count < kRadixThreshold )
    {
        std::sort( values.begin(), values.end(), lessByFromTo<Edge> );
        return;
    }

    bool isAlreadySorted = true;
    for( std::size_t i = 1; i < count; ++i )
    {
        if( lessByFromTo( values[ i ], values[ i - 1 ] ) )
        {
            isAlreadySorted = false;
            break;
        }
    }
    if( isAlreadySorted )
    {
        return;
    }

    scratch.resize( count );
    const auto toKey   = []( const Edge& e ) noexcept { return std::uint32_t( e.to ); };
    const auto fromKey = []( const Edge& e ) noexcept { return std::uint32_t( e.from ); };
    radix::sortKeySmall( values.data(), scratch.data(), count, toKey );
    radix::sortKeySmall( values.data(), scratch.data(), count, fromKey );
}

template<class Edge>
inline void radixSortByFromTo( std::vector<Edge>& values )
{
    std::vector<Edge> scratch;
    radixSortByFromTo( values, scratch );
}

}   // namespace rw::sortutil
