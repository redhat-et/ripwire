#pragma once
#if !defined( RIPWIRE_MAIN_TU )
#error "verbs_forroute.h is a SECTION of src/main.cpp's translation unit - include it only from main.cpp (see the verb-family split note there)"
#endif

#include "forroute.h"      // rule E + rule R (lane P1, transcribed)
#include "forkeybody.h"    // KB1: the routed symbol's definition body rides the routed answer
#include "partialwarn.h"   // F1, the partial-answer evidence (lane W1, frozen)
#include "questionsubject.h"   // QSUBJECT (card S1): the report-only subject= on <route/>
#include "lookupstop.h"        // S4 STOP-PAGE: a routed exact where-defined / find-literal answer is a stop page

// verbs_forroute.h — RT1 (owner decision 2026-11-18): a --for question that NAMES its symbol and asks a call-graph question is
// answered by the verb that answers it, ROUTED.
//
// THE ANSWER. The routed verb's own answer (--callers / --uses / --impact, its legend compacted as the bare call's is), with
// ONE element added as the root's FIRST child, ahead of V1's <def> rows:
//   <route from="for" kind= verb= task= complete="not-proven" [warn="1" why=] [page1="1"] next="--for='…' --no-verb-route"/>
// and, when F1 found evidence the verb may be partial (warn="1"), the FIRST PAGE of the --for answer as the root's LAST child
// (<ctx …>, its own legend inside, its own next= the second page). complete= is "not-proven" on every routed answer: nothing in
// a verb's bytes can prove completeness, and an absent warn= means no evidence was found, not that there is none.
//
// WHY THIS SHAPE (results/P1_VERBROUTE_1118 Addendum, results/W1_PARTIALWARN_1118). A replace-route lost a gold group on 11 of
// 21 routed cells; route + fallback lost none, and the verb alone was enough on the cells F1 does not warn on (6 of 6 losses
// warned, 2 of 15 complete cells falsely). Carrying the page INSIDE the answer is what makes a wrong stop safe: an agent that
// trusts a warned answer still reads the ranked --for rows. Pre-registered, priced and confirmed in results/RT1_ROUTE_1118.
//
// WHEN IT FIRES. A BARE `--for=Q` (no flag that shapes the --for answer: forUnbudgetedCall is the bare call, no page asked,
// no budget, XML, single root, the default legend posture) whose text rule E names a symbol and rule R reads a kind, and whose
// verb resolves that symbol — as typed, else its last segment (P1's spelling fallback). Anything else is the --for answer,
// byte for byte; so is --no-verb-route, the opt-out the route's own next= spells. A spelled --page-bytes never routes, which
// is what keeps every page's next= (`--for='…' --page-bytes=N:K`) a page of the --for answer.
// MCP `for` routes by the same rule (RT2, below; held to the page by MR1 in MCP's limit/offset contract); an MCP client
// already holds find_referencing_symbols / uses / impact as tools of their own.
// RT2 (results/RT2_ROUTE_1118, frozen in its PREREG.md): rule E2/R2 (forroute.h: a where-used kind → --uses; a plain word
// or a `name!` / `name()` span the verb resolves), and W2 (partialwarn.h rt2Evidence): a TEXT GAP — files that name the symbol
// as a whole word and no row lists — is FOLDED into the answer as <text_only n=><tx p=FILE:LINE/>…</text_only> right after
// <route>; the first --for page rides along only on a reason a fold cannot answer (warn="1" why=<residual>). F1 alone priced
// a text gap at a whole page (~16 KB) where its rows cost ~40 B each; on RT1's confirmation set the fold kept every text-gap
// cell's gold (results/RT2_ROUTE_1118/DEV.md).
// Gate: test/forverbroutecheck.sh.
//
// RL1 (2026-11-21, results/RL1_ROUTED_PAGING_1121): A ROUTED ANSWER IS HELD TO THE PAGE, the way forpages.h counts one. Until RL1 a
// routed answer was "one call, never paged": the verb printed its own window (--uses 100 rows, --callers a 16 KB band) and a warned
// answer carried a FULL 12,000 B --for page on top of it. MEASURED: GA1 DEV ga-zod-12 printed 30,325 B (21,779 B counted as a page
// counts) against 17,735 B for the same question unrouted, and in a live session the client persisted that answer to a file and
// showed the agent a 2 KB preview. Now, with P the page size (cfg.forPageBytes, 12,000 by default):
//   * the verb's part — root, <route>, fold, <def> and its rows; comments and KB1's key group are not counted, as on a --for page —
//     must count <= P. Alone (no page carried) it is re-rendered with a row limit until it does. The cut is the verb's own window
//     (has_more="1" next_offset=K), so RT3-F1's root next= `--for=Q --offset=K` continues it, and each of THOSE windows is fitted
//     to P the same way. W2's evidence is still read from the verb's default window.
//   * the carried --for page is given what the verb's part left of P. A --for answer that fits there is carried WHOLE, as before.
//     Otherwise it is cut at S = P - (the verb's part) by forpages.h's own stop rule: its root says page="1" pages=N
//     continued=/deferred= and next= `--for=Q --page-bytes=S:2`, a page of the same --for answer (a spelled --page-bytes never
//     routes). The page is RESERVED kRoutedCarriedPageFloorBytes (or the whole answer's own size, when that is less): the verb's
//     part is windowed down to P less that reserve first, so a cut page is not shorter than the floor — except where the part of
//     the verb's answer no limit shortens (<route>, the fold, many <def> rows) leaves no room for it: rows and page then share
//     what that part leaves, half each.
//   * a verb part that cannot be cut to fit even at one row (a task text of several KB echoed in task= and next=, or <def> rows
//     that fill the page by themselves) is NOT ROUTED: the --for answer, byte for byte.
// WHY THE FLOOR AND NOT "the verb first, the page gets the rest": on ga-zod-12 the verb's 86 rows leave the page 1.7 KB, and the
// verb's rows alone name 0 of the 2 gold files where the carried page names 2 of 2 (the page is the safety net a warn="1" exists
// to deliver: RT2 measured routed rows alone complete 10 of 16 warned answers against 15 of 16 with the page). 6,000 is the
// page size pre-registered beside 12,000 (forpages.h) and the knee of BL1's sweep on GA1 DEV: page 1 names every gold file on 74 /
// 81 / 82 / 84 of 89 at 4,000 / 6,000 / 8,000 / 12,000 B. WHY NOT "do not route when it does not fit": every warned answer in a
// repository of any size carries a page near P, so that rule switches the route off exactly where RT1/RT2 measured it gaining.
// An answer that already fitted is byte-identical. Gate: test/forroutepagecheck.sh. MCP `for` gets the same seam in MCP's paging
// contract (lane MR1, mcpForVerbRoute below; test/mcpforroutepagecheck.sh).

