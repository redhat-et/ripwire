// fortinyshape.h — THETA6, THE "NAMED LOCATION" TINY SHAPE (PLAN_071 §1.5 θ6, TD §4.1; a DEV knob, default OFF).
//
// WHY. A question that names one symbol the index resolves with a sharp ranking ("where is `X` / what does `X` do") is answered by
// one grep and one Read in plain grep+read. The default --for page serves it 4-14 KB (bodies, tail, fold, hops); the agent then
// Reads the range anyway (Claude Code's Edit needs a prior Read). The tiny shape serves the ranges only — about 1-2 KB — and one
// continuation for the full page, so a question the shape under-serves costs one call, not a re-search.
//
// THE DETECTOR (all three, on the RAW render after the act line went in):
//   1. a NAMED SYMBOL that RESOLVES: a backtick span that is an identifier path (forroute.h rule E's reading, its trailing "()"/"!"
//      trimmed), or a bare word of the question that is an identifier path AND code-shaped (forroute isCodeShaped: _ :: . # or a
//      lower-to-upper step), whose last name segment (forroute lastSegment) is the last segment of the n= of one of the top kTinyRows
//      ranked <sigs> <d> rows;
//   2. HIGH CONFIDENCE by the existing signal: the root's confidence="high" (lexical.h kForConfidenceNote: a material relative score
//      drop inside the served head, or every positive match already shown — no new scorer);
//   3. NOT RELATIONAL: forroute's own cue readers find no route kind (kindOf == None: no transitive / radius / where-used / call
//      word), no callees question (asksCallees) and no call-path question (asksPath); no breadth or indirection word (G13: how does,
//      callers, callback, handler, flow ...; lane THETA13's patterns) and not one lone ALL-CAPS constant (its sites span files).
//   4. NOT SPREAD PAST WHAT IT CAN NAME (lane THETA6-GUARD, then THETA6-FINISH, 11-24): any <dispatch> (a dynamic call's candidate
//      implementations) or a <reexports> hop (<rx p=>) in a file that holds no <def> keeps the full page. A <callers> 1-hop caller
//      (no d="2") in another non-test file (filter.h isTestPath) keeps the full page unless every cross-file edge fits on the edges
//      line (kSpreadEdgeMax). An answer whose files the tiny shape never names is a silent miss (priced 10 V): the agent has no word
//      that more exists. Measured with the rubric grader on NL1 dev / NL1H / NL2 / S1 / MF1 / LD: 0 rows lost (4 silent before).
// THE EDGES LINE (θ6b): the named symbol's cross-file non-test edges the render already computed — the callees in its served bodies
// (<calls><c p=>), then its callers (1-hop, then d="2") — as one <edges> CDATA line "calls P:L N, ..; called by P:L N, .. (+K more)",
// distinct files first. In NL2's three silent misses the second gold was a callee in another file the full page named only as an
// attribute; the line names it at ~40 B an edge. "Cross-file" and guard 4's "another file" are relative to the NAMED FILE: the file of
// the highest-ranked top row the named symbol matched (detail::namedFileOf), not the top row's, which can be another definition.
// SAME-NAME COMPLETION: when ranked <d> rows past the top kTinyRows carry the named symbol's name (overloads, one method per class),
// up to kTinyRows more of them follow the top rows, so a multi-definition answer is not cut at row 8 without a word.
// And only where nothing else asked for a shape: page 1, no explicit --page-bytes (an explicit one is how "more" escapes the shape),
// no --token-budget / --max-tokens / --detail / --signatures-only / --auto-bodies / --sections / --compress / --with-graph / --pack-budget-bytes.
//
// THE SHAPE. The root's identity attributes (task route root confidence margin_pct at schema) plus shape="tiny" and est_tokens= priced
// for the bytes served; the root= clause when the render had one; one tiny clause (the row grammar + "more"); the act line and its
// clause when the render had them; <sigs shown=K total=T> holding the top K ranked <d> rows as "P:L-E N" lines in one CDATA (no
// bodies, no metrics, no tail, no fold, no hops); the <edges> line when the named symbol has cross-file edges; and
// <more next="--for=… --page-bytes=N"/>, the exact call for the full page 1 (an explicit --page-bytes turns the shape off, so the call
// returns the page this question gets with the knob unset). One page: no page= / next= of a cut, so no continuation token can break.
//
// ON by default (owner decision 11-24, PR #742); RIPWIRE_TINY_SHAPE=0 turns it off, and the answer is then byte-identical to one served
// before this file existed (test/tinyshapecheck.sh (I)). RIPWIRE_TINY_SHAPE_FORCE skips the detector (measurement only). The switch
// lives in fortinyshapeswitch.h; --version discloses it as tiny=on|off.
// Gate: test/tinyshapecheck.sh.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "foractline.h"     // kActClause / detail::rankedCandidates — the act line's ranked-row reader
#include "foranswerfirst.h" // rootBody / topLevelBlocks — the one CDATA-safe scanner of a --for answer's blocks
#include "forroute.h"       // the route cue readers and rule E's identifier predicates
#include "filter.h"         // isTestPath — the one language-neutral test-path convention
#include "infra/namesplit.h" // namesplit::isIdentChar — the ONE ASCII identifier-byte test (\b's word character)
#include "forreadhint.h"    // READ-HINT: kReadHintClause — the copied act line's Read= keeps its clause
#include "forrowlines.h"    // readSection / unescaped — the one strict row reader
#include "fortinyshapeswitch.h" // tinyShapeOn / tinyShapeForced — the switch (default ON; RIPWIRE_TINY_SHAPE=0 off)
#include "defsigswitch.h"      // S6 SIG-ON-DEFS: kDefSigMaxBytes — the signature line's cap
#include "lookupstopswitch.h"  // S4 STOP-PAGE: the stop clause's public text (kDefsStopPrefix / kDefsStopSuffix)
#include "questionclass.h"     // S6: questionIsWhereDefined — the class whose page carries the signature line
#include "nextverb.h"       // nextAttrXml — a continuation attribute
#include "serialize.h"      // attrOf / pricedRootAttrTokens / kBytesPerTokenDefault
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

