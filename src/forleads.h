#pragma once
// forleads.h — PAGE1-LEADS (XF-COMPLETE #1): page 1 names the cause-K leads, in a <lead> block right after <act>.
//
// THE CAUSE. <syms> is cause K's answer (forfilesyms.h, "right file, wrong symbol"): it names definitions of the
// files the answer SHOWS that the answer itself never names, one <y p="file:line" n="Owner.name"> row each. It is
// computed FROM THE BYTES THE RUN EMITTED, so it can only be written last — and last is past the page cut, so an
// agent reading page 1 never sees it. Measured by the cross-file survey (2026-11-28): of 78 partial or wrong
// cross-file rows, leads appended at the END and so deferred is the largest single cause, and <syms> rows carry
// the gold in axum-04, cpython-05, angular-05 and angular-15 outright.
//
// A DIGEST, NOT A MOVE — AND THE FIRST ATTEMPT PROVED WHY. #852 tried LIFTING the block to the front, on the
// reasoning that moving a run of bytes adds none and so owes no reprice. That is false: the charge model is
// MIXED-RATE PER SECTION, so relocating a block across a section boundary changes what it is charged at even
// though the document's byte count is identical. estchargecheck #11 named it — "a header splice is outside the
// sum" — with the fold and auto-bodies sections mischarged in the same run. Nine gates failed on that lane, among
// them the token-charge identity and forsigxcheck (S6b) budget idempotence, which are contracts about the answer
// rather than pins on its shape. Both forms of a move are ruled out: conditional on the page decision breaks
// forpagescheck (P2)/(P11), because a page must be a window onto ONE document; unconditional breaks the charging.
//
// So this ADDS bytes and PAYS for them. The document gains a block, nothing is relocated, every section keeps the
// rate it was charged at, and the added markup is re-priced through the render's own ledger by the helper SIGX
// uses (forsigx.h repriceAddedMarkup). Paged and unpaged answers agree, because the block is added before paging
// and so appears in both.
//
// THE ROWS REUSE <t p= sym=>, DELIBERATELY. That row form is already defined on page 1 — the default legend says
// "sigs/tail rows are lines: 'P SYMS' is <t p=P sym=SYMS/>" — so the digest needs no new attribute and no new
// verb-dialect registrations. (A new attribute costs 19 of those.) Only the <lead> block itself is new, and it
// carries one short glued clause, by the house convention foranswerfirst.h declaredBlock.
//
// WHAT IT COSTS, MEASURED BEFORE IT WAS WRITTEN (ripwire, the 6-row case): the rows are 320 B as XML. They are NOT
// line-encoded: forrowlines.h:488 encodes only "sigs" and "tail", so a <lead> block keeps the element form. With
// the clause and tags that is about 430 B. forrankordercheck arm (3) is the budget this has to fit — it caught
// BOTH #852 and #851 on the same query — and kLeadDigestRows exists so the row count can be cut to fit it rather
// than the arm relaxed. Arm (3) measures total minus past-target rows, not page-1 bytes, so the fit is MEASURED
// by the gate, never asserted here.
//
// <syms> ITSELF IS UNTOUCHED, and that is the point of the word digest: the full block keeps its rules, its caps
// and its by= attribution later in the answer. This block is a pointer to it.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "foranswerfirst.h"
#include "forleadsswitch.h"
#include "serialize.h"   // kBytesPerTokenDefault — the rate estchargecheck's identity uses

