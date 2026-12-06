#pragma once
// aroundpage.h — `--around=SYM`: the callers AND the callees of one symbol in one answer (AROUND-SLIM, 2026-12-06).
//
// WHY. --around rendered a whole ranked map (serialize(): the map legend, <f> groups, <c> edges of every row) around an
// undirected ego walk. On ripwire's own computeDelta that page was 8.7 KB against 10.4 KB for --callers plus --callees,
// and agents almost never asked for it: one call in the L4 sessions, beside ~760 --callers. Yet a caller list followed by
// a second call for the other direction (or a body read to see what it calls) is the paired turn stage 0 counted in 46 %
// of the L4 sessions that call --callers. This page is the two answers in one: the hop-1 rows ARE the --callers and
// --callees rows of the walked definition (callhierarchy.h callHierarchyRowsOf, the verbs' own call), each marked
// role="in" (it calls of=) or role="out" (of= calls it), with p=file:L-E so a row is readable without a second lookup.
// Measured on 43 symbols over ripwire, cpython and zulip (ORCH tmp/orch-1205/around-slim/emu.log): median 0.46 of the
// --callers + --callees bytes and 0.42 of the old --around page.
//
// The seed half (of=, depth=, fanout=, defs=, unproven_defs=, reflang=, depth_truncated=, fanout_cut=) moved here from
// serialize.h's MapAnnotations, which only --around ever filled.

#include "callhierarchy.h"   // callHierarchyRowsOf, testSymbolForwardReach (via graph.h)
#include "editcheck.h"       // rowCallSites, callSitesAttrXml: sites_at= on a caller row
#include "lexical.h"         // lexicalScanText: the file text an end line is read against
#include "memberowner.h"     // qualifiedMemberName: n="Owner.name" on a member row
#include "nextverb.h"        // nextAttrXml, nextFlag, callHierarchyPageNext
#include "serialize.h"       // escapeXml, jsonStr, countFieldIfAbove, defEndLine, lineBreaksOf, symTag, packCompose, packRoutes
#include "infra/emit.h"

#include <algorithm>
#include <iterator>
#include <ranges>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{

// ---- the seed: what the answer is centred on and the two bounds that decide what it contains ----------------------------
// M20 (capture-audit 2026-09-04): the seed name, both bounds and defs= ride the root, so a reader can tell a 1-hop answer from
// a 3-hop one and a picked definition from the only one. Held by value; nothing renders for an empty `of`.
struct AroundSeed
{
    std::string of;             // the RESOLVED seed name (of=)
    int         depth  = 0;     // hops walked in each direction (depth=)
    int         fanout = 0;     // rows kept per direction at hop 1, and per node past it (fanout=)
    std::size_t defs   = 0;     // definitions the seed NAME has; >1 means a pick was made
    // harvest B card C2: the bound that BIT, not only the bound that was SET. Both render only when non-zero.
    std::uint32_t fanoutCut      = 0;       // symbols the fanout cap dropped that are absent from the whole answer (exact)
    bool          depthTruncated = false;   // >=1 symbol one hop past the last hop walked is absent
    // Task D4: the language the seed answer ANCHORED to, and where that language came from (null on an un-anchored seed).
    const char*   reflang        = nullptr;   // langTag of the anchor (a static string — never freed, never escaped)
    const char*   reflangOrigin  = nullptr;   // anchorOriginName: explicit / context / corpus
    // #440: when a corpus tie-break moved the front, the pasteable --defs=NAME listing every definition (defs_next=).
    std::string   nextDefs;
    // H1: same-named definitions a file:name seed found and could not tie to the file it named (unproven_defs=).
    std::size_t   unprovenDefs   = 0;
};

// C2 (harvest B): the BITE pair, attribute half and legend half, kept beside each other so they cannot drift.
inline std::string seedBiteAttrs( const AroundSeed& s )
{
    std::string a = s.depthTruncated ? std::string( " depth_truncated=\"1\"" ) : std::string();
    return a += countFieldIfAbove( s.fanoutCut, 0, " fanout_cut=\"", "\"" );
}

