#pragma once

// didyoumean.h — the ONE near-miss suggester: bounded edit distance + "did you mean 'Y'?".
//
// It lived in main.cpp, which put it out of reach of the MCP surface — and that is exactly why the MCP
// not-found refusals had none (§B6 M8: seven verbs across both arms answered a bare "symbol not found",
// echoing neither the spelling the caller typed nor a near-miss, while the `flags` verb next door did
// both). Lifting it into a header is what makes ONE suggester serve all three surfaces instead of the MCP
// arms growing a second, differently-tuned one.
//
// Symbol and vocabulary hints also consider casing conventions. File names keep basename-only OSA.

#include "infra/emit.h"        // rw::emitTo — the test-only counter line (DymOsaCounterReporter)
#include "infra/sortutil.h"
#include "infra/strkern.h"
#include "infra/tablelookup.h"
#include "infra/workcount.h"   // noteWork — the counter step cppscopechain.h's brace-lex counter takes too
#include "model.h"
#include "naminglens.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw
{

namespace dym_detail
{
inline constexpr std::size_t lengthDelta( std::string_view a, std::string_view b ) noexcept
{
    return a.size() > b.size() ? a.size() - b.size() : b.size() - a.size();
}

inline constexpr int tooFar( int d ) noexcept { return d < std::numeric_limits<int>::max() ? d + 1 : std::numeric_limits<int>::max(); }

// Folding to upper case puts all tracked bytes in [32,95]. Each edit introduces at most one new bit per side.
inline std::uint64_t lowerMask( std::string_view s ) noexcept
{
    std::uint64_t mask = 0;
    for( unsigned char c : s )
    {
        const int bit = strkern::asciiUpper( c ) - 32;
        if( bit >= 0 && bit < 64 ) { mask |= std::uint64_t( 1 ) << bit; }
    }
    return mask;
}

// ── the work counter (test-only) ───────────────────────────────────────────────────────────────────────────────
// Every banded DP pass of boundedOsa adds one pass and the cells it filled (the band width of each row it reached).
// rawDistance's band schedule (#1187: a narrow pass, then one jump to the separator bound) changes only this work,
// never the distance, so test/dymworkcheck.sh reads these counts (never a clock) to hold it. Printed on stderr at exit
// only under RIPWIRE_TEST_DYM_COUNTERS=1; a run without the variable prints nothing and pays two relaxed adds per pass.
struct DymOsaCounters
{
    std::atomic<std::uint64_t> passes { 0 };
    std::atomic<std::uint64_t> cells  { 0 };
};

inline DymOsaCounters g_dymOsaCounters;   // constant-initialised: alive for every pass and for the reporter below

// Reported at static destruction, after the verb whose refusal asked for a hint has returned.
struct DymOsaCounterReporter
{
    ~DymOsaCounterReporter()
    {
        if( std::getenv( "RIPWIRE_TEST_DYM_COUNTERS" ) == nullptr ) { return; }
        rw::emitTo( stderr, "ripwire: dymosa passes={} cells={}\n", g_dymOsaCounters.passes.load( std::memory_order_relaxed ),
                    g_dymOsaCounters.cells.load( std::memory_order_relaxed ) );
    }
};

inline DymOsaCounterReporter g_dymOsaCounterReporter;

// One DP pass's cells, added to the counters once when the pass returns (either return below).
struct DymOsaPass
{
    std::uint64_t cells = 0;
    DymOsaPass()                               = default;
    DymOsaPass( const DymOsaPass& )            = delete;
    DymOsaPass& operator=( const DymOsaPass& ) = delete;
    ~DymOsaPass() { noteWork( g_dymOsaCounters.passes, g_dymOsaCounters.cells, cells ); }
};

// Banded OSA DP over pre-lowercased `bLo` and raw `a` (lowercased on read), stack-allocated for short strings.
inline int boundedOsa( std::string_view a, std::string_view bLo, int maxDist )
{
    const std::size_t n = a.size(), m = bLo.size(), cols = m + 1;
    if( n == 0 || m == 0 ) { return int( n + m ); }
    if( maxDist == 0 ) { return strkern::lowerFoldedEquals( a, bLo ) ? 0 : 1; }
    DymOsaPass pass;

    constexpr std::size_t kStackCols = 256, kRingRows = 3;
    std::array<int, kRingRows * kStackCols> stackBuf{};
    std::vector<int> heapBuf( cols > kStackCols ? kRingRows * cols : 0 );
    std::span<int> buf = heapBuf.empty() ? std::span<int>( stackBuf ) : std::span<int>( heapBuf );
    auto prev2 = buf.first( cols ), prev1 = buf.subspan( cols, cols ), cur = buf.subspan( 2 * cols, cols );

    // Leave room for an edit beyond the sentinel, even for an INT_MAX cutoff.
    const std::size_t band = std::min( std::size_t( maxDist ), std::max( n, m ) );
    const int inf = std::min( int( band ), std::numeric_limits<int>::max() - 2 ) + 1;
    for( std::size_t j = 0; j <= std::min( m, band + 1 ); ++j ) { prev1[j] = int( j ); }

    char prevAi = 0;
    for( std::size_t i = 1; i <= n; ++i )
    {
        const char        ai  = strkern::asciiLower( a[i - 1] );
        const std::size_t jLo = i > band ? i - band : 1, jHi = std::min( m, i + band );
        cur[jLo - 1] = jLo == 1 ? int( i ) : inf;
        if( jHi < m ) { cur[jHi + 1] = inf; }
        int rowMin = inf;
        pass.cells += jHi >= jLo ? jHi + 1 - jLo : 0;   // an empty row (jLo past m) fills nothing
        for( std::size_t j = jLo; j <= jHi; ++j )
        {
            const char bj   = bLo[j - 1];
            const int  cost = ( ai == bj ) ? 0 : 1;
            int val = std::min( { cur[j - 1] + 1, prev1[j] + 1, prev1[j - 1] + cost } );
            if( i > 1 && j > 1 && ai == bLo[j - 2] && prevAi == bj )
            {
                val = std::min( val, prev2[j - 2] + 1 );   // adjacent transposition ("teh" -> "the")
            }
            cur[j] = val;
            rowMin = std::min( rowMin, val );
        }
        if( rowMin >= inf ) { return tooFar( maxDist ); }
        prevAi = ai;
        std::swap( prev2, prev1 );
        std::swap( prev1, cur );
    }
    return std::min( prev1[m], tooFar( maxDist ) );
}

struct PreparedTarget
{
    std::string   lower;
    std::uint64_t mask = lowerMask( lower );
    explicit PreparedTarget( std::string_view s ) : lower( strkern::lowerAsciiCopy( s ) ) {}
    int distance( std::string_view cand, int limit ) const
    {
        if( limit < 0 || lengthDelta( cand, lower ) > std::size_t( limit ) ) { return tooFar( limit ); }
        if( limit < 64 )
        {
            const std::uint64_t cm = lowerMask( cand );
            if( std::popcount( cm & ~mask ) > limit || std::popcount( mask & ~cm ) > limit ) { return limit + 1; }
        }
        return boundedOsa( cand, lower, limit );
    }
    std::size_t commonPrefix( std::string_view cand ) const noexcept
    {
        std::size_t p = 0;
        while( p < cand.size() && p < lower.size() && strkern::asciiLower( cand[p] ) == lower[p] ) { ++p; }
        return p;
    }
};
}   // namespace dym_detail

// §P12.1: bounded edit distance (Optimal String Alignment — Levenshtein + adjacent-transposition), case-insensitive.
inline int boundedEditDistance( std::string_view a, std::string_view b, int maxDist )
{
    // Reject length mismatches before allocating or folding a one-off target.
    if( maxDist < 0 || dym_detail::lengthDelta( a, b ) > std::size_t( maxDist ) ) { return dym_detail::tooFar( maxDist ); }
    return dym_detail::PreparedTarget( b ).distance( a, maxDist );
}

// A3-F16a: "did you mean 'Y'?" for every SYM-taking verb's "not found" error (--callers/--callees/--uses/
// --expand/--around/--lego/--path/--impact/--mentions/--owners). §P12.1: true bounded edit distance, not
// the old shared-prefix*4 - |lenDelta| heuristic — that score let an unrelated symbol whose length happened
// to be close outscore a genuine one-edit typo whenever the typo landed early/mid-prefix (`parsArgs` scored
// `parseAlt`, 4+ edits away, over `parseArgs`, 1 edit away).
//
// (`--flip`'s own suggester, src/flipimpact.h `nearestGateNames`, does NOT generalize here: it is a
// substring-containment-first heuristic tuned for SCREAMING_SNAKE gate families sharing a literal prefix
// segment, and falls back to the SAME buggy prefix*4-lenDelta score this fix replaces when containment
// doesn't fire — so it is not "a second correct convention" to reuse, it shares the defect at its edges.)
//
// X9(e) fix: EVERY call site above is a code-symbol lookup (a mistyped function/class/interface name) —
// none of them is ever asking "which markdown heading did I mean?". SymKind::Section (a markdown heading,
// captured so docs join the same graph — see model.h) was still in the candidate pool, so a code-symbol
// typo could surface a doc Section title as the suggested fix ("did you mean 'Installation'?" for a
// mistyped C++ function name) — a confusing, useless hint. Excluded here, once, for every caller; if a
// future verb genuinely wants Section suggestions (a markdown-title lookup), it needs its own pool, not
// this shared one.

// Tiers are ordered. Within a tier compare effective distance, raw OSA, longer case-insensitive
// prefix, then spelling. Store the complete score so hints from different queries compare directly.
enum class NameMatchTier : std::uint8_t { Exact = 0, FoldedExact = 1, OneEdit = 2, SubwordSwap = 3, MultiEdit = 4, NearSubwordSwap = 5, None = 255 };

struct NameScore
{
    NameMatchTier tier = NameMatchTier::None;
    int           effDist = 0, rawDist = 0;
    std::size_t   prefix = 0;
    auto key( std::string_view name ) const noexcept { return std::tuple{ tier, effDist, rawDist, std::numeric_limits<std::size_t>::max() - prefix, name }; }
};

struct NameRank
{
    std::string name;
    NameScore   score{};
    auto key() const noexcept { return score.key( name ); }
};

namespace dym_detail
{
inline std::vector<std::string> reorderableWords( std::string_view text )
{
    // Only a 2 between letters denotes direction (str2int, not vec2_normalize or str_2_int).
    for( auto i = text.find( '2', 1 ); i != std::string_view::npos && i + 1 < text.size(); i = text.find( '2', i + 1 ) )
    {
        if( strkern::isAsciiAlpha( text[i - 1] ) && strkern::isAsciiAlpha( text[i + 1] ) ) { return {}; }
    }
    std::vector<std::string> words;
    naminglens::splitIdentifier( text, words );
    if( words.size() < 2 ) { return {}; }
    for( auto& word : words )
    {
        strkern::lowerAsciiInPlace( word );
        if( isOneOf( word, { "to", "from", "into", "of", "per", "vs" } ) ) { return {}; }
    }
    std::ranges::sort( words );
    return words;
}

// In equal-length sorted lists the smaller first mismatch must be the extra word on its side.
inline bool oneWordTypo( std::span<const std::string> a, std::span<const std::string> b, std::size_t minLength )
{
    const auto [ left, right ] = std::ranges::mismatch( a, b );
    if( left == a.end() || right == b.end() ) { return false; }
    a = { left, a.end() };
    b = { right, b.end() };
    if( a.front() > b.front() ) { std::swap( a, b ); }
    const auto [ rest, extra ] = std::ranges::mismatch( std::next( a.begin() ), a.end(), b.begin(), b.end() );
    return extra != b.end() && std::min( a.front().size(), extra->size() ) >= minLength
        && std::ranges::equal( rest, a.end(), std::next( extra ), b.end() ) && boundedEditDistance( a.front(), *extra, 1 ) == 1;
}

inline std::string_view foldedKey( std::string_view text, std::string& scratch )
{
    if( text.find_first_of( "_-" ) == std::string_view::npos ) { return text; }
    scratch.assign( text );
    std::erase_if( scratch, []( char c ) { return c == '_' || c == '-'; } );
    return scratch;
}

// Separators the fold would remove, without the scratch copy: the bound rawDistance's band widens to.
inline std::size_t foldedKeySize( std::string_view text ) noexcept
{
    return text.size() - static_cast<std::size_t>( std::ranges::count_if( text, []( char c ) { return c == '_' || c == '-'; } ) );
}
}   // namespace dym_detail

struct NameQuery
{
    static constexpr std::size_t kSubwordKeyFloor     = 6;   // minimum folded key length for exact subword-reorder matching
    static constexpr std::size_t kNearSwapKeyFloor    = 8;   // minimum folded key length for 1-typo swapped subwords
    static constexpr std::size_t kNearSwapWords       = 3;   // minimum subword count for 1-typo swapped subwords
    static constexpr std::size_t kNearSwapWordFloor   = 4;   // minimum subword length eligible for a 1-edit swap typo
    static constexpr std::size_t kFoldTypoLengthRatio = 4;   // folded edit budget = min(limit, key.size() / 4)
    std::string                  text;
    std::string                  scratch;
    dym_detail::PreparedTarget   typed, folded;
    std::vector<std::string>     sortedWords;

    explicit NameQuery( std::string_view input ) : text( input ), typed( input ), folded( dym_detail::foldedKey( input, scratch ) )
    {
        if( folded.lower.size() >= kSubwordKeyFloor ) { sortedWords = dym_detail::reorderableWords( input ); }
    }

    NameMatchTier reorderTier( std::string_view cand, std::size_t delta, bool allowTypo ) const
    {
        if( sortedWords.empty() || delta > 1 || ( delta != 0 && !allowTypo ) ) { return NameMatchTier::None; }
        // A reorder preserves the set of letters and digits. One substitution can change two bits.
        static const auto alnum = dym_detail::lowerMask( "abcdefghijklmnopqrstuvwxyz0123456789" );
        const auto changed = alnum & ( folded.mask ^ dym_detail::lowerMask( cand ) );
        if( std::popcount( changed ) > ( allowTypo ? 2 : 0 ) ) { return NameMatchTier::None; }
        const auto words = dym_detail::reorderableWords( cand );
        if( words.size() != sortedWords.size() ) { return NameMatchTier::None; }
        if( delta == 0 && words == sortedWords ) { return NameMatchTier::SubwordSwap; }
        return allowTypo && dym_detail::oneWordTypo( words, sortedWords, kNearSwapWordFloor ) ? NameMatchTier::NearSubwordSwap : NameMatchTier::None;
    }

    // Both distances use the prepared banded OSA. When no separators were removed the raw pass
    // already answered both questions. Never promote a narrow band's miss sentinel to a real edit.
    int editCost( std::string_view cand, std::string_view key, int raw, int limit ) const
    {
        if( raw <= 1 || key.empty() || ( key.size() == cand.size() && folded.lower.size() == text.size() ) ) { return raw; }
        const int budget = int( std::min<std::size_t>( limit, folded.lower.size() / kFoldTypoLengthRatio ) );
        if( budget == 0 ) { return raw; }
        const int cost = folded.distance( key, budget );
        return cost <= budget ? std::min( raw, cost ) : raw;
    }

    // A folded match can be many separators away, and the true raw distance is bounded by the
    // separators the fold removed on both sides: every other edit would change the folded key and
    // take the candidate out of this tier. A narrow pass first, then one jump to that bound: the
    // doubling loop alone paid several passes over the full length when the tie-break cap was
    // unlimited (CodeRabbit on #1104), while a wide band first made a dense-but-close pair pay the
    // full matrix (CodeRabbit on #1187: "_a_a_..." against "-a_a_..." has distance 2, not 2,004).
    int rawDistance( std::string_view cand, std::size_t prefix, int cap ) const
    {
        std::string_view target = typed.lower;
        cand.remove_prefix( prefix );
        target.remove_prefix( prefix );
        while( !cand.empty() && !target.empty() && strkern::asciiLower( cand.back() ) == target.back() )
        {
            cand.remove_suffix( 1 );
            target.remove_suffix( 1 );
        }
        const auto delta = dym_detail::lengthDelta( cand, target );
        if( delta > std::size_t( cap ) ) { return dym_detail::tooFar( cap ); }
        const auto separators = ( cand.size() - dym_detail::foldedKeySize( cand ) ) + ( target.size() - dym_detail::foldedKeySize( target ) );
        const int  narrow = std::max( 4, int( delta ) );
        const int  wide   = std::min( cap, std::max( narrow, int( std::min<std::size_t>( separators, std::numeric_limits<int>::max() ) ) ) );
        int        band   = std::min( cap, narrow );
        for( ;; )
        {
            const int dist = dym_detail::boundedOsa( cand, target, band );
            if( dist <= band || band == cap ) { return dist; }
            band = band < wide ? wide : band > cap / 2 ? cap : band * 2;
        }
    }

    NameScore completeScore( std::string_view cand, NameScore worst, NameMatchTier tier, int edits, std::optional<int> raw ) const
    {
        if( tier > worst.tier ) { return {}; }
        const bool tie = tier == worst.tier && edits == worst.effDist;
        const int cap = tie ? worst.rawDist : std::numeric_limits<int>::max();
        const auto prefix = typed.commonPrefix( cand );
        const int dist = raw ? *raw : rawDistance( cand, prefix, cap );
        return dist > cap ? NameScore{} : NameScore{ tier, edits, dist, prefix };
    }

    NameScore editOrSwap( std::string_view cand, std::string_view key, int limit, NameScore worst ) const
    {
        using enum NameMatchTier;
        const int dist = typed.distance( cand, limit );
        const int cost = editCost( cand, key, dist, limit );
        const auto raw = dist <= limit ? std::optional{ dist } : std::nullopt;
        if( limit > 0 && cost == 1 ) { return completeScore( cand, worst, OneEdit, 1, raw ); }
        if( worst.tier == OneEdit ) { return {}; }

        const bool allowTypo = worst.tier >= NearSubwordSwap && limit > 0 && cost > limit
                            && sortedWords.size() >= kNearSwapWords && folded.lower.size() >= kNearSwapKeyFloor;
        const auto swap = reorderTier( cand, dym_detail::lengthDelta( key, folded.lower ), allowTypo );
        if( swap != None ) { return completeScore( cand, worst, swap, swap == SubwordSwap ? 0 : 1, raw ); }
        return cost <= limit ? completeScore( cand, worst, MultiEdit, cost, raw ) : NameScore{};
    }

    NameScore score( std::string_view cand, int limit, NameScore worst = {} )
    {
        using enum NameMatchTier;
        if( limit < 0 ) { return {}; }
        if( cand == text ) { return { Exact, 0, 0, cand.size() }; }
        if( worst.tier == Exact || ( cand.size() < folded.lower.size() && folded.lower.size() - cand.size() > std::size_t( limit ) ) ) { return {}; }

        const auto key = dym_detail::foldedKey( cand, scratch );
        if( !key.empty() && strkern::lowerFoldedEquals( key, folded.lower ) )
        {
            // Separators on just one side are pure insertions or deletions, even for long keys.
            const bool oneSide = key.size() == cand.size() || key.size() == text.size();
            const auto delta = std::min<std::size_t>( dym_detail::lengthDelta( cand, text ), std::numeric_limits<int>::max() );
            return completeScore( cand, worst, FoldedExact, 0, oneSide ? std::optional{ int( delta ) } : std::nullopt );
        }
        if( worst.tier == FoldedExact ) { return {}; }
        return editOrSwap( cand, key, limit, worst );
    }
};

// Overloads have identical sort keys, so the insertion point also finds duplicates. Copy a
// projected spelling only if it earns a place, before the projection goes out of scope.
inline void insertNameRank( std::vector<NameRank>& top, std::size_t k, std::string_view cand, NameScore score )
{
    const auto pos = sortutil::lowerBound( top, score.key( cand ), {}, &NameRank::key );
    if( pos == top.end() ? top.size() == k : pos->name == cand ) { return; }
    top.insert( pos, NameRank{ std::string( cand ), score } );
    if( top.size() > k ) { top.pop_back(); }
}

// One bounded walk for single hints and edit refusals. An empty projection skips the item.
template <class Range, class NameOf>
inline std::vector<NameRank> topNameRanks( const Range& range, std::string_view typed, int maxEditDistance, std::size_t k, NameOf nameOf )
{
    if( k == 0 || maxEditDistance < 0 ) { return {}; }
    NameQuery             query( typed );
    std::vector<NameRank> top;
    top.reserve( std::min( k, range.size() ) + 1 );
    for( const auto& item : range )
    {
        const auto& projected = nameOf( item );   // keep an owning projection alive through insertion
        const std::string_view cand = projected;
        if( cand.empty() ) { continue; }
        const NameScore worst = top.size() == k ? top.back().score : NameScore{};
        const bool editBound = worst.tier == NameMatchTier::OneEdit || worst.tier == NameMatchTier::MultiEdit;
        const auto score = query.score( cand, editBound ? worst.effDist : maxEditDistance, worst );
        if( score.tier == NameMatchTier::None ) { continue; }
        insertNameRank( top, k, cand, score );
        if( k == 1 && score.tier == NameMatchTier::Exact ) { break; }
    }
    return top;
}

template <class Range, class NameOf>
inline std::string nearestNameByEditDistance( const Range& range, std::string_view typed, int maxEditDistance, NameOf nameOf )
{
    auto top = topNameRanks( range, typed, maxEditDistance, 1, nameOf );
    return top.empty() ? std::string{} : std::move( top.front().name );
}

// The nearest INDEXED FILE PATH to a typed path, by bounded edit distance over the BASENAME — empty when
// nothing in the corpus is close enough. The comparison is basename-only on purpose: a caller who got the
// directory prefix wrong asked a different question (answered by the "a path SUFFIX is enough" clause the
// callers append), while the fault this suggests over is a mistyped file NAME. The FULL path is what comes
// back, because the full path is what pastes into a retry.
//
// ONE implementation for both surfaces (H6/F11, capture-audit 2026-09-04). The MCP `cochange` refusal grew
// this first ("file not found: 'src/grap.h' (did you mean './src/graph.h'?)") and the CLI FILE-list
// selectors — --situ / --test-gate / --affected / --exercises / --cochange — had none at all, so the same
// typo got a helpful answer over MCP and a bare "file not found" from the CLI. It sits beside didYouMean()
// rather than inside either surface's refusal header for exactly the reason that header exists: a suggester
// per surface is two suggesters that drift.
inline std::string_view nearestIndexedFile( const IngestResult& ing, std::string_view typed )
{
    if( typed.empty() )
    {
        return {};   // F10: the nearest path to "" is the shortest path, which is a suggestion about nothing
    }
    constexpr int kMaxEditDistance = 3;   // same bandwidth cutoff as didYouMean
    const auto    baseName = []( std::string_view p ) -> std::string_view
    {
        const std::size_t slash = p.rfind( '/' );
        return slash == std::string_view::npos ? p : p.substr( slash + 1 );
    };

    const dym_detail::PreparedTarget target( baseName( typed ) );
    std::string_view                 best;
    int                              bestDist = kMaxEditDistance;
    for( const std::string& indexedPath : ing.files )
    {
        const int dist = target.distance( baseName( indexedPath ), bestDist );
        if( dist < bestDist || ( dist == bestDist && ( best.empty() || indexedPath < best ) ) )   // deterministic tie-break
        {
            bestDist = dist;
            best     = indexedPath;
        }
    }
    return best;
}

// The nearest indexed file to a typed path as a hint prints it: root-relative, like every p= (rootRelPath), or "" when nothing
// is close or the nearest is what was typed. `ing.files` keep the root as it was typed, so a root spelled `fix` or `/abs/fix`
// printed 'fix/src/core.c' or '/abs/fix/src/core.c', a spelling no answer row uses. Every FILE-selector hint reads this: the
// CLI clause below and the MCP `cochange` refusal (mcprefusal.h fileNotFound).
inline std::string_view nearestIndexedFileShown( const IngestResult& ing, std::string_view typed )
{
    const std::string_view best = nearestIndexedFile( ing, typed );
    const auto             file = std::ranges::find_if( ing.files, [ best ]( const std::string& f ) { return f.data() == best.data(); } );
    const std::string_view shown = file == ing.files.end() ? best : rootRelPath( ing, std::uint32_t( file - ing.files.begin() ) );
    return best.empty() || best == typed || shown == typed ? std::string_view() : shown;
}

// " (did you mean 'PATH'? a path SUFFIX is enough)" for a FILE selector that matched nothing, or "" when no
// indexed path is close. Appended by each FILE-selector verb to its OWN sentence — the sentence differs per
// verb (each explains what its argument grammar is); the suggestion does not.
inline std::string nearestIndexedFileClause( const IngestResult& ing, std::string_view typed )
{
    const std::string_view shown = nearestIndexedFileShown( ing, typed );
    return shown.empty() ? std::string() : " (did you mean '" + std::string( shown ) + "'? a path SUFFIX is enough)";
}

// The nearest indexed symbol name from a FILTERED pool — the one place the corpus is walked for a near-miss
// over symbols. didYouMean and nearestAggregateName differ only in which symbols are candidates, and writing
// that twice is the clone --quality-delta flags (159 shared tokens on the first draft of this pair).
// `keep` is a plain function pointer, not a template parameter: this is a refusal path, the pools are two,
// and one non-template definition keeps the header cheap for the ~40 translation units that include it.
inline std::string nearestSymbolNameWhere( const IngestResult& ing, std::string_view typed, bool ( *keep )( const Symbol& ) )
{
    if( typed.empty() )
    {
        return {};   // F10: the nearest name to "" is the shortest name, which is a suggestion about nothing
    }
    constexpr int kMaxEditDistance = 3;   // bandwidth cutoff: beyond this edit distance a "hint" is noise, not help
    return nearestNameByEditDistance( ing.symbols, typed, kMaxEditDistance,
                                      [ keep ]( const Symbol& s ) -> std::string_view
                                      { return keep( s ) ? std::string_view( s.name ) : std::string_view(); } );
}

// The nearest indexed STRUCT / CLASS / INTERFACE name (F13). --layout and --field-affinity refuse over a
// pool of 494 aggregates they have already loaded and offered nothing but "try --grep=<what you typed>",
// while every SYMBOL selector one keystroke away names the symbol. Same core, a different pool — which is
// exactly what nearestNameByEditDistance exists to make cheap.
inline std::string nearestAggregateName( const IngestResult& ing, std::string_view typed )
{
    const std::string best = nearestSymbolNameWhere( ing, typed, []( const Symbol& s )
                                                     {
                                                         return isStructOrNamedType( s.kind ) || s.kind == SymKind::Class
                                                             || s.kind == SymKind::Interface;
                                                     } );
    return best.empty() || best == typed ? std::string() : ( " (did you mean '" + best + "'?)" );
}

// F10/F14: an EMPTY item inside a comma-separated selector list. Two verbs met it two wrong ways — --path
// RESOLVED it (and had the suggester answer about ""), --connect and --expand DROPPED it, so a trailing
// comma, or a shell variable that expanded to nothing, silently changed the question and still exited 0. An
// empty item is not a selector: say which position is empty, and give the accepted form.
inline std::string emptyListItemMessage( std::string_view flag, std::size_t oneBasedPosition, std::string_view example )
{
    return "ripwire: " + std::string( flag ) + ": item " + std::to_string( oneBasedPosition ) + " of the comma list is empty "
           "— an empty item names no symbol, and dropping it would silently change the question you asked; "
           "remove the extra comma, or name a symbol there (e.g. " + std::string( example ) + ")";
}

// F10 (capture-audit 2026-09-04): the empty-query guard lives in nearestSymbolNameWhere above, not here —
// asked for the nearest name to "", the distance metric answers with the SHORTEST symbol in the corpus, and
// `--path=rankGraphTeleport,` printed "endpoint not found:  (did you mean 'A'?)". Guarded at the shared walk
// so every caller that can be handed an empty list item is covered, present and future.
inline std::string didYouMean( const IngestResult& ing, std::string_view name )
{
    return nearestSymbolNameWhere( ing, name, []( const Symbol& s ) { return s.kind != SymKind::Section; } );
}

// appends " (did you mean 'Y'?)" to a "not found"-style stderr message when a plausible nearest name
// exists, else returns the message unchanged — ONE shared call site so every SYM-taking verb's error
// gets the same suggestion behaviour instead of each verb growing its own ad hoc hint.
inline std::string withDidYouMean( const IngestResult& ing, std::string_view name, std::string msg )
{
    const std::string near = didYouMean( ing, name );
    if( !near.empty() && near != name )
    {
        msg += " (did you mean '" + near + "'?)";
    }
    return msg;
}

}   // namespace rw
