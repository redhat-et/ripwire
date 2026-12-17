#pragma once

// lexindex.h — the SHARED subtoken machinery behind B0.1/B0.2:
// one tokenizer state machine used by BOTH the query-time BM25 scan (lexical.h scanField) and the
// index-time per-definition statistics builder (ingest.cpp), so the two can never drift — the postings
// path's byte-identity to the scan path is structural, not coincidental.
//
// WHAT IS PERSISTED (rich cache family only, captureValueUses=true): for each definition, the weighted
// subtoken term-frequency table of its DOC-COMMENT (×kLexWeightDoc) + BODY (×kLexWeightBody) fields —
// (subtokenHash → weighted tf) sorted by hash — plus the weighted doc-length those fields contribute.
// Exact integer counts, built once at parse time from the SAME byte spans lexical.h Pass 2 scans, so a
// warm query recomputes BM25 from lookups with NO file re-read/re-tokenize (R1 hypothesis #1) and lands
// on the identical dl[]/tf[] integers the scan would produce → identical doubles → identical bytes.

#include "model.h"
#include "infra/hashutil.h"   // fnv1aMultiply — the same sanitizer-clean modulo-2^64 FNV family as the cache hashes
#include "infra/sortutil.h"  // findSorted — lexTokenIdOf, the house ordered search
#include "infra/strkern.h"   // classMasks — THE byte-parallel character-class kernel the walk below is built on
#include "decoratorrun.h"     // #1031: decoratorRunVia — the doc above a def's attribute and decorator lines

#include <algorithm>
#include <atomic>
#include <bit>
#include <numeric>   // std::partial_sum — prunedStats's occurrence table
#include <span>
#include <cstdint>
#include <cstdlib>   // std::getenv — FileDefLexStats's test seam
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// field weights for the two file-text BM25F fields (lexical.h keeps name=3 / callee=1 locally; these two
// are shared because the index-time builder must weigh doc/body EXACTLY like the query-time scan).
inline constexpr int kLexWeightDoc  = 2;
inline constexpr int kLexWeightBody = 1;
// the NAME field's weight (lexical.h pass 1): shared since MINIFIED-NEUTRAL, whose index-time PrunedLexStats counts a dropped
// def's name into the document length exactly as the query-time scan would have.
inline constexpr int kLexWeightName = 3;

// per-FILE subtoken pre-filter signature (B0.1): one bit per subtoken hash over the file's doc/body
// fields. No false negatives — a clear bit proves NO symbol in the file contains that subtoken, so the
// per-symbol tf walk can skip the whole file; a false positive just walks the (cheap) stats. 512 bits.
inline constexpr std::size_t kLexFileSigWords = 8;    // 8 × u64 = 512 bits per file
inline constexpr std::uint64_t lexSigBit( std::uint64_t hash ) noexcept { return std::uint64_t( 1 ) << ( hash & 63u ); }
inline constexpr std::size_t   lexSigWord( std::uint64_t hash ) noexcept { return std::size_t( ( hash >> 6 ) & ( kLexFileSigWords - 1 ) ); }

// Scan back from a def's start byte over the CONTIGUOUS comment block directly above it (// , /// , /* , or
// a * continuation line), returning the byte where that doc-comment begins. Bounded at 16 lines; stops at the first
// non-comment line (no bridging across blank gaps). `lineStartOf( pos )` is the start of the line holding byte pos (the
// byte after the last '\n' before it, or 0): docCommentStart scans back for it, FileDefLexStats reads it from a line table
// — the scan is O(line) per def, which on a one-line minified bundle is O(file) per def.
template<class LineStartFn>
inline std::size_t docCommentStartVia( const std::string& src, std::size_t defStart, LineStartFn&& lineStartOf ) noexcept
{
    if( defStart > src.size() )
    {
        defStart = src.size();
    }
    std::size_t ls = lineStartOf( defStart ); // start of the def's own line
    for( int guard = 0; guard < 16 && ls > 0; ++guard )     // up to 16 preceding comment lines
    {
        const std::size_t pe = ls - 1;                      // '\n' ending the previous line
        const std::size_t ps = lineStartOf( pe );           // start of the previous line
        std::size_t t = ps;
        while( t < pe && ( src[t] == ' ' || src[t] == '\t' ) )
        {
            ++t; // skip indent
        }
        const bool comment = ( t + 1 < pe && src[t] == '/' && ( src[t + 1] == '/' || src[t + 1] == '*' ) )
                          || ( t < pe && src[t] == '*' );   // // , /* , or a * continuation of a block
        if( !comment )
        {
            break;
        }
        ls = ps;
    }
    return ls;
}

// A def's doc field: [start, bodyStart), the comment directly above the def or, with none, its own line's start; and the LEAD
// [leadStart, leadEnd), the comment above its attribute and decorator lines (#1031; decoratorrun.h, in the language's
// docAttributeForm), read only when no comment is directly above. The attribute lines between the two are in neither, so
// `#[derive(Clone)]` gives a type no `clone` term, with or without a doc above it. No lead: leadStart == leadEnd.
struct DocField
{
    std::size_t start     = 0;
    std::size_t leadStart = 0;
    std::size_t leadEnd   = 0;

    bool hasLead() const noexcept { return leadEnd > leadStart; }
};

template<class LineStartFn>
inline DocField docFieldVia( const std::string& src, std::size_t defStart, DecoratorForm form, LineStartFn&& lineStartOf ) noexcept
{
    DocField field{ .start = docCommentStartVia( src, defStart, lineStartOf ) };
    if( form == DecoratorForm::None || field.start < lineStartOf( std::min( defStart, src.size() ) ) )
    {
        return field;
    }
    const DecoratorRun run = decoratorRunVia( src, defStart, form, lineStartOf );
    if( run.cut )
    {
        return field;   // the scan stopped inside the run: the comment above its `top` may sit between attributes, not above them
    }
    field.leadEnd   = run.top;
    field.leadStart = field.leadEnd < field.start ? docCommentStartVia( src, field.leadEnd, lineStartOf ) : field.leadEnd;
    return field;
}

