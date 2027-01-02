#pragma once
#if !defined( RIPWIRE_MAIN_TU )
#error "verbs_report.h is a SECTION of src/main.cpp's translation unit - include it only from main.cpp (see the verb-family split note there)"
#endif

#include "infra/firedlist.h"   // firedList — healthWhyList's why=, shared with likely.h
#include "rankcorr.h"   // R14/Q1: --hotspots sibling ranks and Spearman rho
#include "infra/emit.h" // rw::emitTo / rw::formatTo — THE emitter and its buffer-shaped sibling
#include "clonecochange.h"   // mineCloneCoChange — --clones' cochange= column
#include "infra/strkern.h"   // strkern::asciiLower / lowerAsciiCopy — the house A-Z fold (one place per feature family)
#include <format>            // arch-honest: the present-only <metrics> attributes and the --report clause
#include <functional>        // std::function — emitHotspotSiblingHeads' path renderer
#include <optional>
#include <span>
#include <string_view>       // the %.*s (precision, pointer) pair collapses to one view

// verbs_report.h — the report family, moved VERBATIM from main.cpp in the 2026-08-29 split:
// computeDirModules, the community-presentation cluster (kAccessorNames/isAccessorName, AnchorKey,
// CommunityPresentation, the rank-mass helpers, communityVerbSuffix, communityPresentation,
// IsolateStats/isolateStats), runArchViews (--arch/--deps/--metrics/--seams and friends), the clones/
// hotspot/co-change emitters + runMaintenanceViews, the --skipped health report (runSkipped and its
// row writers), runLayout, runFieldAffinity, the communities/zoom/structure block
// (emitCommunitiesReport, emitCommunityDrill, runZoom, orderFilesByBestSymbolRank, runStructureText).
// Same contract as every verbs_*.h: reopens main.cpp's unnamed namespace — one TU, one unnamed
// namespace, internal linkage unchanged, zero new API surface — under the RIPWIRE_MAIN_TU guard.

namespace
{

// module = a symbol's immediate parent DIRECTORY (the real subsystem: canyon/, steer/, …). Fills
// symDir[symbolId] = module id and dirName[id] = directory path. Shared by --seams and --mermaid —
// one-level Louvain is too fine to be a "module"; the directory is the meaningful boundary.
// R-E (2026-08-17 harvest): rootPrefix empty ⇒ dirName[] keeps the ing.files[] directory spelling unchanged
// (multi-root, or no single root to strip) — relativizing at the point the directory string is FIRST
// derived, same reasoning as communityPresentation() above, so both --seams and --mermaid inherit the fix.
void computeDirModules( const rw::IngestResult& ing, std::vector<std::uint32_t>& symDir, std::vector<std::string>& dirName,
                        std::string_view rootPrefix = {} )
{
    rw::HashMap<std::string, std::uint32_t> dirId;
    const auto idOf = [ & ]( std::string_view d ) -> std::uint32_t
    {
        const auto it = dirId.find( std::string( d ) );
        if( it != dirId.end() )
        {
            return it->second;
        }
        const std::uint32_t id = std::uint32_t( dirName.size() );
        dirId.emplace( std::string( d ), id );  dirName.emplace_back( d );
        return id;
    };
    symDir.assign( ing.symbols.size(), 0 );
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        std::string_view  rawP = ing.files[ ing.symbols[i].fileId ];
        std::string_view  p    = rootPrefix.empty() ? rawP : rw::sarif::rootRelativeUri( rawP, rootPrefix );
        const std::size_t sl = p.rfind( '/' );
        symDir[i] = idOf( sl == std::string_view::npos ? std::string_view( "." ) : p.substr( 0, sl ) );
    }
}

// Each module's directory as --arch prints it: relative to the crawl root (rootPrefix empty ⇒ the stored spelling, the
// multi-root case, untouched). rootRelativeUri strips the prefix only from a path that runs on PAST it, so the root's own
// directory comes back whole and is spelled "." here: the directory every other path= is relative to, and the spelling
// `ripwire .` always gave it. Applied once, after computeModuleMetrics sorted the rows by their stored path, so the order
// the rows print in does not move.
void relativizeModulePaths( std::vector<rw::ModuleMetric>& mods, std::string_view rootPrefix )
{
    if( rootPrefix.empty() )
    {
        return;
    }
    const std::string_view rootItself = rw::sarif::rootRelativeUri( rootPrefix, {} );
    for( rw::ModuleMetric& mm : mods )
    {
        const std::string_view rel = rw::sarif::rootRelativeUri( mm.path, rootPrefix );
        mm.path = std::string( rel == rootItself ? std::string_view( "." ) : rel );   // a temporary first: rel views mm.path
    }
}

// The <metrics> block of --arch (every exit path of runArchViews). propCost is empty when no measured file stands behind it, and
// masked is the count of no-edge files left out of its denominator (arch-honest).
void emitArchMetrics( const std::vector<rw::ModuleMetric>& mods, std::optional<double> propCost, std::size_t masked, std::vector<char>& ae )
{
    // zone summary: pure counts over `mods` (already deterministic: sorted by path, computed once
    // above) — a one-line at-a-glance rollup next to the per-module detail. Zone itself is FOLKLORE
    // (Martin main-sequence heuristic, no independent outcome-based validation — see the EVIDENCE
    // NOTE above computeModuleMetrics in arch.h); the legend (graphlegend.h archMetricsLegend, and the compact rows in
    // compactlegend.h) carries that "heuristic, not proof" caveat. It rode every answer as a note= ATTRIBUTE until 2026-11-17:
    // 574 B of definitions repeated as data in each one, 764 B with the zone_unknown clause.
    // §P6.5: zone="n/a" (arch.h: totalTypes==0, cannot carry an abstractness score) is counted
    // separately, never folded into zone_pain/zone_useless — typed_modules is the honest
    // denominator for those two counts (modules= stays the raw total, facts unchanged on <m> rows).
    // §A10.8: zone_ok was computed (arch.h's default zone, "ok" — outside both the pain and
    // useless corners) but never emitted, so the header's own bucket sum fell 13 short of modules=
    // on the real repo with no attribute admitting the gap. zone_pain + zone_useless + zone_ok +
    // zone_na now partitions modules= exactly — every module lands in exactly one bucket.
    // arch-honest: zone="unknown" (ModuleMetric::couplingUnknown) is its own bucket, and joins the partition only when it is non-empty.
    std::uint32_t zonePain = 0, zoneUseless = 0, zoneNa = 0, zoneOk = 0, zoneUnknown = 0, typedModules = 0;
    for( const rw::ModuleMetric& mm : mods )
    {
        typedModules += mm.totalTypes > 0 ? 1 : 0;
        if( mm.couplingUnknown )
        {
            ++zoneUnknown;
        }
        else if( mm.zone == std::string_view( "pain" ) )
        {
            ++zonePain;
        }
        else if( mm.zone == std::string_view( "useless" ) )
        {
            ++zoneUseless;
        }
        else if( mm.zone == std::string_view( "n/a" ) )
        {
            ++zoneNa;
        }
        else if( mm.zone == std::string_view( "ok" ) )
        {
            ++zoneOk;
        }
    }
    // Present-only: zone_unknown= rides beside its legend clause; propagation_cost is empty when no measured file is left (its 1/N would
    // read as a measurement of files no edge was ever seen in); masked_files= says how many no-edge files its denominator left out.
    const std::string unknownAttr = zoneUnknown != 0 ? std::format( " zone_unknown=\"{}\"", zoneUnknown ) : std::string();
    const std::string propAttr    = ( propCost ? std::format( " propagation_cost=\"{:.3f}\"", *propCost ) : std::string() ) + rw::countAttrXmlOrEmpty( "masked_files", masked );
    rw::emitTo( stdout, "<metrics modules=\"{}\" typed_modules=\"{}\" zone_pain=\"{}\" zone_useless=\"{}\" zone_ok=\"{}\" zone_na=\"{}\"{}{}>",
                 mods.size(), typedModules, zonePain, zoneUseless, zoneOk, zoneNa, unknownAttr, propAttr );
    for( const rw::ModuleMetric& mm : mods )
    {
        const std::string ep = std::string( rw::escapeXml( mm.path, ae ) );
        const std::string noEdgeAttr = mm.noFileEdgeLangs != 0 ? " no_file_edges=\"" + rw::noFileEdgeLangTags( mm.noFileEdgeLangs ) + "\"" : std::string();
        if( mm.couplingUnknown )   // arch-honest: an absent number is the honest spelling of unknown; types=/abstract=/A= need no edge
        {
            if( mm.isolated )
            {
                rw::emitTo( stdout, "<m path=\"{}\" types=\"{}\" abstract=\"{}\" A=\"{:.2f}\" zone=\"{}\"{}/>",
                             ep.c_str(), mm.totalTypes, mm.abstractTypes, mm.abstractness, mm.zone, noEdgeAttr );
            }
            else   // an edge was observed: ca/ce are floors; I/D/leaf/reachable would read them as exact
            {
                rw::emitTo( stdout, "<m path=\"{}\" ca=\"{}\" ce=\"{}\" types=\"{}\" abstract=\"{}\" A=\"{:.2f}\" zone=\"{}\"{}/>",
                             ep.c_str(), mm.ca, mm.ce, mm.totalTypes, mm.abstractTypes, mm.abstractness, mm.zone, noEdgeAttr );
            }
            continue;
        }
        rw::emitTo( stdout, "<m path=\"{}\" ca=\"{}\" ce=\"{}\" types=\"{}\" abstract=\"{}\" I=\"{:.2f}\" A=\"{:.2f}\" D=\"{:.2f}\" zone=\"{}\" reachable=\"{}\"{}{}{}/>",
                     ep.c_str(), mm.ca, mm.ce, mm.totalTypes, mm.abstractTypes,
                     mm.instability, mm.abstractness, mm.distance, mm.zone, mm.reachable ? 1 : 0,
                     mm.isolated ? " isolated=\"1\"" : "", mm.isLeaf ? " leaf=\"1\"" : "", noEdgeAttr );
    }
    rw::emitTo( stdout, "</metrics>" );
}

// --report "## God files": the files a change ripples through most (afferent = files that include/import/source
// each one). A file in serialize.h's testLayerGroup — built-in TEST layer by dir name (test/, tests/, bench/) AND
// every dependent a test path (isTestPath), both by path — is a test helper (e.g. the shell library every gate
// `source`s); ranking it above src/ headers named a test helper as the codebase's god file. Such files are counted
// on one layer=test line under the list, never dropped; the header's "of M" counts the ranked files. A test-dir
// file with any production dependent stays ranked. With no depended-on test-layer file the section is
// byte-identical to the single ranking it replaces. Language-neutral: the split is by path layer, not by the
// directive (#include, import, require, source) that made the edge.
void emitReportGodFiles( const rw::IngestResult& ing, const std::vector<std::uint32_t>& afferent,
                         const std::vector<std::uint8_t>& testGroup, bool singleRoot, std::string_view rootPrefix )
{
    EXPECTS( afferent.size() == ing.files.size(), "afferent is indexed by file id" );
    EXPECTS( testGroup.size() == ing.files.size(), "testGroup is indexed by file id" );
    std::vector<std::uint32_t> ranked, testLayer;
    for( std::uint32_t f = 0; f < std::uint32_t( afferent.size() ); ++f )
    {
        if( afferent[f] == 0 )
        {
            continue;
        }
        ( testGroup[f] ? testLayer : ranked ).push_back( f );
    }
    const auto byAfferent = [ & ]( std::uint32_t a, std::uint32_t b ) { return afferent[a] != afferent[b] ? afferent[a] > afferent[b] : a < b; };
    std::sort( ranked.begin(), ranked.end(), byAfferent );
    std::sort( testLayer.begin(), testLayer.end(), byAfferent );
    const auto relPath = [ & ]( std::uint32_t f ) -> std::string_view
    {
        return singleRoot ? rw::sarif::rootRelativeUri( ing.files[f], rootPrefix ) : std::string_view( ing.files[f] );
    };
    const std::size_t shown = std::min<std::size_t>( ranked.size(), 10 );
    rw::emitTo( stdout, "\n## God files (most depended-on; showing {} of {})\n", shown, ranked.size() );
    for( std::size_t i = 0; i < shown; ++i )
    {
        rw::emitTo( stdout, "- `{}` — {} dependents\n", rw::mdInlineSafe( relPath( ranked[i] ) ), afferent[ranked[i]] );
    }
    if( ranked.empty() )
    {
        rw::emitTo( stdout, "{}", testLayer.empty() ? "- (no include/import edges captured)\n" : "- (none outside layer=test)\n" );
    }
    if( !testLayer.empty() )
    {
        rw::emitTo( stdout, "- layer=test: {} more depended-on files under a test directory whose dependents are all test paths, by path, not ranked above; top `{}` — {} dependents\n",
                     testLayer.size(), rw::mdInlineSafe( relPath( testLayer[0] ) ), afferent[testLayer[0]] );
    }
}

// §P6.2: a community label anchored to a trivial accessor ("push_back@svector.h", "empty@notes.h" — the
// real-repo instances that motivated this) tells a reader nothing about a multi-member module. These names
// are called from everywhere by construction (every container user calls push_back/empty/size), so they
// tend to WIN the highest-PageRank/highest-fan-in race despite carrying no semantic content. Table mirrored
// by hand in test/communitylabelcheck.sh (the gate has no way to import a constexpr table from the binary).
constexpr std::array<std::string_view, 31> kAccessorNames = {
    "empty", "size", "begin", "end", "cbegin", "cend", "push_back", "pop_back", "emplace_back",
    "data", "get", "set", "front", "back", "clear", "reserve", "resize", "at", "count", "length",
    "c_str", "insert", "erase", "find", "top", "push", "pop", "key", "value", "first", "second",
};

bool isAccessorName( std::string_view name ) noexcept
{
    for( std::string_view accessor : kAccessorNames )
    {
        if( name == accessor )
        {
            return true;
        }
    }
    // getX / setX getter-setter convention (name[3] uppercase, e.g. "getIndex", "setFlag").
    if( name.size() > 3 && ( name.rfind( "get", 0 ) == 0 || name.rfind( "set", 0 ) == 0 ) )
    {
        return rw::strkern::isAsciiUpper( name[3] );
    }
    return false;
}

// A community-label anchor's sort key: ASCENDING on (isAccessor, invFanIn, invRank, nodeId), so plain
// operator< on this struct directly implements "prefer non-accessor, then highest fan-in, then highest
// PageRank, then lowest nodeId" without a hand-written comparison chain — that shape already exists as
// notes.h's noteLess() total order, and quality-delta's clone detector (correctly) flags a second one.
// invFanIn/invRank carry the DESCENDING fields inverted so the whole key stays a single ascending tuple.
struct AnchorKey
{
    bool          isAccessor;
    std::uint32_t invFanIn;
    float         invRank;
    rw::NodeId   nodeId;

    bool operator<( const AnchorKey& other ) const noexcept
    {
        return std::tie( isAccessor, invFanIn, invRank, nodeId ) < std::tie( other.isAccessor, other.invFanIn, other.invRank, other.nodeId );
    }
};

// A Louvain community id is an implementation detail, and a dominant directory alone is not unique when
// one directory contains multiple cohesive call clusters. Give every community a deterministic semantic
// label anchored to its highest-fan-in NON-ACCESSOR symbol (falling back to the highest-ranked symbol only
// when every member is an accessor) and exact source location. sigStartByte is a source anchor, not an
// opaque community-id suffix; it disambiguates overloads or generated definitions on the same line.
struct CommunityPresentation
{
    std::vector<std::string> directory;
    std::vector<std::string> label;
};

// community id → its member symbol ids. N=2 is FREE (rw::svector<NodeId,1> and <NodeId,2> are both 16 B,
// against a std::vector's 24) and covers 92.9%/95.5% of communities across the two census corpora: a
// Louvain partition of a call graph is mostly singletons — 88.1%/92.7% of communities hold exactly ONE
// symbol — so nearly every list here was a one-element heap block. 5 990 of them on this tree, 31 369 on
// the validation corpus, rebuilt by each of the four verbs below.
using CommunityMembers = std::vector<rw::SmallVec<rw::NodeId, 2>>;

// V6 (graphrag-transfer): the ordering key for --communities/--zoom module rows. The pre-fix ordering was
// raw member count alone, which lets a large PERIPHERAL leaf cluster (many members, each individually
// low-ranked) outrank a small LOAD-BEARING hub cluster (few members, each highly ranked) — confirmed live
// on ripwire's own tree, where the 572-member `min@infra/fastmath.h` cluster (mostly unrelated call-site
// name collisions) sorts first by size alone. Mass sums the already-computed PageRank vector over a
// community's members instead of merely counting them; member count remains the deterministic SECONDARY
// tie-break (mirroring the pre-fix primary), then community id — see every call site below.
float communityRankMass( const rw::SmallVec<rw::NodeId, 2>& communityMembers, const std::vector<float>& rank ) noexcept
{
    return std::accumulate( communityMembers.begin(), communityMembers.end(), 0.0f,
                            [ & ]( float acc, rw::NodeId nodeId ) { return acc + rank[nodeId]; } );
}

// V6: the shared (rank-mass desc, size desc, id asc) tie-break every module-ordering sort below uses —
// --communities' flat `order`/`ord` and --zoom's per-level `topOrder`/`kids` are all the same three-key
// comparator over a different (mass, members) slice, so it is one function rather than four inline copies.
bool massSizeIdLess( std::uint32_t a, std::uint32_t b, const std::vector<float>& mass, const CommunityMembers& members ) noexcept
{
    if( mass[a] != mass[b] )                     { return mass[a] > mass[b]; }
    if( members[a].size() != members[b].size() ) { return members[a].size() > members[b].size(); }
    return a < b;
}

// V6: --zoom's per-LEVEL counterpart to communityRankMass — one mass vector per level of the multi-level
// hierarchy, precomputed once so every sort at every level (top-level order + every level's child order)
// is an O(1) lookup rather than re-summing a group's members on each comparator call.
std::vector<std::vector<float>> perLevelRankMass( const std::vector<CommunityMembers>& members, const std::vector<float>& rank )
{
    std::vector<std::vector<float>> mass( members.size() );
    for( std::size_t l = 0; l < members.size(); ++l )
    {
        mass[l].resize( members[l].size() );
        for( std::size_t gid = 0; gid < members[l].size(); ++gid )
        {
            mass[l][gid] = communityRankMass( members[l][gid], rank );
        }
    }
    return mass;
}

// V6 (grepai-transfer): a deterministic verb-histogram SUFFIX for a community's label. grepai's RPG
// hierarchy (rpg/extractor_local.go's LocalExtractor + rpg/hierarchy.go's EnrichLabels) tags every symbol
// with its first-word verb (a fixed dictionary lookup) and aggregates the per-cluster frequency into the
// label; ripwire's community label was a single lead-symbol anchor only, so two clusters that happen to
// share an anchor NAME (two different `process` clusters, say) were indistinguishable. This reuses two
// primitives that already exist — naminglens::splitIdentifier for the tokenizer, verbtable::kKnownVerbs
// for the dictionary check (via std::binary_search — see that header for why there is no wrapper
// function here) — and is purely additive: the anchor (§P6.2) stays the primary disambiguator.
//
// Determinism: communityMembers arrives in ascending NodeId order (both call sites below build it with a
// single ascending push loop), so "first-seen" IS a stable, reproducible tie-break; stable_sort by count
// alone over an already-deterministic input cannot introduce nondeterminism, and ties never depend on
// container iteration order because the sort operates on `verbOrder`, a plain vector, not the map.
std::string communityVerbSuffix( const rw::IngestResult& ing, const rw::SmallVec<rw::NodeId, 2>& communityMembers )
{
    std::vector<std::string>                verbOrder;   // first-seen order == the eventual tie-break
    rw::HashMap<std::string, std::uint32_t>  verbCount;
    std::vector<std::string>                 splitScratch;

    for( rw::NodeId nodeId : communityMembers )
    {
        rw::naminglens::splitIdentifier( ing.symbols[nodeId].name, splitScratch );
        if( splitScratch.empty() )
        {
            continue;
        }
        const std::string first = rw::strkern::lowerAsciiCopy( splitScratch.front() );
        if( !rw::sortutil::binarySearch( rw::verbtable::kKnownVerbs.begin(), rw::verbtable::kKnownVerbs.end(), std::string_view( first ), rw::sortutil::svLess ) )
        {
            continue;
        }
        const auto [ it, inserted ] = verbCount.try_emplace( first, 0u );
        if( inserted )
        {
            verbOrder.push_back( first );
        }
        ++it->second;
    }
    std::stable_sort( verbOrder.begin(), verbOrder.end(),
                      [ & ]( const std::string& a, const std::string& b ) { return verbCount[a] > verbCount[b]; } );

    const std::size_t topVerbs = std::min<std::size_t>( 3, verbOrder.size() );
    if( topVerbs == 0 )
    {
        return {};
    }
    std::string suffix = " [";
    for( std::size_t i = 0; i < topVerbs; ++i )
    {
        if( i ) { suffix += ","; }
        suffix += verbOrder[i];
    }
    suffix += "]";
    return suffix;
}

// R-E (2026-08-17 harvest): rootPrefix empty ⇒ dir=/label= keep the ing.files[] directory spelling unchanged
// (multi-root, or no single root to strip) — the SAME convention every other lens's pathRel uses, applied
// here at the point the directory string is first derived so every downstream reader of dir=/label= (both
// emitters below, and the zoom view) inherits the fix instead of needing its own patch.
CommunityPresentation communityPresentation( const rw::IngestResult& ing, const rw::Graph& g,
                                             const CommunityMembers& members,
                                             const std::vector<float>& rank,
                                             std::string_view rootPrefix = {} )
{
    CommunityPresentation out;
    out.directory.resize( members.size() );
    out.label.resize( members.size() );
    const auto* inRowOffset = g.inEdges.rowOffsets();   // in-edge CSR row offsets: fanIn(i) = inRowOffset[i+1]-inRowOffset[i]
    const auto  fanIn       = [ & ]( rw::NodeId nodeId ) { return inRowOffset[ nodeId + 1 ] - inRowOffset[ nodeId ]; };

    for( std::size_t communityIndex = 0; communityIndex < members.size(); ++communityIndex )
    {
        const rw::SmallVec<rw::NodeId, 2>& communityMembers = members[ communityIndex ];
        if( communityMembers.empty() )
        {
            continue;
        }

        rw::HashMap<std::string, std::uint32_t> directoryCount;
        const auto keyOf = [ & ]( rw::NodeId nodeId ) -> AnchorKey
            { return { isAccessorName( ing.symbols[nodeId].name ), ~fanIn( nodeId ), -rank[nodeId], nodeId }; };
        rw::NodeId lead    = communityMembers.front();
        AnchorKey   leadKey = keyOf( lead );
        for( rw::NodeId nodeId : communityMembers )
        {
            std::string_view  rawPath = ing.files[ ing.symbols[nodeId].fileId ];
            std::string_view  path    = rootPrefix.empty() ? rawPath : rw::sarif::rootRelativeUri( rawPath, rootPrefix );
            const std::size_t slash = path.rfind( '/' );
            ++directoryCount[ std::string( slash == std::string_view::npos ? path : path.substr( 0, slash ) ) ];

            const AnchorKey key = keyOf( nodeId );
            if( key < leadKey ) { lead = nodeId; leadKey = key; }
        }

        std::uint32_t dominantCount = 0;
        for( const auto& [ directory, count ] : directoryCount )
        {
            if( count > dominantCount || ( count == dominantCount && directory < out.directory[ communityIndex ] ) )
            {
                dominantCount                   = count;
                out.directory[ communityIndex ] = directory;
        }
        }

        const rw::Symbol& symbol = ing.symbols[ lead ];
        // R-E (2026-08-17 harvest) fix: this MUST read the same relativized spelling out.directory[] above
        // was just built from (rawPath/path further up in this loop), never the raw ing.files[] value — the
        // prefix-strip below matches directoryPrefix (relative) against anchorPath at position 0, and an
        // absolute anchorPath against a relative prefix never matches at 0, so the strip silently no-oped
        // and the full absolute path rode into the label instead of just failing loudly.
        std::string_view   anchorPath = rootPrefix.empty() ? ing.files[ symbol.fileId ] : rw::sarif::rootRelativeUri( ing.files[ symbol.fileId ], rootPrefix );
        const std::string  directoryPrefix = out.directory[ communityIndex ] + "/";
        if( anchorPath.rfind( directoryPrefix, 0 ) == 0 )
        {
            anchorPath.remove_prefix( directoryPrefix.size() );
        }
        out.label[ communityIndex ] = out.directory[ communityIndex ] + "::" + symbol.name + "@"
                                    + std::string( anchorPath ) + ":" + std::to_string( symbol.line ) + ":"
                                    + std::to_string( symbol.sigStartByte )
                                    + communityVerbSuffix( ing, communityMembers );
    }
    return out;
}


struct IsolateStats
{
    std::uint32_t total               = 0;
    std::uint32_t declaration         = 0;
    std::uint32_t header              = 0;
    std::uint32_t source              = 0;
    std::uint32_t document            = 0;
    std::uint32_t connectedSingletons = 0;
};

IsolateStats isolateStats( const rw::IngestResult& ing, const rw::Graph& graph,
                           const CommunityMembers& members ) noexcept
{
    IsolateStats stats;
    const auto*  inRowOffset = graph.inEdges.rowOffsets();

    for( const rw::SmallVec<rw::NodeId, 2>& communityMembers : members )
    {
        if( communityMembers.size() != 1 )
        {
            continue;
        }
        const rw::NodeId nodeId = communityMembers.front();
        const bool isConnected = graph.outOff[nodeId] != graph.outOff[nodeId + 1]
                              || inRowOffset[nodeId] != inRowOffset[nodeId + 1];
        if( isConnected )
        {
            ++stats.connectedSingletons;
        }
    }

    for( const rw::Symbol& symbol : ing.symbols )
    {
        const rw::NodeId nodeId = symbol.id;
        if( graph.outOff[nodeId] != graph.outOff[nodeId + 1] || inRowOffset[nodeId] != inRowOffset[nodeId + 1] )
        {
            continue;
        }
        ++stats.total;

        // Mutually-exclusive provenance, ordered from semantic node kind to definition placement.
        if( symbol.kind == rw::SymKind::Section )
        {
            ++stats.document;
        }
        else if( symbol.sigEndByte >= symbol.endByte )
        {
            ++stats.declaration;
        }
        else if( isHeaderPath( ing.files[symbol.fileId] ) )
        {
            ++stats.header;
        }
        else
        {
            ++stats.source;
        }
    }
    return stats;
}

// --arch: a path-rule that could not be JUDGED on an edge — the engine gave up (src/regexguard.h: RegexVerdict::Exhausted),
// its FROM or substituted-TO subject was too long to hand the engine at all (RegexVerdict::Skipped, F-B4), or the
// TO pattern this edge's backreferences produced is one the guard refuses — is neither satisfied nor violated
// there, and a CI gate that reports violations="0" or exit 0 over an edge it could not judge is the failure --arch
// exists to prevent. The caller refuses at exit 1 after this names the rule, the edge and the reason, before any byte
// of the answer.
static void refuseUndecidedPathRule( const rw::PathRule& pr, const rw::PathRuleVerdict& verdict, std::string_view src, std::string_view dst )
{
    const std::string reason = verdict.isRefused ? "its TO pattern became '" + verdict.refusedTo + "' after backreference substitution, which is refused: " + verdict.refusal
                                                   + " (a TO template with a backreference is judged per edge: only this edge's capture completed it)"
                              : verdict.isSkipped ? std::string( rw::kRegexOversizeReason )
                                                   : std::string( rw::kRegexAbandonedReason );
    rw::emitTo( stderr, "ripwire: --arch: path-rule '{} -> {}' could not be evaluated on the edge {} -> {}: {} — refusing rather than "
                        "reporting a violation count the rule did not measure\n",
                pr.from, pr.to, src, dst, reason );
}

// --arch observation qualification (lane metric-labels; arch.h archUnqualified holds the rule): the files whose imports this
// build never read — indexed files in a no-file-edge language, and the crawl's unsupported-ext rows of a code extension — and
// which rules they sit on the FROM side of. `floor` is set when the crawl's unsupported rows were capped (ingest.h
// kMaxSkipRowsPerClass) and the EXACT extension histogram holds code-extension files no row names: those were never matched
// against a rule, so unqualified= is then a floor and says so.
struct ArchUnqualifiedRead
{
    rw::ArchUnqualified q;
    bool                floor = false;
    bool                any() const noexcept { return q.files != 0 || floor; }   // the disclosure rides (a floor's 0 is not "none")
};
static ArchUnqualifiedRead readArchUnqualified( const rw::ArchRules& ar, const rw::IngestResult& ing, const std::vector<std::string_view>& relFiles, std::string_view rootPath )
{
    std::vector<std::string_view> candidates;
    for( std::size_t f = 0; f < ing.files.size(); ++f )
    {
        if( rw::langHasNoFileEdges( rw::langOfPath( ing.files[f] ) ) )
        {
            candidates.push_back( relFiles[f] );
        }
    }
    std::uint64_t rowed = 0, tallied = 0;
    for( const rw::SkippedFile& row : ing.crawlSkips.unsupported )
    {
        if( rw::archUnindexedCodeExt( row.ext ) )
        {
            candidates.push_back( rw::relForHash( row.path, rootPath ) );
            ++rowed;
        }
    }
    for( const rw::UnindexedExt& e : ing.crawlSkips.unindexedExts )
    {
        tallied += rw::archUnindexedCodeExt( e.ext ) ? e.files : 0;
    }
    ArchUnqualifiedRead out{ rw::archUnqualified( ar, candidates ), tallied > rowed };
    return out;
}
// The root's present-only pair: unqualified=N when a rule-bound file went unjudged, or when the count is a floor (then 0 is
// not "none"), and unqualified_floor="1" beside it in that second case.
static std::string archUnqualifiedRootAttr( const ArchUnqualifiedRead& u )
{
    if( !u.any() )
    {
        return {};
    }
    return std::format( " unqualified=\"{}\"{}", u.q.files, u.floor ? " unqualified_floor=\"1\"" : "" );
}
// One <rule> row per rule with an unjudged FROM-side file. verdict="unknown" whatever the violation rows say: a rule with a
// violation is still a floor of its own violations, and one without is not a pass.
static void emitArchUnqualifiedRows( const ArchUnqualifiedRead& u, std::vector<char>& ae )
{
    for( const rw::ArchUnqualifiedRule& r : u.q.rules )
    {
        rw::emitTo( stdout, "<rule text=\"{}\" unqualified=\"{}\" verdict=\"unknown\"/>", std::string( rw::escapeXml( r.text, ae ) ), r.files );
    }
}
// Said on stderr in every mode, because the baseline modes exit 0 by contract (--help) and a CI log reads stderr, not XML.
static void warnArchUnqualified( const ArchUnqualifiedRead& u )
{
    if( !u.any() )
    {
        return;
    }
    rw::emitTo( stderr, "ripwire arch: {}{} file(s) on a rule's FROM side have imports this build never read (a no_file_edges= language, or a code "
                        "extension it does not index): {} rule(s) are UNKNOWN, never PASS — the exit code answers the judged edges only\n",
                u.q.files, u.floor ? " or more" : "", u.q.rules.size() );
}
// The full-dialect clause, present-only beside the root attribute (the compact twin is compactlegend.h's unqualified row).
static std::string archUnqualifiedLegend( const ArchUnqualifiedRead& u )
{
    if( !u.any() )
    {
        return {};
    }
    return std::string( " unqualified=N: files on a rule's FROM side whose imports were never read (a no_file_edges= language, or a code extension"
                        " this build does not index), so no edge from them was judged; rule text= unqualified= verdict=unknown: each rule they"
                        " sit under, as the rules file spells it: UNKNOWN, never PASS, its violations a floor, whatever the exit code." )
           + ( u.floor ? " unqualified_floor=1: the crawl's unindexed-file rows were capped, so unqualified= is a floor." : "" );
}

