#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings


// graphlegend.h — the ONE floor marker and the ONE shared legend wording for the five GRAPH-COUNT verbs
// (--uses, --callers, --callees, --impact, --edit-check).
//
// WHY A HEADER AND NOT FIVE STRING LITERALS. Each of these verbs answers with a NUMBER a reader treats as
// exhaustive ("count=1 caller, so one call site to fix"). §H4 proved the number can be silently short: a
// plainly written `ns::inner::fn()` produced no reference at all, so --edit-check said callers="1" about a
// symbol with two callers and nothing in the document hinted otherwise. The widening (option A) fixed the
// qualified-call class; it did NOT — and no static extractor can — fix dynamic dispatch, callbacks, macros
// or most-vexing-parse declarations. So the counts stay FLOORS, and every one of the five has to say so in
// the SAME words: the round-series' standing law is that a CLI legend and its MCP twin are byte-identical
// wording, and the §B4 failure family is exactly "the clause landed at 3 of its 5 echo sites".
//
// THE ATTRIBUTE. `counts_floor="1"` (XML) / `"counts_floor":true` (JSON), appended LAST on the root element
// of all five verbs, in every dialect they ship (XML, --format=columnar, --json, and the MCP payloads).
// It is deliberately NOT spelled with the `_capped` suffix of src/pageview.h rule 4: that marker means "a
// CAP or a BUDGET stopped the scan before it finished counting", which is a property of THIS RUN and is
// raisable with limit=N. This one means "the underlying graph does not model every call", which no flag can
// raise. Two different facts under one attribute name is the §P8 collision class, so they get two names.
// It is a constant "1" today because the tool cannot detect the absence it is disclosing — a 0 would be a
// claim of exhaustiveness that nothing in the pipeline can support.
//
// H8 AMENDMENT (capture-audit 2026-09-04). The READING of counts_floor= is "every count on this element
// is a floor"; the CAUSE is disclosed beside it, never encoded in the name. On a graph verb the cause is the
// floor sentence below (the graph misses edges — nothing raises it). On a collection-capped scan (--match /
// --lint / --grep / --pattern / --ensemble / --quality-panel) the cause is the rule-4 marker on the same root
// (hits_capped= / findings_capped=) and it IS raisable — narrow the query. Two causes, one reading, one
// attribute: a parser that treats counts_floor="1" as "do not trust these totals" is right in both cases,
// which it was not when the capped scans carried no marker at all and printed has_more="0" capped="0" over
// a floored total (the complete-last-page lie). pageview.h's PageSyntax::floor spells the identical bytes.
//
// Gate: test/floormarkcheck.sh (all five verbs, CLI ≡ MCP wording, and the retired absolutism absent).

#include <array>
#include <cstdint>
#include <utility>
#include <cstdio>
#include <string>
#include <span>
#include <string_view>
#include <vector>

namespace rw
{

// M15 (capture-audit 2026-09-04, lens 7 F-GAUGE-1) — THE GAUGE PAIR. Every graph verb said "floor" and none
// said HOW MUCH of the graph was guessed; the magnitude lived only in the map header's ambiguous=/unresolved=,
// on a verb the agent had not run. Every root that carries the graph's counts_floor="1" now carries the same
// two whole-graph numbers beside it — graph_ambiguous= (calls the resolver split over several in-repo defs,
// graph.h ambOut) and graph_unresolved= (calls to an in-repo name whose every def was language-filtered,
// unresolvedOut) — computed by the ONE fold the map header uses, so the pair can never be a second
// derivation. Gate: test/floormarkcheck.sh arm (11) (value-equal to the map header on the same corpus).
//
// #66 THIRD GAUGE (2026-09-08, @snrmwg). `graph_unindexed=` joins the pair: the files the crawl could not
// read AT ALL (the map header's `unindexed=` roll-up, summed to files). It answers the question the other
// two cannot — a call FROM a file that was never parsed produces no reference, so it can raise neither
// ambOut nor unresolvedOut, and the reporter's corpus showed both sitting at 0 beside a count="0" whose
// real cause was 154 unread .astro files. OMITTED AT ZERO, unlike the pair: absence is the confident case
// ("no file in this corpus went unread"), and a marker printed on every root of every clean corpus is one
// ONE fold for both dialects: the XML and JSON emitters each summed these inline, which made them a
// clone pair the moment a third gauge widened both (--quality-delta, 2026-09-08).
inline std::pair<std::size_t, std::size_t> graphGaugeTotals( const std::vector<std::uint32_t>& ambOut,
                                                             const std::vector<std::uint32_t>& unresolvedOut ) noexcept
{
    std::size_t amb = 0, unresolved = 0;
    for( std::uint32_t k : ambOut ) { amb += k; }
    for( std::uint32_t k : unresolvedOut ) { unresolved += k; }
    return { amb, unresolved };
}

// an agent correctly learns to skip. Gate: test/blindspotcheck.sh arms (A) value-equality and (B) absence.
inline std::string graphGaugeAttrXml( const std::vector<std::uint32_t>& ambOut, const std::vector<std::uint32_t>& unresolvedOut,
                                      std::size_t unindexedFiles = 0, std::size_t rubyBasesUnscoped = 0 )
{
    const auto [amb, unresolved] = graphGaugeTotals( ambOut, unresolvedOut );
    char buf[160];
    if( unindexedFiles > 0 )
    {
        rw::formatTo( buf, sizeof( buf ), " graph_ambiguous=\"{}\" graph_unresolved=\"{}\" graph_unindexed=\"{}\"", amb, unresolved, unindexedFiles );
    }
    else
    {
        rw::formatTo( buf, sizeof( buf ), " graph_ambiguous=\"{}\" graph_unresolved=\"{}\"", amb, unresolved );
    }
    std::string out( buf );
    if( rubyBasesUnscoped > 0 ) // #325, absent at zero like graph_unindexed=
    {
        rw::formatTo( buf, sizeof( buf ), " ruby_bases_unscoped=\"{}\"", rubyBasesUnscoped );
        out += buf;
    }
    return out;
}
inline std::string graphGaugeAttrJson( const std::vector<std::uint32_t>& ambOut, const std::vector<std::uint32_t>& unresolvedOut,
                                       std::size_t unindexedFiles = 0, std::size_t rubyBasesUnscoped = 0 )
{
    const auto [amb, unresolved] = graphGaugeTotals( ambOut, unresolvedOut );
    char buf[160];
    if( unindexedFiles > 0 )
    {
        rw::formatTo( buf, sizeof( buf ), ",\"graph_ambiguous\":{},\"graph_unresolved\":{},\"graph_unindexed\":{}", amb, unresolved, unindexedFiles );
    }
    else
    {
        rw::formatTo( buf, sizeof( buf ), ",\"graph_ambiguous\":{},\"graph_unresolved\":{}", amb, unresolved );
    }
    std::string out( buf );
    if( rubyBasesUnscoped > 0 ) // #325, absent at zero like graph_unindexed=
    {
        rw::formatTo( buf, sizeof( buf ), ",\"ruby_bases_unscoped\":{}", rubyBasesUnscoped );
        out += buf;
    }
    return out;
}

// The gauge's one-sentence definition, spliced into every floor legend below (and the verify / nonlocal-state /
// test-gate legends, which carry their own floor sentence). Short on purpose: the shared floor essay sits
// inside test/graphlegendbudgetcheck.sh's byte budget.
inline constexpr const char* kGraphGaugeLegend =
    "graph_ambiguous=/graph_unresolved= are the whole graph's resolver gauge (calls split over several defs / calls whose in-repo defs were all language-filtered), the map header's ambiguous=/unresolved=. ";

// The floor sentence. Shared verbatim by all five verbs on every surface that can carry prose. Written with
// NO "--" digraph anywhere: this string is spliced into an XML comment, where "--" is a well-formedness
// error (G4), which is why the verbs are named bare here ("the uses verb") rather than with their flags.
//
// C1 density fix (lane/fa-legend, 2026-08-28): every fact below survived a rewrite from full sentences to
// terse defined-clauses — none was cut, see test/graphlegendbudgetcheck.sh's honesty-marker arm and
// test/floormarkcheck.sh's exact-phrase anchors ('is a FLOOR, never a total', 'most-vexing-parse'), both of
// which this string must keep matching verbatim. docs/EVALS.md §5 has the measured before/after byte table.
inline constexpr const char* kGraphCountFloorLegend =
    "counts_floor=\"1\" means every count here is a FLOOR, never a total: edges are extracted from source TEXT by NAME. Missing: dynamic dispatch (virtual/interface/duck-typed), a most-vexing-parse declaration with no call expression, a function-pointer/callback bound to more than one function in scope (reassigned, table-indexed, lambda-bound, or address-taken/reference-bound), and a plain-name binding (fp=handler) whose variable type is not PROVABLY a function pointer (a same-file typedef/declarator; a HEADER typedef is missed; auto/template types are read as unpinned, so KEPT). A macro-generated call site is role=\"macro\" only when its name uniquely names an indexed function-like #define (C-family, t=\"macro\"); a shared name stays a plain call, an unindexed macro is no edge. Read a zero as \"none found\", never as \"none exists\". graph_ambiguous=/graph_unresolved= are the whole graph's resolver gauge (calls split over several defs / calls whose in-repo defs were all language-filtered), the map header's ambiguous=/unresolved=. ";

// ── the #66 third gauge's clause, emitted exactly when graph_unindexed= is ────────────────────────────
// ONE wording, one emission rule, every dialect. `on` is the emitter's own attribute-present condition
// (g.unindexedFiles > 0), never a re-derivation of it — the same contract rootRelPathsLegend( bool ) has.
inline constexpr const char* kGraphUnindexedLegend =
    "graph_unindexed=N is a third gauge: files no grammar could read (the map header's unindexed=), whose calls "
    "raise neither gauge above; absent when zero, and so is this sentence. ";
// #325's gauge: Ruby superclass references whose base stayed on the final-segment name rule. Rides every clause
// graph_unindexed='s does, on the emitter's own condition (graph.h graphGaugeClauses), absent at zero with its attribute.
inline constexpr const char* kRubyBasesUnscopedLegend =
    "ruby_bases_unscoped=N (absent when zero, and so is this sentence): N Ruby superclass references had no superclass "
    "directive at their class open, so each base was matched by its final name segment instead of Ruby's constant "
    "lookup; an implementor or base-walk edge through one may name a same-named class elsewhere. ";

// Which absent-at-zero gauge clauses a root calls for. Built from a bool so a caller that knows only the #66
// gauge still reads the way it did; graph.h graphGaugeClauses( g ) fills both.
struct GaugeClauses
{
    bool unindexed = false; // graph_unindexed= is on the root
    bool rubyUnscoped = false; // ruby_bases_unscoped= is on the root
    constexpr GaugeClauses( bool u = false, bool r = false ) noexcept : unindexed( u ), rubyUnscoped( r ) {}
    constexpr bool any() const noexcept { return unindexed || rubyUnscoped; }
};
inline std::string graphUnindexedLegend( GaugeClauses on )
{
    return std::string( on.unindexed ? kGraphUnindexedLegend : "" ) + ( on.rubyUnscoped ? kRubyBasesUnscopedLegend : "" );
}

// The same sentence as its OWN XML comment, for the legends that are one closed <!-- ... --> literal rather
// than a %s inside one. Wrapped, never re-spelled: a second copy of this sentence is the drift
// this header exists to stop, and splicing the bare clause after a closing "-->" is not a wording bug but a
// WELL-FORMEDNESS one (test/floormarkcheck.sh arm (9) caught exactly that during this change).
// legendcoveragecheck reads the whole LEADING RUN of comments as the legend, so an adjacent comment IS the
// legend -- the rule kRootRelPathsLegend already relies on.
//
// FOUR USERS, and the fourth-to-first of them is why this paragraph is here. #66 landed the clause into the
// three SHARED legend builders below (graphCountDisclosure, graphCountFloorBrief, graphUnindexedTextClause)
// plus --connect through this wrapper -- but the ATTRIBUTE rides a different code path entirely
// (graph.h graphCountFloorAttrXml/Json, whose only condition is g.unindexedFiles > 0). So every verb whose
// legend is a hand-spelled closed literal rather than a call into a builder got the attribute and no clause:
// --lego (kLegoLegend below, CLI and MCP), --verify (verify.h kVerifyLegend) and --nonlocal-state
// (nonlocalstate.h kNonLocalStateLegend) shipped that way in v0.6.0. They now take this wrapper, which is
// what it was written for. `on` is always the emitter's own g.unindexedFiles > 0, never a re-derivation.
// Gate: test/blindspotcheck.sh arm (F) (attribute => clause, every surface, both dialects) and (G) (the
// mirror: neither, on a corpus with nothing unindexed).
inline std::string graphUnindexedLegendComment( GaugeClauses on )
{
    return on.any() ? std::string( "<!-- " ) + graphUnindexedLegend( on ) + "-->" : std::string();
}

// H5 (capture-audit 2026-09-04, lens 7 F-FLOOR-1) — the BRIEF floor clause for the graph-count verbs that
// are not one of the five above: --path / --connect / --affected / --exercises / --seams / --dead-code /
// --communities / --community / --zoom / --lego, whose roots read reachable=/nodes=/reached=/reaches=/
// seam_pairs=/implementors=/isolated= off the SAME name-based CSR and said nothing. The full sentence above
// is ~900 B and those verbs' whole legends are shorter than that; this clause keeps the two anchors the
// gate matches verbatim ('is a FLOOR, never a total', 'none found') and drops the taxonomy of misses, which
// the reader can get from any of the five. No "--" digraph (it lands inside XML comments).
inline constexpr const char* kGraphCountFloorBriefLegend =
    "counts_floor=\"1\": every graph-derived count here is a FLOOR, never a total. Call edges are extracted from source text by NAME, so dynamic dispatch, callbacks, macros and cross-language calls can be missing; read a zero as \"none found\", never as \"none exists\". graph_ambiguous=/graph_unresolved= are the whole graph's resolver gauge (calls split over several defs / calls whose in-repo defs were all language-filtered), the map header's ambiguous=/unresolved=. ";

// The BRIEF floor legend with the same conditional clause, as ONE string. Returned rather than exposed as a
// second printf argument so the nine emitters that splice the brief legend keep their format strings exactly
// as they were - a new %s at nine call sites is nine chances to land the B4 partial fix, and
// test/printffmtparitycheck.sh would only catch the ones that change bytes.
inline std::string graphCountFloorBrief( GaugeClauses hasUnindexed )
{
    return std::string( kGraphCountFloorBriefLegend ) + graphUnindexedLegend( hasUnindexed );
}

// The same facts for the one graph-count report that is TEXT (--situ's [1] blast radius) — as ATTRIBUTES,
// not as a paragraph. A5 (2026-09-13, PLAN_OUTPUT_ROUTING_LOOP §1.5): this line ran 601 B on every --situ
// answer to say four things that are names with values — counts_floor, the two resolver gauges and, when a
// file could not be read at all, the third — plus the two readings a consumer cannot supply for itself:
// that the counts are floors, and how to read a zero. The names are now spelled exactly as the XML/JSON
// dialects spell them (graph_ambiguous=/graph_unresolved=/graph_unindexed=, counts_floor=1), so the three
// dialects share one vocabulary, and the two readings stay as the short clause after them. Nothing was
// dropped: METHODOLOGY §9 puts honesty in the attributes, and the sentence was never the honest part.
// The trailing {} is the #66 gauge — EMPTY when nothing went unindexed, so this dialect keeps the same
// omit-at-zero reading as the attribute rather than printing a bare "0" the other two never print.
// Review of #219: an attribute with no reading is a token, not a disclosure — and this is the ONE dialect
// with no legend to look a token up in (--situ refuses --legend=compact; compactlegendcheck (R)). So the
// floor's CAUSE (a name-based call graph) and what an unindexed file IS stay on the line. They are the
// price of having no legend, not prose the compression was entitled to.
// Gate: test/situshapecheck.sh (1) and (8); test/floormarkcheck.sh (9) keeps the two anchor phrases.
inline constexpr const char* kGraphCountFloorTextLine =
    "        counts_floor=1 graph_ambiguous={} graph_unresolved={}{} (the map header's own gauges) — every count above is a FLOOR, never a total: "
    "call edges are name-based, so dynamic dispatch, callbacks and macros can be missing; a zero is \"none found\", never \"none exists\"\n"; // std::format FORMAT: two gauge totals + the clause

// The #66 clause for the prose dialect. "" at zero — the absence IS the confident case, same as the attribute.
inline std::string graphUnindexedTextClause( std::size_t unindexedFiles )
{
    if( unindexedFiles == 0 )
    {
        return {};
    }
    char buf[128]; // literal 63 B + one size_t at 20 digits = 83 B worst case; snprintf truncates regardless
    rw::formatTo( buf, sizeof( buf ), " graph_unindexed={} (files no grammar in this build could read at all)", unindexedFiles );
    return buf;
}

// --lego shipped with NO legend at all (a bare <ctx root=><lego>…); one literal for the CLI verb and its MCP
// twin, so the two dialects cannot describe implementors= differently.
inline constexpr const char* kLegoLegend =
    "<!-- ripwire lego: ONE interface/base type — its method contract (<m>, where the language captures it soundly) and every implementor (<impl>) the extends/implements edges reach, own-language only; implementors= counts them. counts_floor=\"1\": every graph-derived count here is a FLOOR, never a total. Call edges are extracted from source text by NAME, so dynamic dispatch, callbacks, macros and cross-language calls can be missing; read a zero as \"none found\", never as \"none exists\". graph_ambiguous=/graph_unresolved= are the whole graph's resolver gauge (calls split over several defs / calls whose in-repo defs were all language-filtered), the map header's ambiguous=/unresolved=. On a NAMED target only, methods=\"0\" caveat=\"not-extracted-for-lang\" means the method contract itself is not read soundly for this interface's language (currently C++/ObjC only) — that caveat is about <m> rows alone. Also on a NAMED target only, implementors_unread_for_lang=LANG is the SEPARATE and stronger fact about the count: this build reads no extends/implements edge for LANG at all (a language that states conformance structurally, such as Go, or writes its clause in a shape the extractor does not read), so implementors= is ABSENT rather than zero — unread-for-lang is unknown, not \"none found\"; a count printed beside it is a floor over whatever evidence did reach the graph. Without that attribute, implementors= stands. -->";

// The COUNTING-UNIT clause (the L-CS routing item).
//
// V3 H-1 REWRITE, and the reason it is worth reading before touching this string. The first version said all
// four non-uses verbs "count DISTINCT (caller,callee) PAIRS". That was FALSE for three of them and it
// contradicted the sentence printed 300 bytes earlier in the same comment (kCallHierarchyLegendOpen's
// "count= the number of DISTINCT neighbour symbols"), which is what the emitters actually implement:
//   * callers/callees dedup by neighbour NodeId (main.cpp's `seen[]`), so `--callers=buf` reports 8 caller
//     SYMBOLS even though push_back calls BOTH defs of buf — 2 (caller,callee) pairs, 1 row.
//   * --impact's reaches= is |transitiveCallers()|, a node-SET size; there are no pairs in it at all.
//   * --edit-check's callers= is callerIds.size(), a 1-hop distinct-symbol count.
//   * --graph-query's count= is the size of the node set the expression selected.
//   * V4 MED-3: --pr-context is the SEVENTH surface counting off this graph — hundreds of per-symbol
//     `<s … callers="N">` attributes read from the same in-edge CSR --callers reads, plus `<impact
//     dependents=>` reach counts. Both units are already named above, so it joins the shared clause by NAME
//     rather than getting a wording of its own.
// Only the map header's edges= is pair-counted (graph.h's accumulator keys on (from,to), so N calls from one
// caller to one callee become ONE edge whose multiplicity lives in nref/weight). A disclosure that states the
// wrong unit is a new false claim inside the honesty fix, which is strictly worse than the silence it
// replaced — so the clause below names the unit PER VERB FAMILY and nothing else.
//
// V3 L-5: the map header's edges= is still named, because the reader who compares these numbers against it
// is exactly the reader this clause exists for — but the sentence now says outright that the map carries
// neither this marker nor this clause, so no one can read the disclosure as covering that document.
inline constexpr const char* kCallCountUnitLegend =
    "COUNTING UNIT differs by verb: callers, callees, edit-check, graph-query and pr-context counts are DISTINCT SYMBOLS (repeated calls from one caller, and calls to two overloads, collapse into ONE row; multiplicity survives only in the call graph's edge weight). The reach counts (impact's reaches=, pr-context's dependents=) are the size of a transitive reach SET, each symbol counted once. The uses verb counts call SITES, one row per occurrence — a larger count there for the same symbol is these units agreeing, not disagreeing. The map header's edges= is a unit again different — distinct (caller,callee) PAIRS — and that document carries neither this marker nor this clause. ";

// The two clauses in the order every legend prints them, so a caller that just wants "the shared tail" cannot
// get the order wrong. Returned by value (std::string) because the two constants cannot be concatenated at
// compile time through `const char*`; every call site splices it once, into a legend built at most once per run.
inline std::string graphCountDisclosure( GaugeClauses hasUnindexed )
{
    return std::string( kGraphCountFloorLegend ) + graphUnindexedLegend( hasUnindexed ) + kCallCountUnitLegend;
}

// The root-element attribute, one spelling per dialect. Appended LAST (after the page disclosure and after
// --edit-check's at= stamp) so no existing attribute ADJACENCY assertion in test/ can break on it — the same
// placement rule gitstamp::atAttr already follows in editcheck.h.
inline constexpr const char* kGraphCountFloorAttrXml = " counts_floor=\"1\"";
inline constexpr const char* kGraphCountFloorAttrJson = ",\"counts_floor\":true";

// ---- the root-relative path disclosure, ONE sentence for every verb that emits root= --------------------
// R-E fix (2026-08-19): the root-relative round gave 30 first screens a root= attribute and defined it in
// none of them. test/legendcoveragecheck.sh caught it, and its baseline file may only be edited DOWNWARD —
// so the fix is the TEXT, not a baseline line. Hoisted here rather than pasted into eighteen legends: it is
// one claim, --grep already shipped it, and a second wording would be exactly the §B4 echo-site drift this
// header exists to stop. Each emitter concatenates it into its own legend (a trailing "%s" before the -->).
// It is emitted as its OWN comment, immediately after the verb's legend and before the root element, rather
// than spliced into eighteen string literals: legendcoveragecheck's legendOf() reads the whole LEADING RUN
// of comments, so an adjacent comment IS the legend, and one shared literal cannot drift from itself the way
// eighteen hand-edited tails can. Emit it through rootRelPathsLegend( bool ) so the text appears exactly when
// root= does — a legend that defines an attribute the document did not emit is the mirror-image false claim.
inline constexpr const char* kRootRelPathsLegend =
    "<!-- root= on this element is the crawl root every p= below is RELATIVE to (single-root runs only; absent => p= is the path ingest itself used, unchanged). -->";

// `on` is the emitter's own root=-present condition, never a re-derivation of it.
inline const char* rootRelPathsLegend( bool on ) noexcept { return on ? kRootRelPathsLegend : ""; }

// W3-S item 5 (2026-08-19) — the ONE deliberate second wording of the clause above, for the ONE call site
// (--for's two dialects: CLI main.cpp forLensHeaderText, MCP mcpverbs.h) that cannot afford the 159 B full
// form: at --token-budget=800 pasting kRootRelPathsLegend verbatim pushed a real fixture from
// est_tokens=799 to 811 (+1.4%), red test/fornotesbudgetcheck.sh. Recalibrating the shared ceiling
// constants (serialize.h kMinBytesPerToken/kBudgetHeadroom/kCeilingFirstEntryTolerance) to absorb 33 B for
// one verb would move every other budget-pinned gate in the tree — a blast radius wildly out of proportion
// to a 21-byte gap after shortening, so a smaller spelling was the chosen trade-off, not a floor move.
// Deliberately still only TWO spellings tool-wide (this one, and kRootRelPathsLegend for the other eighteen
// legends) rather than a third-per-verb drift: both --for dialects share this exact string, the same way
// they already share every other opener in this file.
inline constexpr const char* kForRootRelPathsLegendShort =
    "<!-- root= is the crawl root; p= below is RELATIVE to it (single-root only; absent => p= is ingest's own path, unchanged). -->";

// M10: the SAME clause, plus an at= mention, for the CLI --for path that also stamps at= (single-root AND
// a git repo — a single-root run over a non-git directory gets root= alone, kForRootRelPathsLegendShort
// above, never a false at= claim). Folded into ONE comment rather than a second "<!-- -->" pair: at this
// verb's measured byte ceiling (fornotesbudgetcheck.sh), the 7-byte wrapper overhead was the difference
// between fitting and not. Kept maximally terse (24 B over the root=-only form, ~10 tokens) — the full
// kAtStampLegend sentence every other stamped verb affords is not affordable here; see the comment above
// kForRootRelPathsLegendShort for the same trade-off's original measurement.
inline constexpr const char* kForRootRelAtLegendShort =
    "<!-- root= is the crawl root; p= below is RELATIVE to it (single-root only; absent => p= is ingest's own path, unchanged); at=this commit(+dirty). -->";

// `rootOn` is the emitter's own root=-present condition; `atOn` is its at=-present condition (gitAtAttr
// non-empty) — never re-derived from each other, since a non-git single-root run has rootOn without atOn.
// Row 6 (2026-09-12): the sc= and route= readings on a --for bundle, ONE spelling for the CLI lens and the MCP
// `for` twin. sc= is the short id (the enclosing scope; a row's full id composes as p::sc::n — see
// serialize.h writeScopeAttr) and route= is a CODE now, not prose: name-exact(X) / subtoken+body[:broad|
// :declined(word;carriers,defs)], with the anchors: clause riding after it on a name-exact route. On the CLI
// lens this clause is CEILING-DROPPABLE (verbs_for.h rung zero, with the confidence and tail clauses): the
// attributes stay on every rung, only the reading goes, and kForLegendDroppedNote names it. No "--" anywhere:
// it rides inside an XML comment, where a double hyphen is ill-formed (G4).
// TERSE ON PURPOSE, and measured four times. These clauses ride EVERY default --for answer, so their bytes are
// bounded by what the same change SAVED on that header: the route= code replaces 84 B of prose on a conceptual
// route and 32 B on a name-exact one. A 259 B first spelling (2026-09-12) grew a 2.9 KB fixture bundle by 10%
// and tripped forrankordercheck's 4% ratchet; a 123 B second spelling still left the header 39 B heavier than
// before on a conceptual route and tipped two rungs that sat at zero slack on main (forrootlegendcheck arm2,
// est_tokens 798 of 800; fornotesbudgetcheck 1640) — the ladder's first-entry tolerance let a document ship
// over_ceiling="1" without reaching rung zero, so a droppable clause was no protection at those rungs (fixed
// in verbs_for.h: rung zero now fires on the EXACT ceiling).
// SPLIT IN TWO, present-only, 2026-09-13. The sc= rule rides every answer, because every scoped row carries
// sc=. The route= code rides only the answers whose root carries route=, exactly as the compact dialect's
// kForCompactLegendRoute does — and it RIDES, rather than living only in the help text, because a code with no
// reading anywhere in the document is an undefined first-screen attribute: dropping it opened two new
// legendcoverage_baseline lines (for-auto, for-budgeted | ctx@route) and that file may only be edited DOWNWARD.
// The fuller reading of each code (what :broad and :declined(word;carriers,defs) weigh, where the anchors are)
// still lives once in the help text's no-route entry, the next=/help precedent verbs_for.h records.
// 29 B + 54 B. No "--" in either clause: they ride inside an XML comment, where a double hyphen is ill-formed (G4).
inline constexpr std::string_view kForIdRouteLegend =
    "; sc=scope (full id p::sc::n)";
inline constexpr std::string_view kForRouteCodeLegend =
    "; route= name-exact(X)|subtoken+body[:broad|:declined]";

// ---- the MCP `for` dialect's fixed clauses, NAMED (lane r2-LO, 2026-09-19) ----------------------------------
// mcpverbs.h forTaskText used to spell these inline. They are named so the session dictionary (legenddict.h) holds
// the SAME bytes the header appends: a ref-posture answer takes a clause out of a legend only where it finds these
// bytes verbatim AND the session was already served them, so a clause spelled twice would silently stop being
// dropped (the answer stays honest — it just keeps the clause inline). Byte-identical to the inline spellings.
// No "--" in any of them: they ride inside an XML comment (G4).
// lean-answers lane: the zero-elision readings (an absent cx=/ccx=/in= is 0 on a --for lens row), one per dialect. Each
// is EXEMPT from the sig ledger (forZeroNoteBytes): spelling the reading must never cost the answer a row, so the rows
// kept are exactly the rows kept before the elision. Each is checked verbatim inside the clause that carries it.
inline constexpr std::string_view kForZeroAbsentCompactNote = " (absent cx/ccx/in = 0)";
inline constexpr std::string_view kForZeroAbsentFullNote = ", each absent when 0;";
inline constexpr std::string_view kForZeroAbsentMcpNote = "; an absent cx/ccx/in is 0";
// The bytes of those readings a header carries — what its sig ledger leaves uncharged.
inline std::size_t forZeroNoteBytes( std::string_view header ) noexcept
{
    std::size_t n = 0;
    for( const std::string_view note : { kForZeroAbsentCompactNote, kForZeroAbsentFullNote, kForZeroAbsentMcpNote } )
    {
        n += header.find( note ) != std::string_view::npos ? note.size() : 0u;
    }
    return n;
}
inline constexpr std::string_view kMcpForBuildingBlocksLegend =
    ": reusable building blocks (cx=complexity, in=reuse-count; an absent cx/ccx/in is 0) — prefer composing/reusing these over reimplementing";
static_assert( kMcpForBuildingBlocksLegend.find( kForZeroAbsentMcpNote ) != std::string_view::npos, "the MCP for zero reading is spelled once" );
inline constexpr std::string_view kMcpForBundleSigsLegend =
    "; bundle=sigs: signatures only in this bundle, no inline bodies — fetch a symbol's full body with the fetch_body verb";
// for-body-slot: the same sentence on an answer that carries the one owner body of an explanatory question (forowner.h); at least
// as long as the sentence it replaces, so the sigs ledger's exemption of the difference never underflows
inline constexpr std::string_view kMcpForBundleSigsOwnerLegend =
    "; bundle=sigs: signatures, and no inline body but the ONE owner body below — fetch any other full body with the fetch_body verb";
static_assert( kMcpForBundleSigsOwnerLegend.size() >= kMcpForBundleSigsLegend.size(), "the slot's bundle sentence replaces the plain one without shrinking" );
inline constexpr std::string_view kMcpForLensColumnsLegend =
    "; lens=\"churn,amp,tested\": the three per-row quality columns the CLI for lens carries and this dialect"
    " does NOT (they need a git and a quality pass this server does not run per request); an absent column here"
    " means NOT MEASURED, never measured-and-zero; est_tokens= prices this bundle in tokens";
// budget_bytes='s reading, spliced before the header's close on a bundle the default ceiling trimmed — both --for
// dialects (verbs_for.h, mcpverbs.h) spell the same sentence.
inline constexpr std::string_view kForBudgetBytesNote =
    " [budget_bytes= is the default BYTE ceiling this ranked payload was shaped against; it bounds that payload, not the whole document est_tokens prices]";
// forbudget-soft: the same attribute on an answer whose ranked head ran PAST it (sigs past_target=). There the number shaped
// the row TEXT (signatures and doc excerpts shortened toward it) and removed no row, so calling it a ceiling would be false.
// Says what it does not mean: not a bound on the rows. No "--" (it rides inside an XML comment, G4).
inline constexpr std::string_view kForBudgetBytesTargetNote =
    " [budget_bytes= is the default BYTE target this ranked payload was shaped toward: row text shortens toward it, no row of"
    " the ranked head is removed for it (sigs past_target=)]";
// forbudget-soft: <sigs past_target="K">, present only on a block whose ranked head passed the default target. It says what
// it COUNTS, never where the rows sit: they are the shown rows lowest in score order (serialize.h sigsCutRecordPastTargetRanks),
// and the head round-robin and the docs reorder give them any r=, so "the last K rows" was false on 16 of 74 unbudgeted GA1 DEV
// answers (lane HN1, owner ruling 191; gate test/forbudgetcountscheck.sh (R)). Not a cut: nothing is missing. Shorter than the
// positional text it replaced (81 B against 133 B): the honesty costs no row of any budgeted answer.
inline constexpr std::string_view kForPastTargetNote = " [sigs past_target=K: K shown rows are past the budget_bytes target; none is cut]";
// forbudget-soft: an EXPLICIT token budget on a task lens is a SOFT target (owner decision 2026-10-14) — the full dialect's
// reading of budget_tokens= (the compact one rides its est_tokens clause). Says what it does NOT promise: a byte bound.
inline constexpr std::string_view kForSoftBudgetNote =
    " [budget_tokens=: the soft token target; rows stop once it is reached, the rank 1..4 rows and every disclosure always ship,"
    " so est_tokens may exceed it]";
// The prose of the two root-relative comments above, as the dictionary quotes it. Asserted to sit inside them, so the
// wrapper constants and these cannot drift apart.
inline constexpr std::string_view kForRootRelProse =
    "root= is the crawl root; p= below is RELATIVE to it (single-root only; absent => p= is ingest's own path, unchanged)";
inline constexpr std::string_view kForAtStampProse = "; at=this commit(+dirty)";
static_assert( std::string_view( kForRootRelPathsLegendShort ).find( kForRootRelProse ) == 5 && std::string_view( kForRootRelAtLegendShort ).find( kForRootRelProse ) == 5 && std::string_view( kForRootRelAtLegendShort ).find( kForAtStampProse ) == 5 + kForRootRelProse.size(),
               "the root-relative --for comments and the prose the session dictionary quotes from them drifted apart" );

// ONE decision about what these two readings ARE for a given answer. Two surfaces APPEND them (the CLI lens's
// forLensHeaderText, the MCP `for` twin) and both must then EXEMPT exactly those bytes from the signature-trim
// charge — four sites mirroring one rule by hand, which is the shape that ships a ledger 64 B short and
// underflows a subtraction (verbs_for.h records that exact incident for the confidence clause). The caller asks
// once and uses `.sc`/`.route` to append and `.bytes()` to exempt, so the two can only ever agree.
struct ForIdRouteLegendParts
{
    std::string_view sc; // "" when no served row carries a scope
    std::string_view route; // "" when this root carries no route=