inline std::size_t docCommentStart( const std::string& src, std::size_t defStart ) noexcept
{
    return docCommentStartVia( src, defStart, [ & ]( std::size_t pos ) noexcept
    {
        while( pos > 0 && src[pos - 1] != '\n' )
        {
            --pos;
        }
        return pos;
    } );
}

// ASCII lowercase for one already-classified token byte. The tokenizer's consumers all need it and none
// of them may spell it differently: since 2026-08-19 a token can carry INTERIOR uppercase (an all-caps
// run is one token), so "lowercase the head, trust the rest" is no longer a legal shortcut anywhere.
// EXPLICIT unsigned narrowing — `char` is signed here, and G1's implicit-integer-sign-change fires on any
// byte ≥ 0x80 (hashutil.h owns the full note).
inline constexpr unsigned char lexLowerByte( unsigned char c ) noexcept
{
    return ( c >= 'A' && c <= 'Z' ) ? static_cast<unsigned char>( c - 'A' + 'a' ) : c;
}

// Does the token span [tok, tok+tokLen) equal the ALL-LOWERCASE string `lowerQuery` of the same length,
// once the span is lowercased? The BM25 scan compares query subtokens (lowercased by subtokens()) against
// raw corpus spans, and an acronym span like "MCP" is the case a plain memcmp gets wrong.
inline bool lexTokenEqualsLowered( const char* tok, std::size_t tokLen, const char* lowerQuery ) noexcept
{
    for( std::size_t k = 0; k < tokLen; ++k )
    {
        if( lowerQuery[k] != char( lexLowerByte( static_cast<unsigned char>( tok[k] ) ) ) )
        {
            return false;
        }
    }
    return true;
}

// ── THE BOUNDARY RULE, AND THE MASK ALGEBRA THAT COMPUTES IT ────────────────────────────────────────
//
// THE RULE (unchanged since 2026-08-19; docs/EVALS.md §4 "Subtoken acronym shredding"; gate:
// test/subtokencheck.sh). A token is a maximal [A-Za-z0-9] run, cut at two seams:
//   * the plain camel seam — an UPPERCASE byte whose predecessor was not uppercase ("fooBar" -> foo|Bar);
//   * the ACRONYMWord seam — the LAST uppercase of an all-caps run, and only when a LOWERCASE letter
//     follows it ("HTTPServer" -> HTTP|Server). A run followed by end, digit or separator stays whole:
//     "MCP" is one token, "MCP2Server" is mcp2|server.
// The lookahead is one byte and the split lands BEFORE the byte that triggers it. Tokens shorter than two
// bytes are dropped BY THE CALLER, exactly as subtokens() does.
//
// Until 2026-09-10 that rule was a per-byte state machine, written out TWICE (once here, once in the
// fused-hash walker below) — the shape that let the acronym bug live in one copy and not the other. It is
// now a single block walk over rw::strkern::classMasks, and the two public walkers are both thin wrappers
// over it, so there is no second copy left to drift. P2-3/S1 of PLAN_FULL_AUDIT_2026-09-10: this walk runs
// over every doc-comment and body field of every symbol, at query time inside the BM25 scan and again at
// index time, so it is one of the few loops in the tree that genuinely touches every byte of the corpus —
// the case where SIMD pays (see the F3 note at the top of infra/strkern.h for the case where it does not).
//
// THE ALGEBRA. With one bit per byte — A = alnum, U = upper, L = lower, `<< 1` meaning "the byte before",
// `>> 1` meaning "the byte after" — the state machine's `emit` points are:
//
//     inToken(k)  ==  A[k-1]                     the old `tokStartByte != kNoTokenByte`: the walker sets a
//                                                start at every alnum byte and clears it at every
//                                                separator, so "in a token at k" is exactly "byte k-1 was
//                                                alnum". prevUpper likewise IS U[k-1] whenever A[k-1] holds
//                                                (the walker's reset-to-false at a separator only matters
//                                                when A[k-1] is false, and A[k-1] already gates the term).
//     split       =  U & (A<<1) & ( ~(U<<1) | (L>>1) )        an upper byte, inside a token, whose
//                                                             predecessor was not upper (camel) OR whose
//                                                             successor is lower (ACRONYMWord)
//     starts      =  ( A & ~(A<<1) ) | split                  a run's first byte, plus every split point
//     cuts        =  starts | ~A                              where a token can END: at the next start, or
//                                                             at the next separator
//
// A token therefore runs from each `starts` bit to the NEXT `cuts` bit (or to the end of the text). Worked
// through by hand on the seam table, which is also how test/strkern_harness.cpp's arm F1 pins it:
//     "fooBar"      A=111111  U=bit3            split={3}      starts={0,3}   -> foo | Bar
//     "HTTPServer"  U={0..4}  L={5..9}          split={4}      starts={0,4}   -> HTTP | Server
//                   (k=1..3 fail: predecessor IS upper and successor is not lower)
//     "MCP2Server"  U={0,1,2,4} digit={3}       split={4}      starts={0,4}   -> MCP2 | Server
//                   (k=4 passes on the CAMEL half: U[3] is false, byte 3 being a digit)
//     "MCP"         no k has a lower successor  split={}       starts={0}     -> MCP
//
// Correctness is not argued from this comment: test/strkerncheck.sh's arms F1/F2/G4 compare these walkers
// against VERBATIM copies of the pre-2026-09-10 state machines on 100k random buffers (including a
// camel/acronym-dense alphabet), on the seam table above, and on every byte of src/ and docs/ — spans AND
// fused hashes, byte for byte.

