#pragma once
// order.h — the super-linear quality kind's order lattice: the order of one site (D5), its order token, the significance
// tier of its drivers (D21), and the row's why= text. It never reads tokens: loopfacts.h hands it the facts of one site.
//
// A site's order is k = e + (the enclosing scaling loops in which the operand is invariant, or grows): an operation that
// scans a different piece each trip (the operand is the loop's item) is not multiplied by that loop. k >= 2 is a row.
// N log N alone is not a row: a sort outside a loop is the price of sorting.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <tuple>

namespace rw::order
{

// An order: N^k, times log N when `log`.
struct Order
{
    std::uint8_t k   = 0;
    bool         log = false;
    friend bool  operator==( const Order&, const Order& ) = default;
};

// The order tokens, a closed alphabet (D8). `exp?` is stage 3's and is never produced here.
inline constexpr std::array<std::string_view, 6> kOrderTokens = { "N^2", "N^2 log N", "N^3", "N^3 log N", "N^4+", "exp?" };

inline constexpr bool isRow( Order o ) noexcept
{
    return o.k >= 2;
}

// The index of an order's token in kOrderTokens: the listing's order rank (N^2 lowest, N^4+ highest).
inline constexpr std::size_t orderIndex( Order o ) noexcept
{
    if( o.k >= 4 )
    {
        return 4;
    }
    return ( o.k == 3 ? 2 : 0 ) + ( o.log ? 1 : 0 );
}

inline constexpr std::string_view orderToken( Order o ) noexcept
{
    return kOrderTokens[ orderIndex( o ) ];
}

// What a driver is (D3), for the tier. Whole: a member, or a field of an object the function did not derive from a loop
// item (`ing.symbols`, `rule.readers`). Grows: a container the multiplying loop appends to. Local: a container or bound
// local to the function. Param: a bare parameter (its size is the caller's: stage 2 knows it, stage 1 does not).
enum class DriverClass : std::uint8_t
{
    Whole,
    Grows,
    Local,
    Param,
};

// D21: T1 every driver Whole or Grows; T3 every driver a parameter (HELD in stage 1: computed, never printed, owner
// 11-28 answer 3); T2 the rest.
enum class Tier : std::uint8_t
{
    T1 = 1,
    T2 = 2,
    T3 = 3,
};

inline constexpr Tier tierOf( std::span<const DriverClass> drivers ) noexcept
{
    bool allStrong = true, allParam = true;
    for( const DriverClass d : drivers )
    {
        allStrong = allStrong && ( d == DriverClass::Whole || d == DriverClass::Grows );
        allParam  = allParam && d == DriverClass::Param;
    }
    if( drivers.empty() || allParam )
    {
        return Tier::T3;
    }
    return allStrong ? Tier::T1 : Tier::T2;
}

inline constexpr std::string_view tierName( Tier t ) noexcept
{
    return t == Tier::T1 ? "T1" : t == Tier::T2 ? "T2" : "T3";
}

// SL-RANK: how large the containers a site multiplies are likely to be. Small: a small-set noun (words, kinds) or a
// test/bench file; Whole: the inner operand is the whole input (a member, a repo root, or the loop's own container twice).
enum class SizeBand : std::uint8_t
{
    Small,
    Plain,
    Whole,
};

// A site's place in the kind's listing. Reorder only: the key never drops or rewords a row.
struct RankKey
{
    bool     byteOp = false;   // the operation reads a byte buffer from its start or moves a whole buffer
    Tier     tier   = Tier::T2;
    SizeBand band   = SizeBand::Plain;
    Order    order;
};

// True when `a` lists ahead of `b`: a byte-buffer operation first, then T1 before T2, then the larger band, then the
// higher order.
inline constexpr bool rankLess( const RankKey& a, const RankKey& b ) noexcept
{
    // Each descending field takes b's value on the left: one lexicographic comparison, ascending tier only.
    return std::tuple( b.byteOp, a.tier, b.band, orderIndex( b.order ) ) < std::tuple( a.byteOp, b.tier, a.band, orderIndex( a.order ) );
}

// A driver as the row names it: the container expression's last two path segments, and its class.
struct Driver
{
    std::string label;
    DriverClass cls = DriverClass::Local;
};

// why= (D8): the order token, the drivers outer to inner joined by " x ", then what the operation does.
inline std::string whyText( Order o, std::span<const Driver> drivers, std::string_view what )
{
    std::string w( orderToken( o ) );
    w.append( ": " );
    for( std::size_t i = 0; i < drivers.size(); ++i )
    {
        w.append( i == 0 ? "" : " x " ).append( drivers[i].label );
        if( drivers[i].cls == DriverClass::Grows )
        {
            w.append( " (grows in the loop)" );
        }
    }
    w.append( "; " ).append( what );
    return w;
}

}   // namespace rw::order
