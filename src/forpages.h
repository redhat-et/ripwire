// forpages.h — AF1 (owner decision 2026-11-18): a finished answer-first `--for` answer is served in PAGES.
//
// THE DECISION. `--for` answers ANSWER-FIRST by default (foranswerfirst.h, item R) and stop after about 12 KB of rows with
// a disclosed, resumable next=. The coordinator's pricing on T6's re-run answers turned the single stop into PAGING: an
// agent that stops at the page that completed its answer, with the legend sent once, beats a single 12 KB stop at every
// follow-up cost and keeps every complete answer complete (held-out n=49: 6 KB pages -4,691 tokens/question, 12 KB pages
// -3,906; a single 12 KB stop -3,020 at the grep floor and 7 of 39 complete answers lost). Pre-registered in
// results/AF1_ANSWERFIRST_1118/PREREG.md before this file was written.
//
// WHAT A PAGE IS. The answer is rendered WHOLE, permuted answer-first, and only then cut, so every page of every call is a
// window onto ONE deterministic document: the row stream of page k is bytes [c(k-1), c(k)) of that document, and the
// stream is the root's body minus its trailing DOCUMENT legend. Cuts fall at row_cuts granularity (after a top-level
// element, after each child of a section, after a section's close) — never right after a comment (a block-local legend
// travels with its block) and never right after a section's open tag (no page opens an empty section). Page 1 is the
// largest cut <= P counted from byte 0 (the root open tag counts, as in T6's measurement); page k the largest cut
// <= c(k-1) + P; a unit larger than P is served whole rather than split. KB1 (forkeybody.h): the key-body group is not counted
// by the page it starts on.
//
// WHERE THE LEGEND SITS, and why. 5ee3ddb38 made answer-first opt-in because, as a default, it moved the READINGS of the
// cuts and floors out of the prefix (measured for AF1: a bare 12 KB answer-first prefix shows a marker with no definition
// inside it on 137 of 154 design cells; legend-first, 0). A PAGE is not a truncated prefix: page 1 keeps the document
// legend after its rows and before </ctx>, so every attribute the page carries is defined inside the page — and it defines
// every later page's attributes too, except the clauses only a later page's rows use (LD1, forpagelegend.h: those travel
// with the page whose rows carry them; THE RULE: what page N carries is defined on page N or page 1). The page's OWN disclosure
// (page= pages= withheld_bytes= next=) rides the ROOT, in the first bytes, so the cut is the first thing a reader meets:
// root, then rows, then the dictionary — the collapse condition 5ee3ddb38 wrote beside kLegendPostures.
//
// A CONTINUATION PAGE RE-SENDS NO LEGEND page 1 holds — only the clauses page 1 shed that its own rows carry, in one comment
// before its pointer (LD1). It is the ref posture (legenddict.h): rows first, a slim root, and a closing
// <about legend="ref" have="page1" …/> naming what the reader holds — page 1's legend — and the dictionary that holds
// every definition. The measured cost this has to beat: a windowed verb's continuation page costs 1.01x a whole answer,
// 26.4 % of it re-sent legend.
//
// Every page windows the same row stream (test/forpagescheck.sh (P2)). Optional <lo> locations can leave that stream to keep
// source matches on page 1. Their counts and grep follow-ups stay. --page-bytes=0 serves the whole answer in one call.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/Diagnostics.h"  // DISCLOSE — literal locations omitted to keep source matches on page 1
#include "serialize.h"       // pricedRootAttrTokens / tokensForEmittedBytes — est_tokens= prices the page as delivered
#include "foranswerfirst.h"  // topLevelBlocks / declaredBlock — the one CDATA-safe scanner of a --for answer's blocks
#include "forliteral.h"      // kForLiteralOtherLegend — location markup is outside est_tokens (#936)
#include "legenddict.h"      // detail::aboutPointer — the ref posture's closing pointer
#include "forpagelegend.h"   // LD1: a clause only a later page uses travels with that page
#include "nextverb.h"        // nextAttrXml — the ONE next= spelling
#include "forrowlines.h"     // θ5: encodeRows — page 1's refill, and SIZE-PAGE's budget, are measured in the default row form (rows as lines)
#include "forreadhint.h"     // READ-HINT: kCoreReadHintClause — Read= defined on page 1 when the act line carries it
#include "graphlegend.h"     // SIZE-PAGE: kForBudgetBytesNote / kForBudgetBytesTargetNote — budget_bytes='s reading, re-read as the page cap

namespace rw::forpages
{

// The owner's figure; 6,000 is pre-registered beside it. ONE constant: AF2's guarded promotion (foranswerfirst.h G) guards the
// DEFAULT page, so every page size windows the same document and --page-bytes=0 stays the reference for all of them.
inline constexpr std::size_t kForPageBytesDefault = answerfirst::kAnswerPageBytesDefault;

// The page asked: its size in bytes (0 = the whole answer) and its 1-based index; `call` is the same --for call without
// --page-bytes (forUnbudgetedCall), which every page's next= extends.
struct PageAsk
{
    std::size_t      pageBytes = kForPageBytesDefault;
    std::size_t      page      = 1;
    std::string_view call;
    bool             coreLegend = false;   // θ5: page 1 carries the core legend and refills with rows (the defaulted CLI posture)
    // SIZE-PAGE (forpagebudgetswitch.h): page 1 is cut so EVERYTHING it serves fits the cap — root, rows, legend, and the `reserveBytes` the
    // caller appends after paging (the question-sites block). The cap is `capBytes`, or `capPercent` of TODAY'S page 1 (the full legend,
    // the default row page, no cap) when capBytes is 0; pageAnswer resolves it to bytes. Both 0: no cap (today's page).
    std::size_t      capBytes     = 0;
    std::size_t      capPercent   = 0;
    std::size_t      reserveBytes = 0;
    // CLASS-BUDGET (forpagebudgetswitch.h classCapBytes): capBytes is the question class's cap, and page 1 DEGRADES before a row is cut
    // (budgetedPlan). The steps it took ride the ask: legendPointer (1: the core legend leaves for kFullLegendPointer) and pointBodies
    // (2: every body a pointer row, by `bodyPointers` — forbodyptr.h pointBodies, which needs the index; empty: no step 2).
    bool                                    classCap      = false;
    bool                                    legendPointer = false;
    bool                                    pointBodies   = false;
    std::function<void( std::string& )>     bodyPointers;
    // Step 3a: when page 1 still has to cut rows (classPlan sets `rowsCut`, and `todayEnd`, where today's page 1 ends), the caller may
    // reorder the whole answer once (`leadForCut`: a who-calls lookup leads with its small subject callers block, foranswerfirst.h
    // leadSmallSubjectCallers) and the plan is redone on it — on every page, so each one windows the same document.
    std::function<bool( std::string&, std::size_t )> leadForCut;
    bool                                    rowsCut       = false;
    std::size_t                             todayEnd      = 0;
    // X2 INLINE-GUARD 3a SPILL (outputceiling.h inlineCapBytes): page 1 as served — root, rows as lines, legend, reserveBytes — is at most
    // this many bytes; a page over it is re-cut at the last row cut that fits (inlineCapPlan). 0: no such cap (today's page).
    std::size_t      inlineCapBytes = 0;
    bool             inlineCapped   = false;   // inlineCapPlan re-cut page 1: capBytes is the inline cap (raised to an oversized first unit)

