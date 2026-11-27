#pragma once
// positions.h — small named types for the two roles that most often travel as a pair of plain integers: a
// half-open range of indices, and a position inside one indexed file.
//
// WHY. `f( std::size_t from, std::size_t to )` and `g( std::uint32_t fileId, std::uint32_t at )` compile with
// their arguments swapped and answer wrong without a sound (clang-tidy's bugprone-easily-swappable-parameters,
// --quality-delta's similar= facet). One parameter of a named type cannot be swapped with itself, and a call that
// builds one names each field: `scan( IndexRange{ .begin = k, .end = close } )`,
// `chainAt( FileByte{ .fileId = r.fileId, .byte = r.startByte } )`. CONTRIBUTING §3 "Small named types for
// swappable roles" says when to reach for them.
//
// THIN BY DESIGN. Each is an aggregate of the two fields and nothing else: no constructor (so a call site must
// spell the fields, or pass a value it already holds), no implicit conversion from or to an integer, no check.
// Passed by value: 8 or 16 bytes travel in registers, the same as the two scalars they replace.

#include <cstddef>
#include <cstdint>

namespace rw
{

// [begin, end) over one sequence (tokens, bytes, lines). A range whose end is INCLUSIVE is not this type:
// defectshape's ArgRange { first, last } is the inclusive one.
template<class Index>
struct HalfOpen
{
    Index begin = 0;
    Index end = 0;
};
using IndexRange = HalfOpen<std::size_t>;
using IndexRange32 = HalfOpen<std::uint32_t>;
static_assert( sizeof( IndexRange ) == 2 * sizeof( std::size_t ) );
static_assert( sizeof( IndexRange32 ) == 8 );

// A byte offset inside file `fileId` (an index into IngestResult::files).
struct FileByte
{
    std::uint32_t fileId = 0;
    std::uint32_t byte = 0;
};
static_assert( sizeof( FileByte ) == 8 );

// A line number of file `fileId`, numbered as the Symbol / Reference line fields it is read from.
struct FileLine
{
    std::uint32_t fileId = 0;
    std::uint32_t line = 0;
};
static_assert( sizeof( FileLine ) == 8 );

} // namespace rw
