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
//   * --defs=NAME[,NAME] (and a routed where-defined question that asks for the definition alone, verbs_forroute.h — DEFS-ROUTE-NOSTOP:
//     nothing after its definition word but a scope): every <name> set="exact" and no root window.
//     stop="exact: every definition of NAME in the indexed tree, with its lines. Nothing more to find."
//   * --grep=LITERAL (and a routed find-literal question): the root's set="exact" (complete="1": an exhaustive literal scan, no
//     window, no held-back tier). A next= that continues the scan goes; one naming another verb (--uses= of the carrier, --at= of the
//     top hit) is a different question and stays (orch 12-01). stop="complete: every occurrence in the indexed tree."
//   * the --for tiny page of a where-defined question (fortinyshape.h, its lookup form): class="where-defined" grade="exact".
// Never on a floor, a cut, a name-only answer, JSON, columnar or MCP (none carries set=). Both postures serve it: the compact one
// (main.cpp finishCompactCapture) rebuilds its legend from what is left; --legend=full (applyFullStopPage) keeps its prose and adds
// the stop= reading, so the two differ in the legend only (compactlegendcheck (F); the impact row too, exploratorystopcheck (E6)).
//
// EXTENSION (orch 12-01: EXPLORATORY-STOP will add orient / change-risk / how-it-works on a page-coverage signal). The stop page is
// CLASS-KEYED: kStopRules holds one StopRule per answer class — its root element, the condition that proves the answer whole, the
// root attributes a proven answer drops, and its stop= clause. A new class adds a row (and its kill switch: each card ships its own
// OFF arm); stop=, its legend reading (compactlegend.h, one row per schema) and test/lookupstopcheck.sh's arms keep their names.
//
// EXPLORATORY-STOP (0.7.1, the first exploratory row): a blast-radius / change-risk answer (--impact=SYM, direct or routed) says
// what it provably COVERS. Its reach is hundreds of symbols deep and its window is always cut, so it is never "exact"; what it can
// prove is a band: the file rollup (graph.h impactFileRollup) runs d= ascending, so every file of the reach set within K call hops
// is a row when the first unlisted file is K+1 hops away. The verb prints that K as covered_d= on <files> (only when this switch is
// on); the rule turns it into words. An uncut answer (no rollup, no window cut) lists every reaching function: the whole reach; a
// cut window whose rollup is not cut (files_capped="0", a raised --limit) lists every reaching file.
//   stop="covered: every function that reaches SYM in the indexed call graph is listed, with its file. Read a listed file for a body;
//         nothing further to search."
//   stop="covered: every file with a function that reaches SYM in the indexed call graph is listed (N files). Read a listed file
//         for a body; nothing further to search."
//   stop="covered to d=K: every file within d=K of SYM in the indexed call graph is listed (F of N files); files_next= lists the
//         deeper ones."
// Never when a caller may be missing from the reach itself (declined calls, value uses, interface contracts, slot or pattern
// dispatch, unproven or unlisted definitions, a hedged ring, a type walk past its budget: kImpactVetoAttrs), never on a FILE
// selector (its importers are one hop of imports; "which tests to run" needs the importers' importers, and L4 hono-20 / textual-20
// would stop short), never at K = 0. A by-name row (via="name") is a possible extra, not a missing one: it does not veto a COVERAGE
// claim. Nothing is dropped: counts_floor= and the gauges stay true of every hop past K.
// VALUE-REF-STOP (#1027): when of= or a REACHED function is used as a value (the verb's cut_at_value_ref=, valuerefs.h), a caller
// running it through a table, field or argument is missing from the reach (Go `operations[m](…)` running setlk, which reaches
// overlap). No coverage claim then: stop= names the cut and continues at --callers on it (impactValueCutClause), unless another
// gap vetoes the page (kImpactCutVetoAttrs).
//
// SWITCHES. Each row reads its own switch (each card ships its own OFF arm). On by default (owner rule: the sealed verdict runs on the
// lane branch, default ON ships in the same PR). --lookup-stop=off / RIPWIRE_LOOKUP_STOP=0 turns the lookup rows off,
// --exploratory-stop=off / RIPWIRE_EXPLORATORY_STOP=0 the exploratory ones; flag over env both ways. Off: every answer byte for byte.
// Gates: test/lookupstopcheck.sh, test/exploratorystopcheck.sh.
#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <system_error>
#include <span>
#include <string>
#include <string_view>

#include "compactlegend.h"     // findCompactRoot — the root element under the legend comment
#include "lookupstopswitch.h"  // lookupStopOn, the public clause text
#include "exploratorystopswitch.h" // exploratoryStopOn, the coverage clause text
#include "serialize.h"         // attrOf
#include "infra/tablelookup.h" // findByField — the rule whose root names the answer

