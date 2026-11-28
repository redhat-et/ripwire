#pragma once
// forleads.h — PAGE1-LEADS (XF-COMPLETE #1): on a --for answer that paging WILL cut, the <syms> lead rows ride at the FRONT,
// right after <act>, instead of last before </ctx>.
//
// THE CAUSE. <syms> is cause K's answer ("right file, wrong symbol", forfilesyms.h): it names a few definitions of the shown
// files that the answer itself never names, one <y p="file:line" n="Owner.name"> row each. It is computed FROM THE BYTES THE RUN
// EMITTED, so it can only be written last — and last is past the page cut. Measured by the cross-file survey (2026-11-28): of 78
// partial or wrong cross-file rows, the largest single root cause is leads and exact blocks appended at the END and so deferred;
// <syms> rows carry the gold in 4 of them outright (axum-04, cpython-05, angular-05, angular-15) and more in later rounds.
//
// THE MOVE. The block and the block-local legend it OWNS (declaredBlock: by name — see CR_LENS 2h below) move TOGETHER, as one
// run of bytes, to just after the <act> element. Not one byte is added, dropped or rewritten, and the legend that defines every
// <y> attribute travels with the rows that need it — a lead row promoted WITHOUT its definitions would drag new legend bytes
// onto page 1 and cost more than the row it saved. So no reprice is owed either, unlike SIGX (forsigx.h), which adds an <x>
// envelope per row and must re-price through the ledger.
//
// MEASURED, NOT ASSERTED (this repo, "how are references resolved into a call graph", --page-bytes=12000, 2026-11-28). The whole
// document is a pure move, but PAGE 1 IS NOT BYTE-NEUTRAL and the first draft of this comment wrongly said it was: rows are
// atomic, so the displaced <tail> rows do not pay back to the byte.
//     page 1  13,723 -> 13,893 B  (+170), <y> lead rows 0 -> 6
//     page 2   8,687 ->  8,512 B  (-175), <y> rows 6 -> 0
//     whole   22,410 -> 22,405 B  (-5)
// No <y> row appears on two pages, and the whole answer's row set is unchanged — the rows MOVED pages, they were not copied.
// That is the "<= 0 bytes" claim's real content: it holds for the ANSWER, while page 1 pays ~170 B to carry 6 rows an agent
// that reads only page 1 could not otherwise see at all.
//
// WHERE THE BYTES COME FROM. Nowhere, by construction. At a fixed page size the page cut lands where it always did; what changes
// is which rows sit before it. <syms> now does and that many bytes of <tail>'s END no longer do. The act line is the exact mirror
// of this and says so: no page COUNTS it (forpages.h markActLine) because it is a reading instruction, not a row — and the number
// in that comment is why this works (without it, GA1 DEV n=89 page 1: 76 answers lost 1-2 rows, 116 in all). Lead rows ARE rows,
// so they are counted, and being counted is the funding. There is no markLeads twin and must not be one.
//
// SCOPE: UNCONDITIONAL, AND THE FIRST DRAFT GOT THIS WRONG. It is tempting to lift only when paging will actually cut the
// answer, so that a whole answer stays byte-identical. That BREAKS PAGING'S CONTRACT and test/forpagescheck.sh caught it: (P2)
// requires every page's rows, joined, to be the --page-bytes=0 row stream byte for byte, and (P11) requires each page's
// continued=/deferred= to name exactly what crosses its cut. Measured on the first draft: forpagescheck 71 PASS / 4 FAIL with the
// lift conditional, 75 PASS / 0 FAIL with it off. A conditional lift makes the DOCUMENT depend on whether it would be paged, and
// then a page is no longer a WINDOW onto one document — it is a window onto a different document. So the lift is a property of
// the document and runs whenever <syms> is there to lift; --page-bytes=0 leads with it too, and the pages still join.
//
// NOT A PERMUTATION OF THE SECTION ORDER. This does not touch promoteGuarded, kPromotable, leadWith or rowBlockOrder, and it must
// not. Three nulls are registered in foranswerfirst.h's header and two of them still bind: <sigs> STAYS FIRST (a fitted
// full-section order failed a held-out split, worse in more cells than better in BOTH folds) and <tail> does NOT move as a block
// (whole-tail-last took median bytes-to-complete 10,279 -> 11,487). The third names lit/callers/selfhooks/dotted_strings/
// exemplar_family as measuring net-worse or a wash "when promoted"; those names are already MEMBERS of kPromotable, so that null
// is about which block becomes `lead` in the section order, which is a different mechanism from this one and from promotion.
//
// CR_LENS 2h (a walk that assumes its tail shape) CAUGHT IN THE PRE-PASS, ON THIS FILE. The first version of the lift found the
// block-local legend by walking BACKWARD over comments glued to <syms> by byte adjacency. That is the #839 shape: <syms> is last
// before </ctx> on the unpermuted render, but appendAnswerFirst emits the DOCUMENT legend after the row blocks, so a document
// legend comment can end exactly where <syms> begins — and the walk would have carried the whole document legend onto page 1.
// The house already decides this and decides it by NAME, not by adjacency: declaredBlock() pairs a comment with the next
// non-comment block only when the comment's first word IS that block's name, and returns npos for a comment that nothing
// follows — "the document legend, by position as well as by name". So ownership is asked for, never re-derived.
//
// SEAM. After the answer-first permutation, SIGX and KB1, before ES and paging — so every page size windows the same document,
// the reason KB1's own call site gives. Before the permutation it would simply be permuted back.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "foranswerfirst.h"
#include "infra/Diagnostics.h"
#include "forleadsswitch.h"

