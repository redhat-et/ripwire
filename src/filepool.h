#pragma once

// filepool.h — r5 EXPERIMENT (pre-registered: bench/locbench/results/r5_pooling/PREREG.md): file-level
// evidence POOLING on the routed --for lens. INERT unless RIPWIRE_POOL="<K>,<blend*100>" parses to
// values in range — the default binary is byte-identical with the env unset.
//
// Mechanism (why this is NOT the rejected siblift). siblift PICKED A NEIGHBOUR and moved it, and its
// post-mortem found the chooser was the weak link: "score-adjacent is not gold-adjacent". This
// candidate chooses nothing. A file's rank today is set by its single best symbol — a max-pool, which
// cannot tell ONE STRONG HIT from FIVE MODERATE ONES. Multi-file gold sets are predicted to be the
// second kind (django/forms/{fields,forms,renderers}.py). Pooling re-summarises every file in the
// corpus by the same rule, so there is no neighbour selection that can be wrong.
//
// The ladder only ever RAISES: placement is max( slot, existing ), so a file already ranked above its
// slot is untouched and #1 is never displaced. That monotonicity is what bounds the blast radius of a
// wrong pooled score to "a file appears earlier than it deserves", never "a correct file is pushed
// down by a competitor's boost".

#include "infra/emit.h"   // rw::emitTo — a rejected RIPWIRE_FILE_PRIOR_MINTASK is config feedback, reported in every build flavour
#include "model.h"
#include "mention.h"   // kMentionTopGapStep / kMentionMaxSymbolsPerFile — the ONE slot-ladder vocabulary
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace rw
{

inline constexpr std::size_t kPoolMaxTopK    = 32;   // env values outside range mean OFF, never a clamp-and-guess
inline constexpr std::size_t kPoolLiftFiles  = 10;   // FIXED, not a grid axis: the @10 window is what this targets

// parse "<topK>,<blendPercent>" — returns (0,0) = off for anything malformed or out of range.
// blend==0 is LEGAL and is the identity control the PREREG requires: it must reproduce baseline exactly.
// The grammar itself is mention.h's parseCappedCsvPair (2026-09-10 lift-disclosure round: this function's
// old inline loop was one of three near-identical copies — siblift.h/expand.h are the other two — folded
// into one shared parser after --quality-delta's duplication kind flagged them as a clone).
inline std::pair<std::size_t, std::size_t> filePoolParams()
{
    const char* env = std::getenv( "RIPWIRE_POOL" );
    if( !env )
    {
        return { 0, 0 };
    }
    const auto [ topK, blend ] = parseCappedCsvPair( std::string_view( env ), kPoolMaxTopK, 100 );
    if( topK == 0 ) { return { 0, 0 }; }
    return { topK, blend };
}

// Apply pooling to lensRank (size == ing.symbols.size()). Returns true if anything moved.
inline bool applyFilePooling( const IngestResult& ing, std::vector<float>& lensRank, std::size_t topK, std::size_t blendPct )
{
    if( topK == 0 || lensRank.size() != ing.symbols.size() || lensRank.empty() )
    {
        return false;
    }

    // Gather each file's POSITIVE symbol scores. A non-positive symbol contributes nothing and a file
    // with no positive symbol is never placed — the one part of siblift not implicated in its failure.
    const std::size_t                 F = ing.files.size();
    std::vector<std::vector<float>>   perFile( F );
    for( std::size_t i = 0; i < lensRank.size(); ++i )
    {
        if( lensRank[i] > 0.f )
        {
            perFile[ ing.symbols[i].fileId ].push_back( lensRank[i] );
        }
    }

    std::vector<float> fileBest( F, 0.f );   // today's max-pool
    std::vector<float> pooled  ( F, 0.f );   // sum of the top-K
    float              bestMax = 0.f, bestPooled = 0.f;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        std::vector<float>& v = perFile[f];
        if( v.empty() )
        {
            continue;
        }
        std::sort( v.begin(), v.end(), std::greater<float>() );
        fileBest[f] = v[0];
        const std::size_t take = std::min( topK, v.size() );
        // pooled is the outer F-sized vector; v is perFile[f], one element's own allocation — never the
        // same storage. The "nothing to do" case (v empty) already returned above via `continue`.
        ASSUME_NO_ALIAS_BUF( pooled, v );
        for( std::size_t k = 0; k < take; ++k )
        {
            pooled[f] += v[k];
        }
        bestMax    = std::max( bestMax,    fileBest[f] );
        bestPooled = std::max( bestPooled, pooled[f] );
    }
    if( bestMax <= 0.f || bestPooled <= 0.f )
    {
        return false;
    }

    // Put the pooled score on the SAME SCALE as the max-pool before blending, so blend is a pure
    // interpolation between two comparable rankings and not a silent change of units.
    const float scale = bestMax / bestPooled;
    const float blend = float( blendPct ) / 100.0f;

    std::vector<std::uint32_t> order;
    std::vector<float>         effective( F, 0.f );
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( fileBest[f] <= 0.f )
        {
            continue;
        }
        effective[f] = ( 1.0f - blend ) * fileBest[f] + blend * ( pooled[f] * scale );
        order.push_back( f );
    }
    if( order.empty() )
    {
        return false;
    }
    // Baseline order (today's max-pool) and pooled order, so a file can be placed ONLY IF pooling
    // PROMOTES it. This is what makes blend=0 a true identity: with blend=0 the two orders are equal,
    // nothing is promoted, and the binary is byte-identical to baseline — which the PREREG requires as
    // the harness's own control. It also bounds the mechanism to the files the hypothesis is about
    // (under-ranked by max-pool), instead of re-slotting the whole top of the list.
    std::vector<std::uint32_t> baseOrder = order;
    std::sort( baseOrder.begin(), baseOrder.end(), [ & ]( const std::uint32_t a, const std::uint32_t b )
               { return fileBest[a] != fileBest[b] ? fileBest[a] > fileBest[b] : a < b; } );
    std::vector<std::size_t> baseRank( F, ~std::size_t( 0 ) );
    for( std::size_t i = 0; i < baseOrder.size(); ++i )
    {
        baseRank[ baseOrder[i] ] = i;
    }

    std::sort( order.begin(), order.end(), [ & ]( const std::uint32_t a, const std::uint32_t b )
               { return effective[a] != effective[b] ? effective[a] > effective[b] : a < b; } );

    // Slot ladder, mention-boost vocabulary: the i-th pooled file's top symbols land at
    // top*(1 - step*(i+1)), strictly below #1. max() keeps anything already scored higher in place, so
    // this is monotone non-decreasing on every symbol it touches.
    const float topScore = fileBest[ baseOrder[0] ];
    bool        moved    = false;
    const std::size_t nLift = std::min( kPoolLiftFiles, order.size() );
    for( std::size_t i = 0; i < nLift; ++i )
    {
        if( baseRank[ order[i] ] <= i )
        {
            continue;   // pooling did not promote this file — leave it exactly where the baseline put it
        }
        const float slot = topScore * ( 1.0f - kMentionTopGapStep * float( i + 1 ) );
        if( slot <= 0.f )
        {
            break;
        }
        std::vector<std::pair<float, NodeId>> symbols;
        for( std::size_t k = 0; k < ing.symbols.size(); ++k )
        {
            if( ing.symbols[k].fileId == order[i] && lensRank[k] > 0.f )
            {
                symbols.emplace_back( lensRank[k], NodeId( k ) );
            }
        }
        std::sort( symbols.begin(), symbols.end(), []( const auto& a, const auto& b )
                   { return a.first != b.first ? a.first > b.first : a.second < b.second; } );
        for( std::size_t k = 0; k < symbols.size() && k < kMentionMaxSymbolsPerFile; ++k )
        {
            if( slot > lensRank[ symbols[k].second ] )
            {
                lensRank[ symbols[k].second ] = slot;
                moved = true;
            }
        }
    }
    return moved;
}