// "" on a walk neither bound clipped — absent attributes, absent clause.
inline const char* seedBiteLegend( const AroundSeed& s, bool full ) noexcept
{
    if( !s.depthTruncated && s.fanoutCut == 0 )
    {
        return "";
    }
    return full ? "<!-- a bound BIT this walk, so raising it would return more: depth_truncated=1 means at least one symbol one hop past "
                  "depth= is absent; fanout_cut=N means N distinct symbols were dropped by the fanout= cap and appear NOWHERE here (exact, "
                  "not a floor: a neighbour another hub re-admitted is not counted). Neither attribute is emitted when its bound cut "
                  "nothing, so absent means that bound did not bind and raising it returns nothing new. The knobs are around-depth=N and "
                  "around-fanout=K. -->"
                : "<!-- a bound BIT: depth_truncated=1, a symbol one hop past depth= is absent; fanout_cut=N, N symbols the fanout= cap "
                  "dropped appear nowhere here (exact). Absent means that bound cut nothing. -->";
}

// The compact dialect's reading of one tool-wide attribute (compactlegend.h kCompactCompletenessTerms) as its own comment; this
// page is written compact, so the compact layer passes it through and never adds the reading itself.
inline std::string compactTermComment( std::string_view attr )
{
    for( const CompactCompletenessTerm& t : kCompactCompletenessTerms )
    {
        if( t.attr == attr )
        {
            return "<!-- " + std::string( t.reading ) + " -->";
        }
    }
    return std::string();
}

// The seed's own legend clauses, present-only: defs=, reflang=, the bite pair and unproven_defs=.
inline std::string seedLegend( const AroundSeed& seed, bool full )
{
    std::string clauses;
    if( full )
    {
        clauses += "<!-- of= is the resolved SEED this answer is centred on; depth= call hops walked and fanout= rows kept per "
                   "direction are its whole boundary, so a row's absence means outside them, not nonexistent. "
                   "defs= (only when >1) = that NAME has N definitions and the most specific one was walked (a stated language first, else kind, the "
                   "repo's majority language on a kind tie, then path order: a CODE definition before a doc heading or config key, and a C/C++ declaration without a body yields to "
                   "the first bodied definition of its scope in that order); qualify with "
                   "file:name or @FILE:LINE to pick another. -->";
    }
    else if( seed.defs > 1 )
    {
        clauses += "<!-- defs=N: of= names N definitions and the most specific one was walked (a stated language, kind, the repo's "
                   "majority language, then path; a C/C++ body over its declaration in the same scope); file:name or @FILE:LINE picks another. -->";
    }
    if( seed.reflang != nullptr )   // D4: charged only when the root carries the pair
    {
        clauses += std::string( "<!-- reflang=" ) + seed.reflang + ": the language this answer anchored to; reflang-origin=" + seed.reflangOrigin
            + ": explicit (the @lang typed), context (the file asked from), client (the editor's languageId) or corpus (the repo's majority language "
              "broke a same-kind tie for the front; defs_next= lists every definition). -->";
    }
    clauses += seedBiteLegend( seed, full );
    if( seed.unprovenDefs > 0 )   // H1: the full clause, or the compact dialect's one-line reading of the same attribute
    {
        clauses += full ? unprovenDefsVerbComment( UnprovenDefsVerb::Around, true, "<!-- ripwire around: " ) : compactTermComment( "unproven_defs" );
    }
    return clauses;
}

// The seed stanza on the <around> root, right after schema=.
inline std::string seedRootAttrs( const AroundSeed& seed, std::vector<char>& esc )
{
    std::string h;
    h += " of=\"";      h += escapeXml( seed.of, esc );        h += "\"";
    h += " depth=\"";   h += std::to_string( seed.depth );     h += "\"";
    h += " fanout=\"";  h += std::to_string( seed.fanout );    h += "\"";
    if( seed.defs > 1 ) { h += " defs=\"";  h += std::to_string( seed.defs );  h += "\""; }
    h += unprovenDefsAttrXml( seed.unprovenDefs );
    h += seedBiteAttrs( seed );
    if( seed.reflang != nullptr )
    {
        h += " reflang=\""; h += seed.reflang;
        h += "\" reflang-origin=\""; h += seed.reflangOrigin; h += "\"";
        if( !seed.nextDefs.empty() )
        {
            h += nextAttrXml( nextFlag( "--defs=", seed.nextDefs ), "defs_next" );
        }
    }
    return h;
}

// ---- the rows ------------------------------------------------------------------------------------------------------------
inline constexpr std::size_t kAroundNoOneHopIx = std::size_t( -1 );
inline constexpr std::size_t kAroundActRows    = 3;   // act= names at most this many rows: two callers and one callee