    enum class DisclosureWhy : std::uint8_t { LiteralLocationsOmitted };
    bool loOmitted = false;
    void disclose( DisclosureWhy ) noexcept { loOmitted = true; }
};

struct PageResult
{
    enum class Outcome : std::uint8_t
    {
        Whole,           // the answer fits one page, or paging saves nothing: served unchanged
        Paged,           // `doc` is now the asked page
        PastLast,        // the asked page does not exist: `pages` says how many do
        NotApplicable,   // not an answer-first --for document this pass understands: served unchanged
    };
    Outcome     outcome = Outcome::NotApplicable;
    std::size_t pages   = 1;
    bool        pointBodies = false;   // CLASS-BUDGET step 2: the caller rewrites this first page's bodies to pointer rows (it was planned so)
    std::size_t classCapBytes = 0;     // CLASS-BUDGET: the cap page 1 was planned to (0: no class cap); what the caller adds after paging fits under it
    // X2 INLINE-GUARD 3a: the inline cap page 1 is held to, whether or not the root states budget_bytes= (0: none) — the class cap's
    // twin for what the caller adds after paging (CodeRabbit #984); an oversized first unit's raised cap when the planner re-cut for it
    std::size_t inlineCapBytes = 0;
    bool        rowsCut        = false;   // CLASS-BUDGET step 3 ran: page 1 cut rows under its class cap (EXPLORE-CAP-BUILD ORD reads it)
};

namespace detail
{
// One admissible cut: the byte the page may END at, and the section block (index into the top-level blocks) still OPEN
// there — npos when the cut sits between top-level blocks.
struct Cut
{
    std::size_t at      = 0;
    std::size_t openSec = std::string_view::npos;
    std::size_t free    = 0;   // KB1: key-body group bytes before `at` that no page counts (readStream; 0 without a key group)
};

// The admissible cuts of the row stream (blocks [0, streamEnd)). A section's interior is scanned with the same
// CDATA-safe scanner; an interior it does not understand is one unit (cut only after its close).
// The cuts INSIDE section block k: after each child but the last (the section's own close is cut after instead).
inline void interiorCuts( std::string_view doc, const answerfirst::Block& b, std::size_t k, std::vector<Cut>& cuts )
{
    const std::size_t openEnd = doc.find( '>', b.begin ) + 1;
    if( openEnd < 2 || doc[ openEnd - 2 ] == '/' ) { return; }   // self-closing: no interior
    const std::size_t closeAt = doc.rfind( "</", b.end - 1 );
    if( closeAt == std::string_view::npos || closeAt <= openEnd ) { return; }
    const std::vector<answerfirst::Block> kids = answerfirst::topLevelBlocks( doc, openEnd, closeAt );
    for( std::size_t j = 0; j + 1 < kids.size(); ++j )
    {
        if( !kids[ j ].comment ) { cuts.push_back( { kids[ j ].end, k } ); }
    }
}

inline std::vector<Cut> streamCuts( std::string_view doc, const std::vector<answerfirst::Block>& blocks, std::size_t streamBlocks )
{
    std::vector<Cut> cuts;
    for( std::size_t k = 0; k < streamBlocks; ++k )
    {
        if( blocks[ k ].comment ) { continue; }   // glued to what follows
        interiorCuts( doc, blocks[ k ], k, cuts );
        cuts.push_back( { blocks[ k ].end, std::string_view::npos } );
    }
    return cuts;
}

// KB1 (forkeybody.h): the key-body block's legend comment opens with this; the block it declares is <bodies of="key">.
inline constexpr std::string_view kKeyBodyLegendLead = "<!-- bodies of=key:";

// The bytes of [begin, end) that lie before `at`: what page 1 does not count of the key-body group (KB1).
[[nodiscard]] constexpr std::size_t uncountedBefore( std::size_t at, std::size_t begin, std::size_t end ) noexcept
{
    return at <= begin ? 0 : std::min( at, end ) - begin;
}

// The page boundaries: indices into `cuts` of each page's last cut. Page 1 is measured from byte 0, page k from the
// previous page's end; every page takes at least one cut. KB1: a page measures its bytes without the key-body group (Cut::free; BR1b:
// and without the act line, markActLine), so the
// page the group starts on (page 1 at the default size, forkeybody.h) ends at the row it ended at without it, the group is never split
// across pages, and every other page holds the same rows.
// θ5: `firstEnd` (when not npos) is page 1's last cut, chosen by coreEnds (and SIZE-PAGE's capPlan); every later page is measured as
// before from its end.
inline std::vector<std::size_t> pageEnds( const std::vector<Cut>& cuts, std::size_t pageBytes, std::size_t firstEnd = std::string_view::npos )
{
    std::vector<std::size_t> ends;
    std::size_t from = 0, i = 0;
    while( i < cuts.size() )
    {
        std::size_t last = i;
        while( last + 1 < cuts.size() && cuts[ last + 1 ].at - cuts[ last + 1 ].free <= from + pageBytes ) { ++last; }
        if( ends.empty() && firstEnd < cuts.size() ) { last = firstEnd; }
        ends.push_back( last );
        from = cuts[ last ].at - cuts[ last ].free;
        i    = last + 1;
    }
    return ends;
}

// ` name="value"` as it stands in the root open tag, or empty. Values are escapeXml'd, so the first '"' closes one.
[[nodiscard]] inline std::string_view rootAttr( std::string_view rootOpen, std::string_view name )
{
    std::size_t at = 0;
    while( ( at = rootOpen.find( name, at ) ) != std::string_view::npos )
    {
        if( at > 0 && rootOpen[ at - 1 ] == ' ' && rootOpen.compare( at + name.size(), 2, "=\"" ) == 0 )
        {
            const std::size_t close = rootOpen.find( '"', at + name.size() + 2 );
            return close == std::string_view::npos ? std::string_view{} : rootOpen.substr( at - 1, close + 1 - ( at - 1 ) );
        }
        at += name.size();
    }
    return {};
}

// The section open tag of block `k`, verbatim, and its close tag.
[[nodiscard]] inline std::string_view openTagOf( std::string_view doc, const answerfirst::Block& b )
{
    return doc.substr( b.begin, doc.find( '>', b.begin ) + 1 - b.begin );
}
[[nodiscard]] inline std::string closeTagOf( const answerfirst::Block& b ) { return "</" + std::string( b.name ) + ">"; }

// Where one page sits in the answer: its index, the page count, the row bytes after it, and its SECTION disclosure (sectionAttrs).
struct PageAt
{
    std::size_t      page = 1, pages = 1, withheld = 0;
    std::string_view sections;
};

inline constexpr std::string_view kLoOmittedAttr = " lo_omitted=\"1\"";
inline constexpr std::string_view kLoOmittedLegend = "<!-- lo_omitted=1: some lo locations were omitted to fit source matches on page 1. See lit next= with grep-in=any. -->";

[[nodiscard]] inline bool pageSavesBytes( std::size_t pageBytes, std::size_t wholeBytes, const PageAsk& ask ) noexcept
{
    const std::size_t disclosureBytes = ask.loOmitted ? kLoOmittedAttr.size() + kLoOmittedLegend.size() : 0;
    return pageBytes < wholeBytes + disclosureBytes;
}

// The page disclosure on the root: page= pages= withheld_bytes=, continued=/deferred=, optional lo_omitted=, and next= before the last page.
[[nodiscard]] inline std::string pageAttrs( const PageAsk& ask, const PageAt& at )
{
    std::string a = " page=\"" + std::to_string( at.page ) + "\" pages=\"" + std::to_string( at.pages ) + "\" withheld_bytes=\"" + std::to_string( at.withheld ) + "\"";
    a += at.sections;
    if( ask.loOmitted ) { a += kLoOmittedAttr; }
    if( at.page < at.pages )
    {
        a += nextAttrXml( std::string( ask.call ) + " --page-bytes=" + std::to_string( ask.pageBytes ) + ":" + std::to_string( at.page + 1 ) );
    }
    return a;
}

// The one clause page 1 adds to the document legend. Defines the four root attributes the page carries.
// AF1-fix: it also defines continued= and deferred= (sectionAttrs), and says what est_tokens= and every OTHER root attribute
// describe on a page: est_tokens= is the page's own price, with the literal location exclusion when its legend is present.
// Every other root attribute is the whole answer's.
inline constexpr char kPagePriceClause[] = "est_tokens= prices this page, every byte of it;";
inline constexpr char kPagePriceWithLocationsClause[] = "est_tokens= excludes lo rows and their legends;";
static_assert( sizeof( kPagePriceWithLocationsClause ) == sizeof( kPagePriceClause ), "price wording must not move page cuts" );
[[nodiscard]] inline std::string pageClause( std::size_t pageBytes )
{
    return "<!-- page=K of pages=N: an answer-first page, its rows stopped at a row boundary near " + std::to_string( pageBytes )
         + " B; withheld_bytes= row bytes after this page; continued= the section whose rows go on past this page; deferred= the"
           " sections that start on a later page, each named once (absent: none); "
         + kPagePriceClause
         + " every other root attribute, and the open tag of a continued or re-opened section, counts the WHOLE answer; root next="
           " is the next page: the same rows in the same"
           " order, no legend but what only its rows use (this one defines the rest), ending"
           " <about legend=\"ref\" have=\"page1\"/>; the page-bytes=0 flag is the"
           " whole answer in one call -->";
}

// θ5 (PLAN_071 §1.5, lane THETA5 2026-11-24): THE CORE FIRST-CALL LEGEND. Page 1's document legend was 29 % of page 1 and never
// came before a completing byte (offline, tmp/orch-1124/l1-harness theta5: 165/86/7 -> 168/83/7 complete/partial/wrong, page 1
// -7.5 %, 0 rows lose an item). The default CLI page 1 keeps the FIRST (schema) comment of the document legend, cut at a "; "
// clause boundary so it and the pointer to the full legend fit kCoreLegendBytes, plus one short paging/act comment (pagingActLegend);
// the long forms of the other document-legend comments and the page clause leave page 1, and the bytes they held go to rows (coreEnds). The row-line clauses (forrowlines.h) are written after
// paging and stay whole. The full legend is one call away, named in the core: the same call with --legend=last (an XML comment
// cannot spell the dashes), which serves the same answer-first pages with today's legend. MCP and every spelled posture keep it.
inline constexpr std::size_t      kCoreLegendBytes   = 1024;
inline constexpr std::string_view kFullLegendPointer = "; FULL LEGEND (every definition): this call with the legend=last flag";

// THE SWITCH: the defaulted CLI posture (Config::legendDefaulted) serves the core, unless RIPWIRE_NO_CORE_LEGEND is set (any value:
// today's full page-1 legend — for the gates that pin the in-page definition contract, and for the loop harness's A/B).
[[nodiscard]] inline bool coreLegendOn( bool legendDefaulted ) noexcept
{
    return legendDefaulted && std::getenv( "RIPWIRE_NO_CORE_LEGEND" ) == nullptr;
}

// OWNER 11-24 ("core + paging/act", CLAUDE.md G4): the core also DEFINES what an agent needs to page and to act — page= pages=
// withheld_bytes= continued= deferred= next= on a page, root= (and at=), the act line's read=, and demote when the answer carries
// it — in one short comment after the schema cut. Each clause rides only when the full legend has its long form (an answer with no
// act line defines none). Every other definition stays one pointer away.
inline constexpr std::string_view kCorePageClause =
    "page=K of pages=N: this answer-first page; withheld_bytes= row bytes on later pages; continued= the section going on, deferred="
    " sections starting later; next= the next page (the same call); ";
inline constexpr std::string_view kCoreRootClause   = "root= the crawl root, p= relative to it; at= this commit; ";
inline constexpr std::string_view kCoreActClause    = "act read= P:L-E ranges of the top rows: Read ALL in ONE turn (parallel ranged Reads); ";
inline constexpr std::string_view kCoreDemoteClause = "demote: a sigs t with no ptr= is a lower same-file sibling (p= sym= r=), not the answer; ";
[[nodiscard]] inline std::string pagingActLegend( std::string_view legend, bool paged )
{
    std::string body;
    body += paged ? kCorePageClause : std::string_view();
    body += legend.find( "<!-- root= is the crawl root" ) != std::string_view::npos ? kCoreRootClause : std::string_view();
    body += legend.find( "<!-- the act line:" ) != std::string_view::npos ? kCoreActClause : std::string_view();
    body += legend.find( readhint::kReadHintClauseHead ) != std::string_view::npos ? readhint::kCoreReadHintClause : std::string_view();
    body += legend.find( "<!-- demote:" ) != std::string_view::npos ? kCoreDemoteClause : std::string_view();
    if( body.empty() )
    {
        return body;
    }
    body.resize( body.size() - 2 );   // the last "; "
    return "<!-- " + body + " -->";
}

// θ5 round 2 (lane CORE-NOTES, 2026-11-27): THE DATA-NOTE TAIL of the schema comment, held back from the
// clause cut below. The note channels verbs_for.h appends last (" [adaptive: …]", " [doc mentions: …]",
// " [floor: …]", the siblift/boost/expansion notes) are DATA, not definitions — verbs_for.h's own comment
// beside them says their text IS the data (cliff rank, drop, the env knob). The cut below sheds
// DEFINITIONS, and a definition is recoverable from kFullLegendPointer because it is the same bytes in
// every answer; a datum is not, because the pointer's call RE-DERIVES it instead of reading it back.
//
// This repo's own `--for="tree-sitter parse of a source file" --adaptive` is the case that found it: a
// 1,661 B schema comment whose LAST 220 B were exactly the two notes, so they were the first thing the
// 1 KiB cut threw away and the defaulted CLI posture disclosed no narrowing at all (--legend=compact,
// =full, =last and RIPWIRE_NO_CORE_LEGEND=1 all carried it). That silently undid SHOWCASE-TAIL-SEAM
// (2026-11-20, IN5), a fix made so that very clause would reach the page; showcasecapturecheck arm (G)
// is what caught it, four days later, as an unfulfilled caption claim.
//
// The notes come out of the SAME kCoreLegendBytes ceiling — they displace definition clauses, they do not
// widen the core, and corelegendcheck (C1) is unmoved. A note run with no room left keeps the cut it had:
// a 1 KiB comment of nothing but notes is not an improvement on one that at least names the schema.
//
// Returns the offset in `head` at which the trailing note run starts, or head.size() when there is none. A
// group counts as a note only if it is " [" … "]" holding no further ']' and carrying a ": " label seam —
// the shape every emitter above writes. Prose that merely ends in a bracket is left in the cuttable body,
// because guessing wider here would move bytes that the byte pins read.
[[nodiscard]] inline std::size_t coreNoteTailAt( std::string_view head ) noexcept
{
    std::size_t at = head.size();
    while( at > 0 && head[ at - 1 ] == ']' )
    {
        const std::size_t open = head.rfind( " [", at - 1 );
        if( open == std::string_view::npos )
        {
            break;
        }
        const std::string_view body = head.substr( open + 2, at - 1 - ( open + 2 ) );
        if( body.find( ']' ) != std::string_view::npos || body.find( ": " ) == std::string_view::npos )
        {
            break;
        }
        at = open;
    }
    return at;
}

// The first (schema) comment cut at a "; " clause boundary so it, the full-legend pointer and this answer's
// data notes fit kCoreLegendBytes.
[[nodiscard]] inline std::string coreSchema( std::string_view legend )
{
    constexpr std::string_view open = "<!--", close = " -->";
    const std::size_t          end  = legend.find( "-->" );
    if( !legend.starts_with( open ) || end == std::string_view::npos ) { return std::string( legend ); }
    std::string_view head = legend.substr( 0, end );
    while( head.ends_with( ' ' ) || head.ends_with( ';' ) ) { head.remove_suffix( 1 ); }
    // Hold the data notes aside BEFORE the cut, and charge them to the same ceiling.
    const std::string_view notes = head.substr( coreNoteTailAt( head ) );
    head.remove_suffix( notes.size() );
    while( head.ends_with( ' ' ) || head.ends_with( ';' ) ) { head.remove_suffix( 1 ); }
    const std::size_t fixed = kFullLegendPointer.size() + close.size();
    // The clamp: a comment must keep its own "<!--" open or the document is not well formed, so the head
    // never cuts below it. Reaching the clamp means the note run alone ate the ceiling (over 900 B of
    // notes), which no emitter above can write — each formats into a 200 B buffer and compactForNote only
    // shrinks it. If it ever does fire the comment stays well formed and goes OVER kCoreLegendBytes, where
    // corelegendcheck (C1) reds on it: a gate catching a widened core is the right failure here, and it is
    // why this is a clamp rather than an ASSUME on a path Release would delete.
    const bool        fits = kCoreLegendBytes > fixed + notes.size() + open.size();
    const std::size_t room = fits ? kCoreLegendBytes - fixed - notes.size() : open.size();
    if( head.size() > room )
    {
        const std::size_t j = room >= 2 ? head.rfind( "; ", room - 2 ) : std::string_view::npos;
        head = head.substr( 0, j == std::string_view::npos || j <= open.size() ? room : j );
    }
    std::string out( head );
    out.append( kFullLegendPointer ).append( notes ).append( close );
    return out;
}

[[nodiscard]] inline std::string coreLegend( std::string_view legend, bool paged )
{
    return coreSchema( legend ) + pagingActLegend( legend, paged );
}
// CLASS-BUDGET degrade step 1 (forpagebudgetswitch.h): a page over its class cap carries the pointer to the full legend alone — the
// schema and paging/act comments leave page 1 (every definition is the same bytes in every answer, one call away: --legend=last), and
// this answer's data notes stay (coreNoteTailAt: a datum is re-derived by the pointer's call, not read back). The row-line comments
// are written after paging and stay whole. No legend text is new: the pointer is kFullLegendPointer's clause.
[[nodiscard]] inline std::string pointerLegend( std::string_view legend )
{
    const std::size_t end  = legend.find( "-->" );
    std::string_view  head = legend.starts_with( "<!--" ) && end != std::string_view::npos ? legend.substr( 0, end ) : std::string_view();
    while( head.ends_with( ' ' ) || head.ends_with( ';' ) ) { head.remove_suffix( 1 ); }
    const std::string_view notes = head.substr( coreNoteTailAt( head ) );
    std::string            out   = "<!-- ";
    out.append( kFullLegendPointer.substr( 2 ) ).append( notes ).append( " -->" );   // the clause without its "; " lead
    return out;
}
// Page 1's legend under `ask`: the pointer (step 1), the core (θ5), or the document legend and its page clause.
[[nodiscard]] inline std::string servedLegend( const std::string& legend, const PageAsk& ask, bool paged )
{
    if( ask.legendPointer )
    {
        return pointerLegend( legend );
    }
    return ask.coreLegend ? coreLegend( legend, paged ) : legend + pageClause( ask.pageBytes );
}
// What a document's price is read from: where the root's est_tokens= attribute sits (the space before it through its closing
// quote), the bytes of its <bodies> section (priced at kBytesPerTokenBody), and the unpriced literal locations. nullopt: the <ctx> root's open
// tag carries no est_tokens=. The shared reader for pricePage and for the act line's repriceAdded (foractline.h; lane BR1C:
// that reprice had grown a 314-token copy of this reader).
struct RootPriceSpan
{
    std::size_t at = 0, attrLen = 0, bodyBytes = 0, locationBytes = 0;
};

[[nodiscard]] inline bool literalLocationLegend( std::string_view doc, const answerfirst::Block& block ) noexcept
{
    return block.comment && doc.substr( block.begin, block.end - block.begin ) == kForLiteralOtherLegend;
}

[[nodiscard]] inline std::size_t literalLocationBytes( std::string_view doc )
{
    if( !doc.contains( "<lo " ) && !doc.contains( kForLiteralOtherLegend ) ) { return 0; }
    const auto root = answerfirst::rootBody( doc );
    if( !root ) { return 0; }
    std::size_t bytes = 0;
    for( const auto& block : answerfirst::topLevelBlocks( doc, root->openEnd + 1, root->closeAt ) )
    {
        if( literalLocationLegend( doc, block ) )
        {
            bytes += kForLiteralOtherLegend.size();
        }
        else if( block.name == "lit" )
        {
            for( const auto& row : answerfirst::childBlocks( doc, block.begin, block.end ) )
            {
                if( row.name == "lo" ) { bytes += row.end - row.begin; }
            }
        }
    }
    return bytes;
}

[[nodiscard]] inline std::optional<RootPriceSpan> rootPriceSpan( std::string_view doc )
{
    constexpr std::string_view kKey = " est_tokens=\"";
    const std::size_t rootEnd = doc.find( '>', doc.find( "<ctx" ) );
    const std::size_t at      = doc.find( kKey );
    if( at == std::string_view::npos || at > rootEnd ) { return std::nullopt; }
    const std::size_t close = doc.find( '"', at + kKey.size() );
    if( close == std::string_view::npos || close > rootEnd ) { return std::nullopt; }
    const std::size_t bodiesAt  = doc.find( "<bodies" );
    const std::size_t bodiesEnd = bodiesAt == std::string_view::npos ? std::string_view::npos : doc.find( "</bodies>", bodiesAt );
    const std::size_t bodyBytes = bodiesEnd == std::string_view::npos ? 0 : bodiesEnd + std::string_view( "</bodies>" ).size() - bodiesAt;
    return RootPriceSpan{ at, close + 1 - at, bodyBytes, literalLocationBytes( doc ) };
}

// est_tokens= PRICES THE PAGE AS DELIVERED, in the emitter's own two rates: markup at kBytesPerTokenDefault, the <bodies>
// section at kBytesPerTokenBody, the attribute's own digits inside the markup it prices (pricedRootAttrTokens' fixpoint).
// Scaling the whole answer's number by the bytes kept was tried first and UNDER-read: formaxtokenscheck (B) priced a
// --detail=30 page at 4,587 tokens where the scaled number said 4,016, because the bytes a page drops are not the
// answer's average mix. The page charges blocks that the whole answer leaves unpriced (<lit>, <graph_verb> …).
// The added literal location rows and their inline legend stay outside the token price (#936). `outsideBytes`: further bytes the
// page's price leaves out (forbodyptr.h: the held blocks a whole answer prints outside est_tokens); 0 = every other caller, unchanged.
inline void pricePage( std::string& page, std::size_t outsideBytes = 0 )
{
    const std::optional<RootPriceSpan> s = rootPriceSpan( page );
    if( !s ) { return; }
    // priced afresh, the attribute's own bytes included by the fixpoint
    page.replace( s->at, s->attrLen, pricedRootAttrTokens( page.size() - s->attrLen - s->bodyBytes - s->locationBytes - outsideBytes, kBytesPerTokenDefault,
                                                           s->bodyBytes > 0 ? tokensForEmittedBytes( s->bodyBytes, kBytesPerTokenBody ) : 0, nullptr ) );
}
} // namespace detail

// Cut one finished answer-first --for document to the asked page, in place. See the header.
namespace detail
{
// One answer-first document, read for paging: its root, its top-level blocks, where the row stream ends and the cuts in it.
struct Stream
{
    std::string_view                view;
    std::size_t                     openAt = 0, openEnd = 0, closeAt = 0;
    std::vector<answerfirst::Block> blocks;
    std::size_t                     streamBlocks = 0;   // blocks [0, streamBlocks) are rows; the rest is the document legend
    std::vector<Cut>                cuts;
    std::size_t                     keyBegin = 0, keyEnd = 0;   // KB1: the key-body group (legend comment + <bodies of="key">), or empty
    std::vector<std::size_t>        gone;   // LD1: the document-legend clauses page 1 sheds to the later pages that use them (scope::shed)
    std::size_t                     actBegin = std::string_view::npos, actEnd = std::string_view::npos;   // the act line (markActLine), or npos
};

// KB1: find the key-body group (its legend comment, then <bodies of="key">) among the stream's blocks and mark every cut with the group
// bytes before it, which no page counts (pageEnds).
inline void markKeyGroup( Stream& st )
{
    for( std::size_t k = 0; k + 1 < st.streamBlocks; ++k )
    {
        const answerfirst::Block& c = st.blocks[ k ];
        if( c.comment && st.view.substr( c.begin ).starts_with( kKeyBodyLegendLead ) && !st.blocks[ k + 1 ].comment && st.blocks[ k + 1 ].name == "bodies" )
        {
            st.keyBegin = c.begin;
            st.keyEnd   = st.blocks[ k + 1 ].end;
            for( Cut& cut : st.cuts ) { cut.free = uncountedBefore( cut.at, st.keyBegin, st.keyEnd ); }
            return;
        }
    }
}

// BR1b (foractline.h): no page counts the act line either — it is the answer's reading instruction, not a row — so a page ends at the
// row it ended at without it and the line never costs a page a row (MEASURED without this, GA1 DEV n=89 page 1: 76 answers lost 1-2
// rows, 116 in all). It is one element, so no cut falls inside it.
inline void markActLine( Stream& st )
{
    for( std::size_t k = 0; k < st.streamBlocks; ++k )
    {
        const answerfirst::Block& b = st.blocks[ k ];
        if( !b.comment && b.name == "act" )
        {
            for( Cut& cut : st.cuts ) { cut.free += uncountedBefore( cut.at, b.begin, b.end ); }
            st.actBegin = b.begin;
            st.actEnd   = b.end;
            return;
        }
    }
}

// The stream ends where the trailing run of DOCUMENT legend comments begins. A document legend comment anywhere inside the
// stream means the answer is not answer-first: not a shape this pass pages (nullopt), and the answer is served unchanged.
[[nodiscard]] inline std::optional<Stream> readStream( std::string_view view )
{
    Stream st{ .view = view };
    st.openAt  = view.find( "<ctx" );
    st.openEnd = st.openAt == std::string_view::npos ? std::string_view::npos : view.find( '>', st.openAt );
    st.closeAt = view.rfind( "</ctx>" );
    if( st.openEnd == std::string_view::npos || st.closeAt == std::string_view::npos || st.closeAt <= st.openEnd ) { return std::nullopt; }
    st.blocks       = answerfirst::topLevelBlocks( view, st.openEnd + 1, st.closeAt );
    st.streamBlocks = st.blocks.size();
    while( st.streamBlocks > 0 && st.blocks[ st.streamBlocks - 1 ].comment ) { --st.streamBlocks; }
    for( std::size_t k = 0; k < st.streamBlocks; ++k )
    {
        if( st.blocks[ k ].comment && answerfirst::declaredBlock( view, st.blocks, k ) == std::string_view::npos ) { return std::nullopt; }
    }
    st.cuts = streamCuts( view, st.blocks, st.streamBlocks );
    if( st.cuts.empty() ) { return std::nullopt; }
    markKeyGroup( st );
    markActLine( st );   // after markKeyGroup, which assigns free= (this adds to it)
    return st;
}

// THE PAGE'S SECTION DISCLOSURE (AF1-fix, 2026-11-18). A page is a window, so a section that starts past the cut is simply
// not in it — and the root it rides keeps the WHOLE answer's attributes (bundle= bodies= reason= …), which name sections the
// page does not hold. Without this, page 1 of a compact-route answer said bodies="0" bundle="compact" and carried no <hops>,
// the edge context that bundle IS (compactroutecheck (2)); a --detail=3 page carried no <bodies> (detailcheck); a name-exact
// page said bodies="1" and held no body (anchorbodycheck (7b)). The integrator read those as silent drops, and on the page
// alone they were. So every page but the last names, on its root, what it does not hold:
//   continued="X"   the section left open at the cut: its rows go on on the next page, and its open tag counts the whole
//                   section (shown= on a continued <tail> is the whole tail's, not this page's);
//   deferred="A B"  every top-level element that STARTS on a later page, each name once, in answer order.
// Present or disclosed-deferred: a reader of page 1 holds either the section or its name and the next= that reaches it.
// ACT-KEEP: does page 1, ending at `pageOneEnd`, carry the act line although the line starts past its end? Only where a CLASS cap cut rows
// (classPlan step 3): the cut never takes the act line — page 1 carries it after its last row, inside the cap (deliveredFirstPage counts
// it, so capPlan cuts one more row instead), and the page that would hold it in answer order does not serve it again.
[[nodiscard]] inline bool actCarried( const Stream& st, const PageAsk& ask, std::size_t pageOneEnd ) noexcept
{
    return ask.classCap && ask.rowsCut && st.actBegin != std::string_view::npos && st.actBegin >= pageOneEnd;
}
// The bytes of the act line that lie at or past `at` (0 when not carried): withheld_bytes= does not count what page 1 carries.
[[nodiscard]] inline std::size_t carriedActAfter( const Stream& st, bool carried, std::size_t at ) noexcept
{
    return carried && st.actBegin >= at ? st.actEnd - st.actBegin : 0;
}
[[nodiscard]] inline std::string sectionAttrs( const Stream& st, const Cut& end, bool actOnPageOne = false )
{
    std::string a;
    if( end.openSec != std::string_view::npos ) { a += " continued=\"" + std::string( st.blocks[ end.openSec ].name ) + "\""; }
    std::vector<std::string_view> later;
    for( std::size_t k = 0; k < st.streamBlocks; ++k )
    {
        const answerfirst::Block& b = st.blocks[ k ];
        const bool carried = actOnPageOne && b.begin == st.actBegin;   // ACT-KEEP: page 1 holds it, so no page defers it
        if( !b.comment && !carried && b.begin >= end.at && std::ranges::find( later, b.name ) == later.end() ) { later.push_back( b.name ); }
    }
    if( later.empty() ) { return a; }
    a += " deferred=\"";
    for( std::size_t i = 0; i < later.size(); ++i )
    {
        if( i > 0 ) { a += ' '; }
        a.append( later[ i ] );
    }
    a += '"';
    return a;
}

// SIZE-PAGE (forpagebudgetswitch.h). Under a cap, page 1's budget_bytes= states the cap.
// The full legend's own budget_bytes= reading says so (kPageCapNote, shorter than the target reading it replaces). The core legend (θ5)
// adds no clause: main's core page 1 defines no budget_bytes= reading either (it is one pointer away, --legend=last), and a clause
// made page 1 larger than main's (measured: +48 B on every capped core page, DEV run D).
inline constexpr std::string_view kPageCapNote = " [budget_bytes= caps every byte page 1 serves, this legend included; rows past it are on page 2]";
[[nodiscard]] inline std::string pageOneRoot( std::string_view rootOpen, const PageAsk& ask )
{
    std::string root( rootOpen );
    if( ask.capBytes == 0 )
    {
        return root;
    }
    // the cap replaces the budget_bytes= the answer states; an answer that states none gains none (measured: the added attribute
    // made page 1 20 B larger than main's on mf1-kysely-01 and mf1-fzf-04), and its cut is disclosed by page= pages= withheld_bytes=
    if( const std::string_view old = rootAttr( root, "budget_bytes" ); !old.empty() )
    {
        root.replace( root.find( old ), old.size(), " budget_bytes=\"" + std::to_string( ask.capBytes ) + "\"" );
    }
    return root;
}
// The legend's budget_bytes= reading names the payload target; under a cap the attribute is the page's cap, so its reading says so.
[[nodiscard]] inline std::string capLegend( std::string legend, const PageAsk& ask )
{
    if( ask.capBytes == 0 )
    {
        return legend;
    }
    for( const std::string_view note : { kForBudgetBytesTargetNote, kForBudgetBytesNote } )
    {
        if( const std::size_t at = legend.find( note ); at != std::string::npos )
        {
            legend.replace( at, note.size(), kPageCapNote );
        }
    }
    return legend;
}

// Page 1: the whole root plus the page disclosure, rows [0, end), the close of a section left open, the document legend less the
// clauses that travel with a later page (LD1, forpagelegend.h: `gone`), and the page clause.
// θ5: under ask.coreLegend the core legend and no page clause (coreLegend above).
[[nodiscard]] inline std::string firstPage( const Stream& st, const PageAsk& ask, const Cut& end, std::size_t pages )
{
    const std::string_view v = st.view;
    const std::size_t      legendAt = st.blocks[ st.streamBlocks - 1 ].end;
    std::string out;
    out.reserve( end.at + ( st.closeAt - legendAt ) + 1024 );
    out.append( pageOneRoot( v.substr( 0, st.openEnd ), ask ) );
    const bool        act      = actCarried( st, ask, end.at );
    const std::string sections = sectionAttrs( st, end, act );
    out += pageAttrs( ask, { .page = 1, .pages = pages, .withheld = st.cuts.back().at - end.at - carriedActAfter( st, act, end.at ), .sections = sections } );
    out += '>';
    out.append( v.substr( st.openEnd + 1, end.at - ( st.openEnd + 1 ) ) );
    if( end.openSec != std::string_view::npos ) { out += closeTagOf( st.blocks[ end.openSec ] ); }
    if( act ) { out.append( v.substr( st.actBegin, st.actEnd - st.actBegin ) ); }   // ACT-KEEP: after the last row, never cut
    const std::string legend = capLegend( scope::firstPageLegend( v.substr( legendAt, st.closeAt - legendAt ), st.gone ), ask );   // less what travels
    const bool locationLegend = !ask.coreLegend && !ask.legendPointer
        && std::ranges::any_of( st.blocks, [ & ]( const answerfirst::Block& b )
        { return b.end <= end.at && literalLocationLegend( v, b ); } );
    std::string displayed = servedLegend( legend, ask, true );   // θ5: core legend; CLASS-BUDGET step 1: the pointer
    if( locationLegend )
    {
        constexpr std::string_view price = kPagePriceClause;
        displayed.replace( displayed.rfind( price ), price.size(), kPagePriceWithLocationsClause );
    }
    out += displayed;
    if( ask.loOmitted ) { out += kLoOmittedLegend; }
    out.append( v.substr( st.closeAt ) );
    return out;
}

// The block-local legend of the section `start` re-opens, when page 1 does not hold it: the comments glued before the section's
// open tag (a cut never falls right after a comment), verbatim. A section that began on page 1 has its legend there; one that began
// on a later page and runs on past it re-opens here with attributes and rows only that legend defines (<syms name_total= by=>, whose
// legend is never in page 1's document legend), so the legend travels with its block. Empty otherwise.
[[nodiscard]] inline std::string_view reopenedLegend( const Stream& st, const Cut& start, std::size_t pageOneEnd )
{
    if( start.openSec == std::string_view::npos ) { return {}; }
    std::size_t first = start.openSec;
    while( first > 0 && st.blocks[ first - 1 ].comment ) { --first; }
    const std::size_t from = st.blocks[ first ].begin, to = st.blocks[ start.openSec ].begin;
    return first == start.openSec || from < pageOneEnd ? std::string_view() : st.view.substr( from, to - from );
}

// Page k >= 2: a slim root (task= at= schema= est_tokens= + the disclosure), the re-opened section the page starts inside (with its
// block-local legend when page 1 does not hold it: reopenedLegend), rows [start, end), the close of a section left open, the
// clauses page 1 shed that THESE rows carry (LD1, forpagelegend.h), and the ref posture's pointer — no other legend.
[[nodiscard]] inline std::string continuationPage( const Stream& st, const PageAsk& ask, const Cut& start, const Cut& end, std::size_t pages,
                                                   std::size_t pageOneEnd )
{
    const std::string_view v        = st.view;
    const std::string_view rootOpen = v.substr( st.openAt, st.openEnd - st.openAt );   // without its '>'
    std::string out = "<ctx";
    for( const std::string_view name : { "task", "at", "schema", "est_tokens" } ) { out.append( rootAttr( rootOpen, name ) ); }
    const bool        act      = actCarried( st, ask, pageOneEnd );   // ACT-KEEP: page 1 served it; no later page serves it again
    const std::string sections = sectionAttrs( st, end, act );
    out += pageAttrs( ask, { .page = ask.page, .pages = pages, .withheld = st.cuts.back().at - end.at - carriedActAfter( st, act, end.at ), .sections = sections } );
    out += '>';
    if( start.openSec != std::string_view::npos )
    {
        out.append( reopenedLegend( st, start, pageOneEnd ) );
        out.append( openTagOf( v, st.blocks[ start.openSec ] ) );
    }
    if( act && st.actBegin >= start.at && st.actEnd <= end.at )
    {
        out.append( v.substr( start.at, st.actBegin - start.at ) ).append( v.substr( st.actEnd, end.at - st.actEnd ) );
    }
    else
    {
        out.append( v.substr( start.at, end.at - start.at ) );
    }
    if( end.openSec != std::string_view::npos ) { out += closeTagOf( st.blocks[ end.openSec ] ); }
    out += scope::laterPageComment( st.gone, out );   // the slim root's task= is escaped: it spells no element or ` attr="`
    out += legenddict::detail::aboutPointer( "page1" );
    out += "</ctx>";
    return out;
}
// LD1 (forpagelegend.h): which document-legend clauses page 1 sheds, decided on every page's rows as that page serves them (page 1
// with its root, page k with the section it re-opens), comments and CDATA blanked — so each page of one answer asks the same.
[[nodiscard]] inline std::vector<std::size_t> shedFor( const Stream& st, const std::vector<std::size_t>& ends )
{
    std::vector<std::string>      rows;
    std::vector<std::string_view> views;
    for( std::size_t k = 0; k < ends.size(); ++k )
    {
        const Cut&             to   = st.cuts[ ends[ k ] ];
        const Cut*             from = k == 0 ? nullptr : &st.cuts[ ends[ k - 1 ] ];
        const std::string_view head = from == nullptr || from->openSec == std::string_view::npos ? std::string_view() : openTagOf( st.view, st.blocks[ from->openSec ] );
        const std::size_t      at   = from == nullptr ? 0 : from->at;
        rows.push_back( scope::rowsOnly( std::string( head ) + std::string( st.view.substr( at, to.at - at ) ) ) );
    }
    for( const std::string& r : rows ) { views.push_back( r ); }
    const std::size_t legendAt = st.blocks[ st.streamBlocks - 1 ].end;
    return scope::shed( st.view.substr( legendAt, st.closeAt - legendAt ), views );
}

// θ5 REFILL: under the core legend page 1 ends at the LAST cut whose page 1, as the DEFAULT delivers it (priced, rows as lines), is no
// larger than today's page 1 with the full legend — so page 1 never grows and the freed legend bytes go to the next rows in page order. At least
// two pages stay (a whole answer is pageAnswer's case). Deterministic in the document and the ask, so every page of one answer
// computes the same ends and page k starts where page 1 ended. `st.gone` is left as the returned ends shed.
[[nodiscard]] inline std::size_t deliveredFirstPage( Stream& st, const PageAsk& ask, const std::vector<std::size_t>& ends )
{
    st.gone       = shedFor( st, ends );
    std::string p = firstPage( st, ask, st.cuts[ ends[ 0 ] ], ends.size() );
    if( ask.pointBodies && ask.bodyPointers )
    {
        ask.bodyPointers( p );   // CLASS-BUDGET step 2, as the caller rewrites the served page (verbs_for.h forBodyPointers)
    }
    pricePage( p );
    // ALWAYS the line form, whatever --rows= or RIPWIRE_NO_ROWLINES says: the cut must not depend on the row form, so --rows=elements
    // holds the same rows as the default (the row form is a lossless re-spelling: rowlinescheck (L1), mcpforrowscheck (N2))
    (void)rowlines::encodeRows( p, rowlines::kRowsLines );
    return p.size();
}
// Today's page 1 (the full legend) is no smaller than the whole answer, so pageAnswer serves the answer whole: the same test as there.
[[nodiscard]] inline bool wholeToday( Stream& st, const PageAsk& ask, const std::vector<std::size_t>& ends )
{
    PageAsk full = ask;
    full.coreLegend = false;
    st.gone         = shedFor( st, ends );
    return !pageSavesBytes( firstPage( st, full, st.cuts[ ends[ 0 ] ], ends.size() ).size(), st.view.size(), full );
}
// THE REFILL IS <tail> ROWS ONLY (θ5 as measured offline): a cut inside the tail section, or right after its close. A page 1 that
// leaves no tail open gets no refill, and a refill never opens a later section — measured: refilling past the tail spent 28 KB more
// row bytes over the l1 sets than the emulation and won no complete answer.
[[nodiscard]] inline bool tailCut( const Stream& st, const Cut& c ) noexcept
{
    if( c.openSec != std::string_view::npos )
    {
        return st.blocks[ c.openSec ].name == "tail";
    }
    return std::ranges::any_of( std::span( st.blocks ).first( st.streamBlocks ),
                                [&c]( const answerfirst::Block& b ) { return !b.comment && b.name == "tail" && b.end == c.at; } );
}
[[nodiscard]] inline std::vector<std::size_t> coreEnds( Stream& st, const PageAsk& ask, std::vector<std::size_t> ends )
{
    const Cut& first = st.cuts[ ends[ 0 ] ];
    if( first.openSec == std::string_view::npos || !tailCut( st, first ) )
    {
        st.gone = shedFor( st, ends );
        return ends;
    }
    PageAsk full = ask;
    full.coreLegend         = false;
    const std::size_t today = deliveredFirstPage( st, full, ends );
    for( std::size_t last = ends[ 0 ] + 1; last + 1 < st.cuts.size() && tailCut( st, st.cuts[ last ] ); ++last )
    {
        std::vector<std::size_t> e = pageEnds( st.cuts, ask.pageBytes, last );
        if( deliveredFirstPage( st, ask, e ) > today ) { break; }
        ends = std::move( e );
    }
    st.gone = shedFor( st, ends );
    return ends;
}

// θ5: a WHOLE default answer (one page) carries the core legend too; nothing is withheld, so there is nothing to refill.
// CLASS-BUDGET step 1 (`pointer`): the pointer to the full legend instead.
inline void wholeLegendAs( std::string& doc, const Stream& st, bool pointer )
{
    const std::size_t      legendAt = st.blocks[ st.streamBlocks - 1 ].end;
    const std::string_view legend   = std::string_view( doc ).substr( legendAt, st.closeAt - legendAt );
    std::string            out( doc, 0, legendAt );
    out += pointer ? pointerLegend( legend ) : coreLegend( legend, false );
    out.append( doc, st.closeAt );
    if( out.size() < doc.size() )
    {
        pricePage( out );
        doc.swap( out );
    }
}

// A trial can fit the whole answer after omitting locations. Its disclosure still counts in the price and the cap.
inline void wholeForDelivery( std::string& doc, const Stream& st, const PageAsk& ask )
{
    if( ask.coreLegend ) { wholeLegendAs( doc, st, ask.legendPointer ); }
    if( !ask.loOmitted ) { return; }
    doc.insert( doc.rfind( "</ctx>" ), kLoOmittedLegend );
    doc.insert( doc.find( '>', st.openAt ), kLoOmittedAttr );
    pricePage( doc );
}

// The page ends of one answer and whether page 1 is served whole although it has later pages. θ5 refills only an answer today's
// posture PAGES: one whose full-legend page 1 would be no smaller than the whole answer is served whole today, every row in it,
// so it is served whole here too, with the core legend — never cut to a page 1 the shorter legend makes smaller than the whole
// (measured: mf1-ninja-01 lost an item at byte 10,834 that way). Leaves `st.gone` as the returned ends shed (LD1).
struct PagePlan
{
    std::vector<std::size_t> ends;
    bool                     wholeFirst = false;
};
[[nodiscard]] inline PagePlan planPages( Stream& st, const PageAsk& ask )
{
    PagePlan plan{ .ends = pageEnds( st.cuts, ask.pageBytes ) };
    if( plan.ends.size() < 2 )
    {
        return plan;
    }
    plan.wholeFirst = ask.coreLegend && wholeToday( st, ask, plan.ends );
    if( ask.coreLegend && !plan.wholeFirst )
    {
        plan.ends = coreEnds( st, ask, std::move( plan.ends ) );   // θ5 refill
    }
    st.gone = shedFor( st, plan.ends );
    return plan;
}
// SIZE-PAGE THE PAGE BUDGET (forpagebudgetswitch.h). Page 1 as the default DELIVERS it when it ends at cut `last` (npos: the plan's own whole
// answer): paged, priced, rows as lines (ALWAYS the line form, so the cut does not depend on --rows=), plus what the caller appends after
// paging (reserveBytes).
[[nodiscard]] inline std::size_t deliveredWhole( const Stream& st, const PageAsk& ask )
{
    std::string w( st.view );
    wholeForDelivery( w, st, ask );
    if( ask.pointBodies && ask.bodyPointers )
    {
        ask.bodyPointers( w );
    }
    (void)rowlines::encodeRows( w, rowlines::kRowsLines );
    return w.size() + ask.reserveBytes;
}
[[nodiscard]] inline std::size_t deliveredBytes( Stream& st, const PageAsk& ask, std::size_t last )
{
    const std::vector<std::size_t> ends = pageEnds( st.cuts, ask.pageBytes, last );
    return ends.size() == 1 ? deliveredWhole( st, ask ) : deliveredFirstPage( st, ask, ends ) + ask.reserveBytes;
}
// TODAY'S page 1 as delivered: the full legend, the default row page (pageEnds without a first end), no cap, plus reserveBytes — the
// page 1 the answer is served without the page budget (a whole answer when it is one page). Leaves `st.gone` stale (capPlan resets it).
[[nodiscard]] inline std::size_t todayBytes( Stream& st, const PageAsk& ask )
{
    PageAsk today    = ask;
    today.coreLegend = false;
    today.capBytes   = 0;
    today.capPercent = 0;
    return deliveredBytes( st, today, std::string_view::npos );   // npos: the default row page, no first end
}
// The cap in bytes: capBytes, else capPercent of today's page 1 (never 0: a cap that rounds to nothing still holds the first cut).
[[nodiscard]] inline std::size_t capOf( Stream& st, const PageAsk& ask )
{
    return ask.capBytes > 0 ? ask.capBytes : std::max<std::size_t>( 1, todayBytes( st, ask ) * ask.capPercent / 100 );
}
// Page 1 of `plan` as served under `ask` (its cap stated), with reserveBytes; a fixed point, since the cap's digits are
// bytes of the page. Leaves `st.gone` as plan.ends shed.
[[nodiscard]] inline std::size_t plannedFirstBytes( Stream& st, const PageAsk& ask, const PagePlan& plan )
{
    PageAsk a = ask;
    for( std::size_t n = deliveredFirstPage( st, a, plan.ends ) + ask.reserveBytes; n > a.capBytes; n = deliveredFirstPage( st, a, plan.ends ) + ask.reserveBytes )
    {
        a.capBytes = n;
    }
    st.gone = shedFor( st, plan.ends );
    return a.capBytes;
}
// The plan under the cap: page 1 ends at the LAST cut whose delivered page fits capBytes (at least the first cut: a unit larger than the
// cap is served whole, as a unit larger than a page is), and never later than it ends without the cap. An answer served whole that does
// not fit is paged. Deterministic in the document and the ask, so every page of one answer computes the same ends. Leaves `st.gone` as
// the returned ends shed (LD1).
[[nodiscard]] inline PagePlan capPlan( Stream& st, const PageAsk& ask, PagePlan plan )
{
    const bool        whole  = plan.ends.size() == 1 || plan.wholeFirst;
    const std::size_t maxCut = whole ? st.cuts.size() - 1 : plan.ends[ 0 ];
    if( ( whole ? deliveredWhole( st, ask ) : deliveredBytes( st, ask, maxCut ) ) <= ask.capBytes )
    {
        st.gone = shedFor( st, plan.ends );
        return plan;
    }
    std::size_t lo = 0, hi = maxCut;   // the answer: the largest cut in [0, maxCut) that fits, or 0
    while( lo + 1 < hi )
    {
        const std::size_t mid = lo + ( hi - lo ) / 2;
        ( deliveredBytes( st, ask, mid ) <= ask.capBytes ? lo : hi ) = mid;
    }
    PagePlan capped{ .ends = pageEnds( st.cuts, ask.pageBytes, lo ) };
    st.gone = shedFor( st, capped.ends );
    return capped;
}
// X2 INLINE-GUARD 3a: PageResult::inlineCapBytes for the plan served under `ask`.
[[nodiscard]] inline std::size_t servedInlineCap( const PageAsk& ask ) noexcept
{
    return ask.inlineCapped ? ask.capBytes : ask.inlineCapBytes;
}
// The answer served whole: unchanged, or under the core posture with the core legend (θ5).
[[nodiscard]] inline PageResult servedWhole( std::string& doc, const Stream& st, const PageAsk& ask, std::size_t pages )
{
    wholeForDelivery( doc, st, ask );
    return { .outcome = PageResult::Outcome::Whole, .pages = pages, .pointBodies = ask.pointBodies, .classCapBytes = ask.classCap ? ask.capBytes : 0,
             .inlineCapBytes = servedInlineCap( ask ) };
}
} // namespace detail

// ES (lane RT2, results/RT2_ROUTE_1118/PREREG.md §ES): page 1 ENDED EARLY, right after stream block `blockIdx`, because that
// block proved itself complete (the caller's test). It is still a page of THIS answer and says so the AF1-fix way: page="1"
// pages=N (the answer's own pagination at this size), withheld_bytes= every row byte it does not carry, deferred= every section
// that starts later, plus early="proven". Its legend is `blockLegend` (the clause the block needs, from the caller) and the early
// page's own clause — not the whole document legend. Its next= is the FULL page 1 (a spelled --page-bytes never ends early), so
// no row is more than one call away. nullopt: not a pageable answer-first document, or nothing would be saved.
[[nodiscard]] inline std::optional<std::string> earlyFirstPage( std::string_view doc, const PageAsk& ask, std::size_t blockIdx, std::string_view blockLegend )
{
    const std::optional<detail::Stream> st = ask.pageBytes == 0 ? std::nullopt : detail::readStream( doc );
    if( !st || blockIdx >= st->streamBlocks || st->blocks[ blockIdx ].comment )
    {
        return std::nullopt;
    }
    const std::size_t      pages    = detail::pageEnds( st->cuts, ask.pageBytes ).size();
    const detail::Cut      end{ st->blocks[ blockIdx ].end, std::string_view::npos };
    const std::string_view rootOpen = doc.substr( st->openAt, st->openEnd - st->openAt );
    std::string out = "<ctx";
    for( const std::string_view name : { "task", "at", "schema", "est_tokens" } )
    {
        out.append( detail::rootAttr( rootOpen, name ) );
    }
    out += " page=\"1\" pages=\"" + std::to_string( pages ) + "\" withheld_bytes=\"" + std::to_string( st->cuts.back().at - end.at ) + "\" early=\"proven\"";
    out += detail::sectionAttrs( *st, end );
    out += nextAttrXml( std::string( ask.call ) + " --page-bytes=" + std::to_string( ask.pageBytes ) + ":1" );
    out += '>';
    out.append( doc.substr( st->openEnd + 1, end.at - ( st->openEnd + 1 ) ) );
    out.append( blockLegend );
    out += "<!-- page=1 early=proven: an answer-first page 1 ENDED EARLY after its first block, because that block proved itself"
           " complete (shown= equals total=, nothing capped, and no evidence of a miss was found); pages= the answer's pages at "
         + std::to_string( ask.pageBytes ) + " B, withheld_bytes= its row bytes not on this page, deferred= the sections that start"
           " later; est_tokens= prices this page; root next= is the FULL page 1, whose own next= is page 2 -->";
    out += "</ctx>";
    if( out.size() >= doc.size() )
    {
        return std::nullopt;
    }
    detail::pricePage( out );
    return out;
}

namespace detail
{
// SIZE-PAGE: the plan of `st` and the ask it is served under. The cap in bytes is the number the root's budget_bytes= states. It caps
// PAGED answers only: an answer the default serves WHOLE is not capped and keeps the payload target its budget_bytes= states (measured:
// a percent cap cut whole 5-6 KB answers and lost their items, mf1-fastify-02, mf1-fzf-05). At the default share (100 %) the cap is
// today's page 1, or the plan's page 1 as served with the cap stated when it is larger, so the cap never removes a row today serves
// (measured: any share below lost θ5's refill rows, RESUME step 9). Below 100 % (a measurement arm) the cap cuts.
// CLASS-BUDGET (forpagebudgetswitch.h): page 1 within its question class's cap (asked.capBytes, stated by budget_bytes=). Today's plan is
// the start; while page 1 as served is over the cap it degrades in order — (1) the core legend to its pointer, (2) the bodies to pointer
// rows, (3) rows from the end at a row boundary (capPlan: never later than today's page 1 ends, so every cut row is on page 2; first, a
// who-calls lookup may lead with its answer block, PageAsk::leadForCut). Step 3 never cuts the act line: a page 1 that ends before it
// carries it after its last row and is held to the cap with it, so the row before it is cut instead (ACT-KEEP, actCarried). A page
// already within the cap is today's page with the cap stated. An answer served whole is paged only when the steps do not bring it under.
[[nodiscard]] inline std::pair<PagePlan, PageAsk> classPlan( Stream& st, const PageAsk& asked )
{
    PageAsk ask       = asked;
    ask.capBytes      = 0;
    ask.capPercent    = 0;
    ask.legendPointer = false;
    ask.pointBodies   = false;
    PagePlan plan     = planPages( st, ask );   // today's page 1
    ask.capBytes      = asked.capBytes;
    const bool whole  = plan.ends.size() == 1 || plan.wholeFirst;
    ask.todayEnd      = whole ? st.closeAt : st.cuts[ plan.ends.front() ].at;
    const auto fits   = [ & ]
    {
        return ( whole ? deliveredWhole( st, ask ) : deliveredFirstPage( st, ask, plan.ends ) + ask.reserveBytes ) <= ask.capBytes;
    };
    bool fit = fits();
    if( !fit && ask.coreLegend )
    {
        ask.legendPointer = true;   // (1)
        fit               = fits();
    }
    if( !fit && ask.bodyPointers )
    {
        ask.pointBodies = true;   // (2)
        fit             = fits();
    }
    if( fit )
    {
        st.gone = shedFor( st, plan.ends );
        return { std::move( plan ), ask };
    }
    ask.rowsCut = true;
    plan = capPlan( st, ask, std::move( plan ) );   // (3)
    if( plan.ends.size() > 1 && !plan.wholeFirst )
    {
        ask.capBytes = std::max( ask.capBytes, plannedFirstBytes( st, ask, plan ) );   // a first cut over the cap is served whole, its size stated
    }
    return { std::move( plan ), ask };
}

[[nodiscard]] inline std::pair<PagePlan, PageAsk> budgetedPlan( Stream& st, const PageAsk& asked )
{
    if( asked.classCap && asked.capBytes > 0 )
    {
        return classPlan( st, asked );
    }
    PageAsk ask    = asked;
    ask.capBytes   = 0;
    ask.capPercent = 0;
    PagePlan plan  = planPages( st, ask );
    const bool atDefault = asked.capBytes == 0 && asked.capPercent >= 100;
    const bool whole = plan.ends.size() == 1 || plan.wholeFirst;
    if( ( asked.capBytes == 0 && asked.capPercent == 0 ) || ( whole && asked.capBytes == 0 ) )
    {
        return { std::move( plan ), ask };
    }
    ask.capBytes = capOf( st, asked );
    if( atDefault )
    {
        ask.capBytes = std::max( ask.capBytes, plannedFirstBytes( st, ask, plan ) );
    }
    plan = capPlan( st, ask, std::move( plan ) );   // page 1 fits the page budget
    if( !atDefault && plan.ends.size() > 1 && !plan.wholeFirst )
    {
        // an arm's cap below the first cut cannot hold: page 1 is that cut, served whole as a unit larger than a page is, and the
        // stated cap is raised to it so budget_bytes= stays true (CR #759); a cap a cut fits is unchanged
        ask.capBytes = std::max( ask.capBytes, plannedFirstBytes( st, ask, plan ) );
    }
    return { std::move( plan ), ask };
}

// The plan of `doc` (budgetedPlan). CLASS-BUDGET step 3a: when page 1 has to cut rows, the caller's leadForCut may reorder the whole
// answer once; the plan is then made again on the reordered answer, which `doc` and `st` now hold.
[[nodiscard]] inline std::pair<PagePlan, PageAsk> answerPlan( std::string& doc, std::optional<Stream>& st, const PageAsk& asked )
{
    std::pair<PagePlan, PageAsk> planned = budgetedPlan( *st, asked );
    if( !planned.second.rowsCut || !asked.leadForCut ) { return planned; }
    std::string led = doc;
    if( !asked.leadForCut( led, planned.second.todayEnd ) ) { return planned; }
    doc.swap( led );
    if( std::optional<Stream> reread = readStream( doc ) )
    {
        st = std::move( reread );
        return budgetedPlan( *st, asked );
    }
    doc.swap( led );   // the reordered answer is not a stream this pass reads: the plan as it was (st still views `doc`'s bytes)
    return planned;
}
// X2 INLINE-GUARD 3a SPILL: the plan `planned` (budgetedPlan's), with page 1 held to ask.inlineCapBytes. A page 1 within it — every
// default-posture page, and any answer that never spilled — is returned unchanged, so nothing under the cap moves a byte. A page 1
// over it is re-cut by the page budget's own cut (capPlan: the last cut that fits, never later than the plan's page 1 ends), and the
// root's budget_bytes= states the cap; every later page is the same window from the new page 1 end, so the pages joined are the whole
// answer. A first unit larger than the cap is served whole, its size stated (as a unit larger than a page is).
[[nodiscard]] inline std::pair<PagePlan, PageAsk> inlineCapPlan( Stream& st, std::pair<PagePlan, PageAsk> planned )
{
    auto& [ plan, ask ] = planned;
    if( ask.inlineCapBytes == 0 )
    {
        return planned;
    }
    const bool        whole  = plan.ends.size() == 1 || plan.wholeFirst;
    const std::size_t served = whole ? deliveredWhole( st, ask ) : deliveredFirstPage( st, ask, plan.ends ) + ask.reserveBytes;
    st.gone                  = shedFor( st, plan.ends );
    if( served <= ask.inlineCapBytes )
    {
        return planned;
    }
    ask.capBytes     = ask.inlineCapBytes;
    ask.capPercent   = 0;
    ask.inlineCapped = true;
    plan             = capPlan( st, ask, std::move( plan ) );
    if( plan.ends.size() > 1 && !plan.wholeFirst )
    {
        ask.capBytes = std::max( ask.capBytes, plannedFirstBytes( st, ask, plan ) );
    }
    return planned;
}

struct PageOneLiteralSources
{
    std::size_t shown = 0;
    std::size_t firstWithheld = std::string_view::npos;
};

[[nodiscard]] inline PageOneLiteralSources pageOneLiteralSources( const Stream& st, const PagePlan& plan, const PageAsk& ask )
{
    if( plan.ends.size() == 1 || plan.wholeFirst )
    {
        return {};
    }
    const Cut& end = st.cuts[ plan.ends.front() ];
    PageOneLiteralSources sources;
    for( const auto& block : st.blocks )
    {
        if( block.name != "lit" ) { continue; }
        const auto rows = answerfirst::childBlocks( st.view, block.begin, block.end );
        const auto withheld = std::ranges::find_if( rows, [ &end ]( const auto& row ) { return row.name == "ls" && row.end > end.at; } );
        sources.shown += std::ranges::count( rows.begin(), withheld, "ls", &answerfirst::Block::name );
        if( withheld != rows.end() )
        {
            sources.firstWithheld = withheld->begin;
            return pageSavesBytes( firstPage( st, ask, end, plan.ends.size() ).size(), st.view.size(), ask ) ? sources : PageOneLiteralSources{};
        }
    }
    return sources;
}

// Only touch literal blocks that precede or contain the first withheld source row. Each block's optional locations are a suffix.
[[nodiscard]] inline std::string omitLocationsBefore( const Stream& st, std::size_t firstWithheld )
{
    std::string         shorter;
    std::size_t         copied = 0, legendAt = std::string_view::npos;
    const auto          view = st.view;
    for( const auto& block : st.blocks )
    {
        if( block.begin >= firstWithheld ) { break; }
        if( literalLocationLegend( view, block ) )
        {
            legendAt = block.begin;
            continue;
        }
        // readStream associates the legend with the next non-comment block, which must be a <lit>.
        if( block.name != "lit" || legendAt == std::string_view::npos ) { continue; }
        const std::size_t ownLegend = legendAt;
        legendAt = std::string_view::npos;
        const auto rows = answerfirst::childBlocks( view, block.begin, block.end );
        const auto location = std::ranges::find( rows, "lo", &answerfirst::Block::name );
        if( location == rows.end() ) { continue; }
        const std::string_view tag = openTagOf( view, block );
        const std::size_t oldSize = tag.rfind( " bytes=\"" );
        if( oldSize == std::string_view::npos ) { continue; }
        std::string literal( tag.substr( 0, oldSize ) );
        const std::size_t innerAt = block.begin + tag.size();
        lit_detail::finishLiteralElement( literal, view.substr( innerAt, location->begin - innerAt ), {} );
        shorter.append( view.substr( copied, ownLegend - copied ) );
        const std::size_t afterLegend = ownLegend + kForLiteralOtherLegend.size();
        shorter.append( view.substr( afterLegend, block.begin - afterLegend ) );
        shorter += literal;
        copied = block.end;
    }
    if( copied > 0 ) { shorter.append( view.substr( copied ) ); }
    return shorter;
}

// Replan every requested page from the same document. Keep an omission only if it buys a source row on page 1.
inline void preferLiteralSources( std::string& doc, std::optional<Stream>& st, const PageAsk& asked, std::pair<PagePlan, PageAsk>& planned )
{
    if( !doc.contains( kForLiteralOtherLegend ) ) { return; }
    auto sources = pageOneLiteralSources( *st, planned.first, planned.second );
    PageAsk trialAsk = asked;
    trialAsk.loOmitted = true;   // price the disclosure during planning, before a page is selected for delivery
    while( sources.firstWithheld != std::string_view::npos )
    {
        std::string shorter = omitLocationsBefore( *st, sources.firstWithheld );
        if( shorter.empty() ) { return; }
        auto trial = readStream( shorter );
        if( !trial ) { return; }
        auto trialPlan = inlineCapPlan( *trial, answerPlan( shorter, trial, trialAsk ) );
        const auto trialSources = pageOneLiteralSources( *trial, trialPlan.first, trialPlan.second );
        if( trialSources.firstWithheld != std::string_view::npos && trialSources.shown <= sources.shown ) { return; }
        doc.swap( shorter );
        st = std::move( trial );
        planned = std::move( trialPlan );
        sources = trialSources;
    }
}
}   // namespace detail

// Cut one finished answer-first --for document to the asked page, in place. See the header.
inline PageResult pageAnswer( std::string& doc, const PageAsk& asked )
{
    std::optional<detail::Stream> st = asked.pageBytes == 0 ? std::nullopt : detail::readStream( doc );
    if( !st ) { return {}; }
    auto planned = detail::inlineCapPlan( *st, detail::answerPlan( doc, st, asked ) );   // 3a SPILL: within the inline cap
    detail::preferLiteralSources( doc, st, asked, planned );
    const auto& [ plan, ask ] = planned;
    const std::vector<std::size_t>& ends  = plan.ends;
    const std::size_t               pages = ends.size();
    if( ask.page == 0 || ask.page > pages || ( pages == 1 && ask.page != 1 ) ) { return { PageResult::Outcome::PastLast, pages }; }
    if( ask.loOmitted ) { DISCLOSE( planned.second, PageAsk::DisclosureWhy::LiteralLocationsOmitted ); }
    if( pages == 1 || ( plan.wholeFirst && ask.page == 1 ) ) { return detail::servedWhole( doc, *st, ask, pages ); }
    const detail::Cut& end = st->cuts[ ends[ ask.page - 1 ] ];
    std::string out = ask.page == 1 ? detail::firstPage( *st, ask, end, pages )
                                    : detail::continuationPage( *st, ask, st->cuts[ ends[ ask.page - 2 ] ], end, pages, st->cuts[ ends[ 0 ] ].at );
    if( ask.page == 1 && !detail::pageSavesBytes( out.size(), doc.size(), ask ) ) { return detail::servedWhole( doc, *st, ask, pages ); }
    detail::pricePage( out );
    doc.swap( out );
    return { .outcome = PageResult::Outcome::Paged, .pages = pages, .pointBodies = ask.page == 1 && ask.pointBodies,
             .classCapBytes = ask.classCap ? ask.capBytes : 0, .inlineCapBytes = detail::servedInlineCap( ask ), .rowsCut = ask.rowsCut };
}

}   // namespace rw::forpages