namespace rw::tinyshape
{


inline constexpr std::size_t kTinyRows = 8;   // ranked rows listed (and searched for the named symbol): ~8 x 45 B of lines
// θ6b (lane THETA6-FINISH, 11-24): the edges line. A plain tiny answer names its first kEdgeCap cross-file edges (+K more); a named
// symbol with a caller in another file keeps the tiny shape only when ALL its cross-file edges fit in kSpreadEdgeMax. Swept on NL1 dev,
// NL1H, NL2, S1, MF1, LD with the rubric grader: cap 2/4/6 all keep every gold item; the callers rule at 8 loses mf1-fzf-03. The NL3
// seal's one silent miss was a cap-2 cut behind a name-only match: exact edges now rank first (θ6e), and the cap is the conservative 4
// (no cap binds on the tuning sets; 4 costs ~11 B a pick over 2).
inline constexpr std::size_t kEdgeCap       = 4;
inline constexpr std::size_t kSpreadEdgeMax = 6;

inline constexpr std::string_view kTinyClause =
    "<!-- tiny shape (a named location): each sigs line is P:L-E N, a ranked definition (path:first-last line, name), best first; "
    "no bodies: Read the ranges; more next= is the call for the full answer -->";

// S6 SIG-ON-DEFS: the clause when a line carries its signature (a where-defined question's named definitions, defsigswitch.h)
inline constexpr std::string_view kTinyClauseSig =
    "<!-- tiny shape (a named location): each sigs line is P:L-E N, a ranked definition (path:first-last line, name), best first; "
    "a definition of the named symbol adds | SIG, its signature up to the body (cut with an ellipsis past 90 B); "
    "no bodies: Read the ranges; more next= is the call for the full answer -->";

// S4 STOP-PAGE (lookupstop.h): the LOOKUP form's clause, served when the where-defined grade of the listed rows is exact — no act
// line, no "Read the ranges", no <more>: stop= on the root says every definition of the named symbol is a line here.
inline constexpr std::string_view kTinyLookupClause =
    "<!-- lookup page (a named location): each sigs line is P:L-E N, a definition (path:first-last line, name), best first; "
    "stop= says every definition of the named symbol is a line here -->";
inline constexpr std::string_view kTinyLookupClauseSig =
    "<!-- lookup page (a named location): each sigs line is P:L-E N, a definition (path:first-last line, name), best first; "
    "a definition of the named symbol adds | SIG, its signature up to the body (cut with an ellipsis past 90 B); "
    "stop= says every definition of the named symbol is a line here -->";

// The root attributes the tiny root keeps: what names the question, the ranker and the tree, not what describes a dropped block.
inline constexpr std::string_view kKeptRootAttrs[] = { "task", "route", "root", "confidence", "margin_pct", "at", "schema" };
// S4: the lookup form keeps the same minus the ranker's confidence (the set is proven, not ranked)
inline constexpr std::string_view kLookupRootAttrs[] = { "task", "route", "root", "at", "schema" };

namespace detail
{
// One ranked <d> row of the raw <sigs>: its printed (escaped) p= l= e= n= values, and whether it carries what a "P:L-E N" line cannot:
// an extent_suspect= hedge, or a saved <note> (--note-add).
struct RangeRow
{
    std::string_view p, l, e, n;
    bool             unlineable = false;
    std::string_view sig;   // S6: the row's signature text as the render printed it (escaped; empty on a self-closing row)
};

// Every ranked <d> row of the raw <sigs>, in rank order (the caller lists the top kTinyRows and the same-name rows past them).
[[nodiscard]] inline std::vector<RangeRow> rankedRanges( std::string_view doc, const std::vector<answerfirst::Block>& blocks )
{
    std::vector<RangeRow> rows;
    const auto sigs = std::ranges::find_if( blocks, []( const answerfirst::Block& b ) { return !b.comment && b.name == "sigs"; } );
    const std::optional<rowlines::Section> sec = sigs == blocks.end() ? std::nullopt : rowlines::readSection( doc, *sigs );
    if( !sec ) { return rows; }
    for( const rowlines::Row& row : sec->rows )
    {
        if( !row.tag || row.tag->name != "d" ) { continue; }
        const std::string_view tag  = actline::detail::openTagText( row );
        const std::size_t      sigE = row.rest.find( "</d>" );
        rows.push_back( { rw::attrOf( tag, "p" ), rw::attrOf( tag, "l" ), rw::attrOf( tag, "e" ), rw::attrOf( tag, "n" ),
                          !rw::attrOf( tag, "extent_suspect" ).empty() || row.xml.contains( "<note " ),
                          sigE == std::string_view::npos ? std::string_view() : row.rest.substr( 0, sigE ) } );
    }
    return rows;
}

// Each tag inside `b` past the block's own open tag (CDATA skipped), as the tag's text up to its '>' (close tags included).
template <class Fn> inline void forEachTag( std::string_view doc, const answerfirst::Block& b, Fn&& fn )
{
    const std::string_view body = doc.substr( b.begin, b.end - b.begin );
    std::size_t            at   = body.find( '>' );   // past the block's own open tag
    while( at != std::string_view::npos && at < body.size() )
    {
        const std::size_t lt = body.find( '<', at );
        if( lt == std::string_view::npos ) { return; }
        if( body.substr( lt ).starts_with( "<![CDATA[" ) )
        {
            const std::size_t close = body.find( "]]>", lt );
            at = close == std::string_view::npos ? close : close + 3;
            continue;
        }
        const std::size_t gt = body.find( '>', lt );
        if( gt == std::string_view::npos ) { return; }
        fn( body.substr( lt, gt - lt ) );
        at = gt + 1;
    }
}

// Each open tag `<name ...>` inside `b` (CDATA skipped), as the tag's text up to its '>'.
template <class Fn> inline void forEachChildTag( std::string_view doc, const answerfirst::Block& b, std::string_view name, Fn&& fn )
{
    const std::string open = "<" + std::string( name ) + " ";
    forEachTag( doc, b, [ & ]( std::string_view tag )
    {
        if( tag.starts_with( open ) ) { fn( tag ); }
    } );
}

// How far the render's relational blocks point past `namedFile` (the named file, escaped as the rows print it; namedFileOf): guard 4.
enum class Spread
{
    None,      // nothing past the named file but what the edges line can name
    Callers,   // a 1-hop caller in another non-test file: tiny only when every cross-file edge fits on the edges line
    Opaque,    // a <dispatch> (dynamic call candidates) or a <reexports> hop outside the <def> files: always the full page
};

// A 1-hop <callers> row (no d="2") in a file other than `namedFile` that is not a test file.
[[nodiscard]] inline bool hasOtherFileCaller( std::string_view doc, const answerfirst::Block& callers, std::string_view namedFile )
{
    bool found = false;
    forEachChildTag( doc, callers, "s", [ & ]( std::string_view tag )
    {
        const std::string_view at   = rw::attrOf( tag, "p" );
        const std::string_view file = at.substr( 0, std::min( at.rfind( ':' ), at.size() ) );
        found = found || ( rw::attrOf( tag, "d" ).empty() && !file.empty() && file != namedFile && !isTestPath( rowlines::unescaped( file ) ) );
    } );
    return found;
}

// A <reexports> hop (<rx p=>) in a file that holds none of the block's <def>s.
[[nodiscard]] inline bool reexportsElsewhere( std::string_view doc, const answerfirst::Block& reexports )
{
    std::vector<std::string_view> defs;
    bool                          found = false;
    forEachChildTag( doc, reexports, "def", [ & ]( std::string_view tag ) { defs.push_back( rw::attrOf( tag, "p" ) ); } );
    forEachChildTag( doc, reexports, "rx", [ & ]( std::string_view tag ) { found = found || !std::ranges::contains( defs, rw::attrOf( tag, "p" ) ); } );
    return found;
}

[[nodiscard]] inline Spread spreadOf( std::string_view doc, const std::vector<answerfirst::Block>& blocks, std::string_view namedFile )
{
    Spread s = Spread::None;
    for( const answerfirst::Block& b : blocks )
    {
        if( b.comment ) { continue; }
        if( b.name == "dispatch" || ( b.name == "reexports" && reexportsElsewhere( doc, b ) ) ) { return Spread::Opaque; }
        if( b.name == "callers" && hasOtherFileCaller( doc, b, namedFile ) ) { s = Spread::Callers; }
    }
    return s;
}

// One edge of the named symbol into another non-test file: a callee its served body calls, or a caller of it (unescaped values).
struct Edge
{
    bool        callee   = true;
    bool        nameOnly = false;   // via="name": resolved by the name alone, so it may be the wrong definition (θ6e ranks it last)
    std::string file, line, name;
};

// Whether a <b> body's or a <d> row's n= is one of the named symbols (by last name segment): namedFileOf's match too.
[[nodiscard]] inline bool namesASymbol( std::string_view nEsc, const std::vector<std::string>& syms )
{
    const std::string      name = rowlines::unescaped( nEsc );
    const std::string_view seg  = forroute::lastSegment( name );
    return !seg.empty() && std::ranges::any_of( syms, [ & ]( const std::string& s ) { return forroute::lastSegment( s ) == seg; } );
}

// The callees the named symbol's served bodies call (<bodies><b><calls><c>), in page order; when no body is a named symbol's, the
// bodies defined in the named file. A <c> without p= is in its body's file. Returns whether a picked body's <calls> was cut (capped="1"):
// its callees past the cut are not on the page.
[[nodiscard]] inline bool bodyCallees( std::string_view doc, const answerfirst::Block& bodies, std::string_view namedFile, const std::vector<std::string>& syms,
                         std::vector<Edge>& out )
{
    bool anyNamed = false;
    forEachChildTag( doc, bodies, "b", [ & ]( std::string_view tag ) { anyNamed = anyNamed || namesASymbol( rw::attrOf( tag, "n" ), syms ); } );
    bool             inPicked = false;
    bool             cut      = false;
    std::string_view bodyFile;
    forEachTag( doc, bodies, [ & ]( std::string_view tag )
    {
        if( tag.starts_with( "<b " ) )
        {
            bodyFile = rw::attrOf( tag, "p" );
            inPicked = anyNamed ? namesASymbol( rw::attrOf( tag, "n" ), syms ) : bodyFile == namedFile;
        }
        else if( tag.starts_with( "</b" ) ) { inPicked = false; }
        else if( inPicked && tag.starts_with( "<calls " ) ) { cut = cut || rw::attrOf( tag, "capped" ) == "1"; }
        else if( inPicked && tag.starts_with( "<c " ) )
        {
            const std::string_view p = rw::attrOf( tag, "p" );
            out.push_back( { true, rw::attrOf( tag, "via" ) == "name", rowlines::unescaped( p.empty() ? bodyFile : p ), std::string( rw::attrOf( tag, "l" ) ),
                             rowlines::unescaped( rw::attrOf( tag, "n" ) ) } );
        }
    } );
    return cut;
}

// The named symbol's callers (<callers><s p=F:L>): the 1-hop rows, then the d="2" rows. Returns whether the block was cut (capped="1"
// or d2_capped="1" on its open tag): callers past the cut are not on the page.
[[nodiscard]] inline bool blockCallers( std::string_view doc, const answerfirst::Block& callers, std::vector<Edge>& out )
{
    for( const bool twoHop : { false, true } )
    {
        forEachChildTag( doc, callers, "s", [ & ]( std::string_view tag )
        {
            const std::string at = rowlines::unescaped( rw::attrOf( tag, "p" ) );
            const std::size_t colon = at.rfind( ':' );
            if( ( rw::attrOf( tag, "d" ) == "2" ) != twoHop || colon == std::string::npos ) { return; }
            out.push_back( { false, rw::attrOf( tag, "via" ) == "name", at.substr( 0, colon ), at.substr( colon + 1 ), rowlines::unescaped( rw::attrOf( tag, "n" ) ) } );
        } );
    }
    const std::string_view open = doc.substr( callers.begin, doc.find( '>', callers.begin ) - callers.begin );
    return rw::attrOf( open, "capped" ) == "1" || rw::attrOf( open, "d2_capped" ) == "1";
}

// The cross-file edges, and whether a block they were read from was cut: then `list` is a floor, not every edge (CodeRabbit on #742).
struct EdgeSet
{
    std::vector<Edge> list;
    bool              floor = false;
};

// The ranking half of crossFileEdges (below), for any edge list (the defs verb's named-location rows build theirs from the graph): drop the
// edges in `named` (unescaped), in a test file or already listed; exact before name-only, distinct files first in each tier.
[[nodiscard]] inline EdgeSet rankedCrossFileEdges( std::vector<Edge> all, std::string_view named, bool cut )
{
    std::ranges::stable_sort( all, {}, &Edge::nameOnly );   // exact records first, so a file:line reached both ways keeps the exact one
    std::vector<std::pair<std::size_t, Edge>>  ranked;   // (how many earlier kept edges of its tier share its file, the edge)
    for( Edge& e : all )
    {
        const auto sameFile = [ & ]( const std::pair<std::size_t, Edge>& k ) { return k.second.file == e.file; };
        const bool dup = std::ranges::any_of( ranked, [ & ]( const std::pair<std::size_t, Edge>& k ) { return sameFile( k ) && k.second.line == e.line; } );
        if( e.file.empty() || e.file == named || isTestPath( e.file ) || dup ) { continue; }
        const auto nth = static_cast<std::size_t>( std::ranges::count_if( ranked, [ & ]( const std::pair<std::size_t, Edge>& k ) { return sameFile( k ) && k.second.nameOnly == e.nameOnly; } ) );
        ranked.emplace_back( nth, std::move( e ) );
    }
    std::ranges::stable_sort( ranked, {}, []( const std::pair<std::size_t, Edge>& k ) { return std::pair( k.second.nameOnly, k.first ); } );
    EdgeSet out{ {}, cut };
    out.list.reserve( ranked.size() );
    for( auto& [ nth, e ] : ranked ) { out.list.push_back( std::move( e ) ); }
    return out;
}

// θ6b (lane THETA6-FINISH): the edges the render already computed from the named symbol into OTHER non-test files — its body's
// callees, then its callers — de-duplicated by file:line; the exact-resolved edges first, then the name-only (via="name") ones (θ6e),
// each tier ordered distinct files first (a file's second edge after every file's first), so a capped line names as many files as
// it can with the edges most likely to be real. A file:line reached both ways keeps its exact record (sorted before the de-duplication).
// `namedFile` is the named row's p= (escaped, as the rows print it; namedFileOf).
[[nodiscard]] inline EdgeSet crossFileEdges( std::string_view doc, const std::vector<answerfirst::Block>& blocks, std::string_view namedFile,
                                                       const std::vector<std::string>& syms )
{
    std::vector<Edge> all;
    bool              cut = false;
    for( const answerfirst::Block& b : blocks )
    {
        if( !b.comment && b.name == "bodies" ) { cut = bodyCallees( doc, b, namedFile, syms, all ) || cut; }
    }
    for( const answerfirst::Block& b : blocks )
    {
        if( !b.comment && b.name == "callers" ) { cut = blockCallers( doc, b, all ) || cut; }
    }
    return rankedCrossFileEdges( std::move( all ), rowlines::unescaped( namedFile ), cut );
}

// One group of the edges line: "calls P:L N, P:L N" (callees) or "called by P:L N" (callers) over the first `shown` edges; empty if none.
[[nodiscard]] inline std::string edgeGroup( const std::vector<Edge>& edges, std::size_t shown, bool callee )
{
    std::string group;
    for( const Edge& e : std::span( edges ).first( shown ) )
    {
        if( e.callee == callee ) { group.append( group.empty() ? "" : ", " ).append( e.file ).append( ":" ).append( e.line ).append( " " ).append( e.name ); }
    }
    return group.empty() ? group : ( callee ? "calls " : "called by " ) + group;
}

// The <edges> element: the first kEdgeCap edges (every edge with `listAll`) as "calls P:L N, ..; called by P:L N, .." plus "(+K more)"
// when cut, and floor="1" when a block the edges came from was cut (total= is then a floor); empty for no edges, and for edges whose text
// holds "]]>" (the caller then keeps the full page).
[[nodiscard]] inline std::string edgesElement( const EdgeSet& set, bool listAll )
{
    const std::vector<Edge>& edges = set.list;
    const std::size_t shown   = listAll ? edges.size() : std::min( edges.size(), kEdgeCap );
    const std::string callees = edgeGroup( edges, shown, true );
    const std::string callers = edgeGroup( edges, shown, false );
    std::string       text    = callees + ( callees.empty() || callers.empty() ? "" : "; " ) + callers;
    if( text.empty() || text.find( "]]>" ) != std::string::npos ) { return {}; }
    if( shown < edges.size() ) { text.append( " (+" ).append( std::to_string( edges.size() - shown ) ).append( " more)" ); }
    return "<edges shown=\"" + std::to_string( shown ) + "\" total=\"" + std::to_string( edges.size() ) + ( set.floor ? "\" floor=\"1" : "" ) + "\"><![CDATA[" + text
           + "]]></edges>";
}

// Guard 4's verdict: the tiny shape answers when nothing points past the named file, or when only other-file callers do and every
// cross-file edge fits on the edges line; never past a <dispatch> or an outside <reexports> hop.
[[nodiscard]] inline bool edgesCoverSpread( Spread spread, std::size_t edgeCount ) noexcept
{
    return spread == Spread::None || ( spread == Spread::Callers && edgeCount <= kSpreadEdgeMax );
}

// The rows the tiny shape lists: the top kTinyRows, then up to kTinyRows more ranked rows that carry a named symbol's name. The cut is
// disclosed by the caller's <sigs shown= total=> and its <more next=> call for the full page.
[[nodiscard]] inline std::vector<RangeRow> listedRows( const std::vector<RangeRow>& ranked, const std::vector<std::string>& syms )
{
    std::vector<RangeRow> shown( ranked.begin(), ranked.begin() + std::min( ranked.size(), kTinyRows ) );
    std::size_t           more = 0;
    for( std::size_t i = kTinyRows; i < ranked.size() && more < kTinyRows; ++i )
    {
        const std::string      name = rowlines::unescaped( ranked[ i ].n );   // owned: lastSegment views into it
        const std::string_view seg  = forroute::lastSegment( name );
        if( std::ranges::any_of( syms, [ & ]( const std::string& s ) { return !seg.empty() && forroute::lastSegment( s ) == seg; } ) )
        {
            shown.push_back( ranked[ i ] );
            ++more;
        }
    }
    return shown;
}

// The question's named symbols, as rule E reads a backtick span, plus its bare code-shaped words.
// QSUBJECT: one of the question-subject binders card S1 lists; the single place is now questionsubject.h (readSubject +
// bindSubject, report-only for now as subject=). S2 switches this binder over to it; until then the two may read a question differently.
[[nodiscard]] inline std::vector<std::string> namedSymbols( std::string_view q )
{
    std::vector<std::string> out;
    forroute::detail::forEachBacktickSpan( q, [ & ]( std::string_view raw )
    {
        const std::string_view span = forroute::detail::trimCallSuffix( raw );
        if( forroute::detail::isIdentPath( span ) ) { out.emplace_back( span ); }
    } );
    const std::string rest = forroute::detail::withoutBacktickSpans( q );
    std::size_t       i    = 0;
    while( i < rest.size() )
    {
        const std::size_t b = rest.find_first_not_of( " \t\n\r", i );
        if( b == std::string::npos ) { break; }
        const std::size_t e    = std::min( rest.find_first_of( " \t\n\r", b ), rest.size() );
        std::string_view  word = std::string_view( rest ).substr( b, e - b );
        while( !word.empty() && std::string_view( ".,;:?!)\"'" ).find( word.back() ) != std::string_view::npos ) { word.remove_suffix( 1 ); }
        while( !word.empty() && std::string_view( "(\"'" ).find( word.front() ) != std::string_view::npos ) { word.remove_prefix( 1 ); }
        word = forroute::detail::trimCallSuffix( word );
        if( forroute::detail::isIdentPath( word ) && forroute::detail::isCodeShaped( word ) ) { out.emplace_back( word ); }
        i = e;
    }
    return out;
}

// G13 (lane THETA13, adopted by THETA6-FINISH 11-24): a breadth or indirection word in the question (how does, callers, callback,
// handler, flow ...) asks for more than one location, so the call keeps the full page. The phrases are THETA13's two patterns (feat.py
// REL and BREADTH), matched here by a plain phrase scan (regexguard.h owns the one regex engine) and case-insensitively on ASCII:
//   kIndirectionStems: REL's alternatives, each matched as a STEM at a word start (REL has no trailing \b, so `callers?` is the stem
//                      "caller", `overrid(e|es|den|ing)` the three stems override/overridden/overriding, and so on);
//   kBreadthWords:     BREADTH's alternatives, each matched as a WHOLE phrase (\b on both sides);
//   plus the two windowed alternatives, `what (does|do) .{0,30}call` and `where .{0,40} (and|then) `.
// Measured: fires on 3 tiny picks of 211; with the caps guard it trims 1 recoverable and 2 silent items for 4 picks.
inline constexpr std::string_view kIndirectionStems[] = {
    "who calls", "caller", "called from", "called by", "call site", "call into", "call out", "calls into", "calls out", "callee",
    "use of", "uses of", "usage", "every place", "every site", "every caller", "every use", "all places", "all sites", "all callers",
    "all uses", "all implement", "all the places", "all the sites", "all the callers", "all the uses", "all the implement", "implement",
    "override", "overridden", "overriding", "subclass", "interface", "trait", "virtual", "abstract", "callback", "hook", "handler",
    "dispatch", "register", "registry", "registration", "plugin", "middleware", "listener", "event", "signal", "observer", "visitor",
    "polymorph", "indirect", "function pointer", "vtable", "blast", "impact", "what breaks", "affected", "ripple", "end-to-end",
    "end to end", "end-to end", "end to-end", "flow", "path from", "trace", "pipeline", "lifecycle", "wire", "plumb",
};
inline constexpr std::string_view kBreadthWords[] = {
    "orient", "overview", "map of", "architecture", "subsystem", "subsystems", "how does", "how do", "walk me", "explain how",
    "which files", "what files", "across", "throughout",
};

// The two windowed alternatives: `head`, then 0..`span` characters that are not a line break, then `tail`; with `wordAfterTail`, a word
// character must follow `tail` (BREADTH's trailing \b after its final space).
struct WindowedPhrase
{
    std::string_view head;
    std::size_t      span;
    std::string_view tail;
    bool             wordAfterTail;
};
inline constexpr WindowedPhrase kWindowedPhrases[] = {
    { "what does ", 30, "call", false }, { "what do ", 30, "call", false }, { "where ", 40, " and ", true }, { "where ", 40, " then ", true },
};

// Whether `w` matches `lq` (lowered) at offset `at`.
[[nodiscard]] inline bool windowedAt( std::string_view lq, std::size_t at, const WindowedPhrase& w ) noexcept
{
    if( !lq.substr( at ).starts_with( w.head ) ) { return false; }
    for( std::size_t k = 0, from = at + w.head.size(); k <= w.span && from + k <= lq.size(); ++k )
    {
        if( k > 0 && ( lq[ from + k - 1 ] == '\n' || lq[ from + k - 1 ] == '\r' ) ) { return false; }
        const std::size_t end = from + k + w.tail.size();
        if( lq.substr( from + k ).starts_with( w.tail ) && ( !w.wordAfterTail || ( end < lq.size() && namesplit::isIdentChar( lq[ end ] ) ) ) ) { return true; }
    }
    return false;
}

[[nodiscard]] inline bool asksBreadthOrIndirection( std::string_view q )
{
    const std::string lq = rw::routeLower( q );
    for( std::size_t at = 0; at < lq.size(); ++at )
    {
        if( at > 0 && namesplit::isIdentChar( lq[ at - 1 ] ) ) { continue; }   // every phrase starts with a letter: \b is "no word character before"
        const std::string_view from = std::string_view( lq ).substr( at );
        const auto wholeWord = [ & ]( std::string_view w ) { return from.starts_with( w ) && ( from.size() == w.size() || !namesplit::isIdentChar( from[ w.size() ] ) ); };
        if( std::ranges::any_of( kIndirectionStems, [ & ]( std::string_view s ) { return from.starts_with( s ); } ) || std::ranges::any_of( kBreadthWords, wholeWord )
            || std::ranges::any_of( kWindowedPhrases, [ & ]( const WindowedPhrase& w ) { return windowedAt( lq, at, w ); } ) )
        {
            return true;
        }
    }
    return false;
}

// The caps guard (THETA13's, DEV-tested here): a question that is one ALL-CAPS identifier (a constant, an env var, a feature flag) is
// answered by its use sites across files more than by its one definition, so the call keeps the full page. The word, with backticks and
// parentheses dropped and blanks trimmed, is [A-Z][A-Z0-9]* segments joined by single underscores (two or more segments), or one segment
// that starts with three capitals.
[[nodiscard]] inline bool loneConstant( std::string_view q )
{
    std::string bare;
    for( const char c : q )
    {
        if( c != '`' && c != '(' && c != ')' ) { bare.push_back( c ); }
    }
    const std::size_t first = bare.find_first_not_of( " \t\n\r" );
    if( first == std::string::npos ) { return false; }
    const std::string_view word = std::string_view( bare ).substr( first, bare.find_last_not_of( " \t\n\r" ) - first + 1 );
    const auto upper = []( char c ) { return strkern::isAsciiUpper( c ); };
    const auto upperOrDigit = [ & ]( char c ) { return upper( c ) || strkern::isAsciiDigit( c ); };
    if( !upper( word.front() ) || !std::ranges::all_of( word, [ & ]( char c ) { return upperOrDigit( c ) || c == '_'; } ) ) { return false; }
    if( word.find( '_' ) == std::string_view::npos ) { return word.size() >= 3 && upper( word[ 1 ] ) && upper( word[ 2 ] ); }
    return word.back() != '_' && word.find( "__" ) == std::string_view::npos;
}

[[nodiscard]] inline bool relational( std::string_view q )
{
    const std::string lq = rw::routeLower( q );
    return forroute::kindOf( q ) != forroute::RouteKind::None || forroute::detail::asksCallees( lq ) || forroute::detail::asksPath( lq );
}

// The question asks for more than one named location: a route kind or call cue (forroute), a breadth or indirection word (G13), or a
// lone constant (its sites, not its definition).
[[nodiscard]] inline bool asksBeyondOneLocation( std::string_view q )
{
    return relational( q ) || asksBreadthOrIndirection( q ) || loneConstant( q );
}

// THE NAMED FILE: the p= (escaped) of the highest-ranked of `rows` whose n= is a named symbol (by last name segment), or nullopt when
// none is. The spread guard and the edges line are anchored on it (CodeRabbit on #742: the top row may be another definition that
// outranks the named one, e.g. a case twin). Several rows match (overloads, one method per class): the highest-ranked one anchors,
// and an edge into another matched row's file stays on the edges line, so a second matched file is named twice, never dropped.
[[nodiscard]] inline std::optional<std::string_view> namedFileOf( const std::vector<std::string>& syms, const std::vector<RangeRow>& rows )
{
    auto named = rows | std::views::filter( [ & ]( const RangeRow& r ) { return namesASymbol( r.n, syms ); } );
    return named.empty() ? std::nullopt : std::optional( named.front().p );
}

// S6: the " | SIG" a named definition's line carries — the row's printed signature, unescaped, cut at kDefSigMaxBytes; empty when the
// row printed none or its text cannot ride the one CDATA line (a "]]>" or a line break).
[[nodiscard]] inline std::string sigSuffix( const RangeRow& r )
{
    std::string sig = rowlines::unescaped( r.sig );
    if( sig.empty() || sig.contains( "]]>" ) || sig.find_first_of( "\n\r" ) != std::string::npos )
    {
        return {};
    }
    rw::truncateUtf8WithEllipsis( sig, rw::defsig::kDefSigMaxBytes );
    return " | " + sig;
}

// One sigs line, P:L-E N, appended to `lines` (newline-separated); `withSig` adds the row's " | SIG" (S6). True when a SIG rode.
inline bool appendRangeLine( std::string& lines, const RangeRow& r, bool withSig )
{
    lines.append( lines.empty() ? "" : "\n" ).append( rowlines::unescaped( r.p ) ).append( ":" ).append( r.l );
    lines.append( r.e.empty() ? "" : "-" ).append( r.e ).append( " " ).append( rowlines::unescaped( r.n ) );
    const std::string sig = withSig ? sigSuffix( r ) : std::string();
    lines.append( sig );
    return !sig.empty();
}

// S4: whether a listed row named `rowName` may be a definition of the question's `sym` AS QUALIFIED: the segments both spell (split on
// "::", "." and "#", compared last first) agree, so `A::run` never matches a row `B::run` (CodeRabbit #984: stop= named a selector the
// rows did not define). A bare `run` is its last segment alone, as before. A row printed with fewer segments (a namespaced C++ free
// function prints bare) matches: its owner is not on the row, so answergrade.h gradeListedDefs resolves `sym` as qualified instead.
[[nodiscard]] inline bool rowNamesSymbol( std::string_view rowName, std::string_view sym ) noexcept
{
    const auto dropSep = []( std::string_view& s )
    {
        for( const std::string_view sep : { std::string_view( "::" ), std::string_view( "." ), std::string_view( "#" ) } )
        {
            if( s.ends_with( sep ) ) { s.remove_suffix( sep.size() ); return; }
        }
    };
    while( !sym.empty() && !rowName.empty() )
    {
        const std::string_view want = forroute::lastSegment( sym );
        const std::string_view have = forroute::lastSegment( rowName );
        if( want.empty() || want != have ) { return false; }
        sym.remove_suffix( want.size() );
        rowName.remove_suffix( have.size() );
        dropSep( sym );
        dropSep( rowName );
    }
    return true;
}

// S4: the question's spelling of the named symbol the listed rows define (the first named symbol a listed row's name defines as
// qualified: rowNamesSymbol, answergrade.h gradeTinyPage's own match), XML-escaped for stop=; empty when none.
[[nodiscard]] inline std::string namedSpelling( const std::vector<std::string>& syms, const std::vector<RangeRow>& rows )
{
    for( const RangeRow& r : rows )
    {
        const std::string name = rowlines::unescaped( r.n );
        const auto hit = std::ranges::find_if( syms, [ & ]( const std::string& s ) { return rowNamesSymbol( name, s ); } );
        if( hit != syms.end() )
        {
            std::vector<char> esc;
            return std::string( rw::escapeXml( *hit, esc ) );
        }
    }
    return {};
}

// S4: what the form changes on the tiny page — the ranked form (θ6) keeps the ranker's confidence, the act line and <more>; the lookup
// form drops them and carries stop= naming the symbol.
struct TinyFace
{
    std::span<const std::string_view> keep = kKeptRootAttrs;   // the root attributes the page keeps
    std::string                       stop;                    // ` stop="…"`, empty on the ranked form
    bool                              lookup = false;
};
// The face for `lookup` over the listed `rows`; nullopt when the lookup form names no symbol (the caller keeps the ranked page).
[[nodiscard]] inline std::optional<TinyFace> tinyFace( bool lookup, const std::vector<std::string>& syms, const std::vector<RangeRow>& rows )
{
    if( !lookup ) { return TinyFace{}; }
    const std::string name = namedSpelling( syms, rows );
    if( name.empty() ) { return std::nullopt; }
    std::string stop = std::string( " stop=\"" ).append( lookupstop::kDefsStopPrefix ).append( name ).append( lookupstop::kDefsStopSuffix ).append( "\"" );
    return TinyFace{ kLookupRootAttrs, std::move( stop ), true };
}
// The page's clause: [lookup form][a signature line printed].
[[nodiscard]] inline std::string_view tinyClauseOf( const TinyFace& face, bool anySig ) noexcept
{
    static constexpr std::string_view kClauses[ 2 ][ 2 ] = { { kTinyClause, kTinyClauseSig }, { kTinyLookupClause, kTinyLookupClauseSig } };
    return kClauses[ face.lookup ][ anySig ];
}
// The act block the ranked form repeats (end() on the lookup form, which has none).
[[nodiscard]] inline std::vector<answerfirst::Block>::const_iterator actBlockOf( const std::vector<answerfirst::Block>& blocks, const TinyFace& face )
{
    return face.lookup ? blocks.end() : std::ranges::find_if( blocks, []( const answerfirst::Block& b ) { return !b.comment && b.name == "act"; } );
}

// The leading-legend comment whose text starts with `lead`, or empty.
[[nodiscard]] inline std::string_view leadComment( std::string_view doc, const std::vector<answerfirst::Block>& blocks, std::string_view lead )
{
    for( const answerfirst::Block& b : blocks )
    {
        if( !b.comment ) { break; }
        const std::string_view c = doc.substr( b.begin, b.end - b.begin );
        if( c.starts_with( lead ) ) { return c; }
    }
    return {};
}
}   // namespace detail

namespace detail
{
// THE BLOCKS THE TINY SHAPE SUMMARIZES (lane THETA6-FLIP, 11-25): <sigs> (its lines), <bodies> (Read the ranges), <callers> and the
// bodies' <calls> (the edges line), and the lower-ranked context one <more next=> away (<tail> <fold> <syms> <lego> <compose>). Any
// other block on the page is evidence of its own (literal sites, a hop chain, dotted strings, declaration twins, aliases, a short-key
// ladder, entry points, an exemplar family, ...) that a "P:L-E N" line cannot carry, so the page keeps the full answer. An allow list,
// so a block added later is kept, never silently dropped. Measured on the 205 default-on picks (618 questions): lit, hops and
// dotted_strings named a file the tiny answer did not (mf1-ninja-04's one lost item sat in its <hops>).
inline constexpr std::string_view kSummarizedBlocks[] = { "sigs", "bodies", "callers", "act", "tail", "fold", "syms", "lego", "compose" };
[[nodiscard]] inline bool onlySummarizedBlocks( const std::vector<answerfirst::Block>& blocks )
{
    return std::ranges::all_of( blocks, []( const answerfirst::Block& b ) { return b.comment || std::ranges::contains( kSummarizedBlocks, b.name ); } );
}
}   // namespace detail

// The tiny answer for `doc` (a RAW --for render, the act line already in), or nullopt when the detector does not fire. `task` is the
// question; `moreCall` the call that returns the full page 1.
// `form.defSigs`: S6 SIG-ON-DEFS is on (defsigswitch.h) — on a where-defined question (questionclass.h) each named definition's line
// adds its signature. `form.lookup`: S4 STOP-PAGE's lookup form (the caller saw the listed rows grade exact): no confidence=, no act
// line, no <more>, the lookup clause, and stop= naming the symbol.
struct TinyForm
{
    bool defSigs = false;
    bool lookup  = false;
};
[[nodiscard]] inline std::optional<std::string> tinyAnswer( std::string_view doc, std::string_view task, std::string_view moreCall, TinyForm form = {} )
{
    const std::optional<answerfirst::RootBody> rb = doc.starts_with( "<ctx" ) ? answerfirst::rootBody( doc ) : std::nullopt;
    if( !rb ) { return std::nullopt; }
    const std::string_view rootOpen = doc.substr( 0, rb->openEnd );
    const bool             forced   = tinyShapeForced();
    if( !forced && ( rw::attrOf( rootOpen, "confidence" ) != "high" || detail::asksBeyondOneLocation( task ) ) ) { return std::nullopt; }
    const std::vector<answerfirst::Block> blocks = answerfirst::topLevelBlocks( doc, rb->openEnd + 1, rb->closeAt );
    if( !forced && !detail::onlySummarizedBlocks( blocks ) ) { return std::nullopt; }
    const std::vector<detail::RangeRow>   ranked = detail::rankedRanges( doc, blocks );
    const std::vector<detail::RangeRow>   top( ranked.begin(), ranked.begin() + std::min( ranked.size(), kTinyRows ) );
    const std::vector<std::string>        syms = forced ? std::vector<std::string>{} : detail::namedSymbols( task );
    // The forced shape matches no symbol: its named file is the top row's.
    const std::optional<std::string_view> namedFile = top.empty() ? std::nullopt : forced ? std::optional( top.front().p ) : detail::namedFileOf( syms, top );
    if( !namedFile ) { return std::nullopt; }
    const detail::Spread  spread = forced ? detail::Spread::None : detail::spreadOf( doc, blocks, *namedFile );
    const detail::EdgeSet edges  = detail::crossFileEdges( doc, blocks, *namedFile, syms );
    if( !detail::edgesCoverSpread( spread, edges.list.size() ) ) { return std::nullopt; }
    // A cut block with no cross-file edge on the page: the edges past the cut are unknown and there is no line to say so (CodeRabbit on #742).
    if( !forced && edges.floor && edges.list.empty() ) { return std::nullopt; }
    const std::string edgesLine = detail::edgesElement( edges, spread == detail::Spread::Callers );
    if( edgesLine.empty() && !edges.list.empty() ) { return std::nullopt; }   // an edge the line cannot carry ("]]>" in a path)
    const std::vector<detail::RangeRow> rows = detail::listedRows( ranked, syms );
    // A listed row the line cannot carry keeps the full page, which says it: an extent that failed its containment checks (EXTENT
    // HONESTY, extentcheck (D)) or a saved note on the symbol (notecanoncheck R1).
    if( !forced && std::ranges::any_of( rows, []( const detail::RangeRow& r ) { return r.unlineable; } ) ) { return std::nullopt; }

    const bool  sigLines = form.defSigs && !forced && rw::qclass::questionIsWhereDefined( task );
    bool        anySig   = false;
    std::string lines;
    for( const detail::RangeRow& r : rows )
    {
        if( r.p.empty() || r.l.empty() ) { continue; }
        anySig = detail::appendRangeLine( lines, r, sigLines && detail::namesASymbol( r.n, syms ) ) || anySig;
    }
    if( lines.empty() || lines.find( "]]>" ) != std::string::npos ) { return std::nullopt; }

    const std::optional<detail::TinyFace> face = detail::tinyFace( form.lookup, syms, rows );
    if( !face ) { return std::nullopt; }
    std::string out = "<ctx";
    for( const std::string_view name : face->keep )
    {
        const std::string_view v = rw::attrOf( rootOpen, name );
        if( !v.empty() ) { out.append( " " ).append( name ).append( "=\"" ).append( v ).append( "\"" ); }
    }
    out.append( " shape=\"tiny\"" ).append( face->stop );
    const std::size_t priceAt = out.size();
    out.append( ">" );
    out.append( detail::leadComment( doc, blocks, "<!-- root= " ) ).append( detail::tinyClauseOf( *face, anySig ) );
    const auto act = detail::actBlockOf( blocks, *face );
    const std::string_view actLine = act == blocks.end() ? std::string_view() : doc.substr( act->begin, act->end - act->begin );
    out.append( actLine.empty() ? std::string_view() : actline::kActClause );
    // READ-HINT: the copied act element keeps its Read= (forreadhint.h), so its clause rides with it — present-only
    out.append( actLine.find( " Read=\"" ) == std::string_view::npos ? std::string_view() : readhint::kReadHintClause );
    // total= is the full page's own <sigs total=> (read from that open tag only: attrOf scans to the end of what it is given, and the
    // rest of the page holds other total= attributes), else the ranked rows the full page lists, so shown <= total always.
    const auto sigs = std::ranges::find_if( blocks, []( const answerfirst::Block& b ) { return !b.comment && b.name == "sigs"; } );
    const std::string_view sigsOpen = sigs == blocks.end() ? std::string_view() : doc.substr( sigs->begin, doc.find( '>', sigs->begin ) - sigs->begin );
    const std::string_view pageTotal = rw::attrOf( sigsOpen, "total" );
    const std::string      total     = pageTotal.empty() ? std::to_string( ranked.size() ) : std::string( pageTotal );
    const auto shown = std::ranges::count( lines, '\n' ) + 1;   // the listed rows: kTinyRows plus the same-name rows, of total=
    out.append( "<sigs shown=\"" ).append( std::to_string( shown ) ).append( "\" total=\"" ).append( total ).append( "\"" );
    out.append( "><![CDATA[" ).append( lines ).append( "]]></sigs>" );
    out.append( actLine );
    out.append( edgesLine );
    if( !face->lookup ) { out.append( "<more" ).append( nextAttrXml( moreCall ) ).append( "/>" ); }
    out.append( "</ctx>" );
    out.insert( priceAt, rw::pricedRootAttrTokens( out.size(), rw::kBytesPerTokenDefault, 0, nullptr ) );
    return out;
}

}   // namespace rw::tinyshape
