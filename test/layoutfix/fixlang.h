#pragma once

// fixlang.h — enums in a DIFFERENT file from the structs that hold them (lang.h's `enum class Lang : std::uint8_t`, a field
// of Reference in model.h, #892): the struct's own file has no definition of the name.

#include <cstdint>

namespace layoutfix
{
enum class FixLang : std::uint8_t { A, B, C };   // a fixed underlying type: 1 B
enum class FixScoped { X, Y };                    // scoped, no fixed type: int by the standard
enum PlainColor { Red, Green };                   // unscoped, no fixed type: implementation-defined, never guessed
enum class FixSplit                               // a head on two lines: the fixed type is on the second, 1 B (never the scoped 4)
    : std::uint8_t { P, Q };
enum class FixAllman                              // Allman: the scoped default `int` read through the `{` on the next line
{
    M,
};
#define FIX_NOTE( x )                              // expands to nothing: the head's `;` is inside a string literal
enum class FixNoted FIX_NOTE( ";" ) : unsigned char { N1 };   // 1 B: the quoted `;` does not end the head (CR #1030)
namespace other
{
enum class Shade : unsigned char { Blue };        // 1 B here, but stdmembers.h's own unscoped Shade must not borrow it
}   // namespace other
}   // namespace layoutfix