std::optional<int> runArchViews( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool             avSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string_view avRootArg    = avSingleRoot ? cfg.roots[0] : std::string_view();

    // --dump-graph (#477): the same file graph --deps counts, whole, as JSON for a tool. Ahead of --deps (its precedence row).
    if( cfg.dumpGraph )
    {
        return rw::dumpgraph::runDumpGraph( ing );
    }

    // --deps: the file→file physical dependency view (#include / import counts + targets), heaviest
    // first — the "why pull in 100 headers for something simple" detector.
    if( cfg.deps )
    {
        const StructuralIncludeAdj sa = resolveStructuralIncludeAdj( ing );   // the LOAD-TIME file→file graph (forward = includes);
        const auto&     adj    = sa.adj;                     //   lazy pairs are out of it and counted (lazy_edges=), see graph.h
        // RUST-MOD-DECL: a `mod x;` parent-to-child pair is containment: out of the cycles and the cones below, in Ca/Ce
        const ContainmentCut contain   = rustContainmentCut( ing, adj );
        const auto&          healthAdj = contain.of( adj );
        const auto      cycles = sortCyclesLargestFirst( sccCycles( healthAdj ) );   // Lakos cardinal sin: cyclic physical deps
        const DepHealth h      = dependencyHealth( healthAdj );   // per-file transitive cone (one fold, infra/fileSetStore.h)
        if( rw::memguard::overHardLimit() )   // the hard line (a fold that stops throws FileGraphStopped before this; this reads the footprint the fold left)
        {
            DISCLOSE( Diagnostics::answerRefused, "runArchViews --deps: the include-closure fold stopped at the memory guard's hard line — exit 5, one stderr line" );
            rw::emitTo( stderr, "ripwire: {}\n", rw::memguard::hardStopLine( "--deps closure" ) );
            return 5;
        }
        // §P9.4: <health>'s ccd/acd/nccd are the RESTRICTED (dependency-capable-only) numbers — recomputed
        // from h.transitive (a post-pass, not a second BFS; see graph.h::restrictDependencyHealth).
        const RestrictedDepHealth rh = restrictDependencyHealth( dependencyMeasure( ing, adj ).mask, h.transitive );
        std::vector<std::uint32_t> afferent( ing.files.size(), 0 );   // Ca: # files that include each file (blast radius)
        for( std::size_t from = 0; from < adj.size(); ++from )
        {
            for( std::uint32_t g : adj[from] )
            {
                if( g < afferent.size() )
                {
                    ++afferent[g];
                }
            }
        }
        packDeps( stdout, ing, cfg.packTopN > 0 ? cfg.packTopN : 40, DepsCycleView{ cycles, &healthAdj, contain.pairs }, h.transitive, afferent, adj, rh.ccd, rh.acd, rh.nccd, sa.lazyEdgesByFile, sa.lazyEdges, cfg.pageLimit, cfg.pageOffset, avRootArg,
                  { sa.importsUnresolved, sa.tsExtras.declarationOnly, sa.tsExtras.extendsUnread } );   // #220: the partial-graph disclosures, absent at 0
        return 0;
    }

    // --arch=FILE: architectural fitness function. Enforce the user's declared layering rules against the
    // #include graph; print every crossing edge; exit 2 if any (a CI gate). The rules are the user's — ripwire
    // imposes no architecture, only the one declared.
    //
    // S5-B --baseline support: a `.ripwire_arch_baseline` sidecar (one FNV-1a-64 hex hash per line) identifies
    // accepted violations (the current debt). Hash key = src_file + NUL + dst_file + NUL + FROM->TO label.
    // --baseline (first run): write the sidecar with all current violations, exit 0.
    // No flag + sidecar present: suppress baselined violations; exit 2 ONLY for new (un-baselined) ones.
    // --baseline-update: merge current violations into the sidecar (accept new debt deliberately), exit 0.
    if( !cfg.archRules.empty() )
    {
        const ArchRules ar = parseArchRules( std::string( cfg.archRules ) );
        if( !ar.loaded )
        {
            // D9: a malformed non-comment line already got a specific `path:lineNo: reason` message from
            // parseArchRules itself (mirrors --lint-rules) — printing the generic "cannot read" on top would
            // misdescribe a syntax error (file exists, parses to nothing) as a missing/unreadable file.
            if( !ar.parseError )
            {
                rw::emitTo( stderr, "ripwire: --arch cannot read rules file: {}\n", std::string_view( cfg.archRules.data(), cfg.archRules.size() ) );
            }
            return 1;
        }
        // #220 part 1: the same load-time structure resolveIncludeAdj returns, kept whole so its count of in-repo
        // TS/JS imports that drew no edge reaches the root. An edge through one of them was never judged, so while it
        // is non-zero the answer is partial (imports_unresolved= graph_partial="1" on <arch>): violations= can only rise,
        // but <metrics>' I/A/D ratios and zone counts can move either way, so the root is NOT counts_floor.
        const StructuralIncludeAdj archSa            = resolveStructuralIncludeAdj( ing );
        const auto&                adj               = archSa.adj;
        const std::uint64_t        importsUnresolved = archSa.importsUnresolved;
        // Lane arch-honest: files in a language with no file edges (LangFacts::fileEdges). A no-edge file was never judged either, so the root says so beside the TS counts.
        const rw::NoFileEdgeFiles  archNoEdge        = rw::noFileEdgeFiles( ing );
        const rw::DependencyMeasure archMeasure      = rw::dependencyMeasure( ing, adj );   // no-edge files nothing touches are out of propagation_cost's N
        const std::string          archNoEdgeLangs   = rw::noFileEdgeLangTags( archNoEdge.langs );
        const std::string          archPartialAttr   = rw::tsImportRootAttrXml( importsUnresolved, archSa.tsExtras.declarationOnly, archSa.tsExtras.extendsUnread )
                                                       + rw::noFileEdgesRootAttrXml( archNoEdgeLangs, archNoEdge.files, importsUnresolved > 0 || archSa.tsExtras.extendsUnread > 0 );
        const std::string          archExtrasLegend  = rw::archTsImportExtrasLegend( archSa.tsExtras.declarationOnly, archSa.tsExtras.extendsUnread )
                                                       + rw::prunedPackagesLegend( ing.crawlSkips.prunedPackages > 0, /*leadingSpace=*/ true )   // #478 gap 3
                                                       + rw::archNoFileEdgesLegend( archNoEdge.files > 0 ) + rw::archMaskedFilesLegend( archMeasure.masked > 0 );

        // ── EVERY rule is matched against the ROOT-RELATIVE path, never the emitted one ────────────────────
        // ing.files spells each file `<ingest-root>/<relative>` verbatim, so matching a user regex or a layer
        // substring against it makes the rule mean different things in different checkouts. Measured on the
        // shipped fixture: `deny path src/(\w+)/.* -> src/(?!\1/).*` gives 4 violations from a checkout with
        // no `src` in its path and 7 from one named `wt-cf2src`, because the leftmost `src/` regex_search
        // finds is the one inside the CHECKOUT NAME — so \1 captures the wrong segment and the
        // sibling-isolation lookahead spares nothing. The layer half fails the same way and worse: the same
        // `deny test -> render` fixture reports violations="1" run from inside the fixture dir and
        // violations="0" run from the repo root, because `/test/` then appears in the absolute path of the
        // RENDER file too and first-match-wins puts both files in one layer. A CI gate that reports zero
        // because of where the tree was cloned is the failure this closes; test/archcheck.sh's header used to
        // document cd-ing into the fixture as the workaround.
        //
        // relForHash is the SAME normalization the baseline hash has used since it was made portable across
        // root spellings — which is what left the verb half-normalized: a violation's IDENTITY was already
        // root-spelling-independent while the RULE that produced it was not. Anchoring instead (`^src/`) was
        // rejected: it makes the rule author responsible for the depth of a directory they cannot know, and
        // every rule in the docs and fixtures is already written repo-relative, so relative matching is what
        // the grammar has always meant. Documenting it was rejected for the same reason a CI gate exists.
        // Purely lexical (no realpath), so a symlinked or `..`-bearing root stays deterministic; a path that
        // is not under the root degrades to itself, leading-`./`-normalized — the same degrade the baseline
        // hash takes, and the only shape a multi-root invocation could reach here.
        std::vector<std::string_view> relFiles( ing.files.size() );
        for( std::size_t f = 0; f < ing.files.size(); ++f )
        {
            relFiles[f] = relForHash( ing.files[f], cfg.rootPath );
        }

        std::vector<int> lof( ing.files.size() );
        for( std::size_t f = 0; f < ing.files.size(); ++f )
        {
            lof[f] = archLayerOf( ar, relFiles[f] );
        }
        // Lane metric-labels: a rule-bound file this build never read makes that rule UNKNOWN (arch.h archUnqualified); the root
        // attribute and the legend clause ride every exit path beside the partial-graph ones, present-only.
        const ArchUnqualifiedRead unqualified    = readArchUnqualified( ar, ing, relFiles, cfg.rootPath );
        const std::string         archRootExtra  = archPartialAttr + archUnqualifiedRootAttr( unqualified );
        const std::string         archExtrasNote = archExtrasLegend + archUnqualifiedLegend( unqualified );

        // Collect all violations (sorted for determinism). Each violation carries its own from/to layer
        // labels so layer-name rules and ABS-4 regex PATH-rules share one emit/baseline path. A path-rule
        // violation reports fromLayer="path" toLayer="<from-regex>-><to-regex>" (the matched rule).
        struct Viol
        {
            std::uint32_t from, to;
            std::uint64_t hash;          // stable FNV-1a hash of src+dst+label
            std::string   fromLayer;     // layer name of `from` (or "path" for a regex path-rule)
            std::string   toLayer;       // layer name of `to`   (or the path-rule label)
        };
        std::vector<Viol> viols;
        std::uint64_t     pathRulesUndecided = 0;   // F-B4: edges settled by a decisive rule despite meeting an undecided one along the way
        for( std::size_t f = 0; f < adj.size(); ++f )
        {
            for( std::uint32_t g : adj[f] )
            {
                if( g >= lof.size() )
                {
                    continue;
                }

                // layer-name rules (unchanged): both files layered, distinct layers, edge violates.
                const int la = lof[f], lb = lof[g];
                if( la >= 0 && lb >= 0 && lb != la && archViolates( ar, la, lb ) )
                {
                    const std::string label = ar.layerNames[ la ] + "->" + ar.layerNames[ lb ];
                    // S2: hash root-RELATIVE file paths so a committed baseline is portable across root
                    // spellings (`ripwire .` vs `ripwire /abs/repo`). Display still shows ing.files[…] verbatim.
                    // The same relFiles[] the rule was MATCHED against — one normalization, one meaning.
                    const std::uint64_t h   = archViolHash( relFiles[f], relFiles[g], label );
                    viols.push_back( { std::uint32_t( f ), g, h, ar.layerNames[ la ], ar.layerNames[ lb ] } );
                }

                // ABS-4 regex path-rules: sibling-isolation etc. Independent of layers (an edge can be a
                // path-rule violation even when both files are unlayered). A self-edge can't happen (g!=f
                // by resolveIncludeAdj), so no same-module guard needed beyond the rule's own regex.
                const PathRuleVerdict pathVerdict = ar.pathRules.empty() ? PathRuleVerdict{} : pathRuleForbids( ar, relFiles[f], relFiles[g] );
                if( pathVerdict.isAbandoned || pathVerdict.isSkipped || pathVerdict.isRefused )
                {
                    refuseUndecidedPathRule( ar.pathRules[ pathVerdict.ruleIndex ], pathVerdict, relFiles[f], relFiles[g] );
                    return 1;
                }
                if( pathVerdict.hadUndecided )
                {
                    ++pathRulesUndecided;   // a decisive rule settled this edge anyway — disclosed below, never refused for it
                }
                if( pathVerdict.isForbidden )
                {
                    const PathRule&     pr    = ar.pathRules[ pathVerdict.ruleIndex ];
                    const std::string   label = std::string( "path:" ) + pr.from + "->" + pr.to;
                    const std::uint64_t h     = archViolHash( relFiles[f], relFiles[g], label );
                    viols.push_back( { std::uint32_t( f ), g, h, std::string( "path" ), pr.from + "->" + pr.to } );
                }
            }
        }
        std::sort( viols.begin(), viols.end(), [ & ]( const Viol& a, const Viol& b ) { // (src path, dst path, fromLayer) — fromLayer breaks a layer-vs-path tie on the same edge
            if( ing.files[a.from] != ing.files[b.from] )
            {
                return ing.files[a.from] < ing.files[b.from];
            }
            if( ing.files[a.to] != ing.files[b.to] )
            {
                return ing.files[a.to] < ing.files[b.to];
            }
            return a.fromLayer < b.fromLayer;
        } );

        // F-B4: an edge whose verdict a decisive rule already settled, despite an undecided one along the way, is
        // never refused for it — but "never refused" must not read as "nothing was undecided". Disclosed once,
        // covering every exit path below (baseline / baseline-update / normal), same as the baseline tally above it.
        if( pathRulesUndecided != 0 )
        {
            rw::emitTo( stderr, "ripwire arch: {} edge(s) met an undecided path-rule evaluation (abandoned, too long "
                                "for the engine, or a refused substituted TO pattern) that a decisive rule elsewhere settled anyway\n", pathRulesUndecided );
        }
        // #220 part 1: said where a CI log reads it too, since the exit code alone cannot carry a floor. Every exit path.
        if( importsUnresolved != 0 )
        {
            rw::emitTo( stderr, "ripwire arch: {} TS/JS import(s) naming this tree (a paths alias, a baseUrl path or a workspace "
                                "package) did not resolve, so an edge through them was never judged: violations= is a floor\n", importsUnresolved );
        }
        if( archSa.tsExtras.extendsUnread != 0 )   // #220 part 2: an alias an unread `extends` base declares was never seen
        {
            rw::emitTo( stderr, "ripwire arch: {} tsconfig/jsconfig file(s) extend a base or reference a project that is not in the tree and could declare an "
                                "alias, so an edge through one was never judged: violations= is a floor\n", archSa.tsExtras.extendsUnread );
        }

        if( archNoEdge.files != 0 )   // arch-honest: an exit 0 over files no edge can reach is not a pass the log may read as one
        {
            rw::emitTo( stderr, "ripwire arch: {} file(s) in {}: this build resolves almost none of their imports to files, so an edge through one was mostly never judged: violations= is a floor\n",
                        archNoEdge.files, archNoEdgeLangs );
        }
        warnArchUnqualified( unqualified );   // every exit path, as the floor lines above

        const std::string sidecarPath = archBaselinePath( std::string( cfg.archRules ) );

        // ABS-4: per-MODULE Martin metrics (Ca/Ce/I/A/D + zone) + reachability/orphan, computed ONCE from
        // the same file→file graph. Directory-level approximation from name-based edges (see arch.h) — an
        // additive, descriptive block appended inside <arch>; it never changes the exit code (the regex/
        // layer violations above own that). Emitted in every --arch path (baseline / update / normal).
        std::vector<ModuleMetric> mods = computeModuleMetrics( ing, adj );   // not const: their paths are made root-relative below

        // Q5b: DSM propagation cost — density of the transitive closure of the file→file dep graph
        // (MacCormack). A single SYSTEM-level number on <metrics> (fixed 3dp → byte-identical). Reported,
        // never a gate. Computed + documented in arch.h::dsmPropagationCostCapable. §P9.4: N is restricted
        // to the SAME dependency-capable mask --deps <health> uses, so the two verbs' denominator agrees.
        const double propCost = rw::dsmPropagationCostCapable( ing, adj, archMeasure.mask );
        if( rw::memguard::overHardLimit() )   // the hard line after the second fold (a fold that stops throws FileGraphStopped before this)
        {
            DISCLOSE( Diagnostics::answerRefused, "runArchViews --arch: the include-closure fold stopped at the memory guard's hard line — exit 5, one stderr line" );
            rw::emitTo( stderr, "ripwire: {}\n", rw::memguard::hardStopLine( "--arch closure" ) );
            return 5;
        }

        // ── shared emitters (one definition → the three return paths can't drift) ──────────────────────
        std::vector<char> ae;   // escapeXml scratch (cleared per call); captured by the lambdas below
        // root= and the paths under it, the convention every other verb's root follows (--clones, --cochange, --deps above): a
        // single-root run names the crawl root once and prints from=/to=/path= relative to it. Until 2026-11-17 this verb alone
        // printed the stored spelling, so `ripwire "$PWD" --arch=…` repeated the checkout path in every row — 45,837 B of a
        // 235,411 B answer on this repo (1,389 path attributes). Multi-root has no single root to name: the spelling is unchanged.
        const std::string avRootPrefix = avSingleRoot ? rw::sarif::rootPrefixOf( avRootArg ) : std::string();
        const std::string avRootAttr   = avSingleRoot ? ( " root=\"" + std::string( rw::escapeXml( avRootArg, ae ) ) + "\"" ) : std::string();
        relativizeModulePaths( mods, avRootPrefix );
        const auto shownFile = [ & ]( std::uint32_t f ) -> std::string_view
        {
            return avSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ f ], avRootPrefix ) : std::string_view( ing.files[ f ] );
        };
        const auto emitViol = [ & ]( const Viol& v, bool showBaselined )
        {
            // escapeXml reuses a single buffer (clears on each call), so capture to strings.
            const std::string ef  = std::string( rw::escapeXml( shownFile( v.from ), ae ) );
            const std::string efl = std::string( rw::escapeXml( v.fromLayer, ae ) );
            const std::string et  = std::string( rw::escapeXml( shownFile( v.to ), ae ) );
            const std::string etl = std::string( rw::escapeXml( v.toLayer, ae ) );
            rw::emitTo( stdout, "<v from=\"{}\" fromLayer=\"{}\" to=\"{}\" toLayer=\"{}\"{}/>",
                         ef.c_str(), efl.c_str(), et.c_str(), etl.c_str(), showBaselined ? " baselined=\"1\"" : "" );
        };
        const std::optional<double> shownPropCost = rw::systemNumbersUnknown( archNoEdge, archMeasure ) ? std::nullopt : std::optional<double>( propCost );
        const auto emitMetrics = [ & ]()
        {
            emitArchUnqualifiedRows( unqualified, ae );   // the <rule verdict="unknown"> rows: after the <v> rows, in all three emit paths
            // #478 gap 3: before the module rows it qualifies, in all three emit paths
            rw::emitRaw( stdout, buildPrunedPackagesBlock( ing.crawlSkips, ing.realPaths.empty() && cfg.roots.size() == 1 ? std::string_view( cfg.roots[ 0 ] ) : std::string_view {} ).c_str() );
            emitArchMetrics( mods, shownPropCost, archMeasure.masked, ae );
        };

        // The match domain, said ONCE and appended to all three emit paths (normal / baseline /
        // baseline-update). It is a property of the VERB, not of the mode it ran in, and three hand-written
        // copies of one sentence is how two of them end up saying different things.
        // 2026-11-17: from=/to= ARE that root-relative spelling now (root= names what they are relative to), so the sentence no
        // longer has to warn that the rule and the row disagree. The <metrics> definitions that rode every answer as a note=
        // attribute read here too (archMetricsLegend), and the three <arch> roots lost new_violations=: it was the count of <v>
        // rows without baselined="1" in every mode — emitViol's flag and the newViols split read ONE predicate in a normal run,
        // and both baseline modes print every row baselined="1" beside a literal 0 — so the legend says how to read it instead.
        static constexpr const char* kArchMatchDomain =
            " Rules — layer substrings and regex path-rules alike — are matched against each file's"
            " ROOT-RELATIVE path (src/core/x.cpp), never an absolute or ./-prefixed spelling,"
            " so a rule means the same thing whatever directory the tree was checked out into."
            " root= is the crawl root and from=/to=/path= are RELATIVE to it (single-root only; absent => they keep ingest's own spelling)."
            " A NEW violation is a <v> row without baselined=1; their count is what exit=2 answers to.";
        const std::string archMetricsNote = rw::archMetricsLegend( std::ranges::any_of( mods, &rw::ModuleMetric::couplingUnknown ) );

        // --baseline: write the sidecar with ALL current violations (accept as baseline); exit 0.
        if( cfg.baseline )
        {
            std::unordered_set<std::uint64_t> hashes;
            for( const Viol& v : viols )
            {
                hashes.insert( v.hash );
            }
            if( !archWriteBaseline( sidecarPath, hashes ) )
            {
                rw::emitTo( stderr, "ripwire: --baseline cannot write sidecar: {}\n", sidecarPath.c_str() );
                return 1;
            }
            rw::emitTo( stderr, "ripwire arch: baseline written ({} violation(s) accepted) → {}\n",
                          viols.size(), sidecarPath.c_str() );
            // Still emit the arch XML for reference (shows what was baselined), then exit 0.
            rw::emitTo( stdout, "<!-- ripwire arch: baseline mode — all {} violation(s) accepted as baseline. exit=0.{}{}{}{} -->", viols.size(), kArchMatchDomain,
                         archMetricsNote, rw::archImportsUnresolvedLegend( importsUnresolved > 0 ), archExtrasNote );
            rw::emitTo( stdout, "<arch layers=\"{}\" rules=\"{}\" pathRules=\"{}\" violations=\"{}\" baselined=\"{}\"{}{}>",
                         ar.layerNames.size(), ar.rules.size(), ar.pathRules.size(), viols.size(), viols.size(), archRootExtra, avRootAttr );
            for( const Viol& v : viols )
            {
                emitViol( v, true );
            }
            emitMetrics();
            rw::emitTo( stdout, "</arch>" );
            return 0;
        }

        // --baseline-update: merge current violations into an existing (or new) sidecar; exit 0.
        if( cfg.baselineUpdate )
        {
            std::unordered_set<std::uint64_t> hashes = archReadBaseline( sidecarPath ).hashes;
            for( const Viol& v : viols )
            {
                hashes.insert( v.hash );
            }
            if( !archWriteBaseline( sidecarPath, hashes ) )
            {
                rw::emitTo( stderr, "ripwire: --baseline-update cannot write sidecar: {}\n", sidecarPath.c_str() );
                return 1;
            }
            rw::emitTo( stderr, "ripwire arch: baseline updated ({} hash(es) total) → {}\n",
                          hashes.size(), sidecarPath.c_str() );
            rw::emitTo( stdout, "<!-- ripwire arch: baseline-update mode — {} violation(s) merged into baseline; baselined= is every hash the sidecar now holds. exit=0.{}{}{}{} -->", viols.size(), kArchMatchDomain,
                         archMetricsNote, rw::archImportsUnresolvedLegend( importsUnresolved > 0 ), archExtrasNote );
            rw::emitTo( stdout, "<arch layers=\"{}\" rules=\"{}\" pathRules=\"{}\" violations=\"{}\" baselined=\"{}\"{}{}>",
                         ar.layerNames.size(), ar.rules.size(), ar.pathRules.size(), viols.size(), hashes.size(), archRootExtra, avRootAttr );
            for( const Viol& v : viols )
            {
                emitViol( v, true );
            }
            emitMetrics();
            rw::emitTo( stdout, "</arch>" );
            return 0;
        }

        // Normal run: load baseline (if present) and split violations into baselined vs new. Presence is the READ's
        // own answer (a comment-only sidecar is present with 0 hashes). It used to be a second, bare open of the
        // same path, which followed a link and read nothing — see ArchBaselineRead.
        const ArchBaselineRead                   baselineRead = archReadBaseline( sidecarPath );
        const std::unordered_set<std::uint64_t>& baseline     = baselineRead.hashes;
        const bool                               hasBaseline  = baselineRead.present;

        std::vector<const Viol*> newViols, basedViols;
        for( const Viol& v : viols )
        {
            if( hasBaseline && baseline.count( v.hash ) )
            {
                basedViols.push_back( &v );
            }
            else
            {
                newViols.push_back( &v );
            }
        }

        // Informational stderr line when baseline is active.
        if( hasBaseline )
        {
            rw::emitTo( stderr, "ripwire arch: {} violation(s) total — {} suppressed (baseline) — {} new\n",
                          viols.size(), basedViols.size(), newViols.size() );
        }

        // A refused sidecar carries its own definition, and only then: a run with a baseline or with none is unchanged.
        static constexpr const char* kArchBaselineRefused =
            " baseline=\"symlink-refused\": the baseline sidecar is a SYMLINK, refused unopened — no violation was"
            " suppressed, so every one below counts as new; this is not the same answer as having no baseline.";
        rw::emitTo( stdout, "<!-- ripwire arch: layering fitness function — edges that violate your declared rules (layer rules and regex path-rules). exit=2 if any NEW (un-baselined) violation. <metrics> = descriptive Martin Ca/Ce/I/A/D + reachability, never gates.{}{}{}{}{} -->",
                     kArchMatchDomain, archMetricsNote, baselineRead.symlinkRefused ? kArchBaselineRefused : "", rw::archImportsUnresolvedLegend( importsUnresolved > 0 ), archExtrasNote );
        rw::emitTo( stdout, "<arch layers=\"{}\" rules=\"{}\" pathRules=\"{}\" violations=\"{}\" baselined=\"{}\"{}{}{}>",
                     ar.layerNames.size(), ar.rules.size(), ar.pathRules.size(), viols.size(), basedViols.size(),
                     baselineRead.symlinkRefused ? " baseline=\"symlink-refused\"" : "", archRootExtra, avRootAttr );
        for( const Viol& v : viols )
        {
            emitViol( v, hasBaseline && baseline.count( v.hash ) );
        }
        emitMetrics();
        rw::emitTo( stdout, "</arch>" );
        return newViols.empty() ? 0 : 2;
    }
    return std::nullopt;
}

// --clones: function/method bodies with identical NORMALIZED token streams (identifiers + literals
// normalized → catches renamed copies). "Reuse, don't reimplement"; "fix one → fix its twins".
// Each group carries type="1|2" (exact/renamed — identical normalized stream) or type="3" (gapped
// near-miss — highly similar stream, an inserted/changed statement; carries similarity=). Type-1/2
// groups are emitted first (biggest-first, unchanged shape); Type-3 pairs follow (findClonesType3).
//
// Its own function (the named-verb-handler shape) rather than a
// fourth arm inside runMaintenanceViews: §P8 gave the row stream a real windowing step, and folding that
// into an already-340-line dispatch body is how a dispatch chain turns back into a god function.

// §A8.1: the root's total= (groups+type3-group-count, the true row total) on the UN-paged path only —
// when paging is active, pageDisclosure's own paging half already carries total=, and a second attribute
// of that name would break XML well-formedness.
std::string cloneUnpagedTotalAttr( bool clonePaging, std::size_t cloneTotal )
{
    if( clonePaging )
    {
        return {};
    }
    char buf[ 32 ];
    rw::formatTo( buf, sizeof( buf ), " total=\"{}\"", cloneTotal );
    return buf;
}

// The idiom-class annotation for one row (cloneidiom.h), and the two root counters over every group. Both
// live out here for the same reason cloneUnpagedTotalAttr does: emitClonesReport is already the longest
// body in this family, and its own --quality-delta row is what says so.
std::string cloneIdiomAttrs( const rw::CloneIdiomVerdict& vd )
{
    if( vd.idiom == rw::CloneIdiom::None )
    {
        return {};
    }
    std::string out = " idiom=\"" + std::string( rw::cloneIdiomName( vd.idiom ) ) + "\"";
    if( vd.demoted )
    {
        out += " demoted=\"1\"";
    }
    return out;
}

struct CloneIdiomTally { std::size_t classified = 0; std::size_t demoted = 0; };

CloneIdiomTally tallyCloneIdioms( const std::vector<rw::CloneIdiomVerdict>& exact, const std::vector<rw::CloneIdiomVerdict>& gapped )
{
    CloneIdiomTally t;
    for( const std::vector<rw::CloneIdiomVerdict>* v : { &exact, &gapped } )
    {
        for( const rw::CloneIdiomVerdict& d : *v )
        {
            t.classified += d.idiom != rw::CloneIdiom::None ? 1u : 0u;
            t.demoted    += d.demoted ? 1u : 0u;
        }
    }
    return t;
}

// §P10.5: --clones and --quality-delta share the detector (kMinCloneTokens) but not the POLICY — quality.h exempts fixture paths and
// shell test-runners from its duplication kind (documented false-positive classes: sibling gate scripts repeat setup boilerplate BY
// CONVENTION). --clones is a fact verb, so those groups stay VISIBLE — but each one says the sibling verb would ignore it, via the SAME
// predicates (quality::isFixturePath / isTestScriptPath — one policy, two verbs, no copy). nullptr when a member is on neither path.
const char* cloneGroupExemptKind( const rw::IngestResult& ing, const rw::CloneGroup& gp )
{
    bool allExempt = true, allScript = true;
    for( rw::NodeId id : gp.members )
    {
        const std::string_view p        = rw::rootRelPath( ing, ing.symbols[id].fileId );
        const bool             isScript = rw::quality::isTestScriptPath( p );
        allExempt = allExempt && ( isScript || rw::quality::isFixturePath( p ) );
        allScript = allScript && isScript;
    }
    return allExempt ? ( allScript ? "shell-runner" : "fixture" ) : nullptr;
}

// PG1: what one <group> row of --clones is rendered from. The row is rendered to a string before anything is printed, so the
// page can be byte-budgeted under the output ceiling (cloneRowsWindow) and print exactly the rows it priced.
struct CloneRowSource
{
    const rw::IngestResult&                   ing;
    const std::vector<rw::CloneGroup>&        cg;
    const std::vector<rw::CloneGroup>&        cg3;
    const std::vector<rw::CloneGroup>&        cgb;   // NEARCLONE-BLOCK: the block pairs, after cg3 in the flat index
    const std::vector<rw::CloneIdiomVerdict>& vx;
    const std::vector<rw::CloneIdiomVerdict>& vx3;
    const std::vector<std::uint32_t>&         gidOfGroup;
    bool                                      singleRoot;
    const std::string&                        rootPrefix;
};

// NEARCLONE-BLOCK: one block row. share= is the run over the SMALLER member's body; each <f> p= is the line the shared run
// starts on in that member (not the definition line), so the copy is one ranged read away.
std::string cloneBlockRowXml( const CloneRowSource& src, const rw::CloneGroup& gp, std::vector<char>& esc )
{
    const char* const exempt = cloneGroupExemptKind( src.ing, gp );
    std::string       row    = std::format( "<group type=\"block\" tokens=\"{}\" n=\"{}\" share=\"{:.2f}\" lines=\"{}\"{}>", gp.tokens, gp.members.size(),
                                            gp.similarity, rw::blockRunLines( gp ), exempt ? std::string( " exempt=\"" ) + exempt + "\"" : std::string() );
    for( std::size_t m = 0; m < gp.members.size() && m < 2; ++m )
    {
        const rw::Symbol&      sym = src.ing.symbols[ gp.members[m] ];
        const std::string_view rp  = src.singleRoot ? rw::sarif::rootRelativeUri( src.ing.files[ sym.fileId ], src.rootPrefix )
                                                    : std::string_view( src.ing.files[ sym.fileId ] );
        row += "<f n=\"" + std::string( rw::escapeXml( sym.name, esc ) ) + "\" p=\"" + std::string( rw::escapeXml( rp, esc ) ) + ":" + std::to_string( gp.runLine[m] ) + "\"/>";
    }
    return row + "</group>";
}

// One <group> row, by its FLAT index (cg's rows, then cg3's): gid= its clone component, the exempt=/idiom= annotations, one <f>
// per member with p= root-relative on a single root.
std::string cloneRowXml( const CloneRowSource& src, std::size_t flat, std::vector<char>& esc )
{
    if( flat >= src.cg.size() + src.cg3.size() )
    {
        return cloneBlockRowXml( src, src.cgb[ flat - src.cg.size() - src.cg3.size() ], esc );
    }
    const bool            isType3   = flat >= src.cg.size();
    const rw::CloneGroup& gp        = isType3 ? src.cg3[ flat - src.cg.size() ] : src.cg[ flat ];
    const char* const     exempt    = cloneGroupExemptKind( src.ing, gp );
    const std::string     exemptAt  = exempt ? std::string( " exempt=\"" ) + exempt + "\"" : std::string();
    const unsigned        gid       = flat < src.gidOfGroup.size() ? src.gidOfGroup[ flat ] : 0u;
    const std::string     idiomAttr = cloneIdiomAttrs( isType3 ? src.vx3[ flat - src.cg.size() ] : src.vx[ flat ] );
    std::string           row       = isType3 ? std::format( "<group type=\"3\" gid=\"{}\" tokens=\"{}\" n=\"{}\" similarity=\"{:.2f}\"{}{}>", gid, gp.tokens,
                                                             gp.members.size(), gp.similarity, exemptAt, idiomAttr )
                                              : std::format( "<group type=\"{}\" gid=\"{}\" tokens=\"{}\" n=\"{}\"{}{}>", gp.type, gid, gp.tokens,
                                                             gp.members.size(), exemptAt, idiomAttr );
    for( rw::NodeId id : gp.members )
    {
        const rw::Symbol&      sym = src.ing.symbols[id];
        const std::string_view rp  = src.singleRoot ? rw::sarif::rootRelativeUri( src.ing.files[ sym.fileId ], src.rootPrefix )
                                                    : std::string_view( src.ing.files[ sym.fileId ] );
        row += "<f n=\"" + std::string( rw::escapeXml( sym.name, esc ) ) + "\" p=\"" + std::string( rw::escapeXml( rp, esc ) ) + ":" + std::to_string( sym.line ) + "\"/>";
    }
    return row + "</group>";
}

// The members of the row at FLAT index `flat` (cg's rows, then cg3's, then cgb's): what cochange= tracks for it.
const std::vector<rw::NodeId>& cloneRowMembers( const CloneRowSource& src, std::size_t flat )
{
    if( flat < src.cg.size() )
    {
        return src.cg[ flat ].members;
    }
    flat -= src.cg.size();
    return flat < src.cg3.size() ? src.cg3[ flat ].members : src.cgb[ flat - src.cg3.size() ].members;
}

// ` cochange="500/500"`: the most bytes the attribute can add to a row (both counts are at most kCloneCoChangeWindow), priced into the
// page budget before the history is read, so a page that fit the output ceiling still fits it with the column.
inline constexpr std::size_t kCloneCoChangeAttrMaxBytes = 19;
static_assert( rw::kCloneCoChangeWindow <= 999, "kCloneCoChangeAttrMaxBytes prices three digits per count" );

// cochange= on one rendered row: inserted at the end of its <group …> open tag (no attribute value of that tag holds a '>').
void appendCloneCoChangeAttr( std::string& row, const rw::CloneCoChangeCount& c )
{
    const std::size_t close = row.find( '>' );
    if( close != std::string::npos )
    {
        row.insert( close, std::format( " cochange=\"{}/{}\"", c.together, c.touched ) );
    }
}

// The work tree cochange= is read in: the single root when it sits in a git work tree, else "" (no column, git never asked).
std::string cloneCoChangeRoot( const rw::Config& cfg, bool singleRoot )
{
    std::string root = singleRoot ? std::string( cfg.roots[0] ) : std::string();
    return !root.empty() && rw::hasEnclosingGitRepo( root ) ? root : std::string();
}

// The bytes cochange= may add to each row, priced into the page before the history is read.
std::size_t cloneCoChangeReserve( const std::string& coRoot ) noexcept
{
    return coRoot.empty() ? 0 : kCloneCoChangeAttrMaxBytes;
}

// Read cochange= for the page's rows and add it to each rendered row; the root's cochange_window= / cochange_unread= attribute, or
// "" when there is no work tree (`root` empty). `rowAt` renders a row on demand (a no-op once the pricing did).
template<typename RowAt>
std::string spliceCloneCoChange( const std::string& root, const CloneRowSource& src, std::span<const std::size_t> rows, PageWindow page,
                                 std::vector<std::string>& rowXml, RowAt&& rowAt )
{
    if( root.empty() )
    {
        return {};
    }
    std::vector<std::vector<rw::NodeId>> pageMembers;
    for( std::size_t rowIndex = page.begin; rowIndex < page.end; ++rowIndex )
    {
        pageMembers.push_back( cloneRowMembers( src, rows[ rowIndex ] ) );
    }
    const rw::CloneCoChange coChange = rw::mineCloneCoChange( root, src.ing, pageMembers );
    for( std::size_t rowIndex = page.begin; coChange.read && rowIndex < page.end; ++rowIndex )
    {
        rowAt( rowIndex );
        appendCloneCoChangeAttr( rowXml[ rowIndex ], coChange.rows[ rowIndex - page.begin ] );
    }
    return coChange.read ? std::format( " cochange_window=\"{}\"", coChange.windowCommits )
                         : ( coChange.unread ? std::string( " cochange_unread=\"1\"" ) : std::string() );
}