namespace rw::lookupstop
{

namespace detail
{

// Root attributes that name something the rows do not hold: any one keeps the answer a plain page (no stop clause). A value of
// "0" is "none" (grep prints capped="0").
inline constexpr std::string_view kLookupVetoAttrs[] = {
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
// --regex= is not one here: only a literal scan is ever exact, and its --regex= next= is the honest-lex hint (a regex-shaped
// literal's regex reading, verbs_grep.h grepRootNext; honestlexcheck B2b/B11), a regex scan's continuation never reaching here.
inline constexpr std::string_view kGrepOwnNext[] = { "--grep=" };

// EXPLORATORY-STOP: root attributes that say a caller may be MISSING from an impact answer's reach (a window cut is not one: the
// band is what survives a cut). declined_calls= (sites left unbound), value_refs= (the function used as a value), impls= /
// declined_iface= (interface contracts), pattern_dispatch= / slot_calls= (dispatch by table or slot), unproven_defs= /
// defs_listed= (definitions outside the rows), reaches_hedged= (the slot ring beside reaches=), ring_cut=, unindexed_sites= (lines in
// files the graph did not index name SYM: a caller there is in no edge; audit 1227 F2).
inline constexpr std::string_view kImpactVetoAttrs[] = {
    "declined_calls", "value_refs", "impls", "declined_iface", "pattern_dispatch", "slot_calls", "unproven_defs", "defs_listed",
    "reaches_hedged", "ring_cut", "selector", "unindexed_sites", "unindexed_candidates_capped",
};
// VALUE-REF-STOP: the vetoes of the cut page (impactValueCutClause) — every other gap still keeps the page plain; value_refs= (of= is
// used as a value) is the cut itself, named.
inline constexpr std::string_view kImpactCutVetoAttrs[] = {
    "declined_calls", "impls", "declined_iface", "pattern_dispatch", "slot_calls", "unproven_defs", "defs_listed",
    "reaches_hedged", "ring_cut", "selector", "unindexed_sites", "unindexed_candidates_capped",
};

[[nodiscard]] inline bool vetoedBy( std::string_view open, std::span<const std::string_view> vetoes )
{
    return std::ranges::any_of( vetoes, [ & ]( std::string_view a )
    {
        const std::string_view v = rw::attrOf( open, a );
        return !v.empty() && v != "0";
    } );
}
}   // namespace detail

// `attrs` (impact root attributes) veto both the coverage page and the cut page: whatever else the root carries, no stop page prints.
// answergrade.h impactUnindexedSites reads it to skip a scan whose reading could change nothing (the cut list is the narrower one).
[[nodiscard]] inline bool impactGapVetoed( std::string_view attrs )
{
    return detail::vetoedBy( attrs, detail::kImpactCutVetoAttrs );
}

namespace detail
{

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
    // #1064: a regex-shaped literal that matched nothing (hint=) is no finding, so it is never told to stop searching
    return rw::attrOf( open, "set" ) == "exact" && rw::attrOf( open, "complete" ) == "1" && rw::attrOf( open, "hint" ).empty() ? std::string( kGrepStop ) : std::string();
}

// The open tag of the first `<name ` element in `body`, else empty.
[[nodiscard]] inline std::string_view firstOpenTag( std::string_view body, std::string_view name )
{
    const std::string needle = "<" + std::string( name ) + " ";
    const std::size_t at     = body.find( needle );
    const std::size_t gt     = at == std::string_view::npos ? std::string_view::npos : body.find( '>', at );
    return gt == std::string_view::npos ? std::string_view() : body.substr( at, gt + 1 - at );
}

// rf rows of the rollup `files` element body (from its open tag to </files>) whose d= is at most `k`.
[[nodiscard]] inline std::size_t rollupRowsWithin( std::string_view files, unsigned k )
{
    std::size_t n = 0;
    for( std::size_t at = files.find( "<rf " ); at != std::string_view::npos; at = files.find( "<rf ", at + 1 ) )
    {
        const std::size_t      gt = files.find( '>', at );
        const std::string_view d  = rw::attrOf( files.substr( at, gt == std::string_view::npos ? std::string_view::npos : gt - at ), "d" );
        unsigned               v  = 0;
        if( !d.empty() && std::from_chars( d.data(), d.data() + d.size(), v ).ec == std::errc() && v <= k )
        {
            ++n;
        }
    }
    return n;
}

// EXPLORATORY-STOP, the impact row: the whole reach (no window cut, no rollup), every reaching file (the window is cut, the file
// rollup is not: files_capped="0"), or the band the verb's covered_d= proves (the rollup is cut).
[[nodiscard]] inline std::string impactClause( std::string_view body, std::string_view open )
{
    const std::string_view of = rw::attrOf( open, "of" );
    if( of.empty() || rw::attrOf( open, "reaches" ).empty() || rw::attrOf( open, "reaches" ) == "0" )
    {
        return {};   // nothing reaches it: a dead-code claim is not this page's to make
    }
    const std::string_view files = firstOpenTag( body, "files" );
    const bool             cut   = rw::attrOf( open, "capped" ) == "1" || rw::attrOf( open, "has_more" ) == "1";
    if( files.empty() )
    {
        return cut ? std::string() : std::string( rw::exploratorystop::kWholePrefix ).append( of ).append( rw::exploratorystop::kWholeSuffix );
    }
    if( rw::attrOf( files, "type_capped" ) == "1" )
    {
        return {};   // the type walk hit its budget: the type rows are a floor
    }
    using namespace rw::exploratorystop;
    if( rw::attrOf( files, "files_capped" ) == "0" )
    {
        return std::string( kFilesPrefix ).append( of ).append( kFilesListed ).append( rw::attrOf( files, "files" ) ).append( kFilesSuffix );
    }
    const std::string_view k  = rw::attrOf( files, "covered_d" );
    unsigned               kd = 0;
    if( k.empty() || std::from_chars( k.data(), k.data() + k.size(), kd ).ec != std::errc() || kd == 0 )
    {
        return {};
    }
    const std::size_t      filesAt = body.find( files );
    const std::size_t      end     = body.find( "</files>", filesAt );
    const std::size_t      listed  = rollupRowsWithin( body.substr( filesAt, end == std::string_view::npos ? std::string_view::npos : end - filesAt ), kd );
    return std::string( kBandPrefix ).append( k ).append( kBandWithin ).append( k ).append( kBandOf ).append( of ).append( kBandListed )
        .append( std::to_string( listed ) ).append( " of " ).append( rw::attrOf( files, "files" ) ).append( kBandSuffix );
}

// VALUE-REF-STOP (#1027): the impact row's cut page. The verb's cut_at_value_ref=F says the radius stops at F, a function used as a
// value (of= itself or a reached one): no coverage claim then; the clause names F and the callers verb whose vr rows continue it.
[[nodiscard]] inline std::string impactValueCutClause( std::string_view open )
{
    using namespace rw::exploratorystop;
    const std::string_view f = rw::attrOf( open, "cut_at_value_ref" );
    return f.empty() ? std::string() : std::string( kValueCutPrefix ).append( f ).append( kValueCutMid ).append( f ).append( kValueCutSuffix );
}

}   // namespace detail

// ONE ANSWER CLASS's stop page: the root element it is served under, the clause (empty: not proven whole, no stop page), and the root
// attributes a stop page drops.
// The two switches as typed (empty: not typed, the environment decides): each rule reads its own.
struct StopSwitches
{
    std::string_view lookup;        // --lookup-stop= (S4)
    std::string_view exploratory;   // --exploratory-stop= (EXPLORATORY-STOP)
};

[[nodiscard]] inline bool lookupRowsOn( const StopSwitches& sw ) noexcept { return lookupStopOn( sw.lookup ); }
[[nodiscard]] inline bool exploratoryRowsOn( const StopSwitches& sw ) noexcept { return rw::exploratorystop::exploratoryStopOn( sw.exploratory ); }

struct StopRule
{
    std::string_view root;
    std::string ( *clause )( std::string_view body, std::string_view open );
    std::span<const std::string_view> dropped;
    std::span<const std::string_view> vetoes;   // root attributes (non-"0") that keep the answer a plain page
    bool ( *on )( const StopSwitches& ) noexcept;
    std::string_view reading;   // stop='s legend reading: the compact schema's row (compactlegend.h) and the full legend's added sentence
    // When non-empty, `dropped`'s next= goes only when it starts with one of these (it continues this class's own search); a next=
    // naming another verb stays. Empty: next= in `dropped` goes whatever it names.
    std::span<const std::string_view> ownNext = {};
    // A walk that stops at a named cut says so in place of `clause` (empty: no cut), under its own vetoes (VALUE-REF-STOP).
    std::string ( *cutClause )( std::string_view open ) = nullptr;
    std::span<const std::string_view> cutVetoes = {};
};

// The lookup classes (S4) and the exploratory ones (EXPLORATORY-STOP).
inline constexpr StopRule kStopRules[] = {
    { "callers", &detail::callersClause, detail::kCallersDropped, detail::kLookupVetoAttrs, &lookupRowsOn, kStopReading },   // who-calls, the callers verb
    { "defs",    &detail::defsClause,    detail::kNextDropped,    detail::kLookupVetoAttrs, &lookupRowsOn, kStopReading },   // where-defined, the defs verb (direct or routed)
    { "grep",    &detail::grepClause,    detail::kNextDropped,    detail::kLookupVetoAttrs, &lookupRowsOn, kStopReading, detail::kGrepOwnNext },   // find-literal, the grep verb (direct or routed)
    { "impact",  &detail::impactClause,  {},                      detail::kImpactVetoAttrs, &exploratoryRowsOn,
      rw::exploratorystop::kStopReading, {}, &detail::impactValueCutClause, detail::kImpactCutVetoAttrs },   // blast-radius / change-risk, the impact verb (direct or routed)
};

// A rule's stop= text for the answer `body` (from the root element on) with root open tag `open`: the cut page when the rule names a
// cut and the answer carries one, else the rule's clause; each under its own vetoes. Empty: no stop page.
[[nodiscard]] inline std::string stopClauseOf( const StopRule& rule, std::string_view body, std::string_view open )
{
    if( std::string cut = rule.cutClause != nullptr ? rule.cutClause( open ) : std::string(); !cut.empty() )
    {
        return detail::vetoedBy( open, rule.cutVetoes ) ? std::string() : cut;
    }
    return detail::vetoedBy( open, rule.vetoes ) ? std::string() : rule.clause( body, open );
}

// The rule whose root element `doc` (a rendered answer) is served under, else nullptr.
[[nodiscard]] inline const StopRule* stopRuleOf( std::string_view doc ) noexcept
{
    return findByField( kStopRules, &StopRule::root, findCompactRoot( doc ).tag );
}

// THE STOP PAGE of a rendered answer (full dialect, before the compact dialect), in place: when the switch is on, a rule's class serves
// it and the answer is proven whole (no veto attribute, the rule's clause), the rule's anti-stop root attributes go and stop= rides
// the root. Returns whether it did; off, no rule, or not proven, `doc` is untouched.
inline bool applyStopPage( std::string& doc, const StopSwitches& sw )
{
    const StopRule* rule = stopRuleOf( doc );
    if( rule == nullptr || !rule->on( sw ) )
    {
        return false;
    }
    const CompactRootInfo  root   = findCompactRoot( doc );
    const std::string_view open   = std::string_view( doc ).substr( root.openBegin, root.openEnd - root.openBegin );
    const std::string      clause = stopClauseOf( *rule, std::string_view( doc ).substr( root.openBegin ), open );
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
// prose is fixed text, not rebuilt from the attributes left, so the readings of the dropped attributes stay), in the rule's own words.
// Every class, so both postures carry the same stop= (the impact row's covered_d= prose is the verb's own, verbs_navigate.h).
// Returns whether it did.
inline bool applyFullStopPage( std::string& doc, const StopSwitches& sw )
{
    const StopRule* rule = stopRuleOf( doc );
    if( rule == nullptr || !applyStopPage( doc, sw ) )
    {
        return false;
    }
    const std::size_t close = doc.rfind( "-->", findCompactRoot( doc ).openBegin );
    if( close != std::string::npos )
    {
        doc.insert( close, std::string( rule->reading ).append( ". " ) );
    }
    return true;
}

// INVARIANTS I6 for the impact verb, whose continuations are built where no Config reaches (graph.h, backhops.h): a spelled
// --exploratory-stop= rides every `*next="--impact=…"` attribute of the rendered answer (next=, all_next=, files_next=,
// importers_next=, dc_next=, a hub's next=), so the next page is asked the way this one was. Unspelled: untouched. Run on the
// impact answer only (its continuations are all --impact= calls; --safe-delete= is another verb and takes no such flag).
inline void carryExploratorySwitch( std::string& doc, std::string_view spec )
{
    if( spec.empty() || findCompactRoot( doc ).tag != "impact" )
    {
        return;
    }
    const std::string add = " --exploratory-stop=" + std::string( spec );
    constexpr std::string_view kValue = "next=\"--impact=";
    for( std::size_t at = doc.find( kValue ); at != std::string::npos; at = doc.find( kValue, at + 1 ) )
    {
        if( at == 0 || !( doc[ at - 1 ] == ' ' || doc[ at - 1 ] == '_' ) )
        {
            continue;   // a longer attribute name that merely ends in the letters (none today), or prose
        }
        const std::size_t close = doc.find( '"', at + kValue.size() );
        if( close == std::string::npos )
        {
            return;
        }
        doc.insert( close, add );
        at = close + add.size();
    }
}

}   // namespace rw::lookupstop
