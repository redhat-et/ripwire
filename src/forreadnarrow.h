// forreadnarrow.h — READ-NARROW-A's WRITER (lane READ-NARROW-A, 0.7.1; the switch and the WHY: forreadnarrowswitch.h).
//
// DECORATIONS NEVER DISPLACE CONTENT. A sigs pointer row (forfilesyms.h tailPointerText) is made exactly as with the switch off and its
// replaced row's range is only logged (rangeLog). The answer is planned, paged, fitted and priced as the switched-off one, so it holds
// the same rows and is cut at the same place. Only then, on the finished page, decoratePointers writes the logged ranges:
//   element form  <t p="P" sym="S" …/>   gains  l="L" e="E" right after sym= (before r=, so RANKSEQ's elision reads as before);
//   line form     P S<tab>k=v            becomes P L-E S<tab>k=v (a SPACE before L: 'P:L-E N' with no signature is a sigx short <d>),
//                 and the page gains kRangedPointerClause, which defines that line, right after the row-lines clause.
// In page order (rank order: lowest-ranked pointers last), as long as the page stays within its stated ceiling: budget_bytes= (the
// page-1 cap on a paged page, every byte the page serves, in the line form: a page served in elements takes the ranges its line form
// would), and/or a token budget against est_tokens= plus the held blocks. A page with
// no stated ceiling (a whole answer) takes every range. est_tokens= gains the element-form price of the ranges written, as it prices the element form, so a token budget
// at the unbudgeted answer's est_tokens= still returns that answer byte for byte (TOKEN-BUDGET-MONOTONE).
// A pointer whose p= and sym= name two different logged ranges (two same-named symbols in one file) gets none: no guess.
// Gate: test/readnarrowacheck.sh.
#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "forreadnarrowswitch.h"   // rangeLog — the ranges tailPointerText logged
#include "forpages.h"              // detail::rootPriceSpan — the page's as-delivered price split (pricePage's reader)
#include "forrowlines.h"           // kRowLinesClause / unescaped — the line form the clause follows, and its value spelling
#include "serialize.h"             // tokensForEmittedBytes / kBytesPerTokenDefault — est_tokens='s markup rate
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