// PG1 (outputceiling.h): the rows a --clones page prints. MEASURED on GA1 DEV (CL1 census, base 36a95d732): the default page printed
// up to 25,649 characters (gson: 80 rows), over the 24,000 ceiling, and `--offset=K` alone printed EVERY row from K on (gson: 1,658).
// An explicit --limit=N is the caller's page, unchanged. --page-bytes=0 (cli.h wholeAnswerAsked) is every row from --offset. Otherwise
// the page is the verb's own default rows (the two per-list heads on a bare call, everything from K after --offset=K) — and when
// main.cpp's ceiling fit (runMaintenanceViewsServed) found that page over the ceiling, cfg.pageRowBytes is the row budget it chose:
// the page is then the prefix of those rows that fits it, at least one row, so a chain always advances.
template <class RowBytesFn>
rw::PageWindow cloneRowsWindow( const rw::Config& cfg, std::size_t total, std::size_t defaultEnd, RowBytesFn&& rowBytes )
{
    if( cfg.pageLimit > 0 )
    {
        return rw::pageWindow( total, cfg.pageLimit, cfg.pageOffset );
    }
    const std::size_t begin = std::min<std::size_t>( cfg.pageOffset > 0 ? std::size_t( cfg.pageOffset ) : 0, total );
    const std::size_t end   = rw::wholeAnswerAsked( cfg ) || cfg.pageOffset > 0 ? total : std::min( defaultEnd, total );
    if( cfg.pageRowBytes == 0 )
    {
        return rw::PageWindow{ begin, end };
    }
    std::size_t used = 0;
    std::size_t at   = begin;
    for( ; at < end; ++at )
    {
        const std::size_t b = rowBytes( at );
        if( at > begin && used + b > cfg.pageRowBytes )
        {
            break;   // the page already holds a row: stop BEFORE the overflow row
        }
        used += b;
    }
    return rw::PageWindow{ begin, at };
}

// PG1: the next page of a cut --clones answer as one pasteable call ("" when this page reaches the last row): --offset=K, plus the
// caller's --limit=N and --pack-top-n=N (which sizes the per-list heads, and so decides the row order the offset counts in).
inline std::string clonesPageNext( const rw::Config& cfg, std::size_t windowEnd, std::size_t total )
{
    if( windowEnd >= total )
    {
        return {};
    }
    return rw::pagedNext( ( cfg.packTopN > 0 ? "--clones --pack-top-n=" + std::to_string( cfg.packTopN ) : std::string( "--clones" ) ) + crawlScopeFlags( cfg ),
                          cfg.pageLimit, windowEnd );
}

// NEARCLONE-BLOCK: the block rows' sentence, present only when a block row exists (so every other answer keeps its bytes).
inline constexpr const char* kClonesBlockLegend =
    "type=block: two functions share one CONTIGUOUS run of at least 60 normalized tokens over 8+ lines and 3+ statements, though "
    "their whole bodies are not alike (a block pasted inside a bigger function, or one half of a split): tokens= is the run, "
    "share= the run over the smaller body, lines= its line span, and each p= is the line the run STARTS on in that member; "
    "pairs the type 2/3 rows already hold are left out, block rows carry no gid= and stay out of clone_groups/dup_loc/dup_pct; "
    "block= on the root counts them (block_capped=1: the seed list was cut, a floor). ";

// NEARCLONE-BLOCK: block= (and block_capped= when the seed list was cut) on the --clones root, present only with a block row.
std::string cloneBlockRootAttrs( std::size_t blocks, bool capped )
{
    if( blocks == 0 )
    {
        return {};
    }
    return std::format( " block=\"{}\"{}", blocks, capped ? " block_capped=\"1\"" : "" );
}

// The --clones row order over the flat index of `lists` (each list's rows follow the previous lists'): every list's first `cap`
// rows in list order (the bare page), then every list's rest. A permutation of the flat index: each group at exactly one row.
std::vector<std::size_t> cloneRowOrder( std::initializer_list<std::size_t> lists, std::size_t cap )
{
    std::vector<std::size_t> rows;
    for( const bool heads : { true, false } )
    {
        std::size_t flat = 0;
        for( const std::size_t n : lists )
        {
            const std::size_t keep = std::min( cap, n );
            for( std::size_t i = heads ? 0 : keep; i < ( heads ? keep : n ); ++i )
            {
                rows.push_back( flat + i );
            }
            flat += n;
        }
    }
    return rows;
}

int emitClonesReport( const rw::Config& cfg, const rw::IngestResult& ing )
{
    using namespace rw;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         clnSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  clnRootPrefix = clnSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  clnRootEsc;
    const std::string  clnRootAttr   = clnSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], clnRootEsc ) ) + "\"" ) : std::string();

    const std::vector<CloneGroup> cg  = findClones( ing, kCloneExactMinTokens );   // the floor qd's duplication kind gates at
    Type3Stats                    t3Stats;   // pairCapHit: the Type-3 pair cap fired, so counts_floor= / type3_capped= ride
    const std::vector<CloneGroup> cg3 = findClonesType3( ing, kCloneGappedListMinTokens, &t3Stats );   // gapped near-misses (excludes exact = Type-1/2)
    bool                          blockCapped = false;
    const std::vector<CloneGroup> cgb = findClonesBlock( ing, cg3, &blockCapped );   // NEARCLONE-BLOCK: shared blocks (excludes cg3's pairs)
    const int                     cap = cfg.packTopN > 0 ? cfg.packTopN : 40;

    // IDIOM CLASS (cloneidiom.h): a read-only pass over the members of the groups already found. It only
    // ANNOTATES, and it is indexed in lockstep with cg / cg3.
    const std::vector<CloneIdiomVerdict> vx  = classifyCloneGroupIdioms( ing, cg );
    const std::vector<CloneIdiomVerdict> vx3 = classifyCloneGroupIdioms( ing, cg3 );

    // §P8: the root said groups="36" type3="108" while 76 <group> rows followed — NEITHER attribute was the
    // row count, because each list is capped independently. The emission order (all Type-1/2 rows, then all
    // Type-3 rows) is one flat, deterministic row stream, so address it with ONE flat index — [0,cg.size())
    // selects a Type-1/2 group, [cg.size(),…) a Type-3 one — and let both the historic per-list cap and
    // --limit/--offset window the same list:
    //   default (no --limit) — the two per-list caps, i.e. the pre-§P8 rows, byte for byte;
    //   --limit/--offset     — a window over the WHOLE stream, so page N+1 continues page N across the
    //                          Type-1/2 → Type-3 seam instead of restarting inside the second list.
    //
    // 2026-09-24 (cut-fix correctness): the bare run served cg[0,cap) + cg3[0,cap) and said next_offset=keep12+keep3,
    // but the paged stream was cg THEN cg3 — so on a repo with more than `cap` Type-1/2 groups, --offset=80 landed at
    // cg[80] and cg[cap,80) was never served by any page. The stream is now ordered so that the bare run IS its prefix:
    // the two per-list heads first (the bare rows, byte for byte), then each list's tail. Every row sits at exactly one
    // index, so walking next_offset from the bare run returns every group exactly once. `flat` (the cg-then-cg3 index)
    // is unchanged — gid= and the idiom verdicts are still looked up through it; only the ROW ORDER moved.
    // NEARCLONE-BLOCK: the block rows are a third list after both, in the flat index and in each half of the row order.
    const bool                     clonePaging = cfg.pageLimit > 0 || cfg.pageOffset > 0;
    const std::size_t              keepCap     = std::size_t( cap > 0 ? cap : 0 );
    const std::vector<std::size_t> rows        = cloneRowOrder( { cg.size(), cg3.size(), cgb.size() }, keepCap );
    const std::size_t              bareRows    = std::min( keepCap, cg.size() ) + std::min( keepCap, cg3.size() ) + std::min( keepCap, cgb.size() );
    ASSUME( rows.size() == cg.size() + cg3.size() + cgb.size() );   // a permutation of the flat stream: every group at exactly one row

    // The denominator is honest either way: every group that EXISTS, not just the kept ones.
    const std::size_t cloneTotal = rows.size();
    char              cpab[ kPageDisclosureCap ];

    std::size_t exemptGroupCount = 0;   // over ALL groups (cloneGroupExemptKind above)
    for( const std::vector<CloneGroup>* list : { &cg, &cg3, &cgb } )
    {
        exemptGroupCount += std::size_t( std::ranges::count_if( *list, [ & ]( const CloneGroup& gp ) { return cloneGroupExemptKind( ing, gp ) != nullptr; } ) );
    }
    const CloneIdiomTally idiomTally = tallyCloneIdioms( vx, vx3 );   // over ALL groups, like exempt_groups=

    // §A8.1: total= (new) is ALWAYS the true row total (groups+type3-group-count), unpaged included — see
    // cloneUnpagedTotalAttr() above for why it is skipped when paging is active (pageDisclosure already
    // owns total= there; two attributes of the same name would break XML well-formedness).
    // P0-6: the pair graph, resolved into components, and the corpus priced in LOC. Computed over the FULL
    // detector output (cg + cg3), never the displayed window — a summary that shrank with --limit would be
    // a paging artefact, not a measurement.
    const CloneGrouping grouping = groupClones( ing, cg, cg3 );
    // PG1: the page, byte-budgeted on the rows it will print (cloneRowsWindow above); rendered once, printed as priced.
    std::vector<char>          esc;
    const CloneRowSource       rowSrc{ ing, cg, cg3, cgb, vx, vx3, grouping.gidOfGroup, clnSingleRoot, clnRootPrefix };
    std::vector<std::string>   rowXml( rows.size() );
    const auto                 rowAt = [ & ]( std::size_t rowIndex ) -> const std::string&
    {
        if( rowXml[ rowIndex ].empty() )
        {
            rowXml[ rowIndex ] = cloneRowXml( rowSrc, rows[ rowIndex ], esc );
        }
        return rowXml[ rowIndex ];
    };
    // cochange= (clonecochange.h): read only for the page's rows, after the page is chosen, so its bytes are priced up front.
    const std::string          coRoot    = cloneCoChangeRoot( cfg, clnSingleRoot );
    const std::size_t          coReserve = cloneCoChangeReserve( coRoot );
    const PageWindow           clonePage = cloneRowsWindow( cfg, rows.size(), bareRows, [ & ]( std::size_t rowIndex ) { return rowAt( rowIndex ).size() + coReserve; } );
    const std::string          coRootAttr = spliceCloneCoChange( coRoot, rowSrc, rows, clonePage, rowXml, rowAt );

    rw::emitTo( stdout, "<!-- ripwire clones: function bodies with similar normalized token streams (identifiers/literals normalized, so renamed copies match). type=2 exact/renamed (Type-1/2); type=3 gapped near-miss (an inserted/changed statement, similarity in [0.80,1.0)). Reuse don't reimplement; a fix to one likely belongs in all. groups= and type3= are the two GROUP-TYPE totals (each capped independently, so neither is the row count); total= is the true row total (groups + type3-group-count) and is ALWAYS present, paged or not; shown= is the number of group rows that follow this run. capped=\"1\" means rows were dropped. exempt= on a group ⇒ every member is on a path the quality-delta verb's duplication kind deliberately ignores (fixture dirs / shell test-runners repeat boilerplate by convention) — a fact here, never a gate there; exempt_groups= counts them over ALL groups. idiom= on a group names the RECOGNIZED SHAPE every one of its members classifies to, from a CLOSED set of five: threshold-ladder (a chain of if-compare-return and nothing else), switch-name-table (a switch whose every arm is a label plus a literal return), builder-chain (a param-struct initializer chain), one-statement (a body of one return statement, leading EXPECTS/ASSUME/DASSERT/VALIDATE asserts aside), call-sequence (a body of call statements and nothing else). demoted=\"1\" additionally means the quality-delta verb's duplication kind reports this group as minor rather than gating on it, which happens only when the WHOLE conjunction holds: every member the same recognized idiom, no two members sharing a single non-keyword identifier, no two members sharing an enclosing context (file plus scope), and the group under 80 normalized tokens. For one-statement and call-sequence the shared-identifier test leaves out each member's own parameter names, every std:: chain and standard container/string words (size, empty, begin, end, find, rfind, substr, npos, front, back, data, first, second, starts_with, ends_with, contains), and a pair whose bodies are identical once each member's parameters are renamed never demotes. Five cross-domain bucketing ladders that share only the idiom are noise; two ladders over the same enum, or two in one namespace, are a copy. The idiom name is printed precisely so a human can overrule the demotion by reading the members: a demoted row is annotated, never removed. idiom_groups= and demoted_groups= count each of those over ALL groups. FLOOR on the classifier, since a silence here would read as coverage: the shape is read off the body's TOKEN stream and not a parse tree, so a macro-assembled body classifies as whatever its raw tokens spell; the table arm models case-labelled switches only; and builder-chain models the field-assignment spelling, not the fluent chained-call one. gid= on a row is its CLONE COMPONENT: the Type-3 pass reports PAIRS, so three functions that are all near-copies of each other arrive as three rows of two; rows sharing a gid are one cluster, and clone_groups= counts the clusters (union-find over the pair graph, over ALL detected rows, not just the shown ones). dup_pct=duplicated-LOC/total-LOC as a percentage, where duplicated-LOC sums, per cluster, every member's loc EXCEPT the largest member's (one instance is the code you keep, the rest is the redundancy — so a 3-clone cluster counts its lines TWICE) and total-LOC is every function/method body the detector considered; dup_loc= and total_loc= are those two operands. counts_floor=\"1\" type3_capped=\"1\" (present only on a run where the Type-3 pair cap fired): a dropped pair is a cluster left unmerged — clone_groups/dup_loc/dup_pct are floors, never totals. A page without an explicit limit is also cut to stay under the 24,000-character output ceiling; next= on a cut page is the next page as one pasteable call, and the pages in turn hold every group once (page-bytes=0, the flag, is every group in one answer). raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it). cochange=\"C/T\" on a row (a git work tree only): over the last cochange_window= first-parent commits, T changed the lines of at least one member and C of two or more, so C/T is how often the copies were edited in step; a report, never a gate. Lines are tracked back from the working tree (uncommitted edits are not counted; the commit that wrote all of a member's lines is its birth, not an edit), a member's tracking ends where its lines were born or its file was renamed, and a merged branch counts as its one merge commit, so both counts are floors. cochange_unread=\"1\": git was asked and did not answer, so no row carries cochange=. {}-->{}", cgb.empty() ? "" : kClonesBlockLegend, rw::rootRelPathsLegend( clnSingleRoot ) );
    rw::emitTo( stdout, "<clones groups=\"{}\" type3=\"{}\"{} exempt_groups=\"{}\" idiom_groups=\"{}\" demoted_groups=\"{}\" clone_groups=\"{}\" dup_loc=\"{}\" total_loc=\"{}\" dup_pct=\"{:.1f}\"{}{}{}{}>",
                 cg.size(), cg3.size(),
                 // M2: pageDisclosure's paging half (which spells total= itself) now also rides on a CUT bare run,
                 // so the verb's own total= yields to it whenever that half is active — never two total= on one root.
                 cloneUnpagedTotalAttr( clonePaging || computePageDisclosure( clonePage.end - clonePage.begin, cloneTotal, clonePage.end,
                                                                             cfg.pageLimit, cfg.pageOffset, true ).paging,
                                        cloneTotal ).c_str(), exemptGroupCount,
                 idiomTally.classified, idiomTally.demoted,
                 grouping.componentCount,
                 static_cast<unsigned long long>( grouping.duplicatedLoc ), static_cast<unsigned long long>( grouping.totalLoc ),
                 cloneDuplicationPercent( grouping ),
                 t3Stats.pairCapHit ? " counts_floor=\"1\" type3_capped=\"1\"" : "",
                 cloneBlockRootAttrs( cgb.size(), blockCapped ),
                 pageDisclosure( cpab, sizeof( cpab ), clonePage.end - clonePage.begin, cloneTotal, clonePage.end,
                                 cfg.pageLimit, cfg.pageOffset, true ),
                 coRootAttr + clnRootAttr + rw::nextAttrXml( clonesPageNext( cfg, clonePage.end, rows.size() ) ) );
    for( std::size_t rowIndex = clonePage.begin; rowIndex < clonePage.end; ++rowIndex )
    {
        const std::string& row = rowAt( rowIndex );
        std::fwrite( row.data(), 1, row.size(), stdout );
    }
    rw::emitTo( stdout, "</clones>" );
    return 0;
}


// §P11.3: the worst-function lookup for one --hotspots row, isolated so the row-emission loop inside the
// already-oversized runMaintenanceViews dispatcher gains a function CALL, not another decision point.
struct HotspotWorstFn { const char* name; std::uint32_t line; };
inline HotspotWorstFn hotspotWorstFnOf( const rw::IngestResult& ing, rw::NodeId worstSym )
{
    if( worstSym == rw::kNoNode )
    {
        return { "", 0 };
    }
    const rw::Symbol& s = ing.symbols[ worstSym ];
    return { s.name.c_str(), s.line };
}

// The per-file facts one --hotspots row is built from, gathered in one pass over the symbol table and hoisted out of
// runMaintenanceViews so the dispatcher gains a call, not the loop's decision points.
//
// EXTENT HONESTY (src/extentsuspect.h): a function whose extent failed a containment check is EXCLUDED from ccx=,
// fn_loc=, over_bar=, score= and top=, and counted instead in suspectSyms. Ranking by a number the tool itself flags
// as a recovery artifact would state an ordering the tool cannot support (METHODOLOGY §9: "neither may lie").
//
// fnLoc is the SIZE the complexity sum is drawn from: the physical lines of the same trusted functions and methods
// ccxSum adds up (Symbol::loc), so the size-only sibling ranking and the complexity ranking measure one population.
// overBar counts those functions at or over quality::kCcxBar, the absolute bar --quality-delta judges against (Q6:
// a fixed cutoff transferred across populations; a repo-relative z-score did not, so no relative threshold here).
struct HotspotFileFacts
{
    std::vector<std::uint64_t> ccxSum;
    std::vector<std::uint64_t> fnLoc;
    std::vector<std::uint32_t> worstCcx;
    std::vector<rw::NodeId>    worstSym;
    std::vector<std::uint32_t> suspectSyms;
    std::vector<std::uint32_t> overBar;
};

inline HotspotFileFacts hotspotFileFactsOf( const rw::IngestResult& ing )
{
    const std::size_t fileCount = ing.files.size();
    HotspotFileFacts  facts{ std::vector<std::uint64_t>( fileCount, 0 ), std::vector<std::uint64_t>( fileCount, 0 ),
                             std::vector<std::uint32_t>( fileCount, 0 ), std::vector<rw::NodeId>( fileCount, rw::kNoNode ),
                             std::vector<std::uint32_t>( fileCount, 0 ), std::vector<std::uint32_t>( fileCount, 0 ) };
    for( const rw::Symbol& s : ing.symbols )
    {
        if( s.kind != rw::SymKind::Function && s.kind != rw::SymKind::Method )
        {
            continue;
        }
        if( s.extentSuspect != 0 )
        {
            ++facts.suspectSyms[ s.fileId ];
            continue;
        }
        facts.ccxSum[ s.fileId ] += s.ccx;
        facts.fnLoc[ s.fileId ]  += s.loc;
        facts.overBar[ s.fileId ] += s.ccx >= rw::quality::kCcxBar ? 1u : 0u;
        if( s.ccx > facts.worstCcx[ s.fileId ] )
        {
            facts.worstCcx[ s.fileId ] = s.ccx;
            facts.worstSym[ s.fileId ] = s.id;
        }
    }
    return facts;
}

// R14/Q1 — the SIBLING rankings. Over the ranked population (`order`: files with both churn and complexity, already
// sorted by score), each row's competition rank by churn alone and by function size alone, and Spearman's rho between
// the score ranking and each sibling. A rho near 1 says the headline ranking is mostly that sibling; the reader decides
// which ranking to act on, because the evidence on whether complexity adds to size and churn is mixed.
struct HotspotSiblings
{
    std::vector<std::uint32_t> rankChurn;   // per position in `order`
    std::vector<std::uint32_t> rankLoc;     // per position in `order`
    std::vector<std::uint32_t> topChurn;    // positions in `order`, churn-descending (ties by score position)
    std::vector<std::uint32_t> topLoc;      // positions in `order`, fn_loc-descending (ties by score position)
    std::optional<double>      rhoChurn;
    std::optional<double>      rhoLoc;
    std::span<const std::uint32_t> order;   // the score ranking these ranks index (fileIds), and the two measures, as
    std::span<const std::uint32_t> churn;   // views of the caller's per-file vectors: the sibling heads read them back
    std::span<const std::uint64_t> fnLoc;
};

inline HotspotSiblings hotspotSiblingsOf( std::span<const std::uint32_t> order, std::span<const std::uint32_t> churn,
                                          std::span<const std::uint64_t> fnLoc, std::span<const std::uint64_t> ccxSum )
{
    std::vector<std::uint64_t> byScore, byChurn, byLoc;
    byScore.reserve( order.size() );
    byChurn.reserve( order.size() );
    byLoc.reserve( order.size() );
    for( const std::uint32_t f : order )
    {
        byScore.push_back( std::uint64_t( churn[f] ) * ccxSum[f] );
        byChurn.push_back( churn[f] );
        byLoc.push_back( fnLoc[f] );
    }
    return { rw::rankcorr::competitionRanksDesc( byChurn ), rw::rankcorr::competitionRanksDesc( byLoc ),
             rw::rankcorr::orderDesc( byChurn ), rw::rankcorr::orderDesc( byLoc ),
             rw::rankcorr::spearman( byScore, byChurn ), rw::rankcorr::spearman( byScore, byLoc ), order, churn, fnLoc };
}

// The root's sibling attributes: ccx_bar= always (the bar over_bar= counts against), churn_rho=/loc_rho= when defined.
inline std::string hotspotSiblingRootAttrs( const HotspotSiblings& sib )
{
    std::string out = std::format( " ccx_bar=\"{}\"", rw::quality::kCcxBar );
    if( sib.rhoChurn )
    {
        out += std::format( " churn_rho=\"{:.2f}\"", *sib.rhoChurn );
    }
    if( sib.rhoLoc )
    {
        out += std::format( " loc_rho=\"{:.2f}\"", *sib.rhoLoc );
    }
    return out;
}

// One row's sibling attributes: fn_loc= churn_rk= loc_rk= always, over_bar= when at least one function is at the bar.
inline std::string hotspotSiblingRowAttrs( const HotspotSiblings& sib, std::size_t position, std::uint64_t fnLoc, std::uint32_t overBar )
{
    std::string out = std::format( " fn_loc=\"{}\" churn_rk=\"{}\" loc_rk=\"{}\"", fnLoc, sib.rankChurn[ position ], sib.rankLoc[ position ] );
    if( overBar > 0 )
    {
        out += std::format( " over_bar=\"{}\"", overBar );
    }
    return out;
}

inline constexpr std::size_t kHotspotSiblingTopK = 10;   // the head of each sibling ranking the answer always lists

// The sibling heads a reader cannot see on this page: of each sibling ranking's top kHotspotSiblingTopK, the files whose
// score position falls outside [pageBegin, pageEnd), as <s by="churn|loc" r= hr= p= churn= fn_loc=/>. Rows on the page
// already carry churn_rk=/loc_rk=, so the page plus these elements IS each sibling's head, whatever the page shows.
inline void emitHotspotSiblingHeads( const HotspotSiblings& sib, std::size_t pageBegin, std::size_t pageEnd,
                                     const std::function<std::string( std::uint32_t )>& pathOf )
{
    const auto emitHead = [ & ]( const char* by, const std::vector<std::uint32_t>& head, const std::vector<std::uint32_t>& rank )
    {
        const std::size_t k = std::min( kHotspotSiblingTopK, head.size() );
        for( std::size_t j = 0; j < k; ++j )
        {
            const std::uint32_t position = head[j];
            if( position >= pageBegin && position < pageEnd )
            {
                continue;
            }
            const std::uint32_t f = sib.order[ position ];
            rw::emitTo( stdout, "<s by=\"{}\" r=\"{}\" hr=\"{}\" p=\"{}\" churn=\"{}\" fn_loc=\"{}\"/>", by, rank[ position ], position + 1, pathOf( f ),
                        sib.churn[f], sib.fnLoc[f] );
        }
    };
    emitHead( "churn", sib.topChurn, sib.rankChurn );
    emitHead( "loc", sib.topLoc, sib.rankLoc );
}

// §A9.3 — the two --cochange legends, hoisted out of runMaintenanceViews. They state the SAME predicate
// (dependency-capable = both sides could carry a static dependency at all: source languages yes; sh, md,
// json, ruby and binary/unknown files no — §P9.4's, shared with <health dep_files=>), so they belong beside
// each other where a reader can see they agree, not 60 lines apart inside a 180-branch dispatcher.
// §B7.6 (CA4): both forms emit together= and deg= on every row and NEITHER legend defined together=; the
// only deg= gloss lived in the per-file legend and its denominator is WRONG for the pair form — per-file
// deg is n/commits(the probed file), pair deg is n/min(commits(a), commits(b)), so the same attribute name
// carries two different fractions and the repo-wide reader was handed the other form's definition or none.
// Each legend now defines the pair it actually prints, in the words of its own denominator. §B11.5: window=
// is new on this verb — its two churn siblings have always stamped the window they mined and this one, whose
// numbers are ENTIRELY mined from that window, published nothing, so the 18-month default was readable only
// by reading the source.
inline constexpr const char* kCochangeRepoLegend =
    "<!-- ripwire cochange: file pairs that change together in git but share no transitive static dependency (surprising=1) = hidden coupling. "
    "together= is the number of commits in window= that touched BOTH files (3 or more, or the pair is not reported); "
    "deg= is that count over the commit count of the LESS-CHANGED of the two files, so 1.00 means the quieter file never changed without the other. "
    "conf_ab= is that same fraction over a='s OWN commit count and conf_ba= over b='s, which is the asymmetric form: "
    "conf_ab=1.00 means a never changed without b. deg= is by construction the larger of the two, and driver= names which side it came from "
    "(\"a\" or \"b\") — the file whose changes most reliably imply the other's, and therefore the one to look at first. "
    "driver= is OMITTED when the two directions are equal, because a tie is not a finding. "
    "recur= is how many of sub_windows= the pair actually co-changed in: the mined window is cut into that many equal-COMMIT-COUNT slices "
    "(not equal time — a calendar slice can hold 400 commits or 4), so recur=1 at any together= is one burst of activity and not a persistent "
    "coupling, which is the distinction a single window cannot make. sub_windows= is the denominator and is never omitted; it is smaller than "
    "the nominal 3 only when the window holds fewer commits than that. min_recur= appears when cochange-recur=K (the flag) filtered the rows, so a short "
    "list is explained rather than silent. "
    "window= is the mining window: the default 18 months, or the since=REV|DATE value when one resolved. "
    "surprising= is only defined where BOTH sides could carry a static dependency at all, and that is a PAIR "
    "question, not a per-file one: both sides must be dependency-capable (the set deps <health dep_langs=> "
    "names) AND resolve in the SAME dialect, because a shell script cannot source a C++ translation unit and "
    "an #include cannot name a shell script. md, json, toml, yaml and binary/unknown files are capable of "
    "nothing; sh, rb, lua and ex became "
    "capable at parser version 81 and each answers only its own kind. A pair that fails either half keeps its "
    "row and carries dep_capable=0 instead, because for it \"shares no static dependency\" is vacuously true "
    "rather than evidence. raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it) -->";

inline constexpr const char* kCochangeFileLegend =
    "<!-- ripwire cochange: when you edit this file, git history says you also edit these (surprising=1 => no transitive #include either way). "
    "together= is the number of commits in window= that touched BOTH this file and the partner (floor= or more, or the partner is not reported); "
    "floor= is that support floor, 3 shared commits; floor_tail=corroborated: one file is one seed, so the list is filled to 10 with partners "
    "sharing 2 commits that are corroborated, below every 3-commit row; why= says which: support (3+), confidence (in at least half this file's commits) "
    "or link (an include, import or call edge either way, a test-of pair, or the same directory of 20 files or fewer); "
    "deg= is that count over commits=, THIS file's own commit count — a different denominator from the repo-wide pair form, which divides by the less-changed side. "
    "deg= is therefore already DIRECTIONAL here (this file => partner: of your commits, the fraction that also touched the partner); conf_rev= is the other direction, "
    "that same count over the PARTNER's own commit count. deg=1.00 means you never touch this file alone; conf_rev=1.00 means the partner never moves without you. "
    "recur= is how many of sub_windows= equal-COMMIT-COUNT slices of window= the pair actually co-changed in, so recur=1 is one burst rather than a standing coupling; "
    "sub_windows= is that denominator and min_recur= appears when cochange-recur=K (the flag) filtered the list. "
    "window= is the mining window: the default 18 months, or the since=REV|DATE value when one resolved. "
    "surprising= is only defined where BOTH sides could carry a static dependency at all (the dependency-capable "
    "predicate deps <health dep_files=> uses); a pair with a dep-incapable side carries dep_capable=0 instead. raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it) -->";

// §CLIO — --cochange-groups' own legend. Mo/Cai/Kazman's Modularity Violation Group is the minimal set of
// GROUPS covering all violating pairs (f_core, f_j), not a pair list: "X co-changes with {A,B,C}, none of
// which it depends on" is one row that names the file to fix, where three pair rows leave the actionable
// part implicit. The minimal cover is set cover and set cover is NP-hard, so what ships is the greedy
// approximation — and the legend says so rather than letting groups= read as a proven minimum. Honesty
// rule #3: a number that cannot be a minimum must not be spelled like one.
inline constexpr const char* kCochangeGroupLegend =
    "<!-- ripwire cochange groups: the surprising=1 violating pairs, collapsed around the file each group names. "
    "core= is the file to look at; each <f p=> under it is a partner it co-changes with and has no transitive static dependency on, "
    "so one group replaces its partners= pair rows. together=/recur=/conf_core= are that pair's own numbers: together= is the shared commit count, "
    "recur= how many of sub_windows= equal-commit-count slices of window= it recurs in, and conf_core= is conf(core => partner) — of the CORE's commits, "
    "the fraction that also touched this partner. groups= is a GREEDY cover, not a proven minimal one (minimum set cover is NP-hard): it is an upper "
    "bound on the smallest number of groups, and repeatedly picking the file covering the most still-uncovered pairs is what produced it. "
    "pairs_covered= is the total membership count and equals the number of surprising=1 pairs, because every violating pair lands in exactly one group. "
    "min_recur= appears when cochange-recur=K (the flag) filtered the pairs BEFORE they were grouped. "
    "Pairs that are not surprising=1, and pairs with a dep-incapable side (dep_capable=0), are not violations and are absent here — "
    "drop the cochange-groups flag for the full pair list. raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it) -->";

// §CLIO — min_recur= is emitted by all three --cochange exits and was built three times. One builder, so a
// later edit cannot teach one exit a spelling the others do not use (§P9.1's lesson, one attribute over).
// Returns `buf` so it drops straight into a printf argument list; empty string when the filter is off.
inline const char* coMinRecurAttr( char* buf, std::size_t cap, int minRecur )
{
    buf[ 0 ] = '\0';
    if( minRecur > 0 )
    {
        rw::formatTo( buf, cap, " min_recur=\"{}\"", minRecur );
    }
    return buf;
}

// multi-root §5: churn, co-change and ownership are mined from EVERY workspace root, so ONE depth-limited root qualifies
// the merged answer (shallow="1") — probing the primary root alone left a full primary + shallow secondary unqualified.
// `onlyRoot` narrows the probe to the one root a symbol-scoped run mines (--owners=SYM: the symbol's file's root).
inline bool anyMinedRootShallow( const std::string& root, bool multiRoot, const std::vector<rw::WorkspaceRoot>& ws,
                                 std::uint32_t onlyRoot = UINT32_MAX )
{
    if( !multiRoot )
    {
        return rw::gitstamp::isShallow( root );
    }
    for( std::uint32_t r = 0; r < ws.size(); ++r )
    {
        if( ( onlyRoot == UINT32_MAX || onlyRoot == r ) && rw::gitstamp::isShallow( ws[r].arg ) )
        {
            return true;
        }
    }
    return false;
}

// The failure paths' twin of anyMinedRootShallow: the shallow-history cause of the first mined root that has one, or ""
// when none does. Mining reads every workspace root, so a full primary next to a shallow secondary that mined nothing
// must name the shallow root, not "git unavailable" (the probe read the primary alone). On a multi-root run the cause
// is prefixed with the root it was found on.
inline std::string minedRootShallowCause( const std::string& root, bool multiRoot, const std::vector<rw::WorkspaceRoot>& ws,
                                          std::uint32_t onlyRoot = UINT32_MAX )
{
    if( !multiRoot )
    {
        return rw::gitstamp::shallowHistoryCause( root );
    }
    for( std::uint32_t r = 0; r < ws.size(); ++r )
    {
        if( onlyRoot != UINT32_MAX && onlyRoot != r )
        {
            continue;
        }
        if( std::string why = rw::gitstamp::shallowHistoryCause( ws[r].arg ); !why.empty() )
        {
            return "workspace root " + ws[r].arg + ": " + why;
        }
    }
    return {};
}

// §CLIO — one repo-wide co-change pair, and the document that renders them. `PR` used to be a struct local
// to the --cochange branch; it moved out with the loop for the same reason the legends and the group form did.
struct CoPairRow { std::uint32_t a, b, n; double deg, confAb, confBa; std::uint32_t recur; bool surprising; bool depCapable; std::uint32_t noEdgeLangs = 0; };

inline void emitCochangePairs( const rw::IngestResult& ing, const rw::Config& cfg, const std::vector<CoPairRow>& prs,
                               const std::string& windowLabel, std::uint32_t subWindows, const char* minRecAttr,
                               int cap, const std::string& root, bool coShallow )
{
    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( rw::escapeXml( s, esc ) ); };
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         coSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  coRootPrefix = coSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    const std::string  coRootAttr   = coSingleRoot ? ( " root=\"" + ex( cfg.roots[0] ) + "\"" ) : std::string();

    // §P8: this is the verb the audit caught red-handed — pairs="363" with 30 rows, and --limit=3 still
    // emitted all 30, so a paging loop re-read page 0 forever. The window is honest now, and shown= /
    // capped= reconcile pairs= against the rows that follow even with no --limit at all.
    const rw::PageWindow prpw = rw::pageWindow( prs.size(), rw::effectiveRowCap( cfg.pageLimit, cap ), cfg.pageOffset );
    char                 prab[ 192 ];
    rw::emitTo( stdout, "{}{}{}{}{}", kCochangeRepoLegend, rw::kAtStampLegend, rw::rootRelPathsLegend( coSingleRoot ), rw::gitstamp::shallowLegend( coShallow ),
                 rw::cochangeNoFileEdgesLegend( std::any_of( prs.begin() + prpw.begin, prs.begin() + prpw.end, []( const CoPairRow& pr ) { return pr.noEdgeLangs != 0; } ) ) );   // sweep: ditto
    rw::emitTo( stdout, "<cochange pairs=\"{}\" window=\"{}\" sub_windows=\"{}\"{}{}{}{}{}>", prs.size(), windowLabel.c_str(), subWindows, minRecAttr,
                 rw::pageDisclosure( prab, sizeof( prab ), prpw.end - prpw.begin, prs.size(), prpw.end,
                                     cfg.pageLimit, cfg.pageOffset, true ),
                 // R-E fix (2026-08-19): root= sits BEFORE at=, never after. at= stays the LAST attribute on
                 // every git-mined report root — the r26-stamp placement rule --owners' own emitter comment
                 // states and ownerscheck.sh's "at= is still the last attribute" arm is the record of. root=
                 // is a path-interpretation attribute and belongs with the identifying ones, which is also the
                 // slot --grep already puts it in. The first R-E landing appended it and displaced the stamp.
                 coRootAttr.c_str(),
                 rw::gitstamp::shallowAttr( coShallow ),
                 rw::gitstamp::atAttr( root ).c_str()  );   // §P8: same anchor as the per-file path above
    for( std::size_t pairIndex = prpw.begin; pairIndex < prpw.end; ++pairIndex )
    {
        const CoPairRow& pr = prs[ pairIndex ];
        // §CLIO driver=: the antecedent of the stronger rule. A TIE emits nothing — breaking it by fiat
        // would hand the reader a claim the history does not make.
        const char* driverAttr = ( pr.confAb > pr.confBa ) ? " driver=\"a\""
                               : ( pr.confBa > pr.confAb ) ? " driver=\"b\""
                                                           : "";
        const std::string_view ra = coSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ pr.a ], coRootPrefix ) : std::string_view( ing.files[ pr.a ] );
        const std::string_view rb = coSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ pr.b ], coRootPrefix ) : std::string_view( ing.files[ pr.b ] );
        rw::emitTo( stdout, "<pair a=\"{}\" b=\"{}\" together=\"{}\" deg=\"{:.2f}\" conf_ab=\"{:.2f}\" conf_ba=\"{:.2f}\"{} recur=\"{}\"{}/>",
                     ex( ra ).c_str(), ex( rb ).c_str(),
                     pr.n, pr.deg, pr.confAb, pr.confBa, driverAttr, pr.recur,
                     std::string( rw::coPairAttr( pr.depCapable, pr.surprising ) ) + rw::noFileEdgesAttrXml( pr.noEdgeLangs ) );
    }
    rw::emitTo( stdout, "</cochange>" );
}

