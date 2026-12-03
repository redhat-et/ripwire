#pragma once

// qsnapio.h — the qsnap blob's three primitives (moved verbatim from quality.h, 2026-12-02, lane qd-coupling): append one
// POD, read one POD back, and bound a record count by the bytes left. quality.h's serializeSnapshot/deserializeSnapshot and
// qcoupling.h's coupling record are the two writers of one blob, so they share one set (#845: the coupling record had grown
// its own copies).

#include "infra/Diagnostics.h"   // DISCLOSE — a rejected count
#include "infra/internedtext.h"  // rw::isPoolId — a pool id is never written

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>

namespace rw
{
namespace quality
{

// append one POD to the blob buffer (native layout; see the DETERMINISM note in quality.h above kQSnapCacheScheme). CONSTRAINED, not merely asserted
// trivially copyable: a trivially copyable struct can still carry padding bytes, whose values are indeterminate, and a
// float has more than one byte spelling of one value (-0.0 beside 0.0, many NaNs). Either would write a blob whose
// bytes differ between two runs over the same facts. Every call site passes a fixed-width integer, and the constraint
// keeps it that way: has_unique_object_representations is false for any type with padding or a floating-point member.
template<class T>
    requires( std::has_unique_object_representations_v<T> && !rw::isPoolId<T> )   // a pool id is 4 unique bytes whose value is thread timing
inline void qsnapPut( std::string& buf, const T& v )
{
    buf.append( reinterpret_cast<const char*>( &v ), sizeof( T ) );
}

// read one POD, advancing `p`; false (no advance) if fewer than sizeof(T) bytes remain before `end`.
template<class T>
inline bool qsnapGet( const char*& p, const char* end, T& out )
{
    if( end - p < static_cast<std::ptrdiff_t>( sizeof( T ) ) )
    {
        return false;
    }
    std::memcpy( &out, p, sizeof( T ) );
    p += sizeof( T );
    return true;
}

// A record COUNT read out of a blob is the blob's claim, not a fact: bound it by the bytes that remain BEFORE
// anything is sized from it. `minRecordBytes` is the smallest encoding one record can have, so a count that
// passes cannot reserve more records than the blob could possibly hold. Without it a checksum-valid blob
// whose count reads 0xFFFFFFFF reached `reserve` — 32 GiB for a u64 vector — and on a host that will not
// overcommit that is std::bad_alloc, which nothing on the CLI path catches: SIGABRT on every run until the
// blob was evicted. The twin of loadCache's countFits (ingest_cache.h), for the qsnap-format readers.
inline bool qsnapCountFits( const char* p, const char* end, std::uint32_t count, std::size_t minRecordBytes ) noexcept
{
    if( count <= static_cast<std::size_t>( end - p ) / minRecordBytes )
    {
        return true;
    }
    DISCLOSE( Diagnostics::answerUnchanged, "the rejected blob is recomputed from the tree: same answer, slower",
              "quality: a cache blob's record count exceeds its remaining bytes — blob rejected" );
    return false;
}

}   // namespace quality
}   // namespace rw