namespace
{

// RL1: the least a carried --for page is given of the page (see the header: a dated default with its measurement, METHODOLOGY §9).
inline constexpr std::size_t kRoutedCarriedPageFloorBytes = 6000;
// QSUBJECT: the end of the route clause (compactlegend.h, the `route from=` row), after which the subject clause is defined.
inline constexpr std::string_view kRouteClauseAnchor = "; next= is the ranked lens answer, unrouted";
// RL1: how many times the verb is re-rendered with a smaller row limit before the route is given up (each step at least halves the
// excess or drops a row; 12 steps take 4,096 rows to 1).
inline constexpr int kRoutedFitTries = 12;

// The route applies to this run's --for answer at all (before reading its text).
inline bool forVerbRouteApplies( const MainDispatch& d )
{
    const rw::Config& cfg = d.cfg;
    return !cfg.forTask.empty() && !cfg.noVerbRoute && !d.multiRoot && cfg.roots.size() == 1 && cfg.pageBytesSpec.empty() && cfg.tokenBudget == 0
        && cfg.maxTokens == 0 && cfg.legendDefaulted && forPagingApplies( cfg ) && forUnbudgetedCall( cfg ) == rw::nextFlag( "--for=", cfg.forTask );
}

// One internal render: its stdout, stderr and exit code (`captured` false: no buffer could be set up, nothing ran).
struct RouteRender
{
    bool        captured = false;
    int         rc       = 0;
    std::string out, err;
};
template <class Run>
RouteRender renderRouteCaptured( Run&& run )
{
    RouteRender   r;
    StderrCapture err( true );
    StdoutCapture out( true );
    if( !out.active() )
    {
        return r;
    }
    r.rc = run();
    const std::optional<StdoutCaptured> o = out.finish();
    const std::optional<StdoutCaptured> e = err.finish();
    r.captured = capturedWhole( o );
    r.out      = o ? o->bytes : std::string();
    r.err      = e && e->restored ? e->bytes : std::string();
    return r;
}

// A MainDispatch over another Config (the same index and graph).
inline MainDispatch routeDispatch( const MainDispatch& d, const rw::Config& c )
{
    return MainDispatch{ c, d.ing, d.g, d.root, d.multiRoot, d.ws, d.fanIn, d.fanInPtr, d.qmetrics, d.ampPtr, d.cboPtr, d.testedPtr, d.lcom4Ptr,
                         d.impurePtr, d.forChurn, d.redactCounts, d.redactPtr, d.notesPtr, d.notesDegraded, nullptr, d.valueUses };
}

// The bare verb call for `kind` on `spelling`, rendered as its own run would (full dialect: compacted by the caller).
// RL1: `limit` > 0 is the verb's own --limit (its window: has_more= / next_offset=); 0 is the bare call.
// `served`: the render is the answer printed (S3 GRADE-REACH: it carries its set= grade); false for a render only read by code.
inline RouteRender renderRoutedVerb( const MainDispatch& d, rw::forroute::RouteKind kind, const std::string& spelling, int limit = 0, bool served = true )
{
    rw::Config c = d.cfg;
    c.forTask    = {};
    c.pageLimit  = limit > 0 ? limit : c.pageLimit;
    switch( kind )
    {
        case rw::forroute::RouteKind::WhoCalls:     c.callers   = spelling; break;
        case rw::forroute::RouteKind::DirectRadius: c.usesSym   = spelling; break;
        case rw::forroute::RouteKind::WhereUsed:    c.usesSym   = spelling; break;
        case rw::forroute::RouteKind::Transitive:   c.impactSym = spelling; break;
        case rw::forroute::RouteKind::WhereDefined:  c.defsSpec      = spelling; break;   // S2: the definitions page
        case rw::forroute::RouteKind::FindLiteral:   c.grep          = spelling; break;   // S2: the literal scan
        case rw::forroute::RouteKind::AffectedTests: c.affectedFiles = spelling; break;   // #934: tests reaching a changed file
        case rw::forroute::RouteKind::None:          return {};
    }
    MainDispatch vd = routeDispatch( d, c );
    vd.gradeSet     = served && d.gradeSet;   // S3 GRADE-REACH: a routed verb's answer that is served carries its set= grade
    return renderRouteCaptured( [ & ]
    {
        switch( kind )
        {
            case rw::forroute::RouteKind::WhoCalls:      return runCallHierarchy( vd ).value_or( 1 );
            case rw::forroute::RouteKind::DirectRadius:  return runUses( vd ).value_or( 1 );
            case rw::forroute::RouteKind::WhereUsed:     return runUses( vd ).value_or( 1 );
            case rw::forroute::RouteKind::Transitive:    return runImpact( vd ).value_or( 1 );
            case rw::forroute::RouteKind::WhereDefined:  return runDefs( vd ).value_or( 1 );
            case rw::forroute::RouteKind::FindLiteral:   return runGrep( vd ).value_or( 1 );
            case rw::forroute::RouteKind::AffectedTests: return runAffected( vd ).value_or( 1 );
            case rw::forroute::RouteKind::None:          break;
        }
        return 1;
    } );
}

// P1's refusal test: a non-zero exit, an empty answer, or a root that says found="0" (S2: or hits="0", a literal scan that found nothing).
inline bool routedVerbRefused( const RouteRender& r )
{
    if( !r.captured || r.rc != 0 || r.out.empty() )
    {
        return true;
    }
    const rw::CompactRootInfo root = rw::findCompactRoot( r.out );
    const std::string_view    open = std::string_view( r.out ).substr( root.openBegin, root.openEnd - root.openBegin );
    return root.tag.empty() || rw::spanHasAttr( open, "found", "\"0\"" ) || rw::spanHasAttr( open, "hits", "\"0\"" );
}

// Every whole-word line of `last` in the frozen corpus (partialwarn.h isCorpusPath), in (path, line) order.
inline std::vector<rw::partialwarn::CorpusHit> routeCorpusHits( const MainDispatch& d, std::string_view last )
{
    std::vector<rw::partialwarn::CorpusHit> hits;
    const std::string prefix = rw::sarif::rootPrefixOf( d.cfg.roots[ 0 ] );
    for( std::uint32_t f = 0; f < d.ing.files.size(); ++f )
    {
        const std::string_view rel = rw::sarif::rootRelativeUri( d.ing.files[ f ], prefix );
        if( !rw::partialwarn::isCorpusPath( rel ) )
        {
            continue;
        }
        const std::optional<std::string> text = rw::docparse::detail::readWholeFile( rw::diskPath( d.ing, f ) );
        if( text )   // an unreadable file contributes no hit: the warning reads less evidence, never invents one
        {
            rw::partialwarn::scanText( rel, *text, last, hits );
        }
    }
    std::ranges::sort( hits, []( const rw::partialwarn::CorpusHit& a, const rw::partialwarn::CorpusHit& b ) { return std::tie( a.file, a.line ) < std::tie( b.file, b.line ); } );
    return hits;
}

// W2 on the routed answer (F1 inside it); nullopt when an evidence render could not run (the caller falls back to the kind:
// P1's hybrid).
inline std::optional<rw::partialwarn::RouteEvidence> routeEvidence( const MainDispatch& d, rw::forroute::RouteKind kind, const std::string& spelling,
                                                                    const std::string& answer )
{
    const std::string last = rw::partialwarn::answerTarget( answer );
    if( last.empty() )
    {
        return std::nullopt;
    }
    const rw::RedactCounts before = d.redactCounts;   // the evidence renders are read, never printed: they count nothing
    rw::Config dc = d.cfg;
    dc.forTask    = {};
    dc.defsSpec   = spelling;
    const MainDispatch dd   = routeDispatch( d, dc );
    const RouteRender  defs = renderRouteCaptured( [ & ] { return runDefs( dd ).value_or( 1 ); } );
    rw::Config gc = d.cfg;
    gc.forTask    = {};
    gc.grep       = last;
    MainDispatch gd         = routeDispatch( d, gc );
    gd.grepEncEveryRow      = true;   // GREP-SLIM: rt2Evidence reads <enc callers_floor=> rows the slim tail leaves out
    const RouteRender  grep = renderRouteCaptured( [ & ] { return runGrep( gd ).value_or( 1 ); } );
    gc.grepIn = "any";   // RT2: the exhaustive view — every tier, and the <unindexed> section — for the fold
    MainDispatch ad            = routeDispatch( d, gc );
    ad.grepEncEveryRow         = true;
    const RouteRender  grepAny = renderRouteCaptured( [ & ] { return runGrep( ad ).value_or( 1 ); } );
    d.redactCounts = before;
    if( !defs.captured || !grep.captured || grep.rc != 0 || !grepAny.captured || grepAny.rc != 0 )
    {
        return std::nullopt;
    }
    using rw::forroute::RouteKind;
    const std::string_view verb = kind == RouteKind::WhoCalls ? "callers" : kind == RouteKind::Transitive ? "impact" : "uses";
    const std::vector<rw::partialwarn::CorpusHit> hits = routeCorpusHits( d, last );
    return rw::partialwarn::rt2Evidence( { .verb = verb, .answer = answer, .defs = defs.out, .grep = grep.out, .last = last, .hits = hits }, grepAny.out,
                                         kind == RouteKind::WhoCalls || kind == RouteKind::WhereUsed );
}

// The <text_only> fold: every text-only file up to kFoldCap, sorted by path ("" when there is none).
inline std::string foldElementXml( const rw::partialwarn::RouteEvidence& ev )
{
    if( ev.fold.empty() )
    {
        return {};
    }
    std::vector<char> esc;
    std::string       x = "<text_only n=\"" + std::to_string( ev.fold.size() ) + "\"";
    x += ev.fold.size() > rw::partialwarn::kFoldCap ? " capped=\"1\">" : ">";
    for( std::size_t i = 0; i < ev.fold.size() && i < rw::partialwarn::kFoldCap; ++i )
    {
        x += "<tx p=\"";
        x += rw::escapeXml( ev.fold[ i ].file, esc );
        x += ':' + std::to_string( ev.fold[ i ].line ) + "\"/>";
    }
    return x + "</text_only>";
}

// The <route …/> element.
inline std::string routeElementXml( const rw::Config& cfg, rw::forroute::RouteKind kind, const std::string& spelling,
                                    const std::optional<rw::partialwarn::RouteEvidence>& w, bool page1 )
{
    std::vector<char> esc;
    std::string       x = "<route from=\"for\" kind=\"";
    x += rw::forroute::kindName( kind );
    x += "\" verb=\"";
    x += rw::escapeXml( rw::nextFlag( rw::forroute::verbFlag( kind ), spelling ), esc );
    x += "\" task=\"";
    x += rw::escapeXml( cfg.forTask, esc );
    x += "\" complete=\"not-proven\"";
    // S2: a definitions page or a literal scan reads no call-edge evidence and claims none: neither warn= nor why=
    const bool callGraph = rw::forroute::isCallGraphKind( kind );
    if( callGraph && !w )   // F1 could not run: P1's hybrid — who-calls is served alone, the other kinds warn by kind
    {
        x += kind == rw::forroute::RouteKind::WhoCalls ? " why=\"unchecked\"" : " warn=\"1\" why=\"kind\"";
    }
    else if( callGraph && !w->residual.empty() )
    {
        x += " warn=\"1\" why=\"";
        x += rw::escapeXml( w->residual, esc );
        x += '"';
    }
    x += page1 ? " page1=\"1\"" : "";
    x += rw::nextAttrXml( rw::nextFlag( "--for=", cfg.forTask ) + " --no-verb-route" + forGradeNextFlag( cfg ) + forSubjectNextFlag( cfg ) );   // a spelled --answer-grade= rides it
    x += "/>";
    return x;
}

// The first row block of an answer-first --for document when it is a <callers by="subject"> block whose own counts prove it
// whole: shown= equals total=, capped="0", d2_capped absent or "0". nullopt otherwise.
struct LeadBlock
{
    std::size_t      index = 0;
    std::string_view block;
};
inline std::optional<LeadBlock> leadingProvenCallers( std::string_view doc )
{
    const std::optional<rw::forpages::detail::Stream> st = rw::forpages::detail::readStream( doc );
    if( !st )
    {
        return std::nullopt;
    }
    std::size_t lead = 0;
    while( lead < st->streamBlocks && st->blocks[ lead ].comment )
    {
        ++lead;
    }
    if( lead >= st->streamBlocks || st->blocks[ lead ].name != "callers" )
    {
        return std::nullopt;
    }
    const std::string_view block = doc.substr( st->blocks[ lead ].begin, st->blocks[ lead ].end - st->blocks[ lead ].begin );
    const std::string_view open  = block.substr( 0, block.find( '>' ) );
    using rw::partialwarn::detail::attrOf;
    const std::string_view d2cap = attrOf( open, "d2_capped" );
    if( attrOf( open, "by" ) != "subject" || attrOf( open, "shown" ) != attrOf( open, "total" ) || attrOf( open, "capped" ) != "0" || !( d2cap.empty() || d2cap == "0" ) )
    {
        return std::nullopt;
    }
    return LeadBlock{ lead, block };
}

// KB1: the stream block the early page ends at — the key-body group's <bodies> when it sits directly behind block `lead` (its legend
// comment glued in front of it), else `lead` itself.
inline std::size_t keyGroupEndBlock( std::string_view doc, std::size_t lead )
{
    const std::optional<rw::forpages::detail::Stream> st = rw::forpages::detail::readStream( doc );
    if( !st || st->keyEnd <= st->keyBegin || st->keyBegin != st->blocks[ lead ].end )
    {
        return lead;
    }
    const auto at = std::ranges::find_if( st->blocks, [ & ]( const rw::answerfirst::Block& b ) { return b.end == st->keyEnd; } );
    return at == st->blocks.end() ? lead : std::size_t( at - st->blocks.begin() );
}

// RT2 ES (results/RT2_ROUTE_1118/PREREG.md §ES; owner-approved 2026-11-18): the default page 1 of an unrouted --for answer ENDS
// EARLY when its first block is AF4 T-B's <callers by="subject" of=S> and that block PROVES itself complete: shown= equals total=,
// capped="0", d2_capped absent or "0", and W2 (rt2Evidence, the block's own rows read as a --callers answer) finds neither a
// residual reason nor a text-only file. Anything short of that is today's page. A spelled --page-bytes never ends early, which
// is what the early page's next= (the full page 1) relies on. Gate: test/forverbroutecheck.sh (ES arms).
std::optional<std::string> forEarlyStopPage( const MainDispatch& d, const std::string& doc )
{
    const rw::Config& cfg = d.cfg;
    if( cfg.forTask.empty() || d.multiRoot || cfg.roots.size() != 1 || !cfg.pageBytesSpec.empty() || cfg.forPage != 1 || cfg.tokenBudget != 0
        || cfg.maxTokens != 0 || !cfg.legendDefaulted || !forPagingApplies( cfg ) )
    {
        return std::nullopt;
    }
    const std::optional<LeadBlock> lead = leadingProvenCallers( doc );
    if( !lead )
    {
        return std::nullopt;
    }
    const std::string_view block = lead->block;
    const std::string_view open  = block.substr( 0, block.find( '>' ) );
    using rw::partialwarn::detail::attrOf;
    const std::string subject( attrOf( open, "of" ) );
    const RouteRender verb = subject.empty() ? RouteRender{} : renderRoutedVerb( d, rw::forroute::RouteKind::WhoCalls, subject, 0, /*served=*/false );
    if( routedVerbRefused( verb ) )
    {
        return std::nullopt;
    }
    // the block's rows, read as a --callers answer: plus the verb's own <def> rows (V1), which name the definition's and tied
    // declarations' files — the block prints none, and a header prototype must not read as a text-only file
    std::string answer( block.substr( 0, block.rfind( "</" ) ) );
    for( const std::string_view def : rw::partialwarn::detail::tagSpans( rw::partialwarn::detail::stripComments( verb.out ), "<def " ) )
    {
        answer += "<def " + std::string( def ) + ">";
    }
    answer += "</callers>";
    const std::optional<rw::partialwarn::RouteEvidence> ev = routeEvidence( d, rw::forroute::RouteKind::WhoCalls, subject, answer );
    if( !ev || !ev->residual.empty() || !ev->fold.empty() )
    {
        return std::nullopt;
    }
    // the block's own clause, and the window-aware hand-off's beside it when the block carries windows= (verbs_for.h header rule)
    const std::string_view windowClause = attrOf( open, "windows" ) == "1" ? rw::kForCompactWindowHandoffLegend : std::string_view{};
    const std::string legend = "<!-- ripwire for schema=ripwire.for/v1 (page 1, early): task= the query, at= this commit"
                             + std::string( rw::kForCompactSubjectCallerHopLegend ) + std::string( windowClause ) + " -->";
    const std::string call = forUnbudgetedCall( cfg ) + forGradeNextFlag( cfg ) + forSubjectNextFlag( cfg );
    return rw::forpages::earlyFirstPage( doc, { .pageBytes = cfg.forPageBytes, .page = 1, .call = call }, keyGroupEndBlock( doc, lead->index ), legend );
}

// S2: a Python override its base classes reach through self or cls (forselfhook.h) has callers no call-graph verb lists: --callers on
// it answers count="0" and at best a text-only line, while the --for page names each base-class site in <selfhooks> (forselfhookcheck:
// 24 of 30 hook sites were named only there). The count-only (held) form decides it; non-family languages return before any index work.
// It reads the evidence, not the element's switch: RIPWIRE_NO_SELF_HOOK=1 drops the element from the page and moves no route. On such a
// subject S2 takes no route of its own: the question routes as rule E did before S2 (a backticked "Who calls `post_message`? (all direct
// callers)" keeps --callers: the 105 lookups' S1T:textual-07), and an unbackticked one is served the --for page.
inline bool subjectReachedThroughSelf( const MainDispatch& d, std::string_view sym )
{
    if( sym.empty() )
    {
        return false;
    }
    std::vector<rw::NodeId> defs = rw::resolveAllByNameQualified( d.ing, sym );
    if( defs.empty() && rw::forroute::lastSegment( sym ) != sym )
    {
        defs = rw::resolveAllByNameQualified( d.ing, rw::forroute::lastSegment( sym ) );
    }
    return !defs.empty() && !rw::renderForSelfHooks( rw::SelfHookInputs{ d.ing, d.g, {}, d.cfg.forTask }, defs, /*held=*/true ).empty();
}

// #934: first path-shaped span in `task` that names a file in the current index (root-relative URI).
// Single pass over `d.ing.files` using a candidate rank map so source-order preference stays O(F + C).
inline std::string findIndexedFilePath( const MainDispatch& d, std::string_view task )
{
    if( d.cfg.roots.empty() )
    {
        return {};
    }
    const std::vector<std::string> candidates = rw::forroute::extractFilePaths( task );
    if( candidates.empty() )
    {
        return {};
    }
    std::unordered_map<std::string_view, std::size_t> rank;
    rank.reserve( candidates.size() );
    for( std::size_t i = 0; i < candidates.size(); ++i )
    {
        rank.emplace( candidates[ i ], i );
    }
    const std::string prefix = rw::sarif::rootPrefixOf( d.cfg.roots[ 0 ] );
    std::size_t       best   = candidates.size();
    for( const std::string& file : d.ing.files )
    {
        const std::string_view uri = rw::sarif::rootRelativeUri( file, prefix );
        if( const auto it = rank.find( uri ); it != rank.end() && it->second < best )
        {
            best = it->second;
            if( best == 0 )
            {
                break;
            }
        }
    }
    return best < candidates.size() ? candidates[ best ] : std::string{};
}

// #934: route "If I change FILE, which tests should I run?" to --affected=FILE when FILE is in the index.
inline rw::forroute::RouteDecision affectedTestsRouteFor( const MainDispatch& d )
{
    if( !rw::forroute::asksAffectedTests( d.cfg.forTask ) )
    {
        return {};
    }
    std::string path = findIndexedFilePath( d, d.cfg.forTask );
    return path.empty() ? rw::forroute::RouteDecision{} : rw::forroute::RouteDecision{ rw::forroute::RouteKind::AffectedTests, std::move( path ) };
}

// THE ROUTE'S DECISION for this run's question: card S2 (--qsubject=on, the default) reads QSUBJECT's subject (questionsubject.h
// routeSubjectOf, forroute.h decideWithSubject); report and off read rule E, byte for byte as before S2. `subjectRead`:
// the decision routed on the subject (the routed answer's subject clause says the route read it).
inline rw::forroute::RouteDecision routeDecisionFor( const MainDispatch& d, bool* subjectRead = nullptr )
{
    rw::forroute::RouteDecision rd;
    if( !rw::qsubject::subjectRouteOn( d.cfg.qsubjectSpec ) )
    {
        rd = rw::forroute::decide( d.cfg.forTask );
    }
    else
    {
        const rw::forroute::QuestionSubject s = rw::qsubject::routeSubjectOf( d.ing, d.cfg.forTask );
        rd                                    = rw::forroute::decideWithSubject( d.cfg.forTask, s );
        if( rw::forroute::isCallGraphKind( rd.kind ) && subjectReachedThroughSelf( d, rd.sym ) )
        {
            rd = rw::forroute::decide( d.cfg.forTask );   // rule E, as before S2: unrouted (the --for page and its <selfhooks>) unless the question backticked it
        }
        else if( subjectRead != nullptr )
        {
            *subjectRead = !rd.sym.empty() && ( rd.sym == s.symbol || rd.sym == s.literal );
        }
    }
    return rd.kind == rw::forroute::RouteKind::None ? affectedTestsRouteFor( d ) : rd;
}

// The route decided and the verb answered: what runForVerbRoute (CLI) and mcpForVerbRoute (MCP `for`) both assemble from.
struct RoutedAnswer
{
    rw::forroute::RouteDecision                     rd;
    bool                                            subjectRead = false;   // S2: rd was chosen on the question's subject
    std::string                                     spelling;
    RouteRender                                     verb;
    std::optional<rw::partialwarn::RouteEvidence>   w;
    bool                                            wantPage = false;   // a residual reason (or no evidence run on a non-who-calls kind)
};

// Rule E2 + R2 on d.cfg.forTask, the verb (as typed, else its last segment: P1's spelling fallback) and W2. nullopt: not
// routed — no kind, no symbol, or neither spelling resolves (the caller serves its unrouted answer).
inline std::optional<RoutedAnswer> routeQuestion( const MainDispatch& d )
{
    RoutedAnswer ra;
    ra.rd = routeDecisionFor( d, &ra.subjectRead );
    if( ra.rd.kind == rw::forroute::RouteKind::None )
    {
        return std::nullopt;
    }
    ra.spelling = ra.rd.sym;
    ra.verb     = renderRoutedVerb( d, ra.rd.kind, ra.spelling );
    // P1's spelling fallback is a NAME's (a qualified symbol's last segment); a quoted literal or file path is taken whole,
    // never answered by its tail ("socket.refused" is not "refused"; "src/a.py" is not "py").
    if( routedVerbRefused( ra.verb ) && ra.rd.kind != rw::forroute::RouteKind::FindLiteral
        && ra.rd.kind != rw::forroute::RouteKind::AffectedTests && rw::forroute::lastSegment( ra.rd.sym ) != ra.rd.sym )
    {
        ra.spelling = std::string( rw::forroute::lastSegment( ra.rd.sym ) );
        ra.verb     = renderRoutedVerb( d, ra.rd.kind, ra.spelling );
    }
    if( routedVerbRefused( ra.verb ) )
    {
        return std::nullopt;   // the verb's notices are dropped with its answer
    }
    if( !rw::forroute::isCallGraphKind( ra.rd.kind ) )
    {
        return ra;   // S2: a definitions page or a literal scan is served alone — no call-edge evidence, no carried page
    }
    ra.w        = routeEvidence( d, ra.rd.kind, ra.spelling, ra.verb.out );
    ra.wantPage = ra.w ? !ra.w->residual.empty() : ra.rd.kind != rw::forroute::RouteKind::WhoCalls;
    return ra;
}

// KB1: remove a --for page's key-body group (its legend comment and <bodies of="key">), when it has one.
inline void dropKeyGroup( std::string& page )
{
    std::size_t keyBegin = 0, keyEnd = 0;
    if( const std::optional<rw::forpages::detail::Stream> st = rw::forpages::detail::readStream( page ) )
    {
        keyBegin = st->keyBegin;
        keyEnd   = st->keyEnd;
    }
    page.erase( keyBegin, keyEnd - keyBegin );
}

// RT3-F1: a WINDOWED verb answer (its root says has_more="1" next_offset=K) continues ITSELF: the routed root's next= becomes
// `--for=Q --offset=K`, the call that routes the same question to the verb's window at K (runForVerbRoute). An unwindowed
// root keeps the verb's own next=, byte for byte.
inline void continueRootNext( std::string& doc, const rw::Config& cfg )
{
    const rw::CompactRootInfo root = rw::findCompactRoot( doc );
    if( root.tag.empty() )
    {
        return;
    }
    const std::string_view open = std::string_view( doc ).substr( root.openBegin, root.openEnd - root.openBegin );
    const std::string_view k    = rw::partialwarn::detail::attrOf( open, "next_offset" );
    if( rw::partialwarn::detail::attrOf( open, "has_more" ) != "1" || k.empty() )
    {
        return;
    }
    const std::string next = rw::nextAttrXml( rw::nextFlag( "--for=", cfg.forTask ) + " --offset=" + std::string( k ) + forSubjectNextFlag( cfg ) );
    const std::size_t at   = open.find( " next=\"" );
    if( at == std::string_view::npos )
    {
        doc.insert( root.openEnd - ( open.ends_with( "/>" ) ? 2 : 1 ), next );
        return;
    }
    const std::size_t close = open.find( '"', at + 7 );
    doc.replace( root.openBegin + at, close + 1 - at, next );
}

// RT3-F1: `--for=Q --offset=K` on a question that routes, and otherwise the bare call: the offset K, else 0.
inline int routeContinueOffset( const MainDispatch& d )
{
    if( d.cfg.pageOffset <= 0 || d.cfg.pageLimit > 0 )
    {
        return 0;
    }
    rw::Config bare = d.cfg;
    bare.pageOffset = 0;
    return forVerbRouteApplies( routeDispatch( d, bare ) ) ? d.cfg.pageOffset : 0;
}

// RL1: what a routed document counts toward the page, the way forpages.h counts a --for page: every byte from the root's open tag
// on that is not a comment (the legends) and not KB1's key-body group; and how its window's rows are spread (the root's children
// that are neither <route>, the fold, a <def>, the key group nor a comment), which the fit below scales the limit by.
struct RoutedCount
{
    std::size_t stream = 0, rows = 0, rowBytes = 0;
};
// ANSWER-GRADE: the bytes of the spelled ` --answer-grade=V` that routeElementXml appended to a <route> element's next= (its last
// flag, forGradeNextFlag). They are not counted: the grade is report-only, so a spelled flag never changes the row window a routed
// answer fits to, nor whether it routes (CodeRabbit #954). Only that suffix: the same text inside the --for= task is the task's own
// bytes and stays counted (CodeRabbit #968).
inline std::size_t routeGradeFlagBytes( std::string_view open )
{
    constexpr std::string_view kNext = " next=\"";
    const std::size_t          next  = open.find( kNext );
    const std::size_t          close = next == std::string_view::npos ? next : open.find( '"', next + kNext.size() );
    if( close == std::string_view::npos )
    {
        return 0;
    }
    const std::string_view value = open.substr( next + kNext.size(), close - next - kNext.size() );
    for( const std::string_view flag : { std::string_view( " --answer-grade=on" ), std::string_view( " --answer-grade=off" ) } )
    {
        if( value.ends_with( flag ) )
        {
            return flag.size();
        }
    }
    return 0;
}
// ANSWER-GRADE x S3 GRADE-REACH: the bytes of the verb root's grade run (answergrade.h gradeAttrs: ` set="V"`, then ` why="..."` and
// ` unproven="N"` when they ride, adjacent). Not counted, as routeGradeFlagBytes is not: the grade is report-only, so --answer-grade=on
// never moves the row window a routed answer fits to, nor the room left for its carried page (answergradecheck A11d).
inline std::size_t rootGradeAttrBytes( std::string_view rootOpen )
{
    std::size_t at = rootOpen.find( " set=\"" );
    if( at == std::string_view::npos )
    {
        return 0;
    }
    std::size_t bytes = 0;
    for( const std::string_view attr : { std::string_view( " set=\"" ), std::string_view( " why=\"" ), std::string_view( " unproven=\"" ) } )
    {
        const std::size_t close = rootOpen.substr( at ).starts_with( attr ) ? rootOpen.find( '"', at + attr.size() ) : std::string_view::npos;
        if( close == std::string_view::npos )
        {
            break;
        }
        bytes += close + 1 - at;
        at = close + 1;
    }
    return bytes;
}
inline RoutedCount routedCount( std::string_view doc )
{
    while( !doc.empty() && doc.back() == '\n' )
    {
        doc.remove_suffix( 1 );
    }
    const rw::CompactRootInfo root    = rw::findCompactRoot( doc );
    const std::size_t         closeAt = doc.rfind( "</" );
    if( root.tag.empty() || closeAt == std::string_view::npos || closeAt < root.openEnd )
    {
        return { doc.size(), 0, 0 };
    }
    RoutedCount c{ doc.size() - root.openBegin - rootGradeAttrBytes( doc.substr( root.openBegin, root.openEnd - root.openBegin ) ), 0, 0 };
    for( const rw::answerfirst::Block& b : rw::answerfirst::topLevelBlocks( doc, root.openEnd, closeAt ) )
    {
        const std::string_view open = doc.substr( b.begin, doc.find( '>', b.begin ) + 1 - b.begin );
        if( b.comment || ( b.name == "bodies" && open.find( " of=\"key\"" ) != std::string_view::npos ) )
        {
            c.stream -= b.end - b.begin;
        }
        else if( b.name == "route" )
        {
            c.stream -= routeGradeFlagBytes( open );
        }
        else if( b.name != "route" && b.name != "text_only" && b.name != "def" )
        {
            ++c.rows;
            c.rowBytes += b.end - b.begin;
        }
    }
    if( root.tag == "affected" )
    {
        const std::string_view rootOpen = doc.substr( root.openBegin, root.openEnd - root.openBegin );
        const std::string_view shown    = rw::partialwarn::detail::attrOf( rootOpen, "shown" );
        const std::string_view countStr = shown.empty() ? rw::partialwarn::detail::attrOf( rootOpen, "tests" ) : shown;
        std::size_t            logical  = 0;
        bool                   ok       = !countStr.empty();
        for( const char ch : countStr )
        {
            if( ch < '0' || ch > '9' ) { ok = false; break; }
            logical = logical * 10 + std::size_t( ch - '0' );
        }
        if( ok && logical > c.rows )
        {
            c.rows = logical;
        }
    }
    return c;
}

// S4 STOP-PAGE's route rule (assembleRoutedHead). A routed where-defined answer is a stop page only when the question asks for the
// definition alone (DEFS-ROUTE-NOSTOP, owner 12-04; REV-071 F2: forroute.h asksDefinitionOnly, a positive one-part test): "Nothing more
// to find" is true of "every definition of X", not of "`X` defined, and is it exported?", "Is `X` exported, and where is it defined?" or
// "… defined? Does it handle …". A question the shared guard reads as multi-part (forroute.h multiPartQuestion; REV-071 F1) is never a
// stop page on any route: the route answers one of its parts. RIPWIRE_LOOKUP_WIDEN=0: the earlier rule, byte for byte.
[[nodiscard]] inline bool routedStopPage( std::string_view task, const RoutedAnswer& ra )
{
    using rw::forroute::RouteKind;
    const std::string lq    = rw::routeLower( task );
    const bool        widen = rw::lookupwiden::lookupWidenOn();
    if( widen && rw::forroute::multiPartQuestion( lq ) )
    {
        return false;
    }
    switch( ra.rd.kind )
    {
    case RouteKind::WhereDefined:
        return !widen || rw::forroute::asksDefinitionOnly( lq );
    case RouteKind::FindLiteral:
        return true;
    case RouteKind::Transitive:
        return !ra.wantPage;
    default:
        return false;
    }
}

// The routed document WITHOUT a carried page: the verb's answer with <route> (page1="1" when a page will be carried) and the fold
// as the root's first children, KB1's key bodies after the verb's rows, compacted as the bare call is. `keyMoved`: a key group was
// placed, so a carried page gives its own up (appendCarriedPage).
inline std::string assembleRoutedHead( const MainDispatch& d, RoutedAnswer& ra, bool page1, bool& keyMoved )
{
    std::string doc = std::move( ra.verb.out );
    continueRootNext( doc, d.cfg );
    // S4 STOP-PAGE (lookupstop.h): a routed where-defined or find-literal answer is served alone, so an exact one is a stop page — on the
    // verb's own root, before <route> (whose next= stays: the unrouted page, if the route read the question wrong) and the compact
    // dialect, which then defines what is left. Routed who-calls is report-only (STAGE0 §1.4): it keeps its page.
    // EXPLORATORY-STOP: a routed transitive question (--impact) is served alone too, so its proven coverage rides the same way — unless
    // the route itself says more is to be found (ra.wantPage: a residual reason, warn="1" why=, and a carried page; CodeRabbit #984).
    // DEFS-ROUTE-NOSTOP + MULTI-PART (REV-071 F1, F2): routedStopPage.
    if( routedStopPage( d.cfg.forTask, ra ) )
    {
        (void)rw::lookupstop::applyStopPage( doc, { d.cfg.lookupStopSpec, d.cfg.exploratoryStopSpec } );
    }
    rw::lookupstop::carryExploratorySwitch( doc, d.cfg.exploratoryStopSpec );   // I6: a spelled --exploratory-stop= rides a routed impact's next=
    const rw::CompactRootInfo root = rw::findCompactRoot( doc );
    doc.insert( root.openEnd, routeElementXml( d.cfg, ra.rd.kind, ra.spelling, ra.w, page1 ) + ( ra.w ? foldElementXml( *ra.w ) : std::string() ) );
    // KB1 (forkeybody.h): the routed symbol's definition body (and a second named symbol's) after the verb's rows, before a carried page.
    // A carried --for page carries its own key group (the same spans, the same printer); it moves up here, so the answer holds it once.
    keyMoved = false;
    if( rw::keybody::keyBodyOn() && rw::forroute::isCallGraphKind( ra.rd.kind ) )   // S2: a where-defined answer is the location, a literal's is its lines
    {
        const std::string_view          keyRoot = d.ing.realPaths.empty() && d.cfg.roots.size() == 1 ? d.cfg.roots[0] : std::string_view();
        const rw::keybody::KeyBodies    kb      = rw::keybody::keyBodies( d.ing, d.cfg.forTask, ra.spelling, keyRoot, d.redactPtr );
        doc.insert( doc.rfind( "</" ), kb.xml );
        keyMoved = !kb.xml.empty();
    }
    (void)rw::applyCompactDialect( doc, ::compactLegendHint( d.cfg, doc ) );   // the bare call's dialect: main.cpp's layer skips --for
    return doc;
}

// `page` (a ranked --for answer) as the routed root's last child, its key group dropped when the head holds it.
inline void appendCarriedPage( std::string& doc, std::string_view page, bool keyMoved )
{
    while( !page.empty() && page.back() == '\n' )
    {
        page.remove_suffix( 1 );
    }
    std::string carried( page );
    if( keyMoved )
    {
        dropKeyGroup( carried );
    }
    if( !carried.empty() )
    {
        doc.insert( doc.rfind( "</" ), carried );
    }
}

// RL1: the next row limit to try for a document that counts `c` against `room`: the limit scaled by the share of the row bytes
// that fit, and always at least one row fewer. 0: nothing smaller is left to try.
inline int routedNextLimit( const RoutedCount& c, std::size_t room, int limit )
{
    const std::size_t have  = limit > 0 ? std::size_t( limit ) : c.rows;
    const std::size_t fixed = c.stream - c.rowBytes;
    if( have <= 1 || c.rowBytes == 0 )
    {
        return 0;
    }
    const std::size_t fit = room > fixed ? have * ( room - fixed ) / c.rowBytes : 0;
    return int( std::clamp<std::size_t>( fit, 1, have - 1 ) );
}

// RL1: `doc` (assembled by `assemble` from `verb`) fitted to `room` counted bytes by re-rendering the verb with a smaller row limit.
// False: it does not fit even at one row, or a limited render was refused — the caller does not route.
template <class Render, class Assemble>
bool fitRoutedVerb( std::string& doc, std::size_t room, Render&& render, Assemble&& assemble )
{
    int limit = 0;
    for( int tries = 0; tries < kRoutedFitTries; ++tries )
    {
        const RoutedCount c = routedCount( doc );
        if( c.stream <= room )
        {
            return true;
        }
        limit = routedNextLimit( c, room, limit );
        if( limit == 0 )
        {
            return false;
        }
        RouteRender v = render( limit );
        if( routedVerbRefused( v ) )
        {
            return false;
        }
        doc = assemble( v );
    }
    return routedCount( doc ).stream <= room;
}

// RT3-F1: the routed verb's window at `offset` — <route> (its verb= spells the offset) and the verb's rows, compacted as the
// bare call is. No evidence, fold, key body or carried page: those belong to the first window. nullopt: the question does not
// route, or the verb refuses both spellings (the caller serves the --for file page, as before).
inline std::optional<std::string> routedContinuation( const MainDispatch& d, int offset, RouteRender& verbOut )
{
    const rw::forroute::RouteDecision rd = routeDecisionFor( d );
    if( rd.kind == rw::forroute::RouteKind::None )
    {
        return std::nullopt;
    }
    std::string spelling = rd.sym;
    verbOut = renderRoutedVerb( d, rd.kind, spelling );   // d.cfg carries --offset into the verb's own window
    if( routedVerbRefused( verbOut ) && rd.kind != rw::forroute::RouteKind::FindLiteral
        && rd.kind != rw::forroute::RouteKind::AffectedTests && rw::forroute::lastSegment( rd.sym ) != rd.sym )   // a literal or file path: whole, as above
    {
        spelling = std::string( rw::forroute::lastSegment( rd.sym ) );
        verbOut  = renderRoutedVerb( d, rd.kind, spelling );
    }
    if( routedVerbRefused( verbOut ) )
    {
        return std::nullopt;
    }
    const auto assemble = [ & ]( RouteRender& v )
    {
        std::string doc = std::move( v.out );
        continueRootNext( doc, d.cfg );
        const rw::CompactRootInfo root = rw::findCompactRoot( doc );
        std::string route = routeElementXml( d.cfg, rd.kind, spelling, rw::partialwarn::RouteEvidence{}, false );
        route.insert( route.find( '"', route.find( " verb=\"" ) + 7 ), " --offset=" + std::to_string( offset ) );   // verb= spells the window
        doc.insert( root.openEnd, route );
        (void)rw::applyCompactDialect( doc, ::compactLegendHint( d.cfg, doc ) );
        v.out.clear();
        return doc;
    };
    std::string doc = assemble( verbOut );
    // RL1: a continuation window is held to the page too (forPagingApplies: the CLI's and MCP's dispatch alike). A window that cannot be
    // cut to fit is served as the verb windows it — it is the only call that reaches these rows.
    if( forPagingApplies( d.cfg ) )
    {
        std::string fitted = doc;
        RouteRender last;
        const bool  fits = fitRoutedVerb( fitted, d.cfg.forPageBytes, [ & ]( int limit ) { return renderRoutedVerb( d, rd.kind, spelling, limit ); },
                                          [ & ]( RouteRender& v ) { last = v; return assemble( v ); } );
        if( fits && fitted != doc )
        {
            doc         = std::move( fitted );
            verbOut.rc  = last.rc;
            verbOut.err = std::move( last.err );
        }
    }
    return doc;
}

// RL1: what a carried --for page rendered at the default size needs of the page. An answer served WHOLE needs what the pager
// counts of it (forpages.h: from byte 0 to the end of its row stream, the key group free); a page that was cut, or could not be
// rendered, needs all of it (`pageBytes`); a whole answer the pager does not read is counted byte for byte.
inline std::size_t carriedPageNeed( const RouteRender& page, std::size_t pageBytes )
{
    const rw::CompactRootInfo root = rw::findCompactRoot( page.out );
    if( !page.captured || page.rc != 0 || root.tag != "ctx" )
    {
        return pageBytes;
    }
    if( !rw::forpages::detail::rootAttr( std::string_view( page.out ).substr( root.openBegin, root.openEnd - root.openBegin ), "pages" ).empty() )
    {
        return pageBytes;
    }
    const std::optional<rw::forpages::detail::Stream> st = rw::forpages::detail::readStream( page.out );
    return st ? st->cuts.back().at - st->cuts.back().free : page.out.size();
}

// RL1: the routed document without its carried page (assembleRoutedHead), and whether KB1's key group was placed in it.
struct RoutedHead
{
    std::string                 doc;
    bool                        keyMoved = false;
    rw::qsubject::SubjectReport subject;          // QSUBJECT (report-only): what <route/> reports the question asks about (routeSubjectInto)
    std::size_t                 pageBytes = 0;    // the page the counted stream must still fit with it (--page-bytes)
};

// RL1: the head windowed down to `room` counted bytes (fitRoutedVerb). ra.verb becomes the render served: its stderr and exit
// code are the ones written; assembleRoutedHead consumes its stdout only.
inline bool fitRoutedHead( const MainDispatch& d, RoutedAnswer& ra, RoutedHead& h, std::size_t room )
{
    return fitRoutedVerb( h.doc, room, [ & ]( int limit ) { return renderRoutedVerb( d, ra.rd.kind, ra.spelling, limit ); }, [ & ]( RouteRender& v )
    {
        ra.verb = std::move( v );
        return assembleRoutedHead( d, ra, ra.wantPage, h.keyMoved );
    } );
}

// The --for answer as a SPELLED page of `bytes` serves it: a spelled page never ends early (ES is page 1 of an UNROUTED answer),
// and its next= is page 2 at that size.
inline RouteRender renderCarriedPage( const MainDispatch& d, std::size_t bytes )
{
    const std::string spec = std::to_string( bytes );
    rw::Config pc    = d.cfg;
    pc.pageBytesSpec = spec;
    pc.forPageBytes  = bytes;
    pc.bodiesSpec    = rw::bodyptr::kBodiesInline;   // NB1: a routed answer keeps its bodies (forbodyptr.h) — RL1 fits this page with them in
    const MainDispatch pd = routeDispatch( d, pc );
    return renderRouteCaptured( [ & ] { return runForLens( pd ).value_or( 1 ); } );
}

// RL1: what of the page is kept for a carried page that needs `need`: the floor, or the answer's own need when that is less; and
// where the part of `head` no limit shortens (root, <route>, the fold, the <def> rows) leaves no room for that beside one row,
// half of what that part leaves — rows and page share it.
inline std::size_t carriedPageReserve( const MainDispatch& d, std::string_view head, std::size_t need )
{
    const std::size_t pageBytes = d.cfg.forPageBytes;
    const RoutedCount natural   = routedCount( head );
    const std::size_t fixed     = natural.stream - natural.rowBytes;
    const std::size_t oneRow    = ( natural.rows > 0 ? natural.rowBytes / natural.rows : 0 ) + d.cfg.forTask.size() + 128;   // + a window's root attributes and next=
    const std::size_t reserve   = std::min( need, std::min( kRoutedCarriedPageFloorBytes, pageBytes ) );
    return fixed + oneRow + reserve > pageBytes && fixed < pageBytes ? std::min( reserve, ( pageBytes - fixed ) / 2 ) : reserve;
}

// RL1: the page a warned routed answer carries, the head windowed first to leave it its reserve. The page is rendered at the
// default size: a --for answer that came back WHOLE and fits what the head left is carried as it is — so an answer that fitted
// is assembled exactly as before RL1 — and anything else is re-cut at what is left. nullopt: the head cannot leave the page
// its reserve, or leaves it nothing (a spelled size of 0 would be the WHOLE answer) — the caller does not route.
inline std::optional<RouteRender> carryRoutedPage( const MainDispatch& d, RoutedAnswer& ra, RoutedHead& h )
{
    const std::size_t pageBytes = d.cfg.forPageBytes;
    RouteRender       page      = renderCarriedPage( d, pageBytes );
    const std::size_t need      = carriedPageNeed( page, pageBytes );
    if( !fitRoutedHead( d, ra, h, pageBytes - carriedPageReserve( d, h.doc, need ) ) )
    {
        return std::nullopt;
    }
    const std::size_t left = pageBytes - routedCount( h.doc ).stream;
    if( need <= left )
    {
        return page;
    }
    return left == 0 ? std::nullopt : std::optional<RouteRender>( renderCarriedPage( d, left ) );
}

// QSUBJECT (questionsubject.h, card S1): the question's subject, read for <route/> (empty off, past page 1, or when nothing bound).
// The carried page keeps its own (it is the --no-verb-route answer byte for byte: forverbroutecheck (4)), so a routed answer that
// carries one states the subject on both. `subjectRead` (card S2): the route was chosen on it, and the clause says so.
inline rw::qsubject::SubjectReport routeSubjectFor( const MainDispatch& d, bool subjectRead = false )
{
    const bool on = d.cfg.forPage == 1 && rw::qsubject::questionSubjectOn( d.cfg.qsubjectSpec );
    return on ? rw::qsubject::subjectReportFor( d.ing, d.cfg.forTask, true, subjectRead ) : rw::qsubject::SubjectReport{};
}

// QSUBJECT: the head's subject on its <route/> element, defined after the route clause of the head's legend (the 1 KiB core legend
// points to it). The route was chosen, and the head and page fitted, without it: it is added last, and only when the counted stream
// still fits the page.
inline void routeSubjectInto( RoutedHead& h )
{
    std::string&      doc   = h.doc;
    const std::size_t route = doc.find( "<route " );
    const std::size_t close = route == std::string::npos ? route : doc.find( "/>", route );
    if( close == std::string::npos || h.subject.attrs.empty() || routedCount( doc ).stream + h.subject.attrs.size() > h.pageBytes )
    {
        return;
    }
    doc.insert( close, h.subject.attrs );
    if( doc.find( kRouteClauseAnchor ) != std::string::npos )
    {
        rw::spliceClauseAfter( doc, kRouteClauseAnchor, h.subject.clause );
    }
}

// Write the routed answer: the head, `page` as its last child when it rendered as a --for answer (else the route stops claiming
// one: page1= is dropped), then the stderr of what was served. Returns the verb's exit code.
inline int writeRouted( const RoutedAnswer& ra, RoutedHead& h, const RouteRender* page )
{
    const bool hasPage = page != nullptr && page->captured && page->rc == 0 && rw::findCompactRoot( page->out ).tag == "ctx";
    if( hasPage )
    {
        appendCarriedPage( h.doc, page->out, h.keyMoved );
    }
    else if( const std::size_t at = h.doc.find( " page1=\"1\"" ); ra.wantPage && at != std::string::npos && at < h.doc.find( "/>", h.doc.find( "<route " ) ) )
    {
        h.doc.erase( at, std::string_view( " page1=\"1\"" ).size() );
    }
    routeSubjectInto( h );
    std::fwrite( h.doc.data(), 1, h.doc.size(), stdout );
    std::fwrite( ra.verb.err.data(), 1, ra.verb.err.size(), stderr );
    if( hasPage )
    {
        std::fwrite( page->err.data(), 1, page->err.size(), stderr );
    }
    return ra.verb.rc;
}

std::optional<int> runForVerbRoute( const MainDispatch& d )
{
    if( const int offset = routeContinueOffset( d ); offset > 0 )
    {
        RouteRender                      verb;
        const std::optional<std::string> doc = routedContinuation( d, offset, verb );
        if( !doc )
        {
            return std::nullopt;
        }
        std::fwrite( doc->data(), 1, doc->size(), stdout );
        std::fwrite( verb.err.data(), 1, verb.err.size(), stderr );
        return verb.rc;
    }
    if( !forVerbRouteApplies( d ) )
    {
        return std::nullopt;
    }
    std::optional<RoutedAnswer> ra = routeQuestion( d );
    if( !ra )
    {
        return std::nullopt;   // the --for answer, byte for byte
    }
    // RL1: the answer is held to the page (the header). W2's evidence (ra->w) stays the one read from the verb's default window.
    RoutedHead h;
    h.doc       = assembleRoutedHead( d, *ra, ra->wantPage, h.keyMoved );
    h.subject   = routeSubjectFor( d, ra->subjectRead );
    h.pageBytes = d.cfg.forPageBytes;
    if( !ra->wantPage )
    {
        return fitRoutedHead( d, *ra, h, d.cfg.forPageBytes ) ? std::optional<int>( writeRouted( *ra, h, nullptr ) ) : std::nullopt;
    }
    const std::optional<RouteRender> page = carryRoutedPage( d, *ra, h );
    return page ? std::optional<int>( writeRouted( *ra, h, &*page ) ) : std::nullopt;   // nullopt: the --for answer, its own page 1
}

}   // namespace — verbs_forroute.h section of main.cpp