struct AroundRow
{
    NodeId       id;
    bool         isCaller;   // role="in": it calls of= (or, past hop 1, the row before it); role="out": called
    std::uint8_t hop;        // 1 = a direct caller/callee of the focus; 2.. only under --around-depth
    std::size_t  oneHopIx;   // index into that direction's CallHierarchyRows::rows (its attribution); kAroundNoOneHopIx past hop 1
};

// One direction of the walk: hop 1 is the verb's own rows cut to `fanout`, every further hop the graph's edges in the same
// direction from the hop before, capped per node (weight desc, then id) as the old map-shaped --around walk capped them.
struct AroundDirection
{
    std::vector<AroundRow> rows;
    std::vector<NodeId>    dropped;     // every id the fanout cap cut, at any hop (scored against the whole page afterwards)
    std::vector<NodeId>    frontier;    // the last hop walked
    std::size_t            hop1Cut = 0;
};

struct AroundEdge
{
    NodeId v;
    float  w;
};

inline std::vector<AroundEdge> aroundEdgesOf( const Graph& g, NodeId u, bool isCaller )
{
    std::vector<AroundEdge> nbs;
    if( isCaller )
    {
        const auto* inRo = g.inEdges.rowOffsets();
        const auto* inCi = g.inEdges.colIndices();
        const auto* inV  = g.inEdges.values();
        for( std::uint32_t k = inRo[u]; k < inRo[u + 1]; ++k )
        {
            nbs.push_back( { inCi[k], inV[k] } );
        }
        return nbs;
    }
    for( std::uint32_t k = g.outOff[u]; k < g.outOff[u + 1]; ++k )
    {
        nbs.push_back( { g.outTargets[k], g.outVals[k] } );
    }
    return nbs;
}

// The hop-1 rows, cut to `cap` in served order; the cut ids are recorded for fanout_cut=.
inline void keepHopOne( AroundDirection& d, std::span<const NodeId> hop1, bool isCaller, std::size_t cap )
{
    for( std::size_t i = 0; i < hop1.size(); ++i )
    {
        if( i < cap )
        {
            d.rows.push_back( { hop1[i], isCaller, 1, i } );
            d.frontier.push_back( hop1[i] );
        }
        else
        {
            d.dropped.push_back( hop1[i] );
        }
    }
    d.hop1Cut = hop1.size() - std::min( hop1.size(), cap );
}

// u's neighbours in the walked direction, the `cap` heaviest (weight desc, then id) in id order; the rest go to `dropped`.
inline std::vector<AroundEdge> cappedEdgesOf( const Graph& g, NodeId u, bool isCaller, std::size_t cap, std::vector<NodeId>& dropped )
{
    std::vector<AroundEdge> nbs = aroundEdgesOf( g, u, isCaller );
    if( nbs.size() > cap )
    {
        const auto keepEnd = nbs.begin() + std::ptrdiff_t( cap );
        std::partial_sort( nbs.begin(), keepEnd, nbs.end(), []( const AroundEdge& a, const AroundEdge& b ) { return a.w != b.w ? a.w > b.w : a.v < b.v; } );
        std::transform( keepEnd, nbs.end(), std::back_inserter( dropped ), []( const AroundEdge& e ) { return e.v; } );
        nbs.resize( cap );
    }
    std::sort( nbs.begin(), nbs.end(), []( const AroundEdge& a, const AroundEdge& b ) { return a.v < b.v; } );
    return nbs;
}

struct AroundBounds
{
    int depth;    // --around-depth
    int fanout;   // --around-fanout
};

inline AroundDirection walkAroundDirection( const Graph& g, NodeId focus, std::span<const NodeId> hop1, bool isCaller, AroundBounds bounds )
{
    AroundDirection   d;
    const std::size_t nodes = g.outOff.empty() ? 0 : g.outOff.size() - 1;
    const std::size_t cap   = std::size_t( std::max( bounds.fanout, 0 ) );
    keepHopOne( d, hop1, isCaller, cap );
    std::vector<char> seen( nodes, 0 );
    for( const NodeId v : d.frontier )
    {
        seen[v] = 1;
    }
    seen[focus] = 1;
    for( int hop = 2; hop <= bounds.depth && !d.frontier.empty(); ++hop )
    {
        std::vector<NodeId> next;
        for( const NodeId u : d.frontier )
        {
            for( const AroundEdge& e : cappedEdgesOf( g, u, isCaller, cap, d.dropped ) )
            {
                if( !seen[ e.v ] )
                {
                    seen[ e.v ] = 1;
                    d.rows.push_back( { e.v, isCaller, std::uint8_t( hop ), kAroundNoOneHopIx } );
                    next.push_back( e.v );
                }
            }
        }
        d.frontier = std::move( next );
    }
    return d;
}