namespace rw::leads
{

// Where the lead run is inserted: the end of the <act> element, or — with no act line (RIPWIRE_NO_ACTLINE, or a render that could
// not value one) — the end of <sigs>, which is the anchor the act line itself uses. npos when neither is present.
[[nodiscard]] inline std::size_t leadAnchor( const std::vector<answerfirst::Block>& blocks ) noexcept
{
    std::size_t sigsEnd = std::string_view::npos;
    for( const answerfirst::Block& b : blocks )
    {
        if( b.comment ) { continue; }
        if( b.name == "act" ) { return b.end; }
        if( b.name == "sigs" ) { sigsEnd = b.end; }
    }
    return sigsEnd;
}

// Lift the <syms> block, with the block-local legend comment glued in front of it, to just after <act>. Returns whether it moved.
inline bool liftLeadRows( std::string& doc )
{
    if( !leadsOn() ) { return false; }
    const std::string_view view = doc;
    if( !view.starts_with( "<ctx" ) ) { return false; }
    const std::optional<answerfirst::RootBody> rb = answerfirst::rootBody( view );
    if( !rb ) { return false; }

    const std::vector<answerfirst::Block> blocks = answerfirst::topLevelBlocks( view, rb->openEnd + 1, rb->closeAt );
    const std::size_t                     anchor = leadAnchor( blocks );
    if( anchor == std::string_view::npos )
    {
        // Neither <act> nor <sigs>: no anchor, so the lead rows stay where the renderer put them. CR_LENS class D asks that a
        // path which drops an improvement say so; the ANSWER itself is unchanged (every <syms> row is still delivered, in its
        // pre-feature place), so answerUnchanged is the honest sink rather than an attribute on the answer.
        DISCLOSE( Diagnostics::answerUnchanged, "liftLeadRows: no <act> or <sigs> anchor — the lead rows keep their place" );
        return false;
    }

    // the <syms> block, and the block-local legend it OWNS (declaredBlock: by name, not by adjacency — see CR_LENS 2h above)
    std::size_t at = blocks.size();
    for( std::size_t i = 0; i < blocks.size(); ++i )
    {
        if( !blocks[ i ].comment && blocks[ i ].name == "syms" ) { at = i; }
    }
    if( at == blocks.size() ) { return false; }   // no <syms> on this answer: nothing to lead with, and nothing is deferred
    std::size_t from = blocks[ at ].begin;
    for( std::size_t i = at; i-- > 0; )
    {
        if( answerfirst::declaredBlock( view, blocks, i ) != at ) { break; }
        from = blocks[ i ].begin;
    }
    const std::size_t to = blocks[ at ].end;
    if( anchor >= from )
    {
        // <syms> already leads (a second lift of the same document, or an answer whose anchor sits inside the run). The answer
        // is byte-for-byte what it was, so this cannot change it.
        DISCLOSE( Diagnostics::answerUnchanged, "liftLeadRows: <syms> already sits at the lead anchor — the bytes are unmoved" );
        return false;
    }

    // erase the later range FIRST, so `anchor` — which is before it — still holds
    const std::string run( view.substr( from, to - from ) );
    doc.erase( from, to - from );
    doc.insert( anchor, run );
    return true;
}

}   // namespace rw::leads