// RT2 MCP PARITY (coordinator 2026-11-19): MCP `for` routes by the SAME frozen rule. The server's warm index answers through
// the CLI's own route (routeQuestion / assembleRoutedHead above) on a dispatch built the way a bare CLI --for run builds its own —
// fan-in from the in-edge CSR and computeQMetrics, nothing git-mined — so a routed MCP payload carries the CLI routed answer's
// rows. The carried page is MCP's own `for` answer, or its file page cut to the page (MR1, mcpForVerbRoute). Declared in mcpverbs.h.
// Gate: test/mcpforroutecheck.sh.
namespace rw
{
// The dispatch a bare CLI --for run builds — fan-in from the in-edge CSR and computeQMetrics, nothing git-mined — over the
// server's warm index, handed to `use`. `offset` > 0: the run is `--for=Q --offset=K` (RT3-F1's continuation).
template <class Use>
std::optional<std::string> withMcpRouteDispatch( const IngestResult& ing, const Graph& g, const std::string& root, const std::string& task, int offset, Use&& use )
{
    Config cfg;
    cfg.roots           = { std::string_view( root ) };
    cfg.rootPath        = cfg.roots.front();
    cfg.forTask         = task;
    cfg.legendDefaulted = true;
    cfg.pageOffset      = offset;
    std::vector<std::uint32_t> fanIn( ing.symbols.size(), 0 );
    const auto* ro = g.inEdges.rowOffsets();
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        fanIn[ i ] = ro[ i + 1 ] - ro[ i ];
    }
    const QMetrics                     qmetrics = computeQMetrics( ing, g );
    const std::vector<WorkspaceRoot>   ws;
    std::vector<std::uint32_t>         forChurn;
    RedactCounts                       redactCounts;
    const MainDispatch d{ cfg, ing, g, root, false, ws, fanIn, &fanIn, qmetrics, nullptr, &qmetrics.cbo, &qmetrics.tested, &qmetrics.lcom4,
                          nullptr, forChurn, redactCounts, nullptr, nullptr, false, nullptr, true, /*pageRowCap=*/-1, /*pageRowsOut=*/nullptr,
                          /*grepEncEveryRow=*/false, /*gradeSet=*/rw::answergrade::answerGradeOn( cfg.answerGradeSpec ) };   // S3: as the CLI's dispatch
    return use( d );
}