// The ONE subtoken state machine. Emits RAW [tokStartByte, tokEndByte) spans; callers apply the >= 2-byte
// drop themselves (mirroring subtokens()/scanField exactly).
//
// Block-at-a-time, kBlockBytes at a time (16 on NEON, 32 on AVX2), with three carries across the block
// seam: whether the byte before the block was alnum and whether it was upper (the `<< 1` terms), and
// whether the byte AFTER the block is lowercase (the `>> 1` term — read as a single byte, since it is one
// byte and reading it here is cheaper than keeping a lookahead register). `pending` carries a token that
// began in an earlier block, so a token straddling any number of blocks is emitted once, with its true
// start and end.
template<class EmitSpanFn>
inline void forEachLexTokenSpan( std::string_view text, EmitSpanFn&& emitSpan )
{
    constexpr std::size_t kNoTokenByte = ~std::size_t( 0 );
    const std::size_t     n            = text.size();
    const char*           p            = text.data();
    std::size_t           pending      = kNoTokenByte;   // start byte of a token still looking for its end
    bool                  prevAlnum    = false;          // A[base-1]
    bool                  prevUpper    = false;          // U[base-1]

    for( std::size_t base = 0; base < n; base += strkern::kBlockBytes )
    {
        const std::size_t width = ( n - base < strkern::kBlockBytes ) ? ( n - base ) : strkern::kBlockBytes;
        strkern::Masks    m;
        strkern::classMasks( p + base, width, m );

        // `1u << 32` is undefined, and width IS 32 on the AVX2 block — hence the explicit all-ones case
        // rather than a shift that happens to work on this compiler.
        const std::uint32_t valid = ( width >= 32 ) ? ~std::uint32_t( 0 ) : ( ( std::uint32_t( 1 ) << width ) - 1u );

        const unsigned char after        = ( base + width < n ) ? static_cast<unsigned char>( p[ base + width ] ) : 0u;
        const std::uint32_t nextLowerBit = ( after >= 'a' && after <= 'z' ) ? ( std::uint32_t( 1 ) << ( width - 1 ) ) : 0u;

        // The block's LAST bit is the next block's carry (prevAlnum/prevUpper below), so it is dropped from
        // the shift on purpose — masked out first, because on the 32-byte AVX2 block every bit of the mask
        // is live and `x << 1` losing a set bit is what -fsanitize=integer's unsigned-shift-base rejects
        // (a 16-byte NEON mask never had a bit there to lose, which is why arm64 never saw it).
        constexpr std::uint32_t kBelowTop = ~std::uint32_t( 0 ) >> 1;
        const std::uint32_t alnumShift = ( ( m.alnum & kBelowTop ) << 1 ) | ( prevAlnum ? 1u : 0u );   // bit k = A[k-1]
        const std::uint32_t upperShift = ( ( m.upper & kBelowTop ) << 1 ) | ( prevUpper ? 1u : 0u );   // bit k = U[k-1]
        const std::uint32_t lowerAhead = ( m.lower >> 1 ) | nextLowerBit;              // bit k = L[k+1]

        const std::uint32_t split  = m.upper & alnumShift & ( ~upperShift | lowerAhead ) & valid;
        const std::uint32_t starts = ( m.alnum & ~alnumShift & valid ) | split;
        std::uint32_t       cuts   = starts | ( ~m.alnum & valid );

        while( cuts != 0 )
        {
            const unsigned    bitIndex = unsigned( std::countr_zero( cuts ) );
            cuts &= cuts - 1u;
            const std::size_t pos = base + bitIndex;
            if( pending != kNoTokenByte )
            {
                emitSpan( pending, pos );
            }
            pending = ( ( starts >> bitIndex ) & 1u ) != 0 ? pos : kNoTokenByte;
        }

        const std::uint32_t lastBit = std::uint32_t( 1 ) << ( width - 1 );
        prevAlnum = ( m.alnum & lastBit ) != 0;
        prevUpper = ( m.upper & lastBit ) != 0;
    }

    if( pending != kNoTokenByte )
    {
        emitSpan( pending, n );   // a token that runs to the end of the text has no cut byte to end it
    }
}

// The query-time walker: spans only (scanField string-compares instead of hashing).
template<class EmitFn>
inline void forEachLexSubtoken( std::string_view text, EmitFn&& emit )
{
    forEachLexTokenSpan( text, [ & ]( std::size_t tokStartByte, std::size_t tokEndByte ) { emit( tokStartByte, tokEndByte ); } );
}

// FNV-1a 64 over the token's NORMALIZED bytes (EVERY byte lowercased) — so hashing a corpus token equals
// hashing the all-lowercase query subtoken it would string-match. Lowercasing only the first byte was
// enough until 2026-08-19, when the state machine stopped shredding all-caps runs: a token may now be
// "MCP", and hashing that as "mCP" would make the postings path miss the query token "mcp" that the scan
// path matches. 64-bit keys make a cross-token collision (the only other way the postings path could
// diverge from the scan path) astronomically unlikely; the postingscheck equivalence gate verifies
// byte-identity on the real corpora, and test/subtokencheck.sh arm C pins this against the hashed walker.
// KEEP THE RANGE TEST HERE. The hashed walker uses the branchless `c | ( ( c & 0x40 ) >> 1 )` fold, which
// is exact for [A-Za-z0-9] and WRONG for anything else ('@' would become '`'); this entry point is the one
// external callers reach with bytes nothing has classified, so it stays general.
inline std::uint64_t lexSubtokenHash( const char* tok, std::size_t tokLen ) noexcept
{
    std::uint64_t h = hashutil::kFnv1aLegacySeed64;   // stored: the persisted per-def lexical statistics are keyed by it
    for( std::size_t k = 0; k < tokLen; ++k )
    {
        h = hashutil::fnv1aAbsorb( h, char( lexLowerByte( static_cast<unsigned char>( tok[k] ) ) ) );
    }
    return h;
}