// Did the DEPTH bound end the walk? One adjacency pass over the last hop, in the direction it was walked.
inline bool aroundDirectionTruncated( const Graph& g, const AroundDirection& d, const std::vector<char>& onPage )
{
    for( const NodeId u : d.frontier )
    {
        for( const AroundEdge& e : aroundEdgesOf( g, u, d.rows.front().isCaller ) )
        {
            if( e.v < onPage.size() && !onPage[ e.v ] )
            {
                return true;
            }
        }
    }
    return false;
}

struct AroundPage
{
    NodeId                 focus = kNoNode;
    CallHierarchyRows      callers;     // hop 1: the --callers rows of the walked definition
    CallHierarchyRows      callees;     // hop 1: its --callees rows
    std::vector<AroundRow> rows;        // the callers walk, then the callees walk
    std::size_t            inCut  = 0;  // hop-1 callers the fanout cap left out (in_next= pages them)
    std::size_t            outCut = 0;  // hop-1 callees likewise (out_next=)
    std::uint32_t          fanoutCut      = 0;
    bool                   depthTruncated = false;
};

inline AroundPage collectAroundPage( const IngestResult& ing, const Graph& g, NodeId focus, AroundBounds bounds )
{
    AroundPage page;
    page.focus = focus;
    const ValueRefIndex valueIndex( ing );
    CallHierarchyRows   inSeed, outSeed;
    inSeed.matches  = { focus };
    outSeed.matches = { focus };
    page.callers = callHierarchyRowsOf( ing, g, std::move( inSeed ), /*wantCallers=*/true, &valueIndex );
    page.callees = callHierarchyRowsOf( ing, g, std::move( outSeed ), /*wantCallers=*/false, &valueIndex );

    const AroundDirection in  = walkAroundDirection( g, focus, page.callers.rows, true, bounds );
    const AroundDirection out = walkAroundDirection( g, focus, page.callees.rows, false, bounds );
    page.inCut  = in.hop1Cut;
    page.outCut = out.hop1Cut;
    page.rows   = in.rows;
    page.rows.insert( page.rows.end(), out.rows.begin(), out.rows.end() );

    std::vector<char> onPage( ing.symbols.size(), 0 );
    onPage[ focus ] = 1;
    for( const AroundRow& r : page.rows )
    {
        onPage[ r.id ] = 1;
    }
    std::vector<NodeId> dropped = in.dropped;
    dropped.insert( dropped.end(), out.dropped.begin(), out.dropped.end() );
    sortutil::sortUnique( dropped );
    page.fanoutCut = std::uint32_t( std::count_if( dropped.begin(), dropped.end(), [ & ]( NodeId v ) { return v < onPage.size() && !onPage[v]; } ) );
    page.depthTruncated = ( !in.rows.empty() && aroundDirectionTruncated( g, in, onPage ) )
                       || ( !out.rows.empty() && aroundDirectionTruncated( g, out, onPage ) );
    return page;
}

// ---- rendering ---------------------------------------------------------------------------------------------------------
// file:L-E of a definition: E is its last line (serialize.h defEndLine), omitted when the extent is not known. The file's line
// breaks are read once per file per answer.
class AroundSpans
{
public:
    explicit AroundSpans( const IngestResult& ing ) : ing_( ing ), files_( ing.files.size() ) {}

    std::string spanOf( const Symbol& s, std::string_view relPath )
    {
        std::string p( relPath );
        p += ':';
        p += std::to_string( s.line );
        if( const std::uint32_t e = endLine( s ); e > s.line )
        {
            p += '-';
            p += std::to_string( e );
        }
        return p;
    }

private:
    struct FileBreaks
    {
        std::vector<std::uint32_t> breaks;
        std::size_t                bytes = 0;
        bool                       read  = false;
    };

    std::uint32_t endLine( const Symbol& s )
    {
        if( !mayCarryEndLine( s ) )
        {
            return 0;
        }
        FileBreaks& f = files_[ s.fileId ];
        if( !f.read )
        {
            f.read = true;
            std::string              scratch;
            const std::string* const text = lexicalScanText( ing_, s.fileId, scratch );
            if( text != nullptr )
            {
                f.breaks = lineBreaksOf( *text );
                f.bytes  = text->size();
            }
        }
        return f.bytes == 0 ? 0 : defEndLine( s, f.breaks, f.bytes );
    }