// MR1 (owner ruling 168): the file page's FIRST row limit when MCP's whole bundle does not fit what the verb left of the page. An
// upper start, not a cut: mcpFittedFilePage scales it down by the bytes the render measured (routedNextLimit), and at the ~60 B a
// file row takes at least, 200 rows are more than a 12,000 B page holds — so the page is filled, never capped by this number.
inline constexpr int kMcpCarriedFilePageFirstLimit = 200;

// MR1: MCP's FILE PAGE (`for` limit=L offset=0) fitted to `room` counted bytes, as fitRoutedVerb fits the verb: re-rendered at the
// limit the measured bytes allow. Its root says has_more="1" next_offset=K, and `for` limit=L offset=K continues it — MCP's paging
// contract, where the CLI's carried page says --page-bytes=S:2. nullopt: not even one row fits, or the page did not render.
inline std::optional<std::string> mcpFittedFilePage( const McpRoutedPages& pages, std::size_t room )
{
    int limit = kMcpCarriedFilePageFirstLimit;
    for( int tries = 0; tries < kRoutedFitTries && limit > 0; ++tries )
    {
        std::optional<std::string> fp = pages.files( limit );
        const bool                 ok = fp && !fp->empty() && rw::findCompactRoot( *fp ).tag == "files";
        const RoutedCount          c  = ok ? routedCount( *fp ) : RoutedCount{};
        if( ok && c.stream <= room )
        {
            pages.settle( true );
            return fp;
        }
        pages.settle( false );
        limit = ok ? routedNextLimit( c, room, limit ) : 0;
    }
    return std::nullopt;
}