// §CLIO — the --cochange-groups document, hoisted out of runMaintenanceViews for the reason the legends
// above were: a 180-branch dispatcher is not where a rendering loop belongs, and the group form's own
// disclosure rules (cover="greedy", pairs_covered= reconciling with the membership rows, conf_core= fixed
// to the core's direction) are easier to check when they sit together. Pure output: the cover is already
// computed by gitmine.h's cochangeViolationGroups, and `viol` is the vector its members index into.
// What rides on the root beside the cover: min_recur=, and (arch-honest) the pairs that left the cover because surprising= is unknown for them
// (a Go side with no observed edge): `unknownPairs` of them, in the languages `unknownLangs` names. Both absent at their zero.
struct CoGroupsRootExtras
{
    const char*   minRecAttr   = "";
    std::size_t   unknownPairs = 0;
    std::uint32_t unknownLangs = 0;
};
inline void emitCochangeGroups( const rw::IngestResult& ing, const rw::Config& cfg,
                                const std::vector<rw::CoViolation>& viol, const std::vector<rw::CoGroup>& groups,
                                const std::string& windowLabel, std::uint32_t subWindows, const CoGroupsRootExtras& extras,
                                int cap, const std::string& root, bool cgShallow )
{
    const char* const        minRecAttr   = extras.minRecAttr;
    const std::size_t        unknownPairs = extras.unknownPairs;
    const std::uint32_t      unknownLangs = extras.unknownLangs;
    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( rw::escapeXml( s, esc ) ); };
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         cgSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  cgRootPrefix = cgSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    const std::string  cgRootAttr   = cgSingleRoot ? ( " root=\"" + ex( cfg.roots[0] ) + "\"" ) : std::string();

    const rw::PageWindow gpw = rw::pageWindow( groups.size(), rw::effectiveRowCap( cfg.pageLimit, cap ), cfg.pageOffset );
    char                 gab[ 192 ];
    std::size_t          coveredTotal = 0;
    for( const rw::CoGroup& g : groups )
    {
        coveredTotal += g.members.size();
    }
    // arch-honest: pairs that left the cover because surprising= is unknown for them (a Go side, no observed edge). Present-only.
    const std::string unknownAttr = unknownPairs != 0 ? rw::noFileEdgesAttrXml( unknownLangs ) + rw::countAttrXmlOrEmpty( "unknown_pairs", unknownPairs ) : std::string();
    rw::emitTo( stdout, "{}{}{}{}{}", kCochangeGroupLegend, rw::cochangeGroupsNoFileEdgesLegend( unknownPairs != 0 ), rw::kAtStampLegend, rw::rootRelPathsLegend( cgSingleRoot ), rw::gitstamp::shallowLegend( cgShallow ) );
    rw::emitTo( stdout, "<cochange groups=\"{}\" pairs_covered=\"{}\" cover=\"greedy\" window=\"{}\" sub_windows=\"{}\"{}{}{}{}{}{}>",
                 groups.size(), coveredTotal, windowLabel.c_str(), subWindows, minRecAttr, unknownAttr.c_str(),
                 rw::pageDisclosure( gab, sizeof( gab ), gpw.end - gpw.begin, groups.size(), gpw.end,
                                     cfg.pageLimit, cfg.pageOffset, true ),
                 cgRootAttr.c_str(),                        // R-E fix: root= before at= — at= stays LAST (r26)
                 rw::gitstamp::shallowAttr( cgShallow ),
                 rw::gitstamp::atAttr( root ).c_str() );
    for( std::size_t gi = gpw.begin; gi < gpw.end; ++gi )
    {
        const rw::CoGroup&     g  = groups[ gi ];
        const std::string_view rc = cgSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ g.core ], cgRootPrefix ) : std::string_view( ing.files[ g.core ] );
        rw::emitTo( stdout, "<group core=\"{}\" partners=\"{}\">", ex( rc ).c_str(), g.members.size() );
        for( std::size_t vi : g.members )
        {
            const rw::CoViolation& v       = viol[ vi ];
            const std::uint32_t    partner = ( v.a == g.core ) ? v.b : v.a;
            // conf_core= is always conf(core => partner): the group's subject IS the core, so the direction is
            // fixed by the row rather than left for the reader to infer from an a/b ordering this form never prints.
            const double            confCore = ( v.a == g.core ) ? v.confA : v.confB;
            const std::string_view  rp       = cgSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ partner ], cgRootPrefix ) : std::string_view( ing.files[ partner ] );
            rw::emitTo( stdout, "<f p=\"{}\" together=\"{}\" recur=\"{}\" conf_core=\"{:.2f}\"/>",
                         ex( rp ).c_str(), v.together, v.recur, confCore );
        }
        rw::emitTo( stdout, "</group>" );
    }
    rw::emitTo( stdout, "</cochange>" );
}

std::optional<int> runMaintenanceViews( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const std::string&                root         = d.root;
    const bool                        multiRoot    = d.multiRoot;
    const std::vector<WorkspaceRoot>& ws           = d.ws;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h) — shared
    // across every lens dispatched from this one function (hotspots/cochange/context-ratio/comment-coherence/
    // nonlocal-state/naming-consistency/dead-code all read cfg/ing without their own copy).
    const bool         mvSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  mvRootPrefix = mvSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  mvRootEsc;
    const std::string  mvRootAttr   = mvSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], mvRootEsc ) ) + "\"" ) : std::string();

    // --ensemble: the FAMILY JOIN (src/ensemble.h owns the join AND its emission, the way --readability owns
    // its lens). It calls four existing measurements and reports which of the four EVIDENCE FAMILIES fire on
    // each function, ranked by the count of distinct families — never by a weighted composite, which is the
    // Maintainability-Index failure mode this verb exists to avoid.
    //
    // GIT IS OPTIONAL HERE, and that is the honesty contract: --hotspots exits 1 without git because its whole
    // output IS the churn product, but three of the ensemble's four families need no history at all. So a
    // failed mining pass hands the join a nullptr and the historical family is reported UNAVAILABLE on the
    // root and on every row — never as "did not fire", which would let a missing measurement read as a clean
    // bill of health. --since is deliberately not plumbed in: the window is part of the disclosed threshold
    // set, and one fixed 12-month window (the same one --hotspots defaults to) keeps hrank= comparable.
    if( cfg.ensemble )
    {
        std::vector<std::uint32_t> churn( ing.files.size(), 0 );
        const rw::SinceScope       noScope;
        const bool                 churnOk = mineChurnPerFile( ing, root, multiRoot, ws, std::string_view(), noScope, rw::ensemble::kEnsembleChurnSince, churn );
        return rw::ensemble::writeEnsembleReport( ing, churnOk ? &churn : nullptr, root, cfg.pageLimit, cfg.pageOffset,
                                                  mvSingleRoot, mvRootPrefix, mvRootAttr );
    }

    // --context-ratio: the LOCAL-REASONING lens (src/contextratio.h owns the measurement AND its emission, the
    // way --readability and --ensemble own theirs). It reads the symbol table and the REFERENCE table — the
    // same substrate --uses reports — and needs neither the resolved call graph nor git, so it sits with the
    // other pure lenses: exit 0 always, no verdict, no threshold. The reference table only carries value
    // read/write sites when ingest ran RICH, which is why cfg.contextRatio joins needsValueUses below.
    if( cfg.contextRatio )
    {
        return rw::contextratio::writeContextRatioReport( ing, cfg.pageLimit, cfg.pageOffset, mvRootPrefix, mvRootAttr );
    }

    // --hotspots: the maintenance-pain map = per-file (Σ cognitive complexity) × (recent git churn).
    // Complexity alone is a weak prioritizer (most complex code is never touched); churn is the
    // orthogonal axis that says "and it keeps changing" — together they locate where bugs/pain live.
    if( cfg.hotspots )
    {
        // --since=REV|DATE: scope the churn window to "what got risky AFTER this point" (the regression
        // lens) instead of the fixed 12-month default. resolveSinceScope degrades an unresolvable value
        // to inactive (nullptr-equivalent), so gitChurnCounts falls back to its unscoped "12 months ago".
        const rw::SinceScope sinceScope = rw::resolveSinceScope( root, cfg.since );

        // §P0.5c: an unresolvable --since used to degrade to ALL history while stdout still printed
        // window="12mo" — a false NON-zero. The churn numbers are real; the window they are labelled with is
        // not, and the only honest signal was a DISCLOSE on stderr, invisible to every MCP client.
        // --hotspots is a measurement verb and its window is part of the measurement, so refuse instead.
        if( !cfg.since.empty() && !sinceScope.active )
        {
            rw::emitTo( stderr, "ripwire: --hotspots --since='{}' is neither a git revision nor a recognizable date — refusing rather than "
                                  "reporting an all-history scan under a window label you did not ask for "
                                  "(e.g. ripwire <dir> --hotspots --since=\"2 weeks ago\", or --since=HEAD~20){}\n", std::string_view( cfg.since.data(), cfg.since.size() ),
                          rw::gitstamp::shallowRefHint( root ) );   // 0.6.7: the likeliest cause on a depth-limited clone, "" otherwise
            return 1;
        }

        std::vector<std::uint32_t> churn( ing.files.size(), 0 );
        const bool churnOk = mineChurnPerFile( ing, root, multiRoot, ws, cfg.since, sinceScope, "12 months ago", churn );
        if( !churnOk )
        {
            // Empty churn has TWO causes: (1) genuine git-unavailable / not-a-repo / no-history-at-all →
            // the error + exit 1 below; (2) git fine and history exists but an ACTIVE --since window
            // matched zero commits → a legitimate empty result, not an error. A windowless HEAD probe
            // tells them apart: history present + active scope ⇒ clean empty (ranked="0", commits="0",
            // exit 0), NOT the "git unavailable" error. A walk the budget ended before it read a commit proves nothing about the window:
            // that is the refusal below, which names the budget, not an empty window.
            if( sinceScope.active && gitWalkCutRefusalCause().empty() && gitRepoHasHistory( root ) )
            {
                std::vector<char>  sinceEsc;
                const std::string  windowLabel = std::string( escapeXml( std::string_view( cfg.since ), sinceEsc ) );
                rw::emitTo( stdout, "<!-- ripwire hotspots: the since-window matched no commits — empty result, not an error (git history exists) -->" );
                // 0.6.7 shallow tail: "no commit in the window" is a claim about the FETCHED history too, so this root carries the
                // same qualification the ranked root does (one probe over every mined root; the clause defined exactly when present).
                const bool hsEmptyShallow = anyMinedRootShallow( root, multiRoot, ws );
                rw::emitRaw( stdout, gitstamp::shallowLegend( hsEmptyShallow ) );
                // the same partition the main path emits, so a reader parsing one shape parses both:
                // an empty window means every file is unranked for want of churn.
                rw::emitTo( stdout, "<hotspots window=\"{}\" files=\"{}\" ranked=\"0\" unranked_no_churn=\"{}\" unranked_no_complexity=\"0\" commits=\"0\" shown=\"0\" capped=\"0\"{}{}></hotspots>",
                             windowLabel.c_str(), ing.files.size(), ing.files.size(), gitstamp::shallowAttr( hsEmptyShallow ), gitstamp::atAttr( root ).c_str() );
                return 0;
            }
            if( const std::string shallowWhy = minedRootShallowCause( root, multiRoot, ws ); !shallowWhy.empty() )   // 0.6.6: shallow says so, on any mined root
            {
                rw::emitTo( stderr, "ripwire --hotspots: {}\n", shallowWhy );
            }
            else if( const std::string cutWhy = gitWalkCutRefusalCause(); !cutWhy.empty() )
            {
                rw::emitTo( stderr, "ripwire --hotspots: {}\n", cutWhy );   // M4: a budget cut is not an unavailable git
            }
            else
            {
                rw::emitTo( stderr, "ripwire --hotspots: git unavailable / no history (need a git repo)\n" );
            }
            return 1;
        }

        // per-file Σ cognitive complexity + the single worst function (for "go look HERE")
        //
        // EXTENT HONESTY (src/extentsuspect.h): a function whose extent failed a containment check is EXCLUDED from
        // ccx=, score= and top=, and counted instead. Marking it and ranking it anyway was the alternative, and it
        // fails METHODOLOGY §9's "neither may lie": a rank is an ORDERING claim, and ordering files by a number the
        // tool itself flags as a recovery artifact (one 14-line function measured ccx=920 because a swallowed
        // struct became its return type) states a comparison the tool cannot support — the attribute beside it
        // would be honest while the row's position lied. Excluding is a disclosed cut instead (§9.3): the row
        // says how many were left out (extent_suspect_syms=), ccx= becomes a FLOOR of the file's true sum, and a
        // file with nothing trustworthy left is counted in unranked_extent_suspect= so the partition still adds
        // up to files=. The flagged rows themselves stay visible on every other surface, marked.
        const HotspotFileFacts            facts       = hotspotFileFactsOf( ing );   // ccx=, fn_loc=, over_bar=, top= and the extent exclusions
        const std::vector<std::uint64_t>& ccxSum      = facts.ccxSum;
        const std::vector<std::uint32_t>& worstCcx    = facts.worstCcx;
        const std::vector<NodeId>&        worstSym    = facts.worstSym;
        const std::vector<std::uint32_t>& suspectSyms = facts.suspectSyms;

        // ── ranked= NEEDS A DENOMINATOR, and the two ways a file misses the ranking are not the same ──────
        // A hotspot needs both factors nonzero, so a file with no churn and a file with no functions are
        // dropped by the same `if` and were then indistinguishable inside one unexplained total: ranked="209"
        // over a corpus of 832 files, with 623 absences the reader could neither see nor account for. Worse,
        // one of those absences is not a fact about the file at all — churn is joined to the index by PATH, so
        // a file the join could not bind scores zero exactly like a genuinely quiet one, and there is no
        // signal anywhere that tells the two apart. Counted here, so the total at least reconciles:
        //   ranked + unranked_no_churn + unranked_no_complexity = files, exactly, on every run.
        // unranked_no_churn is deliberately the WIDER bucket (churn==0 whatever the complexity) because that
        // is the honest cut: it is "no commit in the window was attributed to this path", which covers the
        // quiet file AND the unbound one. Separating those two needs the join to report its own misses, which
        // it does not; the legend says so rather than implying the count is purely about quietness.
        // extent honesty adds a FOURTH bucket: a file with commits whose every scorable function was excluded above
        // (or whose trustworthy remainder scores 0) is unranked for THAT reason, never folded into no_complexity —
        // "no function to score" and "no function we can trust" are different claims about the file.
        std::vector<std::uint32_t> order;
        std::size_t                unrankedNoChurn = 0, unrankedNoComplexity = 0, unrankedExtentSuspect = 0;
        for( std::uint32_t f = 0; f < ing.files.size(); ++f )
        {
            if( !churn[f] )      { ++unrankedNoChurn;      continue; }
            if( !ccxSum[f] )     { if( suspectSyms[f] > 0 ) { ++unrankedExtentSuspect; } else { ++unrankedNoComplexity; } continue; }
            order.push_back( f );
        }
        ASSUME( order.size() + unrankedNoChurn + unrankedNoComplexity + unrankedExtentSuspect == ing.files.size() );
        const auto score = [ & ]( std::uint32_t f ) { return std::uint64_t( churn[f] ) * ccxSum[f]; };
        std::sort( order.begin(), order.end(), [ & ]( std::uint32_t a, std::uint32_t b )
                   { return score( a ) != score( b ) ? score( a ) > score( b ) : ing.files[a] < ing.files[b]; } );

        const int topN = cfg.packTopN > 0 ? cfg.packTopN : 40;
        // window= reports the effective window: "12mo" (default) unless --since resolved to an active scope,
        // in which case it names the scoping value so the agent can trust what it's looking at. §P9 N7: the
        // header COMMENT used to hardcode "(window=12mo)" even for a valid --since, so the two halves of the
        // same screen disagreed. One label, computed once, used in both.
        std::vector<char> sinceEsc;
        const std::string windowLabel = ( !cfg.since.empty() && sinceScope.active )
                                       ? std::string( escapeXml( std::string_view( cfg.since ), sinceEsc ) )
                                       : rw::defaultWindowLabel( root, "12mo" );   // F1: the default window is HEAD-anchored and says so
        std::string windowLabelInComment = windowLabel;   // "--" is illegal inside an XML comment (G4)
        for( std::size_t i = 1; i < windowLabelInComment.size(); ++i )
        {
            if( windowLabelInComment[i - 1] == '-' && windowLabelInComment[i] == '-' )
            {
                windowLabelInComment[i] = ' ';
            }
        }
        // the equation names every bucket the root emits: unranked_extent_suspect= joins it exactly when that attribute is
        // written (absent at 0, so a corpus with nothing excluded keeps every byte). Spelled with three terms beside a nonzero
        // fourth, this comment stated a false identity in the same document as the extent legend's true one (CodeRabbit #135).
        const char* const extentSuspectTerm = unrankedExtentSuspect > 0 ? " + unranked_extent_suspect=" : "";
        rw::emitTo( stdout, "<!-- ripwire hotspots: maintenance-pain = complexity × recent churn (window={}). "
                     "churn=commits touching the file; ccx=Σ cognitive complexity; score=churn×ccx; top=worst function. "
                     "files= is the DENOMINATOR ranked= is drawn from, and a hotspot needs both factors nonzero, so "
                     "ranked= + unranked_no_churn= + unranked_no_complexity={} = files= exactly. "
                     "unranked_no_complexity= is a file with commits but no function or method to score (a pure "
                     "declaration header, markdown, config). unranked_no_churn= is a file no in-window commit was "
                     "attributed to — and it CONFLATES two cases this verb cannot tell apart: a genuinely quiet file, "
                     "and one whose path the git-to-index join never bound (a rename, an exclusion, or a spelling the "
                     "join could not match), which scores zero for a reason that is not about the file. Treat it as an "
                     "upper bound on quietness, not a measure of it. "
                     "SIBLING RANKINGS: score= is one way to order these files, not the only one, and whether complexity adds anything to "
                     "size and churn is an open question, so every answer also ranks the same ranked= files by churn alone and by size alone. "
                     "fn_loc= is that size: the physical lines of the functions and methods ccx= sums over. churn_rk=/loc_rk= are the row's "
                     "rank (1 = most; ties share the best rank) by churn= alone and by fn_loc= alone. churn_rho=/loc_rho= on the root are "
                     "Spearman's rank correlation between score= and each sibling over all ranked= files (1.00 = the same order; absent "
                     "with fewer than 3 ranked files or a constant measure); a rho near 1 says score= mostly restates that sibling. "
                     "An s element (by=churn or by=loc, with r= hr= p= churn= fn_loc=) lists a file in that sibling's top 10 that this page "
                     "does not show: r= its sibling rank, hr= its score rank, so the page plus the s elements is each sibling's whole top 10. "
                     "top_ccx= is the file's largest single-function cognitive complexity (its cognitive max), and over_bar=K counts the "
                     "functions at or over ccx_bar= (a fixed, absolute bar, the one the quality-delta verb judges against; absent = none). "
                     "Read complexity here as CHANGE RISK, not as how understandable the code is. "
                     "raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it) -->{}{}",
                     windowLabelInComment.c_str(), extentSuspectTerm, rw::kAtStampLegend, rw::rootRelPathsLegend( mvSingleRoot )  );   // sweep: at= was undefined on this screen
        // 0.6.6 command sweep: on a depth-1 clone every churn= is 1 and score= is complexity alone, under a window label
        // that names twelve months. The rows are what the fetched history says, so the root QUALIFIES them (shallow="1",
        // defined here when present) rather than refusing. One probe for both.
        const bool hsShallow = anyMinedRootShallow( root, multiRoot, ws );   // every mined root, not the primary alone
        rw::emitRaw( stdout, gitstamp::shallowLegend( hsShallow ) );
        if( multiRoot )
        { // §5 comparability caveat: churn scales (commit-count conventions) differ per repo
            rw::emitTo( stdout, "<!-- multi-root workspace: churn is mined PER root — hotspot scores are comparable within a root, not across roots -->" );
        }
        // T2: --limit/--offset paginate the sorted `order`. When no --limit, the historic topN cap (40 or
        // --pack-top-n) still bounds the response; --limit overrides it. ranked= is the TRUE total either way.
        // §P8: ranked="185" over 40 emitted rows was a SILENT cap — shown=/capped= now reconcile the two on
        // every run, paginated or not (the one deliberate break in this verb's pre-§P8 byte shape).
        const int         effLimit = effectiveRowCap( cfg.pageLimit, topN );
        const PageWindow  pw       = pageWindow( order.size(), effLimit, cfg.pageOffset );
        char              pab[ 192 ];
        // r26-stamp Task A: anchor churn×complexity scores to the commit (+dirty state) they were mined
        // against — multi-root anchors to the PRIMARY root (d.root); the merged ranking has no per-root
        // sub-scoping to hang a second stamp on, unlike --pr-context's per-root sections.
        // extent honesty: the fourth bucket's attribute and the row count share ONE reading, written only into a
        // document that carries either (a corpus with nothing excluded keeps every byte).
        bool shownRowExcludedSome = false;
        for( std::size_t i = pw.begin; i < pw.end; ++i )
        {
            shownRowExcludedSome = shownRowExcludedSome || suspectSyms[ order[i] ] > 0;
        }
        if( unrankedExtentSuspect > 0 || shownRowExcludedSome )
        {
            constexpr const char* kHotspotsExtentSuspectLegend =
                "<!-- extent_suspect_syms=K on a row = K of the file's functions failed an extent/scope containment check (the map,"
                " the bundles and the skipped verb mark each one, reasons and all) and are LEFT OUT of that row's ccx=, score=, top=,"
                " top_ccx=, fn_loc= and over_bar=, so its ccx=, fn_loc= and over_bar= are FLOORS of the file's true values rather than"
                " totals (top_ccx= a floor of its max), and an absent over_bar= on such a row means none among the trusted functions,"
                " not none in the file. unranked_extent_suspect= counts files with commits"
                " whose every scorable function was left out that way (or whose trusted remainder scores 0), so ranked= +"
                " unranked_no_churn= + unranked_no_complexity= + unranked_extent_suspect= = files= exactly. Absent = nothing excluded. -->";
            rw::emitRaw( stdout, kHotspotsExtentSuspectLegend );
        }
        const std::string unrankedSuspectAttr = unrankedExtentSuspect > 0
                                              ? " unranked_extent_suspect=\"" + std::to_string( unrankedExtentSuspect ) + "\""
                                              : std::string();
        const HotspotSiblings sib = hotspotSiblingsOf( order, churn, facts.fnLoc, ccxSum );   // R14/Q1: the churn-only and size-only rankings
        rw::emitTo( stdout, "<hotspots window=\"{}\" files=\"{}\" ranked=\"{}\" unranked_no_churn=\"{}\" unranked_no_complexity=\"{}\"{}{}{}{}{}{}>",
                     windowLabel.c_str(), ing.files.size(), order.size(), unrankedNoChurn, unrankedNoComplexity, unrankedSuspectAttr,
                     hotspotSiblingRootAttrs( sib ),
                     pageDisclosure( pab, sizeof( pab ), pw.end - pw.begin, order.size(), pw.end,
                                     cfg.pageLimit, cfg.pageOffset, true ),
                     mvRootAttr.c_str(),                    // R-E fix: root= before at= — at= stays LAST (r26)
                     gitstamp::shallowAttr( hsShallow ),    // 0.6.6: churn from a depth-limited history, qualified on the root
                     gitstamp::atAttr( root ).c_str() );
        std::vector<char> esc;
        const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
        for( std::size_t i = pw.begin; i < pw.end; ++i )
        {
            const std::uint32_t   f  = order[i];
            // §P11.3: top="main:322" used to read as a file:line pair (every other name:N in the tool means
            // line) but the trailing number was actually the worst function's cognitive complexity — an
            // agent trying to --expand it landed on a bogus line. Split into top= (bare name), top_ccx=
            // (the complexity score, same digits that used to trail the colon) and top_l= (the function's
            // real 1-based source line) so the --expand hop is buildable straight from this row.
            const HotspotWorstFn    worst = hotspotWorstFnOf( ing, worstSym[f] );
            const std::string_view  rp    = mvSingleRoot ? rw::sarif::rootRelativeUri( ing.files[f], mvRootPrefix ) : std::string_view( ing.files[f] );
            // extent honesty: extent_suspect_syms= — the functions left out of this row's ccx=/score=/top= (absent at 0)
            const std::string suspectAttr = suspectSyms[f] > 0 ? " extent_suspect_syms=\"" + std::to_string( suspectSyms[f] ) + "\"" : std::string();
            rw::emitTo( stdout, "<f p=\"{}\" churn=\"{}\" ccx=\"{}\" score=\"{}\" top=\"{}\" top_ccx=\"{}\" top_l=\"{}\"{}{}/>",
                         ex( rp ).c_str(), churn[f], (unsigned long long)ccxSum[f],
                         (unsigned long long)score( f ), ex( worst.name ).c_str(), worstCcx[f], worst.line,
                         hotspotSiblingRowAttrs( sib, i, facts.fnLoc[f], facts.overBar[f] ), suspectAttr );
        }
        emitHotspotSiblingHeads( sib, pw.begin, pw.end, [ & ]( std::uint32_t f )
                                 { return ex( mvSingleRoot ? rw::sarif::rootRelativeUri( ing.files[f], mvRootPrefix ) : std::string_view( ing.files[f] ) ); } );
        rw::emitTo( stdout, "</hotspots>" );
        return 0;
    }

    if( cfg.clones )
    {
        return emitClonesReport( cfg, ing ); // body + §P8 paging: emitClonesReport() above
    }

    // --cochange[=FILE]: files that change together in git history but may share NO static dependency —
    // the hidden coupling a call graph can't see (the lockstep partner you'd forget to update). With a
    // FILE: its partners ("when you edit FILE, you historically also edit these"). Without: top surprising
    // pairs repo-wide (high co-change + no #include either way).
    if( cfg.cochange )
    {
        const int         cap = cfg.packTopN > 0 ? cfg.packTopN : rw::kCochangePartnerCap;   // M13: one cap, both surfaces
        std::vector<char> esc;
        const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };

        // --since=REV|DATE: scope co-change mining to recent coupling instead of the fixed 18-month
        // default. An unresolvable value degrades to inactive → both branches below fall back unchanged.
        const rw::SinceScope sinceScope   = rw::resolveSinceScope( root, cfg.since );
        const rw::SinceScope* sinceScopeP = cfg.since.empty() ? nullptr : &sinceScope;

        // §B11.5: the effective window label, computed ONCE for all three exits below (per-file, empty,
        // repo-wide) — --hotspots' own rule verbatim: name the --since value when it resolved, else the
        // verb's default. Escaped because it is a user-supplied string reaching an attribute value.
        std::vector<char> coSinceEsc;
        const std::string coWindowLabel = ( !cfg.since.empty() && sinceScope.active )
                                         ? std::string( escapeXml( std::string_view( cfg.since ), coSinceEsc ) )
                                         : rw::defaultWindowLabel( root, "18mo" );   // F1: the default window is HEAD-anchored and says so

        if( !cfg.cochangeFile.empty() )                                    // partners of one file → shared core (gitmine.h)
        {
            const std::uint32_t fid = resolveFileSuffix( ing, cfg.cochangeFile );
            if( fid == UINT32_MAX )
            {
                // F11: the CLI arm was the thin one — "file not found: src/grap.h" and nothing else, while
                // the MCP `cochange` twin already named the nearest indexed path and said a suffix is enough.
                // One suggester (didyoumean.h::nearestIndexedFileClause) now serves both.
                rw::emitTo( stderr, "ripwire --cochange: file not found: {} — it takes ONE indexed file path, e.g. "
                                      "--cochange=src/graph.h{}\n", std::string_view( cfg.cochangeFile.data(), cfg.cochangeFile.size() ),
                              rw::nearestIndexedFileClause( ing, cfg.cochangeFile ).c_str() );
                return 1;
            }
            // multi-root §5: the probed file belongs to exactly ONE root — mine that repo only (co-change is
            // per-repo by construction; partners in another root are undefined and never synthesized).
            const std::uint32_t fidRoot  = multiRoot ? ing.fileRoot[ fid ] : UINT32_MAX;
            const std::string&  fidRepo  = multiRoot ? ws[ fidRoot ].arg : root;
            const rw::SinceScope fidScope = multiRoot ? rw::resolveSinceScope( fidRepo, cfg.since ) : sinceScope;
            std::uint32_t                commits    = 0;
            std::uint32_t                subWindows = 0;
            // one file is one seed: the corroborated tail fills the list (situ.h coCorroboratedTail; floor_tail= and why= below)
            CoCouplingCache              tailCoupling( ing );
            std::vector<CoPartner>       ps         = coCorroboratedTail( ing, &d.g, fid,
                                                                          cochangePartners( fidRepo, ing, cfg.cochangeFile, commits, cfg.since.empty() ? nullptr : &fidScope,
                                                                                            fidRoot, &subWindows, kCoTailSupport ),
                                                                          tailCoupling );
            // §CLIO: --cochange-recur=K drops the partners whose co-change does not RECUR across the mined
            // window's sub-windows. Applied BEFORE partners= is counted, so partners= keeps meaning "the rows
            // this run is reporting" and reconciles with shown=/capped= exactly as it always has; the reason
            // the number shrank is published as min_recur= on the element rather than left to be inferred.
            if( cfg.cochangeRecur > 0 )
            {
                const std::uint32_t minRecur = std::uint32_t( cfg.cochangeRecur );
                ps.erase( std::remove_if( ps.begin(), ps.end(), [ & ]( const CoPartner& p ) { return p.recur < minRecur; } ), ps.end() );
            }
            // §P8: partners= is the true total; shown=/capped= say how many of them actually follow, and
            // --limit/--offset window the (already deterministically sorted) partner list.
            const PageWindow  ppw = pageWindow( ps.size(), effectiveRowCap( cfg.pageLimit, cap ), cfg.pageOffset );
            char              pab[ 192 ];
            char              pminrec[ 40 ];
            coMinRecurAttr( pminrec, sizeof( pminrec ), cfg.cochangeRecur );
            const bool cfShallow = gitstamp::isShallow( fidRepo );   // 0.6.6: this file's repo is depth-limited — qualified on the root
            rw::emitTo( stdout, "{}{}{}{}{}", kCochangeFileLegend, rw::kAtStampLegend, rw::rootRelPathsLegend( mvSingleRoot ), gitstamp::shallowLegend( cfShallow ),
                         rw::cochangeNoFileEdgesLegend( std::any_of( ps.begin() + ppw.begin, ps.begin() + ppw.end, []( const CoPartner& p ) { return p.depCapable && p.noEdgeLangs != 0; } ) ) );   // sweep: at= was undefined on this screen
            // §P8 vocabulary: at="<sha>[+dirty]" — cochange is a PURE git-history product (every number in
            // it is mined from `git log`), and it was one of the last two verbs of that kind emitting numbers
            // with no anchor to the HEAD that produced them. Same gitstamp::atAttr every other repo-reading
            // verb already calls, placed LAST on the element to match --hotspots' existing attribute order.
            // floor=: the shared commits a partner needed (gitmine.h kCoSupportFloor)
            rw::emitTo( stdout, "<cochange of=\"{}\" commits=\"{}\" window=\"{}\" sub_windows=\"{}\"{} partners=\"{}\" floor=\"{}\" floor_tail=\"corroborated\"{}{}{}{}>",
                         ex( mvSingleRoot ? rw::sarif::rootRelativeUri( ing.files[fid], mvRootPrefix ) : std::string_view( ing.files[fid] ) ).c_str(),
                         commits, coWindowLabel.c_str(), subWindows, rw::cstr( pminrec ), ps.size(), kCoSupportFloor,
                         pageDisclosure( pab, sizeof( pab ), ppw.end - ppw.begin, ps.size(), ppw.end,
                                         cfg.pageLimit, cfg.pageOffset, true ),
                         mvRootAttr.c_str(),                // R-E fix: root= before at= — at= stays LAST (r26)
                         gitstamp::shallowAttr( cfShallow ),
                         gitstamp::atAttr( root ).c_str() );
            for( std::size_t partnerIndex = ppw.begin; partnerIndex < ppw.end; ++partnerIndex )
            {
                const std::string_view rp = mvSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ ps[ partnerIndex ].fileId ], mvRootPrefix )
                                                          : std::string_view( ing.files[ ps[ partnerIndex ].fileId ] );
                rw::emitTo( stdout, "<f p=\"{}\" together=\"{}\" deg=\"{:.2f}\" conf_rev=\"{:.2f}\" recur=\"{}\" why=\"{}\"{}/>",
                             ex( rp ).c_str(), ps[ partnerIndex ].together,
                             ps[ partnerIndex ].deg, ps[ partnerIndex ].degRev, ps[ partnerIndex ].recur,
                             coWhyName( ps[ partnerIndex ].why ), coPairAttr( ps[ partnerIndex ] ) );
            }
            rw::emitTo( stdout, "</cochange>" );
            return 0;
        }

        // repo-wide: ALL co-change pairs (needs the full pair map, unlike the single-file core above).
        // Multi-root §5: mined per root (each against its own files); the merged set list is safe because
        // commits are disjoint across repos — a pair can only ever form WITHIN one root's sets.
        std::vector<std::vector<std::uint32_t>> sets;
        if( multiRoot )
        {
            for( std::uint32_t r = 0; r < ws.size(); ++r )
            {
                const rw::SinceScope rs = rw::resolveSinceScope( ws[r].arg, cfg.since );
                std::vector<std::vector<std::uint32_t>> part = gitCommitFileSets( ws[r].arg, ing, "18 months ago", 30,
                                                                                  cfg.since.empty() ? nullptr : &rs, r );
                for( std::vector<std::uint32_t>& cs : part )
                {
                    sets.push_back( std::move( cs ) );
                }
            }
        }
        else
        {
            sets = gitCommitFileSets( root, ing, "18 months ago", 30, sinceScopeP );
        }
        if( sets.empty() )
        {
            // Same two-cause split as --hotspots: an ACTIVE --since window that matched zero commits is a
            // legitimate empty result (git history exists), not the git-unavailable error. The windowless
            // HEAD probe distinguishes them → clean empty (pairs="0", commits="0", exit 0) vs error+exit 1.
            if( sinceScope.active && gitWalkCutRefusalCause().empty() && gitRepoHasHistory( root ) )   // a cut walk is no proof of an empty window
            {
                rw::emitTo( stdout, "<!-- ripwire cochange: the since-window matched no commits — empty result, not an error (git history exists) -->" );
                // The at= stamp belongs on the EMPTY result too — "no pairs at this HEAD" is itself a claim
                // about a specific HEAD, and --hotspots' own zero-row path already stamps for that reason.
                // sub_windows="0" is the literal truth on this path: no commit was mined, so no partition was
                // made. Emitting the nominal 3 here would name a denominator that never existed.
                // 0.6.7 shallow tail: the empty window is mined from the fetched history, so it carries the ranked root's qualification.
                const bool coEmptyShallow = anyMinedRootShallow( root, multiRoot, ws );
                rw::emitRaw( stdout, gitstamp::shallowLegend( coEmptyShallow ) );
                rw::emitTo( stdout, "<cochange pairs=\"0\" commits=\"0\" window=\"{}\" sub_windows=\"0\" shown=\"0\" capped=\"0\"{}{}></cochange>", coWindowLabel.c_str(),
                             gitstamp::shallowAttr( coEmptyShallow ), gitstamp::atAttr( root ).c_str() );
                return 0;
            }
            if( const std::string shallowWhy = minedRootShallowCause( root, multiRoot, ws ); !shallowWhy.empty() )   // 0.6.6: shallow says so, on any mined root
            {
                rw::emitTo( stderr, "ripwire --cochange: {}\n", shallowWhy );
            }
            else if( const std::string cutWhy = gitWalkCutRefusalCause(); !cutWhy.empty() )
            {
                rw::emitTo( stderr, "ripwire --cochange: {}\n", cutWhy );   // M4: a budget cut is not an unavailable git
            }
            else
            {
                rw::emitTo( stderr, "ripwire --cochange: git unavailable / no history (need a git repo)\n" );
            }
            return 1;
        }
        // §CLIO: one cell per pair carrying BOTH the support count and the sub-window bitmask, rather than a
        // second parallel map — the inner loop below is O(files-per-commit^2) under the 30-file bulk cap, so
        // one hash probe per pair per commit instead of two is the difference that stays inside the warm
        // latency budget on a big history.
        struct CoCell { std::uint32_t n = 0; std::uint32_t subWindowMask = 0; };
        const std::uint32_t                    subWindows = coEffectiveSubWindows( sets.size() );
        std::vector<std::uint32_t>             freq( ing.files.size(), 0 );
        HashMap<std::uint64_t, CoCell>         pair;                       // (lo<<32|hi) → co-change count + recurrence mask
        for( std::size_t commitIndex = 0; commitIndex < sets.size(); ++commitIndex )
        {
            const std::vector<std::uint32_t>& cs  = sets[ commitIndex ];
            const std::uint32_t               bit = std::uint32_t( 1u ) << coSubWindowOf( commitIndex, sets.size(), subWindows );
            for( std::uint32_t f : cs )
            {
                ++freq[f];
            }
            for( std::size_t i = 0; i < cs.size(); ++i )
            {
                for( std::size_t j = i + 1; j < cs.size(); ++j )
                { // cs is sorted+unique → cs[i] < cs[j]
                    CoCell& cell = pair[ ( std::uint64_t( cs[i] ) << 32 ) | cs[j] ];
                    ++cell.n;
                    cell.subWindowMask |= bit;
                }
            }
        }
        // P9.1: the repo-wide pair scan must use the SAME predicate as the per-file path (gitmine.h's
        // StaticIncludeCoupling) — a bare 1-hop check here previously mis-flagged transitively-coupled
        // pairs (ingest.cpp↔model.h, main.cpp↔notes.h) as "surprising" hidden coupling.
        const StaticIncludeCoupling coupling( ing );
        const auto staticDep = [ & ]( std::uint32_t a, std::uint32_t b ) -> bool { return coupling.isStaticallyCoupled( a, b ); };
        constexpr std::uint32_t kSupport = 3;                              // need ≥3 shared commits (kill coincidence)

        // repo-wide: the surprising couplings (high co-change, no static dep) — hidden architectural debt
        std::vector<CoPairRow>      prs;   // CoPairRow + its emitter are hoisted above — see emitCochangePairs
        const std::uint32_t         minRecur = cfg.cochangeRecur > 0 ? std::uint32_t( cfg.cochangeRecur ) : 0u;
        for( const auto& [k, cell] : pair )
        {
            if( cell.n < kSupport )
            {
                continue;
            }
            const std::uint32_t recur = coRecurrenceOf( cell.subWindowMask );
            if( recur < minRecur )
            {
                continue;   // §CLIO: filtered here so pairs= counts what is reported, and min_recur= on the element says why
            }
            const std::uint32_t a = std::uint32_t( k >> 32 ), b = std::uint32_t( k );
            const std::uint32_t mn = std::min( freq[a], freq[b] );
            // §CLIO directional confidence: conf(a=>b) over a's OWN commit count, conf(b=>a) over b's. deg=
            // divides by the SMALLER count, so it is by construction max(confAb, confBa) — the same magnitude
            // it has always been, now with the direction it came from recoverable.
            const bool isDepCapable = coPairDependencyCapable( ing, a, b );   // §A9.3, the same predicate the per-file path uses
            const CoPairVerdict verdict = coPairVerdict( ing, a, b, isDepCapable, isDepCapable && staticDep( a, b ) );
            prs.push_back( { a, b, cell.n, mn ? double( cell.n ) / mn : 0.0,
                             coConfidence( cell.n, freq[a] ), coConfidence( cell.n, freq[b] ), recur,
                             verdict.surprising, isDepCapable, verdict.noEdgeLangs } );
        }
        std::sort( prs.begin(), prs.end(), [ & ]( const CoPairRow& x, const CoPairRow& y ) { // surprising-and-strong first
            if( x.surprising != y.surprising )
            {
                return x.surprising;
            }
            if( x.deg != y.deg )
            {
                return x.deg > y.deg;
            }
            return x.n > y.n;
        } );
        char coMinRec[ 40 ];
        coMinRecurAttr( coMinRec, sizeof( coMinRec ), cfg.cochangeRecur );   // shared with the per-file exit above

        // --cochange-groups: the Modularity Violation GROUP form. The cover itself is gitmine.h's
        // cochangeViolationGroups (domain logic, and the place its determinism argument belongs); this
        // branch selects the violating pairs, hands them over, and renders the result.
        if( cfg.cochangeGroups )
        {
            std::vector<CoViolation> viol;
            std::size_t              unknownPairs = 0;   // arch-honest: dep-capable pairs with no observed edge and a no-edge side: surprising= unknown, so in no group
            std::uint32_t            unknownLangs = 0;
            for( const CoPairRow& p : prs )
            {
                if( p.surprising )
                {
                    viol.push_back( { p.a, p.b, p.n, p.recur, p.confAb, p.confBa } );
                }
                else if( p.depCapable && p.noEdgeLangs != 0 )
                {
                    ++unknownPairs;
                    unknownLangs |= p.noEdgeLangs;
                }
            }
            const std::vector<CoGroup> groups = cochangeViolationGroups( viol, ing.files.size() );
            emitCochangeGroups( ing, cfg, viol, groups, coWindowLabel, subWindows, { coMinRec, unknownPairs, unknownLangs }, cap, root, anyMinedRootShallow( root, multiRoot, ws ) );
            return 0;
        }

        emitCochangePairs( ing, cfg, prs, coWindowLabel, subWindows, coMinRec, cap, root, anyMinedRootShallow( root, multiRoot, ws ) );
        return 0;
    }

    // --owners[=SYM]: S5-C bus-factor analysis — recency-weighted author ownership per file.
    // Each commit is weighted by exp(-λ·age) with a 6-month half-life so recent work counts more.
    // Output: per-file top author + weighted share + unique-author count + bus-factor flag (bf=1 when
    // top author holds >80% of weighted commits).  With =SYM: restrict to the file that defines SYM.
    // Deterministic: files sorted by path, authors within a file by (score desc, email asc).
    if( cfg.owners )
    {
        // Resolve an optional symbol name to its file id (--owners=SYM mode)
        std::uint32_t onlyFileId    = UINT32_MAX;
        std::size_t   symDefCount   = 0;              // §B11.3-class: how many definitions the fold below discarded
        std::string   owSeedSym;                      // @-seed rebind: the rebound definition's name, disclosed as sym=
        std::size_t   owUnprovenDefs = 0;             // H1: the decl→def residue — definitions whose files were never analysed
        if( !cfg.ownersSym.empty() )
        {
            // §B11.1 — this arm resolved with the BARE-NAME resolver and refused in the pre-§B4.2 dialect, so
            // a `file:name` spelling — the grammar its nine SYM-taking siblings accept, and what an agent
            // pastes out of a p="file:line" row — was rejected outright with four words about a symbol that
            // plainly exists. Both halves join the family: resolveAllByNameQualified (bare names resolve
            // byte-identically; splitQualifiedSpec leaves a spec with no ':' alone) and the shared
            // selectorNotFoundMessage, which says whether the PATH half or the NAME half is the fault.
            // H1: a file:name selector whose definitions were dropped resolves to the declaration alone, so defs="1" and
            // the one file analysed is the declaration's — the out-param says how many definitions that left out.
            const std::vector<NodeId> defs = resolveAllByNameQualified( ing, cfg.ownersSym, &owUnprovenDefs );
            if( defs.empty() )
            {
                rw::emitTo( stderr, "{}\n", selectorNotFoundMessage( ing, "ripwire: --owners symbol not found: ",
                                                                       cfg.ownersSym, "--owners=" ).c_str() );
                return 1;
            }
            // §B11.3's SHAPE, found by that item's sweep and closed here: this is a fold that reports a scalar.
            // `defs[0]` is ONE of N definitions of the name — the tower front (kind, leading language, then the lowest id) — and
            // the report then covers that definition's file alone under files="1", which reads as "this symbol lives in one file"
            // while --callers/--uses/--impact/--mentions on the same name all disclose defs="3". The pick is a
            // reasonable default (it matches --around/--lego's resolveFocus), but it was invisible.
            onlyFileId  = ing.symbols[ defs[0] ].fileId;
            symDefCount = defs.size();
            if( cfg.ownersSym.front() == '@' )
            {
                // @-seed rebind (2026-08-30): the resolver's @-tier returned the seed's ONE enclosing
                // definition, so defs[0] IS the seed's own def and file — sym= names the rebind while
                // of= keeps echoing the seed as typed.
                owSeedSym = ing.symbols[ defs[0] ].name;
            }
        }

        // multi-root §5: ownership mined per root against its own files; the concatenation stays fileId-sorted
        // because canonical merge order makes every root-r fileId smaller than every root-(r+1) fileId.
        std::vector<FileOwnership> ownerships;
        if( multiRoot )
        {
            for( std::uint32_t r = 0; r < ws.size(); ++r )
            {
                if( onlyFileId != UINT32_MAX && ing.fileRoot[onlyFileId] != r )
                {
                    continue; // --owners=SYM: its one root
                }
                std::vector<FileOwnership> part = gitFileAuthors( ws[r].arg, ing, onlyFileId, 182.5, r );
                for( FileOwnership& ow : part )
                {
                    ownerships.push_back( std::move( ow ) );
                }
            }
        }
        else
        {
            ownerships = gitFileAuthors( root, ing, onlyFileId );
        }
        if( ownerships.empty() )
        {
            if( const std::string shallowWhy = minedRootShallowCause( root, multiRoot, ws, ( multiRoot && onlyFileId != UINT32_MAX ) ? ing.fileRoot[ onlyFileId ] : UINT32_MAX ); !shallowWhy.empty() )   // 0.6.6: on any mined root
            {
                rw::emitTo( stderr, "ripwire --owners: {}\n", shallowWhy );
            }
            else if( const std::string cutWhy = gitWalkCutRefusalCause(); !cutWhy.empty() )
            {
                rw::emitTo( stderr, "ripwire --owners: {}\n", cutWhy );   // M4: a budget cut is not an unavailable git
            }
            else
            {
                rw::emitTo( stderr, "ripwire --owners: git unavailable / no history (need a git repo with commits)\n" );
            }
            return 1;
        }

        // Output: terse XML consistent with the rest of the report verbs. §P6.4: authors=1 files (determin-
        // istically bf=1 share=1.00 — see countUniformOwnership() above) fold into ONE <uniform files="M"/>
        // row instead of M identical <f/> rows; --detail=N restores the full listing (ownershipRowsToPrint()).
        // <owners files="N"><uniform .../><f p="<path>" authors="N" bf="0|1" top="<email>" share="0.NN"/></owners>
        const int                      cap           = cfg.packTopN > 0 ? cfg.packTopN : int( ownerships.size() );
        const bool                     detail        = cfg.detail > 0;
        const std::size_t              uniformCount  = countUniformOwnership( ownerships, cap );
        const std::vector<std::size_t> printRows     = ownershipRowsToPrint( ownerships, cap, detail );

        // 0.6.6 command sweep: on a depth-1 clone every file came back bf="1" share="1.00" from ONE squashed commit,
        // with at='s +shallow suffix the only hint. The shares are still what the fetched history says, so the answer
        // is QUALIFIED rather than refused: shallow="1" on the root, and its clause in the legend. One probe.
        const bool owShallow = anyMinedRootShallow( root, multiRoot, ws, ( multiRoot && onlyFileId != UINT32_MAX ) ? ing.fileRoot[ onlyFileId ] : UINT32_MAX );   // fileRoot is filled on a multi-root run only
        // XML comments forbid a literal "--" (G4): the flag is spelled "detail=1" below, not "--detail=1".
        rw::emitTo( stdout, "<!-- ripwire owners: recency-weighted author ownership (half-life=6mo). "
                     "bf=1 = one person holds >80% of weighted commits (bus-factor risk); "
                     "authors=1 files fold into <uniform/> below; pass detail=1 for the full per-file listing. "
                     "files= means two different things by DEPTH here and is deliberately not renamed: on the ROOT it is how "
                     "many files were ANALYSED; on the <uniform/> fold it is how many of them collapsed into that one row. "
                     "With a SYM, of= echoes it and defs= is how many DEFINITIONS that name has: this report covers the file "
                     "holding the TOWER FRONT of them (most specific kind, leading language, then path, line, name), so defs= above 1 means "
                     "the other definitions' files were NOT analysed. Qualify with file:name to choose one. An @FILE:LINE "
                     "seed rebinds to the innermost definition enclosing that line (sym= names it) and covers exactly that "
                     "definition's file -->{}{}{}{}",
                     // H1: the residue clause as its own comment, exactly when the root carries unproven_defs=
                     rw::unprovenDefsVerbComment( rw::UnprovenDefsVerb::Owners, owUnprovenDefs > 0, "<!-- ripwire owners: " ).c_str(),
                     rw::kAtStampLegend, rw::rootRelPathsLegend( mvSingleRoot ),   // sweep: ditto
                     gitstamp::shallowLegend( owShallow ) );   // 0.6.6: defined exactly when the root carries shallow="1"
        // §P8: --limit/--offset used to be accepted and ignored here (757 rows whatever you asked for). They
        // window `printRows`, which is already deterministic (files sorted by path). files= keeps meaning the
        // number of files ANALYSED — a different quantity from the <f/> row count, which is why the paging
        // half carries its own total= (the row denominator) rather than reusing files=. The <uniform/> fold
        // is a summary of the whole run, not a row, so it is emitted on every page.
        const PageWindow  owpw = pageWindow( printRows.size(), effectiveRowCap( cfg.pageLimit, int( printRows.size() ) ), cfg.pageOffset );
        char              owab[ 192 ];
        // §P8 vocabulary: at="<sha>[+dirty]" — like --cochange above, ownership is mined entirely from git
        // history (recency-weighted commit shares), so every share= here is a claim about ONE HEAD. It was
        // the second and last unanchored pure-git verb.
        // the SYM-mode fold disclosure sits between the paging block and at=, so at= stays last (the r26-stamp
        // placement rule) and no existing `files="N"`-adjacency assertion moves on the all-files form.
        std::vector<char> owSymEsc;
        // the @-seed rebind disclosure sits between of= and defs= — the same slot the MCP owners twin
        // uses (§P8: one element name, one attribute order, both surfaces).
        const std::string owSeedAttr = owSeedSym.empty() ? std::string{}
                                                         : " sym=\"" + std::string( escapeXml( owSeedSym, owSymEsc ) ) + "\"";
        const std::string owSymAttr  = cfg.ownersSym.empty()
                                     ? std::string{}
                                     : " of=\"" + std::string( escapeXml( cfg.ownersSym, owSymEsc ) ) + "\"" + owSeedAttr
                                     + " defs=\"" + std::to_string( symDefCount ) + "\""
                                     + rw::unprovenDefsAttrXml( owUnprovenDefs );   // H1: beside the defs= it qualifies; absent at zero
        rw::emitTo( stdout, "<owners files=\"{}\"{}{}{}{}{}>", ownerships.size(),
                     pageDisclosure( owab, sizeof( owab ), owpw.end - owpw.begin, printRows.size(), owpw.end,
                                     cfg.pageLimit, cfg.pageOffset, false ),
                     owSymAttr.c_str(),
                     mvRootAttr.c_str(),                    // R-E fix: root= before at= — at= stays LAST (r26)
                     gitstamp::shallowAttr( owShallow ),    // 0.6.6: bf=/share= from a depth-limited history, qualified on the root
                     gitstamp::atAttr( root ).c_str() );
        if( !detail && uniformCount > 0 )
        {
            rw::emitTo( stdout, "<uniform authors=\"1\" bf=\"1\" share=\"1.00\" files=\"{}\"/>", uniformCount );
        }
        std::vector<char> owEsc;
        for( std::size_t rowIndex = owpw.begin; rowIndex < owpw.end; ++rowIndex )
        {
            const std::size_t    i   = printRows[ rowIndex ];
            const FileOwnership& ow  = ownerships[i];
            const AuthorScore&   top = ow.authors[0];
            // path and email are externally-controlled strings — escape both to keep output valid XML.
            const std::string_view rp = mvSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ ow.fileId ], mvRootPrefix ) : std::string_view( ing.files[ ow.fileId ] );
            const auto ep = rw::escapeXml( rp, owEsc );
            rw::emitTo( stdout, "<f p=\"{}\" authors=\"{}\" bf=\"{}\"", std::string_view( ep.data(), ep.size() ), ow.uniqueAuthors, int( ow.busFactor ) );
            const auto em = rw::escapeXml( top.email, owEsc );
            rw::emitTo( stdout, " top=\"{}\" share=\"{:.2f}\"/>", std::string_view( em.data(), em.size() ), top.share );
        }
        rw::emitTo( stdout, "</owners>" );
        return 0;
    }
    return std::nullopt;
}