// OPENCLAW-SNAP: the dictionary index of subtoken hash `hash` (IngestResult::lexTokenDict, ascending), or -1 when no stored row
// holds it — then no row can match it either.
inline std::int64_t lexTokenIdOf( std::span<const std::uint64_t> dict, std::uint64_t hash ) noexcept
{
    const std::uint64_t* const at = rw::sortutil::findSorted( dict, hash );
    return at != nullptr ? std::int64_t( at - dict.data() ) : -1;
}

// per-definition persisted lexical statistics (B0.2) — SoA pair arrays sorted by hash (deterministic
// regardless of accumulation order), plus the weighted doc/body token count (the def's Pass-2 dl share).
struct RawDefLex
{
    std::uint32_t              dlWeighted = 0;   // Σ field-weighted subtoken count over doc(×2)+body(×1)
    std::vector<std::uint64_t> tokenHashes;      // sorted ascending; parallel to tokenTfs
    std::vector<std::uint32_t> tokenTfs;         // weighted term frequency per hash (exact integers)
};

// ── the index-time walker: the same spans, plus each token's normalized hash ─────────────────────────
// Emits ( tokStartByte, tokEndByte, normalizedHash ), where the hash is EXACTLY
// lexSubtokenHash( text + tokStartByte, len ). It used to be a SECOND copy of the state machine with the
// FNV rolling inside it — the "touch each byte once" shape from B0 round 2. That shape is gone because
// the classification is no longer per-byte work at all: the block walk classifies 16 (NEON) or 32 (AVX2)
// bytes at a time, and the hash then runs over the token's bytes only. Two consequences worth stating:
// the state machine now exists ONCE (the drift risk B0's own header warns about is structurally gone),
// and the bytes the hash re-reads are the ~60-70% of the corpus that are inside tokens, at L1 distance,
// having just been touched by the classifier.
//
// THE FOLD IS BRANCHLESS AND EXACT (audit item S2, Lemire's SWAR case-fold identity): every byte of a
// token is [A-Za-z0-9] by construction, and for exactly that set `c | ( ( c & 0x40 ) >> 1 )` equals
// lexLowerByte( c ) — 'A' (0x41) has the 0x40 bit and gains 0x20; 'a' (0x61) has it and already carries
// 0x20, so the OR is a no-op; a digit (0x30..0x39) has no 0x40 bit and is left alone. It is NOT a general
// ASCII fold and must never be used on a byte that has not already been classified as alnum: '@' (0x40)
// would become '`'. lexSubtokenHash below keeps the general, range-tested form for external callers, and
// test/strkerncheck.sh arm F2 asserts the two agree on every token of every file in src/ and docs/.
template<class EmitFn>
inline void forEachLexSubtokenHashed( std::string_view text, EmitFn&& emit )
{
    constexpr std::uint64_t kFnvBasis = hashutil::kFnv1aLegacySeed64;   // == lexSubtokenHash's seed (stored)
    forEachLexTokenSpan( text, [ & ]( std::size_t tokStartByte, std::size_t tokEndByte )
    {
        std::uint64_t h = kFnvBasis;
        for( std::size_t k = tokStartByte; k < tokEndByte; ++k )
        {
            const unsigned char c = static_cast<unsigned char>( text[k] );
            h = hashutil::fnv1aAbsorb( h, char( c | ( ( c & 0x40u ) >> 1 ) ) );
        }
        emit( tokStartByte, tokEndByte, h );
    } );
}

// Build one def's stats from the SAME spans lexical.h Pass 2 scans: doc-comment [docCommentStart, bodyStart)
// at ×kLexWeightDoc and body [bodyStart, endByte) at ×kLexWeightBody, tokens < 2 bytes dropped. `scratch`
// is a caller-owned accumulator reused across defs (reserve once, clear per def — no rehash churn).
inline void buildDefLexStats( const std::string& src, std::uint32_t startByte, std::uint32_t endByte,
                              HashMap<std::uint64_t, std::uint32_t>& scratch, RawDefLex& out, DecoratorForm form = DecoratorForm::None )
{
    scratch.clear();
    out.dlWeighted = 0;
    const std::string_view sv        = src;
    const std::size_t      bodyStart = std::min<std::size_t>( startByte, src.size() );
    const std::size_t      end       = std::min<std::size_t>( endByte, src.size() );
    const DocField         doc       = docFieldVia( src, bodyStart, form, LineStartScan{ src } );

    // one field through the fused state machine — the exact scanField accounting (≥2-byte drop BEFORE
    // the weight is added, weighted dl accumulated per field), each byte touched once (walk + hash fused)
    const auto scanFieldStats = [ & ]( std::string_view text, std::uint32_t w )
    {
        std::uint32_t fieldTokenWt = 0;
        forEachLexSubtokenHashed( text, [ & ]( std::size_t tokStartByte, std::size_t tokEndByte, std::uint64_t tokenHash )
                                  {
            if( tokEndByte - tokStartByte < 2 ) { return;
}
            fieldTokenWt += w;
            scratch[ tokenHash ] += w; } );
        out.dlWeighted += fieldTokenWt;
    };
    if( doc.hasLead() )
    {
        scanFieldStats( sv.substr( doc.leadStart, doc.leadEnd - doc.leadStart ), std::uint32_t( kLexWeightDoc ) );
    }
    if( bodyStart > doc.start )
    {
        scanFieldStats( sv.substr( doc.start, bodyStart - doc.start ), std::uint32_t( kLexWeightDoc ) );
    }
    if( end > bodyStart )
    {
        scanFieldStats( sv.substr( bodyStart, end - bodyStart ), std::uint32_t( kLexWeightBody ) );
    }

    // extract sorted-by-hash pair arrays (HashMap iteration order must never reach persisted bytes)
    out.tokenHashes.clear();
    out.tokenTfs.clear();
    out.tokenHashes.reserve( scratch.size() );
    for( const auto& [hash, tf] : scratch )
    {
        out.tokenHashes.push_back( hash );
    }
    std::sort( out.tokenHashes.begin(), out.tokenHashes.end() );
    out.tokenTfs.reserve( out.tokenHashes.size() );
    for( const std::uint64_t hash : out.tokenHashes )
    {
        out.tokenTfs.push_back( scratch.find( hash )->second );
    }
}