    const IngestResult&     ing_;
    std::vector<FileBreaks> files_;   // by fileId
};

// What a page's rows carry beyond t= n= p= role=, read once for both dialects.
struct AroundRowFacts
{
    std::vector<std::string> name;      // qualified member name, unescaped
    std::vector<std::string> span;      // file:L-E
    std::vector<const char*> tier;      // tested= / test= attribute text (XML)
    std::vector<bool>        viaName;   // matched by name alone (hop 1 only)
    RowCallSites             sites;     // hop-1 callers shown, in their row order
    bool                     anyVia   = false;
    bool                     anyTier  = false;
    bool                     anyHop   = false;
    bool                     anyModScope = false;   // #60: a <file-scope> caller row (t="modscope") is on the page
    MemberOwnerRows          owners;
};

inline AroundRowFacts aroundRowFacts( const IngestResult& ing, const Graph& g, const AroundPage& page, const VrRender& rr )
{
    AroundRowFacts        f;
    const MemberOwners    owners( ing );
    AroundSpans           spans( ing );
    const std::vector<char> testReach = testSymbolForwardReach( ing, g );
    std::vector<NodeId>   ids, hop1Callers;
    for( const AroundRow& r : page.rows )
    {
        const Symbol&          s  = ing.symbols[ r.id ];
        const std::string_view rp = rr.singleRoot ? sarif::rootRelativeUri( ing.files[ s.fileId ], rr.rootPrefix ) : std::string_view( ing.files[ s.fileId ] );
        f.name.push_back( qualifiedMemberName( owners, s ) );
        f.span.push_back( spans.spanOf( s, rp ) );
        f.tier.push_back( radiusTierRowAttrXml( ing, testReach, r.id ) );
        const OneHopAttribution& attr = r.isCaller ? page.callers.attr : page.callees.attr;
        const bool via = r.oneHopIx != kAroundNoOneHopIx && attr.nameOnly( r.oneHopIx );
        f.viaName.push_back( via );
        f.anyVia  = f.anyVia || via;
        f.anyTier = f.anyTier || *f.tier.back() != '\0';
        f.anyHop  = f.anyHop || r.hop > 1;
        f.anyModScope = f.anyModScope || s.kind == SymKind::ModuleScope;
        ids.push_back( r.id );
        if( r.isCaller && r.hop == 1 )
        {
            hop1Callers.push_back( r.id );
        }
    }
    f.sites  = rowCallSites( ing, page.callers.matches, hop1Callers, rr, g );
    f.owners = memberOwnerRows( ing, ids );
    return f;
}

// The first `want` hop-1 rows of one direction in served order, production rows before test rows.
inline std::vector<std::size_t> pickHopOne( const IngestResult& ing, const AroundPage& page, bool wantCaller, std::size_t want )
{
    std::vector<std::size_t> pick;
    std::ranges::copy_if( std::views::iota( std::size_t( 0 ), page.rows.size() ), std::back_inserter( pick ),
                          [ & ]( std::size_t i ) { return page.rows[i].hop == 1 && page.rows[i].isCaller == wantCaller; } );
    std::ranges::stable_partition( pick, [ & ]( std::size_t i ) { return !isTestSymbol( ing, page.rows[i].id ); } );
    pick.resize( std::min( pick.size(), want ) );
    return pick;
}

// act=: the rows to read first — the first two hop-1 callers and the first hop-1 callee in served order (callers ranked,
// callees tier-then-path), production rows before test rows, each with its file:L-E.
inline std::string aroundActText( const IngestResult& ing, const AroundPage& page, const AroundRowFacts& f )
{
    std::vector<std::size_t>       pick   = pickHopOne( ing, page, /*wantCaller=*/true, 2 );
    const std::vector<std::size_t> callee = pickHopOne( ing, page, /*wantCaller=*/false, 1 );
    pick.insert( pick.end(), callee.begin(), callee.end() );
    std::string act;
    for( const std::size_t i : pick )
    {
        act += act.empty() ? "read first: " : ", ";
        act += f.name[i];
        act += ' ';
        act += f.span[i];
    }
    ENSURES( pick.size() <= kAroundActRows, "two callers and one callee at most" );
    return act;
}

// Everything the root states, shared by both dialects.
struct AroundRootFacts
{
    std::string inNext;
    std::string outNext;
    std::string act;
    std::string next;
};

