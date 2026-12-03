#pragma once
// tablelookup.h — find a row in a small constexpr table by one of its string fields.
//
// WHY THIS EXISTS. Two independent layers grew the identical function: `lookupLang` (ingest, maps a
// file extension to a language row) and `agentTarget` (wrap, maps an agent name to its target row).
// Both are a linear scan over a constexpr array comparing one std::string_view member, returning a
// pointer or nullptr. `--quality-delta` flagged the second as a clone of the first and refused the
// change, which was correct.
//
// It lives in infra/ rather than in either caller because the alternative was worse: wrap.h and
// ingest_crawl.h share no header, so deduplicating in place would have coupled the CLI's agent table
// to the ingest hot path (lookupLang has ~21 call sites across six ingest translation units) purely to
// satisfy a lint. infra/ is below both and depends on neither, so nothing is coupled to anything.
//
// LINEAR, deliberately. These tables are ~8 and ~40 rows; a linear scan over contiguous constexpr
// storage beats any lookup structure at this size and keeps the call constant-foldable. Do not
// "optimize" this into a hash without a measurement showing one of these tables grew enough to matter.

#include "sortutil.h"   // lowerBound / binarySearch — the house ordered search
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <span>
#include <string_view>

namespace rw
{

// Row is deduced from the MEMBER POINTER, not from the container, so this binds to a C array and to a
// std::array alike — the two callers happen to use one of each (wrap's kAgentTargets is a plain array,
// ingest's kLangTable is a std::array<LangEntry, 46>).
// The KEY type is deduced too, not fixed to string_view: the third caller (lanes.h::findClaimByKey)
// matches a std::uint64_t. --quality-delta found that one — it flagged this helper as a clone of it,
// which is how a two-instance dedup turned out to be a three-instance one.
template< typename Table, typename Row, typename Key, typename Wanted >
constexpr const Row* findByField( const Table& rows, Key Row::*field, const Wanted& wanted ) noexcept
{
    for( const Row& r : rows )
    {
        if( r.*field == wanted )
        {
            return &r;
        }
    }
    return nullptr;
}

// The INDEX-shaped twin, for CONSTANT-evaluated callers only: `findByField( … ) != nullptr` inside a
// constexpr predicate is rejected by GCC under the sanitizer flags — "'(((const Row*)(& kRows)) != 0)'
// is not a constant expression" (#347) — where clang accepts it, so the documented honest-degrade GCC
// ASan path could not build. An integer not-found answer (std::size( rows )) is clean on every front end
// and keeps the static_assert diagnostics that print the offending ROW INDEX. Runtime callers keep the
// pointer form above.
template< typename Table, typename Row, typename Key, typename Wanted >
constexpr std::size_t findIndexByField( const Table& rows, Key Row::*field, const Wanted& wanted ) noexcept
{
    for( std::size_t i = 0; i < std::size( rows ); ++i )
    {
        if( rows[i].*field == wanted )
        {
            return i;
        }
    }
    return std::size( rows );
}

// The SORTED twin, for a runtime vector kept ascending by one integer field (a side table keyed by id): binary search,
// a pointer or nullptr. Three side tables shared this lower_bound-then-compare body (--quality-delta flagged the third,
// INDEX-ALIAS-CONST's alias-target table, as a clone of declinedsites.h's bound table and gitmine.h's ownership table).
template< typename Table, typename Row, typename Key, typename Wanted >
inline const Row* findSortedByField( const Table& rows, Key Row::*field, const Wanted& wanted ) noexcept
{
    const auto it = rw::sortutil::lowerBound( std::begin( rows ), std::end( rows ), wanted, [field]( const Row& r, const Wanted& w ) { return r.*field < w; } );
    return it != std::end( rows ) && ( *it ).*field == wanted ? &*it : nullptr;
}

// Membership in a small constexpr table of values (enum kinds, languages, names). Moved here from extentsuspect.h when
// defectshape.h's unchecked-status needed the same lookup (--quality-delta named the second copy a clone of a reused helper).
template<class T, std::size_t N>
constexpr bool inSet( const std::array<T, N>& set, T value ) noexcept
{
    return std::find( set.begin(), set.end(), value ) != set.end();
}

// Is `word` one of `set`? `set` is a table (C array, std::array, span) or a braced list: isOneOf( w, { "a", "b" } ).
template< typename Set = std::initializer_list<std::string_view> >
constexpr bool isOneOf( std::string_view word, const Set& set ) noexcept
{
    return std::ranges::find( set, word ) != std::ranges::end( set );
}

// A test hook's one-of-N switch: the 1-based position of environment variable `var`'s value in `names`, 0 when it is unset or
// spells none of them. A hook's enum lists None first and its values in `names` order, so the answer casts to it. Two hooks
// (handoffwindow.h, declinedsites.h) wrote this as the same ternary chain; --quality-delta flagged the second as a clone.
inline std::size_t envChoice( const char* var, std::span<const std::string_view> names ) noexcept
{
    const char* const env = std::getenv( var );
    if( env == nullptr )
    {
        return 0;
    }
    const auto hit = std::find( names.begin(), names.end(), std::string_view( env ) );
    return hit == names.end() ? 0 : std::size_t( hit - names.begin() ) + 1;
}

}   // namespace rw