// §L1 — the skipped verb's legend, hoisted to file scope. A 20-line string literal inside the emitter is
// 20 lines of runSkipped's measured LOC for zero branching, and this text is the reader's ONLY definition
// of every attribute below it, so it earns its own name. NB: a literal `--flag` spelling is illegal inside
// an XML comment (no `--` in a comment), so it names flags in prose and leans on the attribute names.
constexpr const char* kSkippedLegend =
    "<ctx><!-- ripwire skipped report: WHY the index does not contain a file, and which files it DOES contain but cannot"
                 " vouch for. Two row kinds. <f p= why= bytes= .../> = a file the crawl passed over, one row per drop, why= being"
                 " oversize (exceeded a size ceiling; limit= names which — the max-file-size flag's value in max_file_size=, or the fixed"
                 " .json/.yaml config ceilings that flag does not raise, json_ceiling=), excluded (matched an exclude substring; ext= is"
                 " its extension), or unsupported-ext (ext= has no grammar and no doc handler in this build — the class that hides a whole"
                 " LANGUAGE). <h p= why= .../> = a file that IS indexed and stays indexed, flagged for the reader: why=degraded-parse means"
                 " the parse contains ERROR/MISSING nodes, or invalid UTF-8 in the leading sample (err= counts both, err_ratio= is the share"
                 " of the file's bytes covered by top-most ERROR spans plus one byte per bad UTF-8 sequence) and is a PARSER-STATE fact, never"
                 " a syntax verdict — a valid file in a dialect this grammar predates reads"
                 " degraded too; why=minified-suspect means a code file has a minified line: 1000 bytes or more of code under 0.070"
                 " whitespace once its string literals, regex literals and comments are set aside (data and doc files are never flagged)"
                 " (min_bytes= counts the bytes on such lines; files under 256 bytes are never flagged)."
                 " On a minified line the nested definitions that start there and the references on it are not indexed; every other line is."
                 " ws_freq= is the whitespace share of the leading 4096 bytes, for reference. degraded-parse drops nothing."
                 " <lang n= files= symbols=/> = corpus composition BY LANGUAGE: one row per language this build extracted at"
                 " least one symbol OR one file for, sorted files DESC then name ASC, absent languages simply not rowed. files= is a"
                 " FLOOR (derived from symbol-bearing files only — a file with zero extracted symbols is not attributed to any"
                 " language); symbols= is exact, every run. unindexed= (below) is its mirror: languages this build could not read at"
                 " all; this is what it DID read, broken down."
                 " HEADER: indexed= is files= on the map; the ACCOUNTING INVARIANT is indexed= + oversize= + excluded= = the candidate"
                 " population the crawl ENUMERATED, at every ceiling and exclude setting. unsupported_ext= counts source/text-looking files"
                 " outside that population (binary/asset extensions are deliberately not counted — an unindexed .png is a picture, not a"
                 " language this build failed to read — and neither is a file an exclude or the repository's own ignore rules hid:"
                 " requested absence, not an unread language; the grep verb's unindexed scan reads exactly this class, nothing hidden);"
                 " its per-extension breakdown is the <e x= files=/> rows, which the map header rolls"
                 " up as unindexed= — a TOP-6 list, and the map's unindexed_exts= beside it names how many DISTINCT such"
                 " extensions exist, present exactly when that list was cut and absent when it is complete."
                 " excluded_dirs= counts SUBTREES an exclude pruned: the walk stopped at the directory, so how many files"
                 " are under them is UNKNOWN, not zero, and they are in no count here. pruned_dirs= counts the subtrees this build ALWAYS"
                 " prunes by policy — the committed noise/vendor/build denylist and any directory holding a CMakeCache.txt — with the same"
                 " consequence: the walk stopped there, their contents are UNKNOWN rather than zero, and they are in no count here. Each is rowed:"
                 " why=\"pruned-package\" when a build-output name (build, dist, out, target, captures) holds its own __init__.py, a real package"
                 " this denylist removed, else why=\"pruned-dir\", both bytes=\"0\". The two"
                 " are separate because the answer to \"why is my tree missing\" differs: one is a rule you passed, the other is a rule this"
                 " build carries. degraded_parse= / minified_suspect= count the h rows."
                 " ignored= is ignored_files= on the map: files git's OWN ignore rules cover"
                 " (.gitignore / .git/info/exclude / core.excludesFile), tested LAST — after the extension, the exclude and the built-in"
                 " denylist — so it only ever counts a file that would OTHERWISE have been indexed, and the accounting invariant above"
                 " reads indexed= + oversize= + excluded= + ignored=. ignored_dirs= counts SUBTREES those rules pruned, with the same"
                 " consequence excluded_dirs= carries: the walk stopped at the directory, contents UNKNOWN rather than zero. Both classes"
                 " are rowed (why=\"ignored\" for the files, why=\"ignored-dir\" for the subtrees, bytes=\"0\" on a subtree because a"
                 " directory has no size this verb can honestly report). ignore_mode= names WHICH rule set applied: git (consulted and"
                 " applied), off (the no-ignore flag), unavailable (no git work tree at this root, or no git binary — the full walk), root-ignored"
                 " (the root is ITSELF inside an ignored subtree, so honouring the rules would empty the map — the full walk). Only"
                 " ignore_mode=\"git\" can put a non-zero number beside the two counters; every other mode means nothing was consulted, which"
                 " is not the same claim as nothing being ignored."
                 " unmeasured= counts indexed files this run never parsed (a doc-format file extracted by the doc pass, a binary sniff or"
                 " nesting guard refusal, a read failure) — they are absent from the health counts, not clean. rows_capped=\"1\" means a row"
                 " list hit its 500-row ceiling, so the rows are a SAMPLE of the count beside them; every count stays exact. A zero means"
                 " none found. -->";

// §SEC1 — the crawl-boundary clause, written ONLY into a document that carries escaped-root rows, on the same
// absent-means-nothing-happened rule as the nest-refused clause below, so every other --skipped document stays
// byte-identical. This is the class's DEFINITION: the map header carries escaped_root= with no in-band clause
// of its own (buildUnindexedAttr's note records the seven-byte floor headroom that forbids one there).
void writeEscapedRootLegend( rw::XmlWriter& w, const rw::CrawlSkips& cs )
{
    if( cs.escapedFiles == 0 )
    {
        return;
    }
    w.write( "<!-- escaped_root= counts files the crawl REFUSED TO READ because a symlink inside the root resolved to a target OUTSIDE it."
             " Each is one f why=\"escaped-root\" row naming the IN-ROOT LINK — never its target, since a refusal that printed the path it"
             " declined to open would hand back part of what it withheld — with bytes=\"0\" as NOT MEASURED for the same reason (sizing the"
             " file means following the link). Tested FIRST, before the extension is classified, because the unsupported-ext population is"
             " read and served by the grep verb's unindexed scan. A symlink whose target stays inside the root is ordinary and is indexed"
             " normally; this counts only the ones that left. These files are in NO other count here and were never opened. Hard links"
             " cannot be detected this way and are not covered. -->" );
}

// M1 — the untracked-build clause, written ONLY into a document that carries untracked-build rows (escaped_root='s
// absent-means-nothing-happened rule), so every other --skipped document stays byte-identical. The class's DEFINITION.
inline constexpr std::string_view kUntrackedBuildLegend =
             "<!-- untracked_build= counts files left out of a build/ directory the crawl ENTERED only because git tracks files"
             " under it: build/ is pruned by name as build output unless git tracks files there, and then only the TRACKED files"
             " are indexed. Each is one f why=\"untracked-build\" row. Tested after the ignore rules, so a file git already ignores"
             " is counted as ignored= instead; the accounting invariant adds untracked_build= to its drop classes. --no-ignore"
             " indexes them. -->";

// The nest-refused clause of the legend, written ONLY into a document that carries nest-refused rows — the same
// absent-means-nothing-happened rule nest_refused= itself follows — so every other --skipped document stays byte-identical.
void writeNestRefusedLegend( rw::XmlWriter& w, const rw::CrawlSkips& cs )
{
    if( cs.nestRefusedFiles == 0 )
    {
        return;
    }
    // #157: generalized from a Kotlin-only clause. Four independent guards feed this one row kind — ext=
    // on the row is what tells them apart, so why= stays the single reused token every one of them writes.
    char clause[ 1280 ];
    rw::formatTo( clause, sizeof( clause ),
                  "<!-- nest_refused= counts indexed files a pre-parse nesting guard REFUSED so that parsing them could not take the"
                  " process down or run away: a .json file nesting brackets/braces more than {} levels (superlinear error recovery),"
                  " a .yml/.yaml file nesting blocks more than {} levels or a markdown-family file nesting blockquotes/lists more than"
                  " {} levels (both memory-safety — the vendored scanner's serialize() has no bounds check past that), or a .kt file"
                  " whose string templates nest more than {} levels deep (the vendored Kotlin scanner's string stack gives out near"
                  " 512). Each is one <f why=\"nest-refused\" bytes= ext=/> row, ext= naming which guard fired. Such a file IS inside"
                  " indexed= and unmeasured=, contributes no symbols, and is not one of the accounting invariant's drop classes. The"
                  " structural-query walk behind match/pattern/lint applies the SAME refusal (see their own nest_refused=) rather than"
                  " parsing a file ingest already declined. -->",
                  rw::kMaxJsonNestDepth, rw::kMaxYamlNestDepth, rw::kMaxMdBlockDepth, rw::kMaxKotlinStringNestDepth );
    w.write( clause );
}

// The extract-partial clause, on nest-refused's rule: written ONLY into a document that carries extract-partial rows.
// the reST clause names ingest_rest.h resttier::kMaxRestUnits / kMaxRestDepth by value; restdocscheck (H) pins it
void writeExtractPartialLegend( rw::XmlWriter& w, const rw::CrawlSkips& cs )
{
    if( cs.extractPartialFiles == 0 )
    {
        return;
    }
    w.write( "<!-- extract_partial= counts indexed files whose extracted facts are PARTIAL: an extraction pass stopped at a nesting"
             " bound it will not descend past (Elixir module/alias chains, imports nested past their container bound, reST/Sphinx"
             " units past 20000 per file or titles and directives nested past 64 levels), the"
             " grammar's tags query was unavailable, or the extraction stopped part-way on an internal failure (the facts before it"
             " are kept). Each is one <f why=\"extract-partial\" bytes= ext=/> row. Such a file IS inside indexed=, its symbols and"
             " edges may be missing, and it is never cached as whole, so the next run extracts it again. -->" );
}

// MEMBER-MACRO RE-PARSE (src/macroreparse.h, gate test/macroreparsecheck.sh) — the reading of why=macro-blanked,
// macro_blanked= and macro_blanked_files=, written only into a report that carries them, so a corpus with no re-parsed
// file keeps every byte. XML comment text: no double hyphen, so the verbs are named in words.
constexpr const char* kMacroBlankedSkippedLegend =
    "<!-- why=macro-blanked on an <h> row = this file's symbols come from a SECOND parse. Its first parse held error bytes,"
    " so macro_blanked= semicolon-less ALL-CAPS function-like macro invocations, each alone on its line directly inside a"
    " class/struct/union body (a shape the C-family grammars misread as a field missing its semicolon, letting one body"
    " swallow what follows it), were replaced by spaces with every offset and line unchanged, and that re-parse was adopted"
    " because it held STRICTLY FEWER error bytes; names, spans and bodies still read the original bytes. err=, err_ratio="
    " and degraded-parse on such a row describe the ADOPTED parse: a row without degraded-parse parsed clean once blanked."
    " A blanked invocation stays a use of the macro name for the uses verb (role=type, as the unrepaired parse recorded"
    " it) but is no call edge, and identifiers inside its parentheses are not recorded. macro_blanked_files= on the root"
    " counts such rows. Nothing is dropped. In a Metal source (a .metal file, or a .h whose own bytes name Metal:"
    " [[kernel]], [[buffer(n)]], metal_stdlib or using namespace metal) macro_blanked= also counts the Metal spans masked for that same re-parse: a kernel, vertex or fragment"
    " stage qualifier, a device, constant, threadgroup or thread address space, the attributes between template and an"
    " explicit instantiation, and a specifier, pragma or loop macro; every identifier beside them is still recorded. -->";

// RUST PRECISE-CAPTURE RE-PARSE (src/rustusebounds.h, gate test/macroreparsecheck.sh section R) — the reading of
// why=use-bounds-blanked, use_bounds_blanked= and use_bounds_blanked_files=, written only into a report that carries them.
constexpr const char* kUseBoundsBlankedSkippedLegend =
    "<!-- why=use-bounds-blanked on an <h> row = this Rust file's symbols come from a SECOND parse. Its first parse held"
    " error bytes, so use_bounds_blanked= precise-capturing bounds (a use<..> list on an impl Trait, which this build's"
    " Rust grammar predates) were replaced by spaces with every offset and line unchanged, and that re-parse was adopted"
    " because it held STRICTLY FEWER error bytes; names, spans and bodies still read the original bytes. A use<..> list"
    " names only generic parameters and lifetimes already in scope, so no definition, call or type use is lost. err=,"
    " err_ratio= and degraded-parse on such a row describe the ADOPTED parse. use_bounds_blanked_files= on the root"
    " counts such rows. Nothing is dropped. -->";

// §L1 — one indexed file the health pass flagged. `fileIndex` indexes IngestResult::files.
struct SkipHealthFinding
{
    std::size_t fileIndex = 0;
    bool        degraded  = false;   // the parse holds ERROR/MISSING nodes
    bool        minified  = false;   // whitespace frequency under the threshold
    std::uint32_t extentSuspectSyms = 0;   // extent honesty: definitions here carrying extent_suspect= (0 ⇒ none flagged)
    std::uint32_t macroBlanked      = 0;   // member-macro re-parse: invocations blanked for the adopted parse (0 ⇒ first parse)
    std::uint32_t useBoundsBlanked  = 0;   // its Rust layer: use<..> bounds blanked for the adopted parse (0 ⇒ first parse)
};

// §L1 — the health pass's whole answer: the flagged files, plus the counts the root discloses.
struct SkipHealthReport
{
    std::vector<SkipHealthFinding> findings;
    std::size_t                    degraded   = 0;
    std::size_t                    minified   = 0;
    std::size_t                    unmeasured = 0;   // indexed but never parsed — NOT the same as clean
    std::size_t                    extentSuspectFiles = 0;   // extent honesty: files holding >= 1 flagged definition
    std::size_t                    macroBlankedFiles  = 0;   // member-macro re-parse: files whose symbols come from a re-parse
    std::size_t                    useBoundsBlankedFiles = 0;   // its Rust layer: files re-parsed with use<..> bounds blanked
};

