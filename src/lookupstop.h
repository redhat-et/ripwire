// lookupstop.h — S4 STOP-PAGE (0.7.1 terminality chain, STAGE0 §2 + §5; the T6 card re-scoped): a lookup answer whose set is
// EXACT says so in one clause and stops printing what tells the agent to keep looking.
//
// WHY. On the L4 waves (STAGE0 §3) a finished lookup answer was followed by 0.65-1.50 more calls a session, and the follow-ons were
// distrust, not need: who-calls agents grepped `name(` to re-count a right answer printed under counts_floor="1" and three non-zero
// repo-wide gauges; where-defined agents Read the printed row. Those attributes are true of the index (a floor over the modelled
// graph), and they are what the agent reads as "this may be incomplete" even when #866's grade (answergrade.h) has proven the set
// whole: set="exact". The stop page states the grade in words and drops the signals that contradict it — ONLY when it is exact.
//
// THE PAGES (all from the answer AS RENDERED, before the compact dialect rebuilds its legend from the attributes present, so a
// dropped attribute takes its legend reading with it):
//   * --callers=SYM (and a routed who-calls? NO: report-only, STAGE0 §1.4, n = 9): the root's set="exact", no window cut, no row
//     resolved by name alone, and no attribute that names calls outside the rows (declined calls, value uses, slot or pattern
//     dispatch, macro aliases past a cap, untied or contract definitions). Then the repo-wide gauges (graph_ambiguous=
//     graph_unresolved= graph_unindexed=), counts_floor=, the test partition hop_tested= hop_untested= and next= go, and
//     stop="exact: every caller of SYM in the indexed tree; call lines listed." rides the root.
//   * --defs=NAME[,NAME] (and a routed where-defined question, verbs_forroute.h): every <name> set="exact" and no root window.
//     stop="exact: every definition of NAME in the indexed tree, with its lines. Nothing more to find."
//   * --grep=LITERAL (and a routed find-literal question): the root's set="exact" (complete="1": an exhaustive literal scan, no
//     window, no held-back tier). A next= that continues the scan goes; one naming another verb (--uses= of the carrier, --at= of the
//     top hit) is a different question and stays (orch 12-01). stop="complete: every occurrence in the indexed tree."
//   * the --for tiny page of a where-defined question (fortinyshape.h, its lookup form): class="where-defined" grade="exact".
// Never on a floor, a cut, a name-only answer, JSON, columnar or MCP (none carries set=). Both postures serve it: the compact one
// (main.cpp finishCompactCapture) rebuilds its legend from what is left; --legend=full (applyFullStopPage) keeps its prose and adds
// the stop= reading, so the two differ in the legend only (compactlegendcheck (F)).
//
// EXTENSION (orch 12-01: EXPLORATORY-STOP will add orient / change-risk / how-it-works on a page-coverage signal). The stop page is
// CLASS-KEYED: kStopRules holds one StopRule per answer class — its root element, the condition that proves the answer whole, the
// root attributes a proven answer drops, and its stop= clause. A new class adds a row (and its kill switch: each card ships its own
// OFF arm); stop=, its legend reading (compactlegend.h, one row per schema) and test/lookupstopcheck.sh's arms keep their names.
//
// SWITCH. On by default (owner rule: the sealed verdict runs on the lane branch, default ON ships in the same PR); --lookup-stop=off or
// RIPWIRE_LOOKUP_STOP=0 is the kill switch, flag over env both ways (lookupstopswitch.h). Off: every answer byte for byte.
// Gate: test/lookupstopcheck.sh.
#pragma once

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "compactlegend.h"     // findCompactRoot — the root element under the legend comment
#include "lookupstopswitch.h"  // lookupStopOn, the public clause text
#include "serialize.h"         // attrOf
#include "infra/tablelookup.h" // findByField — the rule whose root names the answer