    std::size_t bytes() const noexcept { return sc.size() + route.size(); }
};

inline ForIdRouteLegendParts forIdRouteLegendParts( bool legendOn, bool scPresent, bool routePresent ) noexcept
{
    if( !legendOn )
    {
        return {}; // rung zero took the readings; the attributes stay and the dropped note names them
    }
    return { scPresent ? kForIdRouteLegend : std::string_view(),
             routePresent ? kForRouteCodeLegend : std::string_view() };
}

inline const char* forRootRelPathsLegendShort( bool rootOn, bool atOn = false ) noexcept
{
    if( !rootOn )
    {
        return "";
    }
    return atOn ? kForRootRelAtLegendShort : kForRootRelPathsLegendShort;
}

// ---- the per-verb legend OPENERS that more than one emitter prints -------------------------------------
// Each of these had TWO byte-identical copies (a CLI one in main.cpp, an MCP one in mcpverbs.h) before this
// header. They are hoisted verbatim-minus-the-fix so the pair cannot drift; the REST of each verb's legend
// stays with its own emitter, because the CLI and MCP bodies genuinely differ (the CLI --uses legend
// documents the file:name selector attributes, which the MCP verb does not emit, and describing them there
// would be a new false claim).

// §H4 disclosure item 2: the retired absolutism. This opener used to read "every use-site of SYM", which the
// widening round proved false and which no extractor can make true — the sentence promised exhaustiveness
// over a name-based, statically-extracted reference index. Restated as what IS true.
inline constexpr const char* kUsesLegendOpen =
    "<!-- ripwire uses: STATICALLY RESOLVABLE use-sites of SYM (role=call|macro|read|write|import|extends|type; p=file:line) — a floor, see counts_floor below; that role list is the whole vocabulary. role=\"type\" is a bare TYPE mention (a signature, declaration or template argument) with NO call edge — real but not an invocation, so it never reaches the call graph, PageRank or the ranked map; captured C/C++/ObjC only, and only a plain leaf spelling (a qualified or aliased spelling contributes no row). A base clause is role=\"extends\", never role=\"type\"; a type's own DEFINITION is never a use of itself. role=\"macro\" is the call-shaped invocation of a name uniquely naming an indexed function-like #define — never role=\"call\" (an expansion is not a plain call); a name shared with a non-macro definition stays role=\"call\". Rows are ordered SOURCE first, then test/bench, then docs; within a tier by the enclosing symbol's callers, then path. A MEMBER selector (Owner.field) is resolved per site instead of name-matched — that run's legend says how. "
    // M12: in_id= was emitted (here and on --verify's uses()/unused() <u> rows) with no clause anywhere
    // defining it — a reader had to guess it was the CALLER's canonical id from shape alone. Written to the
    // shortest honest form, deliberately: test/graphlegendbudgetcheck.sh's ratchet exists to stop the shared
    // prose essay re-inflating, and a missing honesty fact is not a licence to spend 370 B stating it.
    "in_id=canonical id (root-relative path::scope::name) of the symbol the site sits INSIDE; a scope-less enclosing symbol degrades to its bare name; <file-scope> is the file's MODULE SCOPE, owning a top-level or anonymous-callback CALL; absent for other roles there. "; // LB-G, #60

// USES-FILEGROUP (usesgroup.h): the grouped rows' three attributes, defined on the answers that carry a group and on no
// other (UseRowGrouper::grouped()) — a one-site answer, the Owner.field answer and the columnar form never meet an <f p=>.
inline constexpr const char* kUsesFileGroupLegend =
    "<f p=file> holds a run of consecutive sites in that file: each <u l=> inside is one site per listed line, and in= is in_id= less its leading path (in_id = p::in). ";
inline const char* usesFileGroupLegend( bool grouped )
{
    return grouped ? kUsesFileGroupLegend : "";
}

// The member-variable round (card A3): the clause the `Owner.field` answer appends to the opener above — ONLY
// on that answer, so the name-matched --uses legend keeps its byte budget (test/graphlegendbudgetcheck.sh) and
// every attribute the member form emits is defined where the reader meets it (test/legendcoveragecheck.sh's
// rule). Shared by both surfaces through fielduses.h.
inline constexpr const char* kUsesFieldLegend =
    "MEMBER FORM: member=Owner.field is the ONE field this selector resolved to and every row is a use of THAT field, resolved per site (never the union of every name-alike): this->f, self.f and a bare f inside the owner's own methods pin to the owner; v.f/v->f pins through v's recorded declared type (a typed local or parameter, or a member of the enclosing class); otherwise EVERY owner declaring f is a candidate and the row carries owner_candidates=K (K candidate owners) — never a silent pin, and no locality tie-break. A chained or unclassifiable receiver (a.b.f, g().f) is always ambiguous. pinned=rows resolved to exactly one owner amb_sites=rows carrying owner_candidates= owners_of_name=fields sharing this name corpus-wide. role=write is an assignment target, compound assignment or an increment/decrement; pass-by-non-const-reference and address-of are NOT claimed as writes. NOT SEEN (each a disclosed miss, never a widened definition): a field reached through a copied pointer or reference (no alias analysis), a C macro whose expansion is a member access, an inherited field named bare in a derived class's method, a field named inside a lambda tree-sitter scopes outside the method, `.c` bodies (the value-use pass is C++/ObjC/Python; C struct fields are symbols but their .c use-sites are not indexed), static data members (not fields). Served for C, C++ and Python fields; a member selector on any other language refuses by name. ";

// --impact's opener, identical on both surfaces before this header.
inline constexpr const char* kImpactLegendOpen =
    "<!-- ripwire impact: transitive blast radius — symbols that reach SYM via calls (review before changing SYM). "
    // P3 (L7): next= defined where the reader meets it (nextverb.h kNextLegendClause is the shared half)
    "next= is the one pasteable follow-up (the safe-delete read of SYM). ";

// ── LB-H (r10 GitNexus round) — the IMPORT TIER's own definition ─────────────────────────────────────────
// --impact answered "what breaks if I change this" with CALL reach only. On webpack, --impact=ChunkGraph
// returned 25 reaching symbols and no trace of the 8 files that require("./ChunkGraph") — not the files
// and not a count saying they were uncounted, so the omission was invisible at the point of use.
//
// The two reaches are reported SIDE BY SIDE AND NEVER SUMMED (CLAUDE.md non-negotiable #3): they are
// different units (symbols vs files) measured over different evidence (a named call vs a named file), so
// one merged number would be a quantity nothing in the tool can define. Hence a second count with its own
// noun-prefixed shown_/capped pair (pageview.h rule 6, the SECONDARY-listing form) and its own row tag,
// rather than extra rows inside reaches=.
//
// legendcoveragecheck's rule: every root attribute a reader meets on the first screen is defined where
// they meet it — importers=, shown_importers=, importers_capped= and the via=/lazy= row attributes are all
// here.
//
// lazy= (kParserVer 72, fnbody-require lane): a TS/JS `require("./x")` / dynamic `import("./x")` written
// INSIDE A FUNCTION BODY is still a real dependency — the importer tier must still name the file — but a
// WEAKER one than a top-level require: it only fires if and when that function actually runs (webpack's
// own lib/index.js lazy-getter barrel, `get ChunkGraph() { return require("./ChunkGraph"); }`, is the
// shape that motivated capturing it at all). Ruby joined the lane at parser version 82 (`autoload`, lazy by
// definition), 83 (a constant receiver inside a method/lambda/block) and 93 (a constant argument likewise; a
// rescue class always, since Ruby evaluates the exception list only while matching), so the legend names the
// closure, not a language. lazy="1" on a row means EVERY edge from that importer into SYM's def file(s) is one of
// these closure-written directives; lazy="0" means at least one is load-time (an ordinary top-level
// require/import, a class-body or file-level receiver), so the dependency also holds at load.
inline constexpr const char* kImpactImportTierLegend =
    "importers= is a SECOND, weaker reach: the files that directly include/import a file defining SYM, as <f p=\"…\"/> rows after the symbol rows — not call reach, never added to reaches= (different units, files vs symbols; an importer may use a different symbol from that file, or none at all). DIRECT (one hop), never the transitive include cone. lazy=\"1\" means every one of that importer's edges into SYM's file is written INSIDE A CLOSURE (a TS/JS require()/import() in a function body, a Ruby constant receiver or argument in a method/lambda/block, a Ruby autoload or rescue class), firing only if and when it runs; no lazy= means at least one edge is load-time. shown_importers=/importers_capped= disclose that listing's own truncation (importers= stays the full count); files holding a reached row, a counted declined call or a SYM binding first, then most-imported; limit= sizes it, offset= windows the symbol rows only. ";

// cut-fix E's importers_next= (graph.h sizeImportTier), present-only: it rides a CUT import listing alone, and the full
// legend never defined it (legendcoveragecheck (A) found it once SYM's file passed 40 importers on this tree).
inline const char* importersNextLegend( bool on ) noexcept
{
    return on ? "importers_next= (a cut importer listing only) is the call that lists every importer. " : "";
}

// IMPACT-ROLLUP (graph.h importTierRollup): said exactly when importers_tests=/importers_dirs= ride, a cut tier in every dialect.
inline const char* importersRollupLegend( bool on ) noexcept
{
    return on ? "importers_tests=/importers_dirs= (a cut importer listing only) are over EVERY importer, shown or not: how many are "
                "test, bench or fixture files, and the 3 directories (first 2 path segments) holding the most, as dir:count. "
              : "";
}

// The columnar form re-serializes the SYMBOL rows as parallel arrays and has no row shape for a second
// listing, so it carries importers= alone. Said in band rather than left as a shape difference a reader
// has to notice: a count with no rows beside it otherwise reads as a bug.
//
// G4: this string is emitted INSIDE an XML comment, so it may not contain a double hyphen. Naming the
// sibling dialect as "--json" put one there and xmllint caught it on the first run — the flag spelling is
// written without its dashes here for that reason, not by oversight.
inline constexpr const char* kImpactImportTierColumnarLegend =
    "importers= is a SECOND, weaker reach: the files that directly include/import a file defining SYM. It is not call reach and is never added to reaches=. Under format=columnar the import-tier rows are not emitted in this form (it re-serializes the symbol rows only) — the count is the whole of it here; the default XML form and the json dialect carry the per-file rows. ";

// A6: the same testSymbolForwardReach lens as --safe-delete's radius_tested=/radius_untested= (README:1025),
// applied here over reaches= instead of safe-delete's impact_reaches= — same measurement, same names, one
// definition. kTestedRowLegend (above) defines the per-row half; this defines the root partition alone.
inline constexpr const char* kImpactTestedPartitionLegend =
    "radius_tested=/radius_untested= partition reaches= by that same lens (transitive, unlike callers/callees). ";

// IMPACT-TEST-TIER (graph.h radiusTiers): said exactly when radius_tests= rides, i.e. when the reach holds a test definition.
// Absent otherwise, so an answer with no test in its reach is byte-identical to the two-tier one (0 bytes when inert).
// G4: no double hyphen (ignore-tests is spelled without its dashes, as kImpactImportTierColumnarLegend explains).
inline constexpr const char* kRadiusTestTierLegend =
    "radius_tests= (absent at 0) counts the TEST definitions in that reach: dependents too, still in it, but counted apart, "
    "so radius_tested=/radius_untested= cover production rows only and the three sum to the reach. ";
inline constexpr const char* kTestRowLegend = "test=\"1\" on a row marks one of those test definitions (never 0, omitted otherwise). ";
inline constexpr const char* kTestsIgnoredLegend =
    "tests_ignored=\"1\": ignore-tests dropped every test definition before the walk, so no test can mark a row tested here: "
    "radius_tested= is 0 by construction (not measured, not a finding) and radius_untested= is every production row reached; "
    "importers_tests= still counts test files. ";

// TIER-FOLLOWUP: the columnar forms' per-row half of the same tier (columnar.h ColumnarRowExtras::testRow), said exactly when the
// column rides, i.e. when a shown row is a test definition. G4: no double hyphen.
inline constexpr const char* kTestColumnLegend =
    "the test column (present when a shown row is one): 1 = that row is a test or fixture definition, counted apart from production; 0 = a production row. ";
inline const char* testColumnLegend( bool present ) noexcept
{
    return present ? kTestColumnLegend : "";
}

// TIER-FOLLOWUP (callhierarchy.h computeHopTestedPartition): the callers/callees answer's test tier, said exactly when hop_tests=
// rides; then the row's test="1" (XML) or the test column (columnar, only when a shown row carries it). 0 bytes when inert.
// hopTestTierLegend, which composes them, sits below clausesForCounts (which it reuses).
inline constexpr const char* kHopTestTierLegend =
    "hop_tests= (absent at 0) counts the TEST definitions among these rows: listed, but counted apart, so hop_tested=/hop_untested= "
    "cover production rows only and the three sum to count=. ";

// --impact's partition reading for this answer: the two-tier sentence always (so an answer with no test in its reach is
// byte-identical to before), then the test tier and its row label when radius_tests= rides, and the ignore-tests disclosure.
// One function for the CLI and the MCP twin, so the two cannot drift. The columnar form has no per-row attribute (its
// <tested> column reads 0 on a test row), so it takes no row clause.
inline std::string impactTestedPartitionLegend( std::size_t radiusTests, bool testsIgnored, bool rowLabel = true )
{
    std::string s( kImpactTestedPartitionLegend );
    if( radiusTests > 0 )
    {
        s += kRadiusTestTierLegend;
        s += rowLabel ? kTestRowLegend : "";
    }
    if( testsIgnored )
    {
        s += kTestsIgnoredLegend;
    }
    return s;
}


// F-02 (round-4 audit): THE LENS'S OWN BLIND SPOT, said where the partition is read.
//
// testSymbolForwardReach walks CALL EDGES out of the symbols isTestSymbol recognises — a doctest TEST_CASE, a
// Python `def test_*`, and their siblings. A test that drives a BUILT BINARY as a subprocess is not a call
// edge and never will be, so it contributes nothing to this partition. That is not a defect of the lens; it
// is a defect of the DOCUMENT that reported radius_untested="48" on this repo's own src/ — tested almost
// entirely by ~500 test/*.sh gates driving the CLI — with nothing in its legend to say what "untested" meant.
// The test-gate verb's legend already discloses exactly this split (its script_gates_ counters and the
// evidence=script_literal join); the three graph verbs that ship the partition did not, and a reader who only
// ever calls those never meets the caveat. Grepping the pre-fix callers legend for
// subprocess|shell|CLI-level|process boundary|script_literal returned zero hits.
//
// PLACEMENT follows the "0 bytes when inert" rule: this rides beside the partition it qualifies and nowhere
// else. The surfaces carrying only the per-row tested="1" form (kTestedRowLegend, on the for and pack-task
// lenses) pay nothing, and neither does uses, which has no tested lens at all.
//
// G4: this sits inside an XML comment, so no double hyphen may appear — flag names are written without their
// dashes here for the same reason kImpactImportTierColumnarLegend states, not by oversight.
inline constexpr const char* kTestedLensBlindSpotLegend =
    "BLIND SPOT the test-gate legend also names: only a CALL EDGE from an INDEXED test symbol counts here, so a shell or CLI-level test running a built binary as a SUBPROCESS is invisible to it and a repo tested that way reads all-untested. Read untested= as no in-process test reaches it, not as no test covers it. ";

// A6 (survey card A6, agent-lsp): the tested/untested partition --impact/--callers/--callees rows now carry
// — ONE definition for the per-row half, shared verbatim across every verb it appears on (a second copy of
// the identical sentence is exactly the echo-site drift class this file exists to prevent). tested="1" only
// (never a literal 0) reuses the SAME absence-meaningful convention every other tested= site already follows
// (serialize.h/verbs_for.h): an untested row costs 0 legend-defined bytes, a tested one costs one attribute.
// REACHED, NOT ASSERTED (lane metric-labels, 2026-11-26): the predicate is graph reach (graph.h isTestedByReach), and a test that
// reaches a function need not check anything it returns. Veritas (arXiv 2610.33708; 11 Java projects, 51,382 branch outcomes)
// found 18% of covered branch outcomes could change with no test failing, so the reading says which of the two it is. The
// compact twins (compactlegend.h <s>/<d> tested=1 and the <tested> column) say it in the same words. test/metriclegendcheck.sh.
inline constexpr const char* kTestedRowLegend =
    "tested=\"1\" on a row means an indexed test transitively reaches it over call edges; reached, not asserted (never 0, omitted when it does not). ";

// The same lens in the COLUMNAR form (2026-09-12). A parallel array cannot omit a false entry, so --callers/--callees/--impact
// --format=columnar carry it as a dense <tested> column (columnar.h emitColumnarTestedColumn): 1 where graph.h isTestedByReach
// holds, 0 on every other row, a test symbol's row included. Those forms printed kTestedRowLegend's "never 0" beside a column of
// zeros (test/fixture's --callers=distance read <tested>0,0</tested>), so they read the column instead, in the words of
// compactlegend.h's compact column reading. Gate: test/impactpartitioncheck.sh arm (5).
inline constexpr const char* kTestedColumnLegend =
    "tested= is a dense column in this form: fields= names tested, and <tested> holds one value per row: 1 = a non-test row an indexed test transitively reaches over call edges; reached, not asserted; 0 = none found, or a test row. ";

// ASSERTED (lane asserted-signal): asserted="1" rides only beside tested="1" (graph.h radiusTierRowAttrXml), and the columnar
// form's <asserted> column is present-only (columnar.h columnarAssertedPresent). The readings are PRESENT-ONLY too, emitted
// exactly when a shown row carries the attribute (callhierarchy.h anyAssertedRowIn), so an answer with no asserted row is
// byte-identical to before. Worded like the compact readings (compactlegend.h <s asserted=1>, the <asserted> column).
// test/assertedcheck.sh (L2).
inline constexpr const char* kAssertedRowLegend =
    "asserted=\"1\" beside tested=\"1\": an ASSERTING test reaches it (an assertion call in its body or a test-scoped helper it calls; not counted for an anonymous test callback, whose calls belong to its file; not proof it checks this row; omitted = none found). ";
inline constexpr const char* kAssertedColumnLegend =
    "<asserted> (when fields= names it): 1 = a tested row an ASSERTING test reaches (an assertion call in its body or a test-scoped helper it calls; not counted for an anonymous test callback); 0 = none found, or not tested. ";
inline constexpr const char* assertedLensLegend( bool isColumnar, bool present ) noexcept
{
    return !present ? "" : isColumnar ? kAssertedColumnLegend
                                      : kAssertedRowLegend;
}

// --callers / --callees shipped NO legend at all (0 bytes on both, which is why every one of their root
// attributes sits in test/legendcoverage_baseline.txt). ONE legend serves both forms: the two verbs are one
// code path with the edge direction flipped, and giving them two descriptions is precisely the per-verb
// vocabulary §3.4 forbids.
inline constexpr const char* kCallHierarchyLegendOpen =
    "<!-- ripwire callers/callees: the 1-hop call hierarchy read off the call graph — the callers form lists symbols that CALL of=; the callees form lists symbols of= itself calls. of= is the selector you passed, defs= how many DEFINITIONS it resolved to (rows UNION every def's neighbours), count= the DISTINCT neighbour symbols (a floor, per counts_floor=), windowed by limit= and offset=. A neighbour that is an indexed function-like #define is a macro row (t=\"macro\", role=\"macro\" on the XML row): the edge crosses a macro expansion, not a plain call — rows carry no role= otherwise. Rows are ordered SOURCE first, then test/bench, then docs; within a tier callers rank by each row's own caller count (most-called first); callees keep path order. hop_tested=/hop_untested= partition count= by the tested= lens below (1-hop, never transitive). "; // LB-G

// V1 fix (verifier finding 3, 2026-08-15): bodyless_defs= is a CALLEES-only attribute — main.cpp's emitter
// gates it behind `!wantCallers`, so a --callers document can never carry it. It used to sit inside
// kCallHierarchyLegendOpen above, which both forms print, so every --callers call paid ~235 B for a clause
// it could never need. Appended only on the callees form (see the call site in main.cpp), so the clause
// still appears verbatim wherever the attribute CAN appear — legendcoveragecheck's callees-side coverage is
// unaffected; only the callers-side dead weight is gone.
inline constexpr const char* kCallHierarchyLegendCalleesOnly =
    "callees-only: bodyless_defs= (when present) counts defs= that are bodyless declarations (header-only or forward-declared); zero callees may mean no body to read callees from, not truly no dependencies. ";

// The callers answer's next= reading in its two forms. callHierarchyNextSelector (callhierarchy.h) decides which
// one the emitter printed, and callHierarchyLegendOpen repeats that decision rather than re-deriving it.
inline constexpr const char* kCallersNextSelectorLegend = "next= is the one pasteable follow-up (the uses verb on this selector: the call sites). ";
inline constexpr const char* kCallersNextBareNameLegend = "next= is the one pasteable follow-up (the uses verb on the called name: all same-named definitions' call sites, including sites bound to other definitions, because a declined call names no single definition). ";
// L8 (train 29): the same two readings when next= is the NEXT PAGE of a capped callers answer and the uses verb rides as uses_next=.
// audit 1227 fix round 1 (G): a zero whose why= names unindexed:N continues at the literal grep (answergrade.h zeroFloorGrepNext). TEXT_PENDING.
inline constexpr const char* kCallersNextGrepLegend = "next= is the one pasteable follow-up (the literal grep on the name: it lists the file:line of the lines why=unindexed:N counts, in files the graph did not index). ";
inline constexpr const char* kCallersNextPageLegend = "next= is the one pasteable follow-up: the next page of this capped answer (the same call at next_offset=); uses_next= is the uses verb on this selector (the call sites). ";
inline constexpr const char* kCallersNextPageBareNameLegend = "next= is the one pasteable follow-up: the next page of this capped answer (the same call at next_offset=); uses_next= is the uses verb on the called name (all same-named definitions' call sites, including sites bound to other definitions, because a declined call names no single definition). ";
// C2 rider (train 31): the callees form's two readings — expand on the selector, or the next page with expand riding as expand_next=.
// USES-GQ-NEXT (VERB-CAP-071): a cut --uses / --graph-query page's root next= is its next page; present exactly when next= rides.
inline constexpr const char* kPageNextLegend = "next= is the one pasteable follow-up: the next page of this capped answer (the same call at next_offset=). ";
inline const char* pageNextLegend( bool on ) noexcept { return on ? kPageNextLegend : ""; }
inline constexpr const char* kCalleesNextExpandLegend = "next= is the one pasteable follow-up (expand on this selector: the body). ";
inline constexpr const char* kCalleesNextPageLegend = "next= is the one pasteable follow-up: the next page of this capped answer (the same call at next_offset=); expand_next= is expand on this selector (the body). ";

// The tested lens's reading for the form a document takes: an XML row omits a false tested=, the columnar array prints 0.
// ONE choice for --callers/--callees (callHierarchyLegendOpen below) and --impact (verbs_navigate.h runImpact), so the verbs
// cannot disagree about which form reads which sentence.
inline constexpr const char* testedLensLegend( bool isColumnar ) noexcept
{
    return isColumnar ? kTestedColumnLegend : kTestedRowLegend;
}

// The composed opener, one call for the caller — keeps the wantCallers/callees branch out of
// runCallHierarchy (already this file's largest dispatcher) rather than adding a ternary at the call site.
inline std::string callHierarchyLegendOpen( bool wantCallers, bool nextUsesBareName, bool isColumnar, bool nextIsPage = false, bool anyAsserted = false,
                                            bool nextIsGrep = false )
{
    const char* const callersNextClause = nextIsGrep   ? kCallersNextGrepLegend
                                          : nextIsPage ? ( nextUsesBareName ? kCallersNextPageBareNameLegend : kCallersNextPageLegend )
                                                       : ( nextUsesBareName ? kCallersNextBareNameLegend : kCallersNextSelectorLegend );
    const std::string testedClause = std::string( testedLensLegend( isColumnar ) ) + assertedLensLegend( isColumnar, anyAsserted );
    // F-02: the blind-spot clause rides with hop_tested=/hop_untested=, which both forms always carry.
    // P3 (L7): next= defined where the reader meets it — callers hand over the SITES (the uses verb on the same
    // selector, its @FILE:LINE spelling mirrored), callees the BODY whose callees these are (expand).
    // nextUsesBareName is the emitter's OWN decision, never re-derived here; no double hyphen in comment text.
    return wantCallers ? std::string( kCallHierarchyLegendOpen ) + testedClause + kTestedLensBlindSpotLegend + callersNextClause
                       : std::string( kCallHierarchyLegendOpen ) + testedClause + kTestedLensBlindSpotLegend + kCallHierarchyLegendCalleesOnly + ( nextIsPage ? kCalleesNextPageLegend : kCalleesNextExpandLegend );
}

// ── LB-G (r10 GitNexus round) — the DISPLAY-CAP clause the neighbour verbs share ─────────────────────────
// --callers/--callees/--uses grew a default row cap (pageview.h kCallHierarchyRowCap / kUseSiteRowCap), so
// their first screen can now carry shown=/capped= — and by legendcoveragecheck's rule an attribute a reader
// meets on the first screen has to be defined where they meet it. One literal for three verbs, for the same
// reason kRootRelPathsLegend was hoisted out of eighteen: a second wording is echo-site drift waiting to
// happen. It supersedes kPageRaiseCapClause for these three (that fragment defines limit= alone; this one
// defines the whole pair the cap actually emits) — --grep and --impact keep the shorter one, which is what
// their own baselines and gates are pinned against.
//
// EMITTED CONDITIONALLY, by capLegendClause() below. That is not byte-shaving for its own sake: these three
// verbs shipped for their whole life with no cap, so an answer that drops nothing must stay byte-identical
// to what it was — and THE TRUNCATION VOCABULARY (pageview.h) names exactly this shape conformant, citing
// --skill-scan, which emits the shown=/capped= pair only on a capped scan. Same rule the callees-only
// clause above already follows: a call never pays for vocabulary it cannot emit.
inline constexpr const char* kNeighbourCapLegend =
    "shown= is how many rows this answer PRINTED and capped=\"1\" says a default display cap dropped some; count= above stays the true total, never the page's length. A cut answer also carries total=/has_more=/next_offset= so a paging loop can continue from it: raise the default cap with limit=N (offset=M pages); on the root, limit=\"0\" means no explicit limit was given and the verb's own default page size shaped the window — never a zero-row page. ";

// `active` is pageDisclosure()'s own activity decision, passed in rather than re-derived, so the clause and
// the attributes it defines can never disagree about whether they are present.
inline const char* capLegendClause( bool active ) noexcept
{
    return active ? kNeighbourCapLegend : "";
}

// ── TIER-3 DECLINES — declined_calls= on the callers, callees and impact answers (test/declinecheck.sh) ────
// A call whose candidates are two or more same-language definitions, none in the caller's file or directory,
// and that no qualifier or receiver rule pinned, gets NO edge: the resolver declines to guess. So does a call the
// builtin-method name gate refused (graph.h BuiltinMethodGate), whatever the number of definitions. Until this
// clause the decline was also SILENT, so count="0" read as "no caller exists" about a call the resolver had
// seen. One sentence for the three answers and their MCP twins, emitted exactly when the attribute is:
// declinedCallsLegend( bool ) takes the emitter's own attribute-present condition, never a re-derivation. No
// double hyphen anywhere, because it lands inside an XML comment.
inline constexpr const char* kDeclinedCallsLegend =
    "declined_calls=K (absent when 0) counts call SITES the resolver declined to bind: the called name has two or more same-language definitions, none in the caller's file or directory, and no qualifier, receiver type or include chose one (tier 3); a name gate or Ruby's side/new rule may decline one (the callers and callees <dc> rows say which, gate=; a declined new carries none). No edge exists and no count or row here includes them (the map header's declined=). Callers form: declined calls that could have meant this selector's definitions; impact form: that could have reached SYM or a symbol in its radius; callees form: declined calls these definitions make. Each call counts once however many candidates it had; the uses verb on the called name lists the sites. ";
// The builtin-method name gate's declines (graph.h BuiltinMethodGate) ride the same count with ONE definition possible;
// this clause is charged only where the gate declined at least one call in the graph (Graph::gateDeclinedCalls), so an
// answer on a tree the gate never touched keeps its bytes.
inline constexpr const char* kDeclinedCallsGateClause =
    "It also counts a call named like a builtin-type method (dict.get, list.append) whose bound definitions' classes the caller's file never names. ";
// The standard-member gate's declines (graph.h StdMemberGate, one name row per language) ride the same count, with ONE definition possible and in
// the caller's own file or directory too; charged only where that gate declined at least one call in the graph
// (Graph::stdMemberDeclinedCalls), so a tree it never touched keeps its bytes. What it does NOT mean is in the same breath.
inline constexpr const char* kDeclinedCallsStdClause =
    "It also counts a call named like a standard-type member of its language (per-language name lists: C++ containers, strings, optional, smart pointers, v.push_back, s.size; Rust collections, strings, Option, Result, v.push, xs.iter) on a receiver no rule tied to an in-tree class: the standard library's own member may be the one called, so no in-tree namesake is bound; it is not a claim that the receiver is a standard type, and a Rust receiver of an in-tree type that no rule typed is declined too (Rust types a parameter, local or field written or constructed as an in-tree type by its name, path or use alias, and a call result; not a generic bound, dyn or impl Trait, a type alias, a glob of a glob, a tuple-struct field, a pattern other than a plain name, or a value behind Option, Result, Rc, Arc, RefCell, Cell, Mutex or RwLock). ";
inline constexpr const char* kInertDeclinedCallsClause =
    "In the callees form it also counts ordinary Elixir call candidates in inert quote AST after unquote/unquote_splicing re-entry. "
    "These sites have no uses rows or target candidates, so they contribute no caller or impact declined_calls= candidate list. ";
inline const char* declinedCallsLegend( bool on ) noexcept { return on ? kDeclinedCallsLegend : ""; }
inline const char* declinedCallsGateLegend( bool on ) noexcept { return on ? kDeclinedCallsGateClause : ""; }
inline const char* declinedCallsStdLegend( bool on ) noexcept { return on ? kDeclinedCallsStdClause : ""; }
// The callees answer's <stdm> line (graph.h stdMemberCallsMadeBy): rides exactly when the line does.
inline constexpr const char* kStdMemberCallsLegend =
    "<stdm n= calls=>: of declined_calls=, the calls these definitions make that are named like a standard-type member of their language (C++ containers, strings, optional, smart pointers; Rust collections, strings, Option, Result; n=, each name once) on a receiver no rule tied to an in-tree class; calls= how many. No edge and no row: the standard library's own member may be the one called, and so may an in-tree namesake. It is not a claim that the receiver is a standard type, and a Rust receiver of an in-tree type that no rule typed is listed too (Rust types a parameter, local or field written or constructed as an in-tree type by its name, path or use alias, and a call result; not a generic bound, dyn or impl Trait, a type alias, a glob of a glob, a tuple-struct field, a pattern other than a plain name, or a value behind Option, Result, Rc, Arc, RefCell, Cell, Mutex or RwLock). It does not list every standard-library call the body makes: a name with no in-tree definition never had a candidate to decline. ";
inline const char* stdMemberCallsLegend( bool on ) noexcept { return on ? kStdMemberCallsLegend : ""; }
// CALLEE-GAP: the <unres> line's clause, exactly when the line rides (XML; the JSON forms carry no legend).
inline constexpr const char* kUnresolvedCallsLegend =
    "<unres n= calls= more=>: calls these definitions make that have NO edge, NO row and NO <dc> although the called name (n=, "
    "each once, first call first) is defined in this tree: every definition was ruled out (another language, the written "
    "qualifier, a local, closure or known-indirect call); calls= how many, more= further names not listed. Not a claim the "
    "call reaches an in-tree definition; read the line in the body (next=). ";
inline const char* unresolvedCallsLegend( bool on ) noexcept { return on ? kUnresolvedCallsLegend : ""; }
// --test-gate's own short form: the same attribute and unit, sized for a verb whose legend has an absolute byte budget
// (test/testgatelegendbudgetcheck.sh), so it defines the one form it emits rather than all three.
inline constexpr const char* kDeclinedCallsTestGateLegend =
    "declined_calls=K (absent when 0): K call SITES the resolver declined to bind that could have reached the change or its radius (the map's declined=); a test behind one is in no row here. ";
// The clause and, where the gate declined in this graph, its gate sentence — the one spelling every declined_calls= emitter uses.
inline std::string declinedCallsLegendWithGate( bool on, bool gateDeclined, bool inertDeclined = false )
{
    return std::string( declinedCallsLegend( on ) ) + declinedCallsGateLegend( on && gateDeclined ) + ( on && inertDeclined ? kInertDeclinedCallsClause : "" );
}
// The same, plus the standard-member gate's sentence where that gate declined in this graph (graph.h StdMemberGate).
inline std::string declinedCallsLegendWithGates( bool on, bool gateDeclined, bool stdDeclined, bool inertDeclined = false )
{
    return declinedCallsLegendWithGate( on, gateDeclined, inertDeclined ) + declinedCallsStdLegend( on && stdDeclined );
}

// ── lane declined-sites: the <dc> rows (declinedsites.h) ────────────────────────────────────────────────────────────
// Where <dc> rows ride, the clause above cannot say "no count or row here includes them": the rows name those calls. This
// twin says so instead (gates review R9) and is the one such an answer carries; everything else in it is the clause above.
inline constexpr const char* kDeclinedCallsRowsLegend =
    "declined_calls=K (absent when 0) counts call SITES the resolver declined to bind: the called name has two or more same-language definitions, none in the caller's file or directory, and no qualifier, receiver type or include chose one (tier 3); a name gate or Ruby's side/new rule may decline one, see gate= (a declined new carries none). No edge exists and no count here includes them; the <dc> rows below name them (the map header's declined=). Callers form: declined calls that could have meant this selector's definitions; impact form: that could have reached SYM or a symbol in its radius; callees form: declined calls these definitions make. Each call counts once however many candidates it had; the uses verb on the called name lists the sites. ";
// Beside <dc> rows the rows clause says the rows name the declined calls; the inert quoted sites it also counts have none.
inline constexpr const char* kInertNoDcRowClause = "No <dc> row names those quoted sites: they reach no decline site. ";
// inertDeclined (#380): the callees form's Elixir inert quote sites ride the same count with no <dc> row (they never reach a
// decline site), so their clause follows the gate sentences either way, exactly as declinedCallsLegendWithGates spells it.
inline std::string declinedCallsLegendForRows( bool on, bool gateDeclined, bool stdDeclined, bool dcRows, bool inertDeclined = false )
{
    if( !dcRows )
    {
        return declinedCallsLegendWithGates( on, gateDeclined, stdDeclined, inertDeclined );
    }
    return std::string( kDeclinedCallsRowsLegend ) + declinedCallsGateLegend( gateDeclined ) + ( inertDeclined ? std::string( kInertDeclinedCallsClause ) + kInertNoDcRowClause : std::string() ) + declinedCallsStdLegend( stdDeclined );
}
// The <dc> clause, in the gates review's words (R10): what a row is, and above all what it is NOT. Each later sentence rides
// only where its attribute does, so an answer pays for the vocabulary it prints.
inline constexpr const char* kDeclinedSitesLegend =
    "<dc>: a call SITE the resolver declined to bind; NOT an edge and NOT a caller or callee claim (counted in declined_calls=, never in count= or a row above). cands=K: K in-tree definitions the call could have meant (K may be 1); the resolver proved none; not a claim this call reaches any of them (it may reach an out-of-tree, builtin or standard-library method). ";
inline constexpr const char* kDeclinedSitesCalleesForm =
    "<dc n= l= via=\"declined\">: the called name and the line of the call, in the body of one of these definitions. ";
inline constexpr const char* kDeclinedSitesCallersForm =
    "<dc in= p= via=\"declined\">: the definition making the call and the call's file:line, listed because its candidates include a definition of this selector. ";
// BAND DC (declinedsites.h declinedSitesColumnsXml): the same two readings where the rows ride as the columnar <dcols> block
inline constexpr const char* kDeclinedSitesCalleesColumns =
    "<dcols n= via=\"declined\" fields=>: the <dc> sites as parallel arrays in one row order (an empty cell: no value): name, line the called name and the line of the call, in the body of one of these definitions. ";
inline constexpr const char* kDeclinedSitesCallersColumns =
    "<dcols n= via=\"declined\" fields=>: the <dc> sites as parallel arrays in one row order (path indexes <paths>; an empty cell: no value): in, path:line the definition making the call and the call's file:line, listed because its candidates include a definition of this selector. ";
inline constexpr const char* kDeclinedSitesSideClause =
    "gate=side: a Ruby call whose in-reach definitions answer on the other side of self. ";
inline constexpr const char* kDeclinedSitesNameGateClause =
    "gate=builtin|std: declined by the builtin-method or the standard-member name gate (per-language name lists, C++ and Rust). ";
// lane L6 (ifacedispatch.h): the interface-typed dispatch rows, and a generic receiver's bound
inline constexpr const char* kDeclinedSitesIfaceClause =
    "gate=\"iface\": the receiver's recorded type is an interface, trait or abstract class, and cands=K counts the methods of the called name its implementors in this tree own (and its own default): K implementors of the receiver's interface; which one runs is unproven. K is a floor where a type conforms with no implements clause (a TypeScript object literal or matching class is not counted). Never a by-name list. ";
inline constexpr const char* kDeclinedSitesBoundClause =
    "bound=\"G: T\": the receiver is a generic G bounded by trait T; its candidates are T's implementors', never resolved by name. ";
inline constexpr const char* kDeclinedSitesIfaceClauseMcp =
    "gate iface: the receiver's recorded type is an interface, trait or abstract class, and cands counts the methods of the called name its implementors in this tree own (and its own default): K implementors of the receiver's interface; which one runs is unproven; K is a floor where a type conforms with no implements clause (TypeScript). bound (G: T): a generic receiver bounded by trait T. ";
// lane L6: an edge via="impl" — the one implementor in the tree (a row of the callers / callees answers, a map <c>)
inline constexpr const char* kViaImplLegend =
    "via=\"impl\" on a row: the receiver's recorded type is an interface, trait or abstract class whose only implementor in this tree owns the called method, so the edge is to it; an implementor outside the tree, or one a macro writes, may exist. ";
inline const char* viaImplLegend( bool on ) noexcept { return on ? kViaImplLegend : ""; }
// BX1 FIX 2 (callhierarchy.h macroSeeThroughRows, test/verbfixcheck.sh F2): exactly when a callers row is a see-through row.
inline constexpr const char* kViaMacroLegend =
    "via=\"macro:NAME\" on a row: it calls of= only through the C function-like macro NAME (a t=macro row here) whose text calls "
    "of= (scanned, not expanded); one macro hop; after the direct callers, in count=, with that macro row's of_def. ";
inline constexpr const char* kViaMacroColumnarClause = "format=columnar carries it as the <via> column (3 = via=\"macro:NAME\", NAME the t=macro row it calls). ";
inline const char* viaMacroLegend( bool on ) noexcept { return on ? kViaMacroLegend : ""; } // the columnar clause rides at the call site
// The --uses twin: exactly when the root carries via_macro=.
inline constexpr const char* kUsesViaMacroLegend =
    "via=\"macro:NAME\" on a <u> row: the site invokes the C function-like macro NAME, whose replacement text uses of= (one macro "
    "hop); via_macro=N: N such rows, after the direct and alias ones, counted in count= (the columnar form lists them last, "
    "with no name). ";
inline const char* usesViaMacroLegend( bool on ) noexcept { return on ? kUsesViaMacroLegend : ""; }
// lane bx2-fix2-ceiling (callhierarchy.h macroCeiling): exactly when the root carries via_macro_capped=.
inline constexpr const char* kViaMacroCappedLegend =
    "Per macro one row per file, at most 16 files: via_macro_capped=N more are not listed (nor in count=); via_macro_next= lists "
    "the macro with most whole. ";
inline const char* viaMacroCappedLegend( bool on ) noexcept { return on ? kViaMacroCappedLegend : ""; }
inline constexpr const char* kDeclinedSitesOfDefCallees =
    "of_def=K on a <dc>: the definition (ix=K) making the call, a fact. ";
inline constexpr const char* kDeclinedSitesOfDefCallers =
    "of_def=K~d on a <dc>: its candidates include definition group K; never a claim it calls K. ";
inline constexpr const char* kDeclinedSitesCutClause =
    "shown_dc=N: the <dc> rows printed (the callers form cuts file-first: each file's first site before any file's second), dc_capped=1 the rest are cut; dc_next= is the call that lists every site. ";
inline constexpr const char* kDeclinedSitesCandClause =
    "cand= (legend full only): the candidate definitions as file:line, cand_more= how many more. ";
// The impact answer printed no <dc> row (gates review Q4) and pointed at the callers verb instead; since lane ix2-slice (IX-4) it
// prints the rows (declinedsites.h impactDeclinedRows: one per counted call), so the pointer sentence is gone.
// What one answer's <dc> rows carry, read off the rows it prints (never re-derived).
struct DeclinedSitesLegendFlags
{
    bool any = false; // a <dc> row is printed
    bool callersForm = false; // in= p= rows (callers, safe-delete) rather than n= l= (callees)
    bool side = false; // a row says gate="side"
    bool nameGate = false; // a row says gate="builtin" or gate="std"
    bool ofDef = false; // a row carries of_def=
    bool cut = false; // the root carries shown_dc= / dc_next=
    bool cand = false; // a row carries cand= (legend full)
    bool iface = false; // a row says gate="iface" (lane L6)
    bool bound = false; // a row carries bound= (lane L6)
    bool columns = false; // BAND DC: the rows ride as the columnar form's <dcols> arrays (declinedsites.h)
};
// train 28 (declined-sites review N3): the MCP twins carry the same sites as "declined_sites" entries with their own keys, so
// their declined_note names those keys ({name, line, cands, via} / {in, file, line, cands}) instead of the XML attributes.
inline constexpr const char* kDeclinedSitesMcpLead =
    "declined_sites: each entry a call SITE the resolver declined to bind; NOT an edge and NOT a caller or callee claim (counted in declined_calls, never in count or a row above). cands: the number of in-tree definitions the call could have meant (it may be 1); the resolver proved none; not a claim this call reaches any of them (it may reach an out-of-tree, builtin or standard-library method). ";
inline constexpr const char* kDeclinedSitesCalleesFormMcp =
    "{name, line, via=declined}: the called name and the line of the call, in the body of one of these definitions. ";
inline constexpr const char* kDeclinedSitesOfDefCalleesMcp =
    "of_def [K] on an entry: the definition (ix=K) making the call, a fact. ";
inline constexpr const char* kDeclinedSitesOfDefCallersMcp =
    "of_def [K~d] on an entry: its candidates include definition group K; never a claim it calls K. ";
inline constexpr const char* kDeclinedSitesCutClauseMcp =
    "shown_dc: the entries listed (the callers form cuts file-first: each file's first site before any file's second), dc_capped: 1 when cut; dc_next: the call that lists every site. ";
inline constexpr const char* kDeclinedSitesCandClauseMcp =
    "candidates (legend full only): the candidate definitions as file:line, cand_more how many more. ";
inline constexpr const char* kDeclinedSitesCallersFormMcp =
    "{in, file, line, via=declined}: the definition making the call and the call's file and line, listed because its candidates include a definition of this selector. ";
// The clause that says what one site's fields are: the columnar block's (never on an MCP twin: its entries are JSON), else the row's
inline const char* declinedSitesFormClause( const DeclinedSitesLegendFlags& f, bool mcp ) noexcept
{
    if( f.columns )
    {
        return f.callersForm ? kDeclinedSitesCallersColumns : kDeclinedSitesCalleesColumns;
    }
    if( f.callersForm )
    {
        return mcp ? kDeclinedSitesCallersFormMcp : kDeclinedSitesCallersForm;
    }
    return mcp ? kDeclinedSitesCalleesFormMcp : kDeclinedSitesCalleesForm;
}
inline std::string declinedSitesLegend( const DeclinedSitesLegendFlags& f, bool mcp = false )
{
    if( !f.any )
    {
        return {};
    }
    std::string out( mcp ? kDeclinedSitesMcpLead : kDeclinedSitesLegend );
    out += declinedSitesFormClause( f, mcp );
    out += f.side ? kDeclinedSitesSideClause : "";
    out += f.nameGate ? kDeclinedSitesNameGateClause : "";
    out += f.iface ? ( mcp ? kDeclinedSitesIfaceClauseMcp : kDeclinedSitesIfaceClause ) : "";
    out += f.bound && !mcp ? kDeclinedSitesBoundClause : "";
    out += f.ofDef ? ( f.callersForm ? ( mcp ? kDeclinedSitesOfDefCallersMcp : kDeclinedSitesOfDefCallers )
                                     : ( mcp ? kDeclinedSitesOfDefCalleesMcp : kDeclinedSitesOfDefCallees ) )
                   : "";
    out += f.cut ? ( mcp ? kDeclinedSitesCutClauseMcp : kDeclinedSitesCutClause ) : "";
    out += f.cand ? ( mcp ? kDeclinedSitesCandClauseMcp : kDeclinedSitesCandClause ) : "";
    return out;
}

// ── reference-as-value round (src/valuerefs.h, src/ingest_valuerefs.h) ─────────────────────────────────────────
// Each clause rides ONLY a document that carries the attribute or rows it defines (value_refs= / <vrs>), so an answer
// with no value reference keeps its bytes. What a row does NOT mean is said in the same breath: it is matched by name,
// it is not a proven call, and no count or reach includes it.
inline constexpr const char* kValueRefsCallersLegend =
    "value_refs=N (absent when 0) counts <vr> rows: the function is USED AS A VALUE, not called: stored into a table, field or variable, or passed as an argument, matched by name. It is not a proven call; count= and every reach exclude it. <vrs total= shown= capped= next=> is their window (capped=\"1\": rows cut, next= pages every site). <vr in_id= bind= into= called_by=>: the enclosing symbol, the binding site file:line, where the value lands, and the functions that may call through that slot (a called parameter, or tbl[k]() / tbl.k() on the same declaration). ";
inline constexpr const char* kValueRefsCalleesLegend =
    "value_refs=N (absent when 0) counts <vr> rows: functions this one uses AS VALUES (stored or passed), matched by name, and with through= the ones it may call through a parameter or table (through= is the written callee). It is not a proven call; count= excludes them. <vrs total= shown= capped= next=> is their window. <vr to= def= bind= into= through= sites=>: the function, its definition, the binding site, where the value lands, the call through it, and how many binding sites one to=/through= pair joins. ";
inline constexpr const char* kValueRefsReachLegend =
    "value_refs=N (absent when 0) counts <vr> rows: SYM is USED AS A VALUE at bind= (stored into into= or passed), matched by name. It is not a proven call: reaches= and impact_reaches= exclude them, and a caller that runs it through that slot is not in the radius. <vrs total= shown= capped= next=> is their window; <vr in_id= bind= into= called_by=>: the enclosing symbol, the binding site, where it lands, functions that may call through it. ";
inline constexpr const char* kValueRefsSafeDeleteLegend =
    "value_refs=N (absent when 0): SYM is USED AS A VALUE N times (a table, field or argument holds it; matched by name, not a proven call). Each such site (a decorator row aside: a fact about the definition) is in uses=; any row keeps risk off none-found, and any row made outside SYM itself keeps dead_code_candidate at 0: deleting SYM breaks the table even though no call reaches it (a function that only stores ITSELF, timer_set( tick ) inside tick, can still be a candidate, as a recursive self-call is no caller). <vrs>/<vr in_id= bind= into= called_by=> list them. ";
inline constexpr const char* kToValueRefsLegend =
    "to_value_refs=N (absent when 0): to= is USED AS A VALUE N times (stored or passed, matched by name); a run through such a slot is not a proven call and is no hop here: the callers verb on to= lists the binding sites and called_by=. ";
inline constexpr const char* kUsesValueRoleLegend =
    "role=\"value\" (reference-as-value round): the function is USED AS A VALUE there, stored into a table, field or variable or passed as an argument, matched by name with the callers verb's own visibility rules. It is not a proven call; the callers verb shows where the value lands and who may call through it. A decorator row is a fact about the definition, not a site: the callers verb lists it, this verb does not. ";
// The value walk's depth cut (ingest_valuerefs.h kVrMaxDepth, valuerefs.h valueRefsDepthAttrXml): rides EVERY answer
// that carries value_refs_depth_capped=, whether value_refs= is there or not — a zero beside it is the floor it names.
inline constexpr const char* kValueRefsDepthLegend =
    "value_refs_depth_capped=N (absent when 0): N indexed files of this language family (every family on the dead-code list) nest deeper than the value-reference walk's 512-level cap (a long else-if chain, a deep expression), and a function used as a value below that depth is not seen: value_refs= (absent or not) is a floor there, and a reading built on it (dead_code_candidate=, risk=none-found, the dead-code list) may miss a table that holds the function. value_refs_depth_at= is the first cut, file:line: read the code there for value uses. ";
inline const char* valueRefsDepthLegend( bool on ) noexcept { return on ? kValueRefsDepthLegend : ""; }
inline const char* usesValueRoleLegend( bool on ) noexcept { return on ? kUsesValueRoleLegend : ""; }
inline const char* valueRefsLegend( bool on, bool callersSide ) noexcept
{
    return on ? ( callersSide ? kValueRefsCallersLegend : kValueRefsCalleesLegend ) : "";
}
inline const char* valueRefsReachLegend( bool on ) noexcept { return on ? kValueRefsReachLegend : ""; }
inline const char* valueRefsSafeDeleteLegend( bool on ) noexcept { return on ? kValueRefsSafeDeleteLegend : ""; }
inline const char* toValueRefsLegend( bool on ) noexcept { return on ? kToValueRefsLegend : ""; }

// audit 1227 F1/F2 (answergrade.h unindexedSites, the callers grade's why=unindexed scan): unindexed_sites=N on --impact and
// --safe-delete, present-only. TEXT_PENDING (owner wording): the two readings below.
inline constexpr const char* kUnindexedSitesLegend =
    "unindexed_sites=N (absent when 0, and not computed when another attribute here already says a caller may be missing): N lines in files the graph did not index (an extension no grammar reads, or a file over the size "
    "cap) name SYM as a whole word, docs aside. A call there is in no count, edge or row here, so a caller may be missing; the callers "
    "verb lists the same scan as why=unindexed:N. ";
inline const char* unindexedSitesLegend( bool on ) noexcept { return on ? kUnindexedSitesLegend : ""; }
// audit 1227 fix round 1 (rev-h1 fxcap): the impact root's unindexed_candidates_capped=1, --grep's word for the same cut. TEXT_PENDING.
inline constexpr const char* kUnindexedCappedImpactLegend =
    "unindexed_candidates_capped=1 (present only when true): the scan behind unindexed_sites= did not read every file the graph did not "
    "index (past the crawl's 500-row cap or the scan's byte budget), so a caller there may be missing however small unindexed_sites= is. ";
inline const char* unindexedCappedImpactLegend( bool on ) noexcept { return on ? kUnindexedCappedImpactLegend : ""; }
// audit 1227 F1 + X4 A (answergrade.h zeroCallerFloorWhy): callers_why= on --safe-delete and --edit-check beside callers="0", present
// only when the callers grade names a reason beyond the zero. TEXT_PENDING (owner wording).
inline constexpr const char* kCallersWhyLegend =
    "callers_why=K[:N],... (absent when the zero is all it says): beside callers=\"0\", the callers verb's own grade of this caller set, its "
    "why= kinds, each a reason a caller may be missing: unindexed:N lines in files the graph did not index name SYM, lang a call this "
    "language makes implicitly (with, for, an operator, a constructor), degraded, hook, unread as the callers verb defines them. ";
inline const char* callersWhyLegend( bool on ) noexcept { return on ? kCallersWhyLegend : ""; }


// ONE absent-at-zero count attribute: ` name="N"`, or nothing at all when count is 0. declined_calls= below and
// --skipped's extent_suspect_files=/macro_blanked_files= (root) and extent_suspect_syms=/macro_blanked= (<h> rows)
// all spell through it, so the shape has one definition instead of a copy per verb.
// `json` spells the same count as a key instead: `,"name":N` (imports_unresolved= is the one caller today).
// countField is the same spelling for a count that is present even at 0 (a pass that ran and found none).
inline std::string countField( std::string_view name, std::size_t count, bool json )
{
    const std::string n = std::to_string( count );
    return json ? ",\"" + std::string( name ) + "\":" + n : " " + std::string( name ) + "=\"" + n + "\"";
}
inline std::string countFieldOrEmpty( std::string_view name, std::size_t count, bool json )
{
    return count == 0 ? std::string() : countField( name, count, json );
}
inline std::string countAttrXmlOrEmpty( std::string_view name, std::size_t count )
{
    return countFieldOrEmpty( name, count, /*json=*/false );
}
// IMPACT-TEST-TIER: the radius's test tier (graph.h radiusTiers) and the ignore-tests disclosure, one spelling for --impact's
// three dialects, its MCP twin and --safe-delete. Both absent when inert: no test in the reach, no ignore-tests.
inline std::string radiusTestTierFields( std::size_t radiusTests, bool testsIgnored, bool json )
{
    return countFieldOrEmpty( "radius_tests", radiusTests, json ) + ( testsIgnored ? std::string( json ? ",\"tests_ignored\":true" : " tests_ignored=\"1\"" ) : std::string() );
}
// The impact root's two unindexed-scan fields, one spelling for the XML / columnar roots and the JSON object (and the MCP twin)
inline std::string unindexedSitesFields( std::size_t sites, bool capped, bool json )
{
    return countFieldOrEmpty( "unindexed_sites", sites, json ) + ( !capped ? std::string() : json ? std::string( ",\"unindexed_candidates_capped\":1" )
                                                                                                  : std::string( " unindexed_candidates_capped=\"1\"" ) );
}
// The same absent-when-empty shape for a TEXT value the caller already escaped for its dialect: ` name="v"` or `,"name":"v"`
// (grep's pattern_meta= and its MCP twin spell through it).
inline std::string textFieldOrEmpty( std::string_view name, std::string_view escaped, bool json )
{
    if( escaped.empty() )
    {
        return {};
    }
    return json ? ",\"" + std::string( name ) + "\":\"" + std::string( escaped ) + "\"" : " " + std::string( name ) + "=\"" + std::string( escaped ) + "\"";
}

// The attribute and the key, one spelling each, absent at zero like bodyless_defs= and graph_unindexed=.
inline std::string declinedCallsAttrXml( std::size_t declinedCalls )
{
    return countAttrXmlOrEmpty( "declined_calls", declinedCalls );
}
inline std::string declinedCallsKeyJson( std::size_t declinedCalls )
{
    return declinedCalls > 0 ? ",\"declined_calls\":" + std::to_string( declinedCalls ) : std::string();
}

inline std::string declinedLiteralCallsAttrXml( std::size_t declinedLiteralCalls )
{
    return countAttrXmlOrEmpty( "declined_literal_calls", declinedLiteralCalls );
}

inline constexpr const char* kDeclinedLiteralCallsLegend =
    "declined_literal_calls=K (absent when 0) counts built-in member call sites on JavaScript/TypeScript literals (such as \"string\".replace or [].map) dropped because an in-repo definition shares the member name. ";
inline const char* declinedLiteralCallsLegend( bool on ) noexcept { return on ? kDeclinedLiteralCallsLegend : ""; }

// ── declined_iface= on the callers and impact answers and their MCP twins (callhierarchy.h declinedIfaceCallsNaming) ──
// Declined TypeScript calls that share their name with an interface or abstract signature. The resolver does not narrow
// on a type annotation, so `r.match()` with `r: Router` is declined once `match` has several definitions, and the
// interface's own answer could have no count for it. The match is by NAME (the receiver's type is not read), so a
// counted call MAY go through the interface; the count is not a subset of declined_calls=. Absent at zero; its clause
// rides exactly when the attribute does. No double hyphen anywhere, because it lands inside an XML comment.
inline constexpr const char* kDeclinedIfaceLegend =
    "declined_iface=K (absent when 0) counts declined TypeScript call SITES that share their called name with a method signature with no body in this tree (an interface or abstract member; an overload signature in the same class as its implementation is not one). It matches by NAME only: the receiver's type is not read, so a counted call MAY go through that interface or may be another same-named method (a string's match, say). The resolver does not narrow a call on a TypeScript type annotation, so a call through an interface-typed receiver is declined once the name has two or more definitions: it has no caller row and no share of count=, and declined_calls= may miss it (the bodyless signature can sit outside its candidates). It counts the declined calls that could have meant these definitions (or, for impact, a symbol in the radius) and those sharing the name of a signature among them, each once, so it is NOT a subset of declined_calls= and can exceed it; the uses verb on the called name lists the sites. ";
inline const char* declinedIfaceLegend( bool on ) noexcept { return on ? kDeclinedIfaceLegend : ""; }
inline std::string declinedIfaceAttrXml( std::size_t declinedIface )
{
    return countAttrXmlOrEmpty( "declined_iface", declinedIface );
}
inline std::string declinedIfaceKeyJson( std::size_t declinedIface )
{
    return countFieldOrEmpty( "declined_iface", declinedIface, /*json=*/true );
}

// ── impls= on the impact, callers and safe-delete roots, from_impls=/to_impls= on path (contractseed.h widenContractSeeds) ──
// BODILESS-SEED: the selector named a contract method (an interface or abstract member with no body of its own), so the
// answer is seeded from its implementors' same-named bodied methods as well, and defs= counts them. Present exactly when a
// contract seed is (0 included: no implementor in the tree, so the zero beside it is none found); absent otherwise.
inline constexpr const char* kImplsLegend =
    "impls=K (path: from_impls=/to_impls=; absent unless the selector names a method with no body of its own on an interface or abstract type) counts the same-named bodied methods of that type's implementors (the extends/implements map the lego verb lists; a structurally typed language whose map lists none, such as Go, the types whose methods cover every name the type declares, by name). A call through the interface binds to one of those bodies or is declined with them as candidates, never to the signature, so they join defs= as seeds and the answer reads what such a call runs. impls=0: no implementor in this tree, so a zero beside it is none found; an implementor outside the tree, a generated one or an object literal may exist. ";
inline const char* implsLegend( bool on ) noexcept { return on ? kImplsLegend : ""; }
inline std::string implsFieldOrEmpty( std::string_view name, std::size_t contracts, std::size_t impls, bool json )
{
    // present whenever the selector named a contract: countFieldOrEmpty's spelling, and the zero it omits spelled out
    const std::string zero = json ? ",\"" + std::string( name ) + "\":0" : " " + std::string( name ) + "=\"0\"";
    if( contracts == 0 )
    {
        return {};
    }
    return impls > 0 ? countFieldOrEmpty( name, impls, json ) : zero;
}
inline std::string implsAttrXml( std::size_t contracts, std::size_t impls )
{
    return implsFieldOrEmpty( "impls", contracts, impls, /*json=*/false );
}
inline std::string implsKeyJson( std::size_t contracts, std::size_t impls )
{
    return implsFieldOrEmpty( "impls", contracts, impls, /*json=*/true );
}

// ── Depth-labelled --impact (0.6.5): by_depth= on the root, d= on the rows ──────────────────────────────────────────
// `counts` is graph.h depthCounts over the FULL reach set: element k counts the rows first reached at hop k+1. One
// spelling per dialect, shared by the CLI --impact and its MCP twin so the two cannot drift. Absent when the reach set
// is empty (reaches="0" has no depth to partition). The XML form spells each depth (`1:9,2:20`) rather than relying on
// position: a reader never has to count commas to learn which depth a number belongs to.
inline std::string byDepthField( std::span<const std::uint32_t> counts, bool json )
{
    if( counts.empty() )
    {
        return {};
    }
    std::string out = json ? ",\"by_depth\":[" : " by_depth=\"";
    for( std::size_t k = 0; k < counts.size(); ++k )
    {
        out += json ? std::string( k ? "," : "" ) : ( k ? "," : "" ) + std::to_string( k + 1 ) + ":";
        out += std::to_string( counts[k] );
    }
    out += json ? ']' : '"';
    return out;
}
inline std::string byDepthAttrXml( std::span<const std::uint32_t> counts )
{
    return byDepthField( counts, false );
}
// The JSON twin is an array: element i is depth i+1 (a JSON consumer indexes it; the XML reader reads it).
inline std::string byDepthKeyJson( std::span<const std::uint32_t> counts )
{
    return byDepthField( counts, true );
}

// The legend clause, one per dialect (the columnar form carries the depth as a dense column, not a row attribute).
// Emitted INSIDE an XML comment: no double hyphen.
inline constexpr const char* kImpactDepthLegend =
    "d=N on <s>: hop depth (1 = calls SYM directly; the shortest call chain), printed on the first row and where it changes "
    "(a row without d= has the depth above it). Rows run d=1 first, non-tests first within a depth, then PageRank, so a cut drops the deepest "
    "rows first; by_depth=k:n,… counts reaches= per depth and sums to it, so a capped answer states the depth it stopped in. ";
inline constexpr const char* kImpactDepthColumnarLegend =
    "the depth column: each row's hop depth (1 = calls SYM directly; the shortest call chain). Rows run depth 1 first, "
    "non-tests first within a depth, then PageRank, so a cut drops the deepest rows first; by_depth=k:n,… counts reaches= per depth and sums "
    "to it, so a capped answer states the depth it stopped in. ";
// idea #6 (lane lean-trio): the per-file rollup and the umbrella-header count, each said exactly when it rides — the
// rollup whenever the reach set is non-empty (XML forms only: the JSON form carries it as "files", columnar not at all),
// the umbrella sentence only beside importers_umbrella=. Shared by the CLI arm and the MCP twin, byte-identical.
// fix27: `hedged` = a listed rf row carries via= or by_name= (a multi-definition selector only); its sentence rides then.
// for-body-slot FIX1 R1: `importersCut` = the root carries importers_next= (sizeImportTier: the <f> listing was cut). Its
// definition rides then, unless the umbrella sentence (which defines it too) already does — legendcoveragecheck (A).
// L7 (typeuse.h): what the <files> element says about the type tier — `typed` = of= is a type and its tier ran (the rollup
// rides on every type impact, cut or not); typeDefs > 1 / typeCapped exactly when it carries type_defs= / type_capped=.
struct ImpactRollupTypeClauses
{
    bool typed = false;
    std::size_t typeDefs = 0;
    bool typeCapped = false;
};

inline std::string impactTypeRollupLegend( const ImpactRollupTypeClauses& t )
{
    std::string out = "TYPE IMPACT (of= is a class, struct, named type or interface): the walk also starts from every symbol that NAMES it, "
                      "read by the parser in a type position (a declaration, parameter, field, return type, cast, template argument, base or "
                      "implements clause; TS/JS also instanceof and extends; Python annotations and base classes; every definition inside a Rust impl block "
                      "whose header names it), so d=1 holds those beside "
                      "its callers and their callers follow; type_users= counts them. rf d=\"0\": the file defining of=; via=\"type\": every "
                      "reached symbol there is reached only through a type mention (with syms=\"0\": the file names the type outside every "
                      "indexed definition); by_type=K: K of its syms= are. With no limit= the listing holds every d=\"0\" file and every d=\"1\" file a type mention reaches (up to 200), then cuts as above. A mention is matched by its spelled name (a qualified one by its last segment); a name reached through a "
                      "standard-library path (Rust std::, core::, alloc::; C++ std::) is that library's type and is skipped; inside a generic that declares a "
                      "type parameter of that name (C++, Rust, TS, Go, Java) the name is the parameter and is skipped. Captured for C, C++, ObjC, "
                      "Go, Rust, Java, TS/JS and Python; other languages add no type users, nor do a Python string annotation (\"Cell\"), "
                      "a qualified Python base (mod.Base) or a Go type that satisfies an interface implicitly (no clause names it): floors. ";
    if( t.typeDefs > 1 )
    {
        out += "type_defs=K: K indexed type definitions share that name, so a type row may depend on a namesake. ";
    }
    if( t.typeCapped )
    {
        out += "type_capped=\"1\": the type-mention walk stopped at its 50000-match budget, which no flag raises; the type rows are a floor. ";
    }
    return out;
}

inline std::string impactRollupLegend( bool rollup, bool umbrella, bool hedged = false, bool importersCut = false,
                                       const ImpactRollupTypeClauses& type = {} )
{
    const bool typed = type.typed;
    std::string out;
    if( importersCut && !umbrella )
    {
        out += "importers_next=: the call listing every importer, beside importers_capped=\"1\" (the <f> rows are a most-imported "
               "prefix of importers=). ";
    }
    if( rollup )
    {
        out += typed ? "FILES (beside a cut symbol window, and on every type impact): " : "FILES (only beside a cut symbol window): ";
        out += "the WHOLE reach set by file. files= in all, shown_files= listed; rf "
               "syms= reached symbols there, d= fewest hops; by d=, syms=, path; files_capped=\"1\" with files_next= (lists all) when cut. ";
    }
    if( rollup && typed )
    {
        out += impactTypeRollupLegend( type );
    }
    if( rollup && hedged )
    {
        out += "rf via=\"name\": of= matched several definitions and every reached symbol there is reached only by name, so the "
               "file may depend on a namesake, not the definition meant; by_name=K: K of its syms= are. ";
    }
    if( umbrella )
    {
        out += "importers_umbrella=\"1\": SYM's file is an umbrella header (imported by at least half the files that import anything, and by more than 40), so "
               "its importers are a COUNT here, not rows (shown_importers= is 0); importers_next= lists them. ";
    }
    return out;
}

inline const char* impactDepthLegend( bool columnar ) noexcept
{
    return columnar ? kImpactDepthColumnarLegend : kImpactDepthLegend;
}
// L7 (CodeRabbit 4303967681): the columnar form of a type impact has no <files> rollup, so its depth-1 rows would read as
// direct callers. The <by_type> column marks the rows reached only through a type mention; said exactly when it rides.
// Emitted INSIDE an XML comment: no double hyphen.
inline constexpr const char* kImpactByTypeColumnarLegend =
    "the by_type column (present when a shown row has it): 1 = that row is reached only through a type mention, so at depth 1 "
    "it NAMES of= in a type position (a declaration, parameter, field, return type, base) and does not call it; deeper, it "
    "calls such a row. 0 = some call chain reaches of=. ";
inline const char* impactByTypeColumnarLegend( bool present ) noexcept
{
    return present ? kImpactByTypeColumnarLegend : "";
}

// ── #220 part 1 — imports_unresolved=, the FILE graph's own gauge (test/depsprecisecheck.sh, the #220 arms) ─────────
// graph_unresolved= above is the CALL graph's resolver gauge; this is the include/import graph's. It counts the TS/JS
// import directives that drew no edge although the project's own config places their specifier in this tree — a
// tsconfig/jsconfig `paths` alias, a `baseUrl` path, a workspace member's package name (resolve.h, namespace
// tsimport, states the three rules). Absent at zero, like graph_unindexed=: a tree with no such import is byte-
// identical. On --deps and --arch graph_partial="1" rides with it: the cause/reading pair of THE TRUNCATION
// VOCABULARY's rule 4 (pageview.h), but the reading is NOT counts_floor. A missing edge only ADDS edges, yet adding one
// can MERGE two reported cycles into one (cycles are SCCs, so the complete count can be LOWER) and moves every ratio
// either way (instab = Ce/(Ca+Ce): a missing INCOMING edge leaves it too high), so "every count here is a floor"
// would be false on both roots. graph_partial="1" says what is true: the values were measured over the resolved edges
// only (the `<scope>_partial="1"` family of tier_partial=). --impact's root keeps counts_floor="1", which is true
// there: importers= only rises as edges are added. Each legend clause below is emitted exactly when its attribute is
// (the caller passes the count, never a re-derivation).
inline std::string importsUnresolvedAttrXml( std::uint64_t importsUnresolved )
{
    return countAttrXmlOrEmpty( "imports_unresolved", std::size_t( importsUnresolved ) );
}
inline std::string importsUnresolvedKeyJson( std::uint64_t importsUnresolved )
{
    return countFieldOrEmpty( "imports_unresolved", std::size_t( importsUnresolved ), /*json=*/true );
}
inline constexpr const char* kGraphPartialAttrXml = " graph_partial=\"1\""; // tsImportRootAttrXml below composes it
// graph_partial='s reading is ONE sentence, spelled identically in both full legends below and in the compact term
// (compactlegend.h); test/depsprecisecheck.sh's #220 (I) arms pin it in all three, so the wordings cannot fork.
inline constexpr const char* kDepsImportsUnresolvedLegend =
    "imports_unresolved=N graph_partial=1 (root, absent at 0): N TS/JS imports name this tree (a tsconfig/jsconfig paths alias, a baseUrl path, a workspace package, a package.json imports entry, an @/ or ~ specifier no registry can publish; asset imports never count), or C/C++ quote includes two include roots both hold, yet drew no edge, so every value here is measured over resolved edges; unresolved imports could add, merge or remove cycles and change ratios (an absent cycles element is no proof of none); afferent=/transitive=/ccd/acd/nccd can only rise. ";
inline constexpr const char* kArchImportsUnresolvedLegend =
    " imports_unresolved=N graph_partial=1 (absent at 0): N TS/JS imports name this tree (a paths alias, a baseUrl path, a workspace package, a package.json imports entry, an @/ or ~ specifier; asset imports never count), or C/C++ quote includes two include roots both hold, yet drew no edge, so an edge through one was never judged: violations= can only rise, and the metrics are measured over resolved edges; unresolved imports could add, merge or remove cycles and change ratios.";
inline constexpr const char* kImpactImportsUnresolvedLegend =
    "imports_unresolved=N (absent at 0): N TS/JS imports name this tree (a tsconfig/jsconfig paths alias, a baseUrl path, a workspace package, a package.json imports entry, an @/ or ~ specifier no registry can publish; asset imports never count), or C/C++ quote includes two include roots both hold, yet drew no edge, so importers= is a floor. ";
// #220 part 2 — the resolver's two further disclosures, beside imports_unresolved= and absent at zero like it:
// imports_dts= counts the edges that land only on a declaration file (types, not source — every count includes them),
// tsconfig_unread= the owning configs whose `extends` base or `references` project is not in the tree and could have
// declared an alias (or, for a reference, owned the importer). An
// alias nobody read is an import that drew no edge, so tsconfig_unread= makes the root partial exactly as
// imports_unresolved= does: graph_partial="1", never counts_floor (the part-1 reasoning above holds unchanged). One
// composer for the --deps and --arch roots, so the attribute order is fixed: a root that carries only
// imports_unresolved= is byte-identical to part 1's. Each legend clause defines graph_partial= itself, so a root with
// tsconfig_unread= and no imports_unresolved= still has its reading defined.
// The three counts one --deps/--arch root discloses (packDeps' parameter; graph.h StructuralIncludeAdj fills them).
struct TsImportRootCounts
{
    std::uint64_t unresolved = 0; // imports_unresolved=
    std::uint64_t dts = 0; // imports_dts=
    std::uint64_t unread = 0; // tsconfig_unread=
};
inline std::string tsImportRootAttrXml( std::uint64_t importsUnresolved, std::uint64_t importsDts, std::uint64_t tsconfigUnread )
{
    std::string s = importsUnresolvedAttrXml( importsUnresolved ) + countAttrXmlOrEmpty( "imports_dts", std::size_t( importsDts ) ) + countAttrXmlOrEmpty( "tsconfig_unread", std::size_t( tsconfigUnread ) );
    return importsUnresolved > 0 || tsconfigUnread > 0 ? s + kGraphPartialAttrXml : s;
}
// Lane arch-honest: the root's disclosure of files in a language with no file edges (lintrules.h noFileEdgeFiles). Absent at zero, and
// graph_partial="1" rides once: alreadyPartial says tsImportRootAttrXml wrote it, and a second copy would be malformed XML.
inline std::string noFileEdgesRootAttrXml( std::string_view langs, std::size_t files, bool alreadyPartial )
{
    if( files == 0 )
    {
        return {};
    }
    std::string s = " no_file_edges=\"" + std::string( langs ) + "\"" + countAttrXmlOrEmpty( "unmeasured_files", files );
    return alreadyPartial ? s : s + kGraphPartialAttrXml;
}
inline constexpr const char* kDepsNoFileEdgesLegend =
    "no_file_edges=LANGS unmeasured_files=N graph_partial=1 (root, absent when none): N files are in languages whose imports this build almost never resolves to a file (Go only across a go.mod replace), so the index holds few or no edges for them and a zero would come from the missing data, not the design. A <f> row with no_file_edges= and no edge observed has no afferent=/instab=/transitive=: unknown, not zero. <health> has no ccd=/acd=/nccd=/shape= when no edge is left among the measured files (see masked_files=). godfiles, stabledeps and cycles cover the resolved edges only. ";
inline constexpr const char* kArchNoFileEdgesLegend =
    " no_file_edges=LANGS unmeasured_files=N graph_partial=1 (absent when none): N files are in languages whose imports this build almost never resolves to a file (Go only across a go.mod replace), so an edge through one was mostly never judged and violations= is a floor. <m zone=unknown no_file_edges=LANGS> holds such a file: with no edge observed its ca/ce/I/D/reachable are absent, unknown rather than zero; with one observed, ca/ce are floors over the resolved edges and I/D/leaf/isolated/reachable are absent, as no verdict is drawn from them. propagation_cost is absent when no edge is left among the measured files.";
inline constexpr const char* kDepsMaskedFilesLegend =
    "masked_files=N (<health>, absent at 0): N no_file_edges= files are left out of dep_files= and of ccd/acd/nccd/shape, an edgeless one would sit there as a cone of one and pull the verdict toward horizontal and one with an edge has a cone that is only a floor; the numbers cover the other dep_files= files. ";
inline constexpr const char* kArchMaskedFilesLegend =
    " masked_files=N (<metrics>, absent at 0): N no_file_edges= files are left out of the propagation_cost denominator, an edgeless one would add a cone of one and one with an edge has a cone that is only a floor; the number covers the other dependency-capable files.";
// --arch's <metrics> definitions. They rode every answer as a note= ATTRIBUTE on <metrics> until 2026-11-17 (574 B of prose
// as data, 764 B with the zone_unknown clause); a definition belongs in the legend, so the same words read here in the full
// dialect and as rows in compactlegend.h. The zone_unknown clause and its term in the partition sum ride exactly when
// zone_unknown= does (verbs_report.h emitArchMetrics), as they did in the attribute.
inline std::string archMetricsLegend( bool zoneUnknown )
{
    std::string s = " <metrics>: Martin Ca/Ce/I/A/D + zone (main-sequence heuristic, no independent outcome-based validation — folklore, not proof)"
                    " + reachability — directory-level estimate from name-based deps; zone_na = types=0 modules excluded from zone_pain/zone_useless"
                    " (no meaningful abstractness score); zone_ok = typed modules in neither corner (the main-sequence middle); zone_pain+zone_useless+zone_ok+zone_na";
    s += zoneUnknown ? "+zone_unknown" : "";
    s += " = modules, the full partition; propagation_cost = density of the file-dep transitive closure (MacCormack, validated coupling form)"
         " — fraction of files reachable from an average file";
    s += zoneUnknown ? "; zone_unknown = modules holding a file in a language this build draws no file edges for (no_file_edges=): zone and coupling unknown,"
                       " not zero, and part of the partition."
                     : ".";
    return s;
}
inline const char* depsNoFileEdgesLegend( bool on ) noexcept { return on ? kDepsNoFileEdgesLegend : ""; }
inline const char* archNoFileEdgesLegend( bool on ) noexcept { return on ? kArchNoFileEdgesLegend : ""; }
inline const char* depsMaskedFilesLegend( bool on ) noexcept { return on ? kDepsMaskedFilesLegend : ""; }
inline const char* archMaskedFilesLegend( bool on ) noexcept { return on ? kArchMaskedFilesLegend : ""; }
// --impact (CLI and the MCP twin): the root's no_file_edges= (graph.h ImportTier::noFileEdgeLangs), exactly when it rides.
inline constexpr const char* kImpactNoFileEdgesLegend =
    "no_file_edges=LANGS (absent when none): a definition's file is in a language whose imports this build almost never resolves to a file (Go only across a go.mod replace), so importers= is a floor: 0 means none resolved, not none exist. ";
inline const char* impactNoFileEdgesLegend( bool on ) noexcept { return on ? kImpactNoFileEdgesLegend : ""; }
// --cochange / --pr-context (gitmine.h coPairAttr): a pair with a side in such a language, and no observed edge between the files. Its own
// comment (the kind the history verbs append after their legend), present-only, opening like the verb's legend so the compact layer reads it as prose.
inline constexpr const char* kCochangeNoFileEdgesLegend =
    "<!-- ripwire cochange: no_file_edges=LANGS replaces surprising= on a pair with a side in a language whose imports this build almost never resolves to a file (Go only across a go.mod replace): no edge between the two files was observed, and that proves nothing there, so the hidden-coupling question is unknown, not answered. -->";
inline const char* cochangeNoFileEdgesLegend( bool on ) noexcept { return on ? kCochangeNoFileEdgesLegend : ""; }
// --cochange-groups: the same fourth state on the group form's root (verbs_report.h emitCochangeGroups). Groups are built from the surprising=1 pairs
// only, so pairs with a side in such a language and no observed edge left them silently and groups=0 read as "no modularity violation".
inline constexpr const char* kCochangeGroupsNoFileEdgesLegend =
    "<!-- ripwire cochange groups: no_file_edges=LANGS unknown_pairs=N (root, absent when none): N pairs with a side in a language whose imports this build almost never resolves to a file (Go only across a go.mod replace) and no observed edge between the two files are in no group and not counted in groups= or pairs_covered=. Whether each is hidden coupling is unknown, so a low or zero groups= here is not a finding of no violation; drop the cochange-groups flag to list those pairs. -->";
inline const char* cochangeGroupsNoFileEdgesLegend( bool on ) noexcept { return on ? kCochangeGroupsNoFileEdgesLegend : ""; }
inline constexpr const char* kDepsImportsDtsLegend =
    "imports_dts=N (root, absent at 0): N TS/JS imports resolved through a paths alias, a baseUrl path or a workspace package only to a .d.ts declaration, not to source; their edges are in every count. ";
inline constexpr const char* kDepsTsconfigUnreadLegend =
    "tsconfig_unread=N graph_partial=1 (root, absent at 0): N config files that could declare an alias or a workspace package were not read (an extends base or referenced project not in the tree, one that does not parse, or a tsconfig/jsconfig/workspace root above the crawl root, looked for up to the git top-level), so every value here is measured over resolved edges; unresolved imports could add, merge or remove cycles and change ratios. ";
inline constexpr const char* kArchImportsDtsLegend = " imports_dts=N (absent at 0): N TS/JS imports resolved only to a .d.ts declaration.";
inline constexpr const char* kArchTsconfigUnreadLegend =
    " tsconfig_unread=N graph_partial=1 (absent at 0): N config files that could declare an alias or a workspace package were not read (an extends base or referenced project not in the tree, one that does not parse, or a tsconfig/jsconfig/workspace root above the crawl root, looked for up to the git top-level), so an edge through one was never judged: violations= can only rise, and the metrics are measured over resolved edges; unresolved imports could add, merge or remove cycles and change ratios.";
// #478 gap 3: <pruned_packages> in --deps and --arch (serialize.h buildPrunedPackagesBlock), exactly when the block is printed.
inline constexpr const char* kPrunedPackagesLegend =
    "<pruned_packages count=N shown=M next= note=> (present only when the crawl denylist removed a real package, one that holds its own __init__.py, by a build-output name such as build, dist, out or target): p path= names one of the first M; the skipped verb (next=) rows them as why=pruned-package, at most 500 rows (rows_capped=1 there says N is more than it lists; N stays exact). They are not indexed, so edges to and from them are missing from every number here.";
// --deps' legend clauses end in a space (the last one is followed by the cap sentence), --arch's start with one.
inline std::string prunedPackagesLegend( bool on, bool leadingSpace )
{
    return !on ? std::string() : leadingSpace ? std::string( " " ) + kPrunedPackagesLegend
                                              : std::string( kPrunedPackagesLegend ) + " ";
}
// Two legend clauses, each exactly when its count is non-zero (the #220 composers below all have this shape).
inline std::string clausesForCounts( std::uint64_t countA, const char* clauseA, std::uint64_t countB, const char* clauseB )
{
    return std::string( countA > 0 ? clauseA : "" ) + ( countB > 0 ? clauseB : "" );
}
// TIER-FOLLOWUP: the callers/callees test-tier clause and its row reading (constants above), both exactly when
// hop_tests= rides: the row's test="1" in XML, the test column in the columnar form only when a shown row carries it.
inline std::string hopTestTierLegend( std::size_t hopTests, bool columnar, bool testColumn )
{
    return clausesForCounts( hopTests, kHopTestTierLegend, hopTests, columnar ? testColumnLegend( testColumn ) : kTestRowLegend );
}
// IMPACT-TEST-TIER: --safe-delete's test-tier clauses. It lists callers, not the reach, so no row label; the same two
// clauses as --impact (kRadiusTestTierLegend, kTestsIgnoredLegend above), each exactly when its attribute rides the root.
inline std::string safeDeleteTestTierLegend( std::size_t radiusTests, bool testsIgnored )
{
    return clausesForCounts( radiusTests, kRadiusTestTierLegend, testsIgnored ? 1u : 0u, kTestsIgnoredLegend );
}
inline std::string depsTsImportExtrasLegend( std::uint64_t importsDts, std::uint64_t tsconfigUnread )
{
    return clausesForCounts( importsDts, kDepsImportsDtsLegend, tsconfigUnread, kDepsTsconfigUnreadLegend );
}
inline std::string archTsImportExtrasLegend( std::uint64_t importsDts, std::uint64_t tsconfigUnread )
{
    return clausesForCounts( importsDts, kArchImportsDtsLegend, tsconfigUnread, kArchTsconfigUnreadLegend );
}
inline const char* depsImportsUnresolvedLegend( bool on ) noexcept { return on ? kDepsImportsUnresolvedLegend : ""; }
inline const char* archImportsUnresolvedLegend( bool on ) noexcept { return on ? kArchImportsUnresolvedLegend : ""; }
// --impact's import tier (CLI and MCP twin): imports_unresolved='s clause, then tsconfig_unread='s, each exactly when
// the root carries its attribute. An unread config makes importers= a floor for the same reason (an alias nobody read
// drew no edge; importers= only rises as edges are added).
inline constexpr const char* kImpactTsconfigUnreadLegend =
    "tsconfig_unread=N (absent at 0): N config files that could declare an alias or a workspace package were not read (an extends base or referenced project not in the tree, one that does not parse, or a tsconfig/jsconfig/workspace root above the crawl root, looked for up to the git top-level), so importers= is a floor. ";
inline std::string impactTsImportLegend( std::uint64_t importsUnresolved, std::uint64_t tsconfigUnread )
{
    return clausesForCounts( importsUnresolved, kImpactImportsUnresolvedLegend, tsconfigUnread, kImpactTsconfigUnreadLegend );
}

// ── THE DECL→DEF RESIDUE — unproven_defs= on the callers/callees answers (test/decltodefcheck.sh arm E2) ──
// H1's fix (graph.h::declToDefFollowThrough) stopped a `file:name` selector from answering with same-named
// definitions it could not tie to the file it named. What it DROPS has to be said: without this clause and
// its attribute a dropped candidate reaches the reader as `count="0"`, which is the silent zero #63 exists to
// kill — the fix would have traded one honesty defect for another. BOTH directions carry it, unlike
// bodyless_defs= above: that one is callees-only because a declaration has no callees to read, and the
// residue has no such asymmetry — a selector whose definitions could not be tied to its file is equally
// unanswered whichever edge direction was asked.
//
// EMITTED EXACTLY WHEN THE ATTRIBUTE IS (unprovenDefsLegend takes the emitter's own condition, never a
// re-derivation) — this header's own rootRelPathsLegend rule: a legend that defines an attribute the
// document did not emit is the mirror-image false claim. That is also why graphlegendbudgetcheck's pins did
// not move: it measures a BARE-NAME selector, which never reaches the widening, so the shared essay is
// byte-identical there. Same shape graphUnindexedLegend( bool ) already uses, and for the same two reasons.
//
// G4: inside an XML comment, so no double hyphen — `file:name` is written without dashes for that reason.
inline constexpr const char* kUnprovenDefsLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: they are NOT in defs= and no row or count here includes them. A declaration widens to the definitions it stands for only where the definition is IN the named file, or its own file includes the named file, resolved path-precisely; a same-named body anywhere else is not evidence and is never served. Widen the selector to the bare NAME, or to Scope::name, to see them. ";
inline const char* unprovenDefsLegend( bool on ) noexcept { return on ? kUnprovenDefsLegend : ""; }

// ── cross_kind= on the callers/callees answers (comparison table hono-07; test/callerscheck.sh arm X) ──
// The definitions a selector resolved to are of 2+ KINDS (a free function and unrelated methods sharing a name), so the
// union the defs= clause describes mixes neighbours of things that are not the same API. Emitted exactly when the
// attribute is, the unprovenDefsLegend( bool ) rule. G4: inside an XML comment, so no double hyphen.
inline constexpr const char* kCrossKindLegend =
    "cross_kind=kind:N,... (absent when every definition shares one kind) says the defs= definitions are of DIFFERENT kinds, N of each: the rows union the neighbours of all of them, so a row may reach a definition other than the one you mean. Narrow with a file:name selector. ";
inline const char* crossKindLegend( bool on ) noexcept { return on ? kCrossKindLegend : ""; }
inline std::string crossKindAttrXml( const std::string& value )
{
    return value.empty() ? std::string() : " cross_kind=\"" + value + "\"";
}
inline std::string crossKindKeyJson( const std::string& value )
{
    return value.empty() ? std::string() : ",\"cross_kind\":\"" + value + "\"";
}

// ── attrib-multidef (src/defattrib.h): the definition table, a row's of_def=, the split-arm prov=, an unbound --path endpoint ──
// Each clause rides exactly when its attribute is in the answer (present-only), on the callers/callees/safe-delete/impact and
// path legends, CLI and MCP alike. No double hyphen anywhere: every one lands inside an XML comment (checklist 25).
inline constexpr const char* kDefTableLegend =
    "<def ix= t= sc= p= bodyless=1> rows: the GROUPS the defs= definitions form, a definition with the declarations tied to it "
    "(C family: the edit-check identity rule; TypeScript: its overload signatures), each tied declaration a row of its own after its "
    "definition (same ix, bodyless=1); bodyless=1 on a group's only row: a declaration tied to none of them (another function, or "
    "the tie is unproven). of_def=K... on a row: the groups it belongs to, by ix. K = a resolved edge (the "
    "resolver's binding, not a type check); K~s = its edge carries prov=split (a call along it was one arm of a call the resolver split "
    "between same-named definitions); K~n = every call along it bound by name alone; K~t = a resolved edge into a primary template "
    "while a specialisation of it is another group (which one the call reaches is unproven). On impact the tie is a chain of calls (a "
    "by-name hop makes it ~n, else a split hop ~s) and an rf row unions its file's symbols. ~n/~s/~t do NOT mean the edge is false. ";
inline constexpr const char* kDefsListedLegend =
    "defs_listed=N: above 16 groups the table lists only the N that this page's rows name, and a row enumerates no by-name tie: "
    "it prints its K, K~s and K~t tokens and one bare ~n when it also has ties by name alone; a row tied by name alone prints no "
    "of_def (its via=name is the hedge). ";
// IMPACT-SOLE-DEF: the one-group row's own clause. The multi-group clause above reads of_def tokens no row of a one-group
// answer carries, so it is not reused.
// VERB-DEF-ROWS (lane v1-verbdef): the same clause on --callers and --uses, and the tied declarations' own rows.
// DEF-READING-TRIM (lane s1-small, test/verbdefrowscheck.sh (11)): this clause and kUsesDefTableLegend were shortened with no
// reading dropped (222 -> 169 B, 193 -> 153 B); the arm pins a byte ceiling AND the terms each must still carry.
inline constexpr const char* kSoleDefLegend =
    "<def ix=1 t= sc= p=> alone: the ONE defs= group: the definition measured, at file:line, then its tied declarations "
    "(same ix); bodyless=1 no body; no row carries of_def. ";
// VERB-DEF-ROWS: --uses with several groups. Its rows are use-sites, which name no group, so the multi-group clause's of_def reading
// does not apply; above 16 groups it lists none.
inline constexpr const char* kUsesDefTableLegend =
    "<def ix= t= sc= p= bodyless=1> rows: the defs= GROUPS, a definition then tied declarations (same ix; bodyless=1 no body); "
    "a use-site row names no group. ";
inline constexpr const char* kUsesDefsListedLegend = "defs_listed=0: above 16 groups no group is listed (a use-site row names none). ";
enum class DefLegendFor : std::uint8_t
{
    Rows, // a verb whose rows carry of_def (callers, callees, safe-delete, impact)
    UseSites // --uses: rows that name no group
};
// One struct rather than four positional parameters (the QualityDeltaLegendParts shape): every field is a property OF THE
// ANSWER whose <def> rows are being introduced, three of the four are booleans, and a caller that has to remember which
// bool comes second is the seam where a legend starts describing a table it is not attached to. Defaults make the
// two-field call sites — `{ .table = true, .cut = listing.cut }` — read as they did.
struct DefTableLegendParts
{
    bool table = false; // several groups: the table is printed, and its rows carry of_def
    bool cut = false; // above 16 groups: only the groups this page's rows name are listed
    bool sole = false; // IMPACT-SOLE-DEF: exactly one group, so the one-group clause reads
    DefLegendFor rows = DefLegendFor::Rows; // whose rows they are — of_def-carrying rows, or --uses' use-sites
};
inline std::string defTableLegend( const DefTableLegendParts& p )
{
    std::string clause;
    if( p.rows == DefLegendFor::UseSites && ( p.table || p.cut ) )
    {
        clause = p.cut ? kUsesDefsListedLegend : kUsesDefTableLegend;
    }
    else if( p.table )
    {
        clause = kDefTableLegend;
        clause += p.cut ? kDefsListedLegend : "";
    }
    else if( p.sole )
    {
        clause = kSoleDefLegend;
    }
    return clause;
}
// BX1 FIX 7 (defattrib.h DefGroups::unattributed, test/verbfixcheck.sh F7): exactly when a one-group table lists a declaration the
// identity rule left untied, which used to be dropped while defs= still counted it.
inline constexpr const char* kUntiedDeclRowLegend =
    "<def ix=K bodyless=1> after the group's rows, K past them: a same-named declaration tied to none of the definitions (another "
    "function, or the tie is unproven); no row is attributed to it, and the rows listed equal defs=. ";
inline const char* untiedDeclLegend( bool on ) noexcept { return on ? kUntiedDeclRowLegend : ""; }
inline constexpr const char* kSplitArmRowLegend =
    "prov=\"split\" on a row: its edge to of= (on a path, the hop into it) carries the resolver's split label, a call along it was one "
    "arm of a call split between same-named definitions, so the row may be another arm's; NOT a claim the edge is false. ";
inline const char* splitArmLegend( bool on ) noexcept { return on ? kSplitArmRowLegend : ""; }
inline constexpr const char* kPathUnboundLegend =
    "An endpoint with several definitions that nothing bound prints no from_p or to_p: unreached, or (to) reached only through a "
    "split or by-name hop. ";
inline const char* pathUnboundLegend( bool on ) noexcept { return on ? kPathUnboundLegend : ""; }
// QUALNAME-1 (memberowner.h MemberOwners; train 30's PATH-OWNERS widened): rides only when a row carries an owner, so an owner-free
// answer is unchanged. One clause for every row kind that prints one (--path hops, --callers/--callees/--impact rows).
inline constexpr const char* kMemberOwnerLegend =
    "n=Owner.name on a row: Owner is its stored scope, shown when the index defines that name as a type or module in that language "
    "(Owner::name C/C++/Rust, Owner#name Ruby, a singleton too; a C++ namespace sharing a name with a class prints alike); "
    "bare: a free function, a type, a closure, or no such owner. ";
inline const char* memberOwnerLegend( bool on ) noexcept { return on ? kMemberOwnerLegend : ""; }
// lane js-def-naming: TS/JS store no scope, so a member row's owner there is read by containment (memberowner.h). Present-only: rides
// beside the clause above exactly when a shown row's owner came that way, so every other answer is unchanged. No double hyphen.
inline constexpr const char* kMemberOwnerContainedLegend =
    "On a TS/JS row Owner is the class whose body holds it (no stored scope); an object-literal or nested member stays bare. ";
inline const char* memberOwnerContainedLegend( bool on ) noexcept { return on ? kMemberOwnerContainedLegend : ""; }

// ── issue #60: the module-scope owner's clause, emitted exactly when a t="modscope" ROW is in the answer ──
// A file-scope call (a top-level statement, or a call inside an anonymous callback body) used to have no
// caller node, so --callers/--impact answered with a row short. It now has one, and the row's t= is a kind
// no reader has met before — so the kind needs its reading where the reader meets it, and NOWHERE else:
// `on` is the emitter's own "this page holds such a row" condition, never a re-derivation, so a corpus
// with no module-scope call pays 0 bytes and test/graphlegendbudgetcheck.sh's pins (measured on selectors
// that reach no such row) did not move. Same shape, and the same two reasons, as unprovenDefsLegend above.
// G4: no double hyphen — this lands inside an XML comment.
inline constexpr const char* kModScopeLegend =
    "t=\"modscope\" is a row for a file's MODULE SCOPE, named <file-scope>: the statements outside every named definition, which is where a top-level call and an anonymous callback body's calls live. It is a CALLER, not a function — nothing in the source can name it, so it never appears as a callee, and it has no body, so expanding it returns none. A file that has no such call has no such row. ";
inline const char* modScopeLegend( bool on ) noexcept { return on ? kModScopeLegend : ""; }

// CALLSITE-AT (2026-10-09): the reading of a caller row's sites_at= — the callers verb's s rows, safe-delete's c rows, and MCP's
// calledBy[].sites_at — ONE wording for all three. Present-only: `on` is the emitter's own "a row on this page carries sites_at="
// condition and `cut` its "a row carries sites_total=" condition, so an answer without them pays 0 bytes. `cap` is
// pageview.h kCallSitesPerRowCap, passed in (this header sits below pageview.h). No double hyphen: inside an XML comment.
inline constexpr const char* kCallSitesAtLegend =
    "sites_at= on a caller row: its calls of the called LEAF name, bar ones proven elsewhere, as [file:]line "
    "(space-separated, ascending; two calls on a line are one site; no file: p='s); p= stays where the caller is DEFINED. Matched by name like "
    "the uses verb's call rows, so not proof each binds here; absent when no call there is spelled like it (an aliased import). ";
inline std::string callSitesAtLegend( bool on, bool cut, std::size_t cap )
{
    std::string clause = on ? std::string( kCallSitesAtLegend ) : std::string();
    clause += on && cut ? "sites_total=N (absent when sites_at= is whole): this row has N sites and sites_at= lists the first " + std::to_string( cap ) + "; the uses verb on the same selector lists every one. "
                        : std::string();
    return clause;
}

// FE-B (test/receiverevidencecheck.sh): the reading of via="name" — ONE wording for every surface that marks a row with it
// (--callees/--callers, --impact, --path, --connect's <e>, the <calls> rows of --expand and --for, and MCP's "via":"name").
// Gated like modScopeLegend: an answer carrying no such row pays 0 bytes. What it does NOT mean is said in the sentence,
// because the attribute reads as a verdict and is not one.
inline constexpr const char* kViaNameLegend =
    "via=\"name\" on a row: the target was matched by name alone, because nothing (self/this, a construction, a type annotation, "
    "an import, the class's bases) proves the receiver is that class; every by-name candidate in reach is listed (same file and "
    "directory, else a lone definition), and any one of them, or none (a builtin or an outside object), may be the real target. "
    "It does NOT mean the edge is false, and a row without it is evidence-bound, not type-checked. ";
// G4: no double hyphen — viaNameLegend( …, impact = true ) lands inside the --impact legend's XML comment on the CLI and MCP
// (CodeRabbit 5468003465: "An --impact row" made a --legend=full answer with a via="name" row invalid XML; test/xmlwellformed.sh).
inline constexpr const char* kViaNameImpactClause =
    "An impact row reached only through such an edge carries it too; one that some all-proven path reaches stays plain. ";
inline constexpr const char* kViaNameColumnarClause = "format=columnar carries it as the <via> column (1 = via=\"name\"). ";
inline constexpr const char* kViaLinkLegend =
    "via=\"link\" on a row: the edge is a markdown link, not a call. ";
inline constexpr const char* kViaLinkColumnarClause = "format=columnar carries it as the <via> column (2 = via=\"link\"). ";
inline constexpr const char* kAnchorMissLegend =
    "anchor=\"missing\" on a row: the markdown link named a heading this file does not have, so the edge is the file. ";
inline std::string viaLinkLegend( bool present )
{
    std::string sentence;
    if( present )
    {
        sentence.assign( kViaLinkLegend );
    }
    return sentence;
}
inline std::string anchorMissLegend( bool present )
{
    std::string sentence( kAnchorMissLegend );
    if( !present )
    {
        sentence.clear();
    }
    return sentence;
}
inline std::string viaNameLegend( bool present, bool impact = false, bool columnar = false )
{
    if( !present )
    {
        return {};
    }
    std::string out = kViaNameLegend;
    if( impact )
    {
        out += kViaNameImpactClause;
    }
    if( columnar )
    {
        out += kViaNameColumnarClause;
    }
    return out;
}
// …and as --for's two header strips spell a present-only clause (see kForCompactModScopeClause below): the verb's FIRST-SCREEN
// legend must define every attribute its payload can carry, so --for (and --exemplar) define it there, on an over-approximated
// bit (serialize.h namesOnlyOutAny), and tell the section not to repeat it.
inline constexpr std::string_view kForCompactViaNameClause =
    "; c via=name: that callee matched by name alone, receiver unproven (NOT a claim the edge is false)";
// The full dialect's spelling: the same three facts as kViaNameLegend (the mechanism, the listing, the NOT sentence) in the
// fewest bytes, because every byte of --for's header is un-charged by its token ladder and its tight rungs carry ~0
// headroom (see kForRootRelPathsLegendShort's measurement in verbs_for.h). ~190 B against kViaNameLegend's ~430 B.
inline constexpr std::string_view kForViaNameClause =
    " via=\"name\" on a <c> row: that callee matched by name alone (nothing proves the receiver's class); every by-name "
    "candidate in reach is listed. It does NOT mean the edge is false.";
inline std::string forViaNameClause()
{
    return std::string( kForViaNameClause );
}
// attrib-multidef Q1: a <calls><c> row whose edge is one arm of a resolver split carries prov="split" — the same per-edge label
// the map prints — on --for's bodies and hops. Defined in --for's FIRST-SCREEN legend on an over-approximated bit (serialize.h
// splitArmsOutAny), as via="name" is, and as a comment beside the rows on a bundle whose head did not define it.
inline constexpr std::string_view kForCompactSplitClause =
    "; c prov=split: a resolver split arm; may be another arm's (NOT a claim the edge is false)";
inline constexpr std::string_view kForSplitClause =
    " prov=\"split\" on a <c> row: that callee's edge carries the resolver's split label (a call along it was one arm of a call split "
    "between same-named definitions), so it may be another arm's. It does NOT mean the edge is false.";
inline std::string splitArmCallsLegendComment()
{
    return "<!--" + std::string( kForSplitClause ) + " -->";
}
// A --for hop row's value use (serialize.h HopValueRefs): the two attributes' readings, each its own comment beside the section
// that carries it. No `--` inside an XML comment: the flag is named callers.
inline constexpr std::string_view kForHopValueRefsClause =
    " h value_refs=N: the function is used as a VALUE N times (stored or passed, matched by name), so a call through that slot is not an edge "
    "and callers does not list it; no value_refs= means none found, never none exists.";
inline constexpr std::string_view kForHopValueRefsUnreadClause =
    " hops value_refs_unread_for_lang=L: a printed h row is in a language whose value uses this build does not read at all, so its missing "
    "value_refs= is unknown, not zero.";
inline std::string hopValueRefsLegendComment()
{
    return "<!--" + std::string( kForHopValueRefsClause ) + " -->";
}
inline std::string hopValueRefsUnreadLegendComment()
{
    return "<!--" + std::string( kForHopValueRefsUnreadClause ) + " -->";
}
// …as its own comment node, for the surfaces whose legend is written beside the rows (a <bodies>/<hops> block's <calls>)
inline std::string viaNameLegendComment()
{
    return std::string( "<!-- " ) + kViaNameLegend + "-->";
}
inline std::string viaLinkLegendComment()
{
    return std::string( "<!-- " ) + kViaLinkLegend + "-->";
}
// …and the MAP's spelling, as its own comment: the same three facts as kViaNameLegend in the fewest bytes (a map prints the
// most hedged rows of any answer, and its --max-tokens fit pays for every legend byte in rows), plus x=, the count a merged
// row carries (serialize.h writeMapCalleeRows), and where each merged candidate is listed. No `--` inside an XML comment:
// the flag is named callees=.
inline constexpr std::string_view kMapViaNameLegend =
    "<!-- via=\"name\": by name alone; all in reach shown, x=N merged (callees=FILE:SYM lists all); does NOT mean it is false -->";
inline constexpr std::string_view kMapViaLinkLegend =
    "<!-- via=\"link\": a markdown link, not a call -->";
inline constexpr std::string_view kMapAnchorMissLegend =
    "<!-- anchor=\"missing\": the markdown link named a heading this file does not have, so the edge is the file -->";
inline std::string anchorMissLegendComment()
{
    return std::string( "<!-- " ) + kAnchorMissLegend + "-->";
}
// …and MCP's spelling: the same sentence as the `via_note` key of an answer one of whose entries carries "via":"name".
inline std::string viaFactNoteJson( std::string text, std::string_view from, std::string_view jsonSpelling, std::string_view key )
{
    for( std::size_t at = text.find( from ); at != std::string::npos; at = text.find( from, at ) )
    {
        text.replace( at, from.size(), jsonSpelling );
        at += jsonSpelling.size();
    }
    if( const std::size_t at = text.find( "on a row" ); at != std::string::npos )
    {
        text.replace( at, 8, "on an entry" );
    }
    if( !text.empty() && text.back() == ' ' )
    {
        text.pop_back();
    }
    return ",\"" + std::string( key ) + "\":\"" + text + "\"";
}
inline std::string viaNameNoteJson()
{
    return viaFactNoteJson( kViaNameLegend, "via=\"name\"", "\\\"via\\\":\\\"name\\\"", "via_note" );
}
inline std::string viaLinkNoteJson()
{
    return viaFactNoteJson( kViaLinkLegend, "via=\"link\"", "\\\"via\\\":\\\"link\\\"", "via_link_note" );
}
inline std::string anchorMissNoteJson()
{
    return viaFactNoteJson( kAnchorMissLegend, "anchor=\"missing\"", "\\\"anchor\\\":\\\"missing\\\"", "anchor_missing_note" );
}

// The same fact in --for's two dialects, which are prose strips joined by ';' and ':' rather than XML comment
// clauses — one constant each so the wording cannot drift from kModScopeLegend above. Present-only, on that
// verb's own `modScopePresent` bit (verbs_for.h), like every other clause in those two strips.
inline constexpr std::string_view kForCompactModScopeClause =
    "; t=modscope n=<file-scope>: a file's MODULE SCOPE (top-level statements + anonymous callback bodies) — a caller, never a callee, with no body to expand";
inline constexpr std::string_view kForModScopeClause =
    " A row or hop named <file-scope> (t=\"modscope\") is a file's MODULE SCOPE — the statements outside every named definition, where a top-level call and an anonymous callback body's calls live. It is a CALLER, never a callee, and has no body to expand.";

// The attribute and the key, one spelling each, absent at zero — through the shared countAttrXmlOrEmpty
// above, so this cannot become a second spelling of bodyless_defs='s hand-rolled idiom.
inline std::string unprovenDefsAttrXml( std::size_t unprovenDefs )
{
    return countAttrXmlOrEmpty( "unproven_defs", unprovenDefs );
}
inline std::string unprovenDefsKeyJson( std::size_t unprovenDefs )
{
    return unprovenDefs > 0 ? ",\"unproven_defs\":" + std::to_string( unprovenDefs ) : std::string();
}

// ── THE SAME RESIDUE ON THE VERBS THAT READ THE SAME RESOLVER — safe-delete, impact, path (decltodefcheck arm E2e) ──
// resolveAllByNameQualified serves --safe-delete, --impact (and the MCP impact twin) and --path (and path_between)
// exactly as it serves --callers, so a `file:name` selector whose definitions were dropped reached THOSE readers as
// callers="0" risk="none-found", reaches="0" and reachable="0": the silent zero E2 closed on the callers form, on the
// verb whose answer a reader acts on as "safe to delete". The attribute is the one the callers form carries —
// unprovenDefsAttrXml / unprovenDefsKeyJson above, and compactlegend.h's existing unproven_defs row reads it off any
// root — so the vocabulary does not grow. What differs per verb is what the dropped definitions are MISSING FROM, and
// that is the clause: the callers sentence names defs= and rows, while --path has from_defs=/to_defs= and a yes/no,
// and --safe-delete has a risk= value computed from counts that never walked them.
//
// One clause per verb, one shared proof-and-widen tail, emitted exactly when the attribute is (the caller passes its
// own attribute-present condition, the unprovenDefsLegend( bool ) rule above). kUnprovenDefsLegend states the same
// proof rule inline and is left byte-for-byte as it is: the callers/callees emitter that selects it is not this
// change's, and its bytes are pinned there.
//
// G4: inside an XML comment, so no double hyphen anywhere. Each clause OPENS with `unproven_defs=` — the house form,
// and the attribute test/compactlegendcheck.sh (S) reduces a conditionally-selected clause to.
inline constexpr const char* kUnprovenDefsImpactLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: they are NOT in defs=, the walk never started from them, and so none of their callers or importers is in reaches=, importers=, the radius partition or any row. ";
inline constexpr const char* kUnprovenDefsPathLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS a file:name endpoint found and could not tie to the file it named, summed over from= and to= (a bare NAME endpoint never adds to it): they are NOT in from_defs= or to_defs=, the search neither started nor ended at them, and so reachable= and hops= say nothing about a path through them. ";
inline constexpr const char* kUnprovenDefsSafeDeleteLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: they are NOT in defs=, and callers=, impact_reaches=, uses=, the tested partition and dead_code_candidate= were all read without them. So risk= describes defs= alone, and risk=none-found beside unproven_defs= is an INCOMPLETE read, never a sign that the name can go. ";
// AND ON uses, mentions, verify AND affected (decltodefcheck arms E2i..E2m). The same resolver serves four more readers,
// and on the same repro each met the drop as a zero with nothing beside it: uses count="0" (a call site is kept only where
// it resolves to a def in defs=), mentions docs="0" (graph.h stores a doc edge on a body, never on a declaration, so the
// declaration that stays carries none), verify count="0" or verdict="not-established" with limit= naming the model's
// floor instead, and affected tests="0" reached="0". Same attribute, same tail, one clause each for what is missing.
// verify's legend is a closed literal (verify.h kVerifyLegend), so runVerify wraps its clause as its own comment.
inline constexpr const char* kUnprovenDefsUsesLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: they are NOT in defs=, so a role=\"call\" site whose call resolves to one of them is in neither count= nor the rows (call_sites_of_name= still counts it). ";
inline constexpr const char* kUnprovenDefsMentionsLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: they are NOT in defs=, and a doc edge is stored on a definition's body, never on a declaration, so a doc whose edge lands only on them is in neither docs=, sections= nor the rows. ";
inline constexpr const char* kUnprovenDefsVerifyLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS a file:name symbol argument found and could not tie to the file it named, summed over both symbols of calls(): they are NOT in defs=, from_defs=, to_defs= or target_defs=, so no call path, witness or role=\"call\" site that reaches only them was read. verdict=confirmed or refuted still stands on the evidence it prints; verdict=not-established beside unproven_defs= is an INCOMPLETE read that limit= does not name, never a sign the claim is false. ";
inline constexpr const char* kUnprovenDefsAffectedLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS a file:name item found and could not tie to the file it named, summed item by item (a path item adds 0): they are NOT in seeds=, the caller walk never started from them, and so a test that reaches only them is in neither tests=, reached= nor the rows. A bare NAME item that also matches an indexed path is read as that path. ";
// AND ON edit-check, lego, connect, around AND slice (decltodefcheck arms E2n..E2t). --lego, --connect and --around resolve
// through resolveFocus, the tower-front projection of the same resolver, so a drop left the DECLARATION as their focus;
// --edit-check and --slice read the whole match set, and a set holding that one declaration is answered about it. On the
// same repro each read a zero with nothing beside it: edit-check callers="0" incompatible="0" — a false "no broken caller"
// when the dropped definition is the one whose caller stopped binding — lego implementors="0", connect edges="0" groups="0",
// around the declaration's own row as the whole neighbourhood, and slice uses="0". Same attribute, same tail, one clause
// each for what is missing; the edit-check clause addresses incompatible= by name, as the safe-delete clause does risk=.
inline constexpr const char* kUnprovenDefsEditCheckLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: the contract compared is the declaration p= names, and callers=, incompatible= and the c rows were read from that declaration alone, so a caller of only those definitions is in neither count nor any row. incompatible=\"0\" beside unproven_defs= is an INCOMPLETE read, never a sign that the edit breaks no caller. ";
inline constexpr const char* kUnprovenDefsLegoLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: the iface row is the declaration the selector named, and implementors= and the impl and m rows were read from it alone, so a type that extends or implements only those definitions is in neither implementors= nor any row. ";
inline constexpr const char* kUnprovenDefsConnectLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS a file:name terminal found and could not tie to the file it named, summed over the terminals (a bare NAME terminal never adds to it): that terminal's row is the declaration it named, the search never started from those definitions, and so nodes=, edges=, groups= and every unconnected row say nothing about a join through them. ";
inline constexpr const char* kUnprovenDefsAroundLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: the neighbourhood is centred on the declaration the selector named, the walk never started from those definitions, and so none of their callers or callees is a row here. ";
inline constexpr const char* kUnprovenDefsSliceLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: the slice read the declaration p= names, so defs=, uses=, vars= and every row describe that declaration's own text and nothing inside those definitions' bodies. ";
// AND WHERE THE ANSWER IS NARROWER RATHER THAN ZERO (decltodefcheck arms E2u..E2z): expand and outline served the
// declaration's text alone, and owners covered the declaration's file under defs="1". expand and outline share one <ctx>
// root, so one clause names both and the count is summed over their items.
inline constexpr const char* kUnprovenDefsExpandLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS the file:name items of expand and outline found and could not tie to the file each named, summed item by item (a bare NAME item adds 0): they are NOT among the bodies, whole files or outlines served here, so this answer holds the text of the declarations those items named and none of theirs. ";
inline constexpr const char* kUnprovenDefsOwnersLegend =
    "unproven_defs=K (absent when 0) counts same-named DEFINITIONS this file:name selector found and could not tie to the file it named: they are NOT in defs=, and this report covers the declaration's file alone, so nothing here says who owns theirs. ";
inline constexpr const char* kUnprovenDefsProofTail =
    "A declaration widens to the definitions it stands for only where the definition is IN the named file, or its own file includes the named file, resolved path-precisely; a same-named body anywhere else is not evidence and is never served. Widen the file:name spelling to the bare NAME, or to Scope::name, to include them. ";

// Append-only: unprovenDefsVerbLegend below indexes its clause rows by this order.
enum class UnprovenDefsVerb : std::uint8_t
{
    Impact,
    Path,
    SafeDelete,
    Uses,
    Mentions,
    Verify,
    Affected,
    EditCheck,
    Lego,
    Connect,
    Around,
    Slice,
    Expand,
    Owners,
};

// `on` is the emitter's own `unprovenDefs > 0`, never a re-derivation; "" otherwise, so an answer that dropped
// nothing stays byte-identical on every one of these verbs.
//
// ONE ROW PER UnprovenDefsVerb, in enum order. The rows are spelled INSIDE the arm that selects them rather than in a
// named table: test/compactlegendcheck.sh (S) counts a clause as conditionally emitted when a ?: arm names it, and a
// table declared elsewhere would take every row out of its population. A ternary chain names them too, at a nesting
// that grows by one with every verb.
inline std::string unprovenDefsVerbLegend( UnprovenDefsVerb verb, bool on )
{
    const char* const clause = on ? std::array { kUnprovenDefsImpactLegend, kUnprovenDefsPathLegend, kUnprovenDefsSafeDeleteLegend,
                                                 kUnprovenDefsUsesLegend, kUnprovenDefsMentionsLegend, kUnprovenDefsVerifyLegend,
                                                 kUnprovenDefsAffectedLegend, kUnprovenDefsEditCheckLegend, kUnprovenDefsLegoLegend,
                                                 kUnprovenDefsConnectLegend, kUnprovenDefsAroundLegend, kUnprovenDefsSliceLegend,
                                                 kUnprovenDefsExpandLegend, kUnprovenDefsOwnersLegend }[std::size_t( verb )]
                                  : nullptr;
    return clause != nullptr ? std::string( clause ) + kUnprovenDefsProofTail : std::string();
}

// The same clause as its OWN comment, for a verb whose legend is a closed literal the clause cannot be spliced into
// (kLegoLegend, kConnectHeader) or a run of comments (the map legend --around extends). `opener` is that verb's
// `<!-- ripwire VERB: ` spelling, so compactlegend.h strips it as the prose it is and its term table states the compact
// reading. "" when `on` is false, so an answer that dropped nothing is byte-identical.
inline std::string unprovenDefsVerbComment( UnprovenDefsVerb verb, bool on, std::string_view opener )
{
    return on ? std::string( opener ) + unprovenDefsVerbLegend( verb, true ) + "-->" : std::string();
}

// M12's writeMultiRootTable/multiRootTableLegend (the multi-root roots-table disclosure --callers/--uses
// reuse from the default map) live in serialize.h, not here: they need escapeXml, and serialize.h includes
// THIS header (for rootRelPathsLegend) before its own escapeXml definition — putting them here would be
// circular. See serialize.h, right after escapeXml.

} // namespace rw