// One --around answer: what was walked and how the caller named it. Both dialects render from this.
struct AroundAnswer
{
    const IngestResult& ing;
    const Graph&        g;
    const AroundPage&   page;
    const AroundSeed&   seed;
    std::string_view    selector;   // the --around= text as typed: in_next=/out_next=/next= repeat it
    std::string_view    rootArg;    // the positional root (root= and p= relative to it on a single-root run)
};

// What an answer renders beyond its rows' ids, derived once per dialect.
struct AroundView
{
    bool            singleRoot = false;
    std::string     rootPrefix;
    AroundRowFacts  rows;
    AroundRootFacts root;
    std::string     defName;   // the walked definition's bare name; its scope rides sc= (the callers verb's <def sc=>)
    std::string     defSpan;   // its file:L-E
};

inline AroundView aroundViewOf( const AroundAnswer& a, bool json )
{
    AroundView v;
    v.singleRoot = a.ing.realPaths.empty() && !a.rootArg.empty();
    v.rootPrefix = v.singleRoot ? sarif::rootPrefixOf( a.rootArg ) : std::string();
    const VrRender rr { v.singleRoot, v.rootPrefix };
    v.rows = aroundRowFacts( a.ing, a.g, a.page, rr );

    const std::size_t shownIn  = a.page.callers.rows.size() - a.page.inCut;
    const std::size_t shownOut = a.page.callees.rows.size() - a.page.outCut;
    v.root.inNext  = a.page.inCut > 0 ? callHierarchyPageNext( true, a.selector, 0, shownIn, false, json ) : std::string();
    v.root.outNext = a.page.outCut > 0 ? callHierarchyPageNext( false, a.selector, 0, shownOut, false, json ) : std::string();
    v.root.act     = aroundActText( a.ing, a.page, v.rows );
    if( a.seed.depthTruncated )
    {
        v.root.next = nextFlag( "--around=", a.selector ) + " --around-depth=" + std::to_string( a.seed.depth + 1 ) + ( json ? " --json" : "" );
    }

    const Symbol&          s  = a.ing.symbols[ a.page.focus ];
    const std::string_view rp = v.singleRoot ? sarif::rootRelativeUri( a.ing.files[ s.fileId ], v.rootPrefix ) : std::string_view( a.ing.files[ s.fileId ] );
    AroundSpans            spans( a.ing );
    v.defName = s.name;
    v.defSpan = spans.spanOf( s, rp );
    return v;
}

// The compact (default) legend; --legend=full adds the long readings.
inline std::string aroundLegend( const AroundAnswer& a, const AroundView& v, bool full )
{
    const AroundRowFacts& f     = v.rows;
    const AroundSeed&     seed  = a.seed;
    // the callers half was seeded through a bodiless contract method: the root's impls=, as on the callers verb
    const bool            impls = !implsAttrXml( a.page.callers.contractSeeds, a.page.callers.implBodies ).empty();
    std::string l = "<!-- ripwire around schema=ripwire.around/v2: the callers AND callees of of= in one answer, <s t= n= p=file:L-E role=>: "
                    "role=in calls of=, role=out is called by of= (p= L-E the definition's lines; L alone when its end is unknown). "
                    "<def> is the definition walked. in=/out=: its distinct callers/callees (the callers and callees verbs' rows); counts_floor=1: "
                    "every count is a FLOOR. depth= hops walked per direction, fanout= rows kept per direction at hop 1 and per row past it; "
                    "in_next=/out_next= page the hop-1 rows fanout= cut. act=: the rows to read first. next=: one hop deeper. ";
    if( hasScopeAttr( a.ing.symbols[ a.page.focus ] ) )
    {
        l += "<def sc=>: its enclosing scope. ";
    }
    if( f.anyHop )
    {
        l += "hop=N: N hops from of= in that row's direction (hop 1 has none). ";
    }
    if( f.sites.any )
    {
        l += "sites_at=: the caller's call lines, as [file:]line";
        l += f.sites.anyCut ? "; sites_total=N when cut. " : ". ";
    }
    if( f.anyTier )
    {
        l += "tested=1: an indexed test reaches the row (asserted=1: an asserting one); test=1: the row is a test. ";
    }
    if( f.anyVia )
    {
        l += "via=name: matched by name alone, the receiver unproven; not a claim the edge is false. ";
    }
    if( v.singleRoot )
    {
        l += "root=: p= relative to it. ";
    }
    l += "-->";
    if( f.anyModScope )   // #60: the module-scope row's reading, where the reader meets the row
    {
        l += full ? "<!-- " + std::string( modScopeLegend( true ) ) + "-->" : "<!-- " + std::string( kCompactModScopeReading ) + ". -->";
    }
    if( impls )
    {
        l += full ? "<!-- " + std::string( implsLegend( true ) ) + "-->" : compactTermComment( "impls" );
    }
    l += seedLegend( seed, full );
    if( const std::string owner = memberOwnerLegendFor( f.owners ); !owner.empty() )   // the shared clause is bare prose: comment it
    {
        l += "<!-- " + owner + "-->";
    }
    if( full )
    {
        l += "<!-- ";
        l += kViaNameLegend;
        l += callSitesAtLegend( f.sites.any, f.sites.anyCut, kCallSitesPerRowCap );
        l += "-->";
    }
    return l;
}