// MINIFIED-LEX: every def of ONE file from a single tokenization of that file. buildDefLexStats walks each def's own spans,
// so a file whose defs nest walks the same bytes once per enclosing def: a minified webpack bundle nests thousands of
// function scopes on one line, and vllm's 1.5 MB swagger-ui-bundle.js spent ~25 s of one parse worker there (plus an
// O(line) docCommentStart scan per def — O(file) on a one-line file). Here the file is walked ONCE into its >= 2-byte
// tokens (start byte, dense id ranked by hash); a def's stats are then the tokens whose start lies in its fields, summed
// into a per-id array, so the per-def cost is one array add per token instead of a classify + hash + hash-map add.
//
// SAME BYTES AS buildDefLexStats, by the boundary rule: a field [a, b) walked on its own yields exactly the whole-file
// tokens that start inside it whenever no whole-file token crosses a or b — a byte on either side of each boundary is a
// separator (or the boundary is the text's edge). The walk's only context is A[k-1], U[k-1] and L[k+1] (see THE ALGEBRA
// above); at a clean boundary the field walk and the file walk read the same values there. A def with a boundary inside a
// token (none was seen in the trees measured, but a grammar may produce one) takes buildDefLexStats itself.
class FileDefLexStats
{
public:
    // Tokenize `src` (the file the next defs come from), written in a language whose attributes take `form` (the doc above
    // them is a def's doc, #1031). Cheap to call per file: the buffers keep their capacity.
    void reset( const std::string& src, DecoratorForm form = DecoratorForm::None )
    {
        form_ = form;
        tokStart_.clear();
        tokId_.clear();
        idHash_.clear();
        newlines_.clear();
        ids_.clear();
        forEachLexSubtokenHashed( src, [ & ]( std::size_t tokStartByte, std::size_t tokEndByte, std::uint64_t tokenHash )
        {
            if( tokEndByte - tokStartByte < 2 )
            {
                return;
            }
            const auto [it, added] = ids_.try_emplace( tokenHash, std::uint32_t( idHash_.size() ) );
            if( added )
            {
                idHash_.push_back( tokenHash );
            }
            tokStart_.push_back( std::uint32_t( tokStartByte ) );
            tokId_.push_back( it->second );
        } );
        // rank the first-seen ids by hash, so ascending id IS ascending hash (the row order buildDefLexStats sorts to)
        rankOf_.resize( idHash_.size() );
        order_.resize( idHash_.size() );
        for( std::uint32_t id = 0; id < order_.size(); ++id )
        {
            order_[id] = id;
        }
        std::sort( order_.begin(), order_.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return idHash_[a] < idHash_[b]; } );
        for( std::uint32_t rank = 0; rank < order_.size(); ++rank )
        {
            rankOf_[ order_[rank] ] = rank;
        }
        for( std::uint32_t& id : tokId_ )
        {
            id = rankOf_[id];
        }
        std::sort( idHash_.begin(), idHash_.end() );
        tf_.assign( idHash_.size(), 0u );
        for( std::size_t k = 0; k < src.size(); ++k )
        {
            if( src[k] == '\n' )
            {
                newlines_.push_back( std::uint32_t( k ) );
            }
        }
    }

    // One def's stats, byte-identical to buildDefLexStats( src, startByte, endByte, scratch, out, form ) on the src and form reset() read.
    void build( const std::string& src, std::uint32_t startByte, std::uint32_t endByte, HashMap<std::uint64_t, std::uint32_t>& scratch, RawDefLex& out )
    {
        const std::size_t bodyStart = std::min<std::size_t>( startByte, src.size() );
        const std::size_t end       = std::min<std::size_t>( endByte, src.size() );
        const DocField    doc       = docFieldVia( src, bodyStart, form_, [ & ]( std::size_t pos ) noexcept { return lineStartAt( pos ); } );
        const std::size_t docStart  = doc.start;
        const bool hasDoc  = bodyStart > docStart;
        const bool hasBody = end > bodyStart;
        if( spansOnly_ || !fieldsWalkable( src, docStart, bodyStart, end ) )
        {
            ++fallbacks_;
            buildDefLexStats( src, startByte, endByte, scratch, out, form_ );
            return;
        }
        ++served_;
        out.dlWeighted = 0;
        touched_.clear();
        if( doc.hasLead() )   // whole lines: no token crosses either edge
        {
            addField( doc.leadStart, doc.leadEnd, std::uint32_t( kLexWeightDoc ), out );
        }
        if( hasDoc )
        {
            addField( docStart, bodyStart, std::uint32_t( kLexWeightDoc ), out );
        }
        if( hasBody )
        {
            addField( bodyStart, end, std::uint32_t( kLexWeightBody ), out );
        }
        std::sort( touched_.begin(), touched_.end() );
        out.tokenHashes.resize( touched_.size() );
        out.tokenTfs.resize( touched_.size() );
        for( std::size_t k = 0; k < touched_.size(); ++k )
        {
            const std::uint32_t id = touched_[k];
            out.tokenHashes[k] = idHash_[id];
            out.tokenTfs[k]    = tf_[id];
            tf_[id]            = 0;
        }
    }

    // MINIFIED-NEUTRAL: what the defs the minified-line prune drops would have added to --for's BM25 corpus statistics had they
    // been indexed (model.h PrunedLexStats), from the reset() walk of `src` — their count, their summed document length (name x3
    // + doc x2 + body x1, the fields lexical.h weighs; the callee and path fields are the query's), and per subtoken hash the
    // number of them that carry it in any of those fields. EXACTLY what one build() per def plus a hash-set union with the name
    // would give, at a fraction of the cost: on a packed line every nested def's doc field is the line up to it, so their fields
    // overlap almost wholly (vllm's swagger-ui-bundle.js: 6,757 defs, ~1.17 G weighted subtokens), and walking each would put
    // back the ~25 s the per-file walk removed. Instead a def is the token-index interval [lo, hi) its fields cover, and the
    // number of defs carrying token t is the defs less those that fall wholly inside a gap between two consecutive occurrences
    // of t — one dominance count per gap (lo >= A, hi <= B), answered offline with a Fenwick tree in O((T + V + D) log T).
    // A def whose field boundary falls inside a token walks its own spans (buildDefLexStats), as build() does; the test seam
    // RIPWIRE_TEST_DEF_LEX_SPANS sends every def there, so a gate can compare the two (test/minifiedneutralcheck.sh arm X).
    struct PrunedDef
    {
        std::uint32_t    startByte = 0;
        std::uint32_t    endByte   = 0;
        std::string_view name;
    };
    PrunedLexStats prunedStats( const std::string& src, std::span<const PrunedDef> defs, HashMap<std::uint64_t, std::uint32_t>& scratch ) const
    {
        PrunedLexStats out;
        out.defCount = std::uint32_t( defs.size() );
        const TokenOccurrences                               occ = occurrencesById();
        std::vector<std::pair<std::uint32_t, std::uint32_t>> intervals;   // the walked defs' fields, as [lo, hi) token indices
        HashMap<std::uint64_t, std::uint32_t>                extraDf;     // the span-walked defs, and names outside their def's fields
        std::vector<std::uint64_t>                           nameHashes;
        RawDefLex                                            spans;
        for( const PrunedDef& d : defs )
        {
            out.dlWeighted += nameSubtokenHashes( d.name, nameHashes ) * std::uint64_t( kLexWeightName );
            const std::size_t bodyStart = std::min<std::size_t>( d.startByte, src.size() );
            const std::size_t end       = std::min<std::size_t>( d.endByte, src.size() );
            const DocField    doc       = docFieldVia( src, bodyStart, form_, [ & ]( std::size_t pos ) noexcept { return lineStartAt( pos ); } );
            if( spansOnly_ || !fieldsWalkable( src, doc.start, bodyStart, end ) )
            {
                buildDefLexStats( src, d.startByte, d.endByte, scratch, spans, form_ );
                out.dlWeighted += spans.dlWeighted;
                countUnion( spans.tokenHashes, nameHashes, extraDf );
                continue;
            }
            // a lead is not adjacent to the other fields, so its tokens count as the name's do: an occurrence outside [lo, hi)
            out.dlWeighted += addSubtokenHashes( std::string_view( src ).substr( doc.leadStart, doc.leadEnd - doc.leadStart ), nameHashes ) * std::uint64_t( kLexWeightDoc );
            const auto [lo, hi, dl] = walkedFields( doc.start, bodyStart, end );
            out.dlWeighted += dl;
            intervals.emplace_back( lo, hi );
            for( const std::uint64_t hash : nameHashes )
            {
                extraDf[hash] += occ.within( lexTokenIdOf( idHash_, hash ), lo, hi ) ? 0u : 1u;
            }
        }
        mergeDocumentFrequencies( dfOverIntervals( intervals, occ ), extraDf, out );
        return out;
    }

    // Give back a big file's buffers, so one large file does not pin its token arrays in the worker for the rest of the run.
    void trim()
    {
        constexpr std::size_t kKeepTokens = std::size_t( 1 ) << 18;
        if( tokStart_.capacity() > kKeepTokens )
        {
            std::vector<std::uint32_t>().swap( tokStart_ );
            std::vector<std::uint32_t>().swap( tokId_ );
            std::vector<std::uint64_t>().swap( idHash_ );
            std::vector<std::uint32_t>().swap( newlines_ );
            std::vector<std::uint32_t>().swap( tf_ );
            std::vector<std::uint32_t>().swap( touched_ );
            std::vector<std::uint32_t>().swap( rankOf_ );
            std::vector<std::uint32_t>().swap( order_ );
            HashMap<std::uint64_t, std::uint32_t>().swap( ids_ );
        }
    }

    // What this process's builders did, summed as each one is destroyed (RIPWIRE_STATS `[mem] def_lex`, ingest_parsepool.h):
    // defs served from the file walk, and defs that took buildDefLexStats because a field boundary fell inside a token.
    static inline std::atomic<std::size_t> servedTotal{ 0 };
    static inline std::atomic<std::size_t> fallbackTotal{ 0 };

    FileDefLexStats() = default;
    FileDefLexStats( const FileDefLexStats& ) = delete;
    FileDefLexStats& operator=( const FileDefLexStats& ) = delete;
    ~FileDefLexStats()
    {
        servedTotal.fetch_add( served_, std::memory_order_relaxed );
        fallbackTotal.fetch_add( fallbacks_, std::memory_order_relaxed );
    }

