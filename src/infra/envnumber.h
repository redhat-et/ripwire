#pragma once

// envnumber.h — one environment variable read as a whole decimal number. Every knob reader in the host tree shares it,
// so this file decides nothing about any one knob: the range a value must fall in, and the reply to a bad one — refuse
// the run, or fall back to the default — belong to the caller. That is why the result carries `set` and `parsed` as
// separate bits rather than one bool: "absent" and "present but malformed" are different answers, and only the caller
// knows which of them is an error.

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>   // std::getenv
#include <optional>
#include <string_view>

namespace rw
{
struct EnvNumber
{
    bool             set    = false;   // the variable exists (it may be empty)
    bool             parsed = false;   // non-empty, and every character a digit of one in-range number
    std::uint64_t    value  = 0;       // valid only when parsed
    std::string_view text;             // the raw value ("" when unset)
    // The number 0, exactly: how every on-by-default switch spells "off" (a variable set to 0).
    [[nodiscard]] bool isZero() const noexcept { return parsed && value == 0; }
};
inline EnvNumber readEnvNumber( const char* name ) noexcept
{
    EnvNumber   n;
    const char* v = std::getenv( name );
    if( v == nullptr )
    {
        return n;
    }
    n.set  = true;
    n.text = std::string_view( v );
    const auto [ end, ec ] = std::from_chars( n.text.data(), n.text.data() + n.text.size(), n.value );
    n.parsed = !n.text.empty() && ec == std::errc() && end == n.text.data() + n.text.size();
    return n;
}

// A knob value of exactly N comma-separated whole decimal numbers, each at most `maxEach`; nullopt for anything else (an empty
// field, a sign, a field past maxEach, fewer or more than N fields). Every other bound on a field is the caller's.
template<std::size_t N>
inline std::optional<std::array<std::uint32_t, N>> parseDecimalFields( std::string_view s, std::uint32_t maxEach ) noexcept
{
    std::array<std::uint32_t, N> v {};
    std::size_t                  got   = 0;
    bool                         atEnd = false;
    while( got < N && !atEnd )
    {
        const std::size_t      comma = s.find( ',' );
        const std::string_view piece = s.substr( 0, comma );
        const auto [ end, ec ]       = std::from_chars( piece.data(), piece.data() + piece.size(), v[got] );
        if( piece.empty() || ec != std::errc {} || end != piece.data() + piece.size() || v[got] > maxEach )
        {
            return std::nullopt;
        }
        ++got;
        atEnd = comma == std::string_view::npos;
        s.remove_prefix( atEnd ? s.size() : comma + 1 );
    }
    if( got != N || !atEnd )
    {
        return std::nullopt;
    }
    return v;
}
} // namespace rw