// §L1 — classify every indexed file's recorded health against the two disclosure thresholds.
//
// The thresholds live HERE and not in ingest deliberately: the ingest carries facts (error-node counts,
// whitespace counts), this carries the presentation choice about where to draw a line, and keeping the two
// apart is what lets the legend state the threshold beside the raw numbers a reader would use to
// second-guess it. Cheap — four u32s per file, no I/O.
//
// fileBytes == 0 is the ingest's NOT-MEASURED sentinel (an indexed file always has a size): the file was
// never parsed — a doc-format file the doc post-pass extracted, a binary-sniff or nesting-guard refusal, a
// read failure. Those are counted as unmeasured and are absent from the other two counts, because "we did
// not look" is not "we looked and it was clean".
// extent honesty — how many flagged definitions (Symbol::extentSuspect != 0) each file holds, indexed by fileId.
std::vector<std::uint32_t> extentSuspectCountsByFile( const rw::IngestResult& ing )
{
    std::vector<std::uint32_t> counts( ing.files.size(), 0 );
    for( const rw::Symbol& s : ing.symbols )
    {
        if( s.extentSuspect != 0 && s.fileId < counts.size() )
        {
            ++counts[ s.fileId ];
        }
    }
    return counts;
}

SkipHealthReport classifySkipHealth( const rw::IngestResult& ing )
{
    using namespace rw;
    SkipHealthReport out;
    // extent honesty: a file holding any flagged definition gets an <h> row even when its parse is clean (the
    // signature-swallow shape is legal C) — this verb is where "WHICH files" gets answered.
    const std::vector<std::uint32_t> suspectSyms = extentSuspectCountsByFile( ing );
    for( std::size_t f = 0; f < ing.files.size(); ++f )
    {
        const FileHealth    h       = f < ing.fileHealth.size() ? ing.fileHealth[ f ] : FileHealth{};
        const std::uint32_t suspect = suspectSyms[ f ];
        out.extentSuspectFiles += suspect > 0 ? 1u : 0u;
        // fileBytes == 0 is the NOT-MEASURED sentinel: counted as unmeasured and never degraded/minified (both predicates
        // below are false at 0 bytes), so such a file is rowed only if it still holds a flagged definition — never hidden.
        out.unmeasured += h.fileBytes == 0 ? 1u : 0u;
        const bool          degraded = rw::fileParseDegraded( ing, f );   // the ONE predicate (model.h) — grep + refusals route through it too
        const bool          minified = rw::hasMinifiedLines( h );            // likewise the one minified-line verdict (ingest.h); --lint's isMinifiedHealth implies it
        const bool          blanked  = rw::isMacroBlankedHealth( h );   // member-macro re-parse: rowed even when the adopted parse is clean
        const bool          useBlank = rw::isUseBoundsBlankedHealth( h );   // its Rust layer: the same rule
        out.degraded += degraded ? 1u : 0u;
        out.minified += minified ? 1u : 0u;
        out.macroBlankedFiles += blanked ? 1u : 0u;
        out.useBoundsBlankedFiles += useBlank ? 1u : 0u;
        if( degraded || minified || suspect > 0 || blanked || useBlank )
        {
            out.findings.push_back( { f, degraded, minified, suspect, h.macroBlanked, h.useBoundsBlanked } );
        }
    }
    return out;
}

// §L1 — the <f why="oversize"> rows (§P0.5d's original population), each carrying the ceiling that dropped
// it so `bytes > limit` is self-evident per row.
// R-E (2026-08-17 harvest): rootPrefix empty ⇒ p= keeps sk.path unchanged (multi-root, or no single root to
// strip) — sk.path/sf.path/hr's ing.files[] lookup below are already-materialized copies of the crawl's own
// spelling (see emitGrepReport's note), so this relativizes them at PRINT time, same convention every other
// lens's pathRel uses.
void writeOversizeRows( rw::XmlWriter& w, std::vector<char>& esc, const std::vector<rw::SkippedOversize>& rows,
                        std::string_view rootPrefix = {} )
{
    for( const rw::SkippedOversize& sk : rows )
    {
        char row[ 96 ];
        const std::string_view rp = rootPrefix.empty() ? std::string_view( sk.path ) : rw::sarif::rootRelativeUri( sk.path, rootPrefix );
        w.write( "<f p=\"" );  w.write( rw::escapeXml( rp, esc ) );
        rw::formatTo( row, sizeof( row ), "\" why=\"oversize\" bytes=\"{}\" limit=\"{}\"/>",
                       ( unsigned long long ) sk.sizeBytes, ( unsigned long long ) sk.limitBytes );
        w.write( row );
    }
}

// §L1 — the <f> rows for the two non-size drop classes. `why` is a caller-supplied literal from a CLOSED
// vocabulary (excluded / unsupported-ext), never data — see test/fixedbufsweep.sh's row for this buffer.
// §N6-C — the ignore mode as one stable token. A LABEL, not a boolean: "unavailable" and "root-ignored"
// both mean the full walk ran, and a reader debugging a corpus needs to tell them apart.
const char* ignoreModeLabel( rw::IgnoreMode m ) noexcept
{
    switch( m )
    {
        case rw::IgnoreMode::Git:         return "git";
        case rw::IgnoreMode::Off:         return "off";
        case rw::IgnoreMode::RootIgnored: return "root-ignored";
        case rw::IgnoreMode::Unavailable: break;
    }
    return "unavailable";
}

void writeDropRows( rw::XmlWriter& w, std::vector<char>& esc, const std::vector<rw::SkippedFile>& rows, const char* why,
                    std::string_view rootPrefix = {} )
{
    for( const rw::SkippedFile& sf : rows )
    {
        char row[ 96 ];
        const std::string_view rp = rootPrefix.empty() ? std::string_view( sf.path ) : rw::sarif::rootRelativeUri( sf.path, rootPrefix );
        w.write( "<f p=\"" );  w.write( rw::escapeXml( rp, esc ) );
        rw::formatTo( row, sizeof( row ), "\" why=\"{}\" bytes=\"{}\" ext=\"", why, ( unsigned long long ) sf.sizeBytes );
        w.write( row );
        w.write( rw::escapeXml( sf.ext, esc ) );
        w.write( "\"/>" );
    }
}

// §L1 — the <e> rows: the FULL unindexed-extension histogram. Uncapped here on purpose; the map header's
// unindexed= is the capped roll-up, and this verb is the surface a reader comes to for the whole list.
void writeUnindexedExtRows( rw::XmlWriter& w, std::vector<char>& esc, const std::vector<rw::UnindexedExt>& rows )
{
    for( const rw::UnindexedExt& ue : rows )
    {
        char row[ 64 ];
        w.write( "<e x=\"" );  w.write( rw::escapeXml( ue.ext, esc ) );
        rw::formatTo( row, sizeof( row ), "\" files=\"{}\"/>", ( unsigned long long ) ue.files );
        w.write( row );
    }
}

// §L1 — the <h> rows: files that ARE indexed and STAY indexed, flagged for the reader. Both raw numbers and
// both ratios are emitted on every row, whichever class fired, so a reader can second-guess either
// threshold without re-running anything. err_ratio is over the FILE's bytes; ws_freq is over the leading
// sample, which is its own denominator — hence two ratios and not one.
// §L1 + extent honesty — an <h> row's why=: the reasons that fired, in their fixed order, comma-joined.
std::string healthWhyList( const SkipHealthFinding& hr )
{
    const std::array<std::pair<bool, std::string_view>, 5> reasons = { { { hr.degraded, "degraded-parse" },
                                                                         { hr.minified, "minified-suspect" },
                                                                         { hr.extentSuspectSyms > 0, "extent-suspect" },
                                                                         { hr.macroBlanked > 0, "macro-blanked" },
                                                                         { hr.useBoundsBlanked > 0, "use-bounds-blanked" } } };
    return rw::firedList( reasons );
}

// The root's absent-at-zero health counts, in their fixed order: extent_suspect_files= (h rows carrying
// why=extent-suspect), then macro_blanked_files= (h rows carrying why=macro-blanked). Every absent-at-zero count this
// verb adds to a row or to its root spells through rw::countAttrXmlOrEmpty (graphlegend.h, shared with declined_calls=):
// composed, never the fixed `row`/`hdr` buffers, so the fixed-buffer sweep's population is unchanged.
std::string skippedHealthRootAttrs( const SkipHealthReport& health )
{
    return rw::countAttrXmlOrEmpty( "extent_suspect_files", health.extentSuspectFiles ) + rw::countAttrXmlOrEmpty( "macro_blanked_files", health.macroBlankedFiles )
         + rw::countAttrXmlOrEmpty( "use_bounds_blanked_files", health.useBoundsBlankedFiles );
}

// extent honesty + member-macro re-parse — each reading rides ONLY a report that carries its rows, so a corpus with
// neither keeps every byte of this document.
void writeSkippedHealthLegends( rw::XmlWriter& w, const SkipHealthReport& health )
{
    if( health.extentSuspectFiles > 0 )
    {
        w.write( "<!-- why=extent-suspect on an <h> row = the file holds extent_suspect_syms= definitions whose extent, scope or kind"
                 " FAILED a containment check (the map and bundle rows carry the reasons as extent_suspect=: name, head, scope, error);"
                 " joined to the parse-health reasons comma-separated, and rowed even when the parse itself is clean."
                 " extent_suspect_files= on the root counts such rows. Nothing is dropped. -->" );
    }
    if( health.macroBlankedFiles > 0 )
    {
        w.write( kMacroBlankedSkippedLegend );
    }
    if( health.useBoundsBlankedFiles > 0 )
    {
        w.write( kUseBoundsBlankedSkippedLegend );
    }
}

void writeHealthRows( rw::XmlWriter& w, std::vector<char>& esc, const rw::IngestResult& ing,
                      const std::vector<SkipHealthFinding>& findings, std::string_view rootPrefix = {} )
{
    for( const SkipHealthFinding& hr : findings )
    {
        // an unmeasured file reaches here only when it still holds a flagged definition: no health record, no ratio
        const rw::FileHealth h       = hr.fileIndex < ing.fileHealth.size() ? ing.fileHealth[ hr.fileIndex ] : rw::FileHealth{};
        const std::size_t    sample  = h.fileBytes < rw::kHealthWsSampleBytes ? h.fileBytes : rw::kHealthWsSampleBytes;
        const double         errFrac = h.fileBytes == 0 ? 0.0 : double( h.errBytes ) / double( h.fileBytes );
        const double         wsFrac  = sample == 0 ? 1.0 : double( h.wsBytes ) / double( sample );
        char row[ 192 ];
        const std::string_view rp = rootPrefix.empty() ? std::string_view( ing.files[ hr.fileIndex ] ) : rw::sarif::rootRelativeUri( ing.files[ hr.fileIndex ], rootPrefix );
        w.write( "<h p=\"" );  w.write( rw::escapeXml( rp, esc ) );
        rw::formatTo( row, sizeof( row ), "\" why=\"{}\" err=\"{}\" err_ratio=\"{:.3f}\" ws_freq=\"{:.3f}\" min_bytes=\"{}\" bytes=\"{}\"",
                       healthWhyList( hr ), h.errNodes, errFrac, wsFrac, h.minifiedLineBytes, h.fileBytes );
        w.write( row );
        w.write( rw::countAttrXmlOrEmpty( "extent_suspect_syms", hr.extentSuspectSyms ) );
        w.write( rw::countAttrXmlOrEmpty( "macro_blanked", hr.macroBlanked ) );
        w.write( rw::countAttrXmlOrEmpty( "use_bounds_blanked", hr.useBoundsBlanked ) );
        w.write( "/>" );
    }
}

// W3-S item 3 (2026-08-19) — corpus composition BY LANGUAGE. §L1 answers "what did the crawl DROP" in
// full (unindexed=, the <e>/<f>/<h> rows above); nothing answers "what IS this corpus, by language" —
// unindexed= names languages the build could not read at all, but a reader still cannot tell a
// 90%-Python repo from a 90%-C++ one from anything the tool prints. One count per rw::Lang, sorted
// deterministically (never hash-map iteration order — the same discipline unindexedExts' own
// lessUnindexedExt follows).
//
// files= is derived from SYMBOLS, not a second file-extension table: every symbol already carries the
// exact Lang ingest assigned it (Symbol::lang, ingest.cpp's real per-file grammar decision — the single
// source of truth), so re-deriving language from a hand-mirrored extension list (the way lintrules.h's
// langOfPath admittedly does, "kept in sync by hand", for its OWN narrower dependency-analysis purpose)
// would risk a SECOND, drifting classification for the same fact. Trade-off, stated once rather than
// buried in a caveat comment: a file that produced zero symbols (empty, or a language whose grammar
// found nothing extractable) is not attributed to any language row here. This under-counts files= by
// exactly that population — never inflates it, and never silently double-counts — so files= is a FLOOR
// on any given language's true file count, same convention as skipped_oversize=/unindexed= use
// elsewhere in this file (never a fabricated total). symbols= has no such gap: it is the exact,
// already-computed Symbol::lang tally, a total on every run.
struct LangCount { rw::Lang lang; std::uint64_t files = 0, symbols = 0; };

// files DESC, name ASC tiebreak — the SAME mixed-direction swapped-std::tie shape lessUnindexedExt
// (model.h) uses, so a reader who has already learned that ordering reads this one for free.
bool lessLangCount( const LangCount& a, const LangCount& b ) noexcept
{
    const std::string_view an = rw::langTag( a.lang ), bn = rw::langTag( b.lang );
    return std::tie( b.files, an ) < std::tie( a.files, bn );
}

/// Count indexed files and symbols by language and return rows ordered by file count and language name.
std::vector<LangCount> computeLangCounts( const rw::IngestResult& ing )
{
    using namespace rw;
    // fileLangOf[f] = the Lang every symbol in file f agrees on (ingest parses one file under one
    // grammar, Metal/CUDA's C++/CUDA-as-a-language routing included, so there is nothing to disambiguate
    // — the last write among a file's own symbols is the same value every earlier one already wrote).
    std::vector<Lang> fileLangOf( ing.files.size(), Lang::Unknown );
    std::array<std::uint64_t, kLangCount> symbolTally {};   // model.h kLangCount — NEVER a spelled-out enumerator
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < fileLangOf.size() )
        {
            fileLangOf[ s.fileId ] = s.lang;
        }
        if( std::size_t( s.lang ) < symbolTally.size() )
        {
            ++symbolTally[ std::size_t( s.lang ) ];
        }
    }
    std::array<std::uint64_t, kLangCount> fileTally {};     // model.h kLangCount — NEVER a spelled-out enumerator
    for( Lang l : fileLangOf )
    {
        if( l != Lang::Unknown && std::size_t( l ) < fileTally.size() )
        {
            ++fileTally[ std::size_t( l ) ];
        }
    }
    std::vector<LangCount> out;
    for( std::size_t i = 0; i < fileTally.size(); ++i )
    {
        if( fileTally[i] == 0 && symbolTally[i] == 0 )
        {
            continue;   // absent = this language contributed nothing, never a printed zero row
        }
        out.push_back( { Lang( i ), fileTally[i], symbolTally[i] } );
    }
    std::sort( out.begin(), out.end(), lessLangCount );
    return out;
}

void writeLangRows( rw::XmlWriter& w, std::vector<char>& esc, const std::vector<LangCount>& rows )
{
    for( const LangCount& lc : rows )
    {
        char row[ 64 ];
        w.write( "<lang n=\"" );  w.write( rw::escapeXml( rw::langTag( lc.lang ), esc ) );
        rw::formatTo( row, sizeof( row ), "\" files=\"{}\" symbols=\"{}\"/>",
                       ( unsigned long long ) lc.files, ( unsigned long long ) lc.symbols );
        w.write( row );
    }
}

// §L1 — the <skipped …> open tag's counters, up to (not including) root= and the closing '>'; runSkipped writes those two,
// because root= is unbounded and must never enter this fixed buffer (the V1-1 truncation class). Every value here is an
// integer or a closed-vocabulary literal, so the bound is arithmetic — test/fixedbufsweep.sh rows `hdr` and `nestAttr`.
void writeSkippedHeader( rw::XmlWriter& w, const rw::IngestResult& ing, const SkipHealthReport& health, std::size_t maxFileBytes )
{
    using namespace rw;
    const CrawlSkips& cs = ing.crawlSkips;
    char hdr[ 768 ];   // seventeen counters, each up to 20 digits, + ignore_mode= — sized well clear of a truncated count
    // mirror ingest()'s own zero-ceiling clamp so the header states the EFFECTIVE bound, never a raw 0
    const std::size_t effectiveMax = maxFileBytes == 0 ? kDefaultMaxFileBytes : maxFileBytes;
    const bool        rowsCapped   = cs.excluded.size() < cs.excludedFiles || cs.unsupported.size() < cs.unsupportedFiles
                                  || cs.ignored.size() < cs.ignoredFiles || cs.ignoredDirRows.size() < cs.ignoredDirs   // §N6-C
                                  || cs.prunedDirRows.size() + cs.prunedPackageRows.size() < cs.prunedDirs              // #478 gap 3
                                  || cs.nestRefused.size() < cs.nestRefusedFiles
                                  || cs.extractPartial.size() < cs.extractPartialFiles
                                  || cs.escaped.size() < cs.escapedFiles                                                // §SEC1
                                  || cs.untrackedBuild.size() < cs.untrackedBuildFiles;                                 // M1
    char nestAttr[ 48 ] = "";   // absent when zero, like every attribute that only a rare corpus can make non-zero
    if( cs.nestRefusedFiles > 0 )
    {
        rw::formatTo( nestAttr, sizeof( nestAttr ), " nest_refused=\"{}\"", ( unsigned long long ) cs.nestRefusedFiles );
    }
    // same absent-when-zero rule; a std::string, so it adds no fixed buffer (20 digits at most, well inside hdr's slack)
    const std::string partialAttr = cs.extractPartialFiles > 0 ? " extract_partial=\"" + std::to_string( cs.extractPartialFiles ) + "\"" : std::string();
    char escAttr[ 48 ] = "";    // §SEC1 — same absent-when-zero rule: only a tree carrying an escaping symlink pays a byte
    if( cs.escapedFiles > 0 )
    {
        rw::formatTo( escAttr, sizeof( escAttr ), " escaped_root=\"{}\"", ( unsigned long long ) cs.escapedFiles );
    }
    // M1 — the same rule, printed right after it: only a tracked build/ that held an untracked file pays a byte
    const std::string untrackedAttr = cs.untrackedBuildFiles > 0 ? " untracked_build=\"" + std::to_string( cs.untrackedBuildFiles ) + "\"" : std::string();
    rw::formatTo( hdr, sizeof( hdr ),
                   "<skipped indexed=\"{}\" oversize=\"{}\" excluded=\"{}\" unsupported_ext=\"{}\" excluded_dirs=\"{}\""
                   " pruned_dirs=\"{}\" ignored=\"{}\" ignored_dirs=\"{}\" ignore_mode=\"{}\""
                   " degraded_parse=\"{}\" minified_suspect=\"{}\"{} unmeasured=\"{}\" max_file_size=\"{}\" json_ceiling=\"{}\""
                   " yaml_ceiling=\"{}\"{}{}{}{}",
                   ing.files.size(), ing.skippedOversize.size(),
                   ( unsigned long long ) cs.excludedFiles, ( unsigned long long ) cs.unsupportedFiles,
                   ( unsigned long long ) cs.excludedDirs, ( unsigned long long ) cs.prunedDirs,
                   ( unsigned long long ) cs.ignoredFiles, ( unsigned long long ) cs.ignoredDirs, ignoreModeLabel( cs.ignoreMode ),
                   health.degraded, health.minified,
                   skippedHealthRootAttrs( health ),   // extent_suspect_files= then macro_blanked_files=, each absent at 0
                   health.unmeasured,
                   effectiveMax, kMaxJsonConfigBytes, kMaxYamlConfigBytes,
                   std::string_view( nestAttr ), std::string_view( partialAttr ), std::string( escAttr ) + untrackedAttr, rowsCapped ? " rows_capped=\"1\"" : "" );
    w.write( hdr );
}

// §P0.5d / §L1 — --skipped: WHY the index does not contain a file, and which files it DOES contain but
// cannot vouch for. The disclosure doctrine ("every truncation is disclosed") applied to the corpus itself.
//
// §P0.5d built this verb around ONE drop reason: the header said HOW MANY files a size ceiling dropped and
// this verb named WHICH. §L1 closes what that left open — the verb answered `oversize="0"` on a tree it had
// passed over wholesale, which reads as "index complete" and is the honesty contract's own failure mode (a
// zero meaning "none exists" rather than "none found"). Two additions, both measured against real corpora:
//
//   * the DROP taxonomy grows why=excluded and why=unsupported-ext beside why=oversize. The second is the
//     load-bearing one: it is how a whole LANGUAGE disappears. On facebook/infer (11 923 files, ~60% OCaml,
//     which this build has no grammar for) the map's top-ranked symbols were meaningless test fixtures and
//     nothing anywhere said the primary language had contributed nothing.
//   * a SECOND row kind, <h>, for files that ARE indexed and stay indexed but whose extraction cannot be
//     vouched for: degraded-parse (ERROR/MISSING nodes in the tree) and minified-suspect (whitespace
//     frequency under the threshold). Run over 252 deliberately-invalid Python files this verb used to
//     report a clean bill of health while every symbol it had drawn from them was garbage. NOTHING is
//     dropped by either flag — this lane only ever adds disclosure.
//
// The binary-sniff and read-failure parse skips are still deliberately NOT drop rows: those files keep their
// fileId and stay inside files=. They now surface as unmeasured= instead — present in the corpus, absent
// from the health counts, which is the honest position for a file that was never parsed.
// Read-only; exit 0 always: a report, not a gate.
std::optional<int> runSkipped( const MainDispatch& d )
{
    using namespace rw;
    const Config&       cfg = d.cfg;
    const IngestResult& ing = d.ing;
    if( !cfg.skippedList )
    {
        return std::nullopt;
    }
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         skSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  skRootPrefix = skSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  skRootEsc;
    const std::string  skRootAttr   = skSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], skRootEsc ) ) + "\"" ) : std::string();

    {
        XmlWriter         w( stdout );
        std::vector<char> esc;

        const SkipHealthReport health = classifySkipHealth( ing );

        w.write( kSkippedLegend );
        writeSkippedHealthLegends( w, health );
        const CrawlSkips& cs = ing.crawlSkips;
        writeEscapedRootLegend( w, cs );                            // §SEC1 — only into a document that has escaped-root rows
        w.write( cs.untrackedBuildFiles != 0 ? kUntrackedBuildLegend : std::string_view() );   // M1 — only beside untracked-build rows
        writeNestRefusedLegend( w, cs );                            // only into a document that has nest-refused rows
        writeExtractPartialLegend( w, cs );                         // only into a document that has extract-partial rows
        writeSkippedHeader( w, ing, health, cfg.maxFileBytes );    // the <skipped …> counters, up to root=
        // R-E: root= is unbounded (a deep absolute path), so it is NOT folded into the fixed `hdr` buffer
        // above (the V1-1 truncation class main.cpp's own history warns about) — written separately as the
        // std::string it already is, then the tag is closed.
        w.write( skRootAttr );
        w.write( ">" );

        writeOversizeRows( w, esc, ing.skippedOversize, skRootPrefix );
        writeDropRows( w, esc, cs.excluded,    "excluded", skRootPrefix );
        writeDropRows( w, esc, cs.unsupported, "unsupported-ext", skRootPrefix );
        writeDropRows( w, esc, cs.escaped,        "escaped-root", skRootPrefix );  // §SEC1: links whose target left the root
        writeDropRows( w, esc, cs.untrackedBuild, "untracked-build", skRootPrefix );   // M1: untracked files in a tracked build/
        writeDropRows( w, esc, cs.prunedPackageRows, "pruned-package", skRootPrefix );   // #478 gap 3: a real package the denylist took
        writeDropRows( w, esc, cs.prunedDirRows,  "pruned-dir",  skRootPrefix );   // #478 gap 3: every other policy prune
        writeDropRows( w, esc, cs.ignored,        "ignored",     skRootPrefix );   // §N6-C: the files git's rules covered
        writeDropRows( w, esc, cs.ignoredDirRows, "ignored-dir", skRootPrefix );   // §N6-C: the subtrees they pruned
        writeDropRows( w, esc, cs.nestRefused,    "nest-refused", skRootPrefix );  // indexed, then refused by the Kotlin nesting guard
        writeDropRows( w, esc, cs.extractPartial, "extract-partial", skRootPrefix );   // indexed, facts partial (ingest_prewarm.h)
        writeUnindexedExtRows( w, esc, cs.unindexedExts );
        writeHealthRows( w, esc, ing, health.findings, skRootPrefix );
        writeLangRows( w, esc, computeLangCounts( ing ) );   // W3-S item 3: corpus composition by language
        w.write( "</skipped></ctx>" );
    }
    std::fputc( '\n', stdout );
    return 0;
}

// The CPU/GPU CONTRACT verb: --layout=STRUCT. layout.h owns the whole
// computation (the lexical field walk, the offset arithmetic, the static_assert sweep, the mirror diff);
// this handler resolves the flag, refuses loudly on a bare/unknown name, and maps the verdict to an exit
// code. Deliberately MULTI-ROOT capable — "does the service's copy of this struct still match the client's"
// is exactly a merged-graph question, and the mirror check is the reason the field note asked for it.
std::optional<int> runLayout( const MainDispatch& d )
{
    using namespace rw;
    const Config& cfg = d.cfg;

    if( !cfg.layoutFlag )
    {
        return std::nullopt;
    }

    if( cfg.layoutStruct.empty() )
    {
        rw::emitTo( stderr, "ripwire: --layout needs a struct/class name (e.g. --layout=AudioUniforms, or --layout=file.h:Name)\n" );
        return 1;
    }

    const layout::LayoutResult result = layout::computeLayout( d.ing, cfg.layoutStruct );
    if( !result.found )
    {
        // Three very different refusals. A name that IS indexed but carries no C-family aggregate body is a
        // Python/Java/Go/Rust/Swift class or a forward declaration — saying "no such struct" there would be
        // flatly wrong and send the reader hunting for a spelling mistake that does not exist. An `enum`/
        // `enum class`/`enum struct` (§P6.11) is its own case, named explicitly: it used to fall through to
        // findDefBody's generic aggregate scan (a scoped enum's head contains the word "class"/"struct" too)
        // and silently degrade to a confident modeled="1" zero-field struct instead of refusing.
        if( result.unreadableDefs > 0 )
        {
            // Not "no such struct": the name IS indexed and its definition's file could not be read when this ran. Exit 3,
            // "could not verify" — the contract was not checked, which is neither a refusal of the input nor a break.
            rw::emitTo( stderr, "ripwire: --layout: '{}' is indexed, but {} definition file(s) could not be read (removed or unreadable since the index) — no layout computed\n",
                        std::string_view( cfg.layoutStruct.data(), cfg.layoutStruct.size() ), result.unreadableDefs );
            return 3;
        }
        else if( result.enumCandidates > 0 )
        {
            rw::emitTo( stderr, "ripwire: --layout: '{}' is an enum, --layout models structs (a scoped/unscoped enum's underlying type is not a byte layout)\n", std::string_view( cfg.layoutStruct.data(), cfg.layoutStruct.size() ) );
        }
        else if( result.bodilessCandidates > 0 )
        {
            rw::emitTo( stderr, "ripwire: --layout: '{}' is indexed but has no C-family aggregate body — this verb models C/C++/ObjC byte layout only\n", std::string_view( cfg.layoutStruct.data(), cfg.layoutStruct.size() ) );
        }
        else
        {
            // F13: the struct set is loaded and 494 names wide — offer the near-miss from it, exactly as
            // every SYMBOL selector one keystroke away does, instead of only "try --grep=<what you typed>".
            rw::emitTo( stderr, "ripwire: --layout: no indexed struct/class named '{}'{} (try --grep={} to find its spelling)\n", std::string_view( cfg.layoutStruct.data(), cfg.layoutStruct.size() ),
                          rw::nearestAggregateName( d.ing, cfg.layoutStruct ).c_str(), std::string_view( cfg.layoutStruct.data(), cfg.layoutStruct.size() ) );
        }
        return 1;
    }
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const std::string_view layoutRootArg = ( d.ing.realPaths.empty() && cfg.roots.size() == 1 ) ? cfg.roots[0] : std::string_view();
    layout::writeLayout( stdout, result, layoutRootArg );
    // exit 2 = mirror drift or a contradicted tripwire (a break it SAW); exit 3 = a definition, or a file the assertion
    // scan reads, it could not read, so the contract was not fully verified (unreadable= / asserts_unreadable= on the
    // root say which); 0 = verified, no break
    return layout::layoutContractBroken( result ) ? 2 : ( result.isIncomplete() ? 3 : 0 );
}

// --field-affinity[=STRUCT]: the CACHE-LOCALITY lens. src/fieldaffinity.h owns the whole computation (the
// aggregate modelling pass, the member-access enumeration, the affinity graph, Chilimbi's separation weight
// and the two findings); this handler resolves the flag, refuses a filter that names nothing modelable, and
// emits. Exit 0 ALWAYS on a successful run — this is a report and its findings are ADVICE, so wiring it to a
// non-zero exit would make a non-monotonic axis (see the header's Go-fieldalignment caution) into a gate.
// Single-root by construction: the offset model reads on-disk paths, which a merged workspace relabels.
std::optional<int> runFieldAffinity( const MainDispatch& d )
{
    using namespace rw;
    const Config& cfg = d.cfg;

    if( !cfg.fieldAffinity )
    {
        return std::nullopt;
    }
    if( d.multiRoot )
    {
        rw::emitTo( stderr, "ripwire: --field-affinity is single-root only (the offset model reads on-disk paths, "
                              "which a merged workspace relabels) — run it once per root\n" );
        return 1;
    }

    const fieldaffinity::AffResult res =
        fieldaffinity::computeFieldAffinity( d.ing, d.fanIn, cfg.fieldAffinityStruct );

    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h) — always
    // true here (the multi-root refusal above already returned), but ing.realPaths.empty() is still the
    // canonical guard so this cannot silently diverge if that invariant ever changes.
    const bool         faSingleRoot = d.ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  faRootPrefix = faSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  faRootEsc;
    const std::string  faRootAttr   = faSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], faRootEsc ) ) + "\"" ) : std::string();

    // A filter that matched no modelable aggregate is a REFUSAL, not an empty report: an empty
    // <fieldaffinity/> reads as "this struct has no co-access", which is a different and much stronger
    // claim than "this name never resolved to a C-family aggregate body this verb can model".
    if( !cfg.fieldAffinityStruct.empty() && res.rows.empty() && res.structsTotal == 0 )
    {
        rw::emitTo( stderr, "ripwire: --field-affinity: no indexed C-family struct/class named '{}'{} with any attributed "
                              "field access (this verb models C/C++/ObjC only; try --layout={} for its declared layout)\n", std::string_view( cfg.fieldAffinityStruct.data(), cfg.fieldAffinityStruct.size() ),
                      rw::nearestAggregateName( d.ing, cfg.fieldAffinityStruct ).c_str(), std::string_view( cfg.fieldAffinityStruct.data(), cfg.fieldAffinityStruct.size() ) );
        return 1;
    }

    fieldaffinity::writeFieldAffinity( stdout, res, faRootPrefix, faRootAttr );
    return 0;
}

// §A8.6: "how many communities count as a real module" — size>=2, i.e. NOT an isolated singleton. Shared by
// emitCommunitiesReport (below) and emitCommunityDrill's `modules=`, so the two verbs' modules= counts use
// the identical predicate and cannot drift into two different numbers under one attribute name.
std::uint32_t nonIsolatedModuleCount( const CommunityMembers& members )
{
    std::uint32_t modules = 0;
    for( const rw::SmallVec<rw::NodeId, 2>& mem : members )
    {
        if( mem.size() >= 2 )
        {
            ++modules;
        }
    }
    return modules;
}