private:

    static bool isAlnumByte( char c ) noexcept
    {
        return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' );
    }

    // no token crosses byte x: x is an edge of the text, or a byte on either side of it is a separator
    static bool cleanBoundary( const std::string& src, std::size_t x ) noexcept
    {
        return x == 0 || x >= src.size() || !isAlnumByte( src[x - 1] ) || !isAlnumByte( src[x] );
    }

    // a def's fields [docStart, bodyStart) and [bodyStart, end) read off the file walk: no whole-file token crosses a boundary
    // either field has (else the def walks its own spans, buildDefLexStats)
    static bool fieldsWalkable( const std::string& src, std::size_t docStart, std::size_t bodyStart, std::size_t end ) noexcept
    {
        const bool hasDoc  = bodyStart > docStart;
        const bool hasBody = end > bodyStart;
        return !( hasDoc && !cleanBoundary( src, docStart ) ) && !( ( hasDoc || hasBody ) && !cleanBoundary( src, bodyStart ) )
            && !( hasBody && !cleanBoundary( src, end ) );
    }

    // the start of the line holding byte pos: the last '\n' strictly before pos, plus one — or 0 (docCommentStartVia's line table)
    std::size_t lineStartAt( std::size_t pos ) const noexcept
    {
        const auto after = rw::sortutil::lowerBound( newlines_.begin(), newlines_.end(), std::uint32_t( pos ) );
        return after == newlines_.begin() ? std::size_t( 0 ) : std::size_t( *( after - 1 ) ) + 1;
    }

    // each id's occurrences in the file walk, ascending token index (CSR: id's are at[ begin[id], begin[id + 1] ))
    struct TokenOccurrences
    {
        std::vector<std::uint32_t> begin;
        std::vector<std::uint32_t> at;

        bool within( std::int64_t id, std::uint32_t lo, std::uint32_t hi ) const noexcept   // an occurrence in [lo, hi); id -1: never
        {
            if( id < 0 )
            {
                return false;
            }
            const auto first = at.begin() + begin[ std::size_t( id ) ];
            const auto last  = at.begin() + begin[ std::size_t( id ) + 1 ];
            const auto found = rw::sortutil::lowerBound( first, last, lo );
            return found != last && *found < hi;
        }
    };
    TokenOccurrences occurrencesById() const
    {
        TokenOccurrences occ;
        occ.begin.assign( idHash_.size() + 1, 0 );
        for( const std::uint32_t id : tokId_ )
        {
            ++occ.begin[ id + 1 ];
        }
        std::partial_sum( occ.begin.begin(), occ.begin.end(), occ.begin.begin() );
        occ.at.resize( tokId_.size() );
        std::vector<std::uint32_t> cursor( occ.begin.begin(), occ.begin.end() - 1 );
        for( std::uint32_t k = 0; k < tokId_.size(); ++k )
        {
            occ.at[ cursor[ tokId_[k] ]++ ] = k;
        }
        return occ;
    }

    // a name's >= 2-byte subtoken hashes, distinct and ascending, into `hashes`; returns how many subtokens it has (the name
    // field's length before the weight, repeats counted as lexical.h pass 1 counts them)
    static std::uint64_t nameSubtokenHashes( std::string_view name, std::vector<std::uint64_t>& hashes )
    {
        hashes.clear();
        return addSubtokenHashes( name, hashes );
    }

    // the same for one more text: its hashes merged into `hashes`, which stays distinct and ascending
    static std::uint64_t addSubtokenHashes( std::string_view text, std::vector<std::uint64_t>& hashes )
    {
        const std::size_t before = hashes.size();
        forEachLexSubtokenHashed( text, [ & ]( std::size_t tokStartByte, std::size_t tokEndByte, std::uint64_t tokenHash )
        {
            if( tokEndByte - tokStartByte >= 2 )
            {
                hashes.push_back( tokenHash );
            }
        } );
        const std::uint64_t subtokens = hashes.size() - before;
        std::sort( hashes.begin(), hashes.end() );
        hashes.erase( std::unique( hashes.begin(), hashes.end() ), hashes.end() );
        return subtokens;
    }

    // a walkable def's fields read off the file walk: [lo, hi) the token indices its doc and body cover together, and their
    // weighted length (build()'s addField sums, without the per-token adds)
    struct WalkedFields
    {
        std::uint32_t lo = 0, hi = 0;
        std::uint64_t dl = 0;
    };
    WalkedFields walkedFields( std::size_t docStart, std::size_t bodyStart, std::size_t end ) const noexcept
    {
        const auto tokenIndexAt = [ & ]( std::size_t byte ) noexcept
        {
            return std::uint32_t( rw::sortutil::lowerBound( tokStart_.begin(), tokStart_.end(), std::uint32_t( byte ) ) - tokStart_.begin() );
        };
        const bool          hasDoc  = bodyStart > docStart;
        const bool          hasBody = end > bodyStart;
        const std::uint32_t docLo   = tokenIndexAt( docStart );
        const std::uint32_t bodyLo  = tokenIndexAt( bodyStart );
        const std::uint32_t bodyHi  = tokenIndexAt( end );
        return { hasDoc ? docLo : bodyLo, hasBody ? bodyHi : bodyLo,
                 ( hasDoc ? std::uint64_t( bodyLo - docLo ) * kLexWeightDoc : 0u ) + ( hasBody ? std::uint64_t( bodyHi - bodyLo ) * kLexWeightBody : 0u ) };
    }

    // one span-walked def: every hash of its doc/body row, and every name hash the row lacks, carried by one more def
    static void countUnion( const std::vector<std::uint64_t>& rowHashes, const std::vector<std::uint64_t>& nameHashes, HashMap<std::uint64_t, std::uint32_t>& df )
    {
        for( const std::uint64_t hash : rowHashes )
        {
            ++df[hash];
        }
        for( const std::uint64_t hash : nameHashes )
        {
            df[hash] += rw::sortutil::binarySearch( rowHashes, hash ) ? 0u : 1u;
        }
    }

    // the walked df (per id, ascending id = ascending hash) and the extra df (by hash) into out's ascending (hash, df) rows
    void mergeDocumentFrequencies( const std::vector<std::uint32_t>& walkedDf, const HashMap<std::uint64_t, std::uint32_t>& extraDf, PrunedLexStats& out ) const
    {
        std::vector<std::pair<std::uint64_t, std::uint32_t>> rows( extraDf.begin(), extraDf.end() );
        for( std::size_t id = 0; id < walkedDf.size(); ++id )
        {
            rows.emplace_back( idHash_[id], walkedDf[id] );
        }
        std::sort( rows.begin(), rows.end() );
        for( const auto& [hash, df] : rows )
        {
            if( df == 0 )
            {
                continue;
            }
            if( !out.tokenHashes.empty() && out.tokenHashes.back() == hash )
            {
                out.tokenDfs.back() += df;
                continue;
            }
            out.tokenHashes.push_back( hash );
            out.tokenDfs.push_back( df );
        }
    }

    // per id, how many of the token-index intervals [lo, hi) hold at least one of its occurrences (occ): the
    // intervals less those inside one gap (A, B) between consecutive occurrences — lo >= A and hi <= B, the gaps' A = previous
    // occurrence + 1 (0 before the first) and B = next occurrence (the token count after the last). An interval holding none of
    // the id's occurrences sits in exactly one such gap (an empty one too), and one holding any sits in none. Gaps by A
    // descending, intervals entering a Fenwick tree over hi as their lo reaches A: each gap is one prefix count.
    std::vector<std::uint32_t> dfOverIntervals( std::vector<std::pair<std::uint32_t, std::uint32_t>>& intervals, const TokenOccurrences& occ ) const
    {
        if( intervals.empty() )
        {
            return {};
        }
        const std::uint32_t tokenCount = std::uint32_t( tokStart_.size() );
        const std::size_t   idCount    = idHash_.size();
        struct Gap
        {
            std::uint32_t from, to, id;   // from = A, to = B
        };
        std::vector<Gap> gaps;
        gaps.reserve( occ.at.size() + idCount );
        for( std::uint32_t id = 0; id < idCount; ++id )
        {
            std::uint32_t from = 0;
            for( std::uint32_t k = occ.begin[id]; k < occ.begin[ id + 1 ]; ++k )
            {
                gaps.push_back( { from, occ.at[k], id } );
                from = occ.at[k] + 1;
            }
            gaps.push_back( { from, tokenCount, id } );
        }
        std::sort( gaps.begin(), gaps.end(), []( const Gap& a, const Gap& b ) { return a.from != b.from ? a.from > b.from : a.id < b.id; } );
        std::sort( intervals.begin(), intervals.end(), std::greater<>{} );   // lo descending
        std::vector<std::uint32_t> fenwick( std::size_t( tokenCount ) + 2, 0 );   // over hi + 1
        const auto add = [ & ]( std::uint32_t hi ) noexcept
        {
            for( std::size_t x = std::size_t( hi ) + 1; x < fenwick.size(); x += x & ( ~x + 1 ) )
            {
                ++fenwick[x];
            }
        };
        const auto atMost = [ & ]( std::uint32_t hi ) noexcept   // intervals entered so far with their hi <= `hi`
        {
            std::uint32_t n = 0;
            for( std::size_t x = std::size_t( hi ) + 1; x > 0; x -= x & ( ~x + 1 ) )
            {
                n += fenwick[x];
            }
            return n;
        };
        std::vector<std::uint32_t> df( idCount, std::uint32_t( intervals.size() ) );
        std::size_t                entered = 0;
        for( const Gap& g : gaps )
        {
            for( ; entered < intervals.size() && intervals[entered].first >= g.from; ++entered )
            {
                add( intervals[entered].second );
            }
            df[ g.id ] -= atMost( g.to );
        }
        return df;
    }

    void addField( std::size_t fieldStart, std::size_t fieldEnd, std::uint32_t weight, RawDefLex& out )
    {
        const auto first = rw::sortutil::lowerBound( tokStart_.begin(), tokStart_.end(), std::uint32_t( fieldStart ) );
        const auto last  = rw::sortutil::lowerBound( first, tokStart_.end(), std::uint32_t( fieldEnd ) );
        const std::size_t lo = std::size_t( first - tokStart_.begin() );
        const std::size_t hi = std::size_t( last - tokStart_.begin() );
        for( std::size_t k = lo; k < hi; ++k )
        {
            const std::uint32_t id = tokId_[k];
            if( tf_[id] == 0 )
            {
                touched_.push_back( id );
            }
            tf_[id] += weight;
        }
        out.dlWeighted += std::uint32_t( hi - lo ) * weight;
    }

    std::vector<std::uint32_t>             tokStart_;   // >= 2-byte tokens of the file, ascending start byte
    std::vector<std::uint32_t>             tokId_;      // parallel: the token's id (rank of its hash in idHash_)
    std::vector<std::uint64_t>             idHash_;     // the file's distinct token hashes, ascending
    std::vector<std::uint32_t>             newlines_;   // byte offsets of '\n', ascending (docCommentStartVia's line table)
    DecoratorForm                          form_ = DecoratorForm::None;   // #1031: the attribute form of the file reset() read
    std::vector<std::uint32_t>             tf_;         // per id: the current def's weighted tf (all zero between defs)
    std::vector<std::uint32_t>             touched_;    // ids the current def touched
    std::vector<std::uint32_t>             rankOf_, order_;   // reset()'s ranking scratch
    HashMap<std::uint64_t, std::uint32_t>  ids_;        // hash -> first-seen id, reset()'s only
    std::size_t                            served_    = 0;
    std::size_t                            fallbacks_ = 0;
    // THE TEST SEAM: RIPWIRE_TEST_DEF_LEX_SPANS (any non-empty value) sends every def through buildDefLexStats's own spans,
    // the builder this one replaced, so test/minifiedlexpeakcheck.sh arm B can compare the two blobs byte for byte.
    bool spansOnly_ = []
    {
        const char* const seam = std::getenv( "RIPWIRE_TEST_DEF_LEX_SPANS" );
        return seam != nullptr && *seam != '\0';
    }();
};


}   // namespace rw