namespace rw::lookupstop
{

namespace detail
{

// Root attributes that name something the rows do not hold: any one keeps the answer a plain page (no stop clause). A value of
// "0" is "none" (grep prints capped="0").
inline constexpr std::string_view kVetoAttrs[] = {
    "capped",       "has_more",     "hits_capped",   "declined_calls",   "declined_iface", "dc_capped",     "value_refs",
    "pattern_dispatch", "slot_calls", "via_macro_capped", "unproven_defs", "impls",         "cross_kind",    "defs_listed",
};

// What a callers stop page drops from its root: the repo-wide resolver gauges, the floor marker, the test partition and the follow-up.
inline constexpr std::string_view kCallersDropped[] = {
    "graph_ambiguous", "graph_unresolved", "graph_unindexed", "counts_floor", "hop_tested", "hop_untested", "next",
};
// What a defs or grep stop page drops: the follow-up.
inline constexpr std::string_view kNextDropped[] = { "next" };
// The follow-ups that continue a grep's own scan (another page of the same search). A grep stop page drops only these: a next= naming
// another verb (--uses= of the carrier, --at= of the top hit) is a different question, not a further search, and stays (orch 12-01).
inline constexpr std::string_view kGrepOwnNext[] = { "--grep=", "--regex=" };

[[nodiscard]] inline bool vetoed( std::string_view open )
{
    return std::ranges::any_of( kVetoAttrs, [ & ]( std::string_view a )
    {
        const std::string_view v = rw::attrOf( open, a );
        return !v.empty() && v != "0";
    } );
}

// Erases ` name="…"` from the open tag at [begin, end) of `doc`; returns the bytes removed.
inline std::size_t eraseAttr( std::string& doc, std::size_t begin, std::size_t end, std::string_view name )
{
    const std::string needle = " " + std::string( name ) + "=\"";
    const std::size_t at     = std::string_view( doc ).substr( begin, end - begin ).find( needle );
    if( at == std::string_view::npos )
    {
        return 0;
    }
    const std::size_t from  = begin + at;
    const std::size_t close = doc.find( '"', from + needle.size() );
    if( close == std::string::npos || close >= end )
    {
        return 0;
    }
    doc.erase( from, close + 1 - from );
    return close + 1 - from;
}

// Every <name q=…> of a defs answer's `body` (the root element on, past its legend comment) is set="exact" (and at least one is
// there): the q= values joined by ", ", else empty.
[[nodiscard]] inline std::string exactDefsNames( std::string_view body )
{
    std::string names;
    for( std::size_t at = body.find( "<name " ); at != std::string_view::npos; at = body.find( "<name ", at + 1 ) )
    {
        const std::size_t      gt  = body.find( '>', at );
        const std::string_view tag = body.substr( at, gt == std::string_view::npos ? std::string_view::npos : gt - at );
        if( rw::attrOf( tag, "set" ) != "exact" || rw::attrOf( tag, "q" ).empty() )
        {
            return {};
        }
        names.append( names.empty() ? "" : ", " ).append( rw::attrOf( tag, "q" ) );
    }
    return names;
}

// Each rule's clause: the stop= text when `body` (the answer from its root element on: the legend comment before it names attributes
// in prose) with root open tag `open` is proven whole, else empty.
[[nodiscard]] inline std::string callersClause( std::string_view body, std::string_view open )
{
    const std::string_view of     = rw::attrOf( open, "of" );
    const bool             byName = body.find( " via=\"name\"" ) != std::string_view::npos;   // belt and braces: the grade already says floor
    if( rw::attrOf( open, "set" ) != "exact" || of.empty() || rw::attrOf( open, "count" ) == "0" || byName )
    {
        return {};
    }
    return std::string( kCallersStopPrefix ).append( of ).append( kCallersStopSuffix );
}
[[nodiscard]] inline std::string defsClause( std::string_view body, std::string_view /*open*/ )
{
    std::string clause = exactDefsNames( body );
    if( !clause.empty() )
    {
        clause.insert( 0, kDefsStopPrefix ).append( kDefsStopSuffix );
    }
    return clause;
}
[[nodiscard]] inline std::string grepClause( std::string_view /*body*/, std::string_view open )
{
    return rw::attrOf( open, "set" ) == "exact" && rw::attrOf( open, "complete" ) == "1" ? std::string( kGrepStop ) : std::string();
}

}   // namespace detail

// ONE ANSWER CLASS's stop page: the root element it is served under, the clause (empty: not proven whole, no stop page), and the root
// attributes a stop page drops.
struct StopRule
{
    std::string_view root;
    std::string ( *clause )( std::string_view body, std::string_view open );
    std::span<const std::string_view> dropped;
    // When non-empty, `dropped`'s next= goes only when it starts with one of these (it continues this class's own search); a next=
    // naming another verb stays. Empty: next= in `dropped` goes whatever it names.
    std::span<const std::string_view> ownNext = {};
};

// The lookup classes (S4). EXPLORATORY-STOP adds its rows here.
inline constexpr StopRule kStopRules[] = {
    { "callers", &detail::callersClause, detail::kCallersDropped },   // who-calls, the callers verb
    { "defs",    &detail::defsClause,    detail::kNextDropped },      // where-defined, the defs verb (direct or routed)
    { "grep",    &detail::grepClause,    detail::kNextDropped, detail::kGrepOwnNext },   // find-literal, the grep verb (direct or routed)
};

// The rule whose root element `doc` (a rendered answer) is served under, else nullptr.
[[nodiscard]] inline const StopRule* stopRuleOf( std::string_view doc ) noexcept
{
    return findByField( kStopRules, &StopRule::root, findCompactRoot( doc ).tag );
}

// THE STOP PAGE of a rendered answer (full dialect, before the compact dialect), in place: when the switch is on, a rule's class serves
// it and the answer is proven whole (no veto attribute, the rule's clause), the rule's anti-stop root attributes go and stop= rides
// the root. Returns whether it did; off, no rule, or not proven, `doc` is untouched.
inline bool applyStopPage( std::string& doc, std::string_view spec )
{
    const StopRule* rule = stopRuleOf( doc );
    if( rule == nullptr || !lookupStopOn( spec ) )
    {
        return false;
    }
    const CompactRootInfo  root   = findCompactRoot( doc );
    const std::string_view open   = std::string_view( doc ).substr( root.openBegin, root.openEnd - root.openBegin );
    const std::string      clause = detail::vetoed( open ) ? std::string() : rule->clause( std::string_view( doc ).substr( root.openBegin ), open );
    if( clause.empty() )
    {
        return false;
    }
    std::size_t end = root.openEnd;
    const bool keepNext = !rule->ownNext.empty() && std::ranges::none_of( rule->ownNext, [ & ]( std::string_view prefix )
    {
        return rw::attrOf( open, "next" ).starts_with( prefix );
    } );
    for( const std::string_view a : rule->dropped )
    {
        if( !( keepNext && a == "next" ) )
        {
            end -= detail::eraseAttr( doc, root.openBegin, end, a );
        }
    }
    const bool selfClosing = end >= 2 && doc[ end - 2 ] == '/';
    doc.insert( end - ( selfClosing ? 2 : 1 ), " stop=\"" + clause + "\"" );
    return true;
}

// The stop page under --legend=full: the same page, and the stop= reading added to the answer's leading legend comment (the full
// prose is fixed text, not rebuilt from the attributes left, so the readings of the dropped attributes stay). Returns whether it did.
inline bool applyFullStopPage( std::string& doc, std::string_view spec )
{
    if( !applyStopPage( doc, spec ) )
    {
        return false;
    }
    const std::size_t close = doc.rfind( "-->", findCompactRoot( doc ).openBegin );
    if( close != std::string::npos )
    {
        doc.insert( close, std::string( kStopReading ).append( ". " ) );
    }
    return true;
}

}   // namespace rw::lookupstop