// --communities: cluster the call graph into cohesive modules (Louvain) + cross-module bridge edges.
// Its own function (the named-verb-handler shape): §P8 added a
// real windowing step to the module row list, and the emitter was already the whole of runCommunities.
int emitCommunitiesReport( const rw::Config& cfg, const rw::IngestResult& ing, const rw::Graph& g )
{
    using namespace rw;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         cmSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  cmRootPrefix = cmSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  cmRootEsc;
    const std::string  cmRootAttr   = cmSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], cmRootEsc ) ) + "\"" ) : std::string();

    const rw::Communities   cm   = rw::communities( g );
    const auto [ rank, prIters, prConverged ] = rankGraph( g );
    const rw::RankDisclosure prD{ prIters, prConverged, true };   // W2-F: this document is PageRank-ordered
    const std::uint32_t      K    = cm.count;
    const std::uint32_t      N    = std::uint32_t( ing.symbols.size() );

    CommunityMembers members( K );
    for( NodeId i = 0; i < N; ++i )
    {
        members[cm.comm[i]].push_back( i );
    }
    const CommunityPresentation presentation = communityPresentation( ing, g, members, rank, cmRootPrefix );

    HashMap<std::uint64_t, std::uint32_t> bridge;   // (min,max) community pair → inter-module edge count
    for( NodeId u = 0; u < N; ++u )
    {
        for( std::uint32_t k = g.outOff[u]; k < g.outOff[u + 1]; ++k )
        {
            const std::uint32_t cu = cm.comm[u], cv = cm.comm[ g.outTargets[k] ];
            if( cu == cv )
            {
                continue;
            }
            const std::uint32_t a = std::min( cu, cv ), b = std::max( cu, cv );
            ++bridge[ ( std::uint64_t( a ) << 32 ) | b ];
        }
    }

    // V6: rank mass (sum of PageRank over a community's members) is the primary ordering key — see
    // communityRankMass's comment for why raw size alone under-ranks small load-bearing hubs.
    std::vector<float> mass( K );
    for( std::uint32_t c = 0; c < K; ++c )
    {
        mass[c] = communityRankMass( members[c], rank );
    }
    std::vector<std::uint32_t> order( K );
    for( std::uint32_t c = 0; c < K; ++c )
    {
        order[c] = c;
    }
    std::sort( order.begin(), order.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return massSizeIdLess( a, b, mass, members ); } );

    const std::uint32_t modules  = nonIsolatedModuleCount( members );
    const IsolateStats  isolates = isolateStats( ing, g, members );

    // §P8: --limit/--offset were accepted and ignored — the listing always emitted the same 30 largest
    // modules. The row list is `order` filtered to real modules (size>=2), already deterministic
    // (V6: rank-mass desc, then size desc, then community id), so materialize it once and window it.
    // --limit raises or lowers the historic 30 cap; the bridge listing keeps its own 12 cap (it is a
    // second, independent report, not a continuation of the module rows), which is why shown_bridges=
    // keeps its own count.
    std::vector<std::uint32_t> moduleOrder;
    moduleOrder.reserve( modules );
    for( std::uint32_t c : order )
    {
        if( members[c].size() >= 2 )
        {
            moduleOrder.push_back( c );
        }
    }
    const PageWindow  cmpw = pageWindow( moduleOrder.size(), effectiveRowCap( cfg.pageLimit, 30 ), cfg.pageOffset );
    char              cmab[ 192 ];

    // §P8 vocabulary — src/pageview.h, THE TRUNCATION VOCABULARY, rules 1+3+6. TWO independent listings, so
    // the noun-prefixed shown_<noun>= form stays (a bare shown= cannot serve both) and each gains the
    // <noun>_capped="0|1" bit it lacked: shown_modules="30" beside modules="207" left the subtraction to
    // the caller. Only the module listing is --limit-windowed, so only it takes the paging half.
    //
    // §P8/N4: and ONLY the paging half — pagingDisclosure, not pageDisclosure. The full helper also emitted
    // a bare shown=/capped= for that same module listing, so a paged <communities> carried shown_modules="3"
    // AND shown="3" (always equal, by construction — both are cmpw's width). Two names for one fact is the
    // vocabulary drift §P8 exists to remove, and here it was worse than drift: a parser that summed the two
    // listings would double-count the modules. The noun-prefixed pair is the one rule 1 requires when
    // several listings coexist, so it is the one that survives.
    const std::uint32_t shownModules     = std::uint32_t( cmpw.end - cmpw.begin );
    const std::size_t   shownBridges     = std::min<std::size_t>( bridge.size(), 12 );
    const unsigned      isModulesCapped  = unsigned( shownModules < moduleOrder.size() );
    const unsigned      isBridgesCapped  = unsigned( shownBridges < bridge.size() );
    // §B8.1 (CA4): each <community> row printed size= beside a member listing silently cut at 5, with no
    // shown=/capped= companion — pageview.h rules 2+3, on the one listing in this report that lacked them
    // (the root's two listings have carried shown_<noun>=/<noun>_capped= since §P8). The drill verb on the
    // SAME module id emits shown=/capped= for the identical listing, so the two views of one module
    // disagreed about whether a cut had happened. Per rule 2, size= IS this element's total, so the pair is
    // the bare shown=/capped= form the drill verb uses, not a noun-prefixed one.
    rw::emitTo( stdout, "<!-- ripwire communities: cohesive call-graph modules (Louvain); bridge=cross-module edges; isolated=call-graph-edgeless symbols; "
                 "drill= names the verb that takes an id= from a row below. On each module row size= is its TRUE member count while "
                 "shown=/capped= describe the member list printed here: this listing is fixed at the 5 top-ranked members and is NOT "
                 "widened by limit=/offset= (those page the MODULE rows). capped=1 means members were dropped; drill= names the verb "
                 "that pages the full member list of one module. raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it). "
                 "{}{}-->{}", rw::graphCountFloorBrief( rw::graphGaugeClauses( g ) ).c_str(), rw::renderDisclosure( prD, rw::DiscloseAs::LegendClause ).c_str(), rw::rootRelPathsLegend( cmSingleRoot ) );
    // §P11.6 drill=: the id= values below were the only identifiers this tool emitted that no verb took
    // back. The follow-up verb is named ON THE ROOT ELEMENT rather than in the doc comment, because an XML
    // comment may not contain a double hyphen (G4) and its entity escapes are NOT expanded — a caller would
    // read a literal "&#45;&#45;". As an attribute value the flag is exact, parseable and pasteable.
    rw::emitTo( stdout, "<communities drill=\"--community=ID\" modules=\"{}\" shown_modules=\"{}\" modules_capped=\"{}\" bridges=\"{}\" shown_bridges=\"{}\" bridges_capped=\"{}\" isolated=\"{}\" isolated_decl=\"{}\" isolated_header=\"{}\" isolated_source=\"{}\" isolated_doc=\"{}\" connected_singletons=\"{}\" symbols=\"{}\"{}{}{}>",
                 modules, shownModules, isModulesCapped,
                 bridge.size(), shownBridges, isBridgesCapped, isolates.total, isolates.declaration,
                 isolates.header, isolates.source, isolates.document, isolates.connectedSingletons, N,
                 ( pagingDisclosure( cmab, sizeof( cmab ), moduleOrder.size(), cmpw.end, cfg.pageLimit, cfg.pageOffset )
                   + rw::renderDisclosure( prD, rw::DiscloseAs::XmlAttrs ) ).c_str(),
                 cmRootAttr.c_str(),
                 rw::graphCountFloorAttrXml( g ).c_str()  );   // H5/M15: gauge + marker; modules=/bridges=/isolated= partition the name-based CSR
    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
    for( std::size_t moduleIndex = cmpw.begin; moduleIndex < cmpw.end; ++moduleIndex )
    {
        const std::uint32_t      c   = moduleOrder[ moduleIndex ];
        rw::SmallVec<NodeId, 2>& mem = members[c];
        std::sort( mem.begin(), mem.end(), [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
        const std::size_t topN = std::min<std::size_t>( 5, mem.size() );
        rw::emitTo( stdout, "<community id=\"{}\" size=\"{}\" dir=\"{}\" label=\"{}\" shown=\"{}\" capped=\"{}\">", c, std::size_t( mem.size() ),
                     ex( presentation.directory[c] ).c_str(), ex( presentation.label[c] ).c_str(),
                     topN, unsigned( topN < mem.size() )  );   // §B8.1: rules 2+3 — size= is the total, this pair is the cut
        for( std::size_t i = 0; i < topN; ++i )
        {
            const Symbol&           s  = ing.symbols[ mem[i] ];
            const std::string_view  rp = cmSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ s.fileId ], cmRootPrefix ) : std::string_view( ing.files[ s.fileId ] );
            rw::emitTo( stdout, "<member t=\"{}\" n=\"{}\" p=\"{}:{}\"/>", symTag( s.kind ), ex( s.name ).c_str(), ex( rp ).c_str(), s.line );
        }
        rw::emitTo( stdout, "</community>" );
    }
    std::vector<std::pair<std::uint64_t, std::uint32_t>> br( bridge.begin(), bridge.end() );
    std::sort( br.begin(), br.end(), []( const auto& a, const auto& b ) { return a.second != b.second ? a.second > b.second : a.first < b.first; } );
    const std::size_t topB = shownBridges;
    for( std::size_t i = 0; i < topB; ++i )
    {
        const std::uint32_t a = std::uint32_t( br[i].first >> 32 );
        const std::uint32_t b = std::uint32_t( br[i].first & 0xffffffffu );
        rw::emitTo( stdout, "<bridge a=\"{}\" b=\"{}\" from_label=\"{}\" to_label=\"{}\" edges=\"{}\"/>", a, b,
                     ex( presentation.label[a] ).c_str(), ex( presentation.label[b] ).c_str(), br[i].second );
    }
    rw::emitTo( stdout, "</communities>" );
    return 0;
}

std::optional<int> runCommunities( const MainDispatch& d )
{
    if( d.cfg.communities )
    {
        return emitCommunitiesReport( d.cfg, d.ing, d.g ); // body: emitCommunitiesReport() above
    }
    return std::nullopt;
}

// --community=ID (§P11.6): drill into ONE module. --communities and --zoom PRINT module ids and no verb
// ACCEPTED one — a 274-member module showed five members and the chain ended there. Those ids were the
// only identifiers the tool emitted that nothing took back, which is §P8's selector-chain gap at module
// granularity, on the two verbs whose entire output is module ids.
//
// The id space is the FULL Louvain partition (0..count-1), not the size>=2 subset --communities LISTS: an
// id is a fact about the partition, and refusing a legal-but-unlisted singleton would mean the drill-down
// disagreed with the clustering it drills into. A singleton simply reports size="1".
int emitCommunityDrill( const rw::Config& cfg, const rw::IngestResult& ing, const rw::Graph& g )
{
    using namespace rw;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         cdSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  cdRootPrefix = cdSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  cdRootEsc;
    const std::string  cdRootAttr   = cdSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], cdRootEsc ) ) + "\"" ) : std::string();

    const Communities   cm = communities( g );
    const std::uint32_t K  = cm.count;
    const std::uint32_t N  = std::uint32_t( ing.symbols.size() );

    // The id is a number or it is a typo — a non-numeric value must never be read as module 0. §P0: an id
    // outside the partition is a mistake, not an empty module, so the refusal names the legal range AND
    // the nearest legal id (the caller is holding a number and needs to know which numbers exist).
    std::uint64_t parsed  = 0;
    bool          numeric = !cfg.communityId.empty();
    for( char ch : cfg.communityId )
    {
        if( !strkern::isAsciiDigit( ch ) ) { numeric = false; break; }
        parsed = std::min<std::uint64_t>( parsed * 10 + std::uint64_t( ch - '0' ), 0xffffffffull );
    }
    if( !numeric || parsed >= K )
    {
        if( K == 0 )
        { rw::emitTo( stderr, "ripwire: --community: this corpus has no call-graph modules to drill into\n" );  return 1; }
        rw::emitTo( stderr, "ripwire: --community: '{}' is not a module id — valid ids are 0..{} (the id= values --communities "
                              "and --zoom print); nearest valid id: {}\n", std::string_view( cfg.communityId.data(), cfg.communityId.size() ), K - 1,
                      numeric ? K - 1 : 0u );
        return 1;
    }
    const std::uint32_t want = std::uint32_t( parsed );

    CommunityMembers members( K );
    for( NodeId i = 0; i < N; ++i )
    {
        members[cm.comm[i]].push_back( i );
    }

    // §A8.6: this root used to print the FULL partition size (K, isolated singletons included) under the
    // SAME attribute name (`modules=`) the parent uses for the non-isolated count — 9x apart on this repo.
    // `partition=` (below) now carries the full label space; `modules=` uses nonIsolatedModuleCount(), the
    // PARENT's exact predicate, so the two agree.
    const std::uint32_t modulesNonIsolated = nonIsolatedModuleCount( members );

    // dir=/label= come from the SAME communityPresentation the parent uses, so the two rows for one id
    // cannot drift into two derivations of "what is this module called".
    const auto [ rank, prIters, prConverged ] = rankGraph( g );
    const rw::RankDisclosure prD{ prIters, prConverged, true };   // W2-F: this document is PageRank-ordered
    const CommunityPresentation presentation = communityPresentation( ing, g, members, rank, cdRootPrefix );

    rw::SmallVec<NodeId, 2>& mem = members[ want ];
    std::sort( mem.begin(), mem.end(), [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );

    // bridges: this module's cross-module edges only, counted per PEER module (both directions summed —
    // the parent's <bridge> is undirected too, so "how coupled are these two" means the same thing here).
    HashMap<std::uint32_t, std::uint32_t> peerEdges;
    for( NodeId u = 0; u < N; ++u )
    {
        for( std::uint32_t k = g.outOff[u]; k < g.outOff[u + 1]; ++k )
        {
            const std::uint32_t cu = cm.comm[u], cv = cm.comm[ g.outTargets[k] ];
            if( cu == cv )
            {
                continue;
            }
            if( cu == want )
            {
                ++peerEdges[cv];
            }
            else if( cv == want )
            {
                ++peerEdges[cu];
            }
        }
    }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> peers( peerEdges.begin(), peerEdges.end() );
    std::sort( peers.begin(), peers.end(), []( const auto& a, const auto& b )
               { return a.second != b.second ? a.second > b.second : a.first < b.first; } );

    // §P8 / src/pageview.h: the MEMBER listing is the primary windowed one (rule 6) — this is the verb that
    // exists because five preview rows were not enough, so its cap must be raisable. The bridge listing is
    // independent and discloses through its own noun-prefixed pair.
    const PageWindow  mpw          = pageWindow( mem.size(), effectiveRowCap( cfg.pageLimit, 40 ), cfg.pageOffset );
    const std::size_t shownMembers = mpw.end - mpw.begin;
    const std::size_t shownBridges = std::min<std::size_t>( peers.size(), 12 );
    char              mpab[ kPageDisclosureCap ];
    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };

    rw::emitTo( stdout, "<!-- ripwire community: ONE module from the communities/zoom partition — its ranked members and its bridge edges to "
                 "other modules. size= is the module's TRUE member count; shown=/capped= are this page. partition= is the FULL label "
                 "space (every id 0..partition-1, incl. isolated singletons) — the range the id= argument ranges over; modules= counts "
                 "the NON-isolated communities (size>=2), the SAME predicate the communities-listing verb's modules= uses, so parent "
                 "and child agree. This verb PAGES its member list, so a cut page carries the standard quartet: total= is the full member "
                 "count the page was taken from, has_more=\"1\" says rows remain past this page, next_offset= is the value to paste back as "
                 "offset= to get them, and limit=/offset= are the window you asked for (limit=0 means the default cap). {}{}-->{}", rw::graphCountFloorBrief( rw::graphGaugeClauses( g ) ).c_str(), rw::renderDisclosure( prD, rw::DiscloseAs::LegendClause ).c_str(), rw::rootRelPathsLegend( cdSingleRoot ) );
    rw::emitTo( stdout, "<community id=\"{}\" size=\"{}\" dir=\"{}\" label=\"{}\" bridges=\"{}\" shown_bridges=\"{}\" bridges_capped=\"{}\" partition=\"{}\" modules=\"{}\"{}{}{}>",
                 want, std::size_t( mem.size() ), ex( presentation.directory[ want ] ).c_str(), ex( presentation.label[ want ] ).c_str(),
                 peers.size(), shownBridges, unsigned( shownBridges < peers.size() ), K, modulesNonIsolated,
                 ( pageDisclosure( mpab, sizeof( mpab ), shownMembers, mem.size(), mpw.end, cfg.pageLimit, cfg.pageOffset, true )
                   + rw::renderDisclosure( prD, rw::DiscloseAs::XmlAttrs ) ).c_str(),
                 cdRootAttr.c_str(),
                 rw::graphCountFloorAttrXml( g ).c_str()  );   // H5/M15: gauge + marker; size=/bridges= are a partition of the name-based CSR
    for( std::size_t i = mpw.begin; i < mpw.end; ++i )
    {
        const Symbol&           s  = ing.symbols[ mem[i] ];
        const std::string_view  rp = cdSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ s.fileId ], cdRootPrefix ) : std::string_view( ing.files[ s.fileId ] );
        rw::emitTo( stdout, "<member t=\"{}\" n=\"{}\" p=\"{}:{}\"/>", symTag( s.kind ), ex( s.name ).c_str(), ex( rp ).c_str(), s.line );
    }
    for( std::size_t i = 0; i < shownBridges; ++i )
    {
        rw::emitTo( stdout, "<bridge to=\"{}\" to_label=\"{}\" edges=\"{}\"/>", peers[i].first, ex( presentation.label[ peers[i].first ] ).c_str(), peers[i].second );
    }
    rw::emitTo( stdout, "</community>" );
    return 0;
}

std::optional<int> runCommunityDrill( const MainDispatch& d )
{
    if( !d.cfg.communityFlag )
    {
        return std::nullopt;
    }
    if( d.cfg.communityId.empty() )
    {
        rw::emitTo( stderr, "ripwire: --community needs a module ID — take one from the id= values --communities "
                              "or --zoom print, e.g. --community=12\n" );
        return 1;
    }
    return emitCommunityDrill( d.cfg, d.ing, d.g );
}