inline const char* aroundRole( const AroundRow& r ) noexcept
{
    return r.isCaller ? "in" : "out";
}

// The <around …> open tag: the seed stanza, the two counts, their pagers, root=, act= and next=.
inline std::string aroundRootXml( const AroundAnswer& a, const AroundView& v, std::vector<char>& esc )
{
    std::string h = "<around schema=\"ripwire.around/v2\"";
    h += seedRootAttrs( a.seed, esc );
    h += " in=\"" + std::to_string( a.page.callers.rows.size() ) + "\" out=\"" + std::to_string( a.page.callees.rows.size() ) + "\"";
    h += implsAttrXml( a.page.callers.contractSeeds, a.page.callers.implBodies );
    h += nextAttrXml( v.root.inNext, "in_next" ) + nextAttrXml( v.root.outNext, "out_next" );
    if( v.singleRoot )
    {
        h += " root=\"" + std::string( escapeXml( a.rootArg, esc ) ) + "\"";
    }
    h += " counts_floor=\"1\"";
    if( !v.root.act.empty() )
    {
        h += " act=\"" + std::string( escapeXml( v.root.act, esc ) ) + "\"";
    }
    h += nextAttrXml( v.root.next );
    return h += ">";
}

// Row i as <s …/>; callerIx walks the hop-1 caller rows sites_at= is attributed to.
inline std::string aroundRowXml( const AroundAnswer& a, const AroundView& v, std::size_t i, std::size_t& callerIx, std::vector<char>& esc )
{
    const AroundRow& r = a.page.rows[i];
    std::string      h = "<s t=\"" + std::string( symTag( a.ing.symbols[ r.id ].kind ) ) + "\" n=\"" + std::string( escapeXml( v.rows.name[i], esc ) )
                       + "\" p=\"" + std::string( escapeXml( v.rows.span[i], esc ) ) + "\" role=\"" + aroundRole( r ) + "\"";
    if( r.hop > 1 )
    {
        h += " hop=\"" + std::to_string( r.hop ) + "\"";
    }
    h += v.rows.tier[i];
    h += viaNameAttr( v.rows.viaName[i] );
    if( r.isCaller && r.hop == 1 )
    {
        h += callSitesAttrXml( v.rows.sites.tokens[ callerIx ], v.rows.sites.totals[ callerIx ] );
        ++callerIx;
    }
    return h += "/>";
}

inline void writeAroundXml( std::FILE* out, const AroundAnswer& a, bool fullLegend )
{
    const AroundView  v = aroundViewOf( a, /*json=*/false );
    std::vector<char> esc;
    std::string       h = aroundLegend( a, v, fullLegend );
    h += aroundRootXml( a, v, esc );
    const Symbol& def = a.ing.symbols[ a.page.focus ];
    h += "<def t=\"" + std::string( symTag( def.kind ) ) + "\" n=\"" + std::string( escapeXml( v.defName, esc ) ) + "\"";
    h += hasScopeAttr( def ) ? " sc=\"" + std::string( escapeXml( def.scope, esc ) ) + "\"" : std::string();
    h += " p=\"" + std::string( escapeXml( v.defSpan, esc ) ) + "\"/>";
    std::size_t callerIx = 0;
    for( std::size_t i = 0; i < a.page.rows.size(); ++i )
    {
        h += aroundRowXml( a, v, i, callerIx, esc );
    }
    emitRaw( out, h.c_str() );
    // S5-E HAS-A and B6.3 route views of the same neighbourhood, inside the root (absent when the tree has none).
    std::vector<NodeId> scope = { a.page.focus };
    for( const AroundRow& r : a.page.rows )
    {
        scope.push_back( r.id );
    }
    packCompose( out, a.ing, a.g.composeEdges, scope );
    packRoutes( out, a.ing, a.g.routeEdges, scope );
    emitRaw( out, "</around>\n" );
}

