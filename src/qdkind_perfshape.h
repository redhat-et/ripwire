#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_perfshape.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_perfshape.h — the perf-shape kind of --quality-delta in its own header (QD-KINDS step 5): what it records into the
// snapshot, how it judges a delta, and its legend. The facts are the gather step's (Facts::perfShape, perfShapeCountsBySym in
// quality.h: one pass over the tree, read by both sides) and the text predicates perfshape.h's; this header is the kind's whole
// surface to the engine (addKindPasses, computeDelta, the verb's row readings). It reopens `namespace rw::quality` below Origin,
// sees every type quality.h declared above its include, and adds no API beyond `perfshape_kind`. Its rows gate by the generic
// rule (rowGates has no perf-shape case): sev="minor" on a symbol that existed, origin="new-symbol" on a new one, so never.

namespace rw
{
namespace quality
{
namespace perfshape_kind
{

inline constexpr std::string_view kName = "perf-shape";

// Record: the snapshot's part — the per-symbol packed rule counts (Facts::perfShape, gathered once per ingest). A copy: under the
// identity basis the delta reads the same value again.
inline void record( const IngestResult& ing, std::string_view root, Facts& facts, Snapshot& part )
{
    part.perfShapeBySym = facts.perfShape( ing, root ).packed;
}

// Judge: a HINT, never a gate and never a verdict: one row per (symbol, rule) whose packed count ROSE against the baseline
// inside a symbol this change wrote — a new symbol, or one whose body hash moved. The body test is what keeps a
// marker added to the CALLEE from flagging every untouched caller: their counts rise too, and none of them changed.
// A baseline with no body hashes cannot answer "touched", so an existing symbol then makes no row (a floor).
// A row in a symbol that existed is sev="minor" (so it does not gate); in a new one it is origin="new-symbol".
// why= lists the deprecated names the symbol calls now (the baseline keeps counts, not names, so the list is the
// current set, of which now-was are new).
// `facts`: the tree's facts; the body hashes are read (and gathered, once per ingest: QD-KINDS H7) only for a candidate row.
inline void judge( const IngestResult& ing, const Graph& g, const Origin& origin, std::string_view root, Facts& facts, std::vector<Regression>& rows )
{
    const PerfShapeCounts& now = facts.perfShape( ing, root );
    if( now.packed.empty() )
    {
        return;
    }
    const Snapshot&                   base      = origin.base();
    const std::vector<std::uint64_t>& keyByNode = origin.keys();
    const auto rewrote = [ & ]( std::uint64_t key ) { return bodyRewritten( ing, base, facts, key ); };
    ScratchMap<std::uint8_t> seen( ing.symbols.size() );
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( i >= g.canonId.size() || g.canonId[i].empty() || i >= keyByNode.size() )
        {
            continue;
        }
        const std::uint64_t key   = keyByNode[i];
        const auto          nowIt = now.packed.find( key );
        if( nowIt == now.packed.end() || !insertScratchSeen( seen, key ) )
        {
            continue;
        }
        const auto          wasIt     = base.perfShapeBySym.find( key );
        const std::uint32_t wasPacked = wasIt == base.perfShapeBySym.end() ? 0u : wasIt->second;
        for( std::size_t ruleIndex = 0; ruleIndex < perfshape::kPerfRuleNames.size(); ++ruleIndex )
        {
            const std::uint32_t wasCount = perfshape::perfRuleCount( wasPacked, ruleIndex );
            const std::uint32_t nowCount = perfshape::perfRuleCount( nowIt->second, ruleIndex );
            if( nowCount <= wasCount )
            {
                continue;
            }
            const bool existed = origin.existed( key );
            if( existed && !rewrote( key ) )
            {
                continue;   // the count rose around an untouched body: the callee was marked, this symbol did not change
            }
            Regression row{ std::string( kName ), g.canonId[i], wasCount, nowCount, key, existed, std::string( perfshape::kPerfRuleNames[ruleIndex] ), !existed };
            const auto lo = rw::sortutil::lowerBound( now.deprecatedCallees.begin(), now.deprecatedCallees.end(), key, std::less<>(),
                                                      []( const std::pair<std::uint64_t, std::string>& e ) { return e.first; } );
            for( auto it = lo; it != now.deprecatedCallees.end() && it->first == key; ++it )
            {
                row.why += ( row.why.empty() ? "" : " " ) + it->second;
            }
            rows.push_back( std::move( row ) );
            origin.stamp( rows, i );
        }
    }
}

// Emitted only when a perf-shape row is in the document: what the row is (a hint), its one rule today, and its floors.
inline constexpr const char* kLegend =
    "perf-shape is a hint and never gates: the change added a shape that costs later, inside a symbol it wrote; rule= names "
    "the shape. rule=\"deprecated-call\": the symbol now calls more in-repo names whose definitions are marked deprecated "
    "(an attribute, annotation, decorator or doc tag on the definition; Python also a DeprecationWarning warn at the body's "
    "own indent) than at the baseline; was/now count distinct names and why= lists the ones called now. Matched by name: a "
    "name with an unmarked definition too is skipped, and a marker on a prototype with no indexed body is not seen, so no "
    "row is not no call. origin= is the symbol's own; on one that existed at the baseline it is sev=\"minor\". ";

}   // namespace perfshape_kind
}   // namespace quality
}   // namespace rw