// ── sprint073 FILE-EVIDENCE PRIOR (default ON, conceptual route only) ────────────────────────────────────────
// A file's place in a --for ranking is set by its single best symbol row (a max-pool): one sharp lexical
// hit outranks a file holding ten moderate ones. This adds a BOUNDED file-level prior to every leading
// row instead of re-slotting files:
//
//   pooled(f) = sum of f's top-M row scores among the leading kFilePriorWindow rows
//   row      += pct% x topScore x pooled(f) / max_f pooled
//
// Why this is not r5 above (rejected): r5 forced whole files onto a slot ladder and moved a file only when
// the pooled ORDER promoted it. This is additive and smooth — a row can gain at most pct% of the top
// score, so a row leading by more than that margin is never overtaken, and rows of ONE file keep their
// relative order exactly (they all gain the same amount). Rows outside the window gain nothing and every
// row inside gains something, so the window's membership is unchanged; only its internal order moves.
//
// Scope: the subtoken+body (conceptual / issue-prose) route only. The name-exact route answers "where is
// THIS symbol" and its #1 must stay the named symbol whatever file it lives in. Language-neutral: reads
// nothing but scores and file ids. Ranking-side only — no extraction or cache-key change.
// RIPWIRE_FILE_PRIOR="<M>,<pct>" overrides the two constants (ablation / tuning); RIPWIRE_NO_FILE_PRIOR=1
// turns it off (byte-identical to the pre-prior binary).
//
// Minimum task length: a task shorter than kFilePriorMinTaskBytes is a query an agent typed, not a pasted issue, and the
// prior does not run on it (filePriorTaskLongEnough), so a short query keeps the answer it had before the prior existed.
// Pooling a file's rows is evidence only when the task names several things a file might hold; two or three words do
// not. RIPWIRE_FILE_PRIOR_MINTASK=<bytes> overrides it (0 = every length); a malformed value is reported and the
// default holds. Same 120-byte line as the row signal's minChars (forrowsignal.h), measured on the same text: the task after
// querytemplate's strip (verbs_for.h), so an issue that is mostly checklist boilerplate counts as short. On LocBench's 560
// issues it changes 26 rankings: file@10 and module@10 unchanged, fn@10 +1 issue net, file@1 -4 issues net (sprint073 round 2).
inline constexpr std::size_t kFilePriorWindow = 200;   // leading rows that count as evidence; the tail is noise
inline constexpr std::size_t kFilePriorTopM   = 10;    // rows pooled per file — caps what sheer file size can earn
inline constexpr std::size_t kFilePriorPct    = 15;    // the bound: max gain as a percentage of the top score