// MR1: the page a warned routed MCP answer carries, RL1's carryRoutedPage in MCP's contract: the head is windowed first to leave the
// page its reserve (its continuation is `for` offset=K, RT3-F1's mcpForVerbContinue); MCP's whole `for` bundle is carried when it
// fits what is left — so an answer that fitted is assembled exactly as before — else its file page cut to fit. The outer nullopt:
// the head cannot leave the page its reserve, or not one file row fits — the caller does not route. An inner nullopt: the bundle
// did not render, and the route carries no page (as before MR1).
inline std::optional<std::optional<std::string>> mcpCarryRoutedPage( const MainDispatch& d, RoutedAnswer& ra, RoutedHead& h, const McpRoutedPages& pages )
{
    const std::size_t          pageBytes = d.cfg.forPageBytes;
    std::optional<std::string> whole     = pages.whole();
    const bool                 rendered  = whole && !whole->empty();
    const std::size_t          need      = rendered ? routedCount( *whole ).stream : 0;
    if( !fitRoutedHead( d, ra, h, pageBytes - carriedPageReserve( d, h.doc, need ) ) )
    {
        pages.settle( false );
        return std::nullopt;
    }
    const std::size_t left = pageBytes - std::min( pageBytes, routedCount( h.doc ).stream );
    if( !rendered || need <= left )
    {
        pages.settle( rendered );
        return std::optional<std::string>( rendered ? std::move( whole ) : std::nullopt );
    }
    pages.settle( false );
    std::optional<std::string> fp = left > 0 ? mcpFittedFilePage( pages, left ) : std::nullopt;
    return fp ? std::optional<std::optional<std::string>>( std::move( fp ) ) : std::nullopt;
}

