#pragma once

// strkern.h — THE byte-parallel string kernels. One header, three mirrored paths, no other home.
//
// House rule (owner, 2026-09-10): every SIMD string kernel the host project owns lives HERE, as inline functions
// with the NEON, the AVX2 and the scalar/SWAR reference written side by side in one place, so a reader
// can diff the three by eye and a reviewer can see immediately when one path drifted. No SIMD intrinsic
// for string work exists outside this header. (The pre-existing vector code in fixedStr.h, radixSort.h,
// sparseCsr.h and dynamic_map.hpp is NOT string work and stays where it is.)
//
// Every kernel takes ( const char*, std::size_t ) — never a NUL terminator, never a std::string — so a
// future SIMD-backed string type can adopt them unchanged, and so a kernel can run over the interior of a
// mapped file. Every kernel has a `_scalar` twin that is ALWAYS compiled and always callable (find3 and findNeedle reach theirs,
// findByEndBytes_scalar, through a KernelPath::Scalar argument rather than a second spelling): it is the
// oracle test/strkerncheck.sh compares the vector path against, and it is the code that actually runs on
// a target with neither NEON nor AVX2. The scalar twins are portable C++ — no intrinsic, no UB, no
// unaligned type-punned load (every wide read goes through std::memcpy).
//
// ── ATTRIBUTION ──────────────────────────────────────────────────────────────────────────────────────
//   * Daniel Lemire, 2023-07-13 ("Fast Unicode/ASCII character classification", sse_type.c / upper_type.c):
//     the two-stage nibble-table classification this file's classMasks is built on — the low nibble indexes
//     a 16-byte column bitmap, the high nibble selects a row bit, AND them, a nonzero result is a member
//     and its bit says WHICH class. Also the SWAR case-fold identity used by the fused subtoken hash.
//   * Tempesta Technologies (`match_symbols_mask32_c`, and the strcasecmp kernel): the branchless A-Z fold
//     as `(unsigned)( c - 'A' ) < 26` — one wrapping subtract and one unsigned compare — and its SSE
//     0x80-bias spelling for a signed-only compare instruction.
//   * StringZilla (`find/neon.h`, `find/serial.h`, Ash Vardanian): the NEON movemask via
//     `vshrn_n_u16( ..., 4 )` + `vget_lane_u64` (four bits per byte, one shift-and-narrow instead of the
//     bitmask-and-horizontal-add x86 gets for free from `pmovmskb`); `sz_find_byteset`'s 256-bit set test
//     as two table lookups over the (byte>>3, byte&7) decomposition; the SWAR has-zero-byte probe.
//   * Wojciech Muła: the `pshufb` byte-classification family these two-stage lookups descend from, and
//     the "check an anomalous first and last byte, then verify" shape find3 uses.
//
// ── THE F3 LESSON (memory `optremarks-f3-strcmp`, PR #107) ───────────────────────────────────────────
// A compare that DECIDES at byte 0 or 1 is call overhead, not string work: vectorizing it loses, and F3's
// measured win came from deleting the call, not from widening it. SIMD pays only where a loop must touch
// EVERY byte of a text. That is why classMasks (which reads every byte of every doc/body field) is wired
// into the tokenizer, while lowerFoldedEquals below — the acronym-seam fallback, reached only after a
// length-and-head filter has already rejected almost everything, on tokens averaging ~7 bytes — ships as
// a kernel with a parity arm but is deliberately NOT wired into lexical.h's scan loop. Measure before
// widening a short compare.
//
// ── PORTABILITY ──────────────────────────────────────────────────────────────────────────────────────
// arm64 has NEON in the baseline (`__ARM_NEON` is defined by every arm64 toolchain). x86-64 builds carry
// `-march=x86-64-v3` unconditionally (CMakeLists.txt; owner decision 2026-09-10 — AVX2 + BMI1/2 + FMA +
// LZCNT + MOVBE, the RHEL 10 floor), so `__AVX2__` is defined on every shipped x86-64 binary, the macOS one
// cross-built on arm64 included (the floor keys on the TARGET arch). Anything else — a target that is neither,
// a hand-configured toolchain that overrides the arch flags — compiles the scalar twins: same contracts, no ISA.
//
// The scalar twins are ALWAYS compiled, so nothing in them may be a GCC/Clang extension: the trailing-zero
// count is `std::countr_zero` (<bit>, C++20) and not `__builtin_ctzll`, which MSVC — a supported compiler,
// and the one the pending Windows port builds with — does not provide. It is the same instruction on every
// toolchain that has one, and it is DEFINED at zero (width) where the builtin is undefined, so the change
// can only remove a footgun. The vector paths use the same spelling for the same reason: MSVC compiles them
// too under /arch:AVX2.
//
// Determinism (docs/ARCHITECTURE.md §3): every kernel here is INTEGER and EXACT. Its result is a bit
// pattern, not a rounded sum, so no path can reassociate its way to a different answer; the NEON, AVX2
// and scalar paths return identical values for identical input, which is precisely what
// test/strkerncheck.sh asserts on 100k random buffers and on every byte of src/ and docs/.

#include <algorithm>      // std::equal / std::ranges::transform — equalsIgnoreAsciiCase, upperAsciiCopy
#include <bit>            // std::countr_zero — the portable spelling of ctz; the scalar twins must compile on MSVC too
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>       // std::numeric_limits — the mask-width static_assert: an index shifted into a mask must fit it
#include <string>       // lowerAsciiCopy / lowerAsciiInPlace — the std::string adapters of section 2, not the kernels
#include <string_view>

#if defined( __ARM_NEON )
    #include <arm_neon.h>
#elif defined( __AVX2__ )
    #include <immintrin.h>
#endif

