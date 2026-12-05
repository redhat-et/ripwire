#pragma once

// fixlang.h — enums in a DIFFERENT file from the structs that hold them (lang.h's `enum class Lang : std::uint8_t`, a field
// of Reference in model.h, #892): the struct's own file has no definition of the name.

#include <cstdint>

namespace layoutfix
{
enum class FixLang : std::uint8_t { A, B, C };   // a fixed underlying type: 1 B
enum class FixScoped { X, Y };                    // scoped, no fixed type: int by the standard
enum PlainColor { Red, Green };                   // unscoped, no fixed type: implementation-defined, never guessed
}   // namespace layoutfix
