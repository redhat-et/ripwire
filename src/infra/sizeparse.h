#pragma once

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>

namespace rw
{
// The leading-digit parse every "...=<n>" reader below shares: the first char must be a digit (strtoull would accept
// "-1" by wrapping, and " 5" by skipping the space), and an overflow is a reject. `end` is where the digits stopped,
// so each caller states its own rule for what may follow (nothing, or a K/M/G suffix) and its own range.
struct LeadingDigits
{
    unsigned long long value = 0;
    const char*        end   = nullptr;
    bool               ok    = false;
};

inline LeadingDigits parseLeadingDigits( const char* s ) noexcept
{
    if( s[0] < '0' || s[0] > '9' )
    {
        return {};
    }
    char* end = nullptr;
    errno     = 0;
    const unsigned long long v = std::strtoull( s, &end, 10 );
    if( end == s || errno == ERANGE )
    {
        return {};
    }
    return { v, end, true };
}

// A whole value (digits to the NUL, nothing after) inside [lo, hi], or nullopt: the one rule parsePosU64 and parseNonNegInt state.
inline std::optional<unsigned long long> parseWholeInRange( const char* s, unsigned long long lo, unsigned long long hi ) noexcept
{
    const auto [v, end, ok] = parseLeadingDigits( s );
    if( !ok || *end != '\0' || v < lo || v > hi )
    {
        return std::nullopt;
    }
    return v;
}

// parse a NUL-terminated "...=<u64>" value tail with the same reject rules as parsePosInt: empty /
// non-numeric / signed / zero / overflow (so `--pack-budget-bytes=-1` no longer wraps to 2^64-1 and
// `=abc` no longer silently becomes 0).
inline bool parsePosU64( const char* s, std::size_t& out ) noexcept
{
    const auto v = parseWholeInRange( s, 1, SIZE_MAX );
    if( v )
    {
        out = std::size_t( *v );
    }
    return v.has_value();
}

// like parsePosInt (cli.h) but 0 is VALID (for --offset=0 = "from the start"). Rejects empty / non-numeric /
// negative / overflow. Kept separate so --limit / --top-k stay strictly positive (0 = "emit all" trap).
inline bool parseNonNegInt( const char* s, int& out ) noexcept
{
    const auto v = parseWholeInRange( s, 0, 1000000000 );
    if( v )
    {
        out = int( *v );
    }
    return v.has_value();
}

// parse a "...=<u64>[K|M|G]" BYTE-SIZE value: an optional single-char suffix (case-insensitive, powers of
// 1024, a trailing "B" tolerated so "10MB" works) scales the number; a bare number is bytes. Same reject
// rules as parsePosU64 (empty / signed / zero / bad-suffix / overflow). Used by --max-file-size.
inline bool parseByteSize( const char* s, std::size_t& out ) noexcept
{
    const auto [v, digitsEnd, ok] = parseLeadingDigits( s );
    if( !ok || v < 1 )
    {
        return false;
    }
    const char* end = digitsEnd;

    std::size_t mult = 1;
    if( *end != '\0' )                                        // an optional K/M/G scale suffix
    {
        switch( *end )
        {
            case 'k': case 'K': mult = 1024ull;                    break;
            case 'm': case 'M': mult = 1024ull * 1024;             break;
            case 'g': case 'G': mult = 1024ull * 1024 * 1024;      break;
            default:            return false;
        }
        ++end;
        if( *end == 'b' || *end == 'B' )
        {
            ++end; // tolerate the "B" of KB/MB/GB
        }
        if( *end != '\0' )
        {
            return false;
        }
    }
    if( v > static_cast<unsigned long long>( SIZE_MAX / mult ) )
    {
        return false; // overflow guard
    }
    out = std::size_t( v ) * mult;
    return true;
}
}   // namespace rw