// ,"k":"v" with v escaped; its count twin is graphlegend.h countField( k, n, /*json=*/true ).
inline std::string jsonField( std::string_view k, std::string_view v )
{
    return ",\"" + std::string( k ) + "\":\"" + jsonStr( v ) + "\"";
}

// The seed stanza as JSON fields, present-only like its XML twin.
inline std::string seedRootJson( const AroundSeed& seed )
{
    std::string j = jsonField( "of", seed.of ) + countField( "depth", std::size_t( seed.depth ), true ) + countField( "fanout", std::size_t( seed.fanout ), true );
    j += seed.defs > 1 ? countField( "defs", seed.defs, true ) : std::string();
    j += countFieldOrEmpty( "unproven_defs", seed.unprovenDefs, true );
    j += seed.depthTruncated ? countField( "depth_truncated", 1, true ) : std::string();
    j += countFieldOrEmpty( "fanout_cut", seed.fanoutCut, true );
    if( seed.reflang != nullptr )
    {
        j += jsonField( "reflang", seed.reflang ) + jsonField( "reflang_origin", seed.reflangOrigin );
        j += seed.nextDefs.empty() ? std::string() : jsonField( "defs_next", nextFlag( "--defs=", seed.nextDefs ) + " --json" );
    }
    return j;
}

// Present-only: a field whose value is empty is left out.
inline std::string jsonFieldIf( std::string_view k, std::string_view v )
{
    return v.empty() ? std::string() : jsonField( k, v );
}

inline std::string aroundRowJson( const AroundAnswer& a, const AroundView& v, std::size_t i, std::size_t& callerIx )
{
    const AroundRow& r = a.page.rows[i];
    std::string      j = "{\"t\":\"" + std::string( symTag( a.ing.symbols[ r.id ].kind ) ) + "\"" + jsonField( "n", v.rows.name[i] ) + jsonField( "p", v.rows.span[i] )
                       + jsonField( "role", aroundRole( r ) );
    j += r.hop > 1 ? countField( "hop", r.hop, true ) : std::string();
    if( isTestSymbol( a.ing, r.id ) )
    {
        j += countField( "test", 1, true );
    }
    else if( *v.rows.tier[i] != '\0' )
    {
        j += countField( "tested", 1, true );
    }
    j += v.rows.viaName[i] ? jsonField( "via", "name" ) : std::string();
    if( r.isCaller && r.hop == 1 )
    {
        std::string joined;
        for( const std::string& t : v.rows.sites.tokens[ callerIx ] )
        {
            joined += joined.empty() ? t : " " + t;
        }
        j += jsonFieldIf( "sites_at", joined );
        ++callerIx;
    }
    return j += "}";
}

inline void writeAroundJson( std::FILE* out, const AroundAnswer& a )
{
    const AroundView v = aroundViewOf( a, /*json=*/true );
    std::string      j = "{\"schema\":\"ripwire.around/v2\"" + seedRootJson( a.seed );
    j += countField( "in", a.page.callers.rows.size(), true ) + countField( "out", a.page.callees.rows.size(), true );
    j += implsKeyJson( a.page.callers.contractSeeds, a.page.callers.implBodies );
    j += jsonFieldIf( "in_next", v.root.inNext ) + jsonFieldIf( "out_next", v.root.outNext );
    j += v.singleRoot ? jsonField( "root", a.rootArg ) : std::string();
    j += countField( "counts_floor", 1, true );
    j += jsonFieldIf( "act", v.root.act ) + jsonFieldIf( "next", v.root.next );
    const Symbol& def = a.ing.symbols[ a.page.focus ];
    j += ",\"def\":{\"t\":\"" + std::string( symTag( def.kind ) ) + "\"" + jsonField( "n", v.defName );
    j += hasScopeAttr( def ) ? jsonField( "sc", def.scope ) : std::string();
    j += jsonField( "p", v.defSpan ) + "}";
    j += ",\"rows\":[";
    std::size_t callerIx = 0;
    for( std::size_t i = 0; i < a.page.rows.size(); ++i )
    {
        j += i == 0 ? "" : ",";
        j += aroundRowJson( a, v, i, callerIx );
    }
    j += "]}\n";
    emitRaw( out, j.c_str() );
}

}   // namespace rw
