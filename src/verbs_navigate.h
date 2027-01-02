#pragma once
#if !defined( RIPWIRE_MAIN_TU )
#error "verbs_navigate.h is a SECTION of src/main.cpp's translation unit - include it only from main.cpp (see the verb-family split note there)"
#endif

#include "fordottedstring.h"   // STRING-IMPORT: the dotted strings that name a --callers target
#include "infra/emit.h" // rw::emitTo — THE emitter (std::print, or std::format+fputs where <print> is absent)
#include "hopbody.h"   // PATH-HOP-BODY: the middle hops' bodies of a reached --path
#include "pathroute.h" // PATH-ROUTE v2: the route verdict (hedged / refused name-stitched chain), shared with MCP path_between
#include "pathanswer.h" // PATH-ANSWER: the one --path answer writer, shared with MCP path_between
#include "exploratorystopswitch.h" // EXPLORATORY-STOP: exploratoryStopOn — covered_d= on the impact rollup
#include "impactptrswitch.h"   // IMPACT-POINTER-TAIL: a cut window's rows past the first 10 as one <t> pointer row per file
#include "impactptrrows.h"     // ... and their renderer, shared with the MCP twin
#include "symboldoc.h"         // docTextLookup — the doc text --graph-query doc() matches
#include "crawlscopeflags.h"   // crawlScopeFlags — the --uses / --graph-query next= replay the crawl scope
#include "typeuse.h"   // L7: --impact of a type seeds its walk from the symbols that name it
#include "contractseed.h" // BODILESS-SEED: a contract method seeds --impact/--callers/--safe-delete/--path from its implementors' bodies
#include "forgraphverb.h" // GV-PATH-BIND: narrowRefusedSpelling — the --for block's M1 rule on the direct --path/--connect/--callers
#include "aliashop.h"  // XF-ALIAS-HOP: --uses lists the sites written through an alias of the definition
#include "usesgroup.h" // USES-FILEGROUP: UseRowGrouper — the file-grouped <u> rows of --uses, shared with the MCP uses verb
#include "selectorrecover.h"   // X2 3b: impactPathSelect, receiverSpelling, fileDefNames — a resolvable selector is answered
#include "callerrange.h"   // CALLER-RANGE: a --callers row's e= and a --uses row's in_at=, the enclosing function's lines
#include "notfoundtext.h"   // BX2 FIX 9: a callers / uses / impact miss carries the name's plain-text occurrences
#include "infra/envnumber.h"   // readEnvNumber: the RIPWIRE_DEFS_ENRICH=0 kill switch
#include "defsdecl.h"   // DEFS-DECL-TYPED: decl= / type= on a named-location row (RIPWIRE_DEFS_DECL)
#include "fortinyshape.h"   // the theta6 edge ranking: a --defs row's by= callers (rankedCrossFileEdges, kSpreadEdgeMax)
#include "infra/sortutil.h"   // svLess: the explicit byte order the alias-name table is sorted and binary-searched by (portablebuildcheck #6)
#include "infra/shquote.h"   // shSingleQuote — NOTFOUND-EXTERNAL: a root in the external retry that is not one plain shell word
#include "gpunamebound.h"   // METAL-NAMEBOUND: name_bound= and the role="string" sites of a GPU entry point on --callers/--uses/--safe-delete
#include <algorithm>
#include <cctype>
#include <format>            // std::format — graphQueryRowMetrics composes the row's metric attributes
#include <string_view>       // std::string_view — the %.*s (precision, pointer) pair collapses to one view

// verbs_navigate.h — the navigate family, moved VERBATIM from main.cpp in the 2026-08-29 split:
// printJsonSymbolRows (the JSON row array --callers/--callees/--impact share), the nine navigate verb
// handlers (--callers/--callees, --graph-query, --uses, --safe-delete, --slice, --verify,
// --external-surface, --path, --connect, --impact, --mentions) and runAround. Same contract as every
// verbs_*.h: reopens main.cpp's unnamed namespace — one TU, one unnamed namespace, internal linkage
// unchanged, zero new API surface — under the RIPWIRE_MAIN_TU guard.

namespace
{

// #60: does THIS page of rows hold a module-scope owner? The condition graphlegend.h modScopeLegend( bool )
// takes, shared by --callers/--callees and --impact so the two cannot disagree about when the kind's reading
// is owed — and so neither verb's handler carries the loop (the same reason printJsonSymbolRows below was
// extracted). Always the emitter's OWN shown rows, never a re-derivation over the whole corpus: a definition
// that names an attribute the document did not emit is this header's mirror-image false claim.
inline bool anyModuleScopeRow( const rw::IngestResult& ing, std::span<const rw::NodeId> rows ) noexcept
{
    for( const rw::NodeId id : rows )
    {
        if( id < ing.symbols.size() && ing.symbols[ id ].kind == rw::SymKind::ModuleScope )
        {
            return true;
        }
    }
    return false;
}

// …and the clause itself, so a call site spends one expression rather than a named bool plus a splice. Takes
// a page of rows, never the corpus: the reading is owed by the document that SHOWS an owner, nothing else.
inline const char* modScopeRowsLegend( const rw::IngestResult& ing, std::span<const rw::NodeId> rows ) noexcept
{
    return rw::modScopeLegend( anyModuleScopeRow( ing, rows ) );
}

// --graph-query's own legend, hoisted out of runGraphQuery for the reason emitSafeDeleteLegend was hoisted
// out of runSafeDelete: it is a paragraph, not control flow, and the dispatcher it sat in was already at its
// verbosity bar.
//
// §H4 §3.4 / V3 M-1: --graph-query is the SIXTH surface that counts off this same call graph — its
// `callers(name("X"),1)` reports the identical number --callers does — and it shipped the marker on neither.
// That is the §B4 echo-site shape src/graphlegend.h's own header indicts, so the shared constants land here
// too rather than a sixth wording. #60's clause rides the SHOWN rows, so a page without an owner pays 0 B.
// pageClauses: the clauses that ride THIS page only (modScopeRowsLegend's #60 clause, USES-GQ-NEXT's next-page clause), "" when none.
inline void emitGraphQueryLegend( const rw::Graph& g, const rw::RankDisclosure& prD, std::string_view pageClauses )
{
    rw::emitTo( stdout, "<!-- ripwire graph-query: a fixed-operator node-set query over the call graph (sources "
                 "name/all; filters kind/cx/ccx/fanin/file/layer/doc; bounded closure callers/callees; joins and/or/not), "
                 "ranked by importance + capped at the top-k limit (default 200); narrow the query or raise top-k for more. NOT Datalog. "
                 "{}{}{}-->", pageClauses,
                 rw::graphCountDisclosure( rw::graphGaugeClauses( g ) ).c_str(), rw::renderDisclosure( prD, rw::DiscloseAs::LegendClause ).c_str() );
}

// L2: the `[{"t":..,"n":..,"p":"file:line"},...]` JSON row array shared by --callers/--callees/--impact's
// --json branches (identical shape, different surrounding header fields — see each call site). Avoids
// carrying two copies of the same per-row loop (--quality-delta flagged the pre-extraction duplicate).
// File-scope (not inside `using namespace rw;`, unlike its callers) — every rw:: type/fn spelled out.
// R-E (2026-08-17 harvest): rootPrefix empty ⇒ p= stays the ing.files[] spelling unchanged (multi-root, or
// a caller with no single root to strip) — same convention as serialize()'s pathRel.
// A6: `testReach` is optional (nullptr on a caller that has not computed the lens) — when given, a row
// reached by an indexed test (rw::isTestedByReach, the SAME predicate --test-gate's untested= excludes by)
// gains `"tested":true`; the key is OMITTED otherwise, matching the tested= "absence-meaningful, never
// false" convention every other tested= site in this tree already follows (serialize.h/verbs_for.h) — zero
// extra bytes on the untested row, the common case.
// 0.6.5: `depth` is optional too (--impact passes transitiveCallersDepth's hop per node) — when given, every row
// carries "d":N, the XML row's d=; a JSON row is read on its own, so the key rides every row, never only on a change.
// CALLSITE-AT: row i's extra JSON keys (sites_at/sites_total), "" when the caller passed none or the row has none.
inline std::string_view jsonRowKeysAt( const std::vector<std::string>* rowKeys, std::size_t i ) noexcept
{
    return rowKeys != nullptr && i < rowKeys->size() ? std::string_view( ( *rowKeys )[ i ] ) : std::string_view();
}
inline char hopViaCode( bool link, bool name ) noexcept
{
    if( link )
    {
        return 2;
    }
    if( name )
    {
        return 1;
    }
    return 0;
}

inline const char* jsonViaField( const std::vector<char>* via, std::size_t i ) noexcept
{
    if( via == nullptr || i >= via->size() || ( *via )[ i ] == 0 )
    {
        return "";
    }
    return ( *via )[ i ] == 2 ? ",\"via\":\"link\"" : ",\"via\":\"name\"";
}

inline void printJsonSymbolRows( const rw::IngestResult& ing, const std::vector<rw::NodeId>& ids, std::size_t begin, std::size_t end,
                                 std::string_view rootPrefix = {}, const std::vector<char>* testReach = nullptr,
                                 const std::vector<std::uint32_t>* depth = nullptr, const std::vector<char>* viaName = nullptr,
                                 const std::vector<std::string>* rowKeys = nullptr )   // CALLSITE-AT: per-row JSON keys (sites_at/sites_total), by row index
{
    for( std::size_t i = begin; i < end; ++i )
    {
        const rw::Symbol&      s = ing.symbols[ ids[i] ];
        const std::string_view p = rootPrefix.empty() ? std::string_view( ing.files[ s.fileId ] )
                                                       : rw::sarif::rootRelativeUri( ing.files[ s.fileId ], rootPrefix );
        rw::emitTo( stdout, "{}{{\"t\":\"{}\",\"n\":\"{}\",\"p\":\"{}:{}\"{}{}{}{}{}}}", i == begin ? "" : ",",
                     rw::symTag( s.kind ), rw::jsonStr( s.name ).c_str(), rw::jsonStr( p ).c_str(), s.line,
                     depth ? ",\"d\":" + std::to_string( ( *depth )[ ids[i] ] ) : std::string(),
                     ( testReach && rw::isTestedByReach( ing, *testReach, ids[i] ) ) ? ",\"tested\":true" : "",
                     ( testReach && rw::isAssertedByReach( ing, *testReach, ids[i] ) ) ? ",\"asserted\":true" : "",   // lane asserted-signal
                     jsonViaField( viaName, i ),
                     jsonRowKeysAt( rowKeys, i ) );
    }
}

// The nine navigate verbs — --callers/--callees, --graph-query, --uses, --external-surface, --path,
// --connect, --impact, --mentions, --affected — were nine independent top-level branches of a single
// 478-line runNavigateVerbs. Each is now its own handler with the `std::optional<int>( const MainDispatch& )`
// shape the file's other 23 handlers already use; the bodies are cut VERBATIM and main() calls them in the
// SAME order the chain evaluated them. That order is observable (passing two verb flags picks exactly one
// answer) and nothing pinned it before — test/dispatchordercheck.sh does now.

// macro-edges round: the role attribute a callers/callees XML row carries iff the neighbour is an indexed
// function-like #define — the edge crosses a macro expansion, not a plain call (rows carry no role=
// otherwise, and NEVER role="call"). Kind-derived, so the columnar/JSON dialects disclose the same fact
// through their t="macro"; kept out of runCallHierarchy's row loop as a call, not another branch.
inline const char* macroRoleAttr( rw::SymKind k ) noexcept
{
    return k == rw::SymKind::Macro ? " role=\"macro\"" : "";
}

// A6's HopTestedPartition + computeHopTestedPartition, and the row COLLECTION this dispatcher used to do
// inline, now live in callhierarchy.h — the MCP twins (find_referencing_symbols / find_symbol) call the
// same code rather than walking the CSR their own way and losing defs=/hop_tested=/tested= on the way out.
// See that file's header for the drift this closed.
using rw::CallHierarchyRows;
using rw::HopTestedPartition;

// The not-found refusal of the ANSWERING verbs (--callers/--callees/--uses/--impact/--path), in one shape: stderr
// names the miss (a working-tree rename first, then the shared fault clause), stdout carries the answer document
// (selectorrefuse.h writeNotFoundAnswer), and the exit stays 1, the documented refusal (README §6.2). The rename
// probe reads git, so it runs on a single-root index only; a workspace gets the spelling near-miss alone.
inline std::string notFoundGitRoot( const rw::IngestResult& ing, const rw::Config& cfg )
{
    return ing.realPaths.empty() && cfg.roots.size() == 1 ? std::string( cfg.roots[0] ) : std::string();
}

// NOTFOUND-EXTERNAL: the retry an external miss offers as next= — the same verb over the roots as typed plus HOST_ROOT, the
// checkout that defines the imported module (a placeholder: nothing here knows where it lives). --path retries both endpoints.
inline std::string externalRetryOf( const rw::Config& cfg, const rw::NotFoundAnswer& answer, std::string_view spec, std::string_view retryForm )
{
    const auto shellWord = []( std::string_view w )
    {
        const bool plain = !w.empty() && std::ranges::all_of( w, []( char c ) { return std::isalnum( static_cast<unsigned char>( c ) ) || std::string_view( "_./-+@%:,=~" ).contains( c ); } );
        return plain ? std::string( w ) : rw::shSingleQuote( std::string( w ) );
    };
    std::string retry = "ripwire";
    for( const std::string_view root : cfg.roots )
    {
        retry += " " + shellWord( root );
    }
    retry += " HOST_ROOT ";
    if( answer.tag == "path" && answer.echo.size() == 2 )
    {
        return retry + shellWord( "--path=" + answer.echo[ 0 ].second + "," + answer.echo[ 1 ].second );
    }
    return retry + shellWord( std::string( retryForm ) + std::string( spec ) );
}

// NOTFOUND-EXTERNAL: an external miss replaces the shared fault clause (and its spelling near-miss) with the import it found; the
// degraded-parse note and a budget-capped definition scan still speak, since either makes the miss a floor.
inline std::string notFoundStderrTail( const rw::IngestResult& ing, const rw::NotFoundNear& near, std::string_view spec, std::string_view retryForm )
{
    if( !near.isExternal() )
    {
        return rw::selectorFaultClause( ing, spec, retryForm );
    }
    rw::LexicalDefHit capped;
    capped.capped = near.external.defScanCapped;
    return rw::notFoundExternalClause( near ) + rw::degradedParseClause( ing, spec ) + rw::lexicalDefClause( ing, spec, capped );
}

inline int refuseNotFoundWithAnswer( const rw::IngestResult& ing, const rw::Config& cfg, rw::NotFoundAnswer answer,
                                     std::string_view prefix, std::string_view spec, std::string_view retryForm )
{
    rw::emitTo( stderr, "{}{}{}{}\n", prefix, spec, rw::notFoundRenameClause( answer.near ), notFoundStderrTail( ing, answer.near, spec, retryForm ) );
    if( answer.near.isExternal() )
    {
        answer.externalNext = externalRetryOf( cfg, answer, spec, retryForm );
    }
    answer.refused = rw::refusedMatchCount( ing, spec );   // js-def-naming fix 1: several definitions fit and none was chosen: refused=N beside found=0
    rw::attachNotFoundText( ing, answer );                  // BX2 FIX 9: callers / uses / impact only; plain text, never calls
    rw::writeNotFoundAnswer( stdout, answer, cfg.json );
    return 1;
}

// BAND DC (DC2, handoffwindow.h directRootAllNext): the complete call a windowing --callers root names; "" on a page that is the
// whole answer. Callers only: the callees direction pages the same way but is in no measured population, so it makes no claim.
inline std::string callersAllNext( bool wantCallers, std::string_view sym, bool windows, std::size_t rowTotal, std::string_view crawlScope = {} )
{
    // #1202: the complete call replays the crawl scope, so the listing it names reads the same corpus.
    const std::string call = wantCallers ? rw::directRootAllNext( "--callers=", sym, windows, rowTotal ) : std::string();
    return call.empty() ? call : call + std::string( crawlScope );
}

inline int emitCallHierarchyAlt( const rw::Config& cfg, const rw::IngestResult& ing, const rw::Graph& g, const std::vector<rw::NodeId>& result,
                                const std::vector<rw::NodeId>& matches, const rw::PageWindow& pw, std::string_view sym, bool wantCallers,
                                std::size_t bodylessDefsCount, const std::string& chUnprovenAttr, const rw::CallHierarchyRows& chRows,
                                const rw::OneHopAttribution& chAttr, const rw::DefTableListing& chListing, const HopTestedPartition& chTested,
                                const std::string& chDeclinedAttr, const std::string& chValueRefsAttr, const std::string& chRootAttr, char* pab,
                                bool chDiscloseCap, const std::string& chNextAttr, const rw::RowCallSites& chSites, const std::string& chRootPrefix,
                                const char* tag, bool chSingleRoot, const rw::VrRender& chVr, const std::string& chHintCall,
                                bool chNextIsPage, const rw::DeclinedSiteCut& chDcCut, const std::vector<rw::DeclinedSiteView>& chDc,
                                const std::vector<rw::NodeId>& chClosures )
{
    using namespace rw;
    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
    const std::string chVrNext = "--uses=" + std::string( sym );
    // lane ix2-slice (IX-2 P2): the callees form's closure blocks — root closures= and the <in> blocks, absent with none
    const rw::ClosureBlocksOut chIn = rw::closureBlocks( ing, g, chClosures, chSingleRoot, chRootPrefix, /*json=*/cfg.json && !cfg.columnar, crawlScopeFlags( cfg ) );
    if( cfg.columnar )
    {
        std::vector<NodeId> page( result.begin() + pw.begin, result.begin() + pw.end );
        const std::string attr = "of=\"" + ex( sym ) + "\"" + rw::narrowedAttrXml( chRows.narrowed ) + rw::fileScopeAttrXml( chRows.fileScope ) + rw::sourceCopyAttrXml( ing, chRows.copies ) + " defs=\"" + std::to_string( matches.size() )
                               + "\" count=\"" + std::to_string( result.size() ) + "\""
                               + ( !wantCallers && bodylessDefsCount > 0 ? " bodyless_defs=\"" + std::to_string( bodylessDefsCount ) + "\"" : "" )
                               + chUnprovenAttr
                               + rw::crossKindAttrXml( chRows.crossKind )
                               + rw::defsListedAttrXml( chAttr.groups, chListing )
                               + chTested.xmlAttr
                               + chDeclinedAttr
                               + chValueRefsAttr
                               + chIn.head   // ix2-slice: closures written in of='s body (rows: the <in> blocks below)
                               + chRootAttr
                               + pageDisclosure( pab, kPageDisclosureCap, pw.end - pw.begin, result.size(), pw.end,
                                                 cfg.pageLimit, cfg.pageOffset, chDiscloseCap )
                               + rw::graphCountFloorAttrXml( g )
                               + chNextAttr;
        std::vector<char>        pageVia( page.size(), 0 );
        std::vector<char>        pageSplit( page.size(), 0 );
        std::vector<char>        pageTest( page.size(), 0 );   // TIER-FOLLOWUP: the present-only <test> column
        std::vector<std::string> pageOfDef;
        for( std::size_t i = 0; i < page.size(); ++i )
        {
            pageVia[ i ]   = chAttr.viaMacro( pw.begin + i ) != kNoNode ? char( 3 )   // BX1 FIX 2: a see-through row, <via> 3
                                                                          : hopViaCode( oneHopRowIsLink( g, matches, result[ pw.begin + i ], wantCallers ), chAttr.nameOnly( pw.begin + i ) );
            pageSplit[ i ] = chAttr.splitArm( pw.begin + i ) ? 1 : 0;
            pageTest[ i ]  = isTestSymbol( ing, page[ i ] ) ? 1 : 0;
            if( chAttr.groups.multi() )
            {
                pageOfDef.push_back( rw::ofDefColumnValue( chAttr.groups, chAttr.tokens, pw.begin + i ) );
            }
        }
        const std::string chDefRows = rw::defTableXml( ing, chAttr.groups, chListing, chRootPrefix, rw::callersDefRows( wantCallers ) );   // VERB-DEF-ROWS
        const rw::DeclinedColumnsOut chDcCols   = rw::declinedSitesColumnar( ing, page, chDc, wantCallers );   // BAND DC: the <dc> rows as <dcols> arrays
        const std::string            chDcInRows = chDcCols.block + chIn.rows;
        emitColumnarSymbolRows( stdout, ing, tag, attr, page, chRootPrefix, &chTested.testReach, nullptr,
                                rw::ColumnarRowExtras{ &pageVia, chSites.any ? &chSites.tokens : nullptr, &chSites.totals,
                                                       chAttr.groups.multi() ? &pageOfDef : nullptr, &chDefRows, &pageSplit, &chDcInRows,
                                                       nullptr, &pageTest, &chDcCols.paths } );   // + the <dcols> block and the <in> rows; TIER-FOLLOWUP: <test>
        return 0;
    }
    rw::emitTo( stdout, "{{\"of\":\"{}\"{}{},\"defs\":{},\"count\":{}", jsonStr( sym ).c_str(),
                ( chRows.narrowed.empty() ? std::string() : ",\"narrowed\":\"" + jsonStr( chRows.narrowed.front() ) + "\"" )   // GV-PATH-BIND
                    + rw::fileScopeKeyJson( chRows.fileScope ),   // X2 3b: the file a --callers=PATH answered for
                rw::sourceCopyKeysJson( ing, chRows.copies ), matches.size(), result.size() );   // CALLERS-TWO-COPY-BIND
    if( !wantCallers && bodylessDefsCount > 0 )
    {
        rw::emitTo( stdout, ",\"bodyless_defs\":{}", bodylessDefsCount );
    }
    rw::emitTo( stdout, "{}{}{}", ( rw::unprovenDefsKeyJson( chRows.unprovenDefs ) + rw::implsKeyJson( chRows.contractSeeds, chRows.implBodies ) ).c_str(),
                 rw::crossKindKeyJson( chRows.crossKind ).c_str(),
                 rw::defTableJson( ing, chAttr.groups, chListing, chRootPrefix, /*mcp=*/false, rw::callersDefRows( wantCallers ) ) );   // VERB-DEF-ROWS
    if( chSingleRoot ) { rw::emitTo( stdout, ",\"root\":\"{}\"", jsonStr( cfg.roots[0] ).c_str() ); }
    rw::emitTo( stdout, ",\"hop_tested\":{},\"hop_untested\":{}{}{}", chTested.tested, chTested.untested,
                 rw::countFieldOrEmpty( "hop_tests", chTested.tests, /*json=*/true )   // TIER-FOLLOWUP: the XML root's hop_tests=, absent at 0
                   + rw::viaMacroCappedKeyJson( ing, { chRows.viaMacroWithheld, chRows.viaMacroNext }, "--callers=" )   // lane bx2-fix2-ceiling
                   + rw::declinedCallsKeyJson( chRows.declinedCalls ) + rw::declinedSiteCutKeyJson( chDcCut )
                   + rw::declinedIfaceKeyJson( chRows.declinedIface )
                   + rw::stdMemberCallsSpelling( chRows.stdCalls, /*json=*/true )
                   + rw::unresolvedCallsSpelling( chRows.unresCalls, /*json=*/true ),   // CALLEE-GAP: the XML <unres> line
                 ( rw::valueRefsCountKeyJson( chRows.valueRefs.rows.size() ) + rw::valueRefsDepthKeyJson( ing, chRows.valueRefs.depthCut, chVr )
                   + rw::patternDispatchKeyJson( chRows.valueRefs.patternSites.size(), chRows.valueRefs.patternWideSites.size() )   // IX-3: the XML root's pattern counts
                   + rw::slotCallsKeyJson( chRows.valueRefs.slotSites.size() ) ) );   // IX-1: the XML root's slot_calls=
    rw::emitTo( stdout, "{}{}{}", pageDisclosure( pab, kPageDisclosureCap, pw.end - pw.begin, result.size(), pw.end,
                                  cfg.pageLimit, cfg.pageOffset, chDiscloseCap, kJsonPageSyntax ),
                 rw::graphCountFloorAttrJson( g ).c_str(),
                 chNextIsPage ? rw::nextFieldJson( rw::callHierarchyPageNext( wantCallers, sym, cfg.pageLimit, pw.end, false, true ) + crawlScopeFlags( cfg ) )   // #1202: the JSON twin replays the corpus
                                  + rw::nextFieldJson( chHintCall, rw::callHierarchyHintAttr( wantCallers ) )
                                  + rw::nextFieldJson( callersAllNext( wantCallers, sym, chNextIsPage, result.size(), crawlScopeFlags( cfg ) ), "all_next" )   // BAND DC
                              : std::string() );
    rw::emitTo( stdout, ",\"{}\":[", tag );
    std::vector<char> chVia( result.size(), 0 );
    bool chHasLink = false;
    std::vector<std::string> chAtKeys( result.size() );
    for( std::size_t i = pw.begin; i < pw.end; ++i )
    {
        chVia[ i ] = chAttr.viaMacro( i ) != kNoNode ? char( 0 ) : hopViaCode( oneHopRowIsLink( g, matches, result[ i ], wantCallers ), chAttr.nameOnly( i ) );
        chHasLink = chHasLink || ( chVia[ i ] == 2 );
        if( chSites.any )
        {
            chAtKeys[ i ] = rw::callSitesKeyJson( chSites.tokens[ i - pw.begin ], chSites.totals[ i - pw.begin ] );
        }
        chAtKeys[ i ] = rw::viaMacroKeyJson( ing, chAttr.viaMacro( i ) ) + chAtKeys[ i ];   // BX1 FIX 2: "via":"macro:NAME", the via slot
        chAtKeys[ i ] += rw::ofDefKeyJson( chAttr.groups, chAttr.tokens, i ) + rw::splitArmKeyJson( chAttr.splitArm( i ) );
        chAtKeys[ i ] += rw::isTestSymbol( ing, result[ i ] ) ? ",\"test\":true" : "";   // TIER-FOLLOWUP: the XML row's test="1"
        if( oneHopRowIsLink( g, matches, result[ i ], wantCallers, &g.outAnchorMiss ) )
        {
            chAtKeys[ i ] += ",\"anchor\":\"missing\"";
        }
    }
    printJsonSymbolRows( ing, result, pw.begin, pw.end, chRootPrefix, &chTested.testReach, nullptr, &chVia, &chAtKeys );
    rw::emitTo( stdout, "]{}{}{}{}}}", rw::declinedSitesJson( chDc, wantCallers, /*mcp=*/false ),
                 chIn.head + chIn.rows,   // ix2-slice: the closure blocks, JSON spelling
                 rw::valueRefsJson( ing, chRows.valueRefs, wantCallers, chVr, "vrs", chVrNext ) + rw::slotCalleesJson( ing, chRows.valueRefs.slotSites, chVr ),   // IX-1: the <vs> rows
                 chHasLink ? rw::viaLinkNoteJson() : std::string() );
    return 0;
}


// S3 GRADE-REACH: the callers verb's set= (answergrade.h gradeCallerSet over the verb's own resolution and window), when this render
// is the answer served (MainDispatch::gradeSet) in XML; "" otherwise, and "" when the selector is not one function (C1: ungraded).
inline std::string chCallerSetGrade( const MainDispatch& d, std::span<const rw::NodeId> matches, std::string_view sym, std::size_t shown, std::size_t total )
{
    const rw::Config& cfg = d.cfg;
    if( !d.gradeSet || cfg.callers.empty() || cfg.json || cfg.columnar )
    {
        return {};
    }
    const std::string_view rootDir = d.ing.realPaths.empty() && cfg.roots.size() == 1 ? std::string_view( cfg.roots[0] ) : std::string_view();
    return rw::answergrade::callerSetFields( d.ing, d.g, matches, sym, { shown, total }, rootDir );
}

std::optional<int> runCallHierarchy( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         chSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  chRootPrefix = chSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  chEsc;
    const std::string  chRootAttr   = chSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], chEsc ) ) + "\"" ) : std::string();

    // --callers=SYM / --callees=SYM: sharp 1-hop call hierarchy from the graph (in-edges = callers,
    // out-edges = callees). LSP's incomingCalls/outgoingCalls — crisper than the --around neighbourhood.
    if( !cfg.callers.empty() || !cfg.callees.empty() )
    {
        const bool             wantCallers = !cfg.callers.empty();
        std::string_view       sym         = wantCallers ? cfg.callers : cfg.callees;
        // callhierarchy.h owns the resolution, the neighbour union, the bodyless-def count and the
        // tier-then-path order — the MCP twins run the identical call, so the two surfaces cannot disagree
        // about WHICH rows the question has. GV-PATH-BIND: a callers selector refused over several fitting definitions answers as
        // the ONE source definition's own spelling (sym moves onto it; chRows.narrowed names it as typed).
        std::string               chBound;
        const CallHierarchyRows   chRows  = rw::callHierarchyRowsNarrowed( ing, g, sym, wantCallers, chBound );
        // lane ix2-slice (IX-2 P2, src/closures.h): callees only — the functions written inside the matches' bodies, any depth
        const std::vector<NodeId> chClosures = wantCallers ? std::vector<NodeId>{} : rw::ClosureIndex( ing ).closuresOf( chRows.matches );
        const std::vector<NodeId>& matches = chRows.matches;
        if( matches.empty() )
        {
            const std::string verb = std::string( wantCallers ? "--callers" : "--callees" );   // one arm, two spellings
            return refuseNotFoundWithAnswer( ing, cfg, rw::NotFoundAnswer{ wantCallers ? "callers" : "callees", { { "of", std::string( sym ) } }, {},
                                                                           rw::notFoundNear( ing, sym, notFoundGitRoot( ing, cfg ), !cfg.noCache ) },
                                             "ripwire: " + verb + " symbol not found: ", sym, verb + "=" );   // §B4.2 shared refusal
        }
        const std::vector<NodeId>& result = chRows.rows;
        if( !chRows.respelled.empty() )   // X2 3b: the spelling as typed bound nothing; say how it was read (stdout answers the bound one)
        {
            rw::emitTo( stderr, "ripwire: {}: read '{}' as '{}' (the receiver spelling binds nothing as typed)\n", wantCallers ? "--callers" : "--callees",
                        chRows.respelled, sym );
        }

        const char*       tag = wantCallers ? "callers" : "callees";
        std::vector<char> esc;
        const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };

        // A6 (survey card A6, agent-lsp): tested/untested partition — reuses the identical isTestSymbol-
        // seeded forwardReach --safe-delete/computeQMetrics already run (graph.h::testSymbolForwardReach),
        // never a second lens. A row is a partition, never a filter: count= is unchanged and every row still
        // prints; hop_tested=/hop_untested= sum to result.size() over the FULL (un-windowed) result set, the
        // same convention reaches=/impact_reaches= already use for radius_tested=/radius_untested=.
        const HopTestedPartition chTested = computeHopTestedPartition( ing, g, result );

        // Bodyless definitions (a declaration with no body) are counted by callhierarchy.h, callees-only.
        const std::size_t bodylessDefsCount = chRows.bodylessDefs;

        // H1: the decl→def widening's RESIDUE — same-named definitions this `file:name` selector could not
        // tie to the file it named, dropped rather than served (graph.h::declToDefFollowThrough). It rides
        // beside bodyless_defs= on all three dialects because it qualifies the same defs=, but WITHOUT that
        // attribute's !wantCallers gate: bodyless_defs= is callees-only because a declaration has no callees
        // to read, and nothing about an untied definition is direction-specific. Absent at zero, through the
        // shared countAttrXmlOrEmpty spelling. Without it a drop reaches the reader as a bare count="0" —
        // #63's silent zero, re-introduced by the fix for its over-count.
        // BODILESS-SEED: impls= beside it — the contract seed's implementor bodies defs= now counts (callers only; contractseed.h)
        // METAL-NAMEBOUND (gpunamebound.h): name_bound="1" first when a matched definition is a GPU entry point (callers only; count= unchanged)
        const rw::GpuNameBound chNameBound = wantCallers ? rw::gpuNameBound( ing, matches, sym, /*wantStrings=*/false, !cfg.noCache ) : rw::GpuNameBound{};
        const std::string chUnprovenAttr = std::string( rw::gpuNameBoundAttrXml( chNameBound ) ) + rw::unprovenDefsAttrXml( chRows.unprovenDefs )
                                         + rw::implsAttrXml( chRows.contractSeeds, chRows.implBodies );

        // T2 + §P8 G1: paginate the sorted result. count= stays the un-windowed total (V3 L-4: "TRUE" is the
        // word this comment used, and it contradicts the counts_floor= marker the emitter ten lines below now
        // prints — the total is true of the PAGE, never of the world); the disclosure appears only
        // when paging is active — discloseCap=false because these two verbs have NO display cap of their own
        // (an un-paginated --callers always emitted every caller), so the un-paged opening tag stays
        // byte-identical. See src/pageview.h, THE TRUNCATION VOCABULARY.
        // LB-G: the family's DEFAULT display cap (pageview.h kCallHierarchyRowCap), where these two verbs
        // had none. count= stays the un-windowed total, so the cap costs no honesty. discloseCap is the
        // answer's OWN capped state, not a constant true — these verbs shipped uncapped for their whole
        // life, and THE TRUNCATION VOCABULARY names that shape conformant (its --skill-scan precedent).
        // L8 (train 29): the cap is callHierarchyRowCap's — a total within the 1.25 x band (pageview.h) is served whole.
        // C2 (train 31): so is a CALLERS list whose estimated row bytes fit kCallersBandMaxBytes (callhierarchy.h callersByteBand,
        // whose site pass the page below reuses when it serves every row).
        rw::CallersByteBand chBand = wantCallers ? rw::callersByteBand( ing, matches, result, rw::VrRender{ chSingleRoot, chRootPrefix }, cfg.pageLimit,
                                                                           chTested.testReach, chRows.attr, g )
                                                 : rw::CallersByteBand{};
        const PageWindow  pw = pageWindow( result.size(), rw::callHierarchyRowCap( cfg.pageLimit, result.size(), chBand.rowBytes ), cfg.pageOffset );
        const bool        chDiscloseCap = ( pw.end - pw.begin ) < result.size();
        // QUALNAME-1: n="Owner.name" on a member row (memberowner.h) — the rows MF1-NX's <callers> block shares; its legend clause
        // rides exactly when a shown row carries an owner.
        const rw::MemberOwners    chOwners( ing );
        const rw::MemberOwnerRows chOwnerRows = rw::memberOwnerRows( ing, std::span<const rw::NodeId>( result ).subspan( pw.begin, pw.end - pw.begin ) );
        char              pab[ kPageDisclosureCap ];

        const auto [ chNextSelector, chNextIsBare ] = rw::callHierarchyNextSelector( ing, chRows, sym, wantCallers );
        // L8 (train 29): a callers page with rows after it hands over the NEXT PAGE as next= (the selector as typed, the caller's
        // --limit and form kept — rw::pagedNext), and the uses verb moves to uses_next=. The last page and an uncut answer keep
        // the uses verb as next=. C2 rider (train 31): a capped callees page does the same, its expand moving to expand_next=.
        const bool        chNextIsPage = pw.end < result.size();

        // CALLSITE-AT: each caller row on THIS page with its call sites as pasteable file:line tokens (editcheck.h
        // rowCallSites: the uses verb's call-role filters over the page's rows), computed once for every dialect below.
        // Callers only: a callee row's sites are the callee's own body, which is the expand next= already names.
        const std::span<const NodeId> chPage = std::span<const NodeId>( result ).subspan( pw.begin, pw.end - pw.begin );
        const rw::RowCallSites chSites = !wantCallers ? rw::RowCallSites{}
                                       : ( chBand.rowBytes > 0 && pw.begin == 0 && chPage.size() == result.size() ) ? std::move( chBand.sites )   // C2: the band's pass
                                                                                                                       : rw::rowCallSites( ing, matches, chPage, rw::VrRender{ chSingleRoot, chRootPrefix }, g );
        // CALLER-RANGE (callerrange.h): each caller row's last line, before the legend that defines e= only when a row carries it
        const std::vector<std::uint32_t> chEnds = rw::callerEndLines( ing, chPage, wantCallers && rw::callerRangeOn() && !cfg.columnar && !cfg.json );
        // attrib-multidef (defattrib.h): the definition table this page lists (every group up to the cap, else the ones its rows
        // name) and whether a row on it is a split arm of a one-group answer (Q1) — computed once for every dialect below.
        const rw::OneHopAttribution& chAttr = chRows.attr;
        std::vector<char>            chNamed;
        rw::defTableMarkNamed( chNamed, chAttr.groups, chAttr.tokens, pw.begin, pw.end );
        const rw::DefTableListing chListing = rw::defTableListing( chAttr.groups, chNamed );
        bool                      chHasSplit = false;
        for( std::size_t i = pw.begin; i < pw.end && !chHasSplit; ++i )
        {
            chHasSplit = chAttr.splitArm( i );
        }
        // lane declined-sites (declinedsites.h): the <dc> rows — the declined call SITES declined_calls= counts, in callhierarchy.h's
        // served order, cut at the default cap (--limit raises it; dc_next= names that call) — computed once for every dialect below.
        const rw::DeclinedSiteCut chDcCut = rw::declinedSiteCut( chRows.declinedSites.size(), cfg.pageLimit, wantCallers ? "--callers=" : "--callees=", sym,
                                                                 std::size_t( effectiveRowCap( cfg.pageLimit, rw::kCallHierarchyRowCap ) ), cfg.columnar,
                                                                 crawlScopeFlags( cfg ) );   // #1202: dc_next= replays the corpus
        const std::vector<rw::DeclinedSiteView> chDc =
            rw::declinedSiteViews( ing, g, std::span<const std::uint32_t>( chRows.declinedSites ).first( chDcCut.shown ), wantCallers, matches, chAttr.groups,
                                   rw::VrRender{ chSingleRoot, chRootPrefix }, cfg.legend == "full" );
        const std::string chDcRows = rw::declinedSitesXml( chDc, wantCallers );
        // BAND DC (DC2): the complete call a windowing callers root names (all_next=); "" on a page that is the whole answer
        const std::string chAllNext = callersAllNext( wantCallers, sym, chNextIsPage, result.size(), crawlScopeFlags( cfg ) );
        // S3 GRADE-REACH (answergrade.h gradeCallerSet): the served callers answer's set= grade on its root, XML; none when the
        // selector is not one function (C1) or the grade is off / this render is a --for block's (MainDispatch::gradeSet)
        const std::string chGrade = chCallerSetGrade( d, matches, sym, pw.end - pw.begin, result.size() );

        // §H4 §3.4: the FIRST legend these two verbs have ever shipped (0 bytes before — which is why every
        // one of their root attributes sits in test/legendcoverage_baseline.txt), and the floor marker that
        // is the round's honest half. ONE opener for both forms, printed BEFORE the format branches so the
        // columnar and default shapes carry the same disclosure, all but the tested lens's reading, which names
        // its form's shape (kTestedColumnLegend: the columnar array prints 0). JSON has no comment-node analogue, so
        // there the marker travels as the counts_floor key on the root object instead.
        // V1 fix (verifier finding 3): bodyless_defs= is callees-only (main.cpp gates the attribute itself
        // behind !wantCallers a few lines up), so its defining sentence rides along only on the callees
        // form — a --callers call no longer pays for vocabulary it can never emit. The wantCallers branch
        // lives in rw::callHierarchyLegendOpen (graphlegend.h), not here, so it does not add to this
        // already-large dispatcher's own complexity.
        if( !cfg.json )
        {
            // M12: under multi-root this verb carries no root= at all (correctly — no single root exists)
            // and, before this, disclosed nothing about the `<label>/` prefix every p= below carries.
            // #60: exactly when a module-scope owner is on THIS page — the emitter's own condition, so a
            // page without one pays 0 bytes for the clause.
            // …or when the SELECTOR itself resolved to one: `--callees=path:<file-scope>` spells the name in
            // of= and answers with ordinary rows, so the kind still needs its reading in that document.
            const bool chHasModScope = anyModuleScopeRow( ing, chPage ) || anyModuleScopeRow( ing, matches );
            // FE-B: exactly when a row on THIS page is via="name"
            bool chHasVia = false, chHasImpl = false;
            bool chHasLink = false, chHasMacro = false;
            for( std::size_t i = pw.begin; i < pw.end; ++i )
            {
                const bool macroRow = chAttr.viaMacro( i ) != kNoNode;   // BX1 FIX 2: its via="macro:" replaces via="name"
                chHasMacro = chHasMacro || macroRow;
                chHasVia  = chHasVia || ( chAttr.nameOnly( i ) && !macroRow );   // FE-B's via="name": every edge to the matches by name (defattrib.h, one pass)
                chHasImpl = chHasImpl || chAttr.viaImpl( i );   // lane L6: via="impl", the one implementor in the tree
                chHasLink = chHasLink || oneHopRowIsLink( g, matches, result[ i ], wantCallers );
            }
            const bool chHasMiss = rw::pageHasAnchorMiss( g, matches, result, pw.begin, pw.end, wantCallers );
            chHasVia = chHasVia || rw::closureBlocksAnyVia( ing, g, chClosures );   // ix2-slice: a closure block's row may carry it too
            // TIER-FOLLOWUP: the test tier's clause beside the partition it splits, exactly when hop_tests= rides
            const std::string chOpen = rw::callHierarchyLegendOpen( wantCallers, chNextIsBare, cfg.columnar, chNextIsPage,
                                                                    rw::anyAssertedRowIn( ing, chTested.testReach, result, pw.begin, pw.end ) )
                                     + rw::hopTestTierLegend( chTested.tests, cfg.columnar, rw::anyTestRowIn( ing, result, pw.begin, pw.end ) );
            rw::emitTo( stdout, "{}{}{}{}{}{}{}-->{}{}", chOpen.c_str(),
                         rw::capLegendClause( rw::computePageDisclosure( pw.end - pw.begin, result.size(), pw.end,
                                                                        cfg.pageLimit, cfg.pageOffset, chDiscloseCap ).active ),
                         std::string( rw::allNextLegend( chAllNext ) )   // BAND DC: exactly when the root carries all_next=
                           + rw::declinedCallsLegendForRows( chRows.declinedCalls > 0, g.gateDeclinedCalls > 0, g.stdMemberDeclinedCalls > 0, !chDc.empty(),
                                                           !wantCallers && rw::inertDeclinedMadeBy( g, matches ) > 0 )   // exactly when the root carries declined_calls=; the inert sentence only where THESE definitions made an inert quoted site
                           + rw::declinedSitesLegend( rw::declinedSitesLegendFlags( chDc, wantCallers, chDcCut, cfg.columnar ) ),   // and the <dc> rows, exactly when one rides
                         std::string( rw::declinedIfaceLegend( chRows.declinedIface > 0 ) ) + rw::viaImplLegend( chHasImpl )   // likewise, exactly when declined_iface= / a via="impl" row is there
                           + rw::stdMemberCallsLegend( chRows.stdCalls.calls > 0 && !cfg.columnar )   // and when the <stdm> line is (XML only)
                           + rw::unresolvedCallsLegend( chRows.unresCalls.calls > 0 && !cfg.columnar ),   // CALLEE-GAP: likewise the <unres> line
                         ( rw::gpuNameBoundLegend( chNameBound, rw::GpuNameBoundVerb::Callers )    // METAL-NAMEBOUND: exactly when name_bound= is there
                           + rw::unprovenDefsLegend( chRows.unprovenDefs > 0 )      // H1: likewise, exactly when unproven_defs= is there
                           + rw::implsLegend( chRows.contractSeeds > 0 )                           // BODILESS-SEED: likewise for impls=
                           + rw::crossKindLegend( !chRows.crossKind.empty() )                      // hono-07: likewise for cross_kind=
                           + rw::viaNameLegend( chHasVia, false, cfg.columnar )                   // FE-B: likewise for via="name"
                           + rw::viaMacroLegend( chHasMacro ) + rw::viaMacroCappedLegend( chRows.viaMacroWithheld > 0 )   // BX1 FIX 2; the ceiling's disclosure
                           + rw::viaLinkLegend( chHasLink )
                           + rw::defTableLegend( { .table = chAttr.groups.multi(), .cut = chListing.cut, .sole = wantCallers && chAttr.groups.size() == 1 } )   // attrib-multidef; VERB-DEF-ROWS
                           + rw::untiedDeclLegend( wantCallers && !chAttr.groups.unattributed.empty() )   // BX1 FIX 7: exactly when the table lists one
                           + rw::splitArmLegend( chHasSplit )
                           + rw::memberOwnerLegendFor( chOwnerRows ) ).c_str(),   // QUALNAME-1: likewise, exactly when a shown row names its owner
                         ( std::string( rw::modScopeLegend( chHasModScope ) )   // #60: likewise, exactly when a t="modscope" row is
                           + std::string( chGrade.empty() ? std::string_view() : rw::answergrade::kCallersSetLegend )   // S3 GRADE-REACH: exactly when set= rides
                           + rw::callSitesAtLegend( chSites.any, chSites.anyCut, rw::kCallSitesPerRowCap )   // CALLSITE-AT: likewise for sites_at=/sites_total=
                           + std::string( rw::callerEndLegend( chEnds ) ) ).c_str(),   // CALLER-RANGE: likewise for e=
                         ( rw::graphCountDisclosure( rw::graphGaugeClauses( g ) ) + rw::valueRefsLegend( !chRows.valueRefs.rows.empty(), wantCallers )
                           + rw::valueRefsDepthLegendFor( chRows.valueRefs )   // exactly when the root carries the depth disclosure
                           + rw::patternDispatchLegend( !chRows.valueRefs.patternSites.empty() || !chRows.valueRefs.patternWideSites.empty(), wantCallers )
                           + std::string( rw::slotJoinLegend( wantCallers ? chRows.valueRefs.slotCallers : !chRows.valueRefs.slotSites.empty(), wantCallers, wantCallers && chRows.valueRefs.slotCands ) )   // IX-1: exactly when a slot join rides
                           + std::string( rw::closureBlocksLegend( !chClosures.empty() ) ) + std::string( rw::narrowedVerbLegend( !chRows.narrowed.empty() ) )
                           + std::string( rw::fileScopeVerbLegend( !chRows.fileScope.empty() ) )   // X2 3b: exactly when file= rides
                           + std::string( rw::sourceCopyLegend( !chRows.copies.empty() ) ) ).c_str(),   // IX-3: exactly when pattern_dispatch= rides; ix2-slice: exactly when an <in> block rides
                         rw::rootRelPathsLegend( chSingleRoot ),
                         rw::multiRootTableLegend( ing.rootLabels.size() >= 2 ) );
            if( cfg.columnar && chHasLink )
            {
                rw::emitTo( stdout, "<!-- {}-->", rw::kViaLinkColumnarClause );
            }
            if( cfg.columnar && chHasMacro )
            {
                rw::emitTo( stdout, "<!-- {}-->", rw::kViaMacroColumnarClause );   // BX1 FIX 2: <via> 3
            }
            if( chHasMiss )
            {
                rw::emitTo( stdout, "<!-- {}-->", rw::kAnchorMissLegend );
            }
        }

        // P3 (L7, nextverb.h): ONE follow-up, shared with MCP. Callers preserve SELECTOR unless a narrowed
        // selector has declined calls: the shared derivation then names their wider bare-name site list.
        // Callees keep expand on the original selector; nextFlag retains quoting and the 120-byte contract.
        // #1202: every continuation this answer prints replays the crawl scope, so the page it names is a page
        // of the same corpus (the scope is empty at the defaults, so a default run's bytes do not move).
        const std::string chScope = crawlScopeFlags( cfg );
        const std::string chHintCall = rw::nextFlag( wantCallers ? "--uses=" : "--expand=", chNextSelector ) + chScope;
        const std::string chNextAttr = ( chNextIsPage
            ? rw::nextAttrXml( rw::callHierarchyPageNext( wantCallers, sym, cfg.pageLimit, pw.end, cfg.columnar )
                               + ( wantCallers ? reportSwitchNext( cfg ) : std::string() ) + chScope )   // I6: a spelled --answer-grade= continues
                + rw::nextAttrXml( chHintCall, rw::callHierarchyHintAttr( wantCallers ) )
            : rw::nextAttrXml( chHintCall ) )
            + rw::nextAttrXml( chAllNext, "all_next" );   // BAND DC: a windowing root names the complete call
        // The tier-3 declines count= does not include (callhierarchy.h), on every dialect; absent at zero.
        const std::string chDeclinedAttr = rw::viaMacroCappedAttrXml( ing, { chRows.viaMacroWithheld, chRows.viaMacroNext }, "--callers=", chScope )   // lane bx2-fix2-ceiling
                                         + rw::declinedCallsAttrXml( chRows.declinedCalls ) + rw::declinedSiteCutAttrXml( chDcCut )   // + the <dc> cut, beside the count it cuts
                                         + rw::declinedIfaceAttrXml( chRows.declinedIface );
        // Reference-as-value round: value_refs= beside count= (never in it), absent at zero; the <vrs> window after the rows.
        const rw::VrRender   chVr { chSingleRoot, chRootPrefix };
        const std::string    chValueRefsAttr = ( rw::valueRefsCountAttrXml( chRows.valueRefs.rows.size() ) + rw::valueRefsDepthAttrXml( ing, chRows.valueRefs.depthCut, chVr )   // + the depth cut that makes it a floor
                                                 + rw::patternDispatchAttrXml( chRows.valueRefs.patternSites.size(), chRows.valueRefs.patternWideSites.size() )   // IX-3: template lookups, never in count=
                                                 + rw::slotCallsAttrXml( chRows.valueRefs.slotSites.size() ) );   // IX-1: calls through a struct field, never in count=
        const std::string chVrNext = "--uses=" + std::string( sym );
        if( cfg.columnar || cfg.json )
        {
            return emitCallHierarchyAlt( cfg, ing, g, result, matches, pw, sym, wantCallers, bodylessDefsCount, chUnprovenAttr, chRows,
                                          chAttr, chListing, chTested, chDeclinedAttr, chValueRefsAttr, chRootAttr, pab, chDiscloseCap, chNextAttr,
                                          chSites, chRootPrefix, tag, chSingleRoot, chVr, chHintCall, chNextIsPage, chDcCut, chDc, chClosures );
        }
        // lane ix2-slice (IX-2 P2): the callees form's closure blocks — root closures= and the <in> blocks, absent with none
        const rw::ClosureBlocksOut chIn         = rw::closureBlocks( ing, g, chClosures, chSingleRoot, chRootPrefix, /*json=*/false, crawlScopeFlags( cfg ) );
        const std::string&         chClosuresAttr = chIn.head;
        const std::string&         chInRows       = chIn.rows;

        // §P10.6: defs= = resolved definitions this name matched (matches.size()) — the rows below UNION the
        // neighbors of every def, which --uses/--impact already disclose and these two verbs silently hid.
        rw::emitTo( stdout, "<{} of=\"{}\"{}{} defs=\"{}\" count=\"{}\"{}", tag, ex( sym ).c_str(), rw::narrowedAttrXml( chRows.narrowed ) + rw::fileScopeAttrXml( chRows.fileScope ),
                    rw::sourceCopyAttrXml( ing, chRows.copies ), matches.size(), result.size(),
                    chRootAttr.c_str() );   // GV-PATH-BIND: narrowed= beside the of= it qualifies; CALLERS-TWO-COPY-BIND: copy_p= / copy_next=
        if( !wantCallers && bodylessDefsCount > 0 )
        {
            rw::emitTo( stdout, " bodyless_defs=\"{}\"", bodylessDefsCount );
        }
        rw::emitTo( stdout, "{}{}{}{}{}{}", chUnprovenAttr.c_str(), rw::crossKindAttrXml( chRows.crossKind ).c_str(),   // H1's residue; hono-07's cross_kind=
                     rw::defsListedAttrXml( chAttr.groups, chListing ),                                             // attrib-multidef: a cut table says so
                     chTested.xmlAttr.c_str(), chDeclinedAttr.c_str(), chValueRefsAttr + chClosuresAttr );       // then A6's partition, the declines, the value uses, the closures
        rw::emitTo( stdout, "{}{}{}{}>", pageDisclosure( pab, sizeof( pab ), pw.end - pw.begin, result.size(), pw.end,
                                    cfg.pageLimit, cfg.pageOffset, chDiscloseCap ),
                     rw::graphCountFloorAttrXml( g ).c_str(),
                     chNextAttr.c_str(), chGrade );   // P3 (L7): callers → the SITES (--uses=SELECTOR, spelling mirrored); callees → the body (--expand=SYM)
        rw::writeMultiRootTable( stdout, ing );   // M12: the roots list this element's own root= cannot carry
        rw::emitRaw( stdout, rw::defTableXml( ing, chAttr.groups, chListing, chRootPrefix, rw::callersDefRows( wantCallers ) ).c_str() );   // attrib-multidef: the groups the rows name, by ix=; VERB-DEF-ROWS: one group too on --callers
        for( std::size_t i = pw.begin; i < pw.end; ++i )
        {
            const Symbol&           s  = ing.symbols[ result[i] ];
            const std::string_view  rp = chSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ s.fileId ], chRootPrefix ) : std::string_view( ing.files[ s.fileId ] );
            // A6: tested="1" only (never a literal 0) — the same absence-meaningful convention tested=
            // already follows everywhere else (serialize.h/verbs_for.h), so an untested row costs 0 bytes.
            rw::emitTo( stdout, "<s t=\"{}\" n=\"{}\" p=\"{}:{}\"{}{}{}{}{}{}{}/>", symTag( s.kind ), ex( rw::qualifiedMemberName( chOwners, s ) ).c_str(), ex( rp ).c_str(), s.line,
                         rw::callerEndAttrXmlAt( chEnds, i - pw.begin ),   // CALLER-RANGE: e= beside the start line p= carries
                         macroRoleAttr( s.kind ), rw::radiusTierRowAttrXml( ing, chTested.testReach, result[i] ),   // TIER-FOLLOWUP: tested="1" | test="1" | nothing
                         chAttr.viaMacro( i ) != kNoNode ? rw::viaMacroAttrXml( ing, chAttr.viaMacro( i ) )   // BX1 FIX 2: a see-through row
                         : std::string( viaEdgeAttr( chAttr.nameOnly( i ), oneHopRowIsLink( g, matches, result[ i ], wantCallers ) ) )
                           + viaImplAttr( chAttr.viaImpl( i ) )   // lane L6: via="impl"
                           + anchorMissAttr( oneHopRowIsLink( g, matches, result[ i ], wantCallers, &g.outAnchorMiss ) ),
                         rw::splitArmAttrXml( chAttr.splitArm( i ) ), rw::ofDefAttrXml( chAttr.groups, chAttr.tokens, i ),   // attrib-multidef
                         chSites.any ? rw::callSitesAttrXml( chSites.tokens[ i - pw.begin ], chSites.totals[ i - pw.begin ] ) : std::string() );   // CALLSITE-AT
        }
        rw::emitTo( stdout, "{}{}{}{}</{}>", rw::stdMemberCallsSpelling( chRows.stdCalls, /*json=*/false )   // the declined standard-member calls, after the rows
                                               + rw::unresolvedCallsSpelling( chRows.unresCalls, /*json=*/false ),   // CALLEE-GAP: the unbound in-tree names
                     chDcRows,                                                                                // and each declined call SITE (<dc>)
                     chInRows,                                                                                // ix2-slice: each closure's own callees (<in>)
                     rw::valueRefsXml( ing, chRows.valueRefs, wantCallers, chVr, chVrNext )
                       + ( wantCallers                  ? rw::patternDispatchXml( ing, chRows.valueRefs.patternSites, chVr )
                           : chRows.valueRefs.patternSites.empty() ? std::string()
                                                         : rw::patternCalleesXml( ing, rw::PatternIndex( ing, rw::ValueRefIndex( ing ) ), chRows.valueRefs.patternSites, chVr ) )
                       + rw::slotCalleesXml( ing, chRows.valueRefs.slotSites, chVr )   // IX-1: calls through a struct field (callees only)
                       + ( wantCallers ? rw::renderDottedStrings( ing, matches ) : std::string() ), tag );   // STRING-IMPORT: strings naming a target; never a caller row or a count
        return 0;
    }
    return std::nullopt;
}

// USES-GQ-NEXT: a --graph-query page that stops short of its last row (end < total) names the next page as one pasteable call: the
// same expression, a non-default --top-k and the crawl-scope flags ride; "" on the last page.
inline std::string graphQueryNext( const rw::Config& cfg, std::size_t end, std::size_t total )
{
    if( end >= total )
    {
        return {};
    }
    // a SPELLED --top-k rides (topKExplicit), so an explicit --top-k=200 is kept too; the default is the next page's default
    const std::string topK = cfg.topKExplicit ? " --top-k=" + std::to_string( cfg.topK ) : std::string();
    // the expression in its single-quoted form (query.h singleQuotedLiterals): a "-quoted literal would print as &quot; in the
    // "-delimited attribute and fail when the raw text is pasted; ' prints raw (nextverb.h appendNextValueXml)
    return rw::pagedNext( rw::nextFlag( "--graph-query=", rw::query::singleQuotedLiterals( cfg.graphQuery ) ) + topK + crawlScopeFlags( cfg ),
                          cfg.pageLimit, end );
}

// #1027: the reading of the row metrics, owed only by a query that tested one (pageClauses' trailing-space form), so a query with
// no cx()/ccx()/fanin() filter keeps its rows and this clause off (its full legend still names ccx among the filters, +4 B).
inline const char* graphQueryMetricsLegend( std::uint8_t tested ) noexcept
{
    return tested != 0 ? "A query that ran fanin() prints in= (callers) on every row; cx() or ccx() prints cx= or ccx= on every fn/method row. " : "";
}

// #1027: a --graph-query row's metrics, only those the query's filters tested (Eval::testedMetrics), so a result can be sorted by
// the number it was cut on and a plain query pays no bytes for them: in= for fanin() (the same in-edge row it counts), cx= for
// cx(), ccx= for ccx(). Named and ordered as rowMetricsAttrs writes them for --metrics, which stays the place for the full set.
// cx=/ccx= ride a function or method row only, the kinds the complexity walk measures, so a class never carries a 0 it cannot have.
inline std::string graphQueryRowMetrics( const rw::Graph& g, rw::NodeId id, const rw::Symbol& s, std::uint8_t tested )
{
    std::string attrs;
    if( tested & rw::query::kQueryTestsFanin )
    {
        const auto* ro = g.inEdges.rowOffsets();
        attrs += std::format( " in=\"{}\"", ro[id + 1] - ro[id] );
    }
    if( s.kind == rw::SymKind::Function || s.kind == rw::SymKind::Method )
    {
        if( tested & rw::query::kQueryTestsCx )
        {
            attrs += std::format( " cx=\"{}\"", s.cx );
        }
        if( tested & rw::query::kQueryTestsCcx )
        {
            attrs += std::format( " ccx=\"{}\"", s.ccx );
        }
    }
    return attrs;
}

// The --graph-query evaluator, with doc() served: the comment or docstring of each node it filters (symboldoc.h).
inline rw::query::Eval graphQueryEval( const rw::IngestResult& ing, const rw::Graph& g, const rw::Config& cfg )
{
    rw::query::Eval ev( ing, g, cfg.graphQuery );
    ev.docOf = rw::docTextLookup( ing, cfg.maxFileBytes );
    return ev;
}

std::optional<int> runGraphQuery( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         gqSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  gqRootPrefix = gqSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();

    // --graph-query=EXPR (ABS-5): composable node-set operators over the call graph — a FIXED, closed set
    // (sources name()/all; filters kind/cx/fanin/file/layer/doc; bounded transitive-closure callers()/callees(); set
    // joins and/or/not). NOT a Datalog engine. Evaluates to a deterministic sorted node-set, serialized like
    // --callers so the agent can compose questions the fixed verbs did not pre-anticipate.
    if( !cfg.graphQuery.empty() )
    {
        query::Eval         ev = graphQueryEval( ing, g, cfg );
        std::vector<NodeId> result = ev.run();
        if( !ev.ok )
        {
            query::reportGraphQueryRefusal( ing, g, cfg.graphQuery, ev.err );   // CLI-ERRORS: + the nearest valid form when one parses
            return 1;
        }
        // §P0.5b: a name() literal matching NO indexed symbol is a typo — refuse it the way the eleven other
        // symbol-taking verbs do, with the shared did-you-mean. Only the literal is judged: a name that does
        // resolve while the composed query legitimately selects nothing still reports count="0" below.
        if( !ev.unresolvedNames.empty() )
        {
            const std::string& missingName = ev.unresolvedNames.front();
            rw::emitTo( stderr, "{}\n", withDidYouMean( ing, missingName,
                          "ripwire: --graph-query: name(\"" + missingName + "\") matches no symbol in the indexed tree" ).c_str() );
            return 1;
        }
        // Rank the matched set by importance (PageRank) so a BROAD query leads with what matters, and cap it
        // to --top-k (default 200). A node-set query like kind(all,fn) can match the whole graph; emitting all
        // of it is a token bomb, so we never dump more than --top-k and report the true total. Order is
        // (rank desc, id asc) — the id tie-break makes the top-K deterministic, exactly as the default map.
        const auto [ rank, prIters, prConverged ] = rankGraph( g );
        const rw::RankDisclosure prD{ prIters, prConverged, true };   // W2-F: this listing IS PageRank-ordered
        const std::size_t        total = result.size();
        std::sort( result.begin(), result.end(), [ & ]( NodeId a, NodeId b )
                   {
            if( rank[a] != rank[b] ) { return rank[a] > rank[b];
}
            return a < b; } );
        // §P15/§P16: result is now a real, deterministically-ordered (rank desc, id asc) row list — --limit
        // overrides the --top-k display cap exactly like --graph-query's siblings' packTopN/effectiveRowCap
        // composition, and --offset finally pages past it. count= stays the un-windowed total, unaffected by
        // either — a floor over the modelled graph, never an exhaustive one (counts_floor=, V3 L-4).
        const int         gqHistCap = cfg.topK > 0 ? cfg.topK : int( total );
        const PageWindow  gqPw      = pageWindow( total, effectiveRowCap( cfg.pageLimit, gqHistCap ), cfg.pageOffset );
        const std::size_t keep      = gqPw.end - gqPw.begin;

        std::vector<char> esc;
        const auto ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
        const std::string gqNext = graphQueryNext( cfg, gqPw.end, total );
        emitGraphQueryLegend( g, prD, std::string( graphQueryMetricsLegend( ev.testedMetrics ) ) + modScopeRowsLegend( ing, std::span<const NodeId>( result ).subspan( gqPw.begin, keep ) )
                                          + rw::pageNextLegend( !gqNext.empty() ) );
        // §P8 vocabulary (see src/pageview.h, THE TRUNCATION VOCABULARY): count= is the true total and
        // shown= the --top-k slice, but capped= was missing — so a caller reading a 200-row answer had to
        // know the default top-k to tell a complete result from a truncated one. Rule 3: the bit is always
        // emitted alongside shown=, so "no capped attribute" is never something a parser must interpret.
        char gqAb[ kPageDisclosureCap ];
        const std::string gqRootAttr = gqSingleRoot ? ( " root=\"" + ex( cfg.roots[0] ) + "\"" ) : std::string();
        rw::emitTo( stdout, "<query expr=\"{}\" count=\"{}\"{}{}{}{}{}>",
                     ex( cfg.graphQuery ).c_str(), total,
                     pageDisclosure( gqAb, sizeof( gqAb ), keep, total, gqPw.end, cfg.pageLimit, cfg.pageOffset, true ),
                     rw::graphCountFloorAttrXml( g ).c_str(), gqRootAttr.c_str(), rw::renderDisclosure( prD, rw::DiscloseAs::XmlAttrs ).c_str(),
                     rw::nextAttrXml( gqNext ) );   // USES-GQ-NEXT: the next page, on a cut page only
        for( std::size_t ri = gqPw.begin; ri < gqPw.end; ++ri )
        {
            const NodeId            c  = result[ ri ];
            const Symbol&           s  = ing.symbols[c];
            const std::string_view  rp = gqSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ s.fileId ], gqRootPrefix ) : std::string_view( ing.files[ s.fileId ] );
            rw::emitTo( stdout, "<s t=\"{}\" n=\"{}\" p=\"{}:{}\"{}/>",
                         symTag( s.kind ), ex( s.name ).c_str(), ex( rp ).c_str(), s.line, graphQueryRowMetrics( g, c, s, ev.testedMetrics ) );
        }
        rw::emitTo( stdout, "</query>" );
        return 0;
    }
    return std::nullopt;
}

// §P10.2: --uses' selector-parsing seam, factored out so the file:name fix adds a new small symbol
// instead of growing the already-hot runUses. fileQualified excludes a canonical id ("::") — that spelling
// takes scopeNarrowed instead (issue #164): the resolved defs share one name, and the call role narrows to
// it through usesChosenCallers exactly as a file:name selector does. siteMatchName filters sites (name-only,
// can't split per-def); suggestName is the NAME half for did-you-mean (--expand/--outline's Lane H rule), so a
// "file:" prefix never again poisons the suggester (the constant "srcmut_sigchange" bug). defsOfName is the
// un-narrowed def count for the disclosure attribute — meaningful only when the answer narrowed.
struct UsesSelector
{
    bool                      fileQualified;
    bool                      scopeNarrowed;
    std::string_view          siteMatchName;
    std::string_view          suggestName;
    std::size_t               defsOfName;
    std::vector<rw::NodeId>   elixirDefs;
    // XF-ALIAS-HOP: set, these replace siteMatchName — any of several names (sorted) matched in the ONE reference pass (the alias
    // spellings of a definition), anyOfTags[k] riding the site that matched anyOfNames[k] as UseSite::viaAlias
    std::span<const std::string_view> anyOfNames{};
    std::span<const rw::NodeId>       anyOfTags{};
};

// Issue #164: the site-match name for a "::" spelling, read off the RESOLVED defs, never off the spelling.
// Every "::" tier keys on the trailing name (the canonical tier tail-matches path::scope::name, the scope
// tier matches s.name plus a scope suffix), so a non-empty resolution shares ONE name — but only the defs
// prove it (an Elixir arity suffixes the name: f/1 and f/2 are different site-match keys). Mixed names keep
// today's whole-spelling key, which matches nothing, rather than a strip-and-match the precision controls
// forbid. Bounds-checked: a def id past the symbol table cannot name anything.
inline bool commonDefsName( const rw::IngestResult& ing, std::span<const rw::NodeId> defs, std::string_view& nameOut )
{
    if( defs.empty() )
    {
        return false;
    }
    if( defs[ 0 ] >= ing.symbols.size() )
    {
        return false;
    }
    nameOut = ing.symbols[ defs[ 0 ] ].name;
    for( std::size_t defIndex = 1; defIndex < defs.size(); ++defIndex )
    {
        if( defs[ defIndex ] >= ing.symbols.size() || ing.symbols[ defs[ defIndex ] ].name != nameOut )
        {
            return false;
        }
    }
    return true;
}
// Which SCOPE-QUALIFIED spellings narrow like a file:name selector. "::" is the canonical id's own separator and no
// indexed name holds it, so a common defs name is proof enough. A DOT is a member separator too — langfacts.h
// memberSeparator defaults to "." (Python, JS/TS, Java, Kotlin, Go, Swift, C#) — and the dotted form is the one
// --impact rows and --callers' own next= hand the reader. Pre-fix it fell to the whole-spelling key below, so no
// reference (names are always bare) could carry it and every site vanished into a silent count="0": --uses=Widget.arrange
// answered count="0" where --uses=Widget::arrange answered count="9", and --safe-delete printed callers="13" uses="0" in
// one element. That is the defect the @-spec arm's own comment records (atcheck (13b)), in the arm next door.
// "HOLDS A DOT" IS NOT THE GUARD. A dot also lives inside plain NAMES: a flat JSON config key is indexed as
// `lodash.merge` and an Elixir module as `Outer.Inner` (measured on test/jsonfix and test/elixirnamearityfix — both
// RESOLVE, so a bare-dot guard would have added the narrowing disclosure, and the call-role narrowing, to two answers
// that are already right). So a dot narrows only when it ACTED as the separator in THIS resolution: the defs' shared
// name is the spelling's last dot-separated segment. A name that IS the whole spelling keeps the plain-key arm, bytes
// included. Read off the RESOLVED defs, never off the spelling, so a wrong scope (Nope::ctwin, Nope.ctwin) and a member
// spelling backed by no symbol both leave the flag clear and are served exactly as before. `nameOut` is meaningful only
// on a true return — the caller's else arm overwrites it with the whole spelling, which the "::" arm has always relied on.
inline bool usesScopeSpellingNarrows( const rw::IngestResult& ing, std::string_view sym, std::span<const rw::NodeId> defs,
                                      bool allDefsElixir, std::string_view& nameOut )
{
    const bool        hasColonScope = sym.find( "::" ) != std::string_view::npos;
    const std::size_t dot           = sym.rfind( '.' );
    const bool        hasDotScope   = dot != std::string_view::npos && dot > 0 && dot + 1 < sym.size();
    if( ( !hasColonScope && !hasDotScope ) || allDefsElixir || !commonDefsName( ing, defs, nameOut ) )
    {
        return false;
    }
    return hasColonScope || sym.substr( dot + 1 ) == nameOut;
}
inline UsesSelector resolveUsesSelector( const rw::IngestResult& ing, std::string_view sym, std::span<const rw::NodeId> defs )
{
    UsesSelector u{};   // both narrowing flags start false; every arm below sets what it means
    u.elixirDefs = rw::resolveAllByNameQualified( ing, sym );
    std::erase_if( u.elixirDefs, [ & ]( rw::NodeId node ) { return ing.symbols[ node ].lang != rw::Lang::Elixir; } );
    // Every resolved def Elixir? Then `defs` (the caller's resolution of the same spelling) is the same
    // population as u.elixirDefs. Both surfaces already answer that population correctly through the
    // Elixir resolver path (usesText's elixirDefs, mirrored above), so scopeNarrowed must NOT fire for it —
    // narrowing here would key the site scan on the bare trailing name and silently drop the very
    // arity-suffixed references (f/1 vs f/2) the Elixir resolver exists to keep apart (elixirsemanticcheck).
    const bool allDefsElixir = !defs.empty() && u.elixirDefs.size() == defs.size();
    if( !sym.empty() && sym.front() == '@' )
    {
        // @FILE:LINE line-seed: the site scan matches NAMES, so the seed must rebind to the innermost
        // enclosing definition's name — pre-fix the raw @-spec was the match key and every site vanished
        // into a silent count="0" (atcheck (13b)). fileQualified=true so the call-role sites narrow to the
        // seed's own def (usesChosenCallers), exactly the file:name semantics the seed is sugar for.
        const rw::AtSeed seed = rw::resolveAtSeed( ing, sym.substr( 1 ) );
        if( seed.fault == rw::AtFault::None )
        {
            const std::string& seedName = ing.symbols[ seed.chain.back() ].name;
            u.fileQualified = true;
            u.siteMatchName = seedName;
            u.suggestName   = seedName;
            u.defsOfName    = rw::resolveAllByName( ing, seedName ).size();
            return u;
        }
        // faulted seed: leave the (unmatchable) spec as the key so defs and sites stay empty and the
        // qualified-refusal arm fires — selectorFaultClause's @-arm speaks the diagnosis. Never external="1".
        u.fileQualified = true;
        u.siteMatchName = sym;
        u.suggestName   = sym;
        u.defsOfName    = 0;
        return u;
    }
    u.fileQualified = sym.find( "::" ) == std::string_view::npos && sym.find( ':' ) != std::string_view::npos;
    std::string_view file;
    if( u.fileQualified )
    {
        rw::splitQualifiedSpec( sym, file, u.siteMatchName );
    }
    else if( usesScopeSpellingNarrows( ing, sym, defs, allDefsElixir, u.siteMatchName ) )
    {
        // A "::" spelling — or a DOT-qualified member spelling whose dot acted as the separator
        // (usesScopeSpellingNarrows) — whose defs share one name narrows exactly like a file:name selector:
        // the site scan matches that name, and the call role narrows to the defs through usesChosenCallers. Set
        // only on a non-empty, single-named resolution, so a wrong scope (Nope::ctwin, Nope.ctwin) keeps the
        // whole-spelling key and the generic refusal's bytes. A member spelling backed by no symbol
        // (empty defs) never sets the flag, so memberUsesArm still serves it upstream exactly as today.
        // An all-Elixir resolution is excluded (see allDefsElixir above) and falls to the plain-key arm
        // below, keeping it byte-identical to main.
        u.scopeNarrowed = true;
    }
    else
    {
        u.siteMatchName = sym;
    }
    rw::splitQualifiedSpec( sym, file, u.suggestName );
    u.defsOfName = ( u.fileQualified || u.scopeNarrowed ) ? rw::resolveAllByName( ing, u.siteMatchName ).size() : defs.size();
    return u;
}

// §A6b: the file:name qualifier must narrow the ANSWER, not just the label. Pre-fix it narrowed defs= alone,
// so --uses=src/notes.h:empty and --uses=src/scipoverlay.h:empty returned byte-identical 1211-row sets — the
// selector looked honoured and was not. What CAN be narrowed soundly is the CALL role: a call site's resolved
// target is exactly what the call graph already records, so "keep the call sites whose enclosing symbol has a
// resolved edge to one of the chosen defs" is --callers' own narrowing read in the other direction — same
// relation, same evidence, no new guess. read/write/import/extends carry no resolution at all (a Reference
// holds a NAME), so they stay name-matched and the header says so.
//
// Returns a per-enclosing-symbol flag array (indexed by NodeId), never a set of sites: the ONE pass over
// ing.references that collects sites then tests membership in O(1), instead of re-walking the graph per site.
inline std::vector<char> usesChosenCallers( const rw::IngestResult& ing, const rw::Graph& g, std::span<const rw::NodeId> defs )
{
    using namespace rw;
    std::vector<char> isChosenCaller( ing.symbols.size(), 0 );
    const auto*       ro = g.inEdges.rowOffsets();
    const auto*       ci = g.inEdges.colIndices();
    for( NodeId def : defs )
    {
        if( def >= ing.symbols.size() )
        {
            continue;
        }
        for( std::uint32_t k = ro[def]; k < ro[def + 1]; ++k )
        {
            if( NodeId c = ci[k]; c < isChosenCaller.size() )
            {
                isChosenCaller[c] = 1;
            }
        }
    }
    return isChosenCaller;
}

// ONE use-site row: (file, line, role, enclosing canonical id). File scope ⇒ `in` empty.
struct UseSite { std::uint32_t fileId; std::uint32_t line; rw::RefRole role; std::string in; rw::NodeId from; rw::NodeId viaAlias = rw::kNoNode; bool aliasHedged = false;
                 rw::NodeId viaMacro = rw::kNoNode; bool nameString = false; };   // nameString: METAL-NAMEBOUND, a string literal naming a GPU entry point (role="string")   // BX1 FIX 2: the function-like macro the site invokes (appendMacroUseSites), kNoNode for every other site   // from: the enclosing symbol (kNoNode at file scope) — rankUseSites' weight; viaAlias: the alias the site is written as (XF-ALIAS-HOP), kNoNode for a direct site

// The role= a use-site row prints: its reference role, or "string" for a GPU entry point's name literal (METAL-NAMEBOUND).
inline const char* useSiteRoleTag( const UseSite& u ) noexcept
{
    return u.nameString ? "string" : rw::refRoleTag( u.role );
}

// METAL-NAMEBOUND (gpunamebound.h): a GPU entry point's by-name load sites, as role="string" rows counted in count=: after every
// other counted row and ahead of the last `hedgedTail` rows (the alias rows hedged by name, which stay last and out of count=, as
// appendMacroUseSites keeps them).
inline void appendNameStringSites( const rw::IngestResult& ing, const rw::GpuNameBound& nb, std::string_view rootForId, std::vector<UseSite>& sites,
                                   std::size_t hedgedTail )
{
    std::vector<UseSite> got;
    for( const rw::NameStringSite& s : nb.strings )
    {
        std::string in = s.from < ing.symbols.size() ? rw::canonicalIdForEmit( ing, ing.symbols[ s.from ], rootForId ) : std::string();
        got.push_back( UseSite{ s.fileId, s.line, rw::RefRole::Read, std::move( in ), s.from, rw::kNoNode, false, rw::kNoNode, true } );
    }
    EXPECTS( hedgedTail <= sites.size(), "the hedged alias rows are the tail of `sites`" );
    sites.insert( sites.end() - std::ptrdiff_t( hedgedTail ), std::make_move_iterator( got.begin() ), std::make_move_iterator( got.end() ) );
}

// XF-ALIAS-HOP (aliashop.h AliasReach): the use-sites written as an alias whose chain reaches one of `defs` (`ColumnPtr` for
// IColumn), each marked with the alias, ranked as the direct sites are and kept AFTER them (the direct rows keep their order and
// bytes). A site inside a reached alias's own declaration is the chain itself, not a use. M1: a site counts only when the alias in
// scope there (the innermost same-named definition visible from it) is one that reaches `defs`; the rest are kept last, hedged.
struct AliasUseSites
{
    std::vector<UseSite> sites;   // the proven sites, then the hedged ones (aliasHedged)
    rw::AliasUsesFacts   facts;
};
inline AliasUseSites collectAliasUseSites( const rw::IngestResult& ing, const rw::Graph& g, std::span<const rw::NodeId> defs, std::string_view rootForId );



// XF-ALIAS-HOP: does a reference named `callee` match `sel` (siteMatchName, or any of anyOfNames when set), and the tag the site
// carries: anyOfTags at the matched (or lower-bound) name's index, anyOfTags[0] for the single name, kNoNode past anyOfTags.
struct SiteNameMatch
{
    bool       matches;
    rw::NodeId tag;
};
inline SiteNameMatch matchSiteName( const UsesSelector& sel, std::string_view callee )
{
    if( sel.anyOfNames.empty() )
    {
        return { callee == sel.siteMatchName, sel.anyOfTags.empty() ? rw::kNoNode : sel.anyOfTags[ 0 ] };
    }
    const auto        at = rw::sortutil::lowerBound( sel.anyOfNames, callee, rw::sortutil::svLess );   // byte order, not the default string_view <
    const std::size_t k  = std::size_t( at - sel.anyOfNames.begin() );
    return { at != sel.anyOfNames.end() && *at == callee, k < sel.anyOfTags.size() ? sel.anyOfTags[ k ] : rw::kNoNode };
}

// The literal-receiver filter collectUseSites applies (issue #163 twin): `defs` are the in-repo definitions of the name, `declined`
// (when set) counts the literal-receiver calls the filter dropped, for the declined_literal_calls= disclosure.
struct LiteralUseFilter
{
    std::span<const rw::NodeId> defs;
    std::size_t* declined = nullptr;
};

// The use-site scan: references whose NAME matches the selector and that carry a real use-site role. Markdown
// doc-mentions / wikilinks and HAS-A compose edges are NOT name use-sites (excluded). Returns the rows in the
// deterministic base order (tier, file path, line, role, enclosing-id; the --uses emitters then rank it, graph.h rankUseSites) plus `callSitesOfName` — the call-role
// total BEFORE the §A6b narrowing, which is what the disclosure attribute reports.
//
// M12: `rootForId` is fielduses.h's OWN `rootForId` convention (`singleRoot ? root : {}`) — the caller's
// single-root spelling, or empty on multi-root/no-root (canonicalIdForEmit's own degrade then emits the
// stored, already-labeled spelling verbatim). Before this parameter existed, `in` was built from the RAW
// ing.files[...] path, so a relative-root run's in_id carried a leading "./" (`in_id="./src/eval.h::…"`)
// that never matched the row's own root-relative p=, the map's id=, or a git path — the M6/L1/M0-5 finding.
//
// `proven` is Graph::provenSites: on a narrowed selector a call proven to another definition of the name is not one of its sites.
// `externalCalls` is Graph::externalCallSites: a Go call the resolver refused as bound outside the module is no site (USES-EXTERNAL-CREDIT).
// `keptForwards` is Graph::keptForwards: a FORWARDED call reference (`f.call( … )` standing for `f( … )`) is a use-site only
inline std::pair<std::vector<UseSite>, std::size_t>
collectUseSites( const rw::IngestResult& ing, const UsesSelector& sel, std::span<const char> isChosenCaller,
                 std::string_view rootForId = {}, std::span<const rw::NodeId> valueDefs = {}, const rw::ValueRefIndex* valueIndex = nullptr,
                 std::span<const std::uint32_t> keptForwards = {}, LiteralUseFilter literals = {}, std::span<const rw::ProvenSite> proven = {},
                 std::span<const std::uint32_t> externalCalls = {} )
{
    using namespace rw;
    std::vector<UseSite> sites;
    std::size_t          callSitesOfName = 0;
    const ElixirResolver elixirResolver( ing );
    // Reference-as-value round: valuerefs.h UsesValueFilter — role="value" sites the resolver binds to the selector's
    // definitions (the same rows --callers shows), never a Through, never a duplicate read row at a value site.
    const UsesValueFilter valueFilter( ing, sel.siteMatchName, valueDefs, valueIndex );
    const UsesInternalLinkageFilter linkageFilter( ing, valueDefs );   // CU2-CX6: a .c static named only in another language
    for( std::uint32_t refIndex = 0; refIndex < ing.references.size(); ++refIndex )
    {
        const Reference& r = ing.references[refIndex];
        if( valueFilter.skip( refIndex, r ) )
        {
            continue;
        }
        const bool elixirPath = ( r.lang == Lang::Elixir && !sel.elixirDefs.empty() );
        const SiteNameMatch nameMatch = matchSiteName( sel, r.calleeName );   // XF-ALIAS-HOP: the name, or any of the alias names
        if( elixirPath ? !elixirResolver.reachesAny( r, sel.elixirDefs ) : !nameMatch.matches )
        {
            continue;
        }
        // not a use-site: a type edge, a doc mention, a markdown [[wikilink]], or a forwarded call the resolver did not keep
        // nor (CU2-CX6) a name-matched row in another language of a .c static (UsesInternalLinkageFilter)
        if( r.isCompose || r.isDocLink || r.lang == Lang::Markdown || !forwardCounts( r, refIndex, keptForwards ) || linkageFilter.skip( r ) )
        {
            continue;
        }
        // USES-EXTERNAL-CREDIT: nor a Go call the resolver proved bound outside the module (Graph::externalCallSites)
        if( externalCallSkipped( r, refIndex, externalCalls ) )
        {
            continue;
        }
        if( r.role == RefRole::Call )
        {
            ++callSitesOfName;
            if( rw::isBuiltinLiteralCall( ing, r, valueDefs, literals.defs ) )
            {
                if( literals.declined != nullptr )
                {
                    ++*literals.declined;
                }
                continue;
            }
        }
        // the file: qualifier's call-role narrowing — and, since issue #164, a "::" spelling's too
        // (scopeNarrowed, the same file:name semantics off a scope-qualified selector). A file-scope call site
        // (fromSymbol==kNoNode) carries no resolved edge to test, so it cannot be SHOWN to reach the chosen
        // def and is dropped with the rest — call_sites_of_name= keeps the size of what was dropped visible.
        // PROVEN-SITE-KEEPS-NAMESAKES: and a call proven to another definition of the name (Graph::provenSites) is no site of these
        if( ( sel.fileQualified || sel.scopeNarrowed ) && r.role == RefRole::Call
            && ( r.fromSymbol >= isChosenCaller.size() || !isChosenCaller[r.fromSymbol] || !provenSiteCountsFor( proven, refIndex, valueDefs ) ) )
        {
            continue;
        }
        std::string in;
        if( r.fromSymbol != kNoNode && r.fromSymbol < ing.symbols.size() )
        {
            in = canonicalIdForEmit( ing, ing.symbols[ r.fromSymbol ], rootForId );   // M12: root-relative, no leading "./"
        }
        sites.push_back( { r.fileId, r.line, r.role, std::move( in ), r.fromSymbol, nameMatch.tag } );
    }

    // LB-G (r10 §5): TIER before path, filter.h's shared key — `--uses=bulk_create` was 207 django rows
    // in whatever sequence the directory names happened to fall in.
    const std::vector<std::uint8_t> tierOfFile = rw::pathTierIndexOver( ing, sites, [ ]( const UseSite& u ) { return u.fileId; } );
    std::sort( sites.begin(), sites.end(), [ & ]( const UseSite& a, const UseSite& b )
               {
        if( const int c = rw::compareTierThenPath( ing, tierOfFile, a.fileId, b.fileId ); c != 0 ) { return c < 0;
}
        if( a.line   != b.line ) {   return a.line < b.line;
}
        if( a.role   != b.role ) {   return std::uint8_t( a.role ) < std::uint8_t( b.role );
}
        return a.in < b.in; } );
    return { std::move( sites ), callSitesOfName };
}

inline AliasUseSites collectAliasUseSites( const rw::IngestResult& ing, const rw::Graph& g, std::span<const rw::NodeId> defs, std::string_view rootForId )
{
    using namespace rw;
    AliasUseSites out;
    AliasReach reach( ing, std::vector<NodeId>( defs.begin(), defs.end() ) );   // once per answer, never per site
    out.facts.unread = reach.unread;
    out.facts.capped = reach.capped;
    if( reach.empty() )
    {
        return out;
    }
    std::vector<char> isReached( ing.symbols.size(), 0 );   // 1 reached, 2 reached through a hop bound by name only
    for( const AliasReach::Row& r : reach.rows )
    {
        isReached[ r.alias ] = r.hedged ? 2 : 1;
    }
    std::vector<std::string_view> names;   // distinct alias names, first reached alias id order
    std::vector<NodeId>           nameAlias;
    for( const AliasReach::Row& r : reach.rows )
    {
        const std::string_view n = ing.symbols[ r.alias ].name;
        if( std::ranges::find( names, n ) == names.end() )
        {
            names.push_back( n );
            nameAlias.push_back( r.alias );
        }
    }
    // every definition of each name (reached or not) with its enclosing path: what a site's scope test picks from
    struct NameDef
    {
        NodeId                   id;
        std::vector<std::string> path;
        bool                     known = true;   // its file's chain was read (else `path` is its scope word alone)
    };
    std::vector<std::vector<NameDef>> named( names.size() );
    {
        std::vector<std::pair<std::uint32_t, std::uint32_t>> at;
        for( const std::string_view n : names )
        {
            for( const NodeId d : resolveAllByName( ing, n ) )
            {
                at.emplace_back( ing.symbols[ d ].fileId, ing.symbols[ d ].sigStartByte );
            }
        }
        aliashop_detail::primeChains( ing, std::move( at ), reach.cache );
    }
    for( std::size_t k = 0; k < names.size(); ++k )
    {
        for( const NodeId d : resolveAllByName( ing, names[ k ] ) )
        {
            if( ing.symbols[ d ].name != names[ k ] )
            {
                continue;
            }
            out.facts.namesakes += isReached[ d ] ? 0 : 1;
            NameDef nd{ d, {} };
            nd.known = aliashop_detail::enclosingPath( ing, ing.symbols[ d ], reach.cache, nd.path );
            named[ k ].push_back( std::move( nd ) );
        }
    }
    // ONE pass over the references for every alias name (sorted for the scan's binary search), then each site is told its alias
    std::vector<std::pair<std::string_view, std::size_t>> byName;
    for( std::size_t k = 0; k < names.size(); ++k )
    {
        byName.emplace_back( names[ k ], k );
    }
    std::ranges::sort( byName, []( const std::pair<std::string_view, std::size_t>& a, const std::pair<std::string_view, std::size_t>& b )
                       { return a.first != b.first ? rw::sortutil::svLess( a.first, b.first ) : a.second < b.second; } );
    std::vector<std::string_view> sorted;
    std::vector<NodeId>           tags;   // the name's index rides as the tag: the site's own alias is picked below
    for( const auto& [ n, k ] : byName )
    {
        sorted.push_back( n );
        tags.push_back( NodeId( k ) );
    }
    UsesSelector aSel{};
    aSel.anyOfNames           = sorted;
    aSel.anyOfTags            = tags;
    auto [ got, callsOfName ] = collectUseSites( ing, aSel, std::span<const char>{}, rootForId, {}, nullptr, g.keptForwards, {}, {}, g.externalCallSites );
    (void)callsOfName;
    std::erase_if( got, [ & ]( const UseSite& u ) { return u.from < isReached.size() && isReached[ u.from ]; } );
    rankUseSites( ing, g, got );
    std::vector<UseSite>     hedged;
    std::vector<std::string> here;
    {   // every enclosing symbol's chain, one pass per file (hoisting)
        std::vector<std::pair<std::uint32_t, std::uint32_t>> at;
        for( const UseSite& u : got )
        {
            if( u.from < ing.symbols.size() )
            {
                at.emplace_back( ing.symbols[ u.from ].fileId, ing.symbols[ u.from ].sigStartByte );
            }
        }
        aliashop_detail::primeChains( ing, std::move( at ), reach.cache );
    }
    for( UseSite& u : got )
    {
        const std::size_t k = std::size_t( u.viaAlias );
        if( k >= names.size() )
        {
            continue;
        }
        // the site's own scope: its enclosing symbol's path (a type's own name included: its members see it); unknown at file scope
        const bool known     = u.from < ing.symbols.size();
        bool       chainRead = true;   // CR 4476868752: an unread or unbalanced chain leaves `here` the scope word alone
        if( known )
        {
            const Symbol& f = ing.symbols[ u.from ];
            chainRead       = aliashop_detail::enclosingPath( ing, f, reach.cache, here );
            if( f.kind != SymKind::Method && f.kind != SymKind::Function )
            {
                here.push_back( f.name );
            }
        }
        // the innermost visible definition of the name: a source file's own definitions are visible only in it
        const NameDef* pick  = nullptr;
        bool           tie   = false;
        for( const NameDef& nd : named[ k ] )
        {
            const Symbol& d = ing.symbols[ nd.id ];
            if( d.fileId != u.fileId && aliashop_detail::cxxSourceFile( ing.files[ d.fileId ] ) )
            {
                continue;
            }
            if( d.fileId == u.fileId && d.line > u.line )
            {
                continue;   // CR 4476868782: an alias declared after the site is not yet in scope there
            }
            const bool visible = known ? aliashop_detail::pathStartsWith( here, nd.path ) : ( d.fileId == u.fileId || nd.path.empty() );
            if( !visible )
            {
                continue;
            }
            if( pick == nullptr || nd.path.size() > pick->path.size() )
            {
                pick = &nd;
                tie  = false;
            }
            else if( nd.path.size() == pick->path.size() && ( isReached[ nd.id ] != 0 ) != ( isReached[ pick->id ] != 0 ) )
            {
                tie = true;   // a reaching and a non-reaching definition equally near: which one the site means is unknown
            }
        }
        // with namesakes to choose from, a pick read off an unknown chain (the site's or the alias's) is a guess, so hedged
        const bool guessed = named[ k ].size() > 1 && ( !chainRead || ( pick != nullptr && !pick->known ) );
        const bool proven  = pick != nullptr && !tie && !guessed && isReached[ pick->id ] == 1;
        u.viaAlias        = proven ? pick->id : nameAlias[ k ];
        u.aliasHedged     = !proven;
        ( proven ? out.sites : hedged ).push_back( std::move( u ) );
    }
    out.facts.viaAlias = out.sites.size();
    out.facts.hedged   = hedged.size();
    for( UseSite& u : hedged )
    {
        out.sites.push_back( std::move( u ) );
    }
    return out;
}

// XF-ALIAS-HOP: --uses appends the sites written through an alias of the definition after the direct ones. A qualified selector
// (`file:Name`, `Scope::Name`) gets them too (CR 4476868792): the reverse walk starts from `defs`, the definitions the qualifier
// already chose, so the alias rows are narrowed by reach, not by name. The columnar dialect has no column for the
// alias: it counts them on its root (alias_sites_held=) instead, so its rows stay the direct ones.
inline rw::AliasUsesFacts appendAliasUseSites( const rw::IngestResult& ing, const rw::Graph& g, std::span<const rw::NodeId> defs,
                                               std::string_view rootForId, bool columnar, std::vector<UseSite>& sites )
{
    const AliasUseSites alias = collectAliasUseSites( ing, g, defs, rootForId );
    if( !columnar )
    {
        sites.insert( sites.end(), alias.sites.begin(), alias.sites.end() );
    }
    return alias.facts;
}

// BX1 FIX 2 — MACRO SEE-THROUGH on --uses (test/verbfixcheck.sh F2; the --callers rule is callhierarchy.h macroSeeThroughRows). The
// C function-like macros whose replacement text calls one of `defs` — the defs' callers of kind macro (BX2: those alone, the first
// macro hop; not the macros calling those), each once — are the spellings the definition is used through: tmux uses cmdq_get_callback1 only as
// `cmdq_get_callback( cb, data )`. Their call-shaped sites (role call or macro, the uses verb's own filters) are appended after
// the direct and alias rows, ranked as those are, each tagged with the macro it invokes, and counted in count=. A site of an
// unrelated same-named macro is matched by name, as every name-matched role here is. They go in ahead of the last `hedgedTail`
// rows (the alias rows hedged by name, which stay last and out of count=). Returns how many were added.
inline std::size_t appendMacroUseSites( const rw::IngestResult& ing, const rw::Graph& g, std::span<const rw::NodeId> defs, std::string_view rootForId,
                                        std::vector<UseSite>& sites, std::size_t hedgedTail, rw::MacroCeilingCut& cut )
{
    using namespace rw;
    std::vector<NodeId> macros;
    std::vector<char>   seen( ing.symbols.size(), 0 );
    const auto*         ro = g.inEdges.rowOffsets();
    const auto*         ci = g.inEdges.colIndices();
    const auto          walk = [ & ]( NodeId n )
    {
        for( std::uint32_t k = ro[n]; k < ro[n + 1]; ++k )
        {
            if( const NodeId c = ci[k]; c < seen.size() && !seen[c] && rw::seeThroughMacro( ing.symbols[c] ) )
            {
                seen[c] = 1;
                macros.push_back( c );
            }
        }
    };
    for( const NodeId d : defs )
    {
        if( d < seen.size() )
        {
            walk( d );
        }
    }
    if( macros.empty() )   // BX2: the defs' own macro callers only — the first macro hop (callhierarchy.h seeThroughMacro)
    {
        return 0;
    }
    std::vector<std::pair<std::string_view, NodeId>> byName;   // sorted by name (byte order), then id: matchSiteName's binary search
    for( const NodeId m : macros )
    {
        byName.emplace_back( ing.symbols[m].name, m );
    }
    std::ranges::sort( byName, []( const auto& a, const auto& b ) { return a.first != b.first ? rw::sortutil::svLess( a.first, b.first ) : a.second < b.second; } );
    byName.erase( std::unique( byName.begin(), byName.end(), []( const auto& a, const auto& b ) { return a.first == b.first; } ), byName.end() );
    std::vector<std::string_view> names;
    std::vector<NodeId>           tags;
    for( const auto& [ n, m ] : byName )
    {
        names.push_back( n );
        tags.push_back( m );
    }
    UsesSelector mSel{};
    mSel.anyOfNames = names;
    mSel.anyOfTags  = tags;
    auto [ got, callsOfName ] = collectUseSites( ing, mSel, std::span<const char>{}, rootForId, {}, nullptr, g.keptForwards, {}, {}, g.externalCallSites );
    (void)callsOfName;
    std::erase_if( got, []( const UseSite& u ) { return u.role != RefRole::Call && u.role != RefRole::Macro; } );
    rankUseSites( ing, g, got );
    std::vector<NodeId> via;
    for( UseSite& u : got )
    {
        u.viaMacro = u.viaAlias;   // collectUseSites carries the matched name's tag in viaAlias; here it is the macro
        u.viaAlias = kNoNode;
        via.push_back( u.viaMacro );
    }
    std::vector<char> keep;   // lane bx2-fix2-ceiling: one site per file per macro, at most kMacroSeeThroughFiles (callhierarchy.h macroCeiling)
    cut = macroCeiling( via, [ & ]( std::size_t i ) { return got[i].fileId; }, keep );
    std::erase_if( got, [ &, k = std::size_t( 0 ) ]( const UseSite& ) mutable { return keep[ k++ ] == 0; } );
    EXPECTS( hedgedTail <= sites.size(), "the hedged alias rows are the tail of `sites`" );
    sites.insert( sites.end() - std::ptrdiff_t( hedgedTail ), got.begin(), got.end() );
    return got.size();
}

// XF-ALIAS-HOP: a <u> row written as an alias whose chain reaches the definition says so (via="alias" alias=, hedge="name" when
// the alias in scope there is not proven to be one that reaches); a direct site adds nothing.
template <class Escape>
inline std::string useSiteAliasAttrsXml( const rw::IngestResult& ing, const UseSite& u, const Escape& ex )
{
    if( u.viaAlias == rw::kNoNode )
    {
        return {};
    }
    return " via=\"alias\" alias=\"" + ex( ing.symbols[ u.viaAlias ].name ) + "\"" + ( u.aliasHedged ? " hedge=\"name\"" : "" );
}

// §A6b(ii): the refusal for a file: qualifier that names a file defining nothing of that name. Pre-fix --uses
// ANSWERED such a selector — with the name-wide site set and external="1" — so the one spelling that is
// certainly a mistake got the most confident-looking answer, while --callers/--impact/--edit-check all
// refused it. The sibling prefix ("symbol not found:") is kept verbatim because that is what an agent greps
// for; what is added is the list of files that DO define the name, so the retry is one paste away.
//
// §B4.2: that MESSAGE now lives in selectorrefuse.h and every SYM-taking verb speaks it — this arm is what
// it was generalized FROM, so what stays here is only the exit code. The wording is unchanged (a file-list
// cap with an explicit remainder is the one addition, shared by all six arms).
inline int refuseUsesFileQualifier( const rw::IngestResult& ing, const rw::Config& cfg, std::string_view sym )
{
    return refuseNotFoundWithAnswer( ing, cfg, rw::NotFoundAnswer{ "uses", { { "of", std::string( sym ) } }, {},
                                                                   rw::notFoundNear( ing, sym, notFoundGitRoot( ing, cfg ), !cfg.noCache ) },
                                     "ripwire: --uses symbol not found: ", sym, "--uses=" );
}

// §P8 G1 — --uses was the one verb that disclosed NOTHING: it accepted --limit/--offset, ignored both, and
// carried no shown=/capped= either, so a 118-site listing looked the same as a 3-site one to a parser. It
// pages now, with NO display cap: completeness is this verb's whole contract, so a bare --uses must keep
// printing every site (discloseCap=false, byte-identical un-paginated) and only an explicit --limit windows.
// USES-GQ-NEXT: a --uses page that stops short of its last site (end < total) names the next page as one pasteable call, as --callers
// does: the same SYM, --format=columnar on a columnar page and the crawl-scope flags ride; "" on the last page. The stem (the call
// without its --limit/--offset) is shared with the member arm (fielduses.h renderFieldUses), which pages the same way.
inline std::string usesNextStem( const rw::Config& cfg, std::string_view sym )
{
    return rw::nextFlag( "--uses=", sym ) + ( cfg.columnar ? " --format=columnar" : "" ) + crawlScopeFlags( cfg );
}
inline std::string usesNext( const rw::Config& cfg, std::string_view sym, std::size_t end, std::size_t total )
{
    if( end >= total )
    {
        return {};
    }
    return rw::pagedNext( usesNextStem( cfg, sym ), cfg.pageLimit, end );
}

std::optional<int> runUses( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         usSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  usRootPrefix = usSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  usEsc;
    const std::string  usRootAttr   = usSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], usEsc ) ) + "\"" ) : std::string();

    // --uses=SYM (ABS-3): the use-site index for SYM — the resolvable places its name is referenced, with a
    // §H4 note: NOT "complete". The index is a FLOOR (counts_floor=, src/graphlegend.h), and the word this
    // comment used to carry is the same absolutism the legend shipped for eight rounds.
    // ROLE (call/read/write/import/extends) and p="file:line", plus the enclosing symbol. Reference-name-based
    // (same heuristic level as the call edges), so a BARE name shared by several symbols reports the union of
    // all their use-sites. external="1" when SYM has NO in-corpus definition at all. §P10.2/§A6b: SYM also
    // accepts "file:name" and "::" spellings (resolveUsesSelector) — both narrow defs= AND the call-role sites
    // (usesChosenCallers); the other roles stay name-matched, and defs_of_name=/call_sites_of_name= disclose both gaps.
    // Deterministic: use-sites sorted by tier, then enclosing symbol's callers (desc), then (file path, line, role, enclosing-id); every value XML-escaped.
    if( !cfg.usesSym.empty() )
    {
        const std::string_view sym = cfg.usesSym;

        // resolveAllByNameQualified — the SAME resolver --callers/--impact/--expand/--path use — so --uses
        // finally accepts "file:name" too; byte-identical to the old resolveAllByName on a bare name/id. H1: the
        // out-param is the decl→def widening's residue — definitions defs= does not hold, so the call-role narrowing
        // below drops every site that resolves to them, which reached the reader as a bare count="0".
        std::size_t               usUnprovenDefs = 0;
        const std::vector<NodeId> defs           = resolveAllByNameQualified( ing, sym, &usUnprovenDefs );
        const UsesSelector        sel            = resolveUsesSelector( ing, sym, defs );

        // member-variable round (card A3): ONE resolved field takes the per-site path (fielduses.h — the renderer
        // the MCP twin returns); a bare field name declared by several owners refuses with the Owner.field
        // spellings; a member selector on an unserved language refuses by language name. One arm, one branch.
        if( const std::optional<int> memberExit = memberUsesArm( ing, g, defs, sym, usSingleRoot, cfg.roots[ 0 ], cfg.pageLimit, cfg.pageOffset,
                                                                         usesNextStem( cfg, sym ) ); memberExit )
        {
            return memberExit;
        }

        // §A6b(iii): external="1" is the claim "this name has NO definition in the indexed tree" — it may only
        // be made when that is what was measured. With a qualifier defs= is a NARROWED count, so the
        // un-narrowed defs_of_name= is the one that can license the claim; pre-fix a non-defining qualifier
        // printed external="1" beside defs_of_name="3", which says the opposite in the same element.
        const bool external = defs.empty() && sel.defsOfName == 0;
        ASSUME( !( external && sel.defsOfName > 0 ) );

        // §A6b(i): the call sites that resolve to the CHOSEN defs (empty ⇒ nothing narrows, every role stays
        // name-matched, and the un-qualified output is byte-identical).
        const std::vector<char> isChosenCaller = ( sel.fileQualified || sel.scopeNarrowed ) ? usesChosenCallers( ing, g, defs ) : std::vector<char>{};

        // the sorted use-sites, plus the un-narrowed call-role total the disclosure reports.
        // The value index is this verb's own, so the depth cut the --callers answer discloses (valuerefs.h) is read off the
        // SAME index the role="value" rows come from: a file nested past the walk's cap holds a use below it that no row shows.
        const rw::ValueRefIndex usVri( ing );
        const std::vector<NodeId> literalDefs = ( sel.fileQualified || sel.scopeNarrowed ) ? rw::resolveAllByName( ing, sel.siteMatchName ) : std::vector<NodeId>{};
        std::size_t usDeclinedLiteralCalls = 0;
        const std::string_view usRootForId = usSingleRoot ? std::string_view( cfg.roots[0] ) : std::string_view{};
        auto [ sites, callSitesOfName ] = collectUseSites( ing, sel, isChosenCaller,
                                                           usRootForId, defs, &usVri, g.keptForwards, { literalDefs, &usDeclinedLiteralCalls }, g.provenSites, g.externalCallSites );
        const rw::ValueRefIndex::DepthCuts usDepthCut = usVri.depthCutsFor( defs );
        rw::rankUseSites( ing, g, sites );   // cut-fix C: most-depended-on sites first, so the cap drops the lightest
        const rw::AliasUsesFacts usAliasFacts = appendAliasUseSites( ing, g, defs, usRootForId, cfg.columnar, sites );
        rw::MacroCeilingCut      usMacroCut;   // lane bx2-fix2-ceiling: the sites the per-macro ceiling withheld
        const std::size_t        usViaMacro   = appendMacroUseSites( ing, g, defs, usRootForId, sites, cfg.columnar ? 0 : usAliasFacts.hedged, usMacroCut );   // BX1 FIX 2: after the direct and alias rows
        const rw::GpuNameBound   usNameBound  = rw::gpuNameBound( ing, defs, sel.siteMatchName, /*wantStrings=*/true, !cfg.noCache );   // METAL-NAMEBOUND
        appendNameStringSites( ing, usNameBound, usRootForId, sites, cfg.columnar ? 0 : usAliasFacts.hedged );   // counted in count=, ahead of the hedged tail
        const std::string        usViaMacroAttr = ( usViaMacro > 0 ? " via_macro=\"" + std::to_string( usViaMacro ) + "\"" : std::string() )
                                                + rw::viaMacroCappedAttrXml( ing, usMacroCut, "--uses=", crawlScopeFlags( cfg ) );
        const std::size_t        usHedged     = usAliasFacts.hedged;   // M1: listed last, never in count=
        const bool               usUnindexed  = rw::usesRolesUnindexed( ing, defs );   // B31: count= cannot see this kind's reads
        const bool               usDeclCapped = rw::memberDeclScanCapped( ing, sym, external );   // USES-DECL-SCAN-CAPPED

        // §A6b(ii): a file: qualifier naming a file with NO definition of the name is a WRONG SELECTOR — its
        // three siblings all refuse it, and so does this one now.
        if( defs.empty() && sel.fileQualified )
        {
            return refuseUsesFileQualifier( ing, cfg, sym );
        }

        // r27-emitters T3 / §P10.2: external="1" is a real answer, a typo is not — distinguished by the
        // sites, not the defs. The message states only what defs.empty() proves (no indexed definition),
        // never "no reference site" (sites ignores any file: qualifier, so its emptiness isn't a property
        // of the typed selector — the old wording was also false whenever the file:name bug this fixes
        // made defs wrongly empty for a selector that DID resolve).
        if( defs.empty() && sites.empty() )
        {
            const rw::NotFoundNear near = rw::notFoundNear( ing, sel.suggestName, notFoundGitRoot( ing, cfg ), !cfg.noCache );
            const std::string      msg  = "ripwire: --uses selector matched no indexed definition: " + std::string( sym ) + rw::notFoundRenameClause( near );
            rw::emitTo( stderr, "{}\n", near.renamed ? msg : near.isExternal() ? msg + rw::notFoundExternalClause( near ) : withDidYouMean( ing, sel.suggestName, msg ) );
            rw::NotFoundAnswer answer{ "uses", { { "of", std::string( sym ) } }, {}, near };
            answer.externalNext = near.isExternal() ? externalRetryOf( cfg, answer, sym, "--uses=" ) : std::string();
            rw::attachNotFoundText( ing, answer );   // BX2 FIX 9
            rw::writeNotFoundAnswer( stdout, answer, cfg.json );
            return 1;
        }

        // §A6b: the qualifier disclosure, built once for both emitters. defs_of_name= is the un-narrowed DEF
        // count; narrowed_roles="call" names which roles the qualifier actually narrowed and call_sites_of_name=
        // is that role's un-narrowed total, so "how much did the qualifier drop" is arithmetic, not a guess.
        // declined_calls=: a narrowed selector keeps only the call sites that RESOLVE to its defs, so a call the resolver
        // declined to bind is in no row here although it may mean one of them — counted as --callers counts it. A bare name
        // lists every same-named call site already, so it carries none.
        const std::size_t usDeclinedCalls = ( sel.fileQualified || sel.scopeNarrowed ) ? declinedCallsNaming( g, defs ) : 0;
        const std::string selectorAttrs = ( sel.fileQualified || sel.scopeNarrowed )
            ? " defs_of_name=\"" + std::to_string( sel.defsOfName ) + "\" narrowed_roles=\"call\" call_sites_of_name=\"" + std::to_string( callSitesOfName ) + "\""
              + rw::declinedCallsAttrXml( usDeclinedCalls )
            : std::string{};

        // VERB-DEF-ROWS (lane v1-verbdef, test/verbdefrowscheck.sh): the definitions defs= counts, as the <def> rows --callers
        // and --impact print (one group too). A use-site row names no group, so above the 16-group cap none is listed and
        // defs_listed="0" says so.
        const rw::UsesDefTable usDefs = rw::usesDefTable( ing, defs, usSingleRoot ? std::string_view( usRootPrefix ) : std::string_view() );

        std::vector<char> esc;
        const auto ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
        // §P8 G1: the page window over the sorted sites; count= stays the un-windowed total (note above
        // runUses) — of the sites the extractor RESOLVED, which counts_floor= is there to say (V3 L-4).
        // LB-G: a DEFAULT cap on the SITE unit (pageview.h kUseSiteRowCap), and discloseCap is the
        // answer's own capped state — the callers arm's reasoning verbatim.
        const PageWindow  upw      = pageWindow( sites.size(), effectiveRowCap( cfg.pageLimit, rw::kUseSiteRowCap ), cfg.pageOffset );
        const std::size_t pageRows = upw.end - upw.begin;
        const bool        usDiscloseCap = pageRows < sites.size();
        const std::string usNext = usesNext( cfg, sym, upw.end, sites.size() );
        // CALLER-RANGE (callerrange.h): each enclosing symbol's lines on its first row of the page, before the legend that defines in_at= and the rows that carry it
        const std::vector<std::string> usInAt = rw::useEnclosingRangeAttrs( ing, sites, upw.begin, upw.end, rw::callerRangeOn() && !cfg.columnar );
        // USES-FILEGROUP (usesgroup.h): a run of consecutive sites in one file is written once under <f p=>; the row order,
        // and so the page cut above, is the flat form's own. Built before the
        // legend, which defines the group only on an answer that carries one; the columnar form writes none.
        std::string       rowsText;
        rw::UseRowGrouper grouper( rowsText );
        for( std::size_t siteIndex = upw.begin; !cfg.columnar && siteIndex < upw.end; ++siteIndex )
        {
            const UseSite&          u  = sites[ siteIndex ];
            const std::string_view  rp = usSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ u.fileId ], usRootPrefix ) : std::string_view( ing.files[ u.fileId ] );
            // §P8 collision: `in=` means three things tool-wide — enclosing NAME (--grep/--match/--lint),
            // fan-in COUNT (--for/--pack-task/--exemplar), and here the enclosing symbol's canonical ID. The
            // first two are load-bearing and stay; this one had ZERO consumers, so it is the one that moves.
            // `in_id=` keeps the "enclosing" sense while saying it is an ID, per the index-vs-count rule.
            // Inside an <f> the grouped row's in= is the enclosing scope::name again (the --grep sense); its id is p::in.
            const std::string path = ex( rp );
            const std::string in   = ex( u.in );
            const std::string tail = std::string( rw::useEnclosingRangeAttrAt( usInAt, siteIndex - upw.begin ) )   // CALLER-RANGE: in_at= beside in_id=
                                   + useSiteAliasAttrsXml( ing, u, ex )
                                   + ( u.viaMacro != kNoNode ? rw::viaMacroAttrXml( ing, u.viaMacro ) : std::string() );   // BX1 FIX 2
            grouper.add( rw::UseRowFields{ useSiteRoleTag( u ), path, u.line, in, tail } );
        }
        grouper.finish();
        // §H4 §3.4 item 2: the opener is shared with the MCP twin (src/graphlegend.h) — the two were
        // byte-identical copies of a sentence that promised "every use-site of SYM", which the qualified-call
        // round proved false and which a name-based static reference index cannot make true.
        rw::emitTo( stdout, "{}"
                     "Reference-name-based (same heuristic level as call edges) — verify in source if a name is overloaded. "
                     "external=\"1\" ⇒ SYM has no definition in the indexed tree under ANY spelling (stdlib/third-party) — "
                     "never merely none in the file you qualified with (that spelling refuses instead). "
                     "A \"file:name\" or \"::\" SYM narrows defs= AND the role=\"call\" sites, which are kept only where the call RESOLVES to a "
                     "chosen def (the callers verb's own narrowing, read the other way, so the two agree); read/write/import/extends carry no "
                     "resolution and stay name-matched across every def sharing the name. narrowed_roles= names what narrowed, and "
                     "defs_of_name=/call_sites_of_name= (qualifier only) are the un-narrowed totals. "
                     "{}{}{}-->{}{}", rw::kUsesLegendOpen,
                     ( rw::unprovenDefsVerbLegend( rw::UnprovenDefsVerb::Uses, usUnprovenDefs > 0 )           // H1: exactly when the root carries unproven_defs=
                       + rw::declinedCallsLegendWithGates( usDeclinedCalls > 0, g.gateDeclinedCalls > 0, g.stdMemberDeclinedCalls > 0 )                                // exactly when it carries declined_calls=
                       + rw::declinedLiteralCallsLegend( usDeclinedLiteralCalls > 0 )
                       + rw::usesValueRoleLegend( std::any_of( sites.begin(), sites.end(), []( const UseSite& u ) { return u.role == RefRole::Value; } ) )
                       + rw::valueRefsDepthLegend( usDepthCut.files > 0 )
                       + rw::aliasUsesLegend( usAliasFacts, cfg.columnar )   // XF-ALIAS-HOP: exactly when a site is written through an alias
                       + rw::usesViaMacroLegend( usViaMacro > 0 ) + rw::viaMacroCappedLegend( usMacroCut.withheld > 0 )   // BX1 FIX 2; the ceiling's disclosure
                       + rw::unindexedRolesLegend( usUnindexed )   // B31: exactly when the root carries unindexed_roles=
                       + rw::memberDeclScanLegend( usDeclCapped )   // exactly when the root carries decl_scan=
                       + rw::gpuNameBoundLegend( usNameBound, rw::GpuNameBoundVerb::Uses )   // METAL-NAMEBOUND: exactly when the root carries name_bound=
                       + usDefs.legend   // VERB-DEF-ROWS: exactly when a <def> row (or defs_listed=) rides
                       + rw::usesFileGroupLegend( grouper.grouped() )   // USES-FILEGROUP: exactly when an <f p=> group rides
                       + std::string( rw::useEnclosingRangeLegend( usInAt ) )   // CALLER-RANGE: exactly when a row carries in_at=
                       + rw::pageNextLegend( !usNext.empty() ) ).c_str(),   // USES-GQ-NEXT
                     rw::capLegendClause( rw::computePageDisclosure( pageRows, sites.size(), upw.end,
                                                                    cfg.pageLimit, cfg.pageOffset, usDiscloseCap ).active ),
                     rw::graphCountDisclosure( rw::graphGaugeClauses( g ) ).c_str(), rw::rootRelPathsLegend( usSingleRoot ),
                     // M12: same multi-root roots-table disclosure --callers/--callees gained.
                     rw::multiRootTableLegend( ing.rootLabels.size() >= 2 ) );
        char              upab[ kPageDisclosureCap ];
        const char* const upage    = pageDisclosure( upab, sizeof( upab ), pageRows, sites.size(), upw.end, cfg.pageLimit, cfg.pageOffset, usDiscloseCap );

        // --format=columnar (RESEARCH lever 1): the use-site rows as a path-table + parallel arrays.
        if( cfg.columnar )
        {
            std::vector<std::uint32_t> ufiles, ulines;
            std::vector<const char*>   uroles;
            std::vector<std::string>   uins;
            ufiles.reserve( pageRows ); ulines.reserve( pageRows ); uroles.reserve( pageRows ); uins.reserve( pageRows );
            for( std::size_t i = upw.begin; i < upw.end; ++i )
            { const UseSite& u = sites[i];  ufiles.push_back( u.fileId ); ulines.push_back( u.line ); uroles.push_back( useSiteRoleTag( u ) ); uins.push_back( u.in ); }
            // §B1.1: std::string composition, not a fixed `char attrbuf[]` — the 512-byte buffer here cut
            // `of=` mid-value (invalid XML at exit 0) once the echoed symbol name passed ~480 chars, which
            // a markdown SECTION heading reaches routinely. Same shape as runImpact / the callers arm.
            const std::string attr = "of=\"" + ex( sym ) + "\" defs=\"" + std::to_string( defs.size() )
                                   + "\" external=\"" + ( external ? "1" : "0" ) + "\" count=\"" + std::to_string( sites.size() ) + "\""
                                   + rw::unindexedRolesAttrXml( usUnindexed ) + rw::memberDeclScanAttrXml( usDeclCapped )
                                   + std::string( rw::gpuNameBoundAttrXml( usNameBound ) )   // METAL-NAMEBOUND
                                   + rw::declinedLiteralCallsAttrXml( usDeclinedLiteralCalls )
                                   + rw::unprovenDefsAttrXml( usUnprovenDefs )   // H1: where the XML root carries it
                                   + selectorAttrs + usRootAttr + upage + rw::graphCountFloorAttrXml( g )   // §H4 §3.4
                                   + rw::valueRefsDepthAttrXml( ing, usDepthCut, rw::VrRender{ usSingleRoot, usRootPrefix } )   // the depth cut that makes count= a floor; absent when none
                                   + rw::aliasUsesAttrXml( usAliasFacts, /*columnar=*/true ) + usViaMacroAttr   // BX1 FIX 2
                                   + usDefs.listedAttr + rw::nextAttrXml( usNext );   // VERB-DEF-ROWS; USES-GQ-NEXT
            emitColumnarUseSites( stdout, ing, attr, ufiles, ulines, uroles, uins, usRootPrefix, usDefs.rows );   // VERB-DEF-ROWS: before <cols>
            return 0;
        }

        rw::emitTo( stdout, "<uses of=\"{}\" defs=\"{}\" external=\"{}\" count=\"{}\"{}{}{}{}{}{}{}{}{}{}{}{}{}>",
                     ex( sym ).c_str(), defs.size(), external ? 1 : 0, sites.size() - usHedged,
                     rw::unindexedRolesAttrXml( usUnindexed ),   // B31: beside the count it qualifies; absent when armed
                     rw::memberDeclScanAttrXml( usDeclCapped ) + std::string( rw::gpuNameBoundAttrXml( usNameBound ) ),   // USES-DECL-SCAN-CAPPED: external="1" unchecked past the budget; METAL-NAMEBOUND
                     rw::declinedLiteralCallsAttrXml( usDeclinedLiteralCalls ).c_str(),
                     rw::unprovenDefsAttrXml( usUnprovenDefs ).c_str(),   // H1: beside the count it qualifies; absent at zero
                     selectorAttrs.c_str(), usRootAttr.c_str(), upage,
                     rw::graphCountFloorAttrXml( g ).c_str(),
                     rw::valueRefsDepthAttrXml( ing, usDepthCut, rw::VrRender{ usSingleRoot, usRootPrefix } ).c_str(),   // the depth cut that makes count= a floor; absent when none
                     rw::aliasUsesAttrXml( usAliasFacts, /*columnar=*/false ).c_str(),   // XF-ALIAS-HOP; absent when no alias reaches
                     usViaMacroAttr,   // BX1 FIX 2: absent when no macro reaches
                     usDefs.listedAttr,   // VERB-DEF-ROWS: a cut table says so
                     rw::nextAttrXml( usNext ) );   // USES-GQ-NEXT: the next page, on a cut page only
        rw::writeMultiRootTable( stdout, ing );   // M12: the roots list this element's own root= cannot carry
        rw::emitRaw( stdout, usDefs.rows.c_str() );   // VERB-DEF-ROWS: the definitions, before the use-site rows
        rw::emitRaw( stdout, rowsText.c_str() );
        rw::emitTo( stdout, "</uses>" );
        return 0;
    }
    return std::nullopt;
}

// ── lane/safe-delete: --safe-delete=SYM — "can I delete this?" answered as FACTS, never a verdict ──────
//
// Composes four signals this tool already computes elsewhere, over ONE already-resolved selector, instead
// of a new analysis: the transitive blast radius (rw::transitiveCallers, --impact's own walk), every
// read/write/import/call/extends use-site (resolveUsesSelector/collectUseSites, --uses' own machinery,
// called verbatim — a qualified selector narrows here exactly as on --uses), whether an indexed test transitively reaches the symbol and how much of its blast radius
// does too (the same forward test-seed BFS computeQMetrics's tested= column runs, re-derived locally here
// rather than reached through MainDispatch's testedPtr — that pointer is null unless --metrics/--for/
// --exemplar is ALSO given, and a single-symbol BFS has nothing to amortize against that gate), and
// dead-code candidacy (--dead-code's own high-confidence shape — sourceHasStaticToken/deadCodeEligibleKind
// above — asked about one already-resolved definition instead of the whole tree).
//
// The legend --safe-delete prints, hoisted out of runSafeDelete for the reason situ.h states of
// kTestGateLegend: it is a paragraph, not control flow, and its three conditional clauses are decisions
// ABOUT THE DOCUMENT, not about the walk that produced it.
//
// 2026-09-02 (lane B, density round): the legend was 2,433 B of own prose ahead of a 376 B payload on a
// one-caller symbol. Three clauses now follow the same rule the quality-delta legend does — a definition is
// emitted when the thing it defines is in the document. The defs union caveat prints only when defs really
// is above one; the ambiguity caveat only when a caller in THIS document is ambiguous; and risk= gets the
// sentence for the value this run reports rather than a glossary of all three, because a reader needs their
// own verdict spelled out, not the other two. The shared graphCountDisclosure() tail is untouched, byte for
// byte: test/floormarkcheck.sh arm (4) pins it across seven other verbs and a private shorter copy here
// would be exactly the dialect divergence that gate exists to catch.
//
// §G4: an XML comment may never contain the literal byte pair "--", so every sibling-verb mention below is
// spelled WITHOUT its leading flag dashes (impact/uses/callers/dead-code) — the one departure from how this
// file's prose comments spell them elsewhere.
//
// H1's residue: `unprovenDefs` is the count resolveAllByNameQualified dropped for this selector. Its clause
// (graphlegend.h kUnprovenDefsSafeDeleteLegend) follows the risk= sentence directly, because it is the sentence
// that says what risk= did NOT read; emitted exactly when the root carries unproven_defs=, nothing otherwise.
// The facts the safe-delete legend's conditional clauses key on, beside its four counted inputs — one bundle so a new
// clause adds a field, not a parameter.
struct SafeDeleteLegendFlags
{
    bool        singleRoot    = false;   // root= is on the root: p= is root-relative
    rw::GaugeClauses hasUnindexed{};      // graph_unindexed= / ruby_bases_unscoped= ride the floor tail
    bool        hasModScope   = false;   // a <c n="<file-scope>"> row is on this page
    std::size_t declinedCalls = 0;       // declined_calls= on the root (graph.h declinedCallsNaming)
    bool        gateDeclined  = false;   // the builtin-method gate declined a call in this graph
    bool        stdDeclined   = false;   // the standard-member gate declined a call in this graph (graph.h StdMemberGate)
    std::size_t valueRefs     = 0;       // value_refs= on the root (valuerefs.h): SYM is used as a value
    bool        patternDispatch = false; // IX-3: pattern_dispatch= / pattern_too_wide= on the root (valuerefs.h)
    bool        patternWideRows = false; // IX-3: the <pdw> rows ride (risk=hedged and a too-wide template can name SYM)
    bool        slotJoin        = false; // IX-1: a <vr> row carries via=slot|slot-name
    bool        slotCands       = false; // IX1-V2: a <vr> row carries cands=
    bool        callersFloor  = false;   // callers_floor= on the root (countfloor.h): callers= may be short for THIS definition
    bool        usesFloor     = false;   // uses_floor= on the root: uses= may miss this kind's type mentions (and reads where none are indexed)
    bool        viaMacroCapped = false;  // via_macro_capped= on the root: the per-macro ceiling withheld sites from uses= (as from --uses' count=)
    bool        hasSitesAt    = false;   // a <c sites_at=> row is on this page (CALLSITE-AT)
    bool        sitesCut      = false;   // a <c sites_total=> row is on this page: its sites_at= list was cut at kCallSitesPerRowCap
    bool        valueRefDepthCut = false;   // the depth disclosure is on the root: the value walk stopped at its depth cap
    bool        defTable      = false;   // attrib-multidef: the <def> table + of_def= rows (a multi-group selector)
    bool        defTableCut   = false;   // ... and the table lists only the groups this page's rows name (defs_listed=)
    bool        splitArms     = false;   // a <c prov="split"> row is on this page (a one-group selector's split arm, Q1)
    bool        linkRows      = false;   // a <c via="link"> row is on this page
    bool        anchorRows    = false;   // a <c anchor="missing"> row is on this page
    rw::DeclinedSitesLegendFlags declinedSites{};   // lane declined-sites: what the <dc> rows on this answer carry (declinedsites.h)
    bool        contract      = false;   // BODILESS-SEED: impls= on the root (contractseed.h)
    std::size_t radiusTests   = 0;       // IMPACT-TEST-TIER: radius_tests= on the root (graph.h radiusTiers)
    bool        testsIgnored  = false;   // IMPACT-TEST-TIER: tests_ignored= on the root (ignore-tests dropped them before the walk)
    bool        emptyRadius   = false;   // impact_reaches=0: no transitive radius, so risk= reads no coverage (CR676-USES-EXIST-EMPTY)
    std::string nameBound;               // METAL-NAMEBOUND: the name_bound= clause (gpunamebound.h), "" when the root carries none
};

// count-floor (countfloor.h) + CALLSITE-AT: the safe-delete legend's clauses for callers_floor=, uses_floor=, next= and
// sites_at=/sites_total=, each exactly when its attribute rides the root/rows, each saying what it does NOT mean.
inline std::string safeDeleteFloorLegend( const SafeDeleteLegendFlags& flags, std::string_view risk )
{
    std::string clause;
    if( flags.callersFloor )
    {
        clause += "callers_floor=\"1\": callers= may be SHORT for this definition, because the index holds evidence of a miss "
                          "for it: a call the resolver declined to bind that named it, a call or macro site spelled like it that bound to "
                          "no definition at all, a use as a value, or a kind that is read or named more than called (a variable, a "
                          "class or struct, an interface) — impact_reaches= is walked over the same edges and is short the same way. It does NOT "
                          "mean more callers exist (an unbound x.f() may be another type's f); absent, the index holds no such evidence. ";
    }
    if( flags.usesFloor )
    {
        clause += "uses_floor=\"1\": uses= may miss this kind's type mentions, and its reads and writes in a language whose reads "
                          "are not indexed, so a zero there is not a count of its uses. ";
    }
    if( flags.viaMacroCapped )
    {
        clause += "via_macro_capped=N: N more sites through a function-like macro are not in uses= (per macro one per file, at most 16 "
                          "files); via_macro_next= lists the macro with most whole. ";
    }
    if( flags.callersFloor && risk == "none-found" )
    {
        clause += "none-found beside callers_floor= is not a safety reading: the calls it names may reach this definition. ";
    }
    if( flags.callersFloor || flags.usesFloor )
    {
        clause += "next= is the call that lists what the floored counts could not: the uses verb (every call, value and, where "
                          "indexed, read site spelled like sym=, bound or not), or the literal grep where this language's reads are never indexed. ";
    }
    // CALLSITE-AT: the shared sites_at=/sites_total= reading (graphlegend.h), the callers verb's own wording.
    clause += rw::callSitesAtLegend( flags.hasSitesAt, flags.sitesCut, rw::kCallSitesPerRowCap );
    if( flags.sitesCut && !( flags.callersFloor || flags.usesFloor ) )
    {
        clause += "next= is that uses call. ";   // runSafeDelete names it exactly then (sdNextAttr)
    }
    clause += rw::defTableLegend( { .table = flags.defTable, .cut = flags.defTableCut } ) + rw::splitArmLegend( flags.splitArms );   // attrib-multidef
    clause += rw::viaLinkLegend( flags.linkRows );
    clause += rw::anchorMissLegend( flags.anchorRows );
    clause += rw::implsLegend( flags.contract );
    return clause;
}

// The one risk= sentence in force (a reader needs their own value spelled out, not a glossary of four).
struct SafeDeleteRiskReading
{
    std::string_view risk;
    const char*      sentence;
};
inline constexpr SafeDeleteRiskReading kSafeDeleteRiskReadings[] = {
    { "none-found",      "none-found: zero callers AND zero uses — an ABSENCE of evidence, never evidence of absence. " },
    { "untested-radius", "untested-radius: callers or uses exist, and NONE of the transitive blast radius is test-covered. " },
    { "uses-exist",      "uses-exist: callers or uses exist, and at least part of the radius is test-covered. " },
    // TIER-FOLLOWUP: a radius of test definitions only is not "untested" (isTestedByReach never counts a test, so it read as one)
    { "tests-only",      "tests-only: callers or uses exist, and EVERY symbol in the transitive blast radius is a test definition "
                         "(radius_tests=): no production caller was found in the resolved graph, directly or transitively. uses= may still count production "
                         "reads, imports or value uses. " },
    { "unmodelled",      "unmodelled: zero callers AND zero uses were READ, but this kind is used by reading or naming it and those "
                         "counts cannot see that — no reading either way, never a none-found. " },
    // IX-3: a template lookup can name this method — zero proven callers is then no safety reading
    { "hedged",          "hedged: zero proven callers and zero uses, but pattern_dispatch=N name-template lookups (the <pd> rows), or "
                         "pattern_too_wide=K too-wide ones (the <pdw> rows), MAY invoke this method by a constructed name; not a safety reading. " },
    // lane declined-sites (gates review Q3): what none-found read beside declined_calls= before the <dc> rows named the calls
    { "possible-callers", "possible-callers: zero proven callers and zero uses, but declined_calls=K call sites (the <dc> rows) could have "
                          "meant this definition; not a safety reading. " },
    // BODILESS-SEED (contractseed.h): an interface or abstract member is called through its type, which binds to an implementor's body
    { "contract",        "contract: zero callers and zero uses of an interface or abstract method with no body and of its implementors' "
                         "bodies (impls=); a call through the interface type binds to an implementor or to nothing in this tree, never to "
                         "the signature, so this is no safety reading. " },
};
// The risk= value in force, in precedence order. Without evidence: unmodelled (this kind's uses are not indexed), then
// possible-callers (gates review Q3: never none-found beside a declined possible caller), then hedged (IX-3: never
// none-found when a name template, too-wide ones included, can name it), then contract (BODILESS-SEED: never none-found on an interface
// or abstract method with no body), then none-found; with evidence: untested-radius, then tests-only (TIER-FOLLOWUP: the radius holds
// test definitions alone), else uses-exist.
inline const char* safeDeleteRisk( bool anyEvidence, bool usesFloor, bool declined, bool patterns, bool untestedRadius, bool testsOnlyRadius,
                                   bool contract ) noexcept
{
    if( anyEvidence )
    {
        return untestedRadius ? "untested-radius" : testsOnlyRadius ? "tests-only" : "uses-exist";
    }
    if( usesFloor )
    {
        return "unmodelled";
    }
    if( declined )
    {
        return "possible-callers";
    }
    if( patterns )
    {
        return "hedged";
    }
    return contract ? "contract" : "none-found";
}
// CR676-USES-EXIST-EMPTY: uses-exist over an EMPTY radius (impact_reaches=0, e.g. a value use and no caller) reads no coverage at
// all, so the table's sentence (part of the radius is test-covered) would claim what radius_tested=0 does not show.
inline constexpr const char* kUsesExistEmptyRadiusSentence =
    "uses-exist: callers or uses exist, but the transitive blast radius is empty (impact_reaches=0), so it claims no test coverage. ";
inline const char* safeDeleteRiskSentence( std::string_view risk ) noexcept
{
    const auto it  = std::ranges::find( kSafeDeleteRiskReadings, risk, &SafeDeleteRiskReading::risk );
    const auto end = std::end( kSafeDeleteRiskReadings );   // outside the promise: a self-check names values, it calls nothing
    ASSUME( it != end, "safeDeleteRiskSentence: runSafeDelete assigns only the eight values listed" );
    return it != end ? it->sentence : "";
}
// The sentence for the risk= value in force, read against the radius it describes: the table's, except uses-exist over an empty one.
inline const char* safeDeleteRiskReading( std::string_view risk, bool emptyRadius ) noexcept
{
    return emptyRadius && risk == "uses-exist" ? kUsesExistEmptyRadiusSentence : safeDeleteRiskSentence( risk );
}

inline void emitSafeDeleteLegend( std::size_t defCount, std::size_t unprovenDefs, std::size_t ambiguousCallers, std::string_view risk,
                                  const SafeDeleteLegendFlags& flags )
{
    const bool        singleRoot    = flags.singleRoot;
    const rw::GaugeClauses hasUnindexed = flags.hasUnindexed;
    const bool        hasModScope   = flags.hasModScope;
    const std::size_t declinedCalls = flags.declinedCalls;
    // declined_calls=: its definition, and — beside risk=none-found — the sentence that keeps none-found from reading as
    // a safety verdict about a definition some declined call may have meant (graph.h declinedCallsNaming).
    // Since lane declined-sites a definition some declined call could have meant never reads none-found: it reads
    // possible-callers, whose own sentence says it is not a safety reading, and its <dc> rows name the calls.
    ASSUME( declinedCalls == 0 || risk != "none-found", "runSafeDelete reads possible-callers (or unmodelled) wherever declined_calls= rides" );
    std::string declinedClause = rw::declinedCallsLegendForRows( declinedCalls > 0, flags.gateDeclined, flags.stdDeclined, flags.declinedSites.any )
                               + rw::declinedSitesLegend( flags.declinedSites );
    declinedClause += rw::valueRefsSafeDeleteLegend( flags.valueRefs > 0 );   // exactly when the root carries value_refs=
    declinedClause += rw::patternDispatchLegend( flags.patternDispatch, true, flags.patternWideRows );     // IX-3: exactly when the root carries pattern_dispatch=/pattern_too_wide=
    declinedClause += rw::slotJoinLegend( flags.slotJoin, true, flags.slotCands );   // IX-1: exactly when a <vr> row carries via=
    declinedClause += rw::valueRefsDepthLegend( flags.valueRefDepthCut );      // exactly when it carries the depth disclosure
    declinedClause += safeDeleteFloorLegend( flags, risk );   // count-floor + CALLSITE-AT: present-only clauses
    declinedClause += rw::safeDeleteTestTierLegend( flags.radiusTests, flags.testsIgnored );   // IMPACT-TEST-TIER: exactly when radius_tests=/tests_ignored= ride
    declinedClause += flags.nameBound;   // METAL-NAMEBOUND: exactly when the root carries name_bound=
    rw::emitTo( stdout, "<!-- ripwire safe-delete: composes signals the tool already computes into one \"can I delete this?\" READ "
                "— never a verdict. defs= is resolveAllByNameQualified's match count, exactly as the impact/uses/callers "
                "verbs already disclose it. callers= is the 1-hop caller count (the callers verb's own walk over defs' "
                "in-edges); impact_reaches= is the FULL transitive blast radius (the impact verb's own walk); uses= is every "
                "read/write/import/call/extends SITE of the name (the uses verb's own walk, less a definition's own line: its initialising "
                "write, a class's name), reference-name-based, so an "
                "overloaded name unions every definition's sites. All three are counts_floor= FLOORS, never totals — see "
                "COUNTING UNIT below. tested_self= is 1 when an indexed test transitively CALLS this symbol (the tested= "
                "lens; a test symbol itself is never counted, matching the metrics/for/exemplar verbs' rule), and "
                "radius_tested= plus radius_untested= partition impact_reaches= by that same lens — radius_untested= equal "
                "to impact_reaches= means NOTHING downstream is covered by an indexed test, the strongest signal here. "
                "dead_code_candidate= is 1 ONLY when this selector resolves to exactly ONE definition and it is the "
                "dead-code verb's own zero-caller/internal-linkage shape (a source free function, non-header, internal/static "
                "linkage, zero direct callers); a 0 never means \"in use\", only that this narrow detector's preconditions do not "
                "hold here — run the dead-code verb for the full-corpus scan. ambiguous_callers= counts callers whose OWN "
                "outgoing calls include at least one that resolved to more than one candidate definition (g.ambOut, the "
                "same counter a ranked row's amb= reads). {}{}risk= NAMES what was found, never a go/no-go verdict, and "
                "this run reports {}{}{}{}-->{}",
                // The union caveat, only when there is a union to caveat.
                defCount > 1
                    ? "defs= is above 1 here, so EVERY count in this element UNIONS more than one physical definition "
                      "sharing this name. "
                    : "",
                // The ambiguity caveat, only when a caller in this document actually is ambiguous. With the count at
                // zero there is no row to be careful about, and the warning describes nothing on screen.
                ambiguousCallers > 0
                    ? "That is a caveat that one of the callers below MAY be reaching a different same-named definition, "
                      "never proof that this one is (such a caller row carries amb=K, K its ambiguous calls, the map row's amb=); read the source if which-target "
                      "matters. "
                    : "",
                // One risk= value, the one in force. A verdict a reader has to look up in a glossary of three is a
                // marker string legible only to whoever wrote it.
                  safeDeleteRiskReading( risk, flags.emptyRadius ),
                // H1: what risk= did not read, straight after the sentence for the value it qualifies.
                ( rw::unprovenDefsVerbLegend( rw::UnprovenDefsVerb::SafeDelete, unprovenDefs > 0 ) + declinedClause ).c_str(),
                rw::modScopeLegend( hasModScope ),   // #60: exactly when a <c n="<file-scope>"> row is on this page
                rw::graphCountDisclosure( hasUnindexed ).c_str(), rw::rootRelPathsLegend( singleRoot ) );
}

// CU-2 fix round 1: is use site `u` one of `defs`' own definition rows — on a definition's declaring line, the initialising write
// (`LIMIT = 3`, an enum member `saturation = 2`), or, for a class-like definition, the read of its name on its own `class X:` line?
// --uses lists them as a write or a read; --safe-delete counts neither, so a definition read nowhere never reads uses-exist.
inline bool ownDefinitionSite( const rw::IngestResult& ing, std::span<const rw::NodeId> defs, const UseSite& u )
{
    if( u.role != rw::RefRole::Write && u.role != rw::RefRole::Read )
    {
        return false;
    }
    return std::ranges::any_of( defs, [ & ]( rw::NodeId d )
    {
        const rw::Symbol& s = ing.symbols[d];
        const bool classLike = s.kind == rw::SymKind::Class || s.kind == rw::SymKind::Struct || s.kind == rw::SymKind::Interface;
        return s.fileId == u.fileId && s.line == u.line && ( u.role == rw::RefRole::Write || classLike );
    } );
}

// count-floor: uses= is a floor when a definition is read/named rather than called and this run indexed no reads for its
// language. --safe-delete passes false: it reads the rich ingest (rw::needsValueUses), but reads miss type mentions. It never
// moves the count.
inline bool safeDeleteUsesFloor( const rw::IngestResult& ing, std::span<const rw::NodeId> defs, bool valueUsesCaptured )
{
    for( const rw::NodeId def : defs )
    {
        const rw::Symbol& ds = ing.symbols[def];
        if( rw::useFormOf( ds ) == rw::UseForm::NotCalls && !( valueUsesCaptured && rw::langFacts( ds.lang ).valueUsesArmed ) )
        {
            return true;
        }
    }
    return false;
}

// risk= NAMES what was found, never a go/no-go verdict: "none-found" (zero 1-hop callers AND zero use
// sites of any role — an ABSENCE of evidence, never evidence of absence: dynamic dispatch, callbacks and
// unindexed macros contribute no edge either, same as every call-graph surface here), "untested-radius"
// (callers/uses exist and NONE of the radius is test-covered), "uses-exist" (callers/uses exist and part of the
// radius is tested), or "unmodelled" (nothing found, but uses_floor=: a read/named kind those counts cannot see).
std::optional<int> runSafeDelete( const MainDispatch& d )
{
    using namespace rw;
    const Config&        cfg = d.cfg;
    const IngestResult&  ing = d.ing;
    const Graph&         g   = d.g;

    if( cfg.safeDeleteSym.empty() )
    {
        return std::nullopt;
    }

    // file:name disambiguates like --around/--lego/--edit-check/--impact/--uses/--callers. H1: the out-param is the
    // decl→def widening's RESIDUE — same-named definitions this selector found and could not tie to the file it
    // named, so every count below is read without them. Unreported, a drop reached the reader as callers="0"
    // risk="none-found": a "safe to delete" reading about definitions nobody walked.
    std::size_t               sdUnprovenDefs = 0;
    // BODILESS-SEED (contractseed.h): a contract method reads its implementors' bodies too (impls=); the selector's own matches lead
    const rw::ContractSeeds    sdContract = rw::widenContractSeeds( ing, g, resolveAllByNameQualified( ing, cfg.safeDeleteSym, &sdUnprovenDefs ) );
    const std::vector<NodeId>& defs       = sdContract.seeds;
    if( defs.empty() )
    {
        // §B4.2: the shared did-you-mean refusal every SYM-taking verb speaks (selectorrefuse.h).
        rw::emitTo( stderr, "{}\n", selectorNotFoundMessage( ing, "ripwire: --safe-delete symbol not found: ",
                                                               cfg.safeDeleteSym, "--safe-delete=" ).c_str() );
        return 1;
    }

    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool        sdSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string sdRootPrefix = sdSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    const auto         sdPathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return sdSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ fileId ], sdRootPrefix ) : std::string_view( ing.files[ fileId ] );
    };

    // 1-hop callers: the --callers walk (in-edges), unioned over every def this selector matched.
    std::vector<char>   sdSeenCaller( ing.symbols.size(), 0 );
    std::vector<NodeId> callerIds;
    {
        const auto* ro = g.inEdges.rowOffsets();
        const auto* ci = g.inEdges.colIndices();
        for( NodeId def : defs )
        {
            if( def >= ing.symbols.size() )
            {
                continue;
            }
            for( std::uint32_t k = ro[def]; k < ro[def + 1]; ++k )
            {
                if( NodeId c = ci[k]; c < sdSeenCaller.size() && !sdSeenCaller[c] ) { sdSeenCaller[c] = 1; callerIds.push_back( c ); }
            }
        }
    }
    std::sort( callerIds.begin(), callerIds.end(), [ & ]( NodeId a, NodeId b )
    {
        const Symbol& sa = ing.symbols[a];  const Symbol& sb = ing.symbols[b];
        if( sa.fileId != sb.fileId )
        {
            return ing.files[sa.fileId] < ing.files[sb.fileId];
        }
        return sa.line != sb.line ? sa.line < sb.line : sa.name < sb.name;
    } );

    // attrib-multidef (defattrib.h): which definition each caller row belongs to — the callers verb's own computation.
    const rw::OneHopAttribution sdAttr = rw::attributeOneHopAnswer( ing, g, defs, callerIds, /*towardMatches=*/true );

    // transitive blast radius: the --impact walk, verbatim.
    const std::vector<NodeId> reach = rw::transitiveCallers( g, defs );

    // every use-site: the --uses walk, verbatim. A "file:name" or "::" selector narrows here exactly as on
    // --uses (fileQualified/scopeNarrowed out of resolveUsesSelector) — --safe-delete takes --uses' own
    // selector grammar, unchanged.
    const UsesSelector        sel            = resolveUsesSelector( ing, cfg.safeDeleteSym, defs );
    const std::vector<char>   isChosenCaller = ( sel.fileQualified || sel.scopeNarrowed ) ? usesChosenCallers( ing, g, defs ) : std::vector<char>{};
    // CU-2 fix round 1: the literal-receiver filter's definitions exactly as --uses passes them (runUses), so the scan is --uses' own
    const std::vector<NodeId> literalDefs = ( sel.fileQualified || sel.scopeNarrowed ) ? rw::resolveAllByName( ing, sel.siteMatchName ) : std::vector<NodeId>{};
    std::size_t sdDeclinedLiteralCalls = 0;
    // The value index --uses' value-site filter reads (CU-2 fix round 1: passed in, not rebuilt inside the scan), also the one the
    // dead-code test and the <vrs> rows below read.
    const rw::ValueRefIndex   sdVri( ing );
    const std::string_view    sdRootForId = sdSingleRoot ? std::string_view( cfg.roots[0] ) : std::string_view{};
    std::vector<UseSite>      sites = collectUseSites( ing, sel, isChosenCaller, sdRootForId, defs, &sdVri, g.keptForwards,
                                                       { literalDefs, &sdDeclinedLiteralCalls }, g.provenSites, g.externalCallSites ).first;
    // CU-2 fix round 1: --uses' count= also holds the sites written through an alias of the definition (XF-ALIAS-HOP) and through a
    // function-like macro that calls it (BX1 FIX 2); counted here the same way, the alias rows hedged by name left out as count= leaves them
    const rw::AliasUsesFacts sdAliasFacts = appendAliasUseSites( ing, g, defs, sdRootForId, /*columnar=*/false, sites );
    rw::MacroCeilingCut      sdMacroCut;
    appendMacroUseSites( ing, g, defs, sdRootForId, sites, sdAliasFacts.hedged, sdMacroCut );
    sites.resize( sites.size() - sdAliasFacts.hedged );   // the hedged alias rows are the tail (appendMacroUseSites inserts before them)
    // CU-2 fix round 1: a definition's own line is the definition, never a use of it (ownDefinitionSite)
    std::erase_if( sites, [ & ]( const UseSite& u ) { return ownDefinitionSite( ing, defs, u ); } );
    // METAL-NAMEBOUND (gpunamebound.h): a GPU entry point's string literals are uses too — in uses= and in the evidence risk= reads
    const rw::GpuNameBound      sdNameBound  = rw::gpuNameBound( ing, defs, sel.siteMatchName, /*wantStrings=*/true, !cfg.noCache );
    const std::size_t           sdUseCount   = sites.size() + sdNameBound.strings.size();

    // tested= lens: an indexed test transitively CALLS the symbol — the identical rule computeQMetrics
    // applies for --metrics/--for/--exemplar (a test symbol is a SEED, never a covered production row
    // itself), re-derived here rather than reached through MainDispatch's testedPtr for the reason in the
    // header comment above. A6: the seed loop + forwardReach + exclusion now live in graph.h's
    // testSymbolForwardReach/isTestedByReach — --impact/--callers share this exact pair too.
    const std::vector<char> testReach = rw::testSymbolForwardReach( ing, g );
    const auto isTested = [ & ]( NodeId n ) -> bool { return rw::isTestedByReach( ing, testReach, n ); };

    bool testedSelf = false;
    for( NodeId def : defs )
    {
        if( isTested( def ) ) { testedSelf = true; break; }
    }
    // IMPACT-TEST-TIER: the radius in three tiers (graph.h radiusTiers) — a test definition in impact_reaches= is its own
    // count (radius_tests=), never untested production. risk= reads the production tiers (TIER-FOLLOWUP: a radius of tests alone is tests-only).
    const rw::RadiusTiers radius       = rw::radiusTiers( ing, testReach, reach );
    const std::size_t     radiusTested = radius.tested;

    // dead-code candidacy: --dead-code's own high-confidence shape, asked about ONE already-resolved
    // definition. Only meaningful at defs=1 — a contract is per definition site (same reasoning
    // --edit-check's overload fold states) — so a multi-def selector withholds the claim rather than
    // guessing which definition it would apply to.
    // Reference-as-value round: a function a table, field or argument holds is not dead — its value sites are uses
    // (sites above) and they keep dead_code_candidate at 0 by --dead-code's own rule (ValueRefIndex::isValueReferenced):
    // a row made inside the function itself (`timer_set( tick )` in tick) or a wrapper decorator does not.
    const rw::ValueRefRows  sdValueRefs = rw::withPatternRows( rw::valueRefCallerRows( ing, sdVri, defs ), rw::PatternIndex( ing, sdVri ), defs, true );
    const rw::VrRender      sdVr { sdSingleRoot, sdRootPrefix };   // the <vrs> rows' and the depth cut's paths
    // IX-3: name-template lookups that may name a def — rows and a risk reading, never a caller and never the dead set
    const std::vector<std::uint32_t>& sdPatterns = sdValueRefs.patternSites;
    const std::vector<std::uint32_t>& sdWide     = sdValueRefs.patternWideSites;   // too wide for a candidate list; still never none-found
    bool deadCodeCandidate = false;
    if( defs.size() == 1 && callerIds.empty() && !sdVri.isValueReferenced( defs[0] ) )
    {
        const Symbol& only = ing.symbols[ defs[0] ];
        if( deadCodeEligibleKind( ing, only ) )
        {
            std::FILE* file = std::fopen( diskPath( ing, only.fileId ).c_str(), "rb" );
            if( file )
            {
                std::fseek( file, 0, SEEK_END );
                const long byteCount = std::ftell( file );
                std::fseek( file, 0, SEEK_SET );
                std::string source;
                if( byteCount > 0 )
                {
                    source.resize( std::size_t( byteCount ) );
                    const std::size_t bytesRead = std::fread( source.data(), 1, std::size_t( byteCount ), file );
                    source.resize( bytesRead );
                }
                std::fclose( file );
                // 0.6.6 D4: the dead-code verb's own shape — a Python test-runner or decorator root is never a candidate
                deadCodeCandidate = quality::symbolHasStaticLinkage( only, source )
                                    && !quality::pythonDecoratedDef( only, source ) && !quality::pythonRunnerRoot( ing.files[ only.fileId ], only, source );
            }
        }
    }

    // amb=: callers whose OWN outgoing calls include at least one that resolved to more than one candidate
    // definition (g.ambOut, the identical per-symbol counter a map row's amb= reads) — a caveat that ONE of
    // the callers below may in fact be reaching a DIFFERENT same-named definition, never proof that this
    // one is. Disclosed in aggregate on the root and per-row below (read the source if which-target
    // matters — the same limit --edit-check/--for's amb= already carry).
    std::size_t ambiguousCallers = 0;
    for( NodeId c : callerIds )
    {
        if( c < g.ambOut.size() && g.ambOut[c] > 0 ) { ++ambiguousCallers; }
    }

    // count-floor (countfloor.h): callers= is a floor when the index holds evidence of a miss for THESE definitions;
    // uses= is a floor when a definition is read/named rather than called (below). Neither moves a count.
    const std::vector<std::vector<NodeId>> sdFloorSets{ defs };
    const CallerFloor sdFloor   = callerFloors( ing, g, sdFloorSets, &sdVri, crawlScopeFlags( d.cfg ) ).front();   // #1202: the floor's next= replays the corpus
    // CU-2: this verb reads the rich ingest now, yet its read scan misses type mentions (`using gemm_t = ns::MicroGemm<…>;` on vLLM),
    // so a read/named kind keeps the floor it had on the lean ingest: a class with no read found is unmodelled, never none-found
    const bool        usesFloor = safeDeleteUsesFloor( ing, defs, /*valueUsesCaptured=*/false );
    ENSURES( !usesFloor || sdFloor.isFloor );   // a NotCalls definition always floors callers= too (callerFloors' first rule)

    const bool  anyEvidence = !callerIds.empty() || sdUseCount > 0 || !sdValueRefs.rows.empty();   // a decorator row is not a use site, still evidence
    // lane declined-sites: declined calls whose candidate lists hold a definition (as --callers counts and lists them) — the
    // <dc> rows, file-first, cut at the callers verb's own cap (one constant, gates review Q6).
    const auto [ sdDeclinedCalls, sdDeclinedSites ] = rw::declinedCallsAndSites( ing, g, defs, /*wantCallers=*/true );
    // TIER-FOLLOWUP: untested-radius reads the PRODUCTION rows (radiusTiers): a radius of test definitions alone is tests-only
    // METAL-NAMEBOUND: a name check that could not read what it needed (name_bound_unread=) reads unmodelled, never none-found
    const bool  sdNameUnread = sdNameBound.unread && !anyEvidence;
    const char* risk        = safeDeleteRisk( anyEvidence, usesFloor || sdNameUnread, sdDeclinedCalls > 0, !sdPatterns.empty() || !sdWide.empty(),
                                              radius.untested > 0 && radiusTested == 0, !reach.empty() && radius.tests == reach.size(),
                                              sdContract.contracts > 0 );
    const bool  sdWideRows  = std::string_view( risk ) == "hedged" && !sdWide.empty();   // the <pdw> rows: exactly when they back risk=hedged

    std::vector<char> esc;
    const auto ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };

    // §G4: an XML comment may never contain the literal byte pair "--", so every sibling-verb mention below
    // is spelled WITHOUT its leading flag dashes (impact/uses/callers/dead-code, never --impact/--uses/
    // --callers/--dead-code) — the one departure from how this file's prose comments spell them elsewhere.
    //
    // 2026-09-02 (lane B, density round): this legend was 2,433 B of own prose ahead of a 376 B payload on a
    // one-caller symbol. Two sections now follow the SAME rule the quality-delta legend does — a definition
    // is emitted when the thing it defines is in the document. The defs union caveat is printed only when
    // defs really is above one, and risk= gets the sentence for the value THIS run reports rather than all
    // three, because a reader needs their own verdict spelled out, not a glossary of the other two. The
    // shared graphCountDisclosure() tail is untouched, byte for byte: test/floormarkcheck.sh pins it across
    // seven other verbs and a private shorter copy here would be exactly the dialect divergence it exists
    // to catch.
    // #60: exactly when an owner is one of the <c> rows this page prints. pageWindow is pure, so recomputing
    // it here (the legend streams BEFORE the rows) cannot disagree with the window the rows below take.
    const PageWindow sdLw = pageWindow( callerIds.size(), effectiveRowCap( cfg.pageLimit, 40 ), cfg.pageOffset );
    const rw::DeclinedSiteCut sdDcCut = rw::declinedSiteCut( sdDeclinedSites.size(), cfg.pageLimit, "--safe-delete=", cfg.safeDeleteSym,
                                                             std::size_t( effectiveRowCap( cfg.pageLimit, 40 ) ), /*columnar=*/false,
                                                             crawlScopeFlags( cfg ) );   // #1202: dc_next= replays the corpus

    // CALLSITE-AT: a <c> row's p= is where the CALLER is defined; the lines to open are its call sites, as pasteable
    // file:line tokens (editcheck.h rowCallSites: the uses verb's call-role filters, one scan of the reference table, the
    // callers verb's own sites_at= pass) over every caller row this page prints.
    const rw::RowCallSites sdSites =
        rw::rowCallSites( ing, defs, std::span<const NodeId>( callerIds ).subspan( sdLw.begin, sdLw.end - sdLw.begin ), sdVr, g );

    // Designated (train 27): two lanes each inserted a bool here at a different position; named fields keep two adjacent
    // bools from trading places silently in a positional aggregate.
    std::vector<char> sdNamed;
    rw::defTableMarkNamed( sdNamed, sdAttr.groups, sdAttr.tokens, sdLw.begin, sdLw.end );
    const rw::DefTableListing sdListing  = rw::defTableListing( sdAttr.groups, sdNamed );
    bool                      sdHasSplit = false;
    bool                      sdHasLink  = false;
    bool                      sdHasMiss  = false;
    for( std::size_t i = sdLw.begin; i < sdLw.end && ( !sdHasSplit || !sdHasLink || !sdHasMiss ); ++i )
    {
        sdHasSplit = sdHasSplit || sdAttr.splitArm( i );
        sdHasLink  = sdHasLink || rw::oneHopRowIsLink( g, defs, callerIds[ i ], true );
        sdHasMiss  = sdHasMiss || rw::oneHopRowIsLink( g, defs, callerIds[ i ], true, &g.outAnchorMiss );
    }
    const std::vector<rw::DeclinedSiteView> sdDc =
        rw::declinedSiteViews( ing, g, std::span<const std::uint32_t>( sdDeclinedSites ).first( sdDcCut.shown ), /*callersForm=*/true, defs, sdAttr.groups,
                               sdVr, cfg.legend == "full" );
    emitSafeDeleteLegend( defs.size(), sdUnprovenDefs, ambiguousCallers, risk,
                          SafeDeleteLegendFlags{ .singleRoot = sdSingleRoot, .hasUnindexed = rw::graphGaugeClauses( g ),
                                                 .hasModScope = anyModuleScopeRow( ing, std::span<const NodeId>( callerIds ).subspan( sdLw.begin, sdLw.end - sdLw.begin ) ),
                                                 .declinedCalls = sdDeclinedCalls, .gateDeclined = g.gateDeclinedCalls > 0, .stdDeclined = g.stdMemberDeclinedCalls > 0,
                                                 .valueRefs = sdValueRefs.rows.size(), .patternDispatch = !sdPatterns.empty() || !sdWide.empty(), .patternWideRows = sdWideRows, .slotJoin = sdValueRefs.slotCallers, .slotCands = sdValueRefs.slotCands, .callersFloor = sdFloor.isFloor, .usesFloor = usesFloor, .viaMacroCapped = sdMacroCut.withheld > 0,
                                                 .hasSitesAt = sdSites.any, .sitesCut = sdSites.anyCut, .valueRefDepthCut = sdValueRefs.depthCut.files > 0,
                                                 .defTable = sdAttr.groups.multi(), .defTableCut = sdListing.cut, .splitArms = sdHasSplit,
                                                 .linkRows = sdHasLink, .anchorRows = sdHasMiss,
                                                 .declinedSites = rw::declinedSitesLegendFlags( sdDc, /*callersForm=*/true, sdDcCut ),
                                                 .contract = sdContract.contracts > 0, .radiusTests = radius.tests, .testsIgnored = cfg.ignoreTests,
                                                 .emptyRadius = reach.empty(),
                                                 .nameBound = rw::gpuNameBoundLegend( sdNameBound, rw::GpuNameBoundVerb::SafeDelete ) } );

    if( sdDeclinedLiteralCalls > 0 )
    {
        rw::emitTo( stdout, "<!-- ripwire safe-delete: {}risk= describes retained evidence after these exclusions. -->", rw::declinedLiteralCallsLegend( true ) );
    }
    const Symbol&      lead = ing.symbols[ defs[0] ];   // resolveAllByNameQualified's name tier arrives tower-ordered — defs[0] is the
                                                        // tower front (kind, leading language, path, line, name), the same orientation
                                                        // convention --impact/--uses/--callers's of=/defs= pairing relies on when defs > 1.
    const PageWindow   cw   = pageWindow( callerIds.size(), effectiveRowCap( cfg.pageLimit, 40 ), cfg.pageOffset );
    ASSUME( cw.begin == sdLw.begin && cw.end == sdLw.end, "pageWindow is pure: the rows' window is the legend's (sdSites is indexed by it)" );
    char               cab[ kPageDisclosureCap ];
    const std::string  sdRootAttr = sdSingleRoot ? ( " root=\"" + ex( cfg.roots[0] ) + "\"" ) : std::string();
    // count-floor: each marker straight after the count it qualifies (absent when the index holds no evidence of a miss),
    // and the follow-up last, after root= — the place every other verb's next= rides.
    const char* const sdCallersFloorAttr = sdFloor.isFloor ? " callers_floor=\"1\"" : "";
    // PR #1223 review: after uses=, the macro ceiling's cut as --uses carries it (absent when nothing was withheld)
    const std::string sdUsesFloorAttr    = ( usesFloor ? " uses_floor=\"1\"" : "" ) + rw::viaMacroCappedAttrXml( ing, sdMacroCut, "--uses=" );
    // CALLSITE-AT: a row whose sites_at= list was cut needs the call that lists the rest; when no floor already named one,
    // next= is the uses verb on the same selector (the floor's own next= is that call or the literal scan, both of which list it).
    // METAL-NAMEBOUND: beside an unread name check's unmodelled, the literal grep for the name (no caller, so no cut row either).
    const std::string sdNextAttr = rw::nextAttrXml( !sdFloor.next.empty() ? sdFloor.next
                                                    : sdNameUnread        ? rw::nextFlag( "--grep=", sel.siteMatchName ) + crawlScopeFlags( cfg )
                                                    : sdSites.anyCut      ? rw::nextFlag( "--uses=", cfg.safeDeleteSym ) + crawlScopeFlags( cfg ) : std::string() );   // #1202
    rw::emitTo( stdout, "<safe-delete sym=\"{}\" t=\"{}\" p=\"{}:{}\" defs=\"{}\" callers=\"{}\"{} ambiguous_callers=\"{}\" "
                "impact_reaches=\"{}\" uses=\"{}\"{} tested_self=\"{}\" radius_tested=\"{}\" radius_untested=\"{}\"{} "
                "dead_code_candidate=\"{}\" risk=\"{}\"{}{}{}{}{}{}{}{}>",
                ex( cfg.safeDeleteSym ).c_str(), symTag( lead.kind ), ex( sdPathRel( lead.fileId ) ).c_str(), lead.line,
                defs.size(), callerIds.size(), sdCallersFloorAttr, ambiguousCallers, reach.size(), sdUseCount, sdUsesFloorAttr.c_str(),
                testedSelf ? 1 : 0, radiusTested, radius.untested,
                rw::radiusTestTierFields( radius.tests, cfg.ignoreTests, /*json=*/false ),   // IMPACT-TEST-TIER: absent when inert
                deadCodeCandidate ? 1 : 0, risk,
                ( std::string( rw::gpuNameBoundAttrXml( sdNameBound ) ) + rw::unprovenDefsAttrXml( sdUnprovenDefs )
                  + rw::implsAttrXml( sdContract.contracts, sdContract.impls ) ).c_str(),   // METAL-NAMEBOUND, H1, BODILESS-SEED: beside the verdict they qualify; absent at zero
                ( rw::declinedCallsAttrXml( sdDeclinedCalls ) + rw::declinedSiteCutAttrXml( sdDcCut ) + rw::declinedLiteralCallsAttrXml( sdDeclinedLiteralCalls ) ).c_str(), // beside risk= too: declined calls that may reach it (+ the <dc> cut); absent at zero
                ( rw::valueRefsCountAttrXml( sdValueRefs.rows.size() ) + rw::valueRefsDepthAttrXml( ing, sdValueRefs.depthCut, sdVr )
                  + rw::patternDispatchAttrXml( sdPatterns.size(), sdWide.size() ) ), // value uses + IX-3 template lookups: never in callers=/impact_reaches=; absent at zero
                pageDisclosure( cab, sizeof( cab ), cw.end - cw.begin, callerIds.size(), cw.end, cfg.pageLimit, cfg.pageOffset, true ),
                rw::graphCountFloorAttrXml( g ).c_str(), sdRootAttr.c_str(), sdNextAttr.c_str(),
                rw::defsListedAttrXml( sdAttr.groups, sdListing ) );   // attrib-multidef: a cut table says so
    rw::emitRaw( stdout, rw::defTableXml( ing, sdAttr.groups, sdListing, sdSingleRoot ? std::string_view( sdRootPrefix ) : std::string_view() ).c_str() );
    for( std::size_t i = cw.begin; i < cw.end; ++i )
    {
        const NodeId  callerId = callerIds[i];
        const Symbol& cs       = ing.symbols[ callerId ];
        rw::emitTo( stdout, "<c n=\"{}\" p=\"{}:{}\"", ex( cs.name ).c_str(), ex( sdPathRel( cs.fileId ) ).c_str(), cs.line );
        // CALLSITE-AT: the sites to open as pasteable file:line tokens, beside the definition line (absent when none)
        rw::emitTo( stdout, "{}", rw::callSitesAttrXml( sdSites.tokens[ i - cw.begin ], sdSites.totals[ i - cw.begin ] ) );
        if( callerId < g.ambOut.size() && g.ambOut[ callerId ] > 0 )
        {
            rw::emitTo( stdout, " amb=\"{}\"", g.ambOut[ callerId ] );   // M15: the same COUNT a map row's amb= prints — one meaning, one unit
        }
        rw::emitTo( stdout, "{}{}{}/>", rw::splitArmAttrXml( sdAttr.splitArm( i ) ), rw::ofDefAttrXml( sdAttr.groups, sdAttr.tokens, i ),
                    std::string( rw::viaEdgeAttr( false, rw::oneHopRowIsLink( g, defs, callerId, true ) ) )
                      + rw::anchorMissAttr( rw::oneHopRowIsLink( g, defs, callerId, true, &g.outAnchorMiss ) ) );   // a direct markdown link
    }
    rw::emitTo( stdout, "{}{}</safe-delete>", rw::declinedSitesXml( sdDc, /*callersForm=*/true ),   // lane declined-sites: each declined possible caller, after the <c> rows
                rw::valueRefsXml( ing, sdValueRefs, true, sdVr, "--uses=" + std::string( cfg.safeDeleteSym ) ) + rw::patternDispatchXml( ing, sdPatterns, sdVr )
                    + ( sdWideRows ? rw::patternDispatchXml( ing, sdWide, sdVr, /*wide=*/true ) : std::string() ) );
    return 0;
}

// ── lane/paper-slice: --slice=SYM[:VAR] — statement-level def-use rows as a queryable primitive ─────────
//
// MOTIVATION: ARISE (arXiv:2605.03117) measured statement-level definition-use edges exposed as a
// queryable agent primitive at +17pp Function Recall@1 on SWE-bench Lite; this is the bounded v1
// (NAME-BASED, intra-procedural, one uniquely-resolved definition — src/slice.h owns the contract and
// its stated limits).
//
// SPEC GRAMMAR — two-phase, deterministic: the WHOLE spec is tried as a symbol selector first (bare
// --slice=SYM inventory; this is also what lets a canonical id containing "::" through unsplit), and
// only when that matches nothing is the tail after the LAST ':' read as VAR with the head as the
// selector (--slice=SYM:VAR / --slice=file:SYM:VAR). The refusal for a total miss names BOTH readings,
// because either half can be the fault.
//
// §A6a like --edit-check: a selector matching more than ONE definition is REFUSED with the spellings
// that pick one — a slice of "some overload" is an answer about a body the caller may never have meant,
// worse than no answer. editCheckGroups supplies the spellings so the two verbs cannot drift.
// ── the at flag: FILE:LINE → the enclosing-definition chain (ARISE get_enclosing_scopes parity) ────────
//
// The report half of the line-seeded addressing pair (graph.h::resolveAtSeed): bare `at` answers "what
// definitions enclose this location", and the SAME seed spelled `@FILE:LINE` in any SYM selector position
// resolves to the chain's innermost row. Everything this prints is a fact off the index plus one file read;
// a seed no indexed definition spans is REFUSED with the shared diagnosis (selectorrefuse.h), never
// answered with an empty chain — an empty success and a refusal are different claims.
std::optional<int> runAt( const MainDispatch& d )
{
    using namespace rw;
    const Config&       cfg = d.cfg;
    const IngestResult& ing = d.ing;

    if( cfg.atSpec.empty() )
    {
        return std::nullopt;
    }

    const AtSeed seed = resolveAtSeed( ing, cfg.atSpec );
    if( seed.fault != AtFault::None )
    {
        rw::emitTo( stderr, "ripwire: the at flag's seed '{}' named no location{}\n",
                      std::string( cfg.atSpec ).c_str(), atSeedFaultClause( ing, seed ).c_str() );
        return 1;
    }

    std::vector<char> esc;
    const auto ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };

    const bool         atSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  atRootPrefix = atSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    const std::string_view seedPath = atSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ seed.fileId ], atRootPrefix )
                                                   : std::string_view( ing.files[ seed.fileId ] );
    // 1-based line holding byte b: the last lineStarts entry at or before b
    const auto lineOfByte = [ & ]( std::uint32_t b ) -> std::uint32_t
    {
        const auto it = rw::sortutil::upperBound( seed.lineStarts.begin(), seed.lineStarts.end(), b );
        return std::uint32_t( it - seed.lineStarts.begin() );
    };

    rw::emitTo( stdout, "<!-- ripwire at: the ENCLOSING-DEFINITION CHAIN at one FILE:LINE seed. p= the resolved file, "
                 "l= the 1-based seed line, sym= the innermost enclosing definition's name (what the same seed "
                 "resolves to in a selector position), chain= the row count. Rows are INDEXED definitions only, "
                 "outermost first, innermost last: n= the definition's name, t= its kind tag, l= its own start "
                 "line, el= its end line (1-based, inclusive). A namespace or any construct the index does not "
                 "carry is NOT a row, so an outer scope can be absent rather than misnamed; a seed line inside no "
                 "indexed definition is refused, never served as an empty chain. The same seed composes into any "
                 "SYM selector as @FILE:LINE (callers, callees, impact, around, expand, uses, edit-check, slice, "
                 "safe-delete, path, connect) and resolves to the innermost row. -->"
                 "{}", rootRelPathsLegend( atSingleRoot ) );
    rw::emitTo( stdout, "<at p=\"{}\" l=\"{}\" sym=\"{}\" chain=\"{}\"",
                 ex( seedPath ).c_str(), seed.line, ex( ing.symbols[ seed.chain.back() ].name ).c_str(), seed.chain.size() );
    if( atSingleRoot )
    {
        rw::emitTo( stdout, " root=\"{}\"", ex( cfg.roots[0] ).c_str() );
    }
    rw::emitTo( stdout, ">" );
    for( const NodeId id : seed.chain )
    {
        const Symbol& s = ing.symbols[ id ];
        rw::emitTo( stdout, "<s n=\"{}\" t=\"{}\" l=\"{}\" el=\"{}\"/>",
                     ex( s.name ).c_str(), symTag( s.kind ), s.line, lineOfByte( s.endByte > 0 ? s.endByte - 1 : 0 ) );
    }
    rw::emitTo( stdout, "</at>\n" );
    return 0;
}

// The --at seed's effect on --slice's resolution (lane/tc-sliceat), in one place so runSlice reads as its
// phases. Mutates the resolution triple in place; returns the exit code when the seed REFUSES the run
// (fault, or seed-vs-spec disagreement), std::nullopt to proceed. Three cases, in order:
//   fault      → the shared at-diagnosis (selectorrefuse.h), exit 1;
//   spec is a plain identifier naming no symbol → the ARISE VARIABLE half: slice it inside the seed's
//                innermost enclosing definition (an unknown identifier still lands in the locals-listing
//                refusal downstream, never a silent inventory);
//   spec matched definitions → the seed NARROWS them to the definition(s) enclosing the seed line, the
//                innermost winning; a seed enclosed by none of them is a DISAGREEMENT, refused naming both
//                sides — a slice of a body the caller may not have meant is worse than no answer (§A6a).
inline std::optional<int> sliceApplyAtSeed( const rw::IngestResult& ing, const rw::Config& cfg, const rw::AtSeed& seed,
                                            std::vector<rw::NodeId>& matches, std::string_view& selector,
                                            std::string_view& varName )
{
    using namespace rw;

    if( seed.fault != AtFault::None )
    {
        rw::emitTo( stderr, "ripwire: --slice: the at seed '{}' named no location{}\n",
                      std::string( cfg.atSpec ).c_str(), atSeedFaultClause( ing, seed ).c_str() );
        return 1;
    }

    if( matches.empty() && cfg.sliceSpec.find( ':' ) == std::string_view::npos )
    {
        matches  = { seed.chain.back() };
        varName  = cfg.sliceSpec;
        selector = std::string_view( ing.symbols[ seed.chain.back() ].name );
        return std::nullopt;
    }

    if( !matches.empty() )
    {
        NodeId narrowed = kNoNode;
        for( const NodeId chainId : seed.chain )   // outermost→innermost: the last hit is the innermost
        {
            if( std::find( matches.begin(), matches.end(), chainId ) != matches.end() )
            {
                narrowed = chainId;
            }
        }
        if( narrowed == kNoNode )
        {
            const Symbol& innermost = ing.symbols[ seed.chain.back() ];
            rw::emitTo( stderr, "ripwire: --slice: the --at seed {} is inside '{}' ({}:{}), which is not among the {} "
                                  "definition(s) '--slice={}' matches — the seed and the spec disagree; drop one of them\n",
                          std::string( cfg.atSpec ).c_str(), innermost.name.c_str(), ing.files[ innermost.fileId ].c_str(),
                          innermost.line, matches.size(), std::string( cfg.sliceSpec ).c_str() );
            return 1;
        }
        matches = { narrowed };
    }
    return std::nullopt;
}

// ── card A4: --since=REV beside --slice — the DEPENDENCE diff against a committed tree ───────────────
//
// Lifted out of runSlice for the same reason sliceApplyAtSeed was: the verb's body is a RESOLUTION
// LADDER, and a second concern spliced into the middle of it is how that ladder stops being readable.
// Returns a value ONLY to refuse; nullopt means "nothing to do" (no --since) or "rendered, see the two
// out-parameters". src/slicediff.h owns every rule about what the diff means.
inline std::optional<int> sliceSincePrepare( const MainDispatch& d, std::string_view selector, std::string_view varName,
                                             const std::string& path, const rw::Symbol& sym, rw::slicev::SliceFam fam,
                                             const ::TSLanguage* grammar, const rw::slicev::SliceScan& scan, const std::string& src,
                                             std::string& legendOut, std::string& bodyOut, rw::slicev::SliceEmitOpts& emit )
{
    ASSUME_NO_ALIAS( legendOut, bodyOut );
    const rw::Config& cfg = d.cfg;
    if( cfg.since.empty() )
    {
        return std::nullopt;
    }
    // The diff is of the SEED VARIABLE's own statement rows, so it needs one: a bare --slice=SYM inventory
    // has no variable to have a def-use history. Refused, never silently ignored — the emptyvaluerefusecheck
    // ruling that a flag doing nothing on a run is a bug, not a no-op.
    if( varName.empty() )
    {
        rw::emitTo( stderr, "ripwire: --since={} beside --slice diffs ONE variable's def-use slice, and --slice={} named no "
                              "variable — bare --slice={} lists the sliceable locals; pick one and re-run as --slice={}:VAR "
                              "--since={}\n", std::string_view( cfg.since.data(), cfg.since.size() ), std::string( selector ).c_str(),
                      std::string( selector ).c_str(), std::string( selector ).c_str(), std::string_view( cfg.since.data(), cfg.since.size() ) );
        return 1;
    }
    const std::string relPath = std::string( rw::sarif::rootRelativeUri( path, rw::sarif::rootPrefixOf( d.root ) ) );
    rw::slicediff::Out sd = rw::slicediff::compute( d.root, std::string( cfg.since ), relPath, sym, fam, grammar, varName,
                                                    scan, src, d.redactPtr, cfg.maxFileBytes, d.valueUses,
                                                    emit.compactLegend );
    if( !sd.ok )
    {
        rw::emitTo( stderr, "{}\n", sd.err.c_str() );
        return 1;
    }
    legendOut       = std::move( sd.legend );
    bodyOut         = std::move( sd.body );
    emit.sinceLegend = &legendOut;   // the two out-parameters OWN the bytes; the emitter only borrows them
    emit.sinceBody   = &bodyOut;
    return std::nullopt;
}

std::optional<int> runSlice( const MainDispatch& d )
{
    using namespace rw;
    const Config&       cfg = d.cfg;
    const IngestResult& ing = d.ing;

    if( cfg.sliceSpec.empty() )
    {
        return std::nullopt;
    }
    if( d.multiRoot )
    {
        rw::emitTo( stderr, "ripwire: --slice is single-root only (it re-parses the definition's on-disk file, which a merged "
                              "multi-root graph cannot address unambiguously) — run it per root\n" );
        return 1;
    }

    // ── the two-phase spec split ───────────────────────────────────────────────────────────────────────
    // H1: `slUnprovenDefs` is the decl→def residue of whichever reading produced `matches` (the HEAD:VAR retry overwrites the
    // whole-spelling one). A slice of the declaration those definitions were dropped from reads its own text alone, so
    // unreported, the drop reached the reader as uses="0".
    std::string_view    selector       = cfg.sliceSpec;
    std::string_view    varName;
    std::size_t         slUnprovenDefs = 0;
    std::vector<NodeId> matches        = resolveAllByNameQualified( ing, selector, &slUnprovenDefs );
    if( matches.empty() )
    {
        const std::size_t lastColon = cfg.sliceSpec.rfind( ':' );
        if( lastColon != std::string_view::npos && lastColon > 0 && lastColon + 1 < cfg.sliceSpec.size() )
        {
            selector = cfg.sliceSpec.substr( 0, lastColon );
            varName  = cfg.sliceSpec.substr( lastColon + 1 );
            matches  = resolveAllByNameQualified( ing, selector, &slUnprovenDefs );
        }
    }

    // ── the line seed (lane/tc-sliceat): --at=FILE:LINE beside --slice is this verb's SEED, never a
    //    dropped competing verb (scanReportVerbPrecedence excludes the pair) — ARISE's own slicer is
    //    seeded at (file, line[, variable]), and the at machinery already owns the resolution. The
    //    @FILE:LINE selector spelling is the SAME seed in the spec position, so both carry the same
    //    disclosure; carrying BOTH spellings is two seeds and refuses (never a silent pick).
    const bool selectorAtLed = !selector.empty() && selector.front() == '@';
    const bool atSeeded      = !cfg.atSpec.empty();
    if( atSeeded && selectorAtLed )
    {
        rw::emitTo( stderr, "ripwire: --slice={} already carries an @FILE:LINE seed — one seed per run: drop --at={} or "
                              "spell the seed once\n",
                      std::string( cfg.sliceSpec ).c_str(), std::string( cfg.atSpec ).c_str() );
        return 1;
    }

    AtSeed seed{};
    if( atSeeded )
    {
        seed = resolveAtSeed( ing, cfg.atSpec );
        if( std::optional<int> refused = sliceApplyAtSeed( ing, cfg, seed, matches, selector, varName ) )
        {
            return refused;
        }
    }

    if( matches.empty() )
    {
        // both readings missed — refuse in the --expand compose shape, naming the grammar so the caller
        // knows the VAR half was tried too (the shared clause diagnoses the selector's own fault line)
        rw::emitTo( stderr, "ripwire: --slice={} matched no symbol (tried the whole spec as a selector, then HEAD:VAR){}\n",
                      std::string( cfg.sliceSpec ).c_str(), rw::selectorFaultClause( ing, selector, "--slice=" ).c_str() );
        return 1;
    }

    // ── §A6a ambiguity refusal ─────────────────────────────────────────────────────────────────────────
    if( matches.size() > 1 )
    {
        const std::vector<EditCheckGroup> groups = editCheckGroups( ing, d.g, matches );
        std::string spellings;
        const std::size_t shownCount = std::min<std::size_t>( groups.size(), kEditCheckSpellingsShown );
        for( std::size_t groupIndex = 0; groupIndex < shownCount; ++groupIndex )
        {
            spellings += ( groupIndex ? ", " : "" ) + groups[ groupIndex ].spelling;
        }
        if( groups.size() > shownCount )
        {
            spellings += " (+" + std::to_string( groups.size() - shownCount ) + " more)";
        }
        const std::string varSuffix = varName.empty() ? std::string() : ( ":" + std::string( varName ) );
        rw::emitTo( stderr, "ripwire: --slice: '{}' matches {} definitions — a slice reads exactly ONE body, so an ambiguous "
                              "selector is refused, never silently narrowed. Qualify one: {} — e.g. --slice={}{}{}\n",
                      std::string( selector ).c_str(), matches.size(), spellings.c_str(), groups[0].spelling.c_str(), varSuffix.c_str(),
                      groups.size() == 1 ? " (same-spelling overloads cannot be separated yet)" : "" );
        return 1;
    }

    const NodeId  focus = matches[0];
    const Symbol& sym   = ing.symbols[ focus ];

    // ── served-language gate — an honest refusal, never an empty success ───────────────────────────────
    const slicev::SliceFam fam = slicev::sliceFamilyOf( sym.lang );
    if( fam == slicev::SliceFam::None )
    {
        rw::emitTo( stderr, "ripwire: --slice: slice not served for {} yet (served: {}) — the def-use classification is a "
                              "verified per-grammar parent-kind read, and {}'s has not been built\n",
                      langTag( sym.lang ), slicev::kSliceServedList, langTag( sym.lang ) );
        return 1;
    }

    // ── read + re-parse the ONE file holding the definition ────────────────────────────────────────────
    const std::string& path = diskPath( ing, sym.fileId );
    std::string        src;
    if( std::FILE* in = std::fopen( path.c_str(), "rb" ) )
    {
        char        buf[ 4096 ];
        std::size_t n = 0;
        while( ( n = std::fread( buf, 1, sizeof( buf ), in ) ) > 0 )
        {
            src.append( buf, n );
        }
        std::fclose( in );
    }
    else
    {
        DISCLOSE( Diagnostics::answerRefused, "--slice exits 1 naming the unreadable file on stderr; no slice is printed",
                  "slice: definition file unreadable" );
        rw::emitTo( stderr, "ripwire: --slice: cannot read {} — the slice re-parses the definition's file and has nothing to walk\n", path.c_str() );
        return 1;
    }

    const ::TSLanguage* grammar = sliceGrammarForFile( path );
    slicev::SliceScan   scan    = slicev::sliceScanDefinition( src, sym, fam, grammar, varName );   // re-scanned below on a seed pre-pick
    if( scan.tooDeep )
    {
        rw::emitTo( stderr, "ripwire: --slice: {} in {} nests deeper than {} syntax levels — refused: the slice walks recurse once per "
                              "level, and a definition this deep would exhaust the stack\n", sym.name, path, slicev::kMaxSliceDepth );
        return 1;
    }
    if( !scan.parseOk )
    {
        DISCLOSE( Diagnostics::answerRefused, "--slice exits 1 naming the file it could not re-parse on stderr; no slice is printed",
                  "slice: definition re-parse failed" );
        rw::emitTo( stderr, "ripwire: --slice: could not re-parse {} (grammar missing, or the indexed span no longer fits the "
                              "file — a stale index; re-run without --no-reindex or check --doctor)\n", path.c_str() );
        return 1;
    }

    // ── unknown-var refusal, offering the sliceable locals ─────────────────────────────────────────────
    if( !varName.empty() && scan.occ.empty() )
    {
        std::string locals;
        std::vector<slicev::SliceLocal> ordered = scan.locals;
        std::sort( ordered.begin(), ordered.end(), []( const slicev::SliceLocal& a, const slicev::SliceLocal& b )
                   { return a.line != b.line ? a.line < b.line : a.name < b.name; } );
        for( std::size_t localIndex = 0; localIndex < ordered.size(); ++localIndex )
        {
            locals += ( localIndex ? ", " : "" ) + ordered[ localIndex ].name;
        }
        rw::emitTo( stderr, "ripwire: --slice: no occurrence of '{}' in {} — sliceable locals: {} (bare --slice={} lists them "
                              "with first-def lines)\n",
                      std::string( varName ).c_str(), sym.name.c_str(), locals.empty() ? "(none found)" : locals.c_str(),
                      std::string( selector ).c_str() );
        return 1;
    }

    // ── the seed's variable half (lane/tc-sliceat): pre-pick, or mark the candidates ───────────────────
    // A seeded run with no VAR reads the seed LINE: exactly one sliceable local named there is the
    // paper's (file, line, variable) seed completed — pre-picked and DISCLOSED (var_from="seed"); zero
    // or several serve the inventory with the candidates marked (seed_vars= / per-row seed="1"), never a
    // guess. The disclosure record rides every seeded run, both spellings.
    slicev::SliceSeedInfo seedInfo;
    bool                  seededRun = false;
    std::string           pickedVar;                       // owns the pre-picked name (varName is a view)
    std::uint32_t         seedLine  = 0;
    if( atSeeded )
    {
        seedLine      = seed.line;
        seedInfo.spec = std::string( cfg.atSpec );
        seededRun     = true;
    }
    else if( selectorAtLed )
    {
        const AtSeed selSeed = resolveAtSeed( ing, selector.substr( 1 ) );   // the resolver already accepted this spelling
        if( selSeed.fault == AtFault::None )
        {
            seedLine      = selSeed.line;
            seedInfo.spec = std::string( selector.substr( 1 ) );
            seededRun     = true;
        }
    }
    if( seededRun && varName.empty() )
    {
        seedInfo.seedVars     = slicev::sliceSeedLineLocals( scan, seedLine );
        seedInfo.seedVarCount = seedInfo.seedVars.size();
        if( seedInfo.seedVarCount == 1 )
        {
            pickedVar            = seedInfo.seedVars.front();
            varName              = pickedVar;
            seedInfo.varFromSeed = true;
            scan                 = slicev::sliceScanDefinition( src, sym, fam, grammar, varName );   // the same scan a :VAR spec runs
        }
    }

    // ── rung 2 (lane/or-arise): the transitive cross-statement flow, when --slice-flow asks for it ─────
    // validateConfig already vetted the direction value and the flag pairings; what only THIS point can
    // know is whether the spec carried a seed VAR — the flow's one hard prerequisite.
    const bool flowActive = !cfg.sliceFlow.empty();
    if( flowActive && varName.empty() )
    {
        rw::emitTo( stderr, "ripwire: --slice-flow needs a seed variable — bare --slice={} lists the sliceable locals; pick one "
                              "and re-run as --slice={}:VAR --slice-flow={}\n",
                      std::string( selector ).c_str(), std::string( selector ).c_str(), std::string( cfg.sliceFlow ).c_str() );
        return 1;
    }

    slicev::SliceFlowOut  flowOut;
    slicev::SliceFlowSpec flowSpec;
    flowSpec.dir   = cfg.sliceFlow == "back" ? slicev::SliceFlowDir::Back
                   : cfg.sliceFlow == "fwd"  ? slicev::SliceFlowDir::Fwd
                                             : slicev::SliceFlowDir::Both;
    flowSpec.bound = cfg.sliceDepth > 0 ? std::uint32_t( cfg.sliceDepth ) : slicev::kSliceFlowDefaultDepth;
    if( flowActive )
    {
        flowOut      = slicev::sliceFlowCompute( scan, varName, flowSpec.dir, flowSpec.bound );
        flowSpec.out = &flowOut;
    }

    slicev::SliceEmitOpts emit;
    emit.flow          = flowActive ? &flowSpec : nullptr;
    emit.seed          = seededRun ? &seedInfo : nullptr;
    emit.compactLegend = cfg.legend == "compact";   // the ripwire.slice/v1 dialect: legend only, rows byte-identical
    emit.unprovenDefs  = slUnprovenDefs;            // H1: unproven_defs= on the root and its clause, absent at zero

    std::string sinceLegend, sinceBody;             // card A4: owned here, pointed at by emit on success
    if( std::optional<int> refused = sliceSincePrepare( d, selector, varName, path, sym, fam, grammar, scan, src,
                                                        sinceLegend, sinceBody, emit ) )
    {
        return refused;
    }
    const std::string xml = slicev::sliceBundleText( ing, d.root, focus, varName, scan, src, d.redactPtr, emit );
    std::fwrite( xml.data(), 1, xml.size(), stdout );
    return 0;
}

// ── G4 VERIFY-A-CLAIM: --verify="CLAIM" — one structured claim, a three-valued verdict, evidence inline ──
//
// The claim grammar and the verdict/limit vocabularies live in src/verify.h; test/verifycheck.sh pins the
// whole contract. This handler REUSES the sibling machinery verb-for-verb — shortestPathAny (--path),
// collectUseSites (--uses), grepCollect/grepEnrich (--grep), transitiveCallers (--impact) — because the gap
// the usage mine measured was never the data: it was that verification took a multi-call chain plus manual
// reading. The honesty split is the heart: a witness CONFIRMS; only a complete literal scan (or a printed
// witness against an absence-claim) REFUTES; every model-bounded absence is NOT-ESTABLISHED with limit=
// naming the bound. complete= is computed from the scan's own honesty bits (T1) and never co-occurs with
// counts_floor= — a false completeness claim is the worst bug this tool can ship.
std::optional<int> runVerify( const MainDispatch& d )
{
    using namespace rw;
    const Config&       cfg = d.cfg;
    const IngestResult& ing = d.ing;
    const Graph&        g   = d.g;
    const std::string   vfFloor = rw::graphCountFloorAttrXml( g );   // M15: gauge + marker, one string for every openRoot shape (a temporary's c_str() would dangle in the honesty ternary)

    if( cfg.verifyClaim.empty() )
    {
        return std::nullopt;
    }

    const verify::Claim claim = verify::parseClaim( cfg.verifyClaim );
    if( !claim.ok )
    {
        rw::emitTo( stderr, "{}\n", claim.err.c_str() );
        return 1;
    }

    // bounded evidence SAMPLE — verdicts are always computed on the FULL sets, only the printed rows
    // window; the root's disclosure pair says so per the truncation vocabulary (src/pageview.h rules 1-3).
    constexpr int kEvidenceCap = 20;

    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };

    // M12: --verify was the one path-emitting verb with NO root= at all — every p= below printed
    // ing.files[...] verbatim, "./src/main.cpp:986" on a relative root, while every sibling verb
    // (--callers/--uses/--path/--graph-query) strips the same leading "./" via rootRelativeUri and
    // discloses root= on its own element. Same single-root condition every other verb's root= uses.
    const bool         verSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  verRootPrefix = verSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    const std::string  verRootAttr   = verSingleRoot ? ( " root=\"" + ex( cfg.roots[0] ) + "\"" ) : std::string();
    const auto          verPathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return verSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ fileId ], verRootPrefix ) : std::string_view( ing.files[ fileId ] );
    };

    // the sibling verbs' own row grammar for symbol evidence (--path/--graph-query rows)
    const auto emitSymRow = [ & ]( NodeId n )
    {
        const Symbol& s = ing.symbols[n];
        rw::emitTo( stdout, "<s t=\"{}\" n=\"{}\" p=\"{}:{}\"/>", symTag( s.kind ), ex( s.name ).c_str(), ex( verPathRel( s.fileId ) ).c_str(), s.line );
    };

    // the FILE argument: a path substring over the indexed tree (filePathContains — the file: qualifier's
    // own rule). A claim about a file the index never saw REFUSES: no verdict about it could be a
    // measurement, and the skipped verb is where "why is it not indexed" lives.
    std::vector<char> fileFlags;
    const auto        matchFiles = [ & ]( std::string_view filePat ) -> bool
    {
        fileFlags.assign( ing.files.size(), 0 );
        bool any = false;
        for( std::size_t fileIndex = 0; fileIndex < ing.files.size(); ++fileIndex )
        {
            if( filePathContainsRootRel( ing, std::uint32_t( fileIndex ), filePat ) )
            {
                fileFlags[ fileIndex ] = 1;
                any = true;
            }
        }
        return any;
    };
    const auto refuseFile = [ & ]( std::string_view filePat ) -> int
    {
        rw::emitTo( stderr, "ripwire: --verify file matched nothing indexed: {} — FILE is a path substring over the indexed tree; "
                              "files the ingest skipped are not searchable (the --skipped verb lists exactly which, with reasons)\n", std::string_view( filePat.data(), filePat.size() ) );
        return 1;
    };

    // H1: the decl→def residue of the SYM arguments this claim resolves. The three shapes that resolve one set it before
    // they open the root — calls() sums both symbols as --path sums its endpoints, uses()/unused() and reaches() take
    // their one — and contains()/defines() resolve no SYM and leave it 0. openRoot reads it for the clause comment, so
    // the comment rides exactly when a shape's facts carry unproven_defs=.
    std::size_t vfUnprovenDefs = 0;

    // the root opener, shared by every shape so the attribute ORDER is fixed: claim, shape, verdict,
    // shape-specific facts, root= (M12), limit=, then the honesty attribute (complete= XOR counts_floor=),
    // then the disclosure pair. `honesty` is exactly one of kGraphCountFloorAttrXml / " complete=\"1\"" / "".
    const auto openRoot = [ & ]( const char* verdict, const std::string& facts, const char* limit, const char* honesty, const char* pageTail )
    {
        ASSUME( std::size_t( claim.shape ) < std::size( verify::kShapeTags ) );   // the parser is the only producer, every value in range
        // #66: vfFloor above can carry graph_unindexed=, and kVerifyLegend is one closed literal that cannot
        // splice a conditional clause — so the clause rides as its own adjacent comment, emitted exactly when
        // the attribute is (graphlegend.h graphUnindexedLegendComment), ahead of the root= block.
        // H1: the unproven_defs= clause takes the same route for the same reason, opened `<!-- ripwire verify: ` so the
        // compact dialect strips it as the prose it is (compactlegend.h kCompactProsePrefixes) and states its own row.
        const std::string vfUnprovenClause  = rw::unprovenDefsVerbLegend( rw::UnprovenDefsVerb::Verify, vfUnprovenDefs > 0 );
        const std::string vfUnprovenComment = vfUnprovenClause.empty() ? std::string() : "<!-- ripwire verify: " + vfUnprovenClause + "-->";
        rw::emitTo( stdout, "{}{}{}{}<verify claim=\"{}\" shape=\"{}\" verdict=\"{}\"{}{}", verify::kVerifyLegend,
                     rw::graphUnindexedLegendComment( rw::graphGaugeClauses( g ) ).c_str(),
                     vfUnprovenComment.c_str(),
                     rw::rootRelPathsLegend( verSingleRoot ),
                     ex( cfg.verifyClaim ).c_str(), verify::kShapeTags[ std::size_t( claim.shape ) ], verdict, facts.c_str(),
                     verRootAttr.c_str() );
        if( limit[0] != '\0' )
        {
            rw::emitTo( stdout, " limit=\"{}\"", limit );
        }
        rw::emitTo( stdout, "{}{}>", honesty, pageTail );
    };

    char              pab[ kPageDisclosureCap ];
    // 2026-09-24 ruling (cut-fix correctness): the CAP HALF only — shown= capped= — never the paging quintet.
    // pageDisclosure's M2 rule put total=/has_more=/next_offset= on every capped answer, but --verify is not a
    // paging verb (honorsPaging() refuses --limit/--offset beside it), so next_offset= advertised a call the CLI
    // then refused. The evidence rows are a sample behind the verdict, and every row total already rides on the
    // root under its own name (count= hits= defs= occurrences= — rule 2's "the report's own count attribute"), so
    // shown= against that total is the whole disclosure. The uncapped answer is byte-identical: it was always
    // exactly this cap half.
    const auto        pageTailOf = [ & ]( std::size_t shownRows, std::size_t total, std::size_t /*windowEnd*/ ) -> const char*
    {
        ASSUME( shownRows <= total );
        rw::formatTo( pab, sizeof( pab ), " shown=\"{}\" capped=\"{}\"", shownRows, shownRows < total ? 1 : 0 );
        return pab;
    };

    // ── calls( A , B ) — does A transitively call B (directed, name-based call graph) ────────────────
    if( claim.shape == verify::ClaimShape::Calls )
    {
        // H1: each symbol's decl→def residue, summed onto the root exactly as --path sums its two endpoints.
        std::size_t               srcUnprovenDefs = 0;
        std::size_t               dstUnprovenDefs = 0;
        // PATH-AMBIG-VC (graph.h resolveAllOrOwnerFitted): a refused Owner.method binds its fitting definitions, as --path does; the
        // claim searches every definition at once, so qualifying narrows and never refuses (a wrong owner still refuses)
        const std::vector<NodeId> srcDefs         = resolveAllOrOwnerFitted( ing, claim.arg1, &srcUnprovenDefs );
        const std::vector<NodeId> dstDefs         = resolveAllOrOwnerFitted( ing, claim.arg2, &dstUnprovenDefs );
        vfUnprovenDefs                            = srcUnprovenDefs + dstUnprovenDefs;
        if( srcDefs.empty() || dstDefs.empty() )
        {
            const std::string_view missing = srcDefs.empty() ? claim.arg1 : claim.arg2;
            rw::emitTo( stderr, "{}\n", selectorNotFoundMessage( ing, "ripwire: --verify symbol not found: ", missing, "--verify=" ).c_str() );
            return 1;
        }
        const std::vector<NodeId> path = rw::shortestPathAny( g, srcDefs, dstDefs );
        const std::string         facts = " from_defs=\"" + std::to_string( srcDefs.size() ) + "\" to_defs=\"" + std::to_string( dstDefs.size() ) + "\""
                                        + rw::unprovenDefsAttrXml( vfUnprovenDefs )   // H1: beside the defs counts it is not in; absent at zero
                                        + ( path.empty() ? std::string{} : " hops=\"" + std::to_string( path.size() - 1 ) + "\"" );
        if( !path.empty() )
        {
            openRoot( "confirmed", facts, "", vfFloor.c_str(), pageTailOf( path.size(), path.size(), path.size() ) );
            for( NodeId n : path )
            {
                emitSymRow( n );
            }
        }
        else
        {
            openRoot( "not-established", facts, verify::kLimitCallGraphFloor, vfFloor.c_str(), pageTailOf( 0, 0, 0 ) );
        }
        rw::emitTo( stdout, "</verify>" );
        return 0;
    }

    // ── uses( SYM ) / unused( SYM ) — rides the --uses reference index (a FLOOR, and the verdicts obey it) ─
    if( claim.shape == verify::ClaimShape::Uses || claim.shape == verify::ClaimShape::Unused )
    {
        const std::string_view    sym  = claim.arg1;
        const std::vector<NodeId> defs = resolveAllByNameQualified( ing, sym, &vfUnprovenDefs );   // H1: the residue --uses discloses
        const UsesSelector        sel  = resolveUsesSelector( ing, sym, defs );
        const std::vector<char>   isChosenCaller = ( sel.fileQualified || sel.scopeNarrowed ) ? usesChosenCallers( ing, g, defs ) : std::vector<char>{};
        const std::vector<NodeId> literalDefs = rw::resolveAllByName( ing, sel.siteMatchName );
        std::size_t vfDeclinedLiteralCalls = 0;
        const auto [ sites, callSitesOfName ]    = collectUseSites( ing, sel, isChosenCaller,
                                                                     verSingleRoot ? std::string_view( cfg.roots[0] ) : std::string_view{}, defs, nullptr, g.keptForwards, { literalDefs, &vfDeclinedLiteralCalls }, g.provenSites, g.externalCallSites );
        (void) callSitesOfName;
        if( defs.empty() && sites.empty() )
        {
            rw::emitTo( stderr, "{}\n", withDidYouMean( ing, sel.suggestName,
                          "ripwire: --verify symbol not found: " + std::string( sym ) ).c_str() );
            return 1;
        }
        if( vfDeclinedLiteralCalls > 0 )
        {
            rw::emitTo( stdout, "<!-- ripwire verify: {}verdict= describes retained evidence after these exclusions. -->", rw::declinedLiteralCallsLegend( true ) );
        }
        const bool        external = defs.empty() && sel.defsOfName == 0;
        const std::size_t total    = sites.size();
        const PageWindow  w        = pageWindow( total, kEvidenceCap, 0 );
        const std::string facts    = " defs=\"" + std::to_string( defs.size() ) + "\" external=\"" + ( external ? "1" : "0" )
                                   + "\" count=\"" + std::to_string( total ) + "\""
                                   + rw::unprovenDefsAttrXml( vfUnprovenDefs )
                                   + rw::declinedLiteralCallsAttrXml( vfDeclinedLiteralCalls );   // H1: beside the count it qualifies; absent at zero
        const bool        anySites = total > 0;
        const char*       verdict  = claim.shape == verify::ClaimShape::Uses ? ( anySites ? "confirmed" : "not-established" )
                                                                        : ( anySites ? "refuted"   : "not-established" );
        openRoot( verdict, facts, anySites ? "" : verify::kLimitReferenceFloor, vfFloor.c_str(),
                  pageTailOf( w.end - w.begin, total, w.end ) );
        for( std::size_t siteIndex = w.begin; siteIndex < w.end; ++siteIndex )
        {
            const UseSite& u = sites[ siteIndex ];
            rw::emitTo( stdout, "<u role=\"{}\" p=\"{}:{}\"", refRoleTag( u.role ), ex( verPathRel( u.fileId ) ).c_str(), u.line );
            if( !u.in.empty() )
            {
                rw::emitTo( stdout, " in_id=\"{}\"", ex( u.in ).c_str() );
            }
            rw::emitTo( stdout, "/>" );
        }
        rw::emitTo( stdout, "</verify>" );
        return 0;
    }

    // ── contains( FILE , "LIT" ) — the literal-scan shape, and the one that can serve a TRUE complete no ─
    if( claim.shape == verify::ClaimShape::Contains )
    {
        if( !matchFiles( claim.arg1 ) )
        {
            return refuseFile( claim.arg1 );
        }
        const GrepCollection    found = grepCollect( ing, std::string( claim.arg2 ) );
        std::vector<GrepRawHit> inFile;
        for( const GrepRawHit& r : found.raw )
        {
            if( fileFlags[ r.fileId ] )
            {
                inFile.push_back( r );
            }
        }
        const std::size_t total       = inFile.size();
        const bool        clean       = found.cleanScan();
        const PageWindow  w           = pageWindow( total, kEvidenceCap, 0 );
        const bool        windowWhole = w.begin == 0 && w.end == total;
        const bool        complete    = clean && windowWhole;   // T1: the scan's own honesty bits decide, never the verdict
        const char*       verdict     = total > 0 ? "confirmed" : ( clean ? "refuted" : "not-established" );
        const char*       limit       = ( total == 0 && !clean ) ? ( found.isBudgetReached ? verify::kLimitCollectionCeiling : verify::kLimitScanDegraded ) : "";
        const char*       honesty     = complete ? " complete=\"1\"" : ( !clean ? vfFloor.c_str() : "" );
        openRoot( verdict, " hits=\"" + std::to_string( total ) + "\"", limit, honesty, pageTailOf( w.end - w.begin, total, w.end ) );
        const std::vector<GrepHit> hits = grepEnrich( ing, std::span<const GrepRawHit>( inFile ).subspan( w.begin, w.end - w.begin ) );
        for( const GrepHit& h : hits )
        {
            rw::emitTo( stdout, "<hit p=\"{}:{}\" in=\"{}\"", ex( verPathRel( h.fileId ) ).c_str(), h.line, ex( h.enclosing ).c_str() );
            if( h.lineBytes != 0 )   // the 512 B matched-line cut, disclosed here as on the grep row
            {
                rw::emitTo( stdout, " line_bytes=\"{}\"", h.lineBytes );
            }
            rw::emitRaw( stdout, "><m><![CDATA[" );
            std::string safe;
            appendCdataSafe( h.text, safe );
            std::fwrite( safe.data(), 1, safe.size(), stdout );
            rw::emitTo( stdout, "]]></m></hit>" );
        }
        rw::emitTo( stdout, "</verify>" );
        return 0;
    }

    // ── defines( FILE , SYM ) — symbol-table witness first, then the literal check that can refute ────
    if( claim.shape == verify::ClaimShape::Defines )
    {
        if( !matchFiles( claim.arg1 ) )
        {
            return refuseFile( claim.arg1 );
        }
        // deliberately NO unknown-symbol refusal here: the claim is about the FILE, and "no file defines
        // this name anywhere" is a legitimate answer an agent asks for — the legend says so.
        const std::vector<NodeId> defsOfName = resolveAllByName( ing, claim.arg2 );
        std::vector<NodeId>       defsInFile;
        for( NodeId n : defsOfName )
        {
            if( fileFlags[ ing.symbols[n].fileId ] )
            {
                defsInFile.push_back( n );
            }
        }
        if( !defsInFile.empty() )
        {
            const PageWindow  w     = pageWindow( defsInFile.size(), kEvidenceCap, 0 );
            const std::string facts = " defs=\"" + std::to_string( defsInFile.size() ) + "\" defs_of_name=\"" + std::to_string( defsOfName.size() ) + "\"";
            openRoot( "confirmed", facts, "", vfFloor.c_str(), pageTailOf( w.end - w.begin, defsInFile.size(), w.end ) );
            for( std::size_t defIndex = w.begin; defIndex < w.end; ++defIndex )
            {
                emitSymRow( defsInFile[ defIndex ] );
            }
            rw::emitTo( stdout, "</verify>" );
            return 0;
        }
        // no extracted definition — the literal check: does the name token occur in the file's bytes at
        // all? Absent under a clean scan ⇒ a COMPLETE no (the file cannot define what it never spells;
        // preprocessor token-pasting is outside the claim, like every literal claim is index-scoped).
        // Present ⇒ the extraction floor, never a refutation.
        const GrepCollection    found = grepCollect( ing, std::string( claim.arg2 ) );
        std::vector<GrepRawHit> inFile;
        for( const GrepRawHit& r : found.raw )
        {
            if( fileFlags[ r.fileId ] )
            {
                inFile.push_back( r );
            }
        }
        const std::size_t occ   = inFile.size();
        const bool        clean = found.cleanScan();
        const std::string facts = " defs=\"0\" defs_of_name=\"" + std::to_string( defsOfName.size() ) + "\" occurrences=\"" + std::to_string( occ ) + "\"";
        if( occ > 0 )
        {
            const PageWindow w = pageWindow( occ, kEvidenceCap, 0 );
            openRoot( "not-established", facts, verify::kLimitExtractionFloor, vfFloor.c_str(), pageTailOf( w.end - w.begin, occ, w.end ) );
            const std::vector<GrepHit> hits = grepEnrich( ing, std::span<const GrepRawHit>( inFile ).subspan( w.begin, w.end - w.begin ) );
            for( const GrepHit& h : hits )
            {
                rw::emitTo( stdout, "<hit p=\"{}:{}\" in=\"{}\"", ex( verPathRel( h.fileId ) ).c_str(), h.line, ex( h.enclosing ).c_str() );
            if( h.lineBytes != 0 )   // the 512 B matched-line cut, disclosed here as on the grep row
            {
                rw::emitTo( stdout, " line_bytes=\"{}\"", h.lineBytes );
            }
            rw::emitRaw( stdout, "><m><![CDATA[" );
                std::string safe;
                appendCdataSafe( h.text, safe );
                std::fwrite( safe.data(), 1, safe.size(), stdout );
                rw::emitTo( stdout, "]]></m></hit>" );
            }
        }
        else if( clean )
        {
            openRoot( "refuted", facts, "", " complete=\"1\"", pageTailOf( 0, 0, 0 ) );
        }
        else
        {
            openRoot( "not-established", facts, found.isBudgetReached ? verify::kLimitCollectionCeiling : verify::kLimitScanDegraded,
                      vfFloor.c_str(), pageTailOf( 0, 0, 0 ) );
        }
        rw::emitTo( stdout, "</verify>" );
        return 0;
    }

    // ── reaches( SYM , "FILE" | LAYER ) — does code there transitively CALL the target (impact-based) ─
    ASSUME( claim.shape == verify::ClaimShape::Reaches );
    const std::vector<NodeId> targetDefs = resolveAllByNameQualified( ing, claim.arg1, &vfUnprovenDefs );   // H1: the residue, as --impact's
    if( targetDefs.empty() )
    {
        rw::emitTo( stderr, "{}\n", selectorNotFoundMessage( ing, "ripwire: --verify symbol not found: ", claim.arg1, "--verify=" ).c_str() );
        return 1;
    }
    if( claim.arg2Quoted )
    {
        if( !matchFiles( claim.arg2 ) )
        {
            return refuseFile( claim.arg2 );
        }
    }
    else if( !query::isKnownLayerWord( claim.arg2 ) )
    {
        rw::emitTo( stderr, "ripwire: --verify reaches: '{}' is not a built-in layer ({}) — quote it (\"{}\") to mean a FILE path substring\n", std::string_view( claim.arg2.data(), claim.arg2.size() ), query::kLayerVocabulary, std::string_view( claim.arg2.data(), claim.arg2.size() ) );
        return 1;
    }
    const std::vector<NodeId> reach = rw::transitiveCallers( g, targetDefs );
    std::vector<NodeId>       witnesses;
    for( NodeId n : reach )
    {
        const std::uint32_t fileId = ing.symbols[n].fileId;
        if( claim.arg2Quoted ? bool( fileFlags[ fileId ] ) : ( builtinLayer( rootRelPath( ing, fileId ) ) != nullptr && claim.arg2 == builtinLayer( rootRelPath( ing, fileId ) ) ) )
        {
            witnesses.push_back( n );
        }
    }
    const std::string facts = " target_defs=\"" + std::to_string( targetDefs.size() ) + "\""
                            + rw::unprovenDefsAttrXml( vfUnprovenDefs )   // H1: beside the defs count it is not in; absent at zero
                            + " witnesses=\"" + std::to_string( witnesses.size() ) + "\"";
    if( !witnesses.empty() )
    {
        const std::vector<NodeId> path = rw::shortestPathAny( g, witnesses, targetDefs );
        openRoot( "confirmed", facts + ( path.empty() ? std::string{} : " hops=\"" + std::to_string( path.size() - 1 ) + "\"" ),
                  "", vfFloor.c_str(), pageTailOf( path.size(), path.size(), path.size() ) );
        for( NodeId n : path )
        {
            emitSymRow( n );
        }
    }
    else
    {
        openRoot( "not-established", facts, verify::kLimitCallGraphFloor, vfFloor.c_str(), pageTailOf( 0, 0, 0 ) );
    }
    rw::emitTo( stdout, "</verify>" );
    return 0;
}

// §P11.9: --external-surface's accumulation + row-building, pulled out of runExternalSurface so the extra
// per-REFERENCING-LANGUAGE bookkeeping (a name called from several languages, e.g. `printf` — C's stdio
// call AND Bash's builtin, used to merge into one row, summing unrelated surfaces and burying the smaller
// one) lands as a function CALL in the verb body, not another decision point inside it. Slot array indexed
// by the Lang enum (model.h; small and POD) rather than a hashable composite key or nested map.
struct ExtSurfaceAcc  { std::uint32_t refs = 0; std::uint32_t calls = 0; };
struct ExtSurfaceName { std::string name; rw::Lang lang; std::uint32_t refs; std::uint32_t calls; };
constexpr std::size_t kExtSurfaceLangSlots = rw::kLangCount;   // cardinality of enum class rw::Lang (model.h)

inline rw::HashMap<std::string, std::array<ExtSurfaceAcc, kExtSurfaceLangSlots>>
accumulateExternalSurface( const rw::IngestResult& ing, const rw::HashMap<std::string, char>& defined )
{
    using namespace rw;
    // count references to names that have NO in-corpus def. We count only CALL / IMPORT / EXTENDS sites: an
    // undefined name we INVOKE / #include / derive-from is a genuine external dependency, whereas a bare
    // read/write of an undefined identifier is overwhelmingly a LOCAL variable (no symbol node), which would
    // otherwise swamp the surface with single-letter noise. `calls` is the call subset of `refs`.
    rw::HashMap<std::string, std::array<ExtSurfaceAcc, kExtSurfaceLangSlots>> ext;
    for( const Reference& r : ing.references )
    {
        if( r.isCompose || r.isDocLink || r.role == RefRole::Subscript || r.role == RefRole::Pattern )
        {
            continue; // type edge / doc mention / an element access (its operator is a builtin's unless graph.h proves the class) / a name
                      // template (`watch_*`: a glob, never a name) — not a code reference
        }
        if( r.lang == Lang::Markdown || isSlotJoinRecord( r ) )
        {
            continue; // markdown link, or an IX-1 slot record (its name is a receiver variable) — not a code reference
        }
        if( r.calleeName.empty() )
        {
            continue;
        }
        if( r.role == RefRole::Read || r.role == RefRole::Write )
        {
            continue; // a bare read/write ⇒ a local, not a dependency
        }
        if( defined.contains( r.calleeName ) )
        {
            continue; // DEFINED in-corpus → not external (set-difference)
        }
        const std::size_t langSlot = std::size_t( r.lang ) < kExtSurfaceLangSlots ? std::size_t( r.lang ) : 0;
        ExtSurfaceAcc& e = ext[ r.calleeName ][ langSlot ];
        ++e.refs;
        if( r.role == RefRole::Call )
        {
            ++e.calls;
        }
    }
    return ext;
}

inline std::vector<ExtSurfaceName>
buildExternalSurfaceRows( const rw::HashMap<std::string, std::array<ExtSurfaceAcc, kExtSurfaceLangSlots>>& ext )
{
    std::vector<ExtSurfaceName> names;
    names.reserve( ext.size() );
    for( const auto& [ nm, slots ] : ext )
    {
        for( std::size_t li = 0; li < kExtSurfaceLangSlots; ++li )
        {
            if( slots[li].refs )
            {
                names.push_back( { nm, rw::Lang( li ), slots[li].refs, slots[li].calls } );
            }
        }
    }
    std::sort( names.begin(), names.end(), []( const ExtSurfaceName& a, const ExtSurfaceName& b )
               {
                   if( a.refs != b.refs )
                   {
                       return a.refs > b.refs; // most-leaned-on first
                   }
                   if( a.name != b.name )
                   {
                       return a.name < b.name; // then name asc
                   }
                   return a.lang < b.lang;                          // then lang (deterministic tie-break for a split name)
               } );
    return names;
}

std::optional<int> runExternalSurface( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;

    // --external-surface (ABS-3): the set-difference DEPENDENCY SURFACE — names REFERENCED in the corpus but
    // never DEFINED in it (the stdlib / third-party the code leans on). Counts only real use-sites (call/read/
    // write/import/extends), excludes doc-mentions/compose/markdown. Deterministic: sorted by (refCount desc,
    // name asc). Every in-corpus-defined name is, by construction, excluded (that is the set-difference).
    if( cfg.externalSurface )
    {
        // in-corpus definition names (final segment), for the set-difference membership test.
        HashMap<std::string, char> defined;
        defined.reserve( ing.symbols.size() );
        for( const Symbol& s : ing.symbols )
        {
            if( s.kind != SymKind::Section )
            { // markdown headings are doc structure, not code defs
                defined.emplace( s.name, char( 1 ) );
            }
        }

        const auto ext   = accumulateExternalSurface( ing, defined );
        auto       names = buildExternalSurfaceRows( ext );
        // P4 (L7): a shell script "calls" echo/printf/cd/exit — the interpreter, not a dependency. Dropped by
        // default (externalnames.h kShellBuiltinNames), COUNTED on the root, kept under --include-builtins. Lens 8
        // measured the default at 67,862 B / 1,422 rows led by exactly these.
        std::size_t builtinsExcluded = 0;
        if( !cfg.includeBuiltins )
        {
            const auto isBuiltinRow = [ & ]( const auto& r ) { return std::string_view( langTag( r.lang ) ) == "sh" && rw::externalnames::isShellBuiltinName( r.name ); };
            builtinsExcluded = std::size_t( std::count_if( names.begin(), names.end(), isBuiltinRow ) );
            names.erase( std::remove_if( names.begin(), names.end(), isBuiltinRow ), names.end() );
        }

        // §P15/§P16: names is deterministically sorted (refs desc, name asc, lang asc — buildExternalSurfaceRows
        // above). --pack-top-n was the only cap and had no --offset partner; --limit now overrides it exactly
        // like --deps' packTopN/pageLimit composition (src/serialize.h::packDeps), and --offset finally pages.
        // P4 (L7): the DEFAULT window is kExternalSurfaceRowCap rows (it was "everything"); --limit=N raises it.
        const int         histCap = cfg.packTopN > 0 ? cfg.packTopN : kExternalSurfaceRowCap;
        const PageWindow  extPw   = pageWindow( names.size(), effectiveRowCap( cfg.pageLimit, histCap ), cfg.pageOffset );
        std::vector<char> esc;
        const auto ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
        rw::emitTo( stdout, "<!-- ripwire external-surface: names CALLED/IMPORTED/EXTENDED but never defined in the indexed "
                     "tree = the stdlib/third-party surface the code depends on (refs=use-sites, calls=of-which-calls). "
                     // P4 (L7): the two defaults, defined where the reader meets them
                     "builtins_excluded= counts the sh BUILTIN rows (echo printf cd exit test …) dropped from names= by default — the interpreter, "
                     "not a dependency; the include-builtins flag keeps them. The rows are a WINDOW (default 100; shown=/capped=/total=/"
                     "has_more=/next_offset= disclose the cut, limit=/offset= page it) and next= pastes the next page. -->" );
        // P2.1: --pack-top-n caps the listing; names= is the true total, shown=/capped= the printed slice.
        const std::size_t extShown = extPw.end - extPw.begin;
        const bool        extCut   = extShown < names.size();
        // cut-fix E: the next page of the SAME listing — the caller's --limit, and the two flags that change its rows
        // or its window (--include-builtins, --pack-top-n) ride along (rw::pagedNext).
        const std::string extCall  = std::string( "--external-surface" ) + ( cfg.includeBuiltins ? " --include-builtins" : "" )
                                   + ( cfg.packTopN > 0 ? " --pack-top-n=" + std::to_string( cfg.packTopN ) : std::string() ) + crawlScopeFlags( cfg );
        const std::string extNext  = extCut ? rw::nextAttrXml( rw::pagedNext( extCall, cfg.pageLimit, extPw.end ) ) : std::string();
        const std::string extBuiltinsAttr = builtinsExcluded > 0 ? " builtins_excluded=\"" + std::to_string( builtinsExcluded ) + "\"" : std::string();
        char              extAb[ kPageDisclosureCap ];
        rw::emitTo( stdout, "<external-surface names=\"{}\"{}{}{}>", names.size(), extBuiltinsAttr.c_str(),
                     pageDisclosure( extAb, sizeof( extAb ), extShown, names.size(), extPw.end,
                                     cfg.pageLimit, cfg.pageOffset, true ),
                     extNext.c_str() );
        for( std::size_t i = extPw.begin; i < extPw.end; ++i )
        {
            rw::emitTo( stdout, "<x n=\"{}\" lang=\"{}\" refs=\"{}\" calls=\"{}\"/>",
                         ex( names[i].name ).c_str(), langTag( names[i].lang ), names[i].refs, names[i].calls );
        }
        rw::emitTo( stdout, "</external-surface>" );
        return 0;
    }
    return std::nullopt;
}

// ── A NAMED LOCATION, SELECTIVE (owner 12-01): card S2 routes "Where is `X` defined?" to --defs, so a printed row carries what the
// theta6 tiny shape gave that question when it helps — the range to read (e=, every row) and, on a name's first kByRows printed rows,
// its callers in other non-test files (by=) when they are 1..kByMax, the whole list. Measured on the 105 lookups and priced on the
// L4 census (ORCH tmp/orch-1201/s2-fix/EMUL.md): a declaration head or a type hop on these rows cost more carried tokens than the
// follow-on reads they removed on that (mostly Python/TypeScript) census, so neither is printed by default; RIPWIRE_DEFS_DECL=typed
// prints them on the first row of a 1-2 definition answer in a typed language (defsdecl.h, X5). RIPWIRE_DEFS_ENRICH=0 is the kill
// switch: the pre-card answer, byte for byte. ──
namespace namedloc
{
inline constexpr std::size_t kByRows = 3;                              // by= on a name's first 3 printed rows only
inline constexpr std::size_t kByMax  = rw::tinyshape::kSpreadEdgeMax;   // the whole list or none: up to 6 callers (the tiny page's cap)

// RIPWIRE_DEFS_ENRICH=0: no e=, no by=, the pre-card legend (the OFF arm of test/defslookupcheck.sh). Any other value, or unset: on.
inline bool enrichOn() noexcept
{
    return !rw::readEnvNumber( "RIPWIRE_DEFS_ENRICH" ).isZero();
}

struct Inputs
{
    const rw::IngestResult& ing;
    const rw::Graph&        g;
    const rw::MemberOwners& owners;
};

// by='s locations: one edge per caller in another non-test file (one per file:line), the members themselves excluded — rankedCrossFileEdges'
// own filters, applied while collecting so a definition with thousands of callers stops at the first location past kByMax instead of
// ranking them all (CodeRabbit #984: quadratic). nullopt: more than kByMax locations (the whole list or none).
inline std::optional<std::vector<rw::tinyshape::detail::Edge>> byEdges( const Inputs& in, std::span<const rw::NodeId> callers,
                                                                       std::span<const rw::NodeId> members, std::string_view repFile )
{
    const rw::IngestResult&                  ing = in.ing;
    std::vector<rw::tinyshape::detail::Edge> edges;
    for( const rw::NodeId c : callers )
    {
        const rw::Symbol&      cs   = ing.symbols[ c ];
        const std::string_view file = rw::rootRelPath( ing, cs.fileId );
        const std::string      line = std::to_string( cs.line );
        const auto sameSite = [ & ]( const rw::tinyshape::detail::Edge& e ) { return e.file == file && e.line == line; };
        if( std::ranges::contains( members, c ) || file.empty() || file == repFile || rw::isTestPath( file ) || std::ranges::any_of( edges, sameSite ) )
        {
            continue;
        }
        if( edges.size() == kByMax )
        {
            return std::nullopt;
        }
        edges.push_back( { false, false, std::string( file ), line, rw::qualifiedMemberName( in.owners, cs ) } );
    }
    return edges;
}

// by=: the group's callers in other non-test files, ranked as the tiny page ranks its edges, as "file:L name, ..." — empty when there
// are none or more than kByMax (a cut list would send the reader to --callers anyway; in= already counts them).
inline std::string callersBy( const Inputs& in, const rw::DefLookup& L, const rw::DefRow& r )
{
    const rw::IngestResult& ing = in.ing;
    std::vector<rw::NodeId> members, callers;
    for( std::size_t i = 0; i < L.matches.size(); ++i )
    {
        if( L.groups.ofMatch[ i ] == r.group )
        {
            members.push_back( L.matches[ i ] );
        }
    }
    for( const rw::NodeId m : members )
    {
        rw::defslookup_detail::collectCallers( ing, in.g, m, callers );
    }
    rw::sortutil::sortUnique( callers );
    const std::string_view repFile = rw::rootRelPath( ing, ing.symbols[ r.rep ].fileId );
    std::optional<std::vector<rw::tinyshape::detail::Edge>> edges = byEdges( in, callers, members, repFile );
    if( !edges )
    {
        return {};
    }
    const rw::tinyshape::detail::EdgeSet set = rw::tinyshape::detail::rankedCrossFileEdges( std::move( *edges ), repFile, false );
    std::string by;
    for( const rw::tinyshape::detail::Edge& e : set.list )
    {
        by += ( by.empty() ? "" : ", " ) + e.file + ":" + e.line + " " + e.name;
    }
    return by;
}

// Which named-location attributes the printed rows carry: the legend's present-only bits.
struct Seen
{
    bool end = false, by = false;
};

// Fill the rows each lookup prints (rows first..first+pageRows from `offset`) and say what they carry.
inline Seen fillPrintedRows( const Inputs& in, std::vector<rw::DefLookup>& looks, std::size_t offset, std::size_t pageRows )
{
    Seen seen;
    for( rw::DefLookup& L : looks )
    {
        const std::size_t first   = std::min( offset, L.defs() );
        std::size_t       printed = 0;
        for( rw::DefRow& r : std::span( L.rows ).subspan( first, std::min( first + pageRows, L.defs() ) - first ) )
        {
            r.endLine = rw::defsdecl::endLineOf( in.ing, in.ing.symbols[ r.rep ] );
            r.by      = printed++ < kByRows ? callersBy( in, L, r ) : std::string();
            seen.end  = seen.end || r.endLine > 0;
            seen.by   = seen.by || !r.by.empty();
        }
    }
    return seen;
}

// The full legend's named-location clauses, present-only.
inline std::string legendOf( const Seen& seen )
{
    std::string legend;
    legend += seen.end ? "e= last line; p= to e= is the range. " : "";
    legend += seen.by ? "by= its callers in other non-test files when 1-6, file:L name. " : "";
    return legend;
}
}   // namespace namedloc

// What S3 GRADE-REACH and S6 SIG-ON-DEFS add to a --defs answer (XML only): set= on each <name> block when this render is the answer
// served (answergrade.h gradeDefsBlock), sig= on each row (defslookup.h defSigLine, each file read once), and the legend sentences
// that define them, each riding only when its attribute is on the page.
class DefsGradeSig
{
public:
    DefsGradeSig( const MainDispatch& d, bool sigs ) : d_( d ), sigs_( sigs ) {}
    std::string nameGrade( const rw::DefLookup& L, std::size_t shown, std::size_t offset )
    {
        const std::optional<rw::answergrade::Grade> gr = d_.gradeSet ? rw::answergrade::gradeDefsBlock( L.defs(), shown, offset, L.unprovenDefs ) : std::nullopt;
        anyGrade_ = anyGrade_ || gr.has_value();
        return gr ? rw::answergrade::gradeAttrs( *gr ) : std::string();   // defs=0: no set to grade
    }
    std::string rowSig( const rw::Symbol& s )
    {
        std::string sig = sigs_ ? rw::defSigLine( s, texts_.of( d_.ing, s.fileId ), d_.redactPtr ) : std::string();
        anySig_         = anySig_ || !sig.empty();
        return sig;
    }
    void addLegend( std::string& legend ) const
    {
        legend += anySig_ ? "sig= the signature up to the body, whitespace folded, cut past 90 B with an ellipsis. " : "";
        legend += anyGrade_ ? rw::answergrade::kDefsSetLegend : std::string_view();
    }

private:
    const MainDispatch& d_;
    bool                sigs_;
    rw::ForRankedSources texts_;   // forcallerhop.h: each file's text once (a page holds at most kDefRowsCap rows per name)
    bool                anyGrade_ = false, anySig_ = false;
};

// X2 3b NOTFOUND (selectorrecover.h): a single --defs name that binds nothing as typed — a receiver spelling read as `T.m`, or an indexed
// file, answered as its definitions (at most kDefsNamesMax names, in line order, each spelled FILE:NAME so it binds that file's alone).
// Empty `looks`: no recovery. `spellings` owns the strings `names` views.
struct DefsRecovery
{
    std::vector<std::string>      spellings;
    std::vector<std::string_view> names;
    std::vector<rw::DefLookup>    looks;
    std::string                   fileScope;   // the root's file=: root-relative
    std::size_t                   fileDefs = 0;   // the file's distinct definition names (the root's file_defs= when over kDefsNamesMax)
};
inline DefsRecovery recoverDefs( const MainDispatch& d, std::string_view typed, std::size_t pageRows )
{
    using namespace rw;
    DefsRecovery out;
    if( std::string spelled = receiverSpelling( typed ); !spelled.empty() )
    {
        out.spellings.push_back( std::move( spelled ) );
    }
    else if( const ImpactPathSelect file = impactPathSelect( d.ing, typed ); file.file != kNoFile )
    {
        const std::vector<std::string> all = fileDefNames( d.ing, file.file );
        out.fileScope = std::string( rootRelPath( d.ing, file.file ) );
        out.fileDefs  = all.size();
        for( std::size_t i = 0; i < all.size() && i < kDefsNamesMax; ++i )
        {
            out.spellings.push_back( out.fileScope + ":" + all[i] );
        }
    }
    for( const std::string& s : out.spellings )   // after every push_back: the views must not dangle
    {
        out.names.push_back( s );
        out.looks.push_back( lookupDefs( d.ing, d.g, s, out.spellings.size() == 1 ? std::size_t( std::max( d.cfg.pageOffset, 0 ) ) : 0, pageRows ) );
    }
    if( out.fileScope.empty() && !out.looks.empty() )   // a receiver spelling: answered only when it binds, and stderr says how it was read
    {
        if( out.looks[0].matches.empty() && out.looks[0].dataDefs == 0 )
        {
            return {};
        }
        rw::emitTo( stderr, "ripwire: --defs: read '{}' as '{}' (the receiver spelling binds nothing as typed)\n", typed, out.spellings[0] );
    }
    return out;
}

// The recovery of a single --defs name that binds nothing (recoverDefs), applied to the run's `names` and `looks`; empty when none.
inline DefsRecovery recoverDefsInto( const MainDispatch& d, std::vector<std::string_view>& names, std::vector<rw::DefLookup>& looks, std::size_t pageRows )
{
    if( names.size() != 1 || !looks[0].matches.empty() || looks[0].dataDefs != 0 || !rw::notFoundRecoverOn() )
    {
        return {};
    }
    DefsRecovery out = recoverDefs( d, names[0], pageRows );
    if( !out.looks.empty() )
    {
        names = out.names;   // views into out.spellings: the caller keeps `out` alive for the run
        looks = out.looks;
    }
    return out;
}
// The root's file= (and file_defs= when the file has more names than the page lists) of a file-recovered --defs answer; "" otherwise.
inline std::string defsFileScopeAttr( const DefsRecovery& r, bool json )
{
    if( r.fileScope.empty() )
    {
        return {};
    }
    const bool        over = r.fileDefs > r.names.size();
    std::vector<char> esc;
    return json ? ",\"file\":\"" + rw::jsonStr( r.fileScope ) + "\"" + ( over ? ",\"file_defs\":" + std::to_string( r.fileDefs ) : std::string() )
                : " file=\"" + std::string( rw::escapeXml( r.fileScope, esc ) ) + "\"" + ( over ? " file_defs=\"" + std::to_string( r.fileDefs ) + "\"" : std::string() );
}
inline std::string_view defsFileScopeLegend( bool on ) noexcept
{
    return on ? "file=: the selector named an indexed FILE, not a symbol, so each <name> is one of that file's definitions, spelled FILE:NAME, in line "
                "order (at most 16; file_defs= counts them all when there are more). "
              : std::string_view();
}

// --defs=NAME[,NAME…] (lane D2 DEFS-LOOKUP): which definitions each name binds — src/defslookup.h lookupDefs, the one lookup
// --path's inline alternatives read too. One index load for up to kDefsNamesMax names; a single name that binds nothing gets
// the shared refusal (selectorrefuse.h), a missing name among several a defs="0" row whose next= is that refusal.
std::optional<int> runDefs( const MainDispatch& d )
{
    using namespace rw;
    const Config&       cfg = d.cfg;
    const IngestResult& ing = d.ing;
    if( cfg.defsSpec.empty() )
    {
        return std::nullopt;
    }
    std::vector<std::string_view> names;
    for( std::string_view rest = cfg.defsSpec; ; )
    {
        const std::size_t comma = rest.find( ',' );
        names.push_back( rest.substr( 0, comma ) );
        if( comma == std::string_view::npos )
        {
            break;
        }
        rest.remove_prefix( comma + 1 );
    }
    for( std::size_t i = 0; i < names.size(); ++i )
    {
        if( names[i].empty() )
        {
            rw::emitTo( stderr, "{}\n", rw::emptyListItemMessage( "--defs", i + 1, "--defs=parseArgs" ).c_str() );
            return 1;
        }
    }
    if( names.size() > kDefsNamesMax )
    {
        rw::refuseFlagValue( "--defs", "up to 16 symbol names, A[,B…]", cfg.defsSpec, "--defs=parseArgs,rankGraph" );
        return 1;
    }
    if( names.size() > 1 && cfg.pageOffset > 0 )
    {
        rw::refuseFlagValue( "--offset", "a page of ONE --defs name (several names each print their first page)", std::to_string( cfg.pageOffset ), "--defs=parseArgs --offset=16" );
        return 1;
    }
    // the page: kDefRowsCap rows unless --limit names another size; --offset pages one name only
    const std::size_t      pageRows = cfg.pageLimit > 0 ? std::size_t( cfg.pageLimit ) : kDefRowsCap;
    std::vector<DefLookup> looks;
    looks.reserve( names.size() );
    for( const std::string_view n : names )
    {
        looks.push_back( lookupDefs( ing, d.g, n, names.size() == 1 ? std::size_t( std::max( cfg.pageOffset, 0 ) ) : 0, pageRows ) );
    }
    const DefsRecovery recovered = recoverDefsInto( d, names, looks, pageRows );   // X2 3b: a single name that binds nothing, recovered
    if( names.size() == 1 && looks[0].matches.empty() && looks[0].dataDefs == 0 )
    {
        return refuseNotFoundWithAnswer( ing, cfg, rw::NotFoundAnswer{ "defs", { { "of", std::string( names[0] ) } }, {},
                                                                       rw::notFoundNear( ing, names[0], notFoundGitRoot( ing, cfg ), !cfg.noCache ) },
                                         "ripwire: --defs symbol not found: ", names[0], "--defs=" );   // the shared refusal
    }
    const std::size_t offset = names.size() == 1 ? std::size_t( std::max( cfg.pageOffset, 0 ) ) : 0;   // --offset pages one name's rows
    const MemberOwners owners( ing );
    const namedloc::Seen seen = cfg.json || !namedloc::enrichOn() ? namedloc::Seen{} : namedloc::fillPrintedRows( { ing, d.g, owners }, looks, offset, pageRows );
    const defsdecl::Seen declSeen = defsdecl::fillSelectedRows( ing, owners, looks, offset, d.redactPtr );   // --json too
    const bool         singleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    std::vector<char>  esc;
    bool               anyProvenMiss = false, anyCut = false, anyMissing = false, anyBodyless = false, anyUnproven = false, anyData = false, anyAlias = false;
    DefsGradeSig       gradeSig( d, !cfg.json && rw::defsig::defSigsOn( cfg.defSigsSpec ) );
    std::string        body;
    for( const DefLookup& L : looks )
    {
        const std::size_t begin = std::min( offset, L.defs() );
        const std::size_t end   = std::min( begin + pageRows, L.defs() );
        if( cfg.json )
        {
            body += std::string( body.empty() ? "" : "," ) + "{\"q\":\"" + jsonStr( L.spec ) + "\",\"defs\":" + std::to_string( L.defs() );
        }
        else
        {
            body += "<name q=\"" + std::string( escapeXml( L.spec, esc ) ) + "\" defs=\"" + std::to_string( L.defs() ) + "\"";
        }
        if( L.unprovenDefs > 0 )
        {
            anyUnproven = true;
            body += cfg.json ? ",\"unproven_defs\":" + std::to_string( L.unprovenDefs ) : rw::unprovenDefsAttrXml( L.unprovenDefs );
        }
        if( L.dataDefs > 0 )
        {
            anyData = true;
            body += cfg.json ? ",\"data_defs\":" + std::to_string( L.dataDefs ) : " data_defs=\"" + std::to_string( L.dataDefs ) + "\"";
        }
        std::string next;
        if( L.matches.empty() && L.dataDefs == 0 )
        {
            anyMissing = true;
            next       = nextFlag( "--defs=", L.spec ) + crawlScopeFlags( cfg );   // the single-name call answers with the shared refusal and its near=; #1202
        }
        else if( end < L.defs() || begin > 0 )
        {
            anyCut = true;
            body += cfg.json ? ",\"shown\":" + std::to_string( end - begin ) + ",\"offset\":" + std::to_string( begin )
                             : " shown=\"" + std::to_string( end - begin ) + "\" offset=\"" + std::to_string( begin ) + "\"";
            if( end < L.defs() )
            {
                next = nextFlag( "--defs=", L.spec ) + " --offset=" + std::to_string( end ) + ( cfg.pageLimit > 0 ? " --limit=" + std::to_string( cfg.pageLimit ) : std::string() )
                       + reportSwitchNext( cfg, /*sigs=*/true )   // I6: a spelled --answer-grade= / --def-sigs= continues
                       + crawlScopeFlags( cfg );   // #1202: the next page reads the same corpus
            }
        }
        if( cfg.json )
        {
            body += next.empty() ? std::string() : ",\"next\":\"" + jsonStr( next ) + "\"";
            body += ",\"rows\":[";
        }
        else
        {
            body += nextAttrXml( next ) + gradeSig.nameGrade( L, end - begin, begin ) + ">";
        }
        for( std::size_t i = begin; i < end; ++i )
        {
            const DefRow& r = L.rows[i];
            anyProvenMiss  = anyProvenMiss || !r.selProven;
            anyBodyless    = anyBodyless || L.groups.bodyless[ r.group ];
            if( cfg.json )
            {
                if( i > begin )
                {
                    body += ",";
                }
                defRowJson( body, ing, L, r, owners, d.redactPtr );
            }
            else
            {
                defRowXml( body, ing, L, r, owners, /*compact=*/false, /*aliasTarget=*/true, d.redactPtr, gradeSig.rowSig( ing.symbols[ r.rep ] ) );
                anyAlias = anyAlias || aliasTargetRow( ing, ing.symbols[ r.rep ] );
            }
        }
        body += cfg.json ? "]}" : "</name>";
    }
    std::string rootAttr;
    if( singleRoot )
    {
        rootAttr = cfg.json ? ",\"root\":\"" + jsonStr( cfg.roots[0] ) + "\"" : " root=\"" + std::string( escapeXml( cfg.roots[0], esc ) ) + "\"";
    }
    rootAttr = defsFileScopeAttr( recovered, cfg.json ) + rootAttr;   // X2 3b: file= (and file_defs=) when the selector named a file
    if( cfg.json )
    {
        rw::emitTo( stdout, "{{\"schema\":\"ripwire.defs/v1\"{},\"names\":[{}]}}\n", rootAttr, body );
        return 0;
    }
    // present-only legend: every clause rides only when an attribute it defines is on the page
    std::string legend = "<!-- ripwire defs schema=ripwire.defs/v1: per <name q=> the definitions the name binds (defs=N groups: a prototype "
                         "with the definition it declares is one), each <d>: n= owner-qualified name, t= kind, p= file:line, sel= the "
                         "spelling that binds that one alone in any SYM verb, lang=, class=source|test, in= distinct callers (a floor). "
                         "Only parsed definitions count: an assignment, define_method or setattr is none (the grep verb finds text). Order: "
                         "source first, then in=, then path. ";
    if( anyProvenMiss )
    {
        legend += "sel_proven=0: no spelling tried binds it alone; sel= names its file and owner and may bind more. ";
    }
    if( anyBodyless )
    {
        legend += "decl_only=1: no body: an interface or trait contract, or a declaration no listed definition ties to. ";
    }
    if( anyAlias )
    {
        legend += "to= an alias's written target (C++ using X = Y or namespace L = lib), "
                  "whitespace folded, comments dropped; to_capped=1 to_bytes=N: the target is N bytes and to= is cut (ellipsis); to_next= the defs call for the target: Owner::leaf when that binds, else the last name segment (it may list namesakes); to_unread=1: "
                  "the file could not be read. ";
    }
    legend += namedloc::legendOf( seen );
    legend += defsdecl::legendOf( declSeen );
    if( anyCut )
    {
        legend += "shown=K offset=M: rows M..M+K of defs=; next= pages the rest. ";
    }
    gradeSig.addLegend( legend );
    if( anyMissing )
    {
        legend += "defs=0: the name binds nothing; next= gives the refusal with near names. ";
    }
    if( anyData )
    {
        legend += "data_defs=K: K data keys or doc headings of that name (a JSON/YAML key, a markdown heading), never code definitions; "
                  "not in defs= (the grep verb finds them). ";
    }
    if( anyUnproven )
    {
        legend += "unproven_defs=K: same-named definitions a file:name spelling found and could not tie to that file; not in defs= or the rows. ";
    }
    legend += defsFileScopeLegend( !recovered.fileScope.empty() );
    rw::emitTo( stdout, "{}-->{}<defs schema=\"ripwire.defs/v1\"{}>{}</defs>", legend, rw::rootRelPathsLegend( singleRoot ), rootAttr, body );
    return 0;
}

// served: bodies the enclosing answer already carries (the --for graph-verb block passes its fold's and slot's); a middle hop among them
// prints no second copy (hopbody.h). The bare --path passes none.
std::optional<int> runPathServed( const MainDispatch& d, std::span<const rw::NodeId> served, bool inForBlock )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         pthSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  pthRootPrefix = pthSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  pthRootEsc;
    const std::string  pthRootAttr   = pthSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], pthRootEsc ) ) + "\"" ) : std::string();

    // --path=SRC,DST: shortest directed call-path (how does SRC reach DST through calls?)
    if( !cfg.pathSpec.empty() )
    {
        std::string_view        spec  = cfg.pathSpec;
        const std::size_t       comma = spec.find( ',' );
        // §B8.2: the bare-arg-count refusal goes through the same helper as every other value refusal —
        // it used to answer `--path=zzq` with a bare "needs SRC,DST", naming neither what it got nor what
        // to type, while the flag's own kViewFlags row already carries both for the EMPTY case.
        if( comma == std::string_view::npos )
        { rw::refuseFlagValue( "--path", "two symbol names, FROM,TO", spec, "--path=main,rankGraph" );  return 1; }
        std::string_view srcN = spec.substr( 0, comma ), dstN = spec.substr( comma + 1 );
        // F10: an EMPTY endpoint used to be RESOLVED — and the near-miss suggester, asked for the closest
        // name to "", answered with the shortest symbol in the corpus ("endpoint not found:  (did you mean
        // 'A'?)"). An empty item is not a selector; say which one is empty before anything is resolved.
        if( srcN.empty() || dstN.empty() )
        {
            rw::emitTo( stderr, "{}\n", rw::emptyListItemMessage( "--path", srcN.empty() ? 1 : 2, "--path=main,rankGraph" ).c_str() );
            return 1;
        }

        // r27-emitters T4: resolve EVERY def of each endpoint, not just the lowest-id one. `--path=main,X` used
        // to bind `main` to whichever def happened to hold the lowest NodeId (a bench script, a CMake stub, a
        // fixture) and then report reachable="0" for a path that plainly exists from the real `main` — a WRONG
        // answer with no way to see why. The search below is one multi-source BFS over all src defs, so the
        // cost is unchanged (a single O(E) pass, not one BFS per def pair). `file:name` still disambiguates,
        // exactly as on --around/--lego/--callers, and the resolved endpoints are now echoed so the ambiguity
        // that remains is VISIBLE.
        // H1: each out-param is that endpoint's decl→def residue — same-named definitions a file:name endpoint found
        // and could not tie to the file it named, so the BFS below neither starts nor ends at them. Summed onto the
        // root: the remedy is the same for either endpoint (widen its file:name spelling), a bare-name endpoint always
        // adds 0, and the one existing attribute keeps the vocabulary where it is. Unreported, a drop reached the
        // reader as a bare reachable="0".
        // ix2-slice (IX-2 P4, src/pathgaps.h): an endpoint naming no definition that holds a `*` stands for every function or
        // method definition whose name fits it (from_glob=/to_glob= say so); every resolvable spelling resolves as before.
        // GV-PATH-BIND (bindPathEndpoints): an endpoint refused over several fitting definitions runs as the ONE source definition's
        // own spelling, so the answer is the explicit call's plus narrowed=; while either endpoint binds nothing, every name below is
        // the spelling as typed and the refusal is byte-for-byte as before.
        const PathEndpointsBound    pthEp   = bindPathEndpoints( ing, srcN, dstN );
        srcN                                = pthEp.src;
        dstN                                = pthEp.dst;
        const std::vector<NodeId>&  srcDefs = pthEp.srcDefs;
        const std::vector<NodeId>&  dstDefs = pthEp.dstDefs;
        if( srcDefs.empty() || dstDefs.empty() )
        {
            // §M7 (W3FIX): both endpoints resolve through resolveAllByNameQualified, i.e. the shared file:name
            // grammar, so the endpoint that missed gets the shared diagnosis (unindexed path vs wrong file half
            // vs unknown name) instead of a near-miss on the name half alone.
            const std::string_view missing = srcDefs.empty() ? srcN : dstN;
            return refuseNotFoundWithAnswer( ing, cfg, rw::NotFoundAnswer{ "path", { { "from", std::string( srcN ) }, { "to", std::string( dstN ) } },
                                                                           srcDefs.empty() && dstDefs.empty() ? "both" : srcDefs.empty() ? "from" : "to",
                                                                           rw::notFoundNear( ing, missing, notFoundGitRoot( ing, cfg ), !cfg.noCache ) },
                                             "ripwire: --path endpoint not found: ", missing, "--path=" );
        }

        // PATH-ANSWER (src/pathanswer.h): the ONE writer both transports share; the value-reference index is built on first need
        std::optional<rw::ValueRefIndex> pthValueIdx;
        rw::writePathAnswer( stdout, ing, g, pthEp,
                             rw::PathAnswerSurface{ .singleRoot = pthSingleRoot, .rootPrefix = pthRootPrefix, .rootAttr = pthRootAttr,
                                                    .bodyRoot = pthSingleRoot ? std::string_view( cfg.roots[0] ) : std::string_view(), .redact = d.redactPtr,
                                                    .served = served, .inForBlock = inForBlock, .crawlScope = crawlScopeFlags( cfg ) },   // #1202
                             [ & ]() -> const rw::ValueRefIndex&
                             {
                                 if( !pthValueIdx )
                                 {
                                     pthValueIdx.emplace( ing );
                                 }
                                 return *pthValueIdx;
                             } );
        if( !inForBlock )
        {
            rw::reportRedactions( stderr, d.redactCounts );   // REDACT-TOUCH: hop and route bodies, and a hop's call=, are redacting seams; inside --for the --for run reports
        }
        return 0;
    }
    return std::nullopt;
}

std::optional<int> runPath( const MainDispatch& d )
{
    return runPathServed( d, {}, /*inForBlock=*/false );
}


std::optional<int> runConnect( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool             cnSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string_view cnRootArg    = cnSingleRoot ? cfg.roots[0] : std::string_view();

    // --connect=A,B,C: the minimal connecting subgraph over 2..16 task symbols — how do they RELATE, and
    // which intermediaries join them? Search is UNDIRECTED (finds the shared-caller join a directed --path
    // can't), every reported edge keeps its true caller→callee direction. packConnect (mcp.h) is the ONE
    // shared emitter, so this and the MCP `connect` verb write identical bytes.
    if( !cfg.connectSpec.empty() )
    {
        std::vector<std::string_view> specs;
        {
            std::string_view s = cfg.connectSpec;
            for( std::size_t position = 1; ; ++position )
            {
                const std::size_t comma = s.find( ',' );
                const std::string_view tok = s.substr( 0, comma );
                // F14: an empty token used to be DROPPED, so `--connect=A,B,` ran as a 2-terminal connect at
                // exit 0 — a trailing comma, or a shell variable that expanded to nothing, silently changed
                // the question. Same ruling and same sentence as --path's empty endpoint.
                if( tok.empty() )
                {
                    rw::emitTo( stderr, "{}\n",
                                  rw::emptyListItemMessage( "--connect", position, "--connect=parseArgs,serialize,rankGraph" ).c_str() );
                    return 1;
                }
                specs.push_back( tok );
                if( comma == std::string_view::npos )
                {
                    break;
                }
                s.remove_prefix( comma + 1 );
            }
        }
        if( specs.size() < 2 || specs.size() > rw::connectcfg::kMaxTerminals )
        {
            rw::emitTo( stderr, "ripwire: --connect needs 2..{} comma-separated symbols (got {}) — for a broader ranked set use --for\n",
                          rw::connectcfg::kMaxTerminals, specs.size() );
            return 1;
        }
        std::vector<NodeId> terminals;
        // H1: each terminal's decl→def residue, SUMMED onto the root as --path sums its endpoints: the remedy is the same for
        // any terminal (widen its file:name spelling), and a bare-name terminal always adds 0. Unreported, a drop reached the
        // reader as edges="0" groups="0" between a declaration and the caller of the definition it could not be tied to.
        ConnectTerminalSpellings cnSpell;   // + GV-PATH-BIND / PATH-AMBIG-VC (forgraphverb.h): the M1 narrowing, then a fitted Owner.method's definitions
        for( std::string_view& spec : specs )
        {
            const NodeId id = cnSpell.resolve( ing, spec );   // "name" or "file:name" — exactly --around/--lego
            if( id == kNoNode )
            {
                // §M7 (W3FIX): resolveFocus is the SAME file:name resolver --around/--lego use, so this arm
                // gets the same shared diagnosis rather than a bare near-miss about the name half.
                rw::emitTo( stderr, "{}\n", selectorNotFoundMessage( ing, "ripwire: --connect symbol not found: ",
                                                                       spec, "--connect=" ).c_str() );
                return 1;
            }
            terminals.push_back( id );
        }
        // §B8.1: the parser now REFUSES a radius outside the band instead of letting the core clamp it
        // silently, so cli.h's domain ceiling and connectcfg's clamp band must be the same number. This is
        // the one seam where both headers are visible — the core keeps clamping (the MCP `connect` verb and
        // any other caller still hand it an unvalidated radius; a core that ASSUMEs on hostile input is a
        // crash, not a guard).
        static_assert( rw::kConnectRadiusMax == int( rw::connectcfg::kMaxRadius ),
                       "--connect-radius' refusal band drifted from the core's clamp band — the refusal would name a range the core does not honor" );
        // 0.6.6 D1: a many-definition name is searched from the definition that JOINS (graph.h joinTerminalPicks)
        const rw::ConnectPicks cnPicks = rw::joinTerminalPicks( ing, g, specs, terminals, std::uint32_t( cfg.connectRadius ) );
        rw::packConnect( stdout, ing, g, rw::connectDeclinedJoints( ing, g, rw::connectSourceJoint( ing, g, terminals, std::uint32_t( cfg.connectRadius ) ) ), d.redactPtr, cfg.maxTokens, cnRootArg, cnSpell.unprovenDefs, cnPicks, cnSpell.narrowed );
        return 0;
    }
    return std::nullopt;
}

// §P10.3 / §P8 G1 — why --impact's 40-row cap is now a DEFAULT and not a ceiling. The verb answers "is it
// safe to change X?", and it answered it with a fixed 40 rows of a radius that is routinely 100+, while
// accepting --limit/--offset and ignoring both: the one question in the tool where a silent 3%-of-the-truth
// answer is most expensive was also the one with no flag to widen it. effectiveRowCap( --limit, 40 ) keeps
// the no-flag output byte-identical and makes --limit=200 finally emit up to 200 of reaches=.
// ── LB-H (r10 §5) — --impact's THREE DIALECT EMITTERS, split out of runImpact ────────────────────────────
// One verb, three serializations. They were three inline branches inside runImpact, so the function's
// complexity and length rose every time the verb learned a fact — the import tier was the third such
// round, and --quality-delta named it. ImpactView is the ALREADY-COMPUTED answer: resolution, ranking,
// the page window and the import tier all happen ONCE in runImpact, so each emitter is a pure rendering
// of one measurement and no two of them can disagree about what was measured.
struct ImpactView
{
    const rw::IngestResult&        ing;
    std::string_view               sym;
    std::size_t                    defs;
    std::size_t                    unprovenDefs;    // H1: the decl→def residue — definitions the walk never started from
    std::size_t                    reaches;
    const std::vector<rw::NodeId>& show;
    rw::PageWindow                 page;
    const rw::ImportTier&          imports;
    std::span<const std::uint32_t> importPage;
    std::span<const char>          importLazyPage;   // kParserVer 72: parallel to importPage
    rw::RankDisclosure             prD;
    bool                           singleRoot;
    std::string_view               rootPrefix;
    std::string_view               rootAttr;    // pre-escaped ` root="…"`, empty on a multi-root run
    std::string_view               rootRaw;     // the unescaped root, for the JSON dialect's own quoting
    int                            pageLimit;
    int                            pageOffset;
    const std::vector<char>*       testReach;      // A6: testSymbolForwardReach — never null (runImpact always computes it)
    rw::RadiusTiers                radius;          // A6 + IMPACT-TEST-TIER: tested / untested production + the test tier, over the FULL (un-windowed) reach set
    bool                           testsIgnored;    // IMPACT-TEST-TIER: --ignore-tests dropped the tests before the walk (tests_ignored=)
    std::size_t                    declinedCalls;   // tier-3 declines naming SYM or a radius symbol (graph.h declinedCallsNaming)
    std::size_t                    declinedIface;   // declines sharing a name with a TS interface signature, by name only, not a subset (callhierarchy.h)
    const rw::Graph&               g;               // M15: the gauge pair (graphCountFloorAttrXml) reads ambOut/unresolvedOut
    const std::vector<std::uint32_t>& depth;        // 0.6.5: transitiveCallersDepth's hop per node — the row's d=
    std::span<const std::uint32_t> byDepth;         // 0.6.5: graph.h depthCounts over the FULL reach set — the root's by_depth=
    const rw::ValueRefRows&        valueRefs;       // reference-as-value round: SYM's binding sites — never in reaches=
    const std::vector<char>&       provenReach;     // FE-B (D3): graph.h provenCallerReach — a row outside it is via="name"
    const rw::ImpactFileRollup&    fileRollup;      // idea #6: graph.h impactFileRollup over the FULL reach set
    const rw::ReachAttribution&    attrib;          // attrib-multidef (defattrib.h): the definition groups + each reached row's ties
    const rw::DefTableListing&     defListing;      // ... and the groups this page's table lists
    const std::vector<char>&       typeOnly;        // L7 (typeuse.h ImpactReach::typeOnly): per node, reached only through a type mention; empty when unarmed
    std::span<const rw::NodeId>    seeds;           // the matched defs; a depth-1 row's link mark reads the edge caller → seed
    const rw::ImpactDeclinedRows&  dc;              // lane ix2-slice (IX-4, declinedsites.h): the <dc> rows declined_calls= counts, cut
    std::span<const std::uint32_t> patternSites {}; // IX-3: template lookups that may name SYM — never in reaches= (XML rows)
    const rw::ImpactRing*          ring = nullptr;  // HOP1 (backhops.h): the hedged slot ring — reaches_hedged= and its d=2 rows; never in reaches=
    std::size_t                    contractSeeds = 0;   // BODILESS-SEED (contractseed.h): the selector's contract seeds — impls= rides when > 0
    std::size_t                    implBodies    = 0;   // ... and the implementor bodies `seeds` holds for them: impls=
    std::size_t                    rowsEnd       = 0;   // IMPACT-POINTER-TAIL: the end of the window's full <s> rows — runImpact's imRows.end,
                                                        // the one value the legend predicates read too; past it, one <t> row per file
    rw::ValueRefCut                valueCut {};         // VALUE-REF-STOP (valuerefs.h): of= or a reached function used as a value
    std::string_view               valueCutName;        // ... its first, as the rows spell it (cut_at_value_ref=)
    std::string_view               scopeFlags    = {};  // crawlScopeFlags( cfg ): what rows_next= replays so it indexes the same files
    bool                           scopeLossy    = false;  // #1202: crawlScopeIsLossy( cfg ) — the scope cannot be replayed byte for byte
};


// BAND DC (DC2, handoffwindow.h directRootAllNext): the complete call a windowing --impact root names; "" when this page is the
// whole answer. The window is the one this answer prints.
inline std::string impactAllNext( const ImpactView& v )
{
    // #1202: the complete call replays the crawl scope, so the listing it names reads the same corpus.
    const std::string call = rw::directRootAllNext( "--impact=", v.sym, v.page.end < v.show.size(), v.show.size() );
    return call.empty() ? call : call + std::string( v.scopeFlags );
}

// attrib-multidef: the window's of_def JSON keys in row order (indexed like `show`), "" where none
inline std::vector<std::string> impactOfDefKeys( const ImpactView& v )
{
    std::vector<std::string> keys( v.show.size() );
    for( std::size_t i = v.page.begin; i < v.page.end && v.attrib.groups.multi(); ++i )
    {
        keys[ i ] = v.attrib.ofDefJson( v.show[ i ] );
    }
    for( std::size_t i = v.page.begin; i < v.page.end; ++i )
    {
        if( rw::impactDirectLink( v.g, v.seeds, v.depth, v.show[ i ] )
            && rw::oneHopRowIsLink( v.g, v.seeds, v.show[ i ], true, &v.g.outAnchorMiss ) )
        {
            keys[ i ] += ",\"anchor\":\"missing\"";
        }
        if( rw::isTestSymbol( v.ing, v.show[ i ] ) )
        {
            keys[ i ] += ",\"test\":true";   // IMPACT-TEST-TIER: the XML row's test="1" (radius_tests= counts these rows)
        }
    }
    return keys;
}

// JSON rows: 2 = a direct markdown link, 1 = via="name". The columnar column uses the same codes.
inline std::vector<char> impactJsonVia( const ImpactView& v )
{
    std::vector<char> via( v.show.size(), 0 );
    for( std::size_t i = v.page.begin; i < v.page.end; ++i )
    {
        if( rw::impactDirectLink( v.g, v.seeds, v.depth, v.show[ i ] ) )
        {
            via[ i ] = 2;
        }
        else if( rw::impactRowNameOnly( v.provenReach, v.show[ i ] ) )
        {
            via[ i ] = 1;
        }
    }
    return via;
}

// --format=columnar (RESEARCH lever 1): same page window, path-table + parallel arrays.
// V1-1: a fixed 160-byte buffer truncated mid-attribute on long escaped symbol names (invalid XML, the
// F6 class), and this branch hand-rolled shown=/capped= without the paging half — the one
// pageDisclosure() sibling the §A4c rollout missed. std::string kills the truncation class outright.
// LB-H: this form has ONE row shape (the symbol arrays), so the import tier is present as its COUNT
// only — never silently absent, and the legend says which shape the reader holds. Its shown_/capped
// pair is omitted with the rows it would describe: pageview.h rule 3 pairs them, and a disclosure of a
// listing that was not emitted is noise, not honesty.
int emitImpactColumnar( const ImpactView& v )
{
    using namespace rw;
    std::vector<char>       esc;
    char                    ipab[ kPageDisclosureCap ];
    const std::size_t       shownRows = v.page.end - v.page.begin;
    std::vector<NodeId>     rows( v.show.begin() + v.page.begin, v.show.begin() + v.page.end );
    const std::string       attr = "of=\"" + std::string( escapeXml( v.sym, esc ) ) + "\" defs=\"" + std::to_string( v.defs )
                                 + "\" reaches=\"" + std::to_string( v.reaches ) + "\""
                                 + rw::impactRingAttrXml( *v.ring )                               // HOP1: the XML root's reaches_hedged= (its <ring> rows: XML/JSON only)
                                 + rw::unprovenDefsAttrXml( v.unprovenDefs ) + rw::implsAttrXml( v.contractSeeds, v.implBodies )   // H1, BODILESS-SEED: where the XML root carries them
                                 + rw::defsListedAttrXml( v.attrib.groups, v.defListing )         // attrib-multidef: a cut table says so
                                 + rw::byDepthAttrXml( v.byDepth )                                // 0.6.5: the XML root's, same place
                                 + " importers=\"" + std::to_string( v.imports.files.size() ) + "\""
                                 + rw::importTierRollupAttrXml( v.imports )                      // IMPACT-ROLLUP: the XML root's, on a cut tier only
                                 + rw::importsUnresolvedAttrXml( v.imports.importsUnresolved )   // #220: the XML root's, absent at 0
                                 + rw::countAttrXmlOrEmpty( "tsconfig_unread", std::size_t( v.imports.tsconfigUnread ) )
                                 + rw::noFileEdgesAttrXml( v.imports.noFileEdgeLangs )           // arch-honest: the XML root's, absent when every def's language draws edges
                                 + " radius_tested=\"" + std::to_string( v.radius.tested )       // A6
                                 + "\" radius_untested=\"" + std::to_string( v.radius.untested ) + "\""
                                 + rw::radiusTestTierFields( v.radius.tests, v.testsIgnored, /*json=*/false )   // IMPACT-TEST-TIER
                                 + rw::declinedCallsAttrXml( v.declinedCalls )                    // tier-3 declines into the radius
                                 + rw::declinedSiteCutAttrXml( v.dc.cut )                         // ix2-slice: + the <dc> cut, as the XML root
                                 + rw::declinedIfaceAttrXml( v.declinedIface )
                                 + ( rw::valueRefsCountAttrXml( v.valueRefs.rows.size() ) + rw::valueRefsDepthAttrXml( v.ing, v.valueRefs.depthCut, rw::VrRender{ v.singleRoot, v.rootPrefix } )
                                     + rw::patternDispatchAttrXml( v.patternSites.size(), v.valueRefs.patternWideSites.size() )
                                     + rw::valueRefCutField( v.valueCut, v.valueCutName, /*json=*/false ) )   // value uses + IX-3 template lookups (rows: the XML form); VALUE-REF-STOP
                                 + std::string( v.rootAttr )
                                 + pageDisclosure( ipab, sizeof( ipab ), shownRows, v.show.size(), v.page.end,
                                                   v.pageLimit, v.pageOffset, true )
                                 + rw::graphCountFloorAttrXml( v.g )                              // §H4 §3.4
                                 // H14 (capture-audit 2026-09-04): the omission this form makes on purpose,
                                 // DECLARED. The reasoning in this function's header stands — a shown_/capped
                                 // pair describing a listing that was never emitted is noise — but "the XML
                                 // form has two attributes this form does not" was a fact a columnar reader
                                 // could only learn by running the other dialect. Naming it costs 44 bytes
                                 // and turns a silent difference into a stated one. Gate:
                                 // test/mcpattrparitycheck.sh (which also fails if a name here IS emitted).
                                 // importers_next= rides the XML root only on a cut tier (cut-fix E), so it is
                                 // declared here exactly when the other forms carry it.
                                 + ( v.imports.next.empty() ? " lens=\"shown_importers,importers_capped\""
                                                            : " lens=\"shown_importers,importers_capped,importers_next\"" )
                                 + rw::renderDisclosure( v.prD, rw::DiscloseAs::XmlAttrs )   // W2-F
                                 + rw::nextAttrXml( rw::impactRootNext( v.ing, *v.ring, rw::VrRender{ v.singleRoot, v.rootPrefix }, rw::nextFlag( "--safe-delete=", v.sym ), v.scopeFlags ) )   // P3 (L7); hub-fold: the XML root's next=, same rule
                                 + rw::nextAttrXml( impactAllNext( v ), "all_next" );   // BAND DC: a windowing root names the complete call
    const std::vector<char> via    = impactJsonVia( v );
    const std::vector<char> rowVia( via.begin() + v.page.begin, via.begin() + v.page.end );   // FE-B: in `rows` order
    std::vector<std::string> rowOfDef;   // attrib-multidef: of_def per row, only on a multi-group selector
    for( std::size_t i = v.page.begin; i < v.page.end && v.attrib.groups.multi(); ++i )
    {
        const std::size_t at = v.attrib.indexOf( v.show[ i ] );
        rowOfDef.push_back( at == SIZE_MAX ? std::string() : rw::ofDefColumnValue( v.attrib.groups, v.attrib.tokens, at ) );
    }
    const std::string defRows = rw::defTableXml( v.ing, v.attrib.groups, v.defListing, v.rootPrefix, rw::DefRows::SoleToo );   // IMPACT-SOLE-DEF
    // CodeRabbit 4303967681: a type impact's depth-1 rows hold the symbols that NAME the type beside its callers; the XML and
    // JSON forms say so through their <files> rollup (type_users=, via="type"), which this form does not carry. The
    // <by_type> column marks each such row (1 = reached only through a type mention), present only when one is shown.
    std::vector<char> rowType( rows.size(), 0 );
    std::vector<char> rowTest( rows.size(), 0 );   // TIER-FOLLOWUP: the <test> column, the XML row's test="1" (present only when one is shown)
    for( std::size_t i = 0; i < rows.size(); ++i )
    {
        rowType[ i ] = rows[ i ] < v.typeOnly.size() ? v.typeOnly[ rows[ i ] ] : char( 0 );   // empty typeOnly: an unarmed tier, every row 0
        rowTest[ i ] = rw::isTestSymbol( v.ing, rows[ i ] ) ? 1 : 0;
    }
    const rw::DeclinedColumnsOut dcCols = rw::declinedSitesColumnar( v.ing, rows, v.dc.views, /*callersForm=*/true );   // BAND DC: the <dc> rows as <dcols> arrays, as --callers
    emitColumnarSymbolRows( stdout, v.ing, "impact", attr.c_str(), rows, v.rootPrefix, v.testReach, &v.depth,
                            rw::ColumnarRowExtras{ &rowVia, nullptr, nullptr, v.attrib.groups.multi() ? &rowOfDef : nullptr, &defRows, nullptr, &dcCols.block, &rowType, &rowTest,
                                                   &dcCols.paths } );
    return 0;
}

// IMPACT-ROLLUP: the JSON twin of graph.h importTierRollupAttrXml — ,"importers_tests":N,"importers_dirs":"…" on a cut
// tier, "" otherwise (jsonStr lives in serialize.h, which graph.h cannot include).
inline std::string importTierRollupJson( const rw::ImportTier& t )
{
    if( !rw::importTierRollupShown( t ) )
    {
        return {};
    }
    return ",\"importers_tests\":" + std::to_string( t.testImporters ) + ",\"importers_dirs\":\"" + rw::jsonStr( t.topDirs ) + "\"";
}

// L2: --json — same set, keys mirror the XML attr names (of/defs/reaches/shown/capped/t/n/p).
// §A4c: shown/capped came from a hand-rolled pair that never grew the paging half, so a JSON caller
// walking --offset had no has_more/next_offset to terminate on. The JSON row of pageDisclosure()'s syntax
// table emits the same seven fields the XML tag emits (discloseCap=true — this verb DOES have a 40-row
// display cap of its own). LB-H rides it as booleans where the XML says 0/1, the dialect rule this
// element already follows for capped=/counts_floor=, and import_reach is a SECOND array rather than rows
// folded into "impact": the JSON consumer sees the same two-tier shape and cannot sum them by accident.
int emitImpactJson( const ImpactView& v )
{
    using namespace rw;
    char ipab[ kPageDisclosureCap ];
    const std::size_t shownRows = v.page.end - v.page.begin;
    rw::emitTo( stdout, "{{\"of\":\"{}\",\"defs\":{},\"reaches\":{}{}{}{}", jsonStr( v.sym ).c_str(), v.defs, v.reaches,
                 ( rw::impactRingKeyJson( *v.ring ) + rw::unprovenDefsKeyJson( v.unprovenDefs ) + rw::implsKeyJson( v.contractSeeds, v.implBodies ) ).c_str(),   // HOP1: the XML root's reaches_hedged=; H1: absent at zero, like its XML twin
                 rw::defTableJson( v.ing, v.attrib.groups, v.defListing, v.rootPrefix, /*mcp=*/false, rw::DefRows::SoleToo ),   // attrib-multidef: the <def> table; IMPACT-SOLE-DEF: the one group too
                 rw::byDepthKeyJson( v.byDepth ) );                   // 0.6.5: the XML root's by_depth=, as an array
    rw::emitTo( stdout, ",\"importers\":{},\"shown_importers\":{},\"importers_capped\":{}",
                 v.imports.files.size(), v.imports.shown, v.imports.capped ? "true" : "false" );
    if( !v.imports.next.empty() )   // cut-fix E: the XML root's importers_next=, present on a cut only
    {
        rw::emitTo( stdout, ",\"importers_next\":\"{}\"", jsonStr( v.imports.next ).c_str() );
    }
    rw::emitRaw( stdout, importTierRollupJson( v.imports ).c_str() );   // IMPACT-ROLLUP: the XML root's, on a cut tier only
    rw::emitTo( stdout, "{}{}{}", rw::importsUnresolvedKeyJson( v.imports.importsUnresolved ),   // #220: the XML root's, absent at 0
                 rw::countFieldOrEmpty( "tsconfig_unread", std::size_t( v.imports.tsconfigUnread ), /*json=*/true ),
                 v.imports.noFileEdgeLangs != 0 ? ",\"no_file_edges\":\"" + rw::noFileEdgeLangTags( v.imports.noFileEdgeLangs ) + "\"" : std::string() );   // arch-honest: likewise
    rw::emitTo( stdout, ",\"radius_tested\":{},\"radius_untested\":{}{}{}", v.radius.tested, v.radius.untested,
                 rw::radiusTestTierFields( v.radius.tests, v.testsIgnored, /*json=*/true ) + rw::declinedCallsKeyJson( v.declinedCalls ) + rw::declinedSiteCutKeyJson( v.dc.cut ) + rw::declinedIfaceKeyJson( v.declinedIface ),   // A6; then the XML root's declined_calls=/shown_dc=/dc_next=/declined_iface=
                 ( rw::valueRefsCountKeyJson( v.valueRefs.rows.size() ) + rw::valueRefsDepthKeyJson( v.ing, v.valueRefs.depthCut, rw::VrRender{ v.singleRoot, v.rootPrefix } )
                   + rw::patternDispatchKeyJson( v.patternSites.size(), v.valueRefs.patternWideSites.size() )
                   + rw::valueRefCutField( v.valueCut, v.valueCutName, /*json=*/true ) ) );   // IX-3: the XML root's pattern counts; VALUE-REF-STOP
    if( v.singleRoot ) { rw::emitTo( stdout, ",\"root\":\"{}\"", jsonStr( v.rootRaw ).c_str() ); }   // R-E
    rw::emitTo( stdout, "{}{}{},\"impact\":[",
                 pageDisclosure( ipab, sizeof( ipab ), shownRows, v.show.size(), v.page.end,
                                 v.pageLimit, v.pageOffset, true, kJsonPageSyntax ),
                 rw::graphCountFloorAttrJson( v.g ).c_str(),                                                // §H4 §3.4
                 rw::renderDisclosure( v.prD, rw::DiscloseAs::JsonKeys ) + rw::nextFieldJson( impactAllNext( v ), "all_next" ) );   // W2-F: ONE keyset; BAND DC: the XML root's all_next=
    const std::vector<char>        via  = impactJsonVia( v );   // 2 = direct markdown link, 1 = via="name"
    const std::vector<std::string> keys = impactOfDefKeys( v );                             // attrib-multidef: each row's of_def
    printJsonSymbolRows( v.ing, v.show, v.page.begin, v.page.end, v.rootPrefix, v.testReach, &v.depth, &via, &keys );
    rw::emitTo( stdout, "],\"import_reach\":[" );
    rw::emitImportRowsJson( stdout, v.ing, v.importPage, v.rootPrefix, v.importLazyPage );
    rw::emitRaw( stdout, "]" );
    rw::emitImpactFileRollupJson( stdout, v.ing, v.fileRollup, v.rootPrefix );   // idea #6: present exactly when the XML element is
    const std::string imLinkNote = rw::impactViaLinkNote( via, v.page.begin, v.page.end );
    rw::emitTo( stdout, "{}{}{}}}", rw::declinedSitesJson( v.dc.views, /*callersForm=*/true, /*mcp=*/false ),   // ix2-slice: the XML <dc> rows
                 rw::valueRefsJson( v.ing, v.valueRefs, true, rw::VrRender{ v.singleRoot, v.rootPrefix }, "vrs",
                                                     "--uses=" + std::string( v.sym ) )
                   + rw::impactRingJson( v.ing, *v.ring, rw::VrRender{ v.singleRoot, v.rootPrefix }, v.scopeFlags, v.scopeLossy ), imLinkNote.c_str() );   // HOP1: the XML <ring>
    return 0;
}

// The default XML form. reaches= is the un-windowed reach-set size — the blast radius the INDEXED graph
// can see, which counts_floor= discloses is a floor (V3 L-4). LB-H: the import tier follows the symbol
// rows under its OWN tag, because it is a different unit — an <s> is a symbol that provably names SYM, an
// <f> is a file that names SYM's FILE — and a reader (or a parser) counting <s> rows must not pick it up.
int emitImpactXml( const ImpactView& v )
{
    using namespace rw;
    std::vector<char> esc;
    const auto        ex        = [ & ]( std::string_view t ) -> std::string { return std::string( escapeXml( t, esc ) ); };
    char              ipab[ kPageDisclosureCap ];
    const std::size_t shownRows = v.rowsEnd - v.page.begin;   // IMPACT-POINTER-TAIL: a folded page 1 shows its full rows; next_offset= is their end
    rw::emitTo( stdout, "<impact of=\"{}\" defs=\"{}\" reaches=\"{}\"{}{}{} radius_tested=\"{}\" radius_untested=\"{}\"{}{}{}{}{}{}{}>",
                 ex( v.sym ).c_str(), v.defs, v.reaches, rw::impactRingAttrXml( *v.ring ) + rw::unprovenDefsAttrXml( v.unprovenDefs ) + rw::implsAttrXml( v.contractSeeds, v.implBodies ) + rw::defsListedAttrXml( v.attrib.groups, v.defListing ),   // HOP1: the hedged ring beside reaches=; H1; attrib-multidef
                 rw::byDepthAttrXml( v.byDepth ),                                                              // 0.6.5: partitions reaches= by hop depth
                 v.imports.xmlAttrs.c_str(), v.radius.tested, v.radius.untested,
                 ( rw::radiusTestTierFields( v.radius.tests, v.testsIgnored, /*json=*/false ) + rw::declinedCallsAttrXml( v.declinedCalls ) + rw::declinedSiteCutAttrXml( v.dc.cut ) + rw::declinedIfaceAttrXml( v.declinedIface ) ).c_str(),   // tier-3 declines into the radius (+ the <dc> cut)
                 ( rw::valueRefsCountAttrXml( v.valueRefs.rows.size() ) + rw::valueRefsDepthAttrXml( v.ing, v.valueRefs.depthCut, rw::VrRender{ v.singleRoot, v.rootPrefix } )
                   + rw::patternDispatchAttrXml( v.patternSites.size(), v.valueRefs.patternWideSites.size() )
                   + rw::valueRefCutField( v.valueCut, v.valueCutName, /*json=*/false ) ),   // value uses + IX-3 template lookups: never in reaches=; absent at zero; VALUE-REF-STOP
                 std::string( v.rootAttr ).c_str(),
                 pageDisclosure( ipab, sizeof( ipab ), shownRows, v.show.size(), v.rowsEnd,
                                 v.pageLimit, v.pageOffset, true ),
                 rw::graphCountFloorAttrXml( v.g ).c_str(), rw::renderDisclosure( v.prD, rw::DiscloseAs::XmlAttrs ).c_str(),
                 rw::nextAttrXml( rw::impactRootNext( v.ing, *v.ring, rw::VrRender{ v.singleRoot, v.rootPrefix }, rw::nextFlag( "--safe-delete=", v.sym ), v.scopeFlags ) )   // P3 (L7): "is it safe to change" → "can it go"; hub-fold: a ring cut / the widest hub first
                   + rw::nextAttrXml( impactAllNext( v ), "all_next" )   // BAND DC: a windowing root names the complete call
                   + rw::nextAttrXml( rw::impactptr::rowsNext( v.sym, v.rowsEnd, v.page.end, v.scopeFlags ), "rows_next" ) );   // IMPACT-POINTER-TAIL: the <t> rows, full
    rw::emitRaw( stdout, rw::defTableXml( v.ing, v.attrib.groups, v.defListing, v.rootPrefix, rw::DefRows::SoleToo ).c_str() );   // attrib-multidef: the groups, by ix=; IMPACT-SOLE-DEF: the one group too
    rw::emitImpactFileRollupXml( stdout, v.ing, v.fileRollup, v.rootPrefix );   // idea #6: before the symbol window
    const rw::MemberOwners imOwners( v.ing );   // QUALNAME-1: n="Owner.name" on a member row (memberowner.h)
    for( std::size_t i = v.page.begin; i < v.rowsEnd; ++i )   // IMPACT-POINTER-TAIL: the full rows; the rest of the window follows as <t> rows
    {
        const Symbol&          s  = v.ing.symbols[ v.show[i] ];
        const std::string_view rp = v.singleRoot ? rw::sarif::rootRelativeUri( v.ing.files[ s.fileId ], v.rootPrefix )
                                                 : std::string_view( v.ing.files[ s.fileId ] );
        // A6: tested="1" only (never a literal 0) — see kTestedRowLegend. 0.6.5: d= the row's hop depth, run-length (graph.h depthRunAttrXml).
        const bool imLink = rw::impactDirectLink( v.g, v.seeds, v.depth, v.show[ i ] );
        rw::emitTo( stdout, "<s t=\"{}\" n=\"{}\" p=\"{}:{}\"{}{}{}{}/>", symTag( s.kind ), ex( rw::qualifiedMemberName( imOwners, s ) ).c_str(), ex( rp ).c_str(), s.line,
                     rw::depthRunAttrXml( v.show, v.depth, i, v.page.begin ),
                     rw::radiusTierRowAttrXml( v.ing, *v.testReach, v.show[i] ),   // IMPACT-TEST-TIER: tested="1" | test="1" | nothing
                     std::string( viaEdgeAttr( rw::impactRowNameOnly( v.provenReach, v.show[i] ), imLink ) )
                       + anchorMissAttr( imLink && rw::oneHopRowIsLink( v.g, v.seeds, v.show[ i ], true, &v.g.outAnchorMiss ) ),
                     v.attrib.ofDefXml( v.show[i] ) );                                     // attrib-multidef
    }
    rw::emitRaw( stdout, rw::impactptr::pointerRowsXml( v.ing, std::span<const rw::NodeId>( v.show ).subspan( v.rowsEnd, v.page.end - v.rowsEnd ), imOwners,
                                                        v.singleRoot, v.rootPrefix ).c_str() );   // IMPACT-POINTER-TAIL: the rest of the window, one <t> row per file
    rw::emitImportRowsXml( stdout, v.ing, v.importPage, v.rootPrefix, v.importLazyPage );
    rw::emitTo( stdout, "{}{}</impact>", rw::declinedSitesXml( v.dc.views, /*callersForm=*/true ),   // ix2-slice (IX-4): each declined call the count names
                 rw::valueRefsXml( v.ing, v.valueRefs, true, rw::VrRender{ v.singleRoot, v.rootPrefix },
                                   "--uses=" + std::string( v.sym ) )
                   + rw::impactRingXml( v.ing, *v.ring, rw::VrRender{ v.singleRoot, v.rootPrefix }, v.scopeFlags, v.scopeLossy )   // HOP1: the d=2 slot ring, after the d=1 <vr> rows
                   + rw::patternDispatchXml( v.ing, v.patternSites, rw::VrRender{ v.singleRoot, v.rootPrefix } ) );
    return 0;
}

// The root counts two lanes added to --impact, as the legend reads them (train 1111i: one argument for both)
struct ImpactRootReadings
{
    bool        contract    = false;   // BODILESS-SEED: impls= on the root (contractseed.h)
    std::size_t radiusTests = 0;       // IMPACT-TEST-TIER: radius_tests= on the root (graph.h radiusTiers)
    bool        anyAsserted = false;   // lane asserted-signal: a shown row carries asserted="1" (callhierarchy.h anyAssertedRowIn)
    rw::ValueRefCut valueCut {};       // VALUE-REF-STOP: cut_at_value_ref= on the root (valuerefs.h valueRefCutBack)
};

inline void emitImpactLegend( const rw::Config& cfg, const rw::IngestResult& ing, const rw::Graph& g, const std::vector<rw::NodeId>& reach,
                              const std::vector<rw::NodeId>& show, const rw::PageWindow& imPage, const rw::PageWindow& imRows, const rw::ImpactReach& imWalk,
                              const rw::ImportTier& imports, const std::vector<rw::NodeId>& seeds, const std::vector<std::uint32_t>& imDepth,
                              const std::vector<char>& imProven, std::size_t imUnprovenDefs, std::size_t imDeclinedCalls, std::size_t imDeclinedIface,
                              const rw::ImpactFileRollup& imFiles, const rw::ReachAttribution& imAttr, const rw::DefTableListing& imListing,
                              const rw::ValueRefRows& imValueRefs, const rw::RankDisclosure& prD, const rw::ImpactDeclinedRows& imDc, const rw::ImpactRing& imRing,
                              const ImpactRootReadings& imRoot )
{
    if( cfg.json )
    {
        return;
    }
    const bool imHasModScope = anyModuleScopeRow( ing, std::span<const rw::NodeId>( show ).subspan( imPage.begin, imPage.end - imPage.begin ) );
    const std::string imAllNext = rw::directRootAllNext( "--impact=", cfg.impactSym, imPage.end < show.size(), show.size() );   // the root's all_next= (impactAllNext)
    rw::emitTo( stdout, "{}{}. {}{}{}{}{}{}{}{}{}{}{}{}{}-->", rw::kImpactLegendOpen, rw::kPageRaiseCapClause,
                 reach.empty() ? std::string()
                               : std::string( rw::impactDepthLegend( cfg.columnar ) )
                                     + rw::impactByTypeColumnarLegend( cfg.columnar && std::any_of( show.begin() + imPage.begin, show.begin() + imPage.end,
                                                                                                [ & ]( rw::NodeId n ) { return n < imWalk.typeOnly.size() && imWalk.typeOnly[ n ] != 0; } ) ),
                 ( std::string( cfg.columnar ? rw::kImpactImportTierColumnarLegend : rw::kImpactImportTierLegend )
                   + rw::importersNextLegend( !imports.next.empty() && !cfg.columnar )
                   + rw::importersRollupLegend( rw::importTierRollupShown( imports ) ) ).c_str(),   // IMPACT-ROLLUP: every dialect carries it
                 ( rw::impactTsImportLegend( imports.importsUnresolved, imports.tsconfigUnread ) + rw::impactNoFileEdgesLegend( imports.noFileEdgeLangs != 0 )
                   + rw::viaNameLegend( std::any_of( show.begin() + imRows.begin, show.begin() + imRows.end,   // IMPACT-POINTER-TAIL: the full <s> rows
                                                     [ & ]( rw::NodeId n ) { return rw::impactRowNameOnly( imProven, n ); } ), true, cfg.columnar )
                   + rw::impactLinkLegendFor( g, seeds, imDepth, show, imRows.begin, imRows.end )
                   + rw::impactAnchorLegendFor( g, seeds, imDepth, show, imRows.begin, imRows.end )
                   + rw::impactptr::pointerRowLegend( imRows.end < imPage.end, !imAllNext.empty() ) ).c_str(),   // the <t> rows past them
                 ( std::string( rw::testedLensLegend( cfg.columnar ) ) + rw::assertedLensLegend( cfg.columnar, imRoot.anyAsserted ) ).c_str(), ( rw::impactTestedPartitionLegend( imRoot.radiusTests, cfg.ignoreTests, !cfg.columnar )   // IMPACT-TEST-TIER
                   + rw::testColumnLegend( cfg.columnar && rw::anyTestRowIn( ing, show, imPage.begin, imPage.end ) ) ).c_str(),   // TIER-FOLLOWUP: the <test> column
                 rw::kTestedLensBlindSpotLegend,
                 ( rw::unprovenDefsVerbLegend( rw::UnprovenDefsVerb::Impact, imUnprovenDefs > 0 ) + rw::implsLegend( imRoot.contract ) ).c_str(),   // BODILESS-SEED: impls=
                 std::string( rw::allNextLegend( imAllNext ) )   // BAND DC: exactly when the root carries all_next=
                   + rw::declinedCallsLegendForRows( imDeclinedCalls > 0, g.gateDeclinedCalls > 0, g.stdMemberDeclinedCalls > 0, !imDc.views.empty() )
                   + rw::declinedSitesLegend( rw::declinedSitesLegendFlags( imDc.views, /*callersForm=*/true, imDc.cut, cfg.columnar ) ),   // ix2-slice: + the <dc> rows, one per counted call
                 rw::declinedIfaceLegend( imDeclinedIface > 0 ),
                 ( std::string( rw::modScopeLegend( imHasModScope ) )
                   + std::string( imFiles.coveredDepth > 0 ? rw::exploratorystop::kCoveredLegend : std::string_view() )   // EXPLORATORY-STOP
                   + rw::impactRollupLegend( !imFiles.rows.empty() && !cfg.columnar, imports.umbrella, rw::impactRollupHedged( imFiles ),
                                             !imports.next.empty() && !cfg.columnar, rw::ImpactRollupTypeClauses{ imFiles.typed, imFiles.typeDefs, imFiles.typeCapped } )
                   + rw::defTableLegend( { .table = imAttr.groups.multi(), .cut = imListing.cut, .sole = imAttr.groups.size() == 1 } )   // IMPACT-SOLE-DEF: the one-group row's clause
                   + rw::untiedDeclLegend( !imAttr.groups.unattributed.empty() )   // BX1 FIX 7: exactly when the table lists one
                   + rw::memberOwnerLegendFor( rw::memberOwnerRows( ing, std::span<const rw::NodeId>( show ).subspan( imPage.begin, imPage.end - imPage.begin ) ) ) ).c_str(),   // QUALNAME-1
                 ( std::string( rw::valueRefsReachLegend( !imValueRefs.rows.empty() ) )
                   + rw::valueRefsDepthLegendFor( imValueRefs )
                   + rw::patternDispatchLegend( !imValueRefs.patternSites.empty() || !imValueRefs.patternWideSites.empty(), true )   // IX-3: exactly when pattern_dispatch=/pattern_too_wide= rides
                   + std::string( rw::slotJoinLegend( imValueRefs.slotCallers, true, imValueRefs.slotCands ) )   // IX-1: exactly when a <vr> row carries via=slot|slot-name
                   + std::string( rw::impactRingLegend( imRing, !cfg.columnar ) )   // HOP1: exactly when reaches_hedged= / <ring> ride
                   + rw::valueRefCutLegend( imRoot.valueCut, rw::exploratorystop::kValueCutImpactReading ) ).c_str(),   // VALUE-REF-STOP
                 rw::graphCountDisclosure( rw::graphGaugeClauses( g ) ).c_str(), rw::renderDisclosure( prD, rw::DiscloseAs::LegendClause ).c_str() );
}

// ── IMPACT-PATH (GRAPH-SCALE flood): `--impact=<path>` ───────────────────────────────────────────────────────────────
// The selector is a symbol, so a path matched nothing and answered found="0" with no hedge — on envoy/registry/registry.h,
// a file 580 files include once true edges exist. When NO symbol matches and the selector names an indexed FILE, the
// answer is that file's import tier: the files that directly include/import it, with the symbol verb's own truncation
// vocabulary (shown_importers=/importers_capped=/importers_next=, and on a cut the importers_tests=/importers_dirs= rollup)
// under selector="file". No call reach: a file is not a symbol (FILE:SYM names one of its symbols). A symbol match always
// wins, so no selector that answered before answers differently. The file is matched by its root-relative path (a
// leading ./ or the root itself stripped), else by a unique path suffix that starts at a '/'. The answer always names the
// file it used (file=), and a suffix match says so (matched="suffix"): a selector naming a deleted or unindexed file that
// another file's path ends with answers for that other file, visibly. Several suffix matches stay a refusal whose near=
// is the first of them by path, with matches= counting them, so the retry pastes and the reader knows it is one of N.
// ImpactPathSelect / impactPathSelect: selectorrecover.h (the --callers / --defs file recovery reads the same rule).
using rw::ImpactPathSelect;
using rw::impactPathSelect;

inline constexpr const char* kImpactPathLegend =
    "<!-- ripwire impact: selector=\"file\": of= names an indexed FILE, not a symbol, so this answer is that file's import tier "
    "alone, with no call reach (of=FILE:SYM gives one of its symbols' blast radius). file=: the indexed file this answer is "
    "for; matched=\"suffix\": of= is not a whole indexed path, and file= is the one indexed file whose path ends with it "
    "(of= may name a deleted or unindexed file: check file= before reading the importers as of='s). ";

inline constexpr const char* kImpactPathNamingLegend =
    "unresolved_naming=: files with an include/import whose target text is a suffix of this path and that resolved to no "
    "indexed file (an include root or build path the index does not know); each may import this file, so importers= may be "
    "a floor. A directive that resolved to another file whose path ends with the same text is not counted. ";

// IMPACT-PATH hedge: the files with an include/import directive whose literal target is a '/'-boundary suffix of FILE's path
// (or the whole path) yet that are NOT in its importer tier and resolved nowhere: no edge of the naming file (`adj`, the
// tier's own deduped adjacency) lands on another file whose path ends with that target. A directive that resolved to a
// same-named file elsewhere (a/util.h vs b/util.h) imports that file, not this one, and is not counted. A count, not a
// claim that they import FILE; it makes importers="0" on a file the code base plainly names (Envoy's
// envoy/registry/registry.h: 580 such files at base) read as unresolved, not unused.
inline bool pathEndsWithSegment( std::string_view rel, std::string_view tgt ) noexcept
{
    return !tgt.empty()
        && ( rel == tgt || ( rel.size() > tgt.size() && rel[ rel.size() - tgt.size() - 1 ] == '/' && rel.substr( rel.size() - tgt.size() ) == tgt ) );
}

inline std::size_t impactPathUnresolvedNaming( const rw::IngestResult& ing, std::uint32_t file, const std::vector<std::uint32_t>& importers,
                                               const rw::FileAdjacency& adj )
{
    const std::string_view       rel = rw::rootRelPath( ing, file );
    std::vector<char>            seen( ing.files.size(), 0 );
    for( const std::uint32_t f : importers ) { if( f < seen.size() ) { seen[f] = 1; } }
    if( file < seen.size() ) { seen[file] = 1; }
    const auto resolvedElsewhere = [ & ]( std::uint32_t from, std::string_view tgt )
    {
        return from < adj.size() && std::any_of( adj[from].begin(), adj[from].end(), [ & ]( std::uint32_t to )
                                                 { return to != file && to < ing.files.size() && pathEndsWithSegment( rw::rootRelPath( ing, to ), tgt ); } );
    };
    std::size_t n = 0;
    for( const auto& inc : ing.includes )
    {
        if( inc.isSymbolic || inc.fileId >= seen.size() || seen[ inc.fileId ] != 0 ) { continue; }
        std::string_view tgt = inc.target;
        while( tgt.size() > 2 && tgt.substr( 0, 2 ) == "./" ) { tgt.remove_prefix( 2 ); }
        if( pathEndsWithSegment( rel, tgt ) && !resolvedElsewhere( inc.fileId, tgt ) ) { seen[ inc.fileId ] = 1; ++n; }
    }
    return n;
}

int emitImpactPathAnswer( const rw::Config& cfg, const rw::IngestResult& ing, const ImpactPathSelect& sel, bool singleRoot, const std::string& rootPrefix,
                          const std::string& rootAttr )
{
    using namespace rw;
    rw::FileAdjacency adj;
    ImportTier t = impactImportTierOfFiles( ing, std::vector<std::uint32_t>{ sel.file }, &adj );
    t.umbrella   = false;   // the importers ARE the answer to a path: listed, not folded to a count
    sizeImportTier( t, cfg.pageLimit, cfg.impactSym, crawlScopeFlags( cfg ) );   // #1202: importers_next= replays the corpus
    const auto             page    = std::span<const std::uint32_t>( t.files ).first( t.shown );
    const auto             lazy    = std::span<const char>( t.lazy ).first( t.shown );
    const std::string      rp      = singleRoot ? rootPrefix : std::string();
    const std::size_t      naming  = impactPathUnresolvedNaming( ing, sel.file, t.files, adj );
    const std::string_view usedRaw = ing.files[ sel.file ];
    const std::string      used( rp.empty() ? usedRaw : rw::sarif::rootRelativeUri( usedRaw, rp ) );
    if( cfg.json )
    {
        rw::emitTo( stdout, "{{\"of\":\"{}\",\"selector\":\"file\",\"file\":\"{}\"{},\"importers\":{},\"shown_importers\":{},\"importers_capped\":{}",
                    jsonStr( cfg.impactSym ).c_str(), jsonStr( used ).c_str(), sel.suffix ? ",\"matched\":\"suffix\"" : "", t.files.size(), t.shown,
                    t.capped ? "true" : "false" );
        if( !t.next.empty() )
        {
            rw::emitTo( stdout, ",\"importers_next\":\"{}\"", jsonStr( t.next ).c_str() );
        }
        rw::emitTo( stdout, "{}{}{}{}{}", importTierRollupJson( t ), rw::countFieldOrEmpty( "unresolved_naming", naming, /*json=*/true ), rw::importsUnresolvedKeyJson( t.importsUnresolved ),
                    rw::countFieldOrEmpty( "tsconfig_unread", std::size_t( t.tsconfigUnread ), /*json=*/true ),
                    t.noFileEdgeLangs != 0 ? ",\"no_file_edges\":\"" + rw::noFileEdgeLangTags( t.noFileEdgeLangs ) + "\"" : std::string() );
        if( singleRoot ) { rw::emitTo( stdout, ",\"root\":\"{}\"", jsonStr( cfg.roots[0] ).c_str() ); }
        rw::emitRaw( stdout, ",\"import_reach\":[" );
        rw::emitImportRowsJson( stdout, ing, page, rp, lazy );
        rw::emitRaw( stdout, "]}\n" );
        return 0;
    }
    // XML (the columnar form has no importer rows, so a path answer, which is only rows, is XML there too, as a refusal is)
    rw::emitTo( stdout, "{}{}{}{}{}{}{}-->", kImpactPathLegend, naming != 0 ? kImpactPathNamingLegend : "", rw::kImpactImportTierLegend, rw::importersNextLegend( !t.next.empty() ),
                rw::importersRollupLegend( rw::importTierRollupShown( t ) ), rw::impactTsImportLegend( t.importsUnresolved, t.tsconfigUnread ),
                rw::impactNoFileEdgesLegend( t.noFileEdgeLangs != 0 ) );
    std::vector<char> esc;
    const std::string ofEsc( escapeXml( cfg.impactSym, esc ) );
    const std::string fileEsc( escapeXml( used, esc ) );
    rw::emitTo( stdout, "<impact of=\"{}\" selector=\"file\" file=\"{}\"{}{}{}{}>", ofEsc.c_str(), fileEsc.c_str(), sel.suffix ? " matched=\"suffix\"" : "",
                t.xmlAttrs.c_str(), rw::countAttrXmlOrEmpty( "unresolved_naming", naming ), rootAttr.c_str() );
    rw::emitImportRowsXml( stdout, ing, page, rp, lazy );
    rw::emitRaw( stdout, "</impact>\n" );
    return 0;
}

// IMPACT-PATH: no symbol matched `--impact=`: a selector naming one indexed file answers with its importers
// (emitImpactPathAnswer); several files ending with it refuse with near= (the first by path) and matches=, and stderr
// names the same retry; anything else is the shared not-found refusal (§B4.2).
inline int impactPathOrRefuse( const rw::Config& cfg, const rw::IngestResult& ing, bool singleRoot, const std::string& rootPrefix,
                               const std::string& rootAttr )
{
    const ImpactPathSelect sel = impactPathSelect( ing, cfg.impactSym );
    if( sel.file != rw::kNoFile )
    {
        return emitImpactPathAnswer( cfg, ing, sel, singleRoot, rootPrefix, rootAttr );
    }
    if( sel.matches > 1 )
    {
        rw::emitTo( stderr, "ripwire: --impact path is ambiguous: {} indexed files end with '{}'; retry with one whole path, e.g. --impact={}\n",
                    sel.matches, cfg.impactSym, sel.firstOfMany );
        rw::NotFoundAnswer answer{ "impact", { { "of", std::string( cfg.impactSym ) } }, {}, rw::NotFoundNear{ sel.firstOfMany, false } };
        answer.nearMatches = sel.matches;
        rw::writeNotFoundAnswer( stdout, answer, cfg.json );
        return 1;
    }
    return refuseNotFoundWithAnswer( ing, cfg, rw::NotFoundAnswer{ "impact", { { "of", std::string( cfg.impactSym ) } }, {},
                                                                   rw::notFoundNear( ing, cfg.impactSym, notFoundGitRoot( ing, cfg ), !cfg.noCache ) },
                                     "ripwire: --impact symbol not found: ", cfg.impactSym, "--impact=" );   // §B4.2
}

// EXPLORATORY-STOP (lookupstop.h impactClause): the proven band runImpact prints as covered_d=, on the XML answer only (both legend
// postures serve the stop page; JSON and columnar answers stay byte-identical to before), and only while the switch is on; 0 prints
// nothing.
inline std::uint32_t impactCoveredDepthShown( const rw::Config& cfg, const rw::ImpactFileRollup& files )
{
    const bool shown = !cfg.json && !cfg.columnar && rw::exploratorystop::exploratoryStopOn( cfg.exploratoryStopSpec );
    return shown ? rw::impactCoveredDepth( files ) : 0;
}

std::optional<int> runImpact( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         imSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  imRootPrefix = imSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  imEsc;
    const std::string  imRootAttr   = imSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], imEsc ) ) + "\"" ) : std::string();

    // --impact=SYM: transitive blast radius — every symbol that (transitively) reaches SYM via calls
    if( !cfg.impactSym.empty() )
    {
        // X9(b): "file:name" disambiguates here too (same rule as --around/--lego/--edit-check). H1: the out-param is the
        // decl→def widening's residue — definitions the walk below never starts from, which reached the reader as a
        // bare reaches="0". The MCP twin reads the same resolver through the same helpers.
        std::size_t               imUnprovenDefs = 0;
        std::vector<NodeId>       imMatches      = resolveAllByNameQualified( ing, cfg.impactSym, &imUnprovenDefs );
        if( imMatches.empty() )
        {
            return impactPathOrRefuse( cfg, ing, imSingleRoot, imRootPrefix, imRootAttr );   // IMPACT-PATH, else §B4.2
        }
        // BODILESS-SEED (contractseed.h): a contract method seeds the walk from its implementors' bodies too (impls= says so)
        const rw::ContractSeeds    imContract = rw::widenContractSeeds( ing, g, std::move( imMatches ) );
        const std::vector<NodeId>& seeds      = imContract.seeds;
        // 0.6.5: the SAME walk, keeping each node's hop depth — the rows' d= and the root's by_depth=.
        // L7 (typeuse.h): a TYPE seed's walk also starts from the symbols that name it; a function's walk is unchanged.
        const rw::TypeUseTier            imType   = rw::typeUseTier( ing, seeds );
        rw::ImpactReach                  imWalk   = rw::impactReachWithTypes( g, seeds, imType );
        std::vector<std::uint32_t>&      imDepth  = imWalk.depth;
        const std::vector<NodeId>&       reach    = imWalk.reach;
        const std::vector<char>&         imProven = imWalk.proven;   // FE-B (D3): the all-proven part of the reach
        const auto [ rank, prIters, prConverged ] = rankGraph( g );
        const rw::RankDisclosure         prD{ prIters, prConverged, true };   // W2-F: the listing is PageRank-ordered within a depth
        std::vector<NodeId>              show  = reach;
        rw::orderImpactRows( ing, show, imDepth, rank );   // ranked BEFORE the page window below cuts: the nearest rows (fewest hops) go first
        const std::vector<std::uint32_t> imByDepth = rw::depthCounts( reach, imDepth );

        // A6 (survey card A6, agent-lsp): tested/untested partition of the blast radius, over the FULL
        // un-windowed reach set (not just the shown page) — the same isTestSymbol-seeded lens --safe-delete's
        // radius_tested=/radius_untested= already name (README:1025), never re-derived.
        const std::vector<char> imTestReach     = rw::testSymbolForwardReach( ing, g );
        // IMPACT-TEST-TIER: the test definitions in the reach are their own tier (graph.h radiusTiers), never untested production.
        const rw::RadiusTiers   imRadius         = rw::radiusTiers( ing, imTestReach, reach );
        // The tier-3 declines that could have reached SYM or a symbol already in the radius: each is a branch
        // reaches= may be missing. One count per call (graph.h declinedCallsNaming), shared with the MCP twin.
        std::vector<NodeId>     imDeclineTargets( reach );
        imDeclineTargets.insert( imDeclineTargets.end(), seeds.begin(), seeds.end() );
        const std::size_t       imDeclinedCalls  = rw::declinedCallsNaming( g, imDeclineTargets );
        const std::size_t       imDeclinedIface  = rw::declinedIfaceCallsNaming( ing, g, imDeclineTargets );   // declines sharing a name with a TS interface signature (by name; not a subset)
        // ── LB-H (r10 §5): the IMPORT tier — every file that directly imports a file defining SYM. ONE
        // measurement (graph.h::impactImportTier) feeds all three dialects AND the MCP twin, so the two
        // surfaces cannot drift. The two reaches stay separate all the way to the bytes: a separate count
        // (importers=), a separate truncation pair (shown_importers=/importers_capped=, pageview.h rule 6)
        // and a separate row tag.
        rw::ImportTier       imports        = rw::impactImportTier( ing, seeds );
        rw::sizeImportTier( imports, cfg.pageLimit, cfg.impactSym, crawlScopeFlags( cfg ) );   // cut-fix C: --limit sizes the tier too (offset= does not move it); #1202

        // The ONE page window this answer emits. It was spelled inline in the ImpactView initialiser below,
        // which left the legend predicate with nothing to read but the whole `show` set — CodeRabbit
        // 4057546113. Hoisted so the rows and the reading that describes them come from one expression.
        const rw::PageWindow imPage = pageWindow( show.size(), effectiveRowCap( cfg.pageLimit, rw::kCallHierarchyRowCap ), cfg.pageOffset );
        // idea #6: the rollup rides only beside a CUT symbol window (graph.h impactFileRollup)
        // fix27: on a multi-definition selector the rows keep the symbol rows' via="name" hedge through the fold
        rw::ImpactTypeFold   imTypeFold;
        rw::ImpactFileRollup imFiles = rw::impactFileRollup( ing, reach, imDepth, cfg.pageLimit, cfg.impactSym,
                                                             imPage.end - imPage.begin < show.size(), seeds.size() > 1 ? imProven : rw::kNoImpactHedge,
                                                             rw::impactTypeFold( imType, imWalk, imTypeFold ), crawlScopeFlags( cfg ) );   // L7: a type impact always rolls up; #1202: files_next=
        // attrib-multidef (defattrib.h): which definition each reached row (and rollup file) is a dependant of, and the table
        // this page lists — the groups its rows and rollup rows name, all of them up to the cap.
        const rw::ReachAttribution imAttr = rw::attributeReachAnswer( ing, g, seeds, reach );
        std::vector<char>          imNamed;
        rw::attachRollupOfDef( imFiles, ing, imAttr, imNamed );
        imFiles.coveredDepth = impactCoveredDepthShown( cfg, imFiles );   // EXPLORATORY-STOP
        for( std::size_t i = imPage.begin; i < imPage.end && imAttr.groups.multi(); ++i )
        {
            imAttr.markNamed( imNamed, show[ i ] );
        }
        const rw::DefTableListing imListing = rw::defTableListing( imAttr.groups, imNamed );
        // Reference-as-value round: SYM's own binding sites, beside the radius they are not in.
        const rw::ValueRefIndex imVri( ing );
        const rw::ValueRefRows  imValueRefs = rw::withPatternRows( rw::valueRefCallerRows( ing, imVri, seeds ), rw::PatternIndex( ing, imVri ), seeds, true );
        // HOP1 (src/backhops.h): the hedged slot ring — one or two slot hops back from SYM, beside reaches=, never in it
        const rw::BackwardHops  imBackHops( ing, g, imVri );
        rw::ImpactRing          imRing      = rw::impactSlotRing( ing, imBackHops, seeds, reach, rw::ImpactRingLens{ &imTestReach, rank } );
        rw::sizeImpactRing( imRing, cfg.pageLimit, imPage.end - imPage.begin, show.size(), cfg.impactSym, crawlScopeFlags( cfg ) );   // hub-fold (c): proven rows keep the --limit page; #1202
        const std::vector<std::uint32_t>& imPatterns = imValueRefs.patternSites;   // IX-3: beside the radius, never in it
        // VALUE-REF-STOP (#1027): the radius stops at of= or a reached function used as a value; the first, nearest (d=, then rank)
        std::vector<NodeId> imCutOrder( seeds.begin(), seeds.end() );
        imCutOrder.insert( imCutOrder.end(), show.begin(), show.end() );
        const rw::ValueRefCut imValueCut     = rw::valueRefCutBack( imVri, imCutOrder );
        const std::string     imValueCutName = rw::valueRefCutName( ing, imValueCut );
        // ix2-slice (IX-4, declinedsites.h): the <dc> rows of exactly the declines declined_calls= counts, cut as --callers cuts;
        // no cand= under any legend (as the MCP twin): --help promises the rows byte-identical across postures (legendcostcheck C)
        const rw::ImpactDeclinedRows imDc = rw::impactDeclinedRows( ing, g, imDeclineTargets, imDeclinedCalls, cfg.pageLimit, cfg.impactSym,
                                                                    std::size_t( effectiveRowCap( cfg.pageLimit, rw::kCallHierarchyRowCap ) ),
                                                                    rw::VrRender{ imSingleRoot, imRootPrefix }, /*candidates=*/false, cfg.columnar,
                                                                    crawlScopeFlags( cfg ) );   // #1202: dc_next= replays the corpus
        // IM1 (declinedsites.h): within a path tier, the importers this answer has other evidence for go first — then the page
        rw::orderImportersByEvidence( ing, imports, rw::impactEvidenceFiles( ing, g, reach, imDc, imValueRefs ) );
        const auto           importPage     = std::span<const std::uint32_t>( imports.files ).first( imports.shown );
        const auto           importLazyPage = std::span<const char>( imports.lazy ).first( imports.shown );

        // IMPACT-POINTER-TAIL (impactptrswitch.h): the rows of the window printed as full <s> rows; past them, one <t> row per file
        const rw::PageWindow imRows{ imPage.begin, rw::impactptr::fullRowsEnd( imPage.begin, imPage.end, show.size(), cfg.pageLimit,
                                                                               cfg.pageOffset, !cfg.json && !cfg.columnar ) };
        emitImpactLegend( cfg, ing, g, reach, show, imPage, imRows, imWalk, imports, seeds, imDepth, imProven, imUnprovenDefs,
                          imDeclinedCalls, imDeclinedIface, imFiles, imAttr, imListing, imValueRefs, prD, imDc, imRing,
                          ImpactRootReadings{ .contract = imContract.contracts > 0, .radiusTests = imRadius.tests,
                                              .anyAsserted = rw::anyAssertedRowIn( ing, imTestReach, show, imRows.begin, imRows.end ),
                                              .valueCut = imValueCut } );
        // P2.1 + §P8 G1: the rank-ordered listing's 40 is a DEFAULT now, not a ceiling — see the §P10.3 note
        // above runImpact; pageDisclosure emits the ` shown= capped=` bytes this verb used to hand-roll
        // (src/pageview.h, THE TRUNCATION VOCABULARY, rules 1-3). LB-G: the same NAMED constant
        // --callers/--callees use, so the family's default lives in one place instead of three literals.
        const std::string imScopeFlags = crawlScopeFlags( cfg );   // rows_next= replays the crawl scope (CodeRabbit #1009 #6)
        const ImpactView view{ ing, cfg.impactSym, seeds.size(), imUnprovenDefs, reach.size(), show,
                               imPage,   // the same window the legend predicate above reads — one expression, not two
                               imports, importPage, importLazyPage, prD, imSingleRoot, imRootPrefix, imRootAttr,
                               imSingleRoot ? cfg.roots[0] : std::string_view(), cfg.pageLimit, cfg.pageOffset,
                               &imTestReach, imRadius, cfg.ignoreTests, imDeclinedCalls, imDeclinedIface, g, imDepth, imByDepth, imValueRefs,
                               imProven, imFiles, imAttr, imListing, imWalk.typeOnly, seeds, imDc, imPatterns, &imRing, imContract.contracts, imContract.impls,
                               imRows.end,     // IMPACT-POINTER-TAIL: the full rows' end, computed once above
                               imValueCut, imValueCutName,   // VALUE-REF-STOP
                               imScopeFlags,
                               crawlScopeIsLossy( cfg ) };   // #1202: an --exclude the next= scrub rewrites

        if( cfg.columnar ) { return emitImpactColumnar( view ); }
        if( cfg.json     ) { return emitImpactJson( view ); }
        return emitImpactXml( view );
    }
    return std::nullopt;
}

// §A8.4: collapseMentionsToFileRows moved to src/mention.h — the MCP `mentions` verb shares it now
// (the same section-vs-file overcount lived there; two collapses would be the §A4c clone class).

std::optional<int> runMentions( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         mnSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  mnRootPrefix = mnSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();

    // --mentions=SYM: which DOCS (markdown plans/designs) name this code symbol in a `backtick` — the doc↔code
    // link (the reverse of "what code a doc touches"). From g.mentions, built OUT of the call graph so a doc
    // mentioning a symbol never inflated its PageRank/blast-radius. Rows now collapse to one per FILE (see
    // collapseMentionsToFileRows, above): mentions= is that file's own section-mention count, l= its first
    // (lowest-line) mention; the root's docs= names the row count (distinct files), sections= the old
    // pre-collapse tally, so nothing measured is lost, just renamed honestly.
    if( !cfg.mentionsSym.empty() )
    {
        // §B11.1 — the --owners twin, same defect, same fix: the shared file:name grammar and the shared
        // refusal that names which half is at fault. A qualified spelling now NARROWS the mention scan to the
        // definitions in that file instead of being refused as an unknown symbol.
        // H1: the out-param is the decl→def widening's residue. graph.h stores a doc edge on a BODY, never on a
        // declaration, so a file:name selector whose definitions were dropped kept only edge-less declarations and
        // answered a bare docs="0" about the docs that name the definitions it never read.
        std::size_t               mnUnprovenDefs = 0;
        const std::vector<NodeId> defs           = resolveAllByNameQualified( ing, cfg.mentionsSym, &mnUnprovenDefs );
        if( defs.empty() )
        {
            rw::emitTo( stderr, "{}\n", selectorNotFoundMessage( ing, "ripwire: --mentions symbol not found: ",
                                                                   cfg.mentionsSym, "--mentions=" ).c_str() );
            return 1;
        }
        std::vector<NodeId> docs;
        for( NodeId d : defs )
        {
            if( d < g.mentions.size() )
            {
                for( NodeId dn : g.mentions[d] )
                {
                    docs.push_back( dn );
                }
            }
        }
        rw::sortutil::sortUnique( docs );
        const std::size_t           sectionCount = docs.size();
        std::vector<MentionFileRow> fileRows     = collapseMentionsToFileRows( ing, docs );
        const UnbacktickedDocs      unbackticked = unbacktickedDocsFor( ing, defs, fileRows, mnSingleRoot );

        std::vector<char> esc;
        const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
        rw::emitTo( stdout, "<!-- ripwire mentions: markdown FILES that name this symbol in a `backtick` (doc<->code; NOT a call edge). "
                     "docs= is the row count (distinct files); sections= counts the underlying markdown-section mentions "
                     "before file-collapse (docs <= sections). Each row's mentions= is its own section-mention count. {}"
                     "An @FILE:LINE seed rebinds to the innermost definition enclosing that line — sym= names it, of= echoes the seed as typed. "
                     "No line locator: the doc edge is stored at file granularity — a fabricated always-1 l= was removed; absent beats fake -->{}",
                     rw::unprovenDefsVerbLegend( rw::UnprovenDefsVerb::Mentions, mnUnprovenDefs > 0 ).c_str(),   // H1: exactly when the root carries unproven_defs=
                     rw::rootRelPathsLegend( mnSingleRoot ) );
        rw::emitRaw( stdout, unbackticked.legend.c_str() );
        // §P15/§P16: fileRows is deterministic (file path order) and printed unconditionally, no historic
        // display cap — pageWindow directly on cfg.pageLimit/cfg.pageOffset, discloseCap=false so the
        // un-paginated tag stays byte-identical.
        const PageWindow  mentionsPw = pageWindow( fileRows.size(), cfg.pageLimit, cfg.pageOffset );
        char              mentionsAb[ kPageDisclosureCap ];
        const std::string mnRootAttr = mnSingleRoot ? ( " root=\"" + ex( cfg.roots[0] ) + "\"" ) : std::string();
        // @-seed rebind disclosure: the resolver's @-tier returned the seed's ONE enclosing definition,
        // so defs[0] IS the rebound target — sym= names it while of= keeps echoing the seed as typed.
        const std::string mnSymAttr  = ( !cfg.mentionsSym.empty() && cfg.mentionsSym.front() == '@' )
                                     ? " sym=\"" + ex( ing.symbols[ defs[0] ].name ) + "\""
                                     : std::string();
        rw::emitTo( stdout, "<mentions of=\"{}\"{} defs=\"{}\" docs=\"{}\" sections=\"{}\"{}{}{}{}>", ex( cfg.mentionsSym ).c_str(), mnSymAttr.c_str(), defs.size(),
                     fileRows.size(), sectionCount, unbackticked.attr.c_str(),
                     rw::unprovenDefsAttrXml( mnUnprovenDefs ).c_str(),   // H1: beside the zero counts it qualifies; absent at zero
                     pageDisclosure( mentionsAb, sizeof( mentionsAb ), mentionsPw.end - mentionsPw.begin, fileRows.size(), mentionsPw.end,
                                     cfg.pageLimit, cfg.pageOffset, false ),
                     mnRootAttr.c_str() );
        for( std::size_t rowIndex = mentionsPw.begin; rowIndex < mentionsPw.end; ++rowIndex )
        {
            const MentionFileRow&  row = fileRows[ rowIndex ];
            const std::string_view rp  = mnSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ row.fileId ], mnRootPrefix ) : std::string_view( ing.files[ row.fileId ] );
            rw::emitTo( stdout, "<doc p=\"{}\" mentions=\"{}\"/>", ex( rp ).c_str(), row.mentions );
        }
        rw::emitTo( stdout, "</mentions>" );
        return 0;
    }
    return std::nullopt;
}

// D5 (arm A4) — the refusal pair to lsp.h's workspace/symbol notice: ONE sentence, both lanes, rendered
// from the parser's own vocabulary. True = the caller must return 1; the message was already written.
// Extracted because runAround was ALREADY over the complexity bar before D touched it — the gate told me
// so, and growing an over-bar function is how bars stop meaning anything.
// The literal-first check reads the NAME the resolver reads: an @FILE:LINE seed carries no language tail (`@src/user@corp.cpp:12`
// is a path), and in `data.json:user@corp` the indexed name `user@corp` is what must exist, not the whole selector.
inline bool refuseUnknownLangTail( const rw::IngestResult& ing, std::string_view spec, std::string_view verb )
{
    if( !spec.empty() && spec.front() == '@' )
    {
        return false;
    }
    std::string_view file, name;
    rw::splitQualifiedSpec( spec, file, name );
    const rw::NameSuffixSplit as = rw::nameSuffixSplit( name );
    if( !( as.badTag && rw::suffixActsAsSelector( ing, name, as ) ) )
    {
        return false;
    }
    rw::emitTo( stderr, "ripwire: {}: unknown language after @ in '{}'; nothing answers. known languages (tags): {}\n",
                std::string( verb ), std::string( spec ), rw::knownLangTags() );
    return true;
}

// D4 (arms A1/A5/A6) — the anchor's disclosure pair: the root-row attributes (via the seed annotation) plus
// the stderr sentence when the STATED language holds nothing and foreign rows answer anyway. rc is never
// touched by the fallback: disclosure, not refusal. The adopted rule's second half (#440 review): presence
// must MEAN something — an inferred corpus majority that fronts nothing and ties nothing decided nothing,
// so it says nothing; when its tie-break really did move the front, the root carries the disagree-here
// step (next=--defs=NAME: the verb that lists every definition and the spellings that pick one).
inline void aroundAnchorDisclosure( const rw::LangAnchor& arAnchor, rw::MapAnnotations::SeedDisclosure& seedAnn )
{
    const bool decides = arAnchor.active()
        && ( arAnchor.origin == rw::AnchorOrigin::Explicit || arAnchor.frontMoved || arAnchor.fellBack );   // a typed @lang always shows; a file
    // lane, an @FILE:LINE seed and the majority show only when they changed which definition leads (LAND-440 Stage 0: file:name grew 1.4 KB)
    seedAnn.reflang       = decides ? rw::langTag( arAnchor.lang ) : nullptr;
    seedAnn.reflangOrigin = decides ? rw::anchorOriginName( arAnchor.origin ) : nullptr;
    if( arAnchor.tieBroke && arAnchor.origin == rw::AnchorOrigin::Corpus && !seedAnn.of.empty() )
    {
        seedAnn.nextDefs = seedAnn.of;
    }
    if( arAnchor.fellBack )
    {
        rw::emitTo( stderr, "ripwire: --around: the matching language holds no definition; {} in others, answering from the other languages\n", arAnchor.others );
    }
}

std::optional<int> runAround( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    const std::vector<std::uint32_t>* fanInPtr     = d.fanInPtr;
    const std::vector<std::uint32_t>* cboPtr       = d.cboPtr;
    const std::vector<std::uint8_t>*  testedPtr    = d.testedPtr;
    const std::vector<std::uint32_t>* lcom4Ptr     = d.lcom4Ptr;
    const std::vector<std::uint32_t>* ampPtr       = d.ampPtr;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses.
    const bool             aroundSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string_view aroundRootArg    = aroundSingleRoot ? cfg.roots[0] : std::string_view();

    // --around=SYMBOL: emit a focused ego-graph pack (bounded k-hop neighbourhood) instead of the
    // whole-repo map — "give me the context centered on THIS symbol".
    if( !cfg.around.empty() )
    {
        // H1: the out-param is the decl→def widening's residue — definitions a file:name seed found and could not tie to the
        // file it named, so the ego walk below never starts from them. Unreported, a drop reached the reader as the
        // declaration's own row standing for the whole neighbourhood.
        std::size_t  arUnprovenDefs = 0;
        if( refuseUnknownLangTail( ing, cfg.around, "--around" ) )
        {
            return 1;   // A4: a bad @lang tail named no language — the vocabulary went to stderr with the refusal
        }
        rw::LangAnchor arAnchor;   // D4: which language the answer anchored to, and whether the stated one came up empty
        const NodeId focus          = resolveFocus( ing, cfg.around, &arUnprovenDefs, &arAnchor );
        if( focus == kNoNode )
        {
            // NOTFOUND-EXTERNAL item 3: the not-found answer on stdout too (it printed 0 bytes), beside the same §B4.2 refusal
            return refuseNotFoundWithAnswer( ing, cfg, rw::NotFoundAnswer{ "around", { { "of", std::string( cfg.around ) } }, {},
                                                                           rw::notFoundNear( ing, cfg.around, notFoundGitRoot( ing, cfg ), !cfg.noCache ) },
                                             "ripwire: --around symbol not found: ", cfg.around, "--around=" );
        }
        const EgoGraph eg = egoGraph( g, focus, cfg.aroundDepth, cfg.aroundFanout );
        std::vector<float> rank( ing.symbols.size(), 0.f );
        for( std::size_t i = 0; i < eg.nodes.size(); ++i )
        {
            rank[ eg.nodes[i] ] = 1.0f / ( 1.0f + float( eg.hopDist[i] ) );   // focus + closest neighbours lead
        }
        // §F1 — the two sibling blocks --around appends after its map, RENDERED AND CHARGED before the map's
        // header states est_tokens. They were emitted straight to stdout afterwards, so this verb reported the
        // map only: MEASURED on src/, `--around=Config` = 804 B at est_tokens="262" (3.07 B/tok, outside the
        // 2.36-2.59 markup band) because a 157-byte <compose> block rode in free. Same funnel as the default
        // map's four sections and the --for lens's two, at the same rates.
        //
        // S5-E HAS-A: compose view for the ego-graph neighbourhood.
        // B6.3: HTTP-route cross-service view for the same neighbourhood.
        rw::ChargedSection aroundCompose, aroundRoutes;
        if( !g.composeEdges.empty() )
        {
            aroundCompose = rw::chargeSection( [ & ]( std::FILE* f ) { packCompose( f, ing, g.composeEdges, eg.nodes ); },
                                                rw::kBytesPerTokenDefault );
        }
        if( !g.routeEdges.empty() )
        {
            aroundRoutes = rw::chargeSection( [ & ]( std::FILE* f ) { packRoutes( f, ing, g.routeEdges, eg.nodes ); },
                                               rw::kBytesPerTokenDefault );
        }

        // §B4b — G4: serialize() owns <r>…</r> and CLOSES it, so these two sibling blocks were a SECOND
        // top-level element (`--around=buildRecall` tailed `…</r><compose>…</compose>`, xmllint rejected it,
        // ripwire exited 0). See rw::aroundNeedsCtxWrap above for the full finding and the wrapper rule.
        // Trap #8 ("a disclosure has BYTES"): the 11 wrapper bytes are charged at the markup rate, like the
        // sections they enclose.
        const rw::CtxWrap wrap = rw::ctxWrapFor( aroundCompose, !g.composeEdges.empty(),
                                                   aroundRoutes,  !g.routeEdges.empty() );

        if( wrap.isNeeded )
        {
            std::fputs( "<ctx>", stdout );
        }

        // M20: --around renders through the shared map serializer, so its root used to be the PLAIN map
        // root — no of=, no depth=, no fanout=. The seed and the two bounds that decide what the
        // neighbourhood contains now ride on it (serialize.h::MapAnnotations::SeedDisclosure).
        // C2 (harvest B): the last two are which bound CUT — only the walk knows, so they ride out of EgoGraph.
        rw::MapAnnotations aroundAnn;
        aroundAnn.seed = { ing.symbols[ focus ].name, cfg.aroundDepth, cfg.aroundFanout, definitionCountOfName( ing, focus ), eg.fanoutCut, eg.depthTruncated };
        aroundAnn.seed.unprovenDefs = arUnprovenDefs;   // H1: unproven_defs= beside defs= on the root, its clause in the map legend
        aroundAnchorDisclosure( arAnchor, aroundAnn.seed );   // D4: reflang= / reflang-origin= on the root + the A5 stderr sentence, in one call
        aroundAnn.declineBreakdownUnstated = true;            // byte-identity with the pre-Graph& call (see MapAnnotations)

        serialize( stdout, ing, g, rank, int( eg.nodes.size() ), cfg.mostImportantLast, cfg.metrics, fanInPtr, /*stable=*/false, cboPtr, testedPtr, lcom4Ptr, ampPtr, /*autoOrder=*/false, aroundCompose.tokens + aroundRoutes.tokens + wrap.tokens, aroundAnn, /*statsFirstScreen=*/false, aroundRootArg );

        if( !g.composeEdges.empty() )
        {
            rw::emitChargedSection( stdout, aroundCompose, [ & ]{ packCompose( stdout, ing, g.composeEdges, eg.nodes ); } );
        }
        if( !g.routeEdges.empty() )
        {
            rw::emitChargedSection( stdout, aroundRoutes, [ & ]{ packRoutes( stdout, ing, g.routeEdges, eg.nodes ); } );
        }

        if( wrap.isNeeded )
        {
            std::fputs( "</ctx>", stdout );
        }
        return 0;
    }
    return std::nullopt;
}

}   // namespace — verbs_navigate.h section of main.cpp