namespace rw::leads
{

// The digest's row cap, MEASURED — not a tuning knob, and not arm (3)'s bound as first assumed.
//
// Two budgets apply and the tighter one is not the obvious one. forrankordercheck arm (3) bounds page-1
// additions and caught both #852 and #851, so it was priced first: at SIX rows the digest is 333 B and arm (3)
// still PASSES. What binds instead is foranswerfirst.h's guard, which guarantees that tail row kGuardTailRows
// still ends inside the page stop. The digest sits before <tail>, so every row shifts that end later, linearly
// at about 47 B per row on this corpus:
//
//     rows   tail row 24 ends at   foranswerfirstcheck (G1)
//      2            11,921          PASS   (the stop is 12,000)
//      3            11,970          PASS
//      4            12,020          FAIL
//      6            12,110          FAIL
//
// So THREE. The guard's guarantee is the constraint and it is not relaxed to fit the digest: the cap comes down
// instead, which is the house rule for a cap (a blow-up guard, never tuned to make room for a new default).
//
// This is also why the insert stays AFTER the permutation. Moving it before, so the guard would see the bytes
// while choosing promotions, was measured and is WRONG: (G1) still reported row 24 at 12,110, and estchargecheck
// and forsigxcheck (S6b) both broke again — the charge identity needs the later position. A cap that fits is the
// honest answer; teaching the guard to budget for the digest would be a change to the guard, not to this lane.
//
// A better version of this would take the rows that FIT rather than a fixed three, by asking the guard for its
// remaining headroom. That needs a reader of the floor the guard computed, which does not exist yet; three is
// measured and safe on this corpus, and a corpus whose rows are longer could still push row 24 out.
inline constexpr std::size_t kLeadDigestRows = 3;

// One short clause, glued in front of <lead> so declaredBlock pairs them. It defines the BLOCK, not its
// attributes: p= and sym= are already defined for <t> rows on page 1, which is why the digest uses that form.
inline constexpr std::string_view kLeadLegend =
    // NO ANGLE-BRACKETED ELEMENT NAMES IN THIS CLAUSE. Writing "<syms>" here puts an element-shaped string into a
    // COMMENT, and anything matching elements by text then matches the comment first: a plain `<syms\b.*?</syms>`
    // scan read 15,600 B instead of the block's 438, because it started inside this clause. Caught by this lane's
    // own gate arm (L3). Same family as the `]]>`-in-a-directory-name fixture — the answer must not contain
    // strings that look like its own markup. So the block is named WITHOUT brackets throughout.
    "<!-- lead: the cause-K leads the syms block names in full later — definitions of the shown files this answer "
    "does not name, as t p= sym= pointer rows. A pointer, not a reach claim; the syms block keeps the rules and "
    "the by= that chose them. -->";

// Write the lead digest into `doc`, a finished answer-first --for answer, before paging. Returns whether it did.
inline bool insertLeadDigest( std::string& doc, const ForAnswerLedger* = nullptr )
{
    if( !leadsOn() ) { return false; }
    const std::size_t pricedBytes = doc.size();
    const std::string_view view = doc;
    if( !view.starts_with( "<ctx" ) ) { return false; }
    const std::optional<answerfirst::RootBody> rb = answerfirst::rootBody( view );
    if( !rb ) { return false; }

    const std::vector<answerfirst::Block> blocks = answerfirst::topLevelBlocks( view, rb->openEnd + 1, rb->closeAt );
    // the anchor: the end of <act>, else of <sigs> — the anchor the act line itself uses (foractline.h)
    std::size_t anchor = std::string_view::npos;
    std::size_t symsAt = blocks.size();
    for( std::size_t i = 0; i < blocks.size(); ++i )
    {
        if( blocks[ i ].comment ) { continue; }
        if( blocks[ i ].name == "act" ) { anchor = blocks[ i ].end; }
        else if( blocks[ i ].name == "sigs" && anchor == std::string_view::npos ) { anchor = blocks[ i ].end; }
        else if( blocks[ i ].name == "syms" ) { symsAt = i; }
    }
    if( anchor == std::string_view::npos || symsAt == blocks.size() ) { return false; }

    // the <y p= n=> rows of <syms>, read as data: p= and n= only, which is what a pointer row carries
    const std::string_view syms = view.substr( blocks[ symsAt ].begin, blocks[ symsAt ].end - blocks[ symsAt ].begin );
    std::string rows;
    std::size_t taken = 0;
    for( std::size_t at = syms.find( "<y " ); at != std::string_view::npos && taken < kLeadDigestRows; at = syms.find( "<y ", at + 1 ) )
    {
        const auto attr = [ & ]( std::string_view key ) -> std::string_view
        {
            const std::size_t k = syms.find( key, at );
            if( k == std::string_view::npos || k > syms.find( "/>", at ) ) { return {}; }
            const std::size_t b = k + key.size();
            const std::size_t e = syms.find( '"', b );
            return e == std::string_view::npos ? std::string_view() : syms.substr( b, e - b );
        };
        const std::string_view p = attr( " p=\"" );
        const std::string_view n = attr( " n=\"" );
        if( p.empty() || n.empty() ) { continue; }
        rows += "<t p=\"";
        rows.append( p );
        rows += "\" sym=\"";
        rows.append( n );
        rows += "\"/>";
        ++taken;
    }
    if( taken == 0 ) { return false; }

    // No attribute on <lead> itself: a rows= count would be a NEW attribute, and the comment above claims the
    // digest adds none. The count is derivable by counting the rows, so claiming it would cost 19 verb-dialect
    // registrations to say something the block already says.
    std::string block( kLeadLegend );
    block += "<lead>";
    block += rows;
    block += "</lead>";
    doc.insert( anchor, block );
    // CHARGE THE ADDED BYTES AT THE HOUSE RATE, by ADDING — not by scaling, and not through the ledger.
    //
    // Two wrong ways were measured first. (1) The ledger path (repriceAddedMarkup with a priced ledger)
    // RECOMPUTES the root from ledger->markupBytes, which SIGX never advances because it takes a const ledger and
    // is correct only as the last repricer; running after SIGX and recomputing erased SIGX's own reprice, and
    // forsigxcheck (S7) read "est_tokens 10231 -> 10231 for 325 added markup bytes". (2) The incremental path
    // SCALES est_tokens by the total-byte ratio — it is a reprice-after-CUT helper — so growing a document
    // over-charges non-linearly: estchargecheck #11 read est 7730 against an expected 7717, over by 13 tokens.
    //
    // The identity that gate checks is est_tokens == round( bytes / 2.50 ), so the correct adjustment is to ADD
    // round( added / kBytesPerTokenDefault ). It is also positional: the same block in the tail region measured
    // 7730 against an expected 7985, under by 255, while here it is within 13 — the charge model accounts the
    // header splice separately, so this block belongs where it is and nowhere else.
    if( const std::size_t k = doc.find( " est_tokens=\"" ); k != std::string::npos && k < rb->openEnd + block.size() )
    {
        const std::size_t b = k + 13;
        const std::size_t e = doc.find( '"', b );
        if( e != std::string::npos )
        {
            std::uint64_t est = 0;
            for( std::size_t i = b; i < e; ++i )
            {
                if( doc[ i ] < '0' || doc[ i ] > '9' ) { est = 0; break; }
                est = est * 10 + std::uint64_t( doc[ i ] - '0' );
            }
            if( est > 0 )
            {
                const std::uint64_t add = std::uint64_t( double( block.size() ) / rw::kBytesPerTokenDefault + 0.5 );
                doc.replace( b, e - b, std::to_string( est + add ) );
            }
        }
    }
    return true;
}

}   // namespace rw::leads
