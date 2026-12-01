#pragma once
// usestext.h — the <tm> rows: the TEXT MENTIONS of a --uses selector's name, span-tiered, never a use.
//
// THE GAP IT CLOSES (arXiv:2608.13568, Aug 2026; finding 3 of the 2026-11-29 literature scan). A semantic
// reference index serves resolved edges and excludes comments and strings BY DESIGN, so a rename driven from
// one leaves every prose mention of the old name behind. The paper measured that on a language server — grep
// pass@1 1.00 / site-recall 1.000 against a location-only LSP's 0.67 / 0.930 — and named the residual miss in
// words: it is a comment. --uses had exactly that shape. It served role=call|macro|read|write|import|extends|
// type|value and nothing else, while --grep already classified every hit into code / comment / string spans,
// disclosed suppressed_comment= / suppressed_string=, and offered grep-in=any. The two halves of the answer a
// rename needs lived in two verbs, and the half --uses served was the half that cannot see a comment.
//
// WHAT A <tm> ROW IS, AND IS NOT. The name sits inside a COMMENT or a STRING span at that line. That is a fact
// of the text, proven by the same tree-sitter span pass --grep's tiers run (spanTiersOfFiles / spanTierAt) and
// named in --grep's own vocabulary, so a reader who knows grep-in= does not learn a second spelling. It is NOT
// a use: no edge was resolved, nothing is called, read or written there, and the row may not be read as one.
// Hence a row is its own element — never a <u>, never a role=, never inside count= — and tier= rides every row
// so a row read without its legend (a columnar answer, a graded packet) still says what it is. The <unres> and
// defines= precedent: a pointer, not a reach claim.
//
// WHICH MENTIONS. A bare-identifier selector only (notFoundTextTerm — the same guard the not-found text
// evidence uses: a qualified spelling's trailing name is not the name the reader typed). One whole-word
// literal scan of every indexed file, tested on the bytes already read (grepCollectEach wordBounded), so a
// mention costs no second pass. Of its hits:
//   * a CODE-tier hit is dropped — resolved or not, it is the graph's half of the answer, and a text tier that
//     claimed it would be asserting a use nobody proved;
//   * a hit on a line a <u> row already names is dropped — the answer says that line once, as the use it is;
//   * an UNCLASSIFIED hit (past the span pass's budget, or no grammar, or a degraded parse) is neither served
//     nor denied: it is counted into tm_unproven=, because a tier byte the parser never wrote is no evidence
//     either way. Grep's own rule read in the other direction — there an unclassified hit is never suppressed,
//     here it is never CLAIMED.
// One row per line: a line naming the symbol twice in one comment is one mention. Order is the collection's
// own (file tier, then path, then line) — the order --grep serves, deterministic by construction.
//
// PRESENT-ONLY, AND WHY. There is no flag. An answer with no text mention carries no attribute, no row and no
// legend clause, so it is byte-identical to the pre-tier verb; an answer that has one carries the mention the
// question asked for. The alternative — an opt-in flag — reproduces the defect the paper measured: the agent
// that renamed from --uses and shipped a stale comment would have had to already know that comments were
// missing in order to ask for them. A tier nobody asks for answers nobody.
//
// CAPPED AND COUNTED. kUsesTextRowCap rows; past it shown_tm= says how many printed, tm_capped="1" that the
// rest are cut, and tm_next= is the one call that lists every one — the exhaustive grep view this tier is a
// window onto. text_mentions= is always the whole count, never the window's size; the root's counts_floor="1"
// already governs it, and tm_unproven= names this tier's own reason it can be short.
#include "darkflags.h"       // wholeWordAt — the word boundary grepCollectEach's wordBounded tests with
#include "ingest.h"          // SpanTier / SpanTierBatch / spanTiersOfFiles / spanTierAt / diskPath / fileParseDegraded
#include "model.h"
#include "nextverb.h"        // nextFlag — tm_next= pastes as argv elements
#include "notfoundtext.h"    // notFoundTextTerm — the bare-identifier guard, shared with the not-found text evidence
#include "search.h"          // grepCollectEach / GrepRawHit / the span-pass budgets
#include "serialize.h"       // escapeXml
#include "valuerefs.h"       // VrRender / vrPath — the row path spelling every uses-side row uses

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace rw
{

inline constexpr std::size_t kUsesTextRowCap = 16;   // <tm> rows per answer; tm_next= lists every mention

// One served text mention: where it is, and which span tier proved it.
struct UsesTextMention
{
    std::uint32_t fileId = 0;
    std::uint32_t line   = 0;
    SpanTier      tier   = SpanTier::Comment;   // Comment or String — Code is never a text mention
};

// A line a <u> row of this answer already names, so the text tier does not say it twice.
struct UsesTextClaimed
{
    std::uint32_t fileId = 0;
    std::uint32_t line   = 0;
};

// Everything the emitters must disclose about one text-tier pass, and nothing they can infer.
struct UsesTextFacts
{
    std::vector<UsesTextMention> rows;            // the served window — at most kUsesTextRowCap, in collection order
    std::uint32_t                total    = 0;    // text_mentions=: every kept mention (rows is a prefix of it)
    std::uint32_t                unproven = 0;    // tm_unproven=: hits the span pass never classified
    bool                         capped   = false;
    std::string                  term;            // the whole-word name scanned — tm_next= pastes it

    // Is there anything a reader must be told? The emitters gate the attributes, the rows AND the legend prose on
    // this one predicate, so an answer that found nothing stays byte-identical to the pre-tier verb.
    [[nodiscard]] bool armed() const noexcept { return total > 0; }
};

// The hit files in the collection's own (tier-then-path) order — one file's hits are contiguous — and the bounded
// PREFIX of them the span pass will read, as disk paths. The budgets are the span pass's own FIXED constants, spent
// exactly as grepApplySpanTiers spends them: a budget derived from the row cap would make WHICH mentions are
// classified depend on how many are printed, and each page a view onto a differently classified document.
struct UsesTextTierPlan
{
    std::vector<std::uint32_t> hitFileIds;   // every hit file, in collection order
    std::vector<std::string>   tierPaths;    // the prefix of them under both budgets, same order
};
inline UsesTextTierPlan usesTextTierPlan( const IngestResult& ing, std::span<const GrepRawHit> raw )
{
    UsesTextTierPlan plan;
    for( const GrepRawHit& r : raw )
    {
        if( plan.hitFileIds.empty() || plan.hitFileIds.back() != r.fileId )
        {
            plan.hitFileIds.push_back( r.fileId );
        }
    }
    std::uint64_t plannedBytes = 0;
    for( const std::uint32_t fileId : plan.hitFileIds )
    {
        if( plan.tierPaths.size() >= kGrepTierFileBudget )
        {
            break;
        }
        std::error_code      ec;
        const std::uintmax_t size  = std::filesystem::file_size( diskPath( ing, fileId ), ec );
        const std::uint64_t  bytes = ec ? std::uint64_t( 0 ) : std::uint64_t( size );
        if( plannedBytes + bytes > kGrepTierByteBudget )
        {
            break;
        }
        plannedBytes += bytes;
        plan.tierPaths.push_back( diskPath( ing, fileId ) );
    }
    return plan;
}

// The claimed (file, line) pairs as one sorted key each, so "is this line already a use" is a binary search rather
// than a scan of every site per mention — a 1,279-site symbol in a prose-heavy corpus is exactly where an inner loop
// over the sites would show up as a super-linear walk.
inline std::vector<std::uint64_t> usesTextClaimedKeys( std::span<const UsesTextClaimed> claimed )
{
    std::vector<std::uint64_t> keys;
    keys.reserve( claimed.size() );
    for( const UsesTextClaimed& c : claimed )
    {
        keys.push_back( ( std::uint64_t( c.fileId ) << 32 ) | std::uint64_t( c.line ) );
    }
    std::sort( keys.begin(), keys.end() );
    return keys;
}

// The whole-word literal scan of `term` over every indexed file, kept to its comment and string spans, minus the
// lines `claimed` already names. `claimed` is the answer's WHOLE use-site set, never one page of it: a tier whose
// membership depended on the page window would make each page a view onto a differently filtered document.
inline UsesTextFacts collectUsesTextMentions( const IngestResult& ing, std::string_view sym, std::span<const UsesTextClaimed> claimed )
{
    UsesTextFacts facts;
    const std::string_view term = notFoundTextTerm( sym );
    if( term.empty() || ing.files.empty() )
    {
        return facts;   // a qualified spelling, a path or an @FILE:LINE seed seeks no text
    }
    facts.term                              = std::string( term );
    const std::string                 pat   = facts.term;
    const char                        word  = 1;
    const std::vector<GrepCollection> got   = grepCollectEach( ing, std::span<const std::string>( &pat, 1 ), /*regex=*/false, /*noPrefilter=*/false,
                                                               kGrepScanStackBytes, std::span<const char>( &word, 1 ) );
    const GrepCollection&             found = got[ 0 ];
    if( found.raw.empty() )
    {
        return facts;
    }

    const UsesTextTierPlan plan  = usesTextTierPlan( ing, found.raw );
    const SpanTierBatch    batch = spanTiersOfFiles( std::span<const std::string>( plan.tierPaths ) );

    // fileId -> index into the parsed batch; UINT32_MAX means past a budget, i.e. UNCLASSIFIED
    std::vector<std::uint32_t> batchIndexOf( ing.files.size(), UINT32_MAX );
    for( std::size_t i = 0; i < plan.tierPaths.size(); ++i )
    {
        batchIndexOf[ plan.hitFileIds[ i ] ] = std::uint32_t( i );
    }
    const std::vector<std::uint64_t> claimedKeys = usesTextClaimedKeys( claimed );

    std::uint32_t lastFile = UINT32_MAX;
    std::uint32_t lastLine = 0;
    for( const GrepRawHit& r : found.raw )
    {
        const std::uint32_t index = batchIndexOf[ r.fileId ];
        if( index == UINT32_MAX || !batch.perFile[ index ].isParsed || fileParseDegraded( ing, r.fileId ) )
        {
            ++facts.unproven;   // the tier byte was never written: neither served nor denied
            continue;
        }
        const SpanTier tier = spanTierAt( batch.perFile[ index ], r.byteOffset );
        if( tier != SpanTier::Comment && tier != SpanTier::String )
        {
            continue;   // a code-tier hit is the graph's half of the answer, resolved or not
        }
        if( r.fileId == lastFile && r.line == lastLine )
        {
            continue;   // one row per line: a line naming it twice is one mention
        }
        const std::uint64_t key = ( std::uint64_t( r.fileId ) << 32 ) | std::uint64_t( r.line );
        if( std::binary_search( claimedKeys.begin(), claimedKeys.end(), key ) )
        {
            continue;   // the answer names that line once, as the use it is
        }
        lastFile = r.fileId;
        lastLine = r.line;
        ++facts.total;
        if( facts.rows.size() < kUsesTextRowCap )
        {
            facts.rows.push_back( UsesTextMention{ r.fileId, r.line, tier } );
        }
    }
    facts.capped = facts.total > facts.rows.size();
    return facts;
}

// tier= as --grep names it. Code never reaches a row, so the two spellings here are the whole vocabulary.
inline const char* usesTextTierName( SpanTier tier ) noexcept
{
    return tier == SpanTier::String ? "string" : "comment";
}

// The root attributes: present-only, so an unarmed pass adds nothing at all.
inline std::string usesTextAttrXml( const UsesTextFacts& facts )
{
    if( !facts.armed() )
    {
        return {};
    }
    std::string attrs = " text_mentions=\"" + std::to_string( facts.total ) + "\"";
    if( facts.unproven > 0 )
    {
        attrs += " tm_unproven=\"" + std::to_string( facts.unproven ) + "\"";
    }
    if( facts.capped )
    {
        std::vector<char> esc;
        attrs += " shown_tm=\"" + std::to_string( facts.rows.size() ) + "\" tm_capped=\"1\" tm_next=\""
               + std::string( escapeXml( nextFlag( "--grep=", facts.term ) + " --grep-in=any", esc ) ) + "\"";
    }
    return attrs;
}

// The rows, after every <u> row of the page. Each carries tier= so a row read alone still says it is text.
inline std::string usesTextRowsXml( const IngestResult& ing, const UsesTextFacts& facts, const VrRender& render )
{
    std::string       out;
    std::vector<char> esc;
    for( const UsesTextMention& m : facts.rows )
    {
        out += "<tm tier=\"" + std::string( usesTextTierName( m.tier ) ) + "\" p=\""
             + std::string( escapeXml( vrPath( ing, m.fileId, render ), esc ) ) + ":" + std::to_string( m.line ) + "\"/>";
    }
    return out;
}

// What a <tm> row and text_mentions= MEAN, emitted exactly when they ride. The cut and unproven clauses follow
// the same rule: a definition is in the document only when the thing it defines is.
inline constexpr const char* kUsesTextLegend =
    "<tm tier=\"comment\"|\"string\" p=FILE:LINE/>: of='s name sits in a COMMENT or STRING span there, classified by the grep "
    "verb's own span pass and named in its vocabulary. Text, not a use: no edge was resolved, so a <tm> is in no role= and no "
    "count=. After the <u> rows, in grep's order, one per line, never a line a <u> row names. text_mentions=N: N such lines. ";
inline constexpr const char* kUsesTextCutLegend =
    "shown_tm=N: the <tm> rows printed, tm_capped=\"1\" the rest cut; tm_next= lists every mention. ";
inline constexpr const char* kUsesTextUnprovenLegend =
    "tm_unproven=N: N sites the span pass never classified (its budget, no grammar, a degraded parse): neither served nor denied. ";

inline std::string usesTextLegend( const UsesTextFacts& facts )
{
    if( !facts.armed() )
    {
        return {};
    }
    return std::string( kUsesTextLegend ) + ( facts.capped ? kUsesTextCutLegend : "" ) + ( facts.unproven > 0 ? kUsesTextUnprovenLegend : "" );
}

}   // namespace rw