namespace rw::strkern
{

// ── the compiled path, named so a harness banner can prove it is not vacuously testing scalar-vs-scalar ──
#if defined( __ARM_NEON )
inline constexpr const char* kPathName   = "NEON";
inline constexpr std::size_t kBlockBytes = 16;      // one uint8x16_t
#elif defined( __AVX2__ )
inline constexpr const char* kPathName   = "AVX2";
inline constexpr std::size_t kBlockBytes = 32;      // one __m256i
#else
inline constexpr const char* kPathName   = "scalar";
inline constexpr std::size_t kBlockBytes = 16;      // the scalar twins accept any n <= 32; 16 keeps the
                                                    // block loop's shape identical on every path
#endif

// The largest block any path uses. A caller that wants ONE stack buffer big enough for every path
// (the harness does) sizes it by this, not by kBlockBytes.
inline constexpr std::size_t kMaxBlockBytes = 32;

// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//  1. classMasks — per-byte character-class bitmasks over one block
// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//
// One BIT per byte, bit k = byte k of the block (LSB first). Bits at or above `n` are always 0, so a
// short tail needs no separate mask from the caller. `alnum` is exactly `upper | lower | digit`; a
// SEPARATOR is a byte with no class, i.e. a clear bit in `alnum` below n — the tokenizer never needs a
// separate separator mask, it needs `~alnum & validBits`, which only the caller knows the width of.
struct Masks
{
    std::uint32_t alnum = 0;      // [A-Za-z0-9]
    std::uint32_t upper = 0;      // [A-Z]
    std::uint32_t lower = 0;      // [a-z]
    std::uint32_t digit = 0;      // [0-9]
};
// bit k is byte k of a block of at most kMaxBlockBytes, set by `1 << k`: the block must not outgrow the mask
static_assert( kMaxBlockBytes <= std::numeric_limits<decltype( Masks::alnum )>::digits,
               "strkern: a block longer than the class masks are wide would shift past them — widen Masks first" );

// ── the two-stage nibble table (Lemire 2023/07/13) ──────────────────────────────────────────────────
// A class is a set of bytes, and pshufb/vqtbl1q can only look up 16 entries — so a byte's membership is
// decomposed into "what its LOW nibble allows" AND "what its HIGH nibble allows", one bit per (class,
// high-nibble) pair. Five bits are enough because the three classes span five (high-nibble, low-range)
// rectangles:
//
//     bit 0  0x01   upper-A   high nibble 4, low nibble 1..F      'A'(0x41) .. 'O'(0x4F)
//     bit 1  0x02   upper-B   high nibble 5, low nibble 0..A      'P'(0x50) .. 'Z'(0x5A)
//     bit 2  0x04   lower-A   high nibble 6, low nibble 1..F      'a'(0x61) .. 'o'(0x6F)
//     bit 3  0x08   lower-B   high nibble 7, low nibble 0..A      'p'(0x70) .. 'z'(0x7A)
//     bit 4  0x10   digit     high nibble 3, low nibble 0..9      '0'(0x30) .. '9'(0x39)
//
// The high-nibble table has AT MOST ONE bit per entry, so `lowTable[lo] & highTable[hi]` has at most one
// bit set and never confuses two classes. A byte >= 0x80 has a high nibble of 8..F, every one of which
// maps to 0 — so the whole non-ASCII half is a separator by construction, with no extra compare. A zero
// byte maps to 0 as well, which is what makes zero-padding a short tail safe.
inline constexpr std::uint8_t kClsUpper = 0x03;   // upper-A | upper-B
inline constexpr std::uint8_t kClsLower = 0x0C;   // lower-A | lower-B
inline constexpr std::uint8_t kClsDigit = 0x10;

// STRKERN_MUTATE is the gate's can-go-red arm: it flips ONE bit of the SIMD-only nibble table, which the
// scalar oracle does not consult. A build with it defined must make test/strkerncheck.sh fail; if it does
// not, the parity assertion is vacuous and the gate is worthless. Never define it in a real build.
inline constexpr std::uint8_t kLowNibbleTable[ 16 ] = {
    /* 0 */ 0x1A,   // lo 0: upper-B | lower-B | digit
    /* 1 */ 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F,   // lo 1..9: every rectangle
    /* A */ 0x0F,   // lo A: upper-A | upper-B | lower-A | lower-B (no digit — ':' is not one)
    /* B */ 0x05, 0x05, 0x05, 0x05, 0x05                            // lo B..F: only the ..A rectangles
};
inline constexpr std::uint8_t kHighNibbleTable[ 16 ] = {
    0x00, 0x00, 0x00,
    /* 3 */ 0x10,                       // '0'..'?'
#if defined( STRKERN_MUTATE )
    /* 4 */ 0x03,                       // MUTATION: upper-A's row bit widened — 'P'..'Z' now also
                                        // report upper-A, so '@'(0x40) misclassifies. SIMD only.
#else
    /* 4 */ 0x01,                       // '@'..'O'
#endif
    /* 5 */ 0x02,                       // 'P'..'_'
    /* 6 */ 0x04,                       // '`'..'o'
    /* 7 */ 0x08,                       // 'p'..DEL
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

// ── the scalar oracle: the class definitions, restated with no table and no intrinsic ────────────────
// Deliberately written as the three range tests a reader would write by hand, NOT as a lookup — an oracle
// that shared the tables would move with them and prove nothing. Accepts any n <= kMaxBlockBytes, so it
// can validate a 32-byte AVX2 block and a 16-byte NEON block from the same harness arm.
inline void classMasks_scalar( const char* p, std::size_t n, Masks& out ) noexcept
{
    out = Masks{};
    if( n > kMaxBlockBytes )
    {
        n = kMaxBlockBytes;
    }
    for( std::size_t k = 0; k < n; ++k )
    {
        const unsigned char  c   = static_cast<unsigned char>( p[ k ] );
        const std::uint32_t  bit = std::uint32_t( 1 ) << k;
        if( c >= 'A' && c <= 'Z' )
        {
            out.upper |= bit;
        }
        else if( c >= 'a' && c <= 'z' )
        {
            out.lower |= bit;
        }
        else if( c >= '0' && c <= '9' )
        {
            out.digit |= bit;
        }
    }
    out.alnum = out.upper | out.lower | out.digit;
}

#if defined( __ARM_NEON )
// StringZilla's NEON movemask: `vshrn_n_u16( x, 4 )` narrows sixteen u16 lanes to eight u8 lanes taking
// four bits from each, so a byte-wide all-ones/all-zeros compare result becomes a u64 with a NIBBLE per
// input byte. One shift-and-narrow plus one lane read; `countr_zero( m ) >> 2` is the first match's byte
// index. Used by the find kernels, which only ever want that index.
inline std::uint64_t neonNibbleMask( uint8x16_t cmp ) noexcept
{
    return vget_lane_u64( vreinterpret_u64_u8( vshrn_n_u16( vreinterpretq_u16_u8( cmp ), 4 ) ), 0 );
}

// One BIT per byte (16 bits), which is what the tokenizer's mask ALGEBRA needs — there a shift by one
// must mean "one byte over", and the nibble form's shift by four would work but would make every mask
// expression carry a scale factor that differs between NEON and AVX2. Four instructions: AND with the
// per-lane bit weights, then two horizontal byte sums.
inline std::uint32_t neonByteMask( uint8x16_t cmp ) noexcept
{
    static constexpr std::uint8_t kBitWeights[ 16 ] = { 1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128 };
    const uint8x16_t m = vandq_u8( cmp, vld1q_u8( kBitWeights ) );
    return std::uint32_t( vaddv_u8( vget_low_u8( m ) ) ) | ( std::uint32_t( vaddv_u8( vget_high_u8( m ) ) ) << 8 );
}
#endif

// Per-byte class masks for ONE block. `n` must be <= kBlockBytes; bits at or above n are 0. Never reads
// past p + n: a short block is copied into a zero-filled stack buffer first (a zero byte classifies as a
// separator, so the padding cannot invent a class bit).
inline void classMasks( const char* p, std::size_t n, Masks& out ) noexcept
{
#if defined( __ARM_NEON ) || defined( __AVX2__ )
    alignas( 32 ) std::uint8_t padded[ kBlockBytes ] = {};
    if( n < kBlockBytes )
    {
        std::memcpy( padded, p, n );
        p = reinterpret_cast<const char*>( padded );
    }
#endif

#if defined( __ARM_NEON )
    const uint8x16_t v     = vld1q_u8( reinterpret_cast<const std::uint8_t*>( p ) );
    const uint8x16_t lo    = vandq_u8( v, vdupq_n_u8( 0x0F ) );
    const uint8x16_t hi    = vshrq_n_u8( v, 4 );                       // u8 shift is logical: 0..15 always
    const uint8x16_t rowLo = vqtbl1q_u8( vld1q_u8( kLowNibbleTable ), lo );
    const uint8x16_t rowHi = vqtbl1q_u8( vld1q_u8( kHighNibbleTable ), hi );
    const uint8x16_t cls   = vandq_u8( rowLo, rowHi );
    out.upper = neonByteMask( vtstq_u8( cls, vdupq_n_u8( kClsUpper ) ) );
    out.lower = neonByteMask( vtstq_u8( cls, vdupq_n_u8( kClsLower ) ) );
    out.digit = neonByteMask( vtstq_u8( cls, vdupq_n_u8( kClsDigit ) ) );
    out.alnum = out.upper | out.lower | out.digit;
#elif defined( __AVX2__ )
    // `_mm256_shuffle_epi8` shuffles WITHIN each 128-bit lane, so both nibble tables are broadcast to
    // both lanes — that is the whole difference from the NEON spelling. It also differs from vqtbl1q in
    // out-of-range behaviour: vqtbl1q returns 0 for an index >= 16 while pshufb takes index & 15 unless
    // bit 7 is set, so both indices are masked to 0..15 BEFORE the lookup rather than relying on either.
    const __m256i v     = _mm256_loadu_si256( reinterpret_cast<const __m256i*>( p ) );
    const __m256i loTab = _mm256_broadcastsi128_si256( _mm_loadu_si128( reinterpret_cast<const __m128i*>( kLowNibbleTable ) ) );
    const __m256i hiTab = _mm256_broadcastsi128_si256( _mm_loadu_si128( reinterpret_cast<const __m128i*>( kHighNibbleTable ) ) );
    const __m256i nibbleMask = _mm256_set1_epi8( 0x0F );
    const __m256i lo    = _mm256_and_si256( v, nibbleMask );
    const __m256i hi    = _mm256_and_si256( _mm256_srli_epi16( v, 4 ), nibbleMask );   // no epi8 shift exists
    const __m256i cls   = _mm256_and_si256( _mm256_shuffle_epi8( loTab, lo ), _mm256_shuffle_epi8( hiTab, hi ) );
    const __m256i zero  = _mm256_setzero_si256();
    const auto    nonzeroMask = [ & ]( std::uint8_t bits ) noexcept
    {
        // cmpeq-with-zero marks the bytes that are NOT members; invert to get the membership mask. Every
        // one of the 32 bits is meaningful (padding bytes are zero, hence non-members), so a plain
        // bitwise NOT is correct with no width bookkeeping.
        const __m256i isZero = _mm256_cmpeq_epi8( _mm256_and_si256( cls, _mm256_set1_epi8( char( bits ) ) ), zero );
        return ~std::uint32_t( _mm256_movemask_epi8( isZero ) );
    };
    out.upper = nonzeroMask( kClsUpper );
    out.lower = nonzeroMask( kClsLower );
    out.digit = nonzeroMask( kClsDigit );
    out.alnum = out.upper | out.lower | out.digit;
#else
    classMasks_scalar( p, n, out );
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//  2. lowerFoldAscii / lowerFoldedEquals — the A-Z-only fold
// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//
// A-Z ONLY, on purpose: this is the fold the host's lexical layer means by "lowercase" (lexindex.h
// lexLowerByte), and it is the only one that is locale-free, byte-exact and reversible enough to hash
// with. Bytes >= 0x80 are left alone — a UTF-8 continuation byte is not a letter to fold.
//
// The identity (Tempesta): `(unsigned char)( c - 'A' ) < 26` is true exactly for 'A'..'Z', because the
// subtraction wraps, so every byte below 'A' lands at 230..255 and every byte above 'Z' at 26..229. NEON
// has an unsigned compare (`vcltq_u8`) and spells it directly. AVX2's byte compare is SIGNED only, so the
// same test is biased by 0x80: subtracting `'A' + 0x80` produces `( c - 'A' ) ^ 0x80`, and the unsigned
// `< 26` becomes the signed `> -103` with the constant on the left. Same predicate, one instruction each.

// ── the per-byte form: THE scalar spelling of the fold, for every caller in the tree ────────────────────
// asciiLower / asciiUpper are what the host means by "lowercase/uppercase a byte". They replace std::tolower /
// std::toupper and every hand-spelled `c - 'A' + 'a'`, `c + 32` or `c | 0x20` (one place per feature family). The
// result is byte-identical to std::tolower / std::toupper in the C locale for all 256 byte values — the only locale
// this program runs in, since nothing in it calls setlocale — and test/verify_strkern.cpp I1 asserts exactly that.
// Unlike std::tolower they take a byte, never an int that must first be cast to unsigned char (std::tolower of a
// negative char is undefined behaviour), they are constexpr, and they are not an opaque libc call: a plain loop
// over asciiLower is auto-vectorized (measured 54 GB/s on M2, std::tolower's loop 0.66 GB/s).
// Two overloads on purpose: a `char` argument returns a `char` and an `unsigned char` one returns an `unsigned
// char`, so no call site needs an implicit sign change (G1's -fsanitize=integer aborts on one at a byte >= 0x80).
// An int argument is ambiguous and does not compile — cast it to the byte type it really is.
[[nodiscard]] inline constexpr unsigned char asciiLower( unsigned char c ) noexcept
{
    return static_cast<unsigned char>( c | ( unsigned( static_cast<unsigned char>( c - 'A' ) < 26u ) << 5 ) );
}
[[nodiscard]] inline constexpr char asciiLower( char c ) noexcept
{
    return static_cast<char>( asciiLower( static_cast<unsigned char>( c ) ) );
}
// The mirror identity: `(unsigned char)( c - 'a' ) < 26` is true exactly for 'a'..'z', whose bit 5 is set, so XOR clears it.
[[nodiscard]] inline constexpr unsigned char asciiUpper( unsigned char c ) noexcept
{
    return static_cast<unsigned char>( c ^ ( unsigned( static_cast<unsigned char>( c - 'a' ) < 26u ) << 5 ) );
}
[[nodiscard]] inline constexpr char asciiUpper( char c ) noexcept
{
    return static_cast<char>( asciiUpper( static_cast<unsigned char>( c ) ) );
}

// SWAR fold of eight bytes at once (Lemire's formulation, high-bit arithmetic only, no per-byte branch).
// `heptets` clears bit 7 so a byte >= 0x80 cannot borrow into its neighbour's compare; the final `& ~x`
// then excludes those bytes from the fold, since their true value was never in 'A'..'Z'.
inline std::uint64_t swarLowerFold8( std::uint64_t x ) noexcept
{
    constexpr std::uint64_t kOnes  = 0x0101010101010101ull;
    constexpr std::uint64_t kHighs = 0x8080808080808080ull;
    const std::uint64_t heptets  = x & ( 0x7Full * kOnes );
    const std::uint64_t geA      = ( heptets + ( 0x80ull - 'A' ) * kOnes ) & kHighs;   // byte >= 'A'
    const std::uint64_t gtZ      = ( heptets + ( 0x7Full - 'Z' ) * kOnes ) & kHighs;   // byte >  'Z'
    const std::uint64_t isUpper  = geA & ~gtZ & ~x;                                    // and ASCII
    return x | ( isUpper >> 2 );                                                       // 0x80 >> 2 == 0x20
}

inline void lowerFoldAscii_scalar( char* p, std::size_t n ) noexcept
{
    std::size_t k = 0;
    for( ; k + 8 <= n; k += 8 )
    {
        std::uint64_t x = 0;
        std::memcpy( &x, p + k, 8 );
        x = swarLowerFold8( x );
        std::memcpy( p + k, &x, 8 );
    }
    for( ; k < n; ++k )
    {
        const unsigned char c = static_cast<unsigned char>( p[ k ] );
        if( c >= 'A' && c <= 'Z' )
        {
            p[ k ] = char( c + 0x20 );
        }
    }
}

// A span shorter than one NEON block (most identifiers: 63,515 names from src/ average 11 B). Two OVERLAPPING SWAR words
// cover 4..16 bytes with no per-byte loop — the fold is idempotent, so a byte folded twice is still right — and the last
// 1..3 bytes take the per-byte identity. Measured on M2 over those 63k names: 3.9 ns/name, against 8.8 ns for the SWAR
// loop plus byte tail that lowerFoldAscii_scalar runs (the oracle keeps that plainer shape on purpose).
inline void lowerFoldAsciiShort( char* p, std::size_t n ) noexcept
{
    if( n >= 8 )
    {
        std::uint64_t head = 0, tail = 0;
        std::memcpy( &head, p, 8 );
        std::memcpy( &tail, p + n - 8, 8 );
        tail = swarLowerFold8( tail );
        head = swarLowerFold8( head );
        std::memcpy( p + n - 8, &tail, 8 );
        std::memcpy( p, &head, 8 );
        return;
    }
    if( n >= 4 )
    {
        std::uint32_t head = 0, tail = 0;   // zero-extended to 64 bits, the four high bytes are 0x00 and never fold
        std::memcpy( &head, p, 4 );
        std::memcpy( &tail, p + n - 4, 4 );
        tail = static_cast<std::uint32_t>( swarLowerFold8( tail ) );
        head = static_cast<std::uint32_t>( swarLowerFold8( head ) );
        std::memcpy( p + n - 4, &tail, 4 );
        std::memcpy( p, &head, 4 );
        return;
    }
    for( std::size_t k = 0; k < n; ++k )
    {
        p[ k ] = asciiLower( p[ k ] );
    }
}

// The vector paths share one shape, and the fold's idempotence is what makes it legal: chunks may OVERLAP, because a byte
// folded twice is still right. So no path has a scalar tail: n < 16 goes to lowerFoldAsciiShort, and the last partial block
// is one more full block loaded at p + n - block. NEON runs four independent 16-byte blocks per iteration (64 B), then
// single blocks, then the overlapping one. Measured on M2 (clang -O2 -mcpu=apple-m1, tmp harness of the ASCIIFOLD-A lane):
// 52-53 GB/s on 16 KB and 1 MB buffers against 40 for the one-block loop this replaced; clang's auto-vectorization of a
// plain asciiLower loop measured 53-54 in the same runs (within 2 %; a plain-loop body was also tried and is not used —
// the NEON path must not depend on a vectorizer GCC's -O2 cost model may decline). Short spans: 3.5-3.9 ns per identifier
// against 9.2 before. AVX2 has the same shape — 32-byte blocks, two overlapping 16-byte SSE blocks for 16 <= n < 32, one
// overlapping 32-byte block at the end — and is UNMEASURED (no x86 host in the lane); its parity is strkerncheck.sh's.
#if defined( __ARM_NEON )
inline void lowerFoldAscii_neon( char* p, std::size_t n ) noexcept   // n >= 16
{
  #if defined( STRKERN_MUTATE )
    const uint8x16_t kSpan = vdupq_n_u8( 25 );   // MUTATION: 'Z' stops folding. SIMD only.
  #else
    const uint8x16_t kSpan = vdupq_n_u8( 26 );
  #endif
    const uint8x16_t kA    = vdupq_n_u8( 'A' );
    const uint8x16_t kCase = vdupq_n_u8( 0x20 );
    const auto       fold  = [ & ]( uint8x16_t v ) noexcept { return vorrq_u8( v, vandq_u8( vcltq_u8( vsubq_u8( v, kA ), kSpan ), kCase ) ); };
    auto*            q     = reinterpret_cast<std::uint8_t*>( p );
    std::size_t      k     = 0;
    for( ; k + 64 <= n; k += 64 )
    {
        const uint8x16_t a = vld1q_u8( q + k ), b = vld1q_u8( q + k + 16 ), c = vld1q_u8( q + k + 32 ), d = vld1q_u8( q + k + 48 );
        vst1q_u8( q + k, fold( a ) );
        vst1q_u8( q + k + 16, fold( b ) );
        vst1q_u8( q + k + 32, fold( c ) );
        vst1q_u8( q + k + 48, fold( d ) );
    }
    for( ; k + 16 <= n; k += 16 )
    {
        vst1q_u8( q + k, fold( vld1q_u8( q + k ) ) );
    }
    if( k < n )
    {
        vst1q_u8( q + n - 16, fold( vld1q_u8( q + n - 16 ) ) );   // overlaps bytes already folded; the fold is idempotent
    }
}
#elif defined( __AVX2__ )
inline void lowerFoldAscii_avx2( char* p, std::size_t n ) noexcept   // n >= 16
{
  #if defined( STRKERN_MUTATE )
    const char kBoundByte = char( 0x99 );   // MUTATION: 'Z' stops folding. SIMD only.
  #else
    const char kBoundByte = char( 0x9A );   // 26 ^ 0x80, i.e. -102 signed
  #endif
    if( n < 32 )
    {
        const __m128i kBound = _mm_set1_epi8( kBoundByte ), kBias = _mm_set1_epi8( char( 'A' + 0x80 ) ), kCase = _mm_set1_epi8( 0x20 );
        const auto    fold   = [ & ]( __m128i v ) noexcept { return _mm_or_si128( v, _mm_and_si128( _mm_cmpgt_epi8( kBound, _mm_sub_epi8( v, kBias ) ), kCase ) ); };
        auto* const   head   = reinterpret_cast<__m128i*>( p );
        auto* const   tail   = reinterpret_cast<__m128i*>( p + n - 16 );
        const __m128i h = fold( _mm_loadu_si128( head ) ), t = fold( _mm_loadu_si128( tail ) );   // both loaded before either store
        _mm_storeu_si128( tail, t );
        _mm_storeu_si128( head, h );
        return;
    }
    const __m256i kBound = _mm256_set1_epi8( kBoundByte ), kBias = _mm256_set1_epi8( char( 'A' + 0x80 ) ), kCase = _mm256_set1_epi8( 0x20 );
    const auto    fold   = [ & ]( __m256i v ) noexcept { return _mm256_or_si256( v, _mm256_and_si256( _mm256_cmpgt_epi8( kBound, _mm256_sub_epi8( v, kBias ) ), kCase ) ); };
    std::size_t   k      = 0;
    for( ; k + 32 <= n; k += 32 )
    {
        auto* const q = reinterpret_cast<__m256i*>( p + k );
        _mm256_storeu_si256( q, fold( _mm256_loadu_si256( q ) ) );
    }
    if( k < n )
    {
        auto* const q = reinterpret_cast<__m256i*>( p + n - 32 );
        _mm256_storeu_si256( q, fold( _mm256_loadu_si256( q ) ) );   // overlaps bytes already folded; the fold is idempotent
    }
}
#endif

inline void lowerFoldAscii( char* p, std::size_t n ) noexcept
{
#if defined( __ARM_NEON ) || defined( __AVX2__ )
    if( n < 16 )
    {
        lowerFoldAsciiShort( p, n );
        return;
    }
  #if defined( __ARM_NEON )
    lowerFoldAscii_neon( p, n );
  #else
    lowerFoldAscii_avx2( p, n );
  #endif
#else
    lowerFoldAscii_scalar( p, n );
#endif
}

// Does `a[0..n)` equal `bLowered[0..n)` once a is A-Z-folded? `bLowered` must ALREADY be all-lowercase —
// the caller's query token is, by construction. See the F3 note at the top of this header before wiring
// this into a hot path: it is a late-deciding compare over short spans and the scalar form usually wins.
inline bool lowerFoldedEquals_scalar( const char* a, const char* bLowered, std::size_t n ) noexcept
{
    std::size_t k = 0;
    for( ; k + 8 <= n; k += 8 )
    {
        std::uint64_t x = 0, y = 0;
        std::memcpy( &x, a + k, 8 );
        std::memcpy( &y, bLowered + k, 8 );
        if( swarLowerFold8( x ) != y )
        {
            return false;
        }
    }
    for( ; k < n; ++k )
    {
        const unsigned char c = static_cast<unsigned char>( a[ k ] );
        const unsigned char f = ( c >= 'A' && c <= 'Z' ) ? static_cast<unsigned char>( c + 0x20 ) : c;
        if( f != static_cast<unsigned char>( bLowered[ k ] ) )
        {
            return false;
        }
    }
    return true;
}

// A compare shorter than one NEON block, in the shape of lowerFoldAsciiShort: two overlapping SWAR words cover 4..16 bytes
// (comparing a byte twice cannot change the verdict), the last 1..3 bytes go one at a time.
inline bool lowerFoldedEqualsShort( const char* a, const char* bLowered, std::size_t n ) noexcept
{
    if( n >= 8 )
    {
        std::uint64_t ah = 0, at = 0, bh = 0, bt = 0;
        std::memcpy( &ah, a, 8 );
        std::memcpy( &at, a + n - 8, 8 );
        std::memcpy( &bh, bLowered, 8 );
        std::memcpy( &bt, bLowered + n - 8, 8 );
        return swarLowerFold8( ah ) == bh && swarLowerFold8( at ) == bt;
    }
    if( n >= 4 )
    {
        std::uint32_t ah = 0, at = 0, bh = 0, bt = 0;
        std::memcpy( &ah, a, 4 );
        std::memcpy( &at, a + n - 4, 4 );
        std::memcpy( &bh, bLowered, 4 );
        std::memcpy( &bt, bLowered + n - 4, 4 );
        return swarLowerFold8( ah ) == bh && swarLowerFold8( at ) == bt;
    }
    for( std::size_t k = 0; k < n; ++k )
    {
        if( asciiLower( a[ k ] ) != bLowered[ k ] )
        {
            return false;
        }
    }
    return true;
}

// The vector paths overlap their last block exactly as lowerFoldAscii does; spans under 16 bytes take the short form. One
// block-compare per ISA, then one loop over it (the AVX2 path compares 16..31 bytes as two overlapping SSE blocks).
#if defined( __ARM_NEON )
inline bool lowerFoldedBlockEquals( const char* a, const char* bLowered ) noexcept   // 16 bytes
{
    const uint8x16_t v     = vld1q_u8( reinterpret_cast<const std::uint8_t*>( a ) );
    const uint8x16_t isUp  = vcltq_u8( vsubq_u8( v, vdupq_n_u8( 'A' ) ), vdupq_n_u8( 26 ) );
    const uint8x16_t fold  = vorrq_u8( v, vandq_u8( isUp, vdupq_n_u8( 0x20 ) ) );
    const uint8x16_t other = vld1q_u8( reinterpret_cast<const std::uint8_t*>( bLowered ) );
    return vminvq_u8( vceqq_u8( fold, other ) ) == 0xFF;
}
inline constexpr std::size_t kFoldedEqualsBlock = 16;
#elif defined( __AVX2__ )
inline bool lowerFoldedBlockEquals16( const char* a, const char* bLowered ) noexcept   // 16 bytes, SSE
{
    const __m128i v      = _mm_loadu_si128( reinterpret_cast<const __m128i*>( a ) );
    const __m128i biased = _mm_sub_epi8( v, _mm_set1_epi8( char( 'A' + 0x80 ) ) );
    const __m128i isUp   = _mm_cmpgt_epi8( _mm_set1_epi8( char( 0x9A ) ), biased );
    const __m128i fold   = _mm_or_si128( v, _mm_and_si128( isUp, _mm_set1_epi8( 0x20 ) ) );
    const __m128i other  = _mm_loadu_si128( reinterpret_cast<const __m128i*>( bLowered ) );
    return _mm_movemask_epi8( _mm_cmpeq_epi8( fold, other ) ) == 0xFFFF;
}
inline bool lowerFoldedBlockEquals( const char* a, const char* bLowered ) noexcept   // 32 bytes
{
    const __m256i v      = _mm256_loadu_si256( reinterpret_cast<const __m256i*>( a ) );
    const __m256i biased = _mm256_sub_epi8( v, _mm256_set1_epi8( char( 'A' + 0x80 ) ) );
    const __m256i isUp   = _mm256_cmpgt_epi8( _mm256_set1_epi8( char( 0x9A ) ), biased );
    const __m256i fold   = _mm256_or_si256( v, _mm256_and_si256( isUp, _mm256_set1_epi8( 0x20 ) ) );
    const __m256i other  = _mm256_loadu_si256( reinterpret_cast<const __m256i*>( bLowered ) );
    return std::uint32_t( _mm256_movemask_epi8( _mm256_cmpeq_epi8( fold, other ) ) ) == 0xFFFFFFFFu;
}
inline constexpr std::size_t kFoldedEqualsBlock = 32;
#endif

inline bool lowerFoldedEquals( const char* a, const char* bLowered, std::size_t n ) noexcept
{
#if defined( __ARM_NEON ) || defined( __AVX2__ )
    if( n < 16 )
    {
        return lowerFoldedEqualsShort( a, bLowered, n );
    }
  #if defined( __AVX2__ ) && !defined( __ARM_NEON )
    if( n < 32 )
    {
        return lowerFoldedBlockEquals16( a, bLowered ) && lowerFoldedBlockEquals16( a + n - 16, bLowered + n - 16 );
    }
  #endif
    constexpr std::size_t B = kFoldedEqualsBlock;
    std::size_t           k = 0;
    for( ; k + B <= n; k += B )
    {
        if( !lowerFoldedBlockEquals( a + k, bLowered + k ) )
        {
            return false;
        }
    }
    return k == n || lowerFoldedBlockEquals( a + n - B, bLowered + n - B );   // the overlapping last block
#else
    return lowerFoldedEquals_scalar( a, bLowered, n );
#endif
}

// The string_view call-site form: `s` equals the all-lowercase `lowered` once s is A-Z-folded. An adapter that
// adds the length test and forwards, not a kernel. `lowered` must already be lowercase: an upper-case byte in it
// never matches.
inline bool lowerFoldedEquals( std::string_view s, std::string_view lowered ) noexcept
{
    return s.size() == lowered.size() && lowerFoldedEquals( s.data(), lowered.data(), s.size() );
}

// The same adapter for a prefix: `s` begins with the all-lowercase `loweredPrefix` once A-Z-folded. An upper-case
// byte in `loweredPrefix` never matches. substr( 0, n ) clamps, so an `s` shorter than the prefix fails the length test.
inline bool lowerFoldedStartsWith( std::string_view s, std::string_view loweredPrefix ) noexcept
{
    return lowerFoldedEquals( s.substr( 0, loweredPrefix.size() ), loweredPrefix );
}

// The std::string call-site forms of the fold — adapters, not kernels (the kernels never see a std::string). They replace
// the `std::transform( s.begin(), s.end(), s.begin(), ::tolower )` idiom and the per-file lowerAscii/lowerCopy helpers.
inline void lowerAsciiInPlace( std::string& s ) noexcept
{
    lowerFoldAscii( s.data(), s.size() );
}
[[nodiscard]] inline std::string lowerAsciiCopy( std::string_view s )
{
    std::string out( s );
    lowerFoldAscii( out.data(), out.size() );
    return out;
}

// The a-z -> A-Z twin, for the two callers that need upper case (a \N{...} escape name, an UPPER_CASE spelling). Per byte:
// upper-casing is rare and short here, so it has no span kernel.
[[nodiscard]] inline std::string upperAsciiCopy( std::string_view s )
{
    std::string out( s.size(), '\0' );
    std::ranges::transform( s, out.begin(), []( char c ) { return asciiUpper( c ); } );
    return out;
}

// A word without the quotes and sentence punctuation around it — never parentheses: `f.g.h()` stays a call, and a Go receiver
// spelling `(*T).m` keeps its parentheses. The one copy (forliteral.h lit_detail and taskroute.h's selector walk read it).
[[nodiscard]] inline constexpr std::string_view stripWordPunct( std::string_view w ) noexcept
{
    constexpr std::string_view kPunct = "\"'`,;:.!?<>[]{}";
    while( !w.empty() && kPunct.find( w.front() ) != std::string_view::npos )
    {
        w.remove_prefix( 1 );
    }
    while( !w.empty() && kPunct.find( w.back() ) != std::string_view::npos )
    {
        w.remove_suffix( 1 );
    }
    return w;
}

// `a` equals `b` once BOTH are A-Z-folded — for two strings of unknown case (lowerFoldedEquals needs one side lowered).
// Byte-identical to comparing std::tolower of each byte pair in the C locale.
[[nodiscard]] inline constexpr bool equalsIgnoreAsciiCase( std::string_view a, std::string_view b ) noexcept
{
    return a.size() == b.size() && std::equal( a.begin(), a.end(), b.begin(), []( char x, char y ) { return asciiLower( x ) == asciiLower( y ); } );
}

// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//  2b. isAsciiDigit / isAsciiSpace / ... — the C-locale <cctype> byte classes
// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//
// THE spelling of "is this byte a digit / letter / space" for every caller in the tree. They replace std::isdigit,
// std::isspace, std::isalnum, std::isalpha, std::isupper, std::islower, std::isxdigit and std::isblank, and every
// hand-spelled `c >= '0' && c <= '9'` / `c >= 'a' && c <= 'z'` (one place per feature family). Each one is
// byte-identical to its <cctype> twin in the C locale for all 256 byte values — the only locale this program runs in
// (section 2) — and test/verify_strkern.cpp I4 asserts exactly that, for both overloads. A byte >= 0x80 is in no class.
// Like asciiLower they take a byte and return a bool: no cast to unsigned char at the call site (std::isdigit of a
// negative char is undefined behaviour), no `!= 0` on an int result, constexpr, and not an opaque libc call.
// Two overloads for the same reason as asciiLower: no call site needs an implicit sign change (G1), and an int argument
// is ambiguous and does not compile.
//
// The identity is section 2's Tempesta range test, `(unsigned char)( c - lo ) < span`: one wrapping subtract and one
// unsigned compare per range. A letter test first merges the cases with `c | 0x20` (which maps 'A'..'Z' onto 'a'..'z'
// and nothing else onto them), so isAsciiAlpha is still one compare. isAsciiSpace is the exception: a 256-entry table.
// Picked per predicate by measurement (M2, clang -O3 -mcpu=apple-m1, best of 9, two runs; the 63,515-name identifier
// corpus and 22 MB of src/*.h; ASCIIFOLD-B lane bench.cpp). Four loop shapes — count over text / leading run per name /
// token edges over text / leading run per source line — in ns per byte, name, byte, line:
//
//   predicate   std::isX                     range form                   256-entry table              shipped
//   digit       0.21 / 1.04 / 0.29 / 1.23    0.15 / 1.05 / 0.23 / 1.14    0.21 / 1.05 / 0.30 / 1.16    range
//   upper       0.60 / 1.97 / 0.73 / 1.18    0.15 / 1.78 / 0.23 / 1.14    0.22 / 1.76 / 0.26 / 1.14    range
//   lower       0.60 / 6.48 / 0.73 / 1.54    0.15 / 5.00 / 0.22 / 1.36    0.22 / 5.06 / 0.29 / 1.41    range
//   alpha       0.60 / 14.7 / 0.72 / 1.57    0.16 / 11.7 / 0.24 / 1.40    0.24 / 11.4 / 0.33 / 1.42    range
//   alnum       0.60 / 15.0 / 0.73 / 1.54    0.23 / 11.8 / 0.25 / 1.43    0.24 / 11.1 / 0.33 / 1.42    range
//   xdigit      0.21 / 1.54 / 0.29 / 1.18    0.24 / 1.51 / 0.25 / 1.15    0.24 / 1.54 / 0.33 / 1.16    range
//   space       0.60 / 1.05 / 0.72 / 8.48    0.22 / 1.62 / 0.24 / 5.19    0.21 / 1.02 / 0.29 / 5.01    table
//
// The table loses the branchy edge walk on every class (it is a load where the range form is two ALU ops), and ties
// or wins by 1-6 % on the run shapes for the multi-range classes — not enough to pay for that. isspace is different:
// its real callers are trims and indentation skips (the two run shapes), where the table wins by 4 % and 37 %, and a
// six-member set costs the range form two compares. std::isspace in the C locale is exactly ' ', '\t', '\n', '\v',
// '\f', '\r'; a caller whose own set omits '\v' and '\f' (JSON, a shell word) keeps its own named predicate.
[[nodiscard]] inline constexpr bool isAsciiDigit( unsigned char c ) noexcept { return static_cast<unsigned char>( c - '0' ) < 10u; }
[[nodiscard]] inline constexpr bool isAsciiDigit( char c ) noexcept { return isAsciiDigit( static_cast<unsigned char>( c ) ); }
[[nodiscard]] inline constexpr bool isAsciiUpper( unsigned char c ) noexcept { return static_cast<unsigned char>( c - 'A' ) < 26u; }
[[nodiscard]] inline constexpr bool isAsciiUpper( char c ) noexcept { return isAsciiUpper( static_cast<unsigned char>( c ) ); }
[[nodiscard]] inline constexpr bool isAsciiLower( unsigned char c ) noexcept { return static_cast<unsigned char>( c - 'a' ) < 26u; }
[[nodiscard]] inline constexpr bool isAsciiLower( char c ) noexcept { return isAsciiLower( static_cast<unsigned char>( c ) ); }
[[nodiscard]] inline constexpr bool isAsciiAlpha( unsigned char c ) noexcept { return static_cast<unsigned char>( ( c | 0x20 ) - 'a' ) < 26u; }
[[nodiscard]] inline constexpr bool isAsciiAlpha( char c ) noexcept { return isAsciiAlpha( static_cast<unsigned char>( c ) ); }
[[nodiscard]] inline constexpr bool isAsciiAlnum( unsigned char c ) noexcept { return isAsciiAlpha( c ) || isAsciiDigit( c ); }
[[nodiscard]] inline constexpr bool isAsciiAlnum( char c ) noexcept { return isAsciiAlnum( static_cast<unsigned char>( c ) ); }
[[nodiscard]] inline constexpr bool isAsciiXDigit( unsigned char c ) noexcept
{
    return isAsciiDigit( c ) || static_cast<unsigned char>( ( c | 0x20 ) - 'a' ) < 6u;
}
[[nodiscard]] inline constexpr bool isAsciiXDigit( char c ) noexcept { return isAsciiXDigit( static_cast<unsigned char>( c ) ); }
// std::isblank in the C locale: the two horizontal blanks.
[[nodiscard]] inline constexpr bool isAsciiBlank( unsigned char c ) noexcept { return c == ' ' || c == '\t'; }
[[nodiscard]] inline constexpr bool isAsciiBlank( char c ) noexcept { return isAsciiBlank( static_cast<unsigned char>( c ) ); }

// The isspace table: one byte per value, built at compile time from the six members so the set is written once, readably.
// STRKERN_MUTATE drops '\v' — the can-go-red control for I4, which compares against std::isspace itself.
struct AsciiSpaceTable
{
    bool in[ 256 ] {};
    constexpr AsciiSpaceTable() noexcept
    {
#if defined( STRKERN_MUTATE )
        for( const unsigned char c : { ' ', '\t', '\n', '\f', '\r' } )   // MUTATION: '\v' is no longer a space.
#else
        for( const unsigned char c : { ' ', '\t', '\n', '\v', '\f', '\r' } )
#endif
        {
            in[ c ] = true;
        }
    }
};
inline constexpr AsciiSpaceTable kAsciiSpace {};
[[nodiscard]] inline constexpr bool isAsciiSpace( unsigned char c ) noexcept { return kAsciiSpace.in[ c ]; }
[[nodiscard]] inline constexpr bool isAsciiSpace( char c ) noexcept { return isAsciiSpace( static_cast<unsigned char>( c ) ); }

// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//  3. findByte / find3 / findByteset — first-occurrence scans
// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//
// All three return the index of the first match, or `n` when there is none — never a sentinel that a
// caller could confuse with a valid index, and never std::string_view::npos (these kernels do not know
// what a string_view is).

// SWAR has-zero-byte (StringZilla serial; the exact variant, not the borrow one). Sets 0x80 in EVERY zero
// byte of x and in no other byte — the result is exact, so a caller can act on ctz( m ) >> 3 without a
// verify pass.
//
// TWO REASONS THIS IS NOT THE FAMILIAR `( x - 0x0101… ) & ~x & 0x8080…`. First, that form is only
// approximate: a borrow running out of a zero byte can set the high bit of the NEXT byte too (0x0001
// reports both bytes), so every candidate needs re-checking. Second, and decisive here, its subtraction
// WRAPS, and G1 compiles with `-fsanitize=integer -fno-sanitize-recover=all`: an unsigned wrap is an
// immediate abort, which is exactly how this landed red the first time. The form below never wraps at all
// — per byte, `( v & 0x7F ) + 0x7F <= 0xFE`, so no carry crosses a byte boundary or leaves bit 63.
//
// Why it is exact: `( v & 0x7F ) + 0x7F` has its high bit set iff the low seven bits of v are nonzero, and
// OR-ing v back in adds the case "v's own high bit is set". So the high bit of `t | v` is CLEAR exactly
// when v == 0; invert and mask.
inline constexpr std::uint64_t swarZeroByteMask( std::uint64_t x ) noexcept
{
    constexpr std::uint64_t kLows  = 0x7F7F7F7F7F7F7F7Full;
    constexpr std::uint64_t kHighs = 0x8080808080808080ull;
    return ~( ( ( x & kLows ) + kLows ) | x ) & kHighs;
}

inline std::size_t findByte_scalar( const char* p, std::size_t n, char needle ) noexcept
{
    constexpr std::uint64_t kOnes = 0x0101010101010101ull;
    const std::uint64_t     splat = kOnes * static_cast<unsigned char>( needle );
    std::size_t             k     = 0;
    for( ; k + 8 <= n; k += 8 )
    {
        std::uint64_t x = 0;
        std::memcpy( &x, p + k, 8 );
        const std::uint64_t m = swarZeroByteMask( x ^ splat );
        if( m != 0 )
        {
            return k + ( std::size_t( std::countr_zero( m ) ) >> 3 );   // the mask is EXACT: no verify pass
        }
    }
    for( ; k < n; ++k )
    {
        if( p[ k ] == needle )
        {
            return k;
        }
    }
    return n;
}

inline std::size_t findByte( const char* p, std::size_t n, char needle ) noexcept
{
    std::size_t k = 0;
#if defined( __ARM_NEON )
    const uint8x16_t splat = vdupq_n_u8( static_cast<std::uint8_t>( needle ) );
    for( ; k + 16 <= n; k += 16 )
    {
        const uint8x16_t  v = vld1q_u8( reinterpret_cast<const std::uint8_t*>( p + k ) );
        const std::uint64_t m = neonNibbleMask( vceqq_u8( v, splat ) );
        if( m != 0 )
        {
            return k + ( std::size_t( std::countr_zero( m ) ) >> 2 );   // four mask bits per input byte
        }
    }
#elif defined( __AVX2__ )
    const __m256i splat = _mm256_set1_epi8( needle );
    for( ; k + 32 <= n; k += 32 )
    {
        const __m256i v = _mm256_loadu_si256( reinterpret_cast<const __m256i*>( p + k ) );
        const std::uint32_t m = std::uint32_t( _mm256_movemask_epi8( _mm256_cmpeq_epi8( v, splat ) ) );
        if( m != 0 )
        {
            return k + std::size_t( std::countr_zero( m ) );
        }
    }
#endif
    const std::size_t tail = findByte_scalar( p + k, n - k, needle );
    return tail == n - k ? n : k + tail;
}

// Muła's "check an anomalous first and last byte, then verify": a needle's FIRST byte and its LAST (at `span - 1`) are compared in
// parallel across a block of start positions, and only a start where both agree pays `verify( at )`, which tests the bytes between.
// The first such start (the smallest), or n when there is none or span > n. One loop for every needle length, so find3 and
// findNeedle below cannot drift apart; `verify` is how they differ (one middle byte, or a memcmp of the whole needle).
// How the end-byte filter sees a haystack byte: as is (find, find3), or A-Z-folded (ciFindLiteral). One loop serves both, so the
// case-insensitive find cannot drift from the exact one; the policy is applied to each loaded block, word and tail byte before the
// compare, and the needle's ends arrive already in the folded form. The fold is section 2's Tempesta identity, `(unsigned char)( c - 'A' )
// < 26`: NEON spells it with its unsigned compare, AVX2 with the 0x80 bias, SWAR with swarLowerFold8. Bytes >= 0x80 never fold.
struct ExactBytes
{
    static char          one( char c ) noexcept { return c; }
    static std::uint64_t swar8( std::uint64_t x ) noexcept { return x; }
#if defined( __ARM_NEON )
    static uint8x16_t vec( uint8x16_t v ) noexcept { return v; }
#elif defined( __AVX2__ )
    static __m256i vec( __m256i v ) noexcept { return v; }
#endif
};
struct AsciiLowerBytes
{
    static char one( char c ) noexcept
    {
        return static_cast<unsigned char>( c - 'A' ) < 26 ? char( c + 0x20 ) : c;
    }
    static std::uint64_t swar8( std::uint64_t x ) noexcept { return swarLowerFold8( x ); }
#if defined( __ARM_NEON )
    static uint8x16_t vec( uint8x16_t v ) noexcept
    {
  #if defined( STRKERN_MUTATE )
        const uint8x16_t kSpan = vdupq_n_u8( 25 );   // MUTATION: 'Z' stops folding in ciFindLiteral's filter. SIMD only.
  #else
        const uint8x16_t kSpan = vdupq_n_u8( 26 );
  #endif
        const uint8x16_t isUp = vcltq_u8( vsubq_u8( v, vdupq_n_u8( 'A' ) ), kSpan );
        return vorrq_u8( v, vandq_u8( isUp, vdupq_n_u8( 0x20 ) ) );
    }
#elif defined( __AVX2__ )
    static __m256i vec( __m256i v ) noexcept
    {
        const __m256i biased = _mm256_sub_epi8( v, _mm256_set1_epi8( char( 'A' + 0x80 ) ) );
  #if defined( STRKERN_MUTATE )
        const __m256i kBound = _mm256_set1_epi8( char( 0x99 ) );   // MUTATION: 'Z' stops folding in ciFindLiteral's filter. SIMD only.
  #else
        const __m256i kBound = _mm256_set1_epi8( char( 0x9A ) );   // 26 ^ 0x80: the signed spelling of < 26
  #endif
        const __m256i isUp   = _mm256_cmpgt_epi8( kBound, biased );
        return _mm256_or_si256( v, _mm256_and_si256( isUp, _mm256_set1_epi8( 0x20 ) ) );
    }
#endif
};

struct NeedleEnds
{
    char        first = 0;
    char        last  = 0;
    std::size_t span  = 0;   // the needle's length: `last` sits at start + span - 1
};
template<class Fold = ExactBytes, class Verify>
inline std::size_t findByEndBytes_scalar( const char* p, std::size_t n, NeedleEnds ends, Verify&& verify ) noexcept
{
    const auto [ first, last, span ] = ends;
    if( span == 0 || span > n )
    {
        return n;
    }
    constexpr std::uint64_t kOnes = 0x0101010101010101ull;
    const std::uint64_t     n0    = kOnes * static_cast<unsigned char>( first );
    const std::uint64_t     nl    = kOnes * static_cast<unsigned char>( last );
    std::size_t             k     = 0;
    while( k + span + 7 <= n )                 // eight starts k..k+7, each with the whole needle in range
    {
        std::uint64_t a = 0, b = 0;
        std::memcpy( &a, p + k, 8 );
        std::memcpy( &b, p + k + span - 1, 8 );
        a = Fold::swar8( a );
        b = Fold::swar8( b );
        // both masks are exact, so their AND marks exactly the starts where the first and last bytes agree
        std::uint64_t mask = swarZeroByteMask( a ^ n0 ) & swarZeroByteMask( b ^ nl );
        while( mask != 0 )
        {
            const std::size_t at = k + ( std::size_t( std::countr_zero( mask ) ) >> 3 );
            if( verify( at ) )
            {
                return at;
            }
            mask &= mask - 1;
        }
        k += 8;
    }
    for( ; k + span <= n; ++k )
    {
        if( Fold::one( p[ k ] ) == first && Fold::one( p[ k + span - 1 ] ) == last && verify( k ) )
        {
            return k;
        }
    }
    return n;
}

template<class Fold = ExactBytes, class Verify>
inline std::size_t findByEndBytes( const char* p, std::size_t n, NeedleEnds ends, Verify&& verify ) noexcept
{
    const auto [ first, last, span ] = ends;
    if( span == 0 || span > n )
    {
        return n;
    }
    std::size_t k = 0;
#if defined( __ARM_NEON )
    const uint8x16_t s0 = vdupq_n_u8( static_cast<std::uint8_t>( first ) );
    const uint8x16_t sl = vdupq_n_u8( static_cast<std::uint8_t>( last ) );
    while( k + span + 15 <= n )                // sixteen starts, each with the whole needle in range
    {
        const uint8x16_t v0   = Fold::vec( vld1q_u8( reinterpret_cast<const std::uint8_t*>( p + k ) ) );
        const uint8x16_t vl   = Fold::vec( vld1q_u8( reinterpret_cast<const std::uint8_t*>( p + k + span - 1 ) ) );
        std::uint64_t    mask = neonNibbleMask( vandq_u8( vceqq_u8( v0, s0 ), vceqq_u8( vl, sl ) ) );
        while( mask != 0 )
        {
            // one NIBBLE per input byte, so the lowest set bit sits at 4 * byteIndex and clearing the
            // candidate means clearing its whole nibble — `mask &= mask - 1` (the bit-per-byte idiom) would
            // spin on the other three bits of the same byte.
            const int         lowBit = std::countr_zero( mask );
            const std::size_t at     = k + ( std::size_t( lowBit ) >> 2 );
            if( verify( at ) )
            {
                return at;
            }
            mask &= ~( 0xFull << ( lowBit & ~3 ) );
        }
        k += 16;
    }
#elif defined( __AVX2__ )
    const __m256i s0 = _mm256_set1_epi8( first );
    const __m256i sl = _mm256_set1_epi8( last );
    while( k + span + 31 <= n )                // thirty-two starts, each with the whole needle in range
    {
        const __m256i v0   = Fold::vec( _mm256_loadu_si256( reinterpret_cast<const __m256i*>( p + k ) ) );
        const __m256i vl   = Fold::vec( _mm256_loadu_si256( reinterpret_cast<const __m256i*>( p + k + span - 1 ) ) );
        std::uint32_t mask = std::uint32_t( _mm256_movemask_epi8( _mm256_and_si256( _mm256_cmpeq_epi8( v0, s0 ), _mm256_cmpeq_epi8( vl, sl ) ) ) );
        while( mask != 0 )
        {
            const std::size_t at = k + std::size_t( std::countr_zero( mask ) );
            if( verify( at ) )
            {
                return at;
            }
            mask &= mask - 1;
        }
        k += 32;
    }
#endif
    const std::size_t tail = findByEndBytes_scalar<Fold>( p + k, n - k, ends, [ &verify, k ]( std::size_t at ) { return verify( k + at ); } );
    return tail == n - k ? n : k + tail;
}

// Which path a dispatching kernel runs: the compiled vector path (NEON or AVX2; the scalar loop on a target with neither), or the scalar
// twin every target compiles, the oracle test/strkerncheck.sh compares the vector path against. One entry per kernel, so a caller and
// the gate name the same function and the path is an argument, not a second spelling.
enum class KernelPath : std::uint8_t
{
    Vector,
    Scalar,
};

// The verifies: find3's one byte between its ends, and findNeedle's whole needle.
struct MiddleByteMatches
{
    const char* p;
    const char* needle;
    bool        operator()( std::size_t at ) const noexcept { return p[ at + 1 ] == needle[ 1 ]; }
};
struct LowerFoldedNeedleMatches   // ciFindLiteral's verify: the whole span, A-Z-folded, against the lowered needle
{
    const char* p;
    const char* needleLowered;
    std::size_t m;
    bool        operator()( std::size_t at ) const noexcept { return lowerFoldedEquals( p + at, needleLowered, m ); }
};
struct WholeNeedleMatches
{
    const char* p;
    const char* needle;
    std::size_t m;
    bool        operator()( std::size_t at ) const noexcept { return std::memcmp( p + at, needle, m ) == 0; }
};

// The first start the end-byte filter and `verify` both accept, on the path asked for.
template<class Fold = ExactBytes, class Verify>
inline std::size_t findByEndBytesOn( KernelPath path, const char* p, std::size_t n, NeedleEnds ends, const Verify& verify ) noexcept
{
    return path == KernelPath::Scalar ? findByEndBytes_scalar<Fold>( p, n, ends, verify ) : findByEndBytes<Fold>( p, n, ends, verify );
}

// Three-byte needle — the trigram probe shape: the first and THIRD bytes filter, byte 1 is the verify. Returns n when the needle
// does not occur, and when n < 3.
inline std::size_t find3( const char* p, std::size_t n, const char* needle, KernelPath path = KernelPath::Vector ) noexcept
{
    return findByEndBytesOn( path, p, n, { needle[ 0 ], needle[ 2 ], 3 }, MiddleByteMatches{ p, needle } );
}

// A needle of any length: its first and last bytes filter, a memcmp of the whole needle verifies. The first occurrence (the smallest
// start), so a caller looping from `hit + 1` sees every occurrence, overlapping ones included, in order: exactly std::string_view::find.
// Returns n when the needle does not occur, and when m > n; an empty needle occurs at 0. Measured over this repository's 131 MB
// (search.h grepScanText, 2026-11-26, arm64, warm, one thread): std::string::find 36-85 ms for a needle whose first byte is a common
// letter, this kernel 6-10 ms; a needle whose first byte is rare stays where it was (5-9 ms).
inline std::size_t findNeedle( const char* p, std::size_t n, const char* needle, std::size_t m, KernelPath path = KernelPath::Vector ) noexcept
{
    return m == 0 ? 0 : findByEndBytesOn( path, p, n, { needle[ 0 ], needle[ m - 1 ], m }, WholeNeedleMatches{ p, needle, m } );
}

// THE string-find utility (CONTRIBUTING.md §3 "String search"): the first occurrence of `needle` in `hay` at or after `from`, or
// std::string_view::npos. Contract: byte-identical to `hay.find( needle, from )` for EVERY input — npos when `from > hay.size()`
// or there is no occurrence, `from` for an empty needle — so a call site swaps one for the other with no other change, and walking from
// `hit + 1` yields every occurrence, overlapping ones included, in order. The proof is D2 in test/verify_strkern.cpp, a property
// test against std::string_view::find over every `from` of chosen and random inputs, on both paths, in exact-size heap buffers
// under ASan + UBSan (test/strkerncheck.sh). The scalar/NEON/AVX2 choice is made inside; `path` exists for that test alone.
// Use it in hot loops over file text; a one-off probe of a short string gains nothing over std::string_view::find.
[[nodiscard]] inline std::size_t find( std::string_view hay, std::string_view needle, std::size_t from = 0,
                                       KernelPath path = KernelPath::Vector ) noexcept
{
    if( from > hay.size() ) { return std::string_view::npos; }
    if( needle.empty() ) { return from; }
    const std::size_t left = hay.size() - from;
    const std::size_t at   = findNeedle( hay.data() + from, left, needle.data(), needle.size(), path );
    return at == left ? std::string_view::npos : from + at;
}

// The ASCII case-insensitive twin of find: the first start at or after `from` where `hay`, A-Z-folded, equals `needleLowered`, or
// std::string_view::npos. `needleLowered` is lowered once by the caller (an upper-case byte in it never matches, as for
// lowerFoldedEquals). Contract: byte-identical to folding every A-Z byte of `hay` to lower case and calling std::string_view::find,
// for EVERY input; bytes >= 0x80 never fold (no locale, no UTF-8 case mapping). D3 in test/verify_strkern.cpp is the property test.
[[nodiscard]] inline std::size_t ciFindLiteral( std::string_view hay, std::string_view needleLowered, std::size_t from = 0,
                                                KernelPath path = KernelPath::Vector ) noexcept
{
    if( from > hay.size() ) { return std::string_view::npos; }
    const std::size_t m = needleLowered.size();
    if( m == 0 ) { return from; }
    const char* const p    = hay.data() + from;
    const std::size_t left = hay.size() - from;
    const std::size_t at   = findByEndBytesOn<AsciiLowerBytes>( path, p, left, { needleLowered[ 0 ], needleLowered[ m - 1 ], m },
                                                                LowerFoldedNeedleMatches{ p, needleLowered.data(), m } );
    return at == left ? std::string_view::npos : from + at;
}

// A 256-bit byte set that carries BOTH of the representations its users need, DERIVED ONCE at
// construction — usually at compile time, since every set this repo ships is `constexpr`:
//
//   bits[ 32 ]   bit ( b & 7 ) of byte ( b >> 3 ). What the SIMD paths want (`sz_find_byteset`'s layout):
//                that decomposition makes the membership test two table lookups — the (b >> 3) lookup
//                fetches the set's row byte, the (b & 7) lookup fetches the bit to test it with.
//   words[ 4 ]   bit ( b & 63 ) of word ( b >> 6 ). What a SCALAR loop wants: one indexed load, one
//                variable shift, one AND per byte — and, decisively, NO per-call preamble.
//
// WHY THE SET CARRIES ITS OWN WORDS RATHER THAN A SCAN DERIVING THEM. The tail of a block scan is short
// by construction (< kBlockBytes), and the hot callers of a byte-set scan are ALL tail: an escaper over a
// 6..40-byte symbol name or path never enters a 16- or 32-byte block loop at all. A tail that re-derives
// its set representation on entry therefore does O( 256 ) work before it looks at one byte of input.
//
// That is measured, not feared. Until 2026-09-10 `findByteset` ended every call in an oracle that
// re-derived these four words from `bits` on entry; routing rw::escapeXml through it took escapeXml from
// 4.62% to 22.46% of a warm `--top-k=100000` map, made the whole map 6-18% slower, and left the scan
// 3.5x-7x SLOWER than the per-byte switch it replaced on 6..40-byte inputs (lane M's report, the row that
// refused it). Deriving in `add` instead costs one extra OR per inserted byte, at construction.
//
// The oracle is still here, still a different derivation — it just is not the shipped tail any more. See
// findByteset_oracle below.
struct Byteset256
{
    std::uint8_t  bits[ 32 ] = {};    // ( b >> 3, b & 7 )  — the SIMD tables' layout
    std::uint64_t words[ 4 ] = {};    // ( b >> 6, b & 63 ) — the scalar tail's O( 1 ) test

    constexpr void add( unsigned char b ) noexcept
    {
        bits[ b >> 3 ] |= std::uint8_t( 1u << ( b & 7u ) );
#if defined( STRKERN_MUTATE )
        // MUTATION (gate's can-go-red arm): the high half of the set never reaches `words`, so the scalar
        // tail and the oracle disagree above 0x7F. This is the ONE mutation that is not SIMD-only, and it
        // exists because the defect it models is not SIMD-only either: a second stored derivation of the
        // same set can go stale silently, and E0/D1-E1 are the arms that must see it. Never define this.
        if( b < 0x80u )
        {
            words[ b >> 6 ] |= std::uint64_t( 1 ) << ( b & 63u );
        }
#else
        words[ b >> 6 ] |= std::uint64_t( 1 ) << ( b & 63u );
#endif
    }
    constexpr void addRange( unsigned char lo, unsigned char hi ) noexcept
    {
        for( unsigned b = lo; b <= unsigned( hi ); ++b )
        {
            add( static_cast<unsigned char>( b ) );
        }
    }
    constexpr bool contains( unsigned char b ) const noexcept { return ( bits[ b >> 3 ] >> ( b & 7u ) ) & 1u; }
    // The same question asked of the OTHER member. A caller never needs this — `contains` is the answer —
    // but the gate does: the two representations are built by the same `add`, so an arm that reads both
    // back is what proves they cannot drift (test/verify_strkern.cpp, "Byteset256 carries two agreeing
    // representations").
    constexpr bool containsWord( unsigned char b ) const noexcept { return ( words[ b >> 6 ] >> ( b & 63u ) ) & 1u; }
};

// THE SHIPPED SCALAR TWIN, and the tail every vector path below falls into. One O( 1 ) bit test per byte
// against the set's own precomputed words; no preamble, nothing derived per call. This is the function a
// target with neither NEON nor AVX2 runs, and it is also the function a 6-byte input runs on every target.
inline std::size_t findByteset_scalar( const char* p, std::size_t n, const Byteset256& set ) noexcept
{
    for( std::size_t k = 0; k < n; ++k )
    {
        const unsigned char c = static_cast<unsigned char>( p[ k ] );
        if( ( set.words[ c >> 6 ] >> ( c & 63u ) ) & 1u )
        {
            return k;
        }
    }
    return n;
}

// THE ORACLE — for the gate, and for nothing else. It answers the same question by re-deriving the four
// words from `bits` through `contains`, i.e. through the (b >> 3, b & 7) packing, so a bug in EITHER
// representation cannot hide behind a reference that shares it. That derivation is a 256-iteration loop
// per call: it is why this must never be reachable from a shipped path, and the header comment above is
// the record of what happened when it was. Not called from anywhere in src/.
inline std::size_t findByteset_oracle( const char* p, std::size_t n, const Byteset256& set ) noexcept
{
    std::uint64_t words[ 4 ] = { 0, 0, 0, 0 };
    for( unsigned b = 0; b < 256u; ++b )
    {
        if( set.contains( static_cast<unsigned char>( b ) ) )
        {
            words[ b >> 6 ] |= std::uint64_t( 1 ) << ( b & 63u );
        }
    }
    for( std::size_t k = 0; k < n; ++k )
    {
        const unsigned char c = static_cast<unsigned char>( p[ k ] );
        if( ( words[ c >> 6 ] >> ( c & 63u ) ) & 1u )
        {
            return k;
        }
    }
    return n;
}

inline std::size_t findByteset( const char* p, std::size_t n, const Byteset256& set ) noexcept
{
    std::size_t k = 0;
#if defined( __ARM_NEON )
    static constexpr std::uint8_t kBitOfIndex[ 16 ] = { 1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128 };
    const uint8x16_t rowsLo  = vld1q_u8( set.bits );          // rows 0..15  → bytes 0x00..0x7F
    const uint8x16_t rowsHi  = vld1q_u8( set.bits + 16 );     // rows 16..31 → bytes 0x80..0xFF
    const uint8x16_t bitTab  = vld1q_u8( kBitOfIndex );
    for( ; k + 16 <= n; k += 16 )
    {
        const uint8x16_t v   = vld1q_u8( reinterpret_cast<const std::uint8_t*>( p + k ) );
        const uint8x16_t idx = vshrq_n_u8( v, 3 );                                   // 0..31
        // vqtbl1q_u8 returns 0 for an index >= 16, which is exactly the lane selection we want: the low
        // table answers for idx 0..15 and zeroes the rest, the high table answers for idx 16..31 after
        // the (wrapping) subtract pushes 0..15 far out of range. OR them and there is no blend to do.
#if defined( STRKERN_MUTATE )
        const uint8x16_t row = vqtbl1q_u8( rowsLo, idx );                            // MUTATION: high half dropped
#else
        const uint8x16_t row = vorrq_u8( vqtbl1q_u8( rowsLo, idx ),
                                         vqtbl1q_u8( rowsHi, vsubq_u8( idx, vdupq_n_u8( 16 ) ) ) );
#endif
        const uint8x16_t bit = vqtbl1q_u8( bitTab, vandq_u8( v, vdupq_n_u8( 7 ) ) );
        const std::uint64_t m = neonNibbleMask( vtstq_u8( row, bit ) );
        if( m != 0 )
        {
            return k + ( std::size_t( std::countr_zero( m ) ) >> 2 );
        }
    }
#elif defined( __AVX2__ )
    static constexpr std::uint8_t kBitOfIndex[ 16 ] = { 1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128 };
    const __m256i rowsLo = _mm256_broadcastsi128_si256( _mm_loadu_si128( reinterpret_cast<const __m128i*>( set.bits ) ) );
    const __m256i rowsHi = _mm256_broadcastsi128_si256( _mm_loadu_si128( reinterpret_cast<const __m128i*>( set.bits + 16 ) ) );
    const __m256i bitTab = _mm256_broadcastsi128_si256( _mm_loadu_si128( reinterpret_cast<const __m128i*>( kBitOfIndex ) ) );
    for( ; k + 32 <= n; k += 32 )
    {
        const __m256i v   = _mm256_loadu_si256( reinterpret_cast<const __m256i*>( p + k ) );
        const __m256i idx = _mm256_and_si256( _mm256_srli_epi16( v, 3 ), _mm256_set1_epi8( 0x1F ) );
        // pshufb takes index & 15 (it only zeroes when bit 7 is set), so unlike NEON the two halves must
        // be BLENDED rather than OR-ed — and the selector is v itself: its high bit is set exactly for
        // the bytes 0x80..0xFF whose row lives in the high table.
#if defined( STRKERN_MUTATE )
        const __m256i row = _mm256_shuffle_epi8( rowsLo, idx );                       // MUTATION: high half dropped
#else
        const __m256i row = _mm256_blendv_epi8( _mm256_shuffle_epi8( rowsLo, idx ),
                                                _mm256_shuffle_epi8( rowsHi, idx ), v );
#endif
        const __m256i bit = _mm256_shuffle_epi8( bitTab, _mm256_and_si256( v, _mm256_set1_epi8( 7 ) ) );
        const __m256i hit = _mm256_cmpeq_epi8( _mm256_and_si256( row, bit ), bit );
        const std::uint32_t m = std::uint32_t( _mm256_movemask_epi8( hit ) );
        if( m != 0 )
        {
            return k + std::size_t( std::countr_zero( m ) );
        }
    }
#endif
    // The tail is the scalar twin above — one bit test per byte against the set's OWN words. It is NOT
    // the oracle: see the Byteset256 note for the 4.62% -> 22.46% that rule is written from.
    const std::size_t tail = findByteset_scalar( p + k, n - k, set );
    return tail == n - k ? n : k + tail;
}

// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//  4. appendCleanRun — the run-copy step the emit escapers are built out of
// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//
// Lane M's shape, folded into this header on 2026-09-10 the moment the tail above stopped being the
// oracle. It lived in a sibling `src/infra/strkern_find.h` for exactly as long as that defect did, and
// that header's own closing note named this as the fold-back: "if strkern.h grows a shipped tail beside
// its oracle, this file collapses into a call to it and the SIMD path comes along for free". It has, so
// it did. (Owner, 2026-09-10: ALL SIMD string kernels live in ONE header.)
//
// Appends the bytes from d[i] up to (not including) the next byte that is IN `set` — the run the caller's
// per-byte switch has no opinion about — and returns the index of that byte, or n when the rest is clean.
// A zero-length run appends nothing, so the caller needs no emptiness test.
//
// Written to sit in a `for`'s INIT and INCREMENT slots:
//     for( std::size_t i = appendCleanRun( d, 0, n, set, out ); i < n; i = appendCleanRun( d, i, n, set, out ) )
// which is why it takes the index rather than a pointer and returns the next one. That placement is not
// cosmetic: the increment expression also runs on `continue`, so an escaper whose switch arms end in
// `continue` (jsonesc::escapeInto) keeps every one of them, and the loop keeps the SINGLE branch it had
// before the rewrite — the run-copy costs the escapers no measured complexity, which is the difference
// between a gated --quality-delta row and none.
//
// It scans with `findByteset`, i.e. with the block loop, not with the scalar twin — measured, on the REAL
// inputs a warm `--top-k=100000` map hands rw::escapeXml (44k-341k calls per corpus, captured with a
// scratch trace build, replayed end to end through escapeXml, best of 9, four independent process runs,
// box load 24-33). Milliseconds for the whole trace, lower is better:
//
//   corpus     per-byte switch   run-copy + scalar scan   run-copy + findByteset
//   host tree    1.60-2.00              0.81-1.01               0.71-0.96   −15% vs scalar
//   go           6.85-7.62              4.57-4.85               4.74-5.08    +1% (median len 8: 82% of
//                                                                                calls never reach a block)
//   django       8.00-9.12              3.80-4.30               2.97-3.11   −23% vs scalar
//
// Two corpora win, one ties, none loses outside the noise band — so the block loop ships and no caller
// has to choose. The verb-level number is deliberately NOT claimed: escapeXml is ~1% of a warm map here
// (0.82-1.18% by `sample`), so a 15-23% cut in it is ~0.2% of the run and an interleaved whole-verb A/B
// at this box load resolves nothing (it did not: 12 runs a side, medians identical to 0.01 s).
//
// ONE template, not two overloads — a second body differing only in how it spells "append k bytes" is a
// 48-token clone of the first, and --quality-delta says so out loud. The spelling is picked by
// `if constexpr`: std::string (jsonesc's sink) has the (pointer, count) append and it is measurably the
// faster of the two, std::vector<char> (serialize's sink) has only the iterator-pair insert. Both take a
// contiguous-range memcpy underneath; the difference is the length arithmetic libc++ has to redo when it
// is handed iterators instead of a count, and on strings this short that arithmetic is not free.
template< typename Sink >
inline std::size_t appendCleanRun( const char* d, std::size_t i, std::size_t n, const Byteset256& set, Sink& out )
{
    const std::size_t clean = findByteset( d + i, n - i, set );
    if constexpr( requires { out.append( d + i, clean ); } )
    {
        out.append( d + i, clean );
    }
    else
    {
        out.insert( out.end(), d + i, d + i + clean );
    }
    return i + clean;
}

// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//  5. MultiNeedle / forEachMultiMatch — up to eight short needles in ONE pass over a text
// ═══════════════════════════════════════════════════════════════════════════════════════════════════
//
// A caller with k needles for the same text (grep's --and=/--not= terms, the literal patterns one FOR-SCAN-ONCE read serves) used to
// make k passes, one find per needle. This section makes one: every start of the text is tested against all k needles at once, and
// every (needle, start) where the needle occurs is reported, in ascending start order and, at one start, in ascending needle order. So
// the starts reported for needle j are exactly the ones a walk of std::string_view::find( needle j, hit + 1 ) visits, overlaps
// included. The proof is D4a-D4d in test/verify_strkern.cpp, against that per-needle walk.
//
// THE FINGERPRINT (Teddy: Geoff Langdale's Hyperscan literal matcher, as ported in Andrew Gallant's aho-corasick crate). Needle j owns
// bit j of a byte. For each of the needles' first `prefix` bytes (prefix = min( 3, the shortest needle )) two 16-entry tables say
// which needles allow a low nibble and which a high nibble there; one vqtbl1q / pshufb per table looks a whole block of text bytes up,
// and the AND of every table over the prefix leaves, per start, the needles whose first `prefix` bytes could be there. Because each
// needle has its OWN bit, the nibble split loses nothing: bit j survives at a byte iff its low nibble AND its high nibble are needle j's,
// i.e. iff the byte IS needle j's byte. A candidate is therefore an exact prefix match, and the verify (the whole needle, compared at
// that start) rejects only the longer needles whose tails differ. The case-folded mode puts both spellings of a lowered letter in the
// tables (same low nibble, high nibble 4/5 or 6/7: still exactly those two bytes), so the text is never folded in the hot loop.
//
// The scalar twin (always compiled, the oracle, the code a target with neither ISA runs) derives its own table — one 256-entry byte ->
// needle-bits row for the first byte — and shares only the verify with the vector path; STRKERN_MUTATE corrupts the SIMD tables alone.
//
// Preconditions, checked by make(): 1..8 needles, none empty (an empty needle occurs everywhere: no caller has one, and a k = 0 or
// k > 8 set, or an empty needle, yields an unusable MultiNeedle whose scan reports nothing — `usable()` says which, and the caller keeps
// its per-needle finds). The needles are VIEWS: their bytes must outlive the MultiNeedle. In the folded mode they are the lowered
// needles, as ciFindLiteral takes them: an upper-case byte in one never matches, bytes >= 0x80 never fold.
inline constexpr std::size_t kMultiNeedleMax      = 8;   // one bucket bit per needle in a byte lane
inline constexpr std::size_t kMultiFingerprintMax = 3;   // table pairs: past three bytes the verify is cheaper than another AND

enum class MultiCase : std::uint8_t
{
    Exact,       // byte for byte, as std::string_view::find
    AsciiFold,   // A-Z folded, as ciFindLiteral: the needles arrive lowered
};

struct MultiNeedle
{
    std::string_view needles[ kMultiNeedleMax ] {};
    std::uint8_t     count   = 0;                  // needles in use; 0 = unusable (make() refused the set)
    std::uint8_t     prefix  = 0;                  // fingerprint bytes: min( kMultiFingerprintMax, shortest needle )
    MultiCase        caseMode = MultiCase::Exact;
    std::uint8_t     lowNibble[ kMultiFingerprintMax ][ 16 ] {};    // bit j of [i][x]: needle j's byte i may have low nibble x (SIMD)
    std::uint8_t     highNibble[ kMultiFingerprintMax ][ 16 ] {};   // bit j of [i][x]: needle j's byte i may have high nibble x (SIMD)
    std::uint8_t     firstByte[ 256 ] {};                           // bit j of [b]: needle j may start with byte b (the scalar twin's)

    [[nodiscard]] bool usable() const noexcept { return count != 0; }
    [[nodiscard]] std::uint32_t allBits() const noexcept { return ( std::uint32_t( 1 ) << count ) - 1; }

    // Build the tables for `needleCount` needles. Refuses (count stays 0) an empty set, more than kMultiNeedleMax, or an empty needle.
    [[nodiscard]] static MultiNeedle make( const std::string_view* needleList, std::size_t needleCount, MultiCase mode = MultiCase::Exact ) noexcept
    {
        MultiNeedle out;
        out.caseMode = mode;
        if( needleCount == 0 || needleCount > kMultiNeedleMax )
        {
            return out;
        }
        std::size_t shortest = SIZE_MAX;
        for( std::size_t j = 0; j < needleCount; ++j )
        {
            if( needleList[ j ].empty() )
            {
                return out;
            }
            shortest = std::min( shortest, needleList[ j ].size() );
        }
        out.prefix = std::uint8_t( std::min( kMultiFingerprintMax, shortest ) );
        for( std::size_t j = 0; j < needleCount; ++j )
        {
            out.needles[ j ]       = needleList[ j ];
            const std::uint8_t bit = std::uint8_t( 1u << j );
            for( std::size_t i = 0; i < out.prefix; ++i )
            {
                forEachSpelling( static_cast<unsigned char>( needleList[ j ][ i ] ), mode, [ & ]( unsigned char b ) {
                    out.lowNibble[ i ][ b & 0x0F ] |= bit;
                    out.highNibble[ i ][ b >> 4 ] |= bit;
                } );
            }
            forEachSpelling( static_cast<unsigned char>( needleList[ j ][ 0 ] ), mode, [ & ]( unsigned char b ) { out.firstByte[ b ] |= bit; } );
        }
#if defined( STRKERN_MUTATE )
        // MUTATION: the last needle loses its high-nibble-6 row at byte 0 ('`'..'o'), so the vector path misses every occurrence of
        // a needle that starts with a lower-case a..o. SIMD only: firstByte, the scalar twin's table, is untouched.
        out.highNibble[ 0 ][ 6 ] &= std::uint8_t( ~( 1u << ( needleCount - 1 ) ) );
#endif
        out.count = std::uint8_t( needleCount );
        return out;
    }

    // Does the text at `at` (with at least the needle's length left) hold needle j? The one verify both paths share.
    [[nodiscard]] bool matchesAt( std::size_t j, const char* at ) const noexcept
    {
        const std::string_view nd = needles[ j ];
        if( caseMode == MultiCase::Exact )
        {
            // the last byte first: a one-byte test that rejects most prefix-only candidates before the call
            return at[ nd.size() - 1 ] == nd.back() && std::memcmp( at, nd.data(), nd.size() ) == 0;
        }
        return lowerFoldedEquals( at, nd.data(), nd.size() );
    }

private:
    // The text bytes a needle byte `b` matches: b itself, and in the folded mode a lowered letter's upper-case twin too. An upper-case
    // byte in a lowered needle matches nothing in the folded mode (the folded text never holds one), so it has no spelling at all.
    template<class Fn>
    static void forEachSpelling( unsigned char b, MultiCase mode, Fn&& fn ) noexcept
    {
        if( mode == MultiCase::Exact )
        {
            fn( b );
            return;
        }
        if( b >= 'A' && b <= 'Z' )
        {
            return;
        }
        fn( b );
        if( b >= 'a' && b <= 'z' )
        {
            fn( static_cast<unsigned char>( b - 0x20 ) );
        }
    }
};

// Report the candidates of one start whose bucket byte is `bits`: verify each needle in ascending order, stop when the sink says so.
// Shared by both paths so the report order cannot drift. Returns false when the sink stopped the scan.
template<class Sink>
inline bool multiVerifyStart( const MultiNeedle& mn, std::string_view hay, std::size_t at, std::uint32_t bits, Sink& sink ) noexcept
{
    while( bits != 0 )
    {
        const std::size_t j = std::size_t( std::countr_zero( bits ) );
        bits &= bits - 1;
        if( mn.needles[ j ].size() <= hay.size() - at && mn.matchesAt( j, hay.data() + at ) && !sink( j, at ) )
        {
            return false;
        }
    }
    return true;
}

// The scalar twin: the first-byte row narrows the needles at each start, the shared verify decides. `sink( needleIndex, start )` returns
// false to stop. Returns false when the sink stopped the scan, true when every start was visited.
template<class Sink>
inline bool forEachMultiMatch_scalar( const MultiNeedle& mn, const char* p, std::size_t n, Sink&& sink ) noexcept
{
    const std::string_view hay( p, n );
    for( std::size_t at = 0; at < n; ++at )
    {
        const std::uint32_t bits = mn.firstByte[ static_cast<unsigned char>( p[ at ] ) ];
        if( bits != 0 && !multiVerifyStart( mn, hay, at, bits, sink ) )
        {
            return false;
        }
    }
    return true;
}

// The vector block: the fingerprint tables, loaded once per scan (a sink that writes memory would otherwise force a reload per block),
// and `reportBlock`, which looks one block of starts up and verifies its candidates in start order. Tables past the prefix are all zero
// and never consulted.
#if defined( __ARM_NEON )
struct MultiBlockScan
{
    static constexpr std::size_t kStarts = 16;   // one uint8x16_t of starts
    uint8x16_t                   low[ kMultiFingerprintMax ];
    uint8x16_t                   high[ kMultiFingerprintMax ];

    explicit MultiBlockScan( const MultiNeedle& mn ) noexcept
    {
        for( std::size_t i = 0; i < kMultiFingerprintMax; ++i )
        {
            low[ i ]  = vld1q_u8( mn.lowNibble[ i ] );
            high[ i ] = vld1q_u8( mn.highNibble[ i ] );
        }
    }
    // fingerprint byte i over sixteen starts: the needles that allow both nibbles of the text byte there
    uint8x16_t lookup( std::size_t i, const char* at ) const noexcept
    {
        const uint8x16_t v = vld1q_u8( reinterpret_cast<const std::uint8_t*>( at + i ) );
        return vandq_u8( vqtbl1q_u8( low[ i ], vandq_u8( v, vdupq_n_u8( 0x0F ) ) ), vqtbl1q_u8( high[ i ], vshrq_n_u8( v, 4 ) ) );
    }
    // the AND over the first F fingerprint bytes (F a template argument, so the loop unrolls: a runtime count cost ~12 %)
    template<std::size_t F>
    uint8x16_t bucket( const char* at ) const noexcept
    {
        uint8x16_t out = lookup( 0, at );
        for( std::size_t i = 1; i < F; ++i )
        {
            out = vandq_u8( out, lookup( i, at ) );
        }
        return out;
    }
    template<std::size_t F, class Sink>
    bool reportBlock( const MultiNeedle& mn, std::string_view hay, std::size_t k, Sink& sink ) const noexcept
    {
        const uint8x16_t b    = bucket<F>( hay.data() + k );
        std::uint64_t    mask = neonNibbleMask( vtstq_u8( b, b ) );   // one NIBBLE per start: see findByEndBytes
        if( mask == 0 )
        {
            return true;
        }
        alignas( 16 ) std::uint8_t lanes[ kStarts ];
        vst1q_u8( lanes, b );
        while( mask != 0 )
        {
            const std::size_t lane = std::size_t( std::countr_zero( mask ) ) >> 2;
            if( !multiVerifyStart( mn, hay, k + lane, lanes[ lane ], sink ) )
            {
                return false;
            }
            mask &= ~( 0xFull << ( lane * 4 ) );   // the candidate's whole nibble
        }
        return true;
    }
};
#elif defined( __AVX2__ )
struct MultiBlockScan
{
    static constexpr std::size_t kStarts = 32;   // one __m256i of starts
    __m256i                      low[ kMultiFingerprintMax ];
    __m256i                      high[ kMultiFingerprintMax ];

    // pshufb looks up within each 128-bit lane, so each 16-entry table is broadcast to both
    explicit MultiBlockScan( const MultiNeedle& mn ) noexcept
    {
        for( std::size_t i = 0; i < kMultiFingerprintMax; ++i )
        {
            low[ i ]  = _mm256_broadcastsi128_si256( _mm_loadu_si128( reinterpret_cast<const __m128i*>( mn.lowNibble[ i ] ) ) );
            high[ i ] = _mm256_broadcastsi128_si256( _mm_loadu_si128( reinterpret_cast<const __m128i*>( mn.highNibble[ i ] ) ) );
        }
    }
    // fingerprint byte i over thirty-two starts: the needles that allow both nibbles of the text byte there
    __m256i lookup( std::size_t i, const char* at ) const noexcept
    {
        const __m256i v   = _mm256_loadu_si256( reinterpret_cast<const __m256i*>( at + i ) );
        const __m256i nib = _mm256_set1_epi8( 0x0F );
        return _mm256_and_si256( _mm256_shuffle_epi8( low[ i ], _mm256_and_si256( v, nib ) ),
                                 _mm256_shuffle_epi8( high[ i ], _mm256_and_si256( _mm256_srli_epi16( v, 4 ), nib ) ) );
    }
    // the AND over the first F fingerprint bytes (F a template argument, so the loop unrolls)
    template<std::size_t F>
    __m256i bucket( const char* at ) const noexcept
    {
        __m256i out = lookup( 0, at );
        for( std::size_t i = 1; i < F; ++i )
        {
            out = _mm256_and_si256( out, lookup( i, at ) );
        }
        return out;
    }
    template<std::size_t F, class Sink>
    bool reportBlock( const MultiNeedle& mn, std::string_view hay, std::size_t k, Sink& sink ) const noexcept
    {
        const __m256i b    = bucket<F>( hay.data() + k );
        std::uint32_t mask = ~std::uint32_t( _mm256_movemask_epi8( _mm256_cmpeq_epi8( b, _mm256_setzero_si256() ) ) );
        if( mask == 0 )
        {
            return true;
        }
        alignas( 32 ) std::uint8_t lanes[ kStarts ];
        _mm256_store_si256( reinterpret_cast<__m256i*>( lanes ), b );
        for( ; mask != 0; mask &= mask - 1 )
        {
            const std::size_t lane = std::size_t( std::countr_zero( mask ) );
            if( !multiVerifyStart( mn, hay, k + lane, lanes[ lane ], sink ) )
            {
                return false;
            }
        }
        return true;
    }
};
#endif

#if defined( __ARM_NEON ) || defined( __AVX2__ )
// The block loop for an F-byte fingerprint: every whole block of starts whose fingerprint bytes are in range, `k` left at the first start
// it did not take. Returns false when the sink stopped the scan.
template<std::size_t F, class Sink>
inline bool multiScanBlocks( const MultiNeedle& mn, std::string_view hay, std::size_t& k, Sink& sink ) noexcept
{
    const MultiBlockScan scan( mn );
    for( ; k + MultiBlockScan::kStarts + F - 1 <= hay.size(); k += MultiBlockScan::kStarts )
    {
        if( !scan.reportBlock<F>( mn, hay, k, sink ) )
        {
            return false;
        }
    }
    return true;
}
#endif

// Every (needle, start) where the needle occurs in p[0..n), in ascending start order, ascending needle order at one start; `sink(
// needleIndex, start )` returns false to stop. Returns false when the sink stopped the scan. An unusable MultiNeedle reports nothing.
template<class Sink>
inline bool forEachMultiMatch( const MultiNeedle& mn, const char* p, std::size_t n, Sink&& sink ) noexcept
{
    if( !mn.usable() )
    {
        return true;
    }
    std::size_t k = 0;
#if defined( __ARM_NEON ) || defined( __AVX2__ )
    const bool finished = mn.prefix == 1 ? multiScanBlocks<1>( mn, std::string_view( p, n ), k, sink )
                        : mn.prefix == 2 ? multiScanBlocks<2>( mn, std::string_view( p, n ), k, sink )
                                         : multiScanBlocks<3>( mn, std::string_view( p, n ), k, sink );
    if( !finished )
    {
        return false;
    }
#endif
    // the starts the block loop could not take: the scalar twin over the rest of the text, offsets shifted back to the caller's
    return forEachMultiMatch_scalar( mn, p + k, n - k, [ &sink, k ]( std::size_t j, std::size_t at ) { return sink( j, k + at ); } );
}

// The path-dispatching entry, for the property test: the compiled vector path, or the scalar twin every target compiles.
template<class Sink>
inline bool forEachMultiMatchOn( KernelPath path, const MultiNeedle& mn, std::string_view hay, Sink&& sink ) noexcept
{
    return path == KernelPath::Scalar ? forEachMultiMatch_scalar( mn, hay.data(), hay.size(), sink ) : forEachMultiMatch( mn, hay.data(), hay.size(), sink );
}

// Which needles occur in `hay` at all: bit j set iff needle j occurs (the first hit per needle is all a boolean filter needs). The scan
// stops as soon as every needle has been seen. An unusable MultiNeedle returns 0.
[[nodiscard]] inline std::uint32_t multiNeedlePresent( const MultiNeedle& mn, std::string_view hay, KernelPath path = KernelPath::Vector ) noexcept
{
    std::uint32_t seen = 0;
    const std::uint32_t all  = mn.usable() ? mn.allBits() : 0;
    forEachMultiMatchOn( path, mn, hay, [ & ]( std::size_t j, std::size_t ) {
        seen |= std::uint32_t( 1 ) << j;
        return seen != all;
    } );
    return seen;
}

}   // namespace rw::strkern