inline std::pair<std::size_t, std::size_t> filePriorParams()
{
    if( std::getenv( "RIPWIRE_NO_FILE_PRIOR" ) )
    {
        return { 0, 0 };
    }
    if( const char* env = std::getenv( "RIPWIRE_FILE_PRIOR" ) )
    {
        return parseCappedCsvPair( std::string_view( env ), kPoolMaxTopK, 100 );   // malformed / out of range = OFF
    }
    return { kFilePriorTopM, kFilePriorPct };
}

inline constexpr std::size_t kFilePriorMinTaskBytes = 120;
inline constexpr std::size_t kFilePriorMaxMinTask   = 100000;

inline bool filePriorTaskLongEnough( std::string_view task )
{
    const char* const env = std::getenv( "RIPWIRE_FILE_PRIOR_MINTASK" );
    std::size_t       min = kFilePriorMinTaskBytes;
    if( env )
    {
        const std::string_view v( env );
        std::size_t            parsed = 0;
        const auto [ end, ec ]        = std::from_chars( v.data(), v.data() + v.size(), parsed );
        if( !v.empty() && ec == std::errc{} && end == v.data() + v.size() && parsed <= kFilePriorMaxMinTask )
        {
            min = parsed;
        }
        else
        {
            rw::emitTo( stderr, "ripwire: RIPWIRE_FILE_PRIOR_MINTASK is set but malformed or out of range (want <bytes 0-{}>) — the built-in {} is used\n",
                        kFilePriorMaxMinTask, kFilePriorMinTaskBytes );
        }
    }
    return task.size() >= min;
}

// Returns true if any score changed. Deterministic: the pool is summed in (score desc, id asc) order.
inline bool applyFileEvidencePrior( const IngestResult& ing, std::vector<float>& lensRank, std::size_t topM, std::size_t pct )
{
    if( topM == 0 || pct == 0 || lensRank.size() != ing.symbols.size() )
    {
        return false;
    }
    std::vector<std::uint32_t> lead;
    for( std::uint32_t i = 0; i < lensRank.size(); ++i )
    {
        if( lensRank[i] > 0.f )
        {
            lead.push_back( i );
        }
    }
    if( lead.size() < 2 )
    {
        return false;
    }
    const std::size_t keep = std::min( kFilePriorWindow, lead.size() );
    std::partial_sort( lead.begin(), lead.begin() + std::ptrdiff_t( keep ), lead.end(), [ & ]( const std::uint32_t a, const std::uint32_t b )
                       { return lensRank[a] != lensRank[b] ? lensRank[a] > lensRank[b] : a < b; } );
    lead.resize( keep );

    std::vector<float>         pooled( ing.files.size(), 0.f );
    std::vector<std::uint32_t> taken ( ing.files.size(), 0 );
    float                      norm = 0.f;
    for( const std::uint32_t id : lead )
    {
        const std::uint32_t f = ing.symbols[id].fileId;
        if( taken[f] < topM )
        {
            pooled[f] += lensRank[id];
            ++taken[f];
            norm = std::max( norm, pooled[f] );
        }
    }
    if( norm <= 0.f )
    {
        return false;
    }
    const float unit = ( float( pct ) / 100.0f ) * lensRank[ lead[0] ] / norm;
    for( const std::uint32_t id : lead )
    {
        lensRank[id] += unit * pooled[ ing.symbols[id].fileId ];
    }
    return true;
}

} // namespace rw