std::optional<int> runZoom( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;

    // --zoom[=depth]: the NESTED module hierarchy (multi-level Louvain) — contract each community into a
    // super-node and re-run Louvain, repeatedly, until the top has ≤10 modules (or `=depth` levels). Output is
    // an INDENTED tree (top module → child modules → … → the finest community's top-ranked symbols); each node
    // is labelled by its dominant directory + symbol count. Cross-module BRIDGES at the top level are always
    // shown, ranked by traffic. `--zoom --mermaid` emits the same hierarchy as a nested-subgraph diagram.
    // Deterministic: multiLevelCommunities is byte-stable (id-order local-moving at every level); the renderer
    // visits children/symbols in a fixed (V6: rank-mass desc, size desc, id asc / rank desc, id asc) order.
    if( cfg.zoom )
    {
        const std::uint32_t N = std::uint32_t( ing.symbols.size() );
        // depth: --zoom=D caps at D levels (≥1). default (0) = auto: contract until ≤10 top modules.
        const std::uint32_t maxLevels = cfg.zoomDepth > 0 ? std::uint32_t( cfg.zoomDepth ) : 8u;
        const std::uint32_t maxTop    = cfg.zoomDepth > 0 ? 1u : 10u;   // explicit depth ⇒ contract as far as the cap allows
        const rw::ZoomHierarchy h    = rw::multiLevelCommunities( g, maxTop, maxLevels );
        const auto [ rank, prIters, prConverged ] = rankGraph( g );
        const rw::RankDisclosure prD{ prIters, prConverged, true };   // W2-F: this document is PageRank-ordered

        const std::size_t        L    = h.levels.size();                // ≥1 always (level 0 present)

        // per-level, per-group: member symbol ids (for size, dominant dir, and leaf top-symbols). members[l][gid].
        std::vector<CommunityMembers> members( L );
        for( std::size_t l = 0; l < L; ++l )
        {
            members[l].assign( h.counts[l], {} );
            for( NodeId i = 0; i < N; ++i )
            {
                members[l][h.levels[l][i]].push_back( i );
            }
        }

        // V6: per-level rank mass — see communityRankMass's comment (--communities uses the identical key)
        // and perLevelRankMass's comment (why this is precomputed once rather than per comparator call).
        const std::vector<std::vector<float>> mass = perLevelRankMass( members, rank );

        // children[l][gid] = the level-(l-1) groups whose parent is gid (l≥1). Inverts h.parentOf[l-1].
        std::vector<std::vector<std::vector<std::uint32_t>>> children( L );
        for( std::size_t l = 1; l < L; ++l )
        {
            children[l].assign( h.counts[l], {} );
            const std::vector<std::uint32_t>& par = h.parentOf[l - 1];   // level (l-1) group → level l group
            for( std::uint32_t cg = 0; cg < h.counts[l - 1]; ++cg )
            {
                children[l][par[cg]].push_back( cg );
            }
        }

        // dominant directory of a level-l group (most-frequent parent dir of its member files; ties → lexicographically first).
        const auto domDirOf = [ & ]( std::size_t l, std::uint32_t gid ) -> std::string
        {
            rw::HashMap<std::string, std::uint32_t> dirCount;
            for( NodeId n : members[l][gid] )
            {
                std::string_view  p  = ing.files[ ing.symbols[n].fileId ];
                const std::size_t sl = p.rfind( '/' );
                ++dirCount[ std::string( sl == std::string_view::npos ? p : p.substr( 0, sl ) ) ];
            }
            std::string d;  std::uint32_t best = 0;
            for( const auto& [dir, cnt] : dirCount )
            {
                if( cnt > best || ( cnt == best && dir < d ) )
                {
                    best = cnt;
                    d = dir;
                }
            }
            return d;
        };

        // top-level modules (groups with ≥2 symbols), highest rank-mass first, size- then id-tiebroken — the
        // same "a lone symbol is not a module" rule as --communities, and (V6) the same ordering key.
        const std::size_t        topL = L - 1;
        std::vector<std::uint32_t> topOrder;
        for( std::uint32_t gid = 0; gid < h.counts[topL]; ++gid )
        {
            if( members[topL][gid].size() >= 2 )
            {
                topOrder.push_back( gid );
            }
        }
        std::sort( topOrder.begin(), topOrder.end(),
                  [ & ]( std::uint32_t a, std::uint32_t b ) { return massSizeIdLess( a, b, mass[topL], members[topL] ); } );

        // top-level cross-module bridges (between the FINEST communities, summed onto top-module pairs), ranked.
        // We count finest-community→finest-community call edges, then lift each endpoint to its top-level module.
        const std::vector<std::uint32_t>& topOf = h.levels[topL];        // symbol → top module
        rw::HashMap<std::uint64_t, std::uint32_t> bridge;               // (min,max) top-module pair → edge count
        for( NodeId u = 0; u < N; ++u )
        {
            for( std::uint32_t k = g.outOff[u]; k < g.outOff[u + 1]; ++k )
            {
                const std::uint32_t tu = topOf[u], tv = topOf[ g.outTargets[k] ];
                if( tu == tv )
                {
                    continue;
                }
                const std::uint32_t a = std::min( tu, tv ), b = std::max( tu, tv );
                ++bridge[ ( std::uint64_t( a ) << 32 ) | b ];
            }
        }

        if( cfg.mermaid )
        {
            // nested-subgraph diagram: one subgraph per top module; its child modules (next-finer level) are
            // nodes inside; bridge edges connect top modules. Deterministic node ids = "L<level>_<gid>".
            // W2-F: mermaid has no attribute grammar — the note is emitted ONLY on the truncating exit, as a
            // mermaid COMMENT so the diagram still renders with the warning attached.
            rw::emitTo( stdout, "{}", rw::renderDisclosure( prD, rw::DiscloseAs::MermaidNote ).c_str() );
            rw::emitTo( stdout, "%% ripwire --zoom --mermaid: nested module hierarchy (multi-level Louvain). subgraph = top module, inner node = sub-module (dir, symbol count); edge = cross-module call count. Render at mermaid.live.\n" );
            rw::emitTo( stdout, "flowchart TB\n" );
            std::vector<char> esc;
            const auto ex = [ & ]( std::string_view s ) -> std::string { std::string r( s ); for( char& ch : r ) { if( ch == '"' ) { ch = '\''; } } return r; };
            // cut-fix E: the diagram's three fixed caps (10 top modules, 8 child modules, 5 symbols a subgraph) cut
            // silently. Mermaid has no attributes, so each cut is a `%%` comment in the vocabulary's words, emitted
            // only where the cut happened: one after the header for the top modules, one inside each cut subgraph.
            const std::size_t maxTopShown = std::min<std::size_t>( 10, topOrder.size() );
            if( maxTopShown < topOrder.size() )
            {
                rw::emitTo( stdout, "%% top modules shown={} total={} capped=1\n", maxTopShown, topOrder.size() );
            }
            for( std::size_t ti = 0; ti < maxTopShown; ++ti )
            {
                const std::uint32_t t = topOrder[ti];
                rw::emitTo( stdout, "  subgraph sgL{}_{} [\"{}<br/>{}\"]\n", topL, t, ex( domDirOf( topL, t ) ).c_str(), std::size_t( members[topL][t].size() ) );
                if( topL >= 1 )
                {
                    std::vector<std::uint32_t> kids = children[topL][t];
                    std::sort( kids.begin(), kids.end(),
                              [ & ]( std::uint32_t a, std::uint32_t b ) { return massSizeIdLess( a, b, mass[topL - 1], members[topL - 1] ); } );
                    const std::size_t maxKids = std::min<std::size_t>( 8, kids.size() );
                    if( maxKids < kids.size() )
                    {
                        rw::emitTo( stdout, "    %% child modules shown={} total={} capped=1\n", maxKids, kids.size() );
                    }
                    for( std::size_t ki = 0; ki < maxKids; ++ki )
                    {
                        rw::emitTo( stdout, "    nL{}_{}[\"{}<br/>{}\"]\n", topL - 1, kids[ki], ex( domDirOf( topL - 1, kids[ki] ) ).c_str(), std::size_t( members[topL - 1][ kids[ki] ].size() ) );
                    }
                }
                else   // single-level (no coarsening happened): show the module's top symbols as inner nodes
                {
                    rw::SmallVec<NodeId, 2> mem = members[topL][t];
                    std::sort( mem.begin(), mem.end(), [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
                    const std::size_t maxS = std::min<std::size_t>( 5, mem.size() );
                    if( maxS < mem.size() )
                    {
                        rw::emitTo( stdout, "    %% symbols shown={} total={} capped=1\n", maxS, mem.size() );
                    }
                    for( std::size_t si = 0; si < maxS; ++si )
                    {
                        rw::emitTo( stdout, "    sL{}_{}_{}[\"{}\"]\n", topL, t, si, ex( ing.symbols[ mem[si] ].name ).c_str() );
                    }
                }
                rw::emitTo( stdout, "  end\n" );
            }
            std::vector<char> shownTop( h.counts[topL], 0 );
            for( std::size_t ti = 0; ti < maxTopShown; ++ti )
            {
                shownTop[topOrder[ti]] = 1;
            }
            std::vector<std::pair<std::uint64_t, std::uint32_t>> br( bridge.begin(), bridge.end() );
            std::sort( br.begin(), br.end(), []( const auto& a, const auto& b ) { return a.second != b.second ? a.second > b.second : a.first < b.first; } );
            for( const auto& [ key, w ] : br )
            {
                const std::uint32_t a = std::uint32_t( key >> 32 ), b = std::uint32_t( key & 0xffffffffu );
                if( !shownTop[a] || !shownTop[b] )
                {
                    continue;
                }
                rw::emitTo( stdout, "  sgL{}_{} -->|{}| sgL{}_{}\n", topL, a, w, topL, b );
            }
            return 0;
        }

        // INDENTED text tree. recurse top → finer levels; at level 0 (finest community) list the top symbols.
        std::vector<char> esc;
        const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
        // §B12.1 + §B8.1 (CA4). Two arithmetic silences on one screen, and neither is closeable from this
        // document: (1) symbols= counts the WHOLE corpus while the hierarchy holds only symbols that landed
        // in a top-level module of 2 or more — the difference (call-graph singletons) is the number the
        // sibling verb publishes as isolated= and this one published nowhere, so a reader summing the size=
        // values came up short with no clause to explain it; (2) each level-0 module printed size= beside a
        // member list silently cut at 5, with no shown=/capped= (pageview.h rules 2+3). isolated= here is
        // derived from THIS verb's own hierarchy (symbols minus the members of every top-level module,
        // shown or not), so the identity below is exact by construction rather than by agreeing with
        // another verb's independently-computed number.
        std::size_t inHierarchy = 0;
        for( std::uint32_t gid : topOrder )
        {
            inHierarchy += members[topL][gid].size();
        }
        const std::uint32_t isolatedCount = N - std::uint32_t( inHierarchy );
        rw::emitTo( stdout, "<!-- ripwire zoom: NESTED module hierarchy (multi-level Louvain); indent = one level deeper; module = dominant-dir(symbol-count); leaf lists top-ranked symbols; bridge = cross-top-module call traffic{}. "
                     "symbols= is the whole corpus; isolated= is the symbols in NO top-level module (a group of one — the same rule that makes top_modules= count only groups of 2 or more), and they reconcile exactly: "
                     "symbols= equals isolated= plus the sum of the TOP-LEVEL size= values, every one of them, including any this page did not print. "
                     "On a level-0 module size= is its true member count and shown=/capped= describe the member list printed here, which is fixed at the 5 top-ranked members and is not widened by limit=/offset= (those page the TOP-LEVEL modules); "
                     "the community drill verb pages one module's full member list by its level-0 id. A module above level 0 lists every child module, so it carries no shown=/capped= pair. "
                     // P4 (L7): the two default ceilings, defined where the reader meets them
                     "shown_levels= is how many of the levels= this document prints from the top (default 2; the zoom-levels flag sets it, 0 = all), levels_capped=1 when deeper ones are unprinted: a module AT the cut "
                     "carries children= (its child modules, none printed) instead of nesting. The top-level module rows are a WINDOW (shown=/capped=/total=/next_offset=, "
                     "default 40 by rank mass; limit=/offset= page it) and next= pastes the next page. {}{}-->",
                     bridge.size() > kZoomBridgeCap ? ", the 12 heaviest (shown_bridges=/bridges_capped=/bridges= of all pairs)" : "",
                     rw::graphCountFloorBrief( rw::graphGaugeClauses( g ) ).c_str(), rw::renderDisclosure( prD, rw::DiscloseAs::LegendClause ).c_str() );
        // §P15/§P16: top_modules= is a real, deterministically-ordered row list (size desc, id asc — the same
        // rule --communities' module listing uses) that used to print EVERY top module unconditionally, so a
        // repo with hundreds of top modules had no way to page it. --limit/--offset now window it like --uses
        // (no historic display cap, discloseCap=false ⇒ the un-paginated tag is byte-identical). --mermaid is
        // a fixed-shape diagram, not a row list (its own hard-coded top-10/top-8/top-5 caps are unaffected —
        // honorsPaging() excludes the --zoom --mermaid combination for the same reason plain --mermaid refuses).
        // P4 (L7): the default window over the top modules (kZoomTopModuleCap; --limit raises it) and the printed
        // depth (shown_levels=, default 2; --zoom-levels=N sets it, 0 = every level). Both cuts are disclosed on the
        // root and next= pastes the next page; a module AT the depth cut carries children= instead of nesting.
        const PageWindow  zoomPw = pageWindow( topOrder.size(), effectiveRowCap( cfg.pageLimit, kZoomTopModuleCap ), cfg.pageOffset );
        const std::size_t levelsShown = cfg.zoomLevelsSet ? ( cfg.zoomLevels > 0 ? std::min<std::size_t>( L, std::size_t( cfg.zoomLevels ) ) : L )
                                                          : std::min<std::size_t>( L, 2 );
        const std::size_t cutLevel    = topL + 1 - levelsShown;   // the deepest level printed; its rows carry children= when l > 0
        const bool        zoomCut     = zoomPw.end - zoomPw.begin < topOrder.size();
        // cut-fix E: the next page of the SAME hierarchy — --zoom=D changes the modules and --zoom-levels=N the depth
        // printed, so both ride with the caller's --limit (rw::pagedNext).
        const std::string zoomCall    = ( cfg.zoomDepth > 0 ? "--zoom=" + std::to_string( cfg.zoomDepth ) : std::string( "--zoom" ) )
                                      + ( cfg.zoomLevelsSet ? " --zoom-levels=" + std::to_string( cfg.zoomLevels ) : std::string() );
        const std::string zoomNext    = zoomCut ? rw::nextAttrXml( rw::pagedNext( zoomCall + crawlScopeFlags( cfg ), cfg.pageLimit, zoomPw.end ) ) : std::string();
        char              zoomAb[ kPageDisclosureCap ];
        // cut-fix E: the <bridge> rows are a SECONDARY listing cut at kZoomBridgeCap (traffic desc, so the cut drops
        // the lightest pairs), and the cut was silent: no total, no flag. secondaryCutAttrs is the pair plus the
        // total, present only on a cut (an uncut answer is byte-identical); no call pages it, so there is no next=.
        const std::size_t zoomBridgesShown = std::min<std::size_t>( kZoomBridgeCap, bridge.size() );
        rw::emitTo( stdout, "<zoom levels=\"{}\" shown_levels=\"{}\" levels_capped=\"{}\" top_modules=\"{}\" symbols=\"{}\" isolated=\"{}\"{}{}{}{}>", L, levelsShown, ( levelsShown < L ? 1 : 0 ), topOrder.size(), N, isolatedCount,
                     ( pageDisclosure( zoomAb, sizeof( zoomAb ), zoomPw.end - zoomPw.begin, topOrder.size(), zoomPw.end,
                                       cfg.pageLimit, cfg.pageOffset, zoomCut )
                       + rw::renderDisclosure( prD, rw::DiscloseAs::XmlAttrs ) ).c_str(),
                     rw::graphCountFloorAttrXml( g ).c_str(),   // H5/M15: gauge + marker; isolated=/top_modules= partition the name-based CSR
                     rw::secondaryCutAttrs( "bridges", zoomBridgesShown, bridge.size(), "bridges" ).c_str(),
                     zoomNext.c_str() );

        // a stack-free recursion via an explicit lambda (std::function — not hot). Emits <module> elements
        // nested by level; the finest level emits <member> leaves.
        std::function<void( std::size_t, std::uint32_t )> emit = [ & ]( std::size_t l, std::uint32_t gid )
        {
            // §B8.1: the shown=/capped= pair belongs ONLY to the level-0 rows — they are the ones whose
            // listing is cut. A level>0 row emits every child module, so per rule 3 ("if a verb emits no
            // shown=, it emits no capped= either") it stays a bare size= row, and the legend says which is
            // which rather than leaving a reader to infer it from an absent attribute.
            const std::size_t leafShown = ( l == 0 ) ? std::min<std::size_t>( 5, members[0][gid].size() ) : 0;
            const bool        atCut     = l > 0 && l == cutLevel;   // P4: printed, but its children are not
            rw::emitTo( stdout, "<module level=\"{}\" id=\"{}\" size=\"{}\" dir=\"{}\"", l, gid, std::size_t( members[l][gid].size() ), ex( domDirOf( l, gid ) ).c_str() );
            if( l == 0 )
            {
                rw::emitTo( stdout, " shown=\"{}\" capped=\"{}\"", leafShown, unsigned( leafShown < members[0][gid].size() ) );
            }
            if( atCut )
            {
                rw::emitTo( stdout, " children=\"{}\"", std::size_t( children[l][gid].size() ) );
            }
            rw::emitTo( stdout, ">" );
            if( atCut )
            {
                // the depth ceiling: nothing below this row is printed (shown_levels= on the root says so)
            }
            else if( l == 0 )   // finest community → list its top-ranked symbols
            {
                rw::SmallVec<NodeId, 2> mem = members[0][gid];
                std::sort( mem.begin(), mem.end(), [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
                const std::size_t topN = leafShown;
                for( std::size_t i = 0; i < topN; ++i )
                {
                    const Symbol& s = ing.symbols[ mem[i] ];
                    rw::emitTo( stdout, "<member t=\"{}\" n=\"{}\" p=\"{}:{}\"/>", symTag( s.kind ), ex( s.name ).c_str(), ex( ing.files[ s.fileId ] ).c_str(), s.line );
                }
            }
            else           // recurse into child modules (next-finer level), highest rank-mass first (V6)
            {
                std::vector<std::uint32_t> kids = children[l][gid];
                std::sort( kids.begin(), kids.end(),
                          [ & ]( std::uint32_t a, std::uint32_t b ) { return massSizeIdLess( a, b, mass[l - 1], members[l - 1] ); } );
                for( std::uint32_t cg : kids )
                {
                    emit( l - 1, cg );
                }
            }
            rw::emitTo( stdout, "</module>" );
        };
        for( std::size_t ti = zoomPw.begin; ti < zoomPw.end; ++ti )
        {
            emit( topL, topOrder[ti] );
        }

        std::vector<std::pair<std::uint64_t, std::uint32_t>> br( bridge.begin(), bridge.end() );
        std::sort( br.begin(), br.end(), []( const auto& a, const auto& b ) { return a.second != b.second ? a.second > b.second : a.first < b.first; } );
        const std::size_t topB = zoomBridgesShown;
        for( std::size_t i = 0; i < topB; ++i )
        {
            rw::emitTo( stdout, "<bridge a=\"{}\" b=\"{}\" edges=\"{}\"/>", std::uint32_t( br[i].first >> 32 ), std::uint32_t( br[i].first & 0xffffffffu ), br[i].second );
        }
        rw::emitTo( stdout, "</zoom>" );
        return 0;
    }
    return std::nullopt;
}

// §P11.8 — --tree is the session-start ORIENTATION map, and it emitted files in path order: the one order an
// orientation map must not use. On ripwire's own tree a cold agent's first 40 lines were audit-document
// section titles (long process-doc names, `AGENTS.md` among them — every one of them sorts above `src/`) and the
// code it had landed to read was pages down.
//
// Order files by their BEST symbol's rank instead — the same PageRank the per-file symbol list is already
// ordered by, so the file order and the row order finally agree on what "top" means. Path breaks ties, so the
// result is still a total, deterministic order (a sort has no tolerance band; the det-gate is what proves it,
// exactly as for the per-file symbol sort). One O(N) max-reduce, not a per-file sort: the symbol lists are
// still sorted only for the files the current page actually emits.
inline void orderFilesByBestSymbolRank( std::vector<std::uint32_t>& ford, const rw::IngestResult& ing,
                                        const std::vector<float>& rank )
{
    std::vector<float> bestRankByFile( ing.files.size(), -1.0f );
    for( rw::NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        const std::uint32_t sf = ing.symbols[i].fileId;
        if( rank[i] > bestRankByFile[sf] )
        {
            bestRankByFile[sf] = rank[i];
        }
    }
    rw::orderIdsByKeyDescPathAsc( ford, bestRankByFile, ing.files );
}

std::optional<int> runStructureText( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    const std::string&                root         = d.root;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h).
    const bool         stSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  stRootPrefix = stSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  stRootEsc;
    const std::string  stRootAttr   = stSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], stRootEsc ) ) + "\"" ) : std::string();

    // --seams: cross-module call seams (community bridges) that NO test transitively reaches — the untested
    // inter-module connections. The graph-leveraged slice of testing: an integration test guards a seam
    // between two modules. A FACT (these edges are never exercised from a test), never a mandate to test them.
    if( cfg.seams )
    {
        const auto [ rank, prIters, prConverged ] = rankGraph( g );
        const rw::RankDisclosure prD{ prIters, prConverged, true };   // W2-F: this document is PageRank-ordered
        const std::uint32_t      N    = std::uint32_t( ing.symbols.size() );

        // module = immediate parent DIRECTORY (the real subsystem) — NOT a Louvain community (one-level
        // Louvain is too fine; bridges land within one dir). A seam = a call edge crossing a dir boundary.
        std::vector<std::uint32_t> symDir;
        std::vector<std::string>   dirName;
        computeDirModules( ing, symDir, dirName, stRootPrefix );

        // testReach = everything transitively called from test files → a seam u→v is exercised if testReach[u]
        std::vector<NodeId> testSeeds;
        for( NodeId i = 0; i < N; ++i )
        {
            if( rw::isTestPath( rw::rootRelPath( ing, ing.symbols[i].fileId ) ) )
            {
                testSeeds.push_back( i );
            }
        }
        const std::vector<char> testReach = rw::forwardReach( g, testSeeds );
        std::vector<char> isTestFile( ing.files.size(), 0 );
        for( NodeId s : testSeeds )
        {
            isTestFile[ing.symbols[s].fileId] = 1;
        }
        std::uint32_t testFileCount = 0;
        for( char c : isTestFile )
        {
            testFileCount += c;
        }

        // untested cross-directory edges, grouped by DIRECTED dir pair (caller-module → callee-module)
        struct SeamEdge { NodeId u, v; };
        HashMap<std::uint64_t, std::vector<SeamEdge>> grp;
        std::uint32_t bridges = 0, untested = 0, docLinks = 0;
        for( NodeId u = 0; u < N; ++u )
        {
            for( std::uint32_t k = g.outOff[u]; k < g.outOff[u + 1]; ++k )
            {
                const NodeId        v  = g.outTargets[k];
                const std::uint32_t du = symDir[u], dv = symDir[ v ];
                if( du == dv )
                {
                    continue; // same directory — not a seam
                }
                // A link from one document section to another (a README heading naming docs/EVALS.md) is not
                // code: no test can exercise it, so it is neither a bridge nor untested. Counted in doc_links=.
                if( ing.symbols[u].kind == SymKind::Section && ing.symbols[v].kind == SymKind::Section )
                {
                    ++docLinks;
                    continue;
                }
                ++bridges;
                if( u < testReach.size() && testReach[u] )
                {
                    continue; // a test reaches the caller → exercised
                }
                ++untested;
                grp[ ( std::uint64_t( du ) << 32 ) | dv ].push_back( { u, v } );
            }
        }

        std::vector<std::pair<std::uint64_t, std::vector<SeamEdge>*>> pairs;
        // #60: does any collected seam edge have a module-scope owner as its CALLER? A top-level call across
        // a directory boundary is a real untested seam, and the kind's reading is owed wherever it is shown.
        bool stHasModScope = false;
        for( auto& kv : grp )
        {
            pairs.push_back( { kv.first, &kv.second } );
            for( const SeamEdge& e : kv.second )
            {
                stHasModScope = stHasModScope
                    || ( e.u < ing.symbols.size() && ing.symbols[ e.u ].kind == SymKind::ModuleScope );
            }
        }
        std::sort( pairs.begin(), pairs.end(), [ & ]( const auto& a, const auto& b )
                   { return a.second->size() != b.second->size() ? a.second->size() > b.second->size() : a.first < b.first; } );

        std::vector<char> esc;
        const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
        // §B12.5 — the UNIT clause is the same sentence on all three verbs that spell `untested=` (see
        // situ.h's kTestGateLegend and flipimpact.h's writeFlipHeader). Each legend was locally honest,
        // which is precisely why a reader comparing two of the numbers is misled.
        rw::emitTo( stdout, "<!-- ripwire seams: cross-directory call edges NO test reaches (untested integration seams; a fact, not a mandate). module = parent dir; seam = caller-dir -> callee-dir, spelled from= and to=. Each seam pages its own edge rows with shown=/capped=; an edge names caller= at site p= calling callee= at site cp=. UNIT: untested= here counts cross-directory call EDGES. The test gate verb spells untested= over impacted SYMBOLS and the flip verb over the defs a gate lights, so the three numbers count three different things and must never be compared or summed across verbs. raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it). {}{}{}{}-->{}",
                     rw::modScopeLegend( stHasModScope ),   // #60: exactly when a <edge caller="<file-scope>"> row is
                     docLinks > 0 ? "doc_links=N: cross-directory links between two document sections (headings, data keys), left out of bridges= and untested= because no test exercises a document link. " : "",
                     rw::graphCountFloorBrief( rw::graphGaugeClauses( g ) ).c_str(), rw::renderDisclosure( prD, rw::DiscloseAs::LegendClause ).c_str(), rw::rootRelPathsLegend( stSingleRoot ) );
        // P2.1: two nested caps, neither previously marked — at most 20 seam PAIRS, and at most 5 example
        // EDGES inside each. Each <seam> gains shown= alongside its true untested= count.
        //
        // §P8 vocabulary (see src/pageview.h, THE TRUNCATION VOCABULARY): this root used to spell BOTH
        // conventions at once — the noun-prefixed shown_seam_pairs= AND the bare capped= — so one element
        // answered "how many rows" in --communities' dialect and "were rows dropped" in --grep's. Reconciled
        // to the bare pair (rule 1): the root has exactly ONE listing (the seam pairs), and the noun-prefixed
        // form exists only to disambiguate SEVERAL listings in one element. modules=/bridges=/untested=/
        // test_files= are corpus counts, not listings, so they need no shown= companion. The <seam> children
        // already carried the target untested=/shown=/capped= and are unchanged.
        //
        // §P15/§P16: the seam-PAIR listing is deterministically sorted (size desc, dir-pair asc) — a real
        // row model, so --limit/--offset now WINDOW it instead of the fixed 20-pair display cap; --limit
        // raises or lowers that historic default exactly like --impact's 40. pageDisclosure replaces the
        // hand-rolled shown=/capped= pair with the identical bytes plus the paging half when active.
        const PageWindow  seamsPw     = pageWindow( pairs.size(), effectiveRowCap( cfg.pageLimit, 20 ), cfg.pageOffset );
        const std::size_t shownPairs  = seamsPw.end - seamsPw.begin;
        char              seamsAb[ kPageDisclosureCap ];
        const std::string docLinksAttr = docLinks > 0 ? " doc_links=\"" + std::to_string( docLinks ) + "\"" : std::string();   // present-only
        rw::emitTo( stdout, "<seams modules=\"{}\" bridges=\"{}\" untested=\"{}\"{} test_files=\"{}\" seam_pairs=\"{}\"{}{}{}>",
                     dirName.size(), bridges, untested, docLinksAttr, testFileCount, pairs.size(),
                     ( pageDisclosure( seamsAb, sizeof( seamsAb ), shownPairs, pairs.size(), seamsPw.end,
                                       cfg.pageLimit, cfg.pageOffset, true )
                       + rw::renderDisclosure( prD, rw::DiscloseAs::XmlAttrs ) ).c_str(),
                     stRootAttr.c_str(),
                     rw::graphCountFloorAttrXml( g ).c_str()  );   // H5/M15: gauge + marker; bridges=/untested=/seam_pairs= are edges of the name-based CSR
        for( std::size_t pi = seamsPw.begin; pi < seamsPw.end; ++pi )
        {
            const std::uint32_t    cu    = std::uint32_t( pairs[pi].first >> 32 ), cv = std::uint32_t( pairs[pi].first & 0xffffffffu );
            std::vector<SeamEdge>& edges = *pairs[pi].second;
            std::sort( edges.begin(), edges.end(), [ & ]( const SeamEdge& a, const SeamEdge& b )
                       { return rank[a.u] != rank[b.u] ? rank[a.u] > rank[b.u] : a.u < b.u; } );
            const std::size_t topE = std::min<std::size_t>( 5, edges.size() );
            rw::emitTo( stdout, "<seam from=\"{}\" to=\"{}\" untested=\"{}\" shown=\"{}\" capped=\"{}\">",
                         ex( dirName[cu] ).c_str(), ex( dirName[cv] ).c_str(), edges.size(), topE, topE < edges.size() ? 1 : 0 );
            for( std::size_t i = 0; i < topE; ++i )
            {
                const Symbol&           su  = ing.symbols[ edges[i].u ];
                const Symbol&           sv  = ing.symbols[ edges[i].v ];
                const std::string_view  rpu = stSingleRoot ? rw::sarif::rootRelativeUri( ing.files[su.fileId], stRootPrefix ) : std::string_view( ing.files[su.fileId] );
                const std::string_view  rpv = stSingleRoot ? rw::sarif::rootRelativeUri( ing.files[sv.fileId], stRootPrefix ) : std::string_view( ing.files[sv.fileId] );
                rw::emitTo( stdout, "<edge caller=\"{}\" p=\"{}:{}\" callee=\"{}\" cp=\"{}:{}\"/>",
                             ex( su.name ).c_str(), ex( rpu ).c_str(), su.line,
                             ex( sv.name ).c_str(), ex( rpv ).c_str(), sv.line );
            }
            rw::emitTo( stdout, "</seam>" );
        }
        rw::emitTo( stdout, "</seams>" );
        return 0;
    }

    // --mermaid: the module (directory) dependency graph as a Mermaid diagram — a HUMAN-viewable architecture
    // map. Node = directory (subsystem) sized by symbol count; edge = inter-module call count. Renders at
    // mermaid.live or in any Markdown that supports mermaid (GitHub/Obsidian/VS Code). Deterministic, no LLM.
    if( cfg.mermaid )
    {
        const std::uint32_t N = std::uint32_t( ing.symbols.size() );
        std::vector<std::uint32_t> symDir;
        std::vector<std::string>   dirName;
        computeDirModules( ing, symDir, dirName, stRootPrefix );
        const std::uint32_t M = std::uint32_t( dirName.size() );

        std::vector<std::uint32_t> sz( M, 0 );
        for( NodeId i = 0; i < N; ++i )
        {
            ++sz[symDir[i]];
        }
        HashMap<std::uint64_t, std::uint32_t> w;                       // (du<<32|dv) → cross-module call count
        for( NodeId u = 0; u < N; ++u )
        {
            for( std::uint32_t k = g.outOff[u]; k < g.outOff[u + 1]; ++k )
            {
                const std::uint32_t du = symDir[u], dv = symDir[ g.outTargets[k] ];
                if( du != dv )
                {
                    ++w[( std::uint64_t( du ) << 32 ) | dv];
                }
            }
        }

        std::vector<std::uint32_t> order( M );                         // top modules by symbol count
        for( std::uint32_t c = 0; c < M; ++c )
        {
            order[c] = c;
        }
        std::sort( order.begin(), order.end(), [ & ]( std::uint32_t a, std::uint32_t b )
                   { return sz[a] != sz[b] ? sz[a] > sz[b] : dirName[a] < dirName[b]; } );
        const std::size_t  nShown = std::min<std::size_t>( 30, M );
        std::vector<char>  shown( M, 0 );
        for( std::size_t i = 0; i < nShown; ++i )
        {
            shown[order[i]] = 1;
        }

        const std::string base = root + "/";                          // clean labels: strip the corpus root prefix
        const auto        label = [ & ]( std::uint32_t c ) -> std::string
        {
            std::string s = dirName[c];
            if( s == root )
            {
                s = "(root)";
            }
            else if( s.rfind( base, 0 ) == 0 )
            {
                s = s.substr( base.size() );
            }
            for( char& ch : s )
            {
                if( ch == '"' )
                {
                    ch = '\''; // mermaid label safety
                }
            }
            return s;
        };

        constexpr std::uint32_t minW = 3;                              // hide trivial edges for readability
        rw::emitTo( stdout, "%% ripwire --mermaid: module (directory) dependency graph — node = dir (symbol count), edge = inter-module calls (>= {}). Render at mermaid.live.\n", minW );
        rw::emitTo( stdout, "flowchart LR\n" );
        // group shown nodes by TOP-LEVEL directory component → mermaid subgraphs (visual subsystem clusters)
        HashMap<std::string, std::vector<std::uint32_t>> groups;
        std::vector<std::string>                         groupOrder;
        for( std::size_t i = 0; i < nShown; ++i )
        {
            const std::uint32_t c   = order[i];
            const std::string   lab = label( c );
            const std::size_t   sl  = lab.find( '/' );
            const auto [ it, ins ]  = groups.try_emplace( sl == std::string::npos ? lab : lab.substr( 0, sl ) );
            if( ins )
            {
                groupOrder.push_back( it->first );
            }
            it->second.push_back( c );
        }
        std::size_t gi = 0;
        for( const std::string& gname : groupOrder )
        {
            const std::vector<std::uint32_t>& gnodes = groups[ gname ];
            const bool wrap = gnodes.size() > 1;                       // wrap multi-node subsystems; lone dirs stay bare
            if( wrap )
            {
                rw::emitTo( stdout, "  subgraph sg{} [\"{}\"]\n", gi, gname.c_str() );
            }
            for( std::uint32_t c : gnodes )
            {
                rw::emitTo( stdout, "{}n{}[\"{}<br/>{}\"]\n", wrap ? "    " : "  ", c, label( c ).c_str(), sz[c] );
            }
            if( wrap )
            {
                rw::emitTo( stdout, "  end\n" );
            }
            ++gi;
        }
        std::vector<std::pair<std::uint64_t, std::uint32_t>> edges( w.begin(), w.end() );
        std::sort( edges.begin(), edges.end(), []( const auto& a, const auto& b ) { return a.first < b.first; } );
        for( const auto& [ key, weight ] : edges )
        {
            const std::uint32_t du = std::uint32_t( key >> 32 ), dv = std::uint32_t( key & 0xffffffffu );
            if( weight < minW || !shown[du] || !shown[dv] )
            {
                continue;
            }
            rw::emitTo( stdout, "  n{} -->|{}| n{}\n", du, weight, dv );
        }
        return 0;
    }

    // --report: an at-a-glance architecture summary (markdown) — modules + god-files + cycles + top symbols
    // + cross-module bridges. Synthesizes the deterministic analyses; no git, no LLM. (graphify's GRAPH_REPORT)
    if( cfg.report )
    {
        const std::uint32_t      N    = std::uint32_t( ing.symbols.size() );
        const std::uint32_t      F    = std::uint32_t( ing.files.size() );
        const rw::Communities   cm   = rw::communities( g );
        const auto [ rank, prIters, prConverged ] = rankGraph( g );
        const rw::RankDisclosure prD{ prIters, prConverged, true };   // W2-F: this document is PageRank-ordered

        CommunityMembers members( cm.count );
        for( NodeId i = 0; i < N; ++i )
        {
            members[cm.comm[i]].push_back( i );
        }
        const CommunityPresentation presentation = communityPresentation( ing, g, members, rank, stRootPrefix );
        for( auto& m : members )
        {
            std::sort( m.begin(), m.end(), [ & ]( NodeId a, NodeId b )
                       { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
        }

        std::uint32_t modules = 0;
        for( std::uint32_t c = 0; c < cm.count; ++c )
        {
            if( members[c].size() >= 2 )
            {
                ++modules;
            }
        }
        const IsolateStats isolates = isolateStats( ing, g, members );

        const StructuralIncludeAdj reportSa = resolveStructuralIncludeAdj( ing );   // #220: its importsUnresolved qualifies the cycle line
        const auto&                adj      = reportSa.adj;
        std::vector<std::uint32_t> afferent( F, 0 );
        for( std::size_t a = 0; a < adj.size(); ++a )
        {
            for( std::uint32_t b : adj[a] )
            {
                if( b < F )
                {
                    ++afferent[b];
                }
            }
        }
        const ContainmentCut reportContain = rustContainmentCut( ing, adj );   // RUST-MOD-DECL: `mod x;` pairs are containment, not cycles
        const auto           cycles        = sortCyclesLargestFirst( sccCycles( reportContain.of( adj ) ) );   // S1: the 6 listed are the largest

        // §P7 embedding contract: this markdown never contains a run of 4-or-more backticks, so a consumer's
        // 5-backtick fence always safely embeds it whole (test/mdembedcheck.sh pins this). Every element below
        // is SYNTHESIZED (counts, sorted names, fixed section labels) — no verbatim file content is embedded,
        // which is what makes this an enforceable guarantee rather than an incidental one (contrast --recall).
        rw::emitTo( stdout, "<!-- ripwire markdown: no run of 4-or-more backticks in this output — safe to embed inside a wider fence -->\n\n" );
        // W2-F: markdown has no attribute grammar — the note is emitted ONLY on the truncating exit.
        rw::emitTo( stdout, "{}", rw::renderDisclosure( prD, rw::DiscloseAs::MarkdownNote ).c_str() );
        rw::emitTo( stdout, "# ripwire architecture report\n\n{} files · {} symbols · {} edges · {} modules ({} call-graph isolated)\n\n",
                     F, N, std::uint32_t( g.outTargets.size() ), modules, isolates.total );
        // R-E (2026-08-17 harvest): paths below are root-relative on a single-root run (same convention every
        // other verb's root= attribute states); this line is the markdown twin — the ONLY place the absolute
        // root is spelled, so it stays recoverable from the document per the honesty rule every other verb follows.
        if( stSingleRoot )
        {
            rw::emitTo( stdout, "Root: `{}`\n\n", rw::mdInlineSafe( cfg.roots[0] ) );
        }
        rw::emitTo( stdout, "Call-graph isolate provenance: {} declaration, {} header, {} source, {} document; {} connected Louvain singletons\n\n",
                     isolates.declaration, isolates.header, isolates.source, isolates.document, isolates.connectedSingletons );

        std::vector<std::uint32_t> ord( cm.count );
        for( std::uint32_t c = 0; c < cm.count; ++c )
        {
            ord[c] = c;
        }
        std::sort( ord.begin(), ord.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return members[a].size() != members[b].size() ? members[a].size() > members[b].size() : a < b; } );
        const std::uint32_t reportModules = std::min<std::uint32_t>( modules, 12 );
        rw::emitTo( stdout, "## Modules (call-graph clusters; showing {} of {})\n", reportModules, modules );
        std::uint32_t shown = 0;
        // §P6.2: no separate "(lead: ...)" annotation — the label above IS the semantic anchor now (highest
        // fan-in non-accessor member), so a second "top PageRank member" field would just reintroduce the
        // accessor name (push_back/empty/...) this fix exists to keep out of the reader's first screen.
        for( std::uint32_t c : ord )
        {
            if( members[c].size() < 2 )
            {
                continue;
            }
            if( shown++ >= 12 )
            {
                break;
            }
            rw::emitTo( stdout, "- **{}** — {} symbols\n", rw::mdInlineSafe( presentation.label[c] ), std::size_t( members[c].size() ) );
        }

        // arch-honest: files in a language with no file edges are in neither list below, and "none" must not read as a finding about them.
        const rw::NoFileEdgeFiles reportNoEdge = rw::noFileEdgeFiles( ing );
        const std::string         reportNoEdgeWhy = reportNoEdge.files != 0 ? std::format( "{} files in {} (imports almost never resolved to files)", reportNoEdge.files, rw::noFileEdgeLangTags( reportNoEdge.langs ) ) : std::string();
        if( reportNoEdge.files != 0 )
        {
            rw::emitTo( stdout, "\nNot measured: {}, so the god files and cycles below cover the resolved edges only.\n", reportNoEdgeWhy );
        }
        emitReportGodFiles( ing, afferent, rw::testLayerGroup( ing, adj ), stSingleRoot, stRootPrefix );

        const std::size_t reportCycles = std::min<std::size_t>( cycles.size(), 6 );
        // #220 part 1: while in-repo TS/JS imports drew no edge, the total is measured over the resolved edges only — NOT a
        // floor: a missing edge can merge two of these cycles into one — and an empty list is not "acyclic". Part 2: an
        // unread tsconfig `extends`/`references` hides aliases the same way, so it qualifies the line too.
        const std::uint64_t reportUnread  = reportSa.tsExtras.extendsUnread;
        const bool          reportTsPartial = reportSa.importsUnresolved != 0 || reportUnread != 0;
        const bool          reportPartial   = reportTsPartial || reportNoEdge.files != 0;
        // One clause per cause, in a fixed order: a tree with neither no-edge files nor unread configs keeps its older wording byte for byte.
        std::string         reportWhy = reportTsPartial ? std::format( "{} imports unresolved", reportSa.importsUnresolved ) : std::string();
        if( reportUnread != 0 )
        {
            reportWhy += std::format( ", {} tsconfig files unread", reportUnread );
        }
        if( reportNoEdge.files != 0 )
        {
            reportWhy += ( reportWhy.empty() ? "" : ", " ) + reportNoEdgeWhy;
        }
        // RUST-MOD-DECL: the pairs left out as containment are named in the heading, absent when none
        const std::string reportContainWhy = reportContain.pairs != 0 ? std::format( "; {} Rust mod-declaration pairs left out as containment", reportContain.pairs ) : std::string();
        if( !reportPartial )
        {
            rw::emitTo( stdout, "\n## Dependency cycles (showing {} of {}{})\n", reportCycles, cycles.size(), reportContainWhy );
        }
        else
        {
            rw::emitTo( stdout, "\n## Dependency cycles (showing {} of {}; measured over resolved edges: {}{})\n", reportCycles, cycles.size(), reportWhy, reportContainWhy );
        }
        if( cycles.empty() )
        {
            // RUST-MOD-DECL: with containment pairs left out, "acyclic" is said of the graph without them, never bare
            rw::emitTo( stdout, "{}", reportPartial ? "- none found over the resolved edges\n"
                                                    : ( reportContain.pairs != 0 ? "- none (acyclic without the containment pairs)\n" : "- none (acyclic)\n" ) );
        }
        else
        {
            for( std::size_t i = 0; i < cycles.size() && i < 6; ++i )
            {
                rw::emitTo( stdout, "- " );
                for( std::size_t j = 0; j < cycles[i].size(); ++j )
                {
                    const std::string_view rp = stSingleRoot ? rw::sarif::rootRelativeUri( ing.files[cycles[i][j]], stRootPrefix ) : std::string_view( ing.files[cycles[i][j]] );
                    rw::emitTo( stdout, "{}`{}`", j ? " ↔ " : "", rw::mdInlineSafe( rp ) );
                }
                rw::emitTo( stdout, "\n" );
            }
        }

        std::vector<NodeId> ts( N );
        for( NodeId i = 0; i < N; ++i )
        {
            ts[i] = i;
        }
        std::sort( ts.begin(), ts.end(), [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
        const std::uint32_t reportTopSymbols = std::min<std::uint32_t>( N, 10 );
        rw::emitTo( stdout, "\n## Top symbols (PageRank; showing {} of {})\n", reportTopSymbols, N );
        for( std::uint32_t i = 0; i < N && i < 10; ++i )
        {
            const Symbol&           s  = ing.symbols[ ts[i] ];
            const std::string_view  rp = stSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ s.fileId ], stRootPrefix ) : std::string_view( ing.files[ s.fileId ] );
            rw::emitTo( stdout, "- `{}` ({}:{})\n", rw::mdInlineSafe( s.name ), rw::mdInlineSafe( rp ), s.line );
        }

        HashMap<std::uint64_t, std::uint32_t> bridge;
        for( NodeId u = 0; u < N; ++u )
        {
            for( std::uint32_t k = g.outOff[u]; k < g.outOff[u + 1]; ++k )
            {
                const std::uint32_t cu = cm.comm[u], cv = cm.comm[g.outTargets[k]];
                if( cu == cv )
                {
                    continue;
                }
                const std::uint32_t a = std::min( cu, cv ), b = std::max( cu, cv );
                ++bridge[( std::uint64_t( a ) << 32 ) | b];
            }
        }
        std::vector<std::pair<std::uint64_t, std::uint32_t>> br( bridge.begin(), bridge.end() );
        std::sort( br.begin(), br.end(), []( const auto& a, const auto& b ) { return a.second != b.second ? a.second > b.second : a.first < b.first; } );
        const std::size_t reportBridges = std::min<std::size_t>( br.size(), 8 );
        rw::emitTo( stdout, "\n## Cross-module bridges (showing {} of {})\n", reportBridges, br.size() );
        if( br.empty() )
        {
            rw::emitTo( stdout, "- (none)\n" );
        }
        else
        {
            for( std::size_t i = 0; i < br.size() && i < 8; ++i )
            {
                const std::uint32_t a = std::uint32_t( br[i].first >> 32 ), b = std::uint32_t( br[i].first & 0xffffffffu );
                rw::emitTo( stdout, "- {} ↔ {} ({} edges)\n", rw::mdInlineSafe( presentation.label[a] ), rw::mdInlineSafe( presentation.label[b] ), br[i].second );
            }
        }
        return 0;
    }

    // --tree: a file-by-file orientation map — each file with its top symbols by rank. The agentmap
    // "frontmatter for source files" idea: a cheap session-start overview. Deterministic (files by best
    // symbol rank, path breaking ties; symbols within a file by rank, id breaking ties).
    if( cfg.tree )
    {
        const auto [ rank, prIters, prConverged ] = rankGraph( g );
        const rw::RankDisclosure prD{ prIters, prConverged, true };   // W2-F: this document is PageRank-ordered
        const std::uint32_t      F    = std::uint32_t( ing.files.size() );
        SymbolsByFile              byFile = symbolsByFileInIdOrder( ing, []( const Symbol& ) { return true; } );
        std::vector<std::uint32_t> ford;  ford.reserve( F );   // ONLY non-empty files (the emitted set)
        for( std::uint32_t f = 0; f < F; ++f )
        {
            if( !byFile[f].empty() )
            {
                ford.push_back( f );
            }
        }

        // §P11.8: files lead by their best symbol's rank, not asciibetically — see the function above.
        orderFilesByBestSymbolRank( ford, ing, rank );
        // §A8.5: files= (the TRUE indexed corpus, comment below) exceeded the complete row set (ford, the
        // listable non-empty subset) with the divergence documented only in this comment — a reader outside
        // the source never learned WHY the two counts disagreed. files_unlisted= closes it: the count of
        // symbol-less files files= includes but no <file> row can ever list (fine — a file with no symbols
        // has nothing to preview — but silent until now).
        const std::uint32_t filesUnlisted = F - std::uint32_t( ford.size() );
        // ── verifier FINDING E1 (2026-08-19): --tree was the single largest absolute-path emitter left in the
        //    tool — 1,212 rows on ripwire's own corpus, more than every verb rootrelcheck already covered put
        //    together — and it is the session-start orientation map the skills route to FIRST. Same shape as
        //    every other verb's root=: the single-root condition from sarif.h, the shared legend clause from
        //    graphlegend.h emitted exactly when the attribute is, and root= appended AFTER the paging and
        //    PageRank disclosures so nothing already on this element moves.
        const bool         trSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
        const std::string  trRootPrefix = trSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
        std::vector<char>  trRootEsc;
        const std::string  trRootAttr   = trSingleRoot ? ( " root=\"" + std::string( rw::escapeXml( cfg.roots[0], trRootEsc ) ) + "\"" ) : std::string();
        // cut-fix E: the window and the per-file symbol cut are measured BEFORE the legend, so the legend defines
        // shown_symbols=/symbols_capped= exactly when the root below carries them (an uncut page pays no bytes for it).
        const PageWindow  pw = pageWindow( ford.size(), effectiveRowCap( cfg.pageLimit, kTreeRowCap ), cfg.pageOffset );
        // cut-fix E: each <file> lists its kTreeSymbolsPerFile best-ranked symbols, and a longer list was cut with only
        // its symbols= total to say so. The page's own pair, present only when some printed file's list was cut: shown_
        // symbols= is the <s> rows below, and each row's symbols= is its total, so symbols= above the per-file cap marks
        // exactly the cut rows (no second total on the root: summing it would restate the rows' own counts).
        std::size_t treeSymsShown = 0, treeSymsTotal = 0;
        for( std::size_t fi = pw.begin; fi < pw.end; ++fi )
        {
            treeSymsShown += std::min<std::size_t>( kTreeSymbolsPerFile, byFile[ ford[fi] ].size() );
            treeSymsTotal += byFile[ ford[fi] ].size();
        }
        const std::string treeSymsCut = rw::secondaryCutAttrs( "symbols", treeSymsShown, treeSymsTotal );
        rw::emitTo( stdout, "<!-- ripwire tree: each file + its 3 top symbols by rank{}, files ordered by their best "
                     "symbol's rank (path breaks ties) — a session-start orientation map. files= is the indexed "
                     "corpus; rows list files WITH symbols; files_unlisted= holds the symbol-less remainder "
                     // W3FIX NIT: "files equals the listed rows plus files_unlisted on every run" reads FALSE on
                     // a paged run, where the rows below are one WINDOW of the listable set (files=825
                     // files_unlisted=21 total=804 shown=2). One sentence now carries both cases by naming the
                     // pre-paging set, and introduces total= as the number the identity is actually about.
                     "— files equals files_unlisted plus the LISTABLE file set, which is what the rows below "
                     "enumerate before any paging window is applied; under explicit paging (limit=/offset=) that "
                     "listable count is emitted as total= and shown= says how many of it these rows are. "
                     // P4 (L7): the default window, defined where the reader meets it
                     "The rows are a WINDOW even without explicit paging: the default prints the 80 files with the best-ranked symbols "
                     "(shown=/capped=/total=/has_more=/next_offset= disclose the cut) and next= pastes the next page; limit= raises it. "
                     "{}-->{}", treeSymsCut.empty() ? "" : " (symbols= counts all; shown_symbols=/symbols_capped= on the root mark a cut)",
                     rw::renderDisclosure( prD, rw::DiscloseAs::LegendClause ).c_str(),
                     rw::rootRelPathsLegend( trSingleRoot ) );
        // T2 + §P8 G1: --limit/--offset paginate over the (sorted) non-empty file set. files= stays the TRUE
        // total of INDEXED files (all of them, matching pre-T2) — deliberately NOT the paging total, because
        // the emitted rows are the non-empty subset `ford`, and total= must be the count a next_offset walks
        // toward. The two therefore differ on any tree with symbol-less files, which is why total= is the one
        // pageview emits and files= is left exactly as it was. discloseCap=false: --tree has no display cap,
        // so the un-paginated tag is byte-identical. See src/pageview.h, THE TRUNCATION VOCABULARY.
        // P4 (L7): kTreeRowCap is the DEFAULT window now (187,209 B / 3,773 rows on this repo before); --limit=N
        // raises it. discloseCap fires exactly when the window cut the list, so a tree that fits stays byte-identical.
        const bool        treeCut  = pw.end - pw.begin < ford.size();
        const std::string treeNext = treeCut ? rw::nextAttrXml( rw::pagedNext( "--tree" + crawlScopeFlags( cfg ), cfg.pageLimit, pw.end ) ) : std::string();
        char              pab[ kPageDisclosureCap ];
        rw::emitTo( stdout, "<tree files=\"{}\" files_unlisted=\"{}\"{}{}{}{}>", F, filesUnlisted,
                     ( pageDisclosure( pab, sizeof( pab ), pw.end - pw.begin, ford.size(), pw.end,
                                       cfg.pageLimit, cfg.pageOffset, treeCut )
                       + rw::renderDisclosure( prD, rw::DiscloseAs::XmlAttrs ) ).c_str(),
                     trRootAttr.c_str(), treeSymsCut.c_str(), treeNext.c_str() );
        std::vector<char> trEsc;
        for( std::size_t fi = pw.begin; fi < pw.end; ++fi )
        {
            const std::uint32_t f    = ford[fi];
            FileSymbols&        syms = byFile[f];
            std::sort( syms.begin(), syms.end(), [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; } );
            // path and symbol names may contain & < > " — escape them to keep XML well-formed.
            const auto ep = rw::escapeXml( trSingleRoot ? rw::sarif::rootRelativeUri( ing.files[f], trRootPrefix )
                                                        : std::string_view( ing.files[f] ), trEsc );
            rw::emitTo( stdout, "<file p=\"{}\" symbols=\"{}\">", std::string_view( ep.data(), ep.size() ), std::size_t( syms.size() ) );
            const std::size_t topN = std::min<std::size_t>( kTreeSymbolsPerFile, syms.size() );
            for( std::size_t i = 0; i < topN; ++i )
            {
                const Symbol& s = ing.symbols[ syms[i] ];
                const auto en = rw::escapeXml( s.name, trEsc );
                rw::emitTo( stdout, "<s t=\"{}\" n=\"{}\"/>", symTag( s.kind ), std::string_view( en.data(), en.size() ) );
            }
            rw::emitTo( stdout, "</file>" );
        }
        rw::emitTo( stdout, "</tree>" );
        return 0;
    }
    return std::nullopt;
}


}   // namespace — verbs_report.h section of main.cpp