// MR1: A ROUTED MCP ANSWER IS HELD TO THE PAGE — RL1's seam (the header) on the MCP twin. Unchanged from RT2 where the answer already
// fitted: the verb's own answer, and MCP's whole `for` bundle when a warned route carries one. Otherwise the verb's rows are windowed
// (has_more="1" next_offset=K: `for` offset=K) and a carried bundle that does not fit what they leave becomes MCP's file page of the
// same ranking cut to fit (has_more="1" next_offset=K: `for` limit=L offset=K). An answer that cannot be held is not routed: MCP's
// `for` answer, as for any unrouted question. Gate: test/mcpforroutepagecheck.sh.
std::optional<std::string> mcpForVerbRoute( const IngestResult& ing, const Graph& g, const std::string& root, const std::string& task,
                                            const McpRoutedPages& pages )
{
    return withMcpRouteDispatch( ing, g, root, task, 0, [ & ]( const MainDispatch& d ) -> std::optional<std::string>
    {
        std::optional<RoutedAnswer> ra = routeQuestion( d );
        if( !ra )
        {
            return std::nullopt;
        }
        RoutedHead h;
        h.doc       = assembleRoutedHead( d, *ra, ra->wantPage, h.keyMoved );
        h.subject   = routeSubjectFor( d, ra->subjectRead );   // QSUBJECT: the CLI's <route/> and clause (mcpforroutecheck r1-r6)
        h.pageBytes = d.cfg.forPageBytes;
        if( !ra->wantPage )
        {
            if( !fitRoutedHead( d, *ra, h, d.cfg.forPageBytes ) )
            {
                return std::nullopt;
            }
            routeSubjectInto( h );
            return std::move( h.doc );
        }
        const std::optional<std::optional<std::string>> page = mcpCarryRoutedPage( d, *ra, h, pages );
        if( !page )
        {
            return std::nullopt;
        }
        if( *page )
        {
            appendCarriedPage( h.doc, **page, h.keyMoved );
        }
        else if( const std::size_t at = h.doc.find( " page1=\"1\"" ); at != std::string::npos && at < h.doc.find( "/>", h.doc.find( "<route " ) ) )
        {
            h.doc.erase( at, std::string_view( " page1=\"1\"" ).size() );   // the bundle did not render: the route claims no page
        }
        routeSubjectInto( h );
        return std::move( h.doc );
    } );
}

// RT3-F1: MCP `for` with offset=K (and no limit=): the routed verb's window at K, as the CLI's `--for=Q --offset=K` serves it.
std::optional<std::string> mcpForVerbContinue( const IngestResult& ing, const Graph& g, const std::string& root, const std::string& task, int offset )
{
    return withMcpRouteDispatch( ing, g, root, task, offset, [ & ]( const MainDispatch& d )
    {
        RouteRender verb;
        return routedContinuation( d, offset, verb );
    } );
}
}   // namespace rw