namespace rw::readnarrow
{

// The line a pointer gets when it carries its row's range. A clause of its own, after kRowLinesClause, so that one stays whole and a
// --legend=ref session (legendseen.h, which removes only text that IS an entry) still drops it; written only on a page holding such a line.
inline constexpr std::string_view kRangedPointerClause = "<!-- 'P L-E SYMS' is <t p=P sym=SYMS l=L e=E/> -->";

// What a page may grow to: npos is no ceiling. `elementsServed`: the page is served in elements while `bytes` counts its LINE form
// (budget_bytes=, forpages.h deliveredFirstPage), so the fit is made on that form and the elements take the same ranges.
struct PageCeiling
{
    std::size_t bytes          = std::string_view::npos;
    std::size_t tokens         = std::string_view::npos;
    bool        elementsServed = false;
};

namespace detail
{
// One logged range, keyed both as a row spells it (escaped) and as a line spells it (unescaped); ambiguous when its key logged two ranges.
struct Range
{
    std::string p, sym, rawP, rawSym, line, endLine;
    bool        ambiguous = false;
};
[[nodiscard]] inline std::vector<Range> loggedRanges()
{
    std::vector<Range> out;
    for( const LoggedRange& r : rangeLog() )
    {
        out.push_back( { r.p, r.sym, rowlines::unescaped( r.p ), rowlines::unescaped( r.sym ), r.line, r.endLine } );
    }
    std::ranges::sort( out, []( const Range& a, const Range& b ) { return std::tie( a.p, a.sym, a.line, a.endLine ) < std::tie( b.p, b.sym, b.line, b.endLine ); } );
    out.erase( std::ranges::unique( out, []( const Range& a, const Range& b ) { return a.p == b.p && a.sym == b.sym && a.line == b.line && a.endLine == b.endLine; } ).begin(), out.end() );
    for( std::size_t i = 0; i + 1 < out.size(); ++i )
    {
        if( out[ i ].p == out[ i + 1 ].p && out[ i ].sym == out[ i + 1 ].sym ) { out[ i ].ambiguous = out[ i + 1 ].ambiguous = true; }
    }
    return out;
}
// The unambiguous range logged for (p, sym), as a row (`raw` false) or a line (`raw` true) spells them; nullptr when there is none.
[[nodiscard]] inline const Range* rangeOf( const std::vector<Range>& ranges, std::string_view p, std::string_view sym, bool raw ) noexcept
{
    const auto it = std::ranges::find_if( ranges, [ & ]( const Range& r ) { return ( raw ? r.rawP : r.p ) == p && ( raw ? r.rawSym : r.sym ) == sym; } );
    return it == ranges.end() || it->ambiguous ? nullptr : &*it;
}

// One place a range goes: `at` in the page, `text` inserted there, `elementBytes` the l= e= it is in the element form (est_tokens='s price).
struct Site
{
    std::size_t at = 0;
    std::string text;
    std::size_t elementBytes = 0;
    bool        line = false;
};
[[nodiscard]] inline std::string elementRange( const Range& r ) { return " l=\"" + r.line + "\" e=\"" + r.endLine + "\""; }

// The element pointer `<t p="P" sym="S"` opening at `at` as a site, when it is not already ranged and (P, S) has a logged range.
inline void elementSite( std::string_view doc, std::size_t at, const std::vector<Range>& ranges, std::vector<Site>& sites )
{
    constexpr std::string_view open = "<t p=\"", symAttr = "\" sym=\"";
    const std::size_t          pEnd = doc.find( '"', at + open.size() );
    if( pEnd == std::string_view::npos || doc.substr( pEnd, symAttr.size() ) != symAttr ) { return; }
    const std::size_t symEnd = doc.find( '"', pEnd + symAttr.size() );
    if( symEnd == std::string_view::npos || doc.substr( symEnd + 1 ).starts_with( " l=\"" ) ) { return; }
    if( const char c = doc[ pEnd + symAttr.size() ]; strkern::isAsciiDigit( c ) ) { return; }   // as lineSite: both forms take the same ranges
    const Range* r = rangeOf( ranges, doc.substr( at + open.size(), pEnd - at - open.size() ), doc.substr( pEnd + symAttr.size(), symEnd - pEnd - symAttr.size() ), false );
    if( r != nullptr ) { sites.push_back( { symEnd + 1, elementRange( *r ), elementRange( *r ).size(), false } ); }
}
// A CDATA that starts at `c` is a <sigs> or <tail> section's rows (the line form puts its CDATA right after the section's open tag).
[[nodiscard]] inline bool rowSectionCdata( std::string_view doc, std::size_t c ) noexcept
{
    const std::size_t      lt  = c == 0 ? std::string_view::npos : doc.rfind( '<', c - 1 );
    const std::string_view tag = lt == std::string_view::npos ? std::string_view() : doc.substr( lt, 6 );
    return tag == "<sigs " || tag == "<sigs>" || tag == "<tail " || tag == "<tail>";
}
// The line [ls, le) as a site, when it is a pointer line `P S` (then a tab or the line's end) with a logged range. S never starts
// with a digit, so the range in front of it reads back unambiguously.
inline void lineSite( std::string_view doc, std::size_t ls, std::size_t le, const std::vector<Range>& ranges, std::vector<Site>& sites )
{
    const std::string_view head  = doc.substr( ls, std::min( doc.find( '\t', ls ), le ) - ls );
    const std::size_t      space = head.find( ' ' );
    if( space == std::string_view::npos || space + 1 >= head.size() || strkern::isAsciiDigit( head[ space + 1 ] ) ) { return; }
    const Range* r = rangeOf( ranges, head.substr( 0, space ), head.substr( space + 1 ), true );
    if( r != nullptr ) { sites.push_back( { ls + space + 1, r->line + "-" + r->endLine + " ", elementRange( *r ).size(), true } ); }
}
// Line-form pointers: every pointer line in the ONE CDATA opening at `c`, a <sigs> or <tail> section's rows.
inline void sectionLineSites( std::string_view doc, std::size_t c, const std::vector<Range>& ranges, std::vector<Site>& sites )
{
    constexpr std::string_view cdata = "<![CDATA[", cdataEnd = "]]>";
    const std::size_t          end   = doc.find( cdataEnd, c );
    for( std::size_t ls = c + cdata.size(); end != std::string_view::npos && ls < end; )
    {
        const std::size_t le = std::min( doc.find( '\n', ls ), end );
        lineSite( doc, ls, le, ranges, sites );
        ls = le + 1;
    }
}
// Every pointer on the page, in both forms: one walk over its markup that steps over each CDATA and comment whole, so a served body
// or signature that spells a pointer row, a <sigs> CDATA or a clause stays as on disk. Of the CDATA, only a <sigs> or <tail>
// section's own is read, as its rows (line form); an element `<t p="` is read only as markup (element form).
inline void pointerSites( std::string_view doc, const std::vector<Range>& ranges, std::vector<Site>& sites )
{
    for( std::size_t at = doc.find( '<' ); at != std::string_view::npos; at = doc.find( '<', at + 1 ) )
    {
        const std::size_t past = rowlines::inertEnd( doc, at, doc.size() );
        if( past == 0 )
        {
            if( doc.substr( at ).starts_with( "<t p=\"" ) ) { elementSite( doc, at, ranges, sites ); }
            continue;
        }
        if( doc.substr( at ).starts_with( "<![CDATA[" ) && rowSectionCdata( doc, at ) ) { sectionLineSites( doc, at, ranges, sites ); }
        at = past - 1;   // past > at: search on from its end
    }
}
// Where the comment `comment` opens as markup on the page, not as text inside a CDATA or another comment (a served body may spell
// a clause: forreadnarrow.h's own kRangedPointerClause does); npos when the page has none.
[[nodiscard]] inline std::size_t markupCommentAt( std::string_view doc, std::string_view comment ) noexcept
{
    for( std::size_t at = doc.find( '<' ); at != std::string_view::npos; at = doc.find( '<', at + 1 ) )
    {
        if( doc.substr( at ).starts_with( comment ) ) { return at; }
        if( const std::size_t past = rowlines::inertEnd( doc, at, doc.size() ); past != 0 ) { at = past - 1; }
    }
    return std::string_view::npos;
}

// The root open tag's attribute `name` as a number, and where its digits are; npos when the root has none.
struct RootNumber
{
    std::size_t value = std::string_view::npos, at = 0, len = 0;
};
[[nodiscard]] inline RootNumber rootNumber( std::string_view doc, std::string_view name )
{
    const std::size_t rootEnd = doc.find( '>' );
    const std::string key     = " " + std::string( name ) + "=\"";
    const std::size_t k       = doc.substr( 0, rootEnd ).find( key );
    if( rootEnd == std::string_view::npos || k == std::string_view::npos ) { return {}; }
    RootNumber n{ 0, k + key.size(), 0 };
    for( ; n.at + n.len < rootEnd && strkern::isAsciiDigit( doc[ n.at + n.len ] ); ++n.len ) { n.value = n.value * 10 + std::size_t( doc[ n.at + n.len ] - '0' ); }
    return n.len == 0 ? RootNumber{} : n;
}
}   // namespace detail

// The cap a PAGED page states: budget_bytes= on a root with page= is SIZE-PAGE's cap on every byte the page serves. On a whole
// answer budget_bytes= is the compact route's target, which the answer may pass (it is not a ceiling), so none. `rows`: --rows= as
// typed (Config::rowsSpec), the form the page was served in (rowlines::rowLinesOn).
[[nodiscard]] inline PageCeiling statedCeiling( std::string_view doc, std::string_view rows )
{
    const bool paged = detail::rootNumber( doc, "page" ).value != std::string_view::npos;
    return { .bytes          = paged ? detail::rootNumber( doc, "budget_bytes" ).value : std::string_view::npos,
             .elementsServed = paged && !rowlines::rowLinesOn( rows ) };
}
// A token budget's ceiling on est_tokens=: the budget less what the fit also charges against it (the held blocks' price,
// forbudgetfit.h forHeldBlocksPrice), so est_tokens= plus the held blocks stays within the budget as the fit holds it.
[[nodiscard]] inline PageCeiling tokenCeiling( std::size_t budgetTokens, std::size_t heldTokens ) noexcept
{
    return { .tokens = budgetTokens > heldTokens ? budgetTokens - heldTokens : 0 };
}
// A whole answer's ceiling: tokenCeiling under a token budget, none without one (budgetTokens 0).
[[nodiscard]] inline PageCeiling budgetCeiling( std::size_t budgetTokens, std::size_t heldTokens ) noexcept
{
    return budgetTokens > 0 ? tokenCeiling( budgetTokens, heldTokens ) : PageCeiling{};
}

namespace detail
{
// How many of `sites` (in page order) the page takes within `ceiling`, and the est_tokens= it then states.
struct Fit
{
    std::size_t taken = 0, est = std::string_view::npos;
    bool        anyLine = false;   // a line-form site is taken: the page needs kRangedPointerClause
};
// The root's est_tokens= and what that number was converged from (priced markup bytes and body tokens), kept only when they reproduce
// the number. With them a price with ranges is the root's own fixpoint over the added element bytes, ONE rounding as the switched-off
// root's; without them, the number plus the added bytes' own rounded price, which reads one token over that on some byte residues
// (estchargecheck #11 A9/A10, actlinecheck (G): every root-path residue). The caller's ledger is tried first: the render's (CLI, every
// unpaged path and both orders, so --legend=first stays a byte permutation of the answer-first answer), MCP `for`'s answerPrice (a
// <syms> block rides unpriced there, so the page alone cannot say what was priced). Then the page's own as-delivered split: a page
// re-priced afresh by pricePage reproduces it. `elementGap`: the bytes the page's element form holds over it (a page served in lines,
// rowlines::encodeRows' saving; 0 for the element form itself): the split is then the element form's, the one its RIPWIRE_NO_ROWLINES=1
// twin reproduces, so both forms state one est_tokens= (rowlinescheck L8) on every byte residue.
struct StatedPrice
{
    RootNumber                      est;
    std::optional<PricedRootInputs> from;
};
// Match pricePage (forpages.h): charge markup at the markup rate and <bodies> at the body rate. Exclude literal location bytes.
[[nodiscard]] inline std::optional<PricedRootInputs> asDeliveredInputs( std::string_view doc )
{
    const std::optional<forpages::detail::RootPriceSpan> span = forpages::detail::rootPriceSpan( doc );
    if( !span ) { return std::nullopt; }
    return PricedRootInputs{ .markupBytes = doc.size() - span->attrLen - span->bodyBytes - span->locationBytes,
                             .bodyTokens  = span->bodyBytes > 0 ? tokensForEmittedBytes( span->bodyBytes, kBytesPerTokenBody ) : 0 };
}
[[nodiscard]] inline StatedPrice statedPrice( std::string_view doc, const PricedRootInputs* from, std::ptrdiff_t elementGap = 0 )
{
    StatedPrice p{ .est = rootNumber( doc, "est_tokens" ), .from = std::nullopt };
    const auto  reproduces = [ & ]( const PricedRootInputs& in )
    {
        std::size_t n = 0;
        (void)pricedRootAttrTokens( in.markupBytes, kBytesPerTokenDefault, in.bodyTokens, &n );
        return n == p.est.value;
    };
    if( p.est.value == std::string_view::npos ) { return p; }
    if( from != nullptr && reproduces( *from ) ) { p.from = *from; return p; }
    std::optional<PricedRootInputs> page = asDeliveredInputs( doc );
    if( page && elementGap != 0 )   // the encode moved only <sigs>/<tail> rows and the clauses: markup bytes, not body bytes
    {
        page->markupBytes = static_cast<std::size_t>( static_cast<std::ptrdiff_t>( page->markupBytes ) + elementGap );
    }
    if( page && reproduces( *page ) ) { p.from = page; }
    return p;
}
[[nodiscard]] inline std::size_t pricedEst( const StatedPrice& price, std::size_t elementBytes )
{
    if( price.est.value == std::string_view::npos ) { return price.est.value; }
    if( !price.from ) { return price.est.value + tokensForEmittedBytes( elementBytes, kBytesPerTokenDefault ); }
    std::size_t n = 0;
    (void)pricedRootAttrTokens( price.from->markupBytes + elementBytes, kBytesPerTokenDefault, price.from->bodyTokens, &n );
    return n;
}
// At most `most` of them.
// What one pass may take: the sites that fit `ceiling`, at most `most` of them, priced through `from` when the caller kept it (StatedPrice).
struct Ask
{
    PageCeiling             ceiling;
    std::size_t             most = std::string_view::npos;
    const PricedRootInputs* from = nullptr;
    std::ptrdiff_t          elementGap = 0;   // statedPrice: the page's element form over its served bytes
};
[[nodiscard]] inline Fit fitSites( std::size_t docBytes, const std::vector<Site>& sites, const StatedPrice& stated, bool clause, const Ask& ask )
{
    const PageCeiling& ceiling = ask.ceiling;
    const RootNumber& est = stated.est;
    Fit               fit{ .est = est.value };
    std::size_t bytes = 0, elementBytes = 0;
    for( const Site& s : sites )
    {
        if( fit.taken == ask.most ) { break; }
        const std::size_t price = pricedEst( stated, elementBytes + s.elementBytes );
        const bool        line  = fit.anyLine || s.line;
        const std::size_t grown = docBytes + bytes + s.text.size() + ( line && clause ? kRangedPointerClause.size() : 0 )
                                + ( price == std::string_view::npos ? 0 : std::to_string( price ).size() - est.len );
        if( grown > ceiling.bytes || ( ceiling.tokens != std::string_view::npos && price > ceiling.tokens ) ) { break; }
        ++fit.taken;
        bytes        += s.text.size();
        elementBytes += s.elementBytes;
        fit.est       = price;
        fit.anyLine   = line;
    }
    return fit;
}
// The first `fit.taken` sites into `doc`, its est_tokens= re-stated, and the clause right after the row-lines clause when a line took one.
inline void writeSites( std::string& doc, const std::vector<Site>& sites, const Fit& fit, RootNumber est, bool clause )
{
    for( std::size_t i = fit.taken; i > 0; --i ) { doc.insert( sites[ i - 1 ].at, sites[ i - 1 ].text ); }   // back to front, no wrap
    if( fit.taken > 0 && est.value != std::string_view::npos ) { doc.replace( est.at, est.len, std::to_string( fit.est ) ); }
    if( !fit.anyLine || !clause ) { return; }
    const std::size_t rows = markupCommentAt( doc, rowlines::kRowLinesClause );
    const std::size_t at   = rows != std::string::npos ? rows + rowlines::kRowLinesClause.size() : doc.rfind( "</ctx>" );
    if( at != std::string::npos ) { doc.insert( at, kRangedPointerClause ); }
}

// `doc`'s sites in page order and how many of them (at most `most`) it takes within `ceiling`.
struct Plan
{
    std::vector<Site> sites;
    StatedPrice       price;
    bool              clause = false;
    Fit               fit;
};
[[nodiscard]] inline Plan planSites( std::string_view doc, const std::vector<Range>& ranges, const Ask& ask )
{
    Plan plan;
    pointerSites( doc, ranges, plan.sites );   // in page order
    plan.price  = statedPrice( doc, ask.from, ask.elementGap );
    plan.clause = markupCommentAt( doc, kRangedPointerClause ) == std::string_view::npos;
    plan.fit    = fitSites( doc.size(), plan.sites, plan.price, plan.clause, ask );
    return plan;
}
// How many ranges a page served in elements takes: as many as its line form takes within the byte ceiling, which counts that form
// (forpages.h deliveredFirstPage cuts on it too). Both forms list the same pointers in the same order, so --rows=elements and
// RIPWIRE_NO_ROWLINES=1 decorate the rows the default answer does, and state its est_tokens= (rowlinescheck L1, L8).
[[nodiscard]] inline std::size_t linesTaken( std::string_view doc, const std::vector<Range>& ranges, const Ask& ask )
{
    std::string lines( doc );
    (void)rowlines::encodeRows( lines, rowlines::kRowsLines );
    Ask asLines = ask;
    asLines.elementGap = static_cast<std::ptrdiff_t>( doc.size() ) - static_cast<std::ptrdiff_t>( lines.size() );   // priced as `doc` is
    return planSites( lines, ranges, asLines ).fit.taken;
}
}   // namespace detail

// Write the logged ranges into the finished page `doc`, in page order, while it stays within `ceiling` (see the header). Returns how
// many it wrote. Switched off, or with nothing logged, it writes none and leaves `doc` as it is. `priced`: what the root's est_tokens=
// was converged from, when the caller kept it current (its ledger); the ranges are then priced by the root's own fixpoint (StatedPrice).
// `elementGap`: for a page served in lines, the bytes its element form holds over it (StatedPrice), so it prices as its twin does.
inline std::size_t decoratePointers( std::string& doc, PageCeiling ceiling, const PricedRootInputs* priced = nullptr, std::ptrdiff_t elementGap = 0 )
{
    if( !readNarrowAOn() || rangeLog().empty() ) { return 0; }
    const std::vector<detail::Range> ranges = detail::loggedRanges();
    detail::Ask                      ask{ .ceiling = ceiling, .most = std::string_view::npos, .from = priced, .elementGap = elementGap };
    if( ceiling.elementsServed && ceiling.bytes != std::string_view::npos )
    {
        ask.most          = detail::linesTaken( doc, ranges, ask );
        ask.ceiling.bytes = std::string_view::npos;   // the element form itself is larger than the line form budget_bytes= counts
    }
    const detail::Plan plan = detail::planSites( doc, ranges, ask );
    detail::writeSites( doc, plan.sites, plan.fit, plan.price.est, plan.clause );
    return plan.fit.taken;
}

}   // namespace rw::readnarrow
