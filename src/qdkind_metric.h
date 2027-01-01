#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_metric.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_metric.h — the four per-symbol metric kinds of --quality-delta (complexity, verbosity, nesting, params) in their own header
// (QD-KINDS step 11): how they judge a delta (each key's MAX over its overloads against the baseline's MAX, the bar, the Q-DIAL-3
// growth tiers, monster=, the QD-ENTRY-CEILING gate, the QD-CREDIT-ROW credits) and the params kind's similar-argument rows
// (QD-SWAP-1117 similar=). The inputs are the index's (Symbol ccx / maxNest / params) and the facts' (codeLoc, similarRun). It
// reopens `namespace rw::quality` below Origin, sees every type quality.h declared above its include, and adds no API beyond
// `metric_kind`. Still in quality.h: the bars and the one materiality table (kCcxBar and its siblings, kMaterialityBars,
// numericRegressionIsMajor, isMonsterGrowth, newSymbolCeiling: the ack re-score, the snapshot, situ and the ensemble read them),
// the snapshot record (ccxBySym / locBySym / nestBySym / paramsBySym, written by computeSnapshot's main loop), improvementAt,
// api-surface's read of the params rows (Q-DIAL-4) and the repeated-decision decorator, which reads the complexity rows.

namespace rw
{
namespace quality
{
namespace metric_kind
{

// QD-CREDIT-ROW for the four numeric kinds: over the bar at the baseline and lower now by at least the kind's minor delta (1 at
// least) — listed, never a row. `credit` is null when nothing is collected or the kind is not selected; `entry` builds the record.
template<class Entry>
inline void creditMetricFall( std::vector<Improvement>* credit, const MaterialityBar& mb, bool atBaseline, std::uint32_t was, std::uint32_t now, Entry&& entry )
{
    if( credit != nullptr && atBaseline && was > mb.bar && now + std::max( mb.minorDelta, 1u ) <= was )
    {
        credit->push_back( entry() );
    }
}

// One per-symbol kind's CURRENT side: each key's MAX metric over its overloads (they share a key) and the node that supplies it,
// the lowest NodeId on a tie. That node's move status and kind are the row's (#646 CR: not the key's first overload).
struct MetricMaxAt
{
    std::uint32_t now = 0;
    NodeId        at  = kNoNode;
};
template<class MetricOf>
inline ScratchMap<MetricMaxAt> metricMaxByKey( const IngestResult& ing, const Graph& g, const std::vector<std::uint64_t>& keyByNode, MetricOf metricOf )
{
    ScratchMap<MetricMaxAt> out( ing.symbols.size() );
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( i >= g.canonId.size() || g.canonId[i].empty() )
        {
            continue;
        }
        MetricMaxAt&        slot = out[ keyByNode[i] ];
        const std::uint32_t m    = metricOf( i );
        if( slot.at == kNoNode || m > slot.now )
        {
            slot = { m, i };
        }
    }
    return out;
}

// QD-ENTRY-CEILING: the ceiling a just-pushed row gates at, or 0. Only a NEW, material row of a function or method (`measured`,
// the kind of the symbol that supplies the value: a class extent never gates) at or over the kind's ceiling, and not a moved
// body or a test driver.
inline std::uint32_t newSymbolCeilingGate( const Regression& r, SymKind measured, std::uint32_t ceilingAt )
{
    const bool callable = measured == SymKind::Function || measured == SymKind::Method;
    const bool gates    = r.isNewSymbol && !r.isMoved && !r.isMinor && callable && ceilingAt != 0 && r.now >= ceilingAt && !r.path.empty()
                       && !isTestPath( r.path );
    return gates ? ceilingAt : 0;
}

// The four kinds, one row of kMaterialityBars each. Always judged, selected or not: computeDelta drops an unselected kind's rows at
// the end (H6), after api-surface and the repeated-decision decorator have read them. `kinds` decides only whether a fall is
// credited to `improved`. The code lines are facts.codeLoc, which computeDelta derived before Origin.
inline void judge( const IngestResult& ing, const Graph& g, const Origin& origin, std::string_view root, Facts& facts, KindMask kinds,
                   std::vector<Improvement>& improved, std::vector<Regression>& rows )
{
    const std::vector<std::uint64_t>& keyByNode  = origin.keys();
    const std::vector<std::uint32_t>& nowCodeLoc = facts.codeLoc( ing );
    const Snapshot&                   base       = origin.base();
    const MovedBodies&                moved      = origin.moved();

    // One per-symbol metric kind: aggregate the CURRENT side to the same per-canonId MAX the snapshot stores
    // (overloads share an id), compare per-id MAX vs the baseline's per-id MAX, report each id once at its
    // first symbol, and flag only when it GREW and now exceeds the bar. `metricOf` reads the metric off a
    // Symbol; `baseMap` is the matching baseline map. Identical treatment for ccx/loc/nest/params guarantees
    // the trap is handled the same way for every one of them.
    // `minorDelta` is the kind's materiality tier: a regression whose growth (now − was) is under it is
    // reported sev="minor" and does not gate exit 2 (0 = no tier, every regression is major).
    //
    // Q-DIAL-3 — `growthTiered` swaps that flat delta tier for the pair of thresholds kMaterialGrowthPct /
    // kSubBarGrowthPct define, for complexity and verbosity only:
    //   OVER the bar   — gate on a bar CROSSING (was <= bar < now) or on growth >= 25%; anything else is a
    //                    real row, printed, sev="minor". It names debt the change did not create.
    //   UNDER the bar  — a DOUBLING that clears the floor is a minor row instead of silence. Nothing here can
    //                    gate: the symbol is still under its bar, and the row exists to be seen, not to stop
    //                    a commit.
    // `metricOf` takes the NodeId rather than the Symbol because verbosity's metric is not on the Symbol any
    // more (codeLoc is read off the body bytes); the other three still just read a field.
    const auto judgeBar =
        [ & ]( const MaterialityBar& mb, std::uint32_t ceilingAt, const gtl::btree_map<std::uint64_t, std::uint32_t>& baseMap, auto metricOf )
    {
        const std::uint32_t           bar      = mb.bar;
        std::vector<Improvement>* const credit = kindSelected( kinds, mb.kind ) ? &improved : nullptr;   // QD-CREDIT-ROW (creditMetricFall)
        ScratchMap<MetricMaxAt>       nowBySym = metricMaxByKey( ing, g, keyByNode, metricOf );
        ScratchMap<std::uint8_t> reported( ing.symbols.size() );
        for( NodeId i = 0; i < ing.symbols.size(); ++i )
        {
            if( i >= g.canonId.size() || g.canonId[i].empty() )
            {
                continue;
            }
            const std::uint64_t key   = keyByNode[i];
            if( !insertScratchSeen( reported, key ) )
            {
                continue; // already reported at an earlier overload
            }
            const auto          nowIt = nowBySym.find( key );
            if( nowIt == nowBySym.end() )
            {
                continue; // corrupt/inconsistent ids: degrade by skipping
            }
            const std::uint32_t now = nowIt->second.now;
            const auto          it  = baseMap.find( key );
            const std::uint32_t was = ( it == baseMap.end() ) ? 0u : it->second;
            creditMetricFall( credit, mb, it != baseMap.end(), was, now, [ & ] { return improvementAt( mb.kind, g.canonId[i], was, now, ing, nowIt->second.at, root ); } );
            if( now <= was )
            {
                continue;   // nothing got worse on this axis
            }
            const std::uint64_t growthPct = ( std::uint64_t( now - was ) * 100 ) / std::max( was, 1u );
            if( now > bar )
            {
                // numericRegressionIsMajor is the SAME formula rescoreNumericMajor calls when a later run
                // re-scores this row's stored was=/now= off the ack ledger (see AckRecord's doc comment) —
                // one body, so the live report and a re-score can never silently disagree.
                const bool material = numericRegressionIsMajor( was, now, mb, bar, mb.minorDelta, growthPct );
                const bool isNew    = !origin.existed( key );
                const bool isMovedB = isNew && moved.isMoved( nowIt->second.at );
                // QD-MONSTER-GROWTH — facet "1" is emitted as monster="1" (kFacetAttrs): set whenever the clause
                // holds, whether or not the 25 % tier would have made the row major on its own.
                rows.push_back( { std::string( mb.kind ), g.canonId[i], was, now, key, !material,
                                  isMonsterGrowth( was, now, bar, mb.monsterGrowth ) ? std::string( kMonsterFacet ) : std::string(),
                                  isNew, isMovedB } );          // origin: the finding IS this symbol
                origin.stamp( rows, i );
                rows.back().ceiling = newSymbolCeilingGate( rows.back(), ing.symbols[ nowIt->second.at ].kind, ceilingAt );   // QD-ENTRY-CEILING
            }
            else if( mb.growthTiered && was > 0 && growthPct >= kSubBarGrowthPct && now >= subBarGrowthFloor( bar ) )
            {
                // Q-DIAL-3 — still UNDER the bar, so this can never gate; it is the row that turns synthetics
                // S4b (6 → 55 LOC) and S8-sub-bar (ccx 5 → 13) from silence into something a reader can see.
                // `was > 0` is load-bearing, not defensive: growth is a RATIO and a brand-new symbol has
                // nothing to double from, so without it every added function of 40 code lines or ccx 10
                // reported as "grew 4200%". Measured on the 40-commit ref-pair replay: 38 of the 57 rows this
                // tier first produced were exactly that (`was="0"`), including every symbol of the vendored
                // timsort landing at 08416403.
                rows.push_back( { std::string( mb.kind ), g.canonId[i], was, now, key, /*isMinor=*/true,
                                  {}, !origin.existed( key ) } );
                origin.stamp( rows, i );
            }
        }
    };

    // Each kind's row of the ONE materiality table, so the live decision and rescoreNumericMajor cannot drift.
    judgeBar( kMaterialityBars[0], newSymbolCeiling( kCcxBar ), base.ccxBySym,    [ & ]( NodeId i ){ return ing.symbols[i].ccx; } );
    judgeBar( kMaterialityBars[1], newSymbolCeiling( kLocBar ), base.locBySym,    [ & ]( NodeId i ){ return nowCodeLoc[i]; } );
    judgeBar( kMaterialityBars[2], 0,                           base.nestBySym,   [ & ]( NodeId i ){ return std::uint32_t( ing.symbols[i].maxNest ); } );
    judgeBar( kMaterialityBars[3], 0,                           base.paramsBySym, [ & ]( NodeId i ){ return std::uint32_t( ing.symbols[i].params ); } );
}

// One qualityKey's longest run: `at` the definition that holds it (the first, in id order), `maxParams` the key's
// parameter count as paramsBySym aggregates it (the MAX over every definition of the key).
struct SimilarKeyRun
{
    std::uint64_t key       = 0;
    NodeId        at        = kNoNode;
    std::uint32_t run       = 0;
    std::uint32_t maxParams = 0;
};
// Every key that holds a run of similarargs::kSimilarRunMin or more, ascending by key.
// `runByNode`: similarRunByNode( ing ) (Facts::similarRun).
inline std::vector<SimilarKeyRun> similarRunsByKey( const IngestResult& ing, const Graph& g, const std::vector<std::uint64_t>& keyByNode,
                                                    const std::vector<std::uint8_t>& runByNode )
{
    std::vector<SimilarKeyRun>      perNode;
    for( NodeId i = 0; i < ing.symbols.size() && i < keyByNode.size(); ++i )
    {
        if( i < g.canonId.size() && !g.canonId[i].empty() )
        {
            perNode.push_back( { keyByNode[i], i, runByNode[i], std::uint32_t( ing.symbols[i].params ) } );
        }
    }
    std::ranges::stable_sort( perNode, {}, &SimilarKeyRun::key );
    std::vector<SimilarKeyRun> out;
    for( const SimilarKeyRun& n : perNode )
    {
        if( out.empty() || out.back().key != n.key )
        {
            out.push_back( n );
            continue;
        }
        SimilarKeyRun& best = out.back();
        best.maxParams      = std::max( best.maxParams, n.maxParams );
        if( n.run > best.run )
        {
            best.run = n.run;
            best.at  = n.at;
        }
    }
    std::erase_if( out, []( const SimilarKeyRun& r ) { return r.run < similarargs::kSimilarRunMin; } );
    return out;
}

// The rows: a definition whose parameter list holds such a run AND is new or grew since the baseline (the baseline
// holds parameter counts only, paramsBySym, so a run made by retyping a parameter at the same count is a stated miss).
// A symbol the params kind already reported keeps its row and gains similar="N"; any other gets a params row with
// sev="minor": was= and now= are its parameter counts, similar= the run. Report-only, never gating.
// What the rows are judged against: the graph (row names), and the Origin: the baseline (parameter counts), existed, moved bodies.
inline void appendSimilarArgsRows( const Graph& g, const Origin& origin, const std::vector<SimilarKeyRun>& runs, std::vector<Regression>& regs )
{
    // ── ROW 9 of the super-linear audit (2026-11-28) ──────────────────────────────────────────────────
    // The probe below asked "has the params kind already reported this key?" with a find_if over EVERY
    // regression row of EVERY kind collected so far, once per similar-argument key: runs x total regs, so
    // thousands of each on a big delta. `regs` stays the ordered truth (the emitted row order IS this
    // vector, and the probe DEREFERENCES its hit to stamp similar= onto it); this is a membership
    // side-table over it, key -> the FIRST params row holding that key, which is exactly the row find_if's
    // first match returned. `emplace` never overwrites, so a duplicate key keeps the first row, as before.
    HashMap<std::uint64_t, std::uint32_t> paramsRowAt;
    for( std::size_t i = 0; i < regs.size(); ++i )
    {
        if( regs[i].kind == "params" )
        {
            paramsRowAt.emplace( regs[i].key, static_cast<std::uint32_t>( i ) );
        }
    }
    for( const SimilarKeyRun& r : runs )
    {
        const auto          baseIt = origin.base().paramsBySym.find( r.key );
        const std::uint32_t was    = baseIt == origin.base().paramsBySym.end() ? 0u : baseIt->second;
        const bool          isNew  = !origin.existed( r.key );
        if( !isNew && r.maxParams <= was )
        {
            continue;
        }
        const std::string similar = std::to_string( r.run );
        const auto        row     = paramsRowAt.find( r.key );
        qscanAdd( qualityScanCounters().similarRowCmp );   // row 9's instrument: existing rows compared for this one key
        if( row != paramsRowAt.end() )
        {
            regs[ row->second ].facet = similar;
            continue;
        }
        paramsRowAt.emplace( r.key, static_cast<std::uint32_t>( regs.size() ) );
        regs.push_back( { "params", g.canonId[ r.at ], was, r.maxParams, r.key, /*isMinor=*/true, similar, isNew, isNew && origin.isMoved( r.at ) } );
        origin.stamp( regs, r.at );
    }
}

// The params kind's similar-argument rows, from the facts' per-definition runs. computeDelta calls this after perf-shape, where the
// rows were always added, not from judge: api-surface skips a key the params kind already reported (Q-DIAL-4), and a similar-args
// row must not count there. Step 12 gives api-surface its own predicate; this folds into judge then.
inline void similarArgs( const IngestResult& ing, const Graph& g, const Origin& origin, Facts& facts, std::vector<Regression>& rows )
{
    appendSimilarArgsRows( g, origin, similarRunsByKey( ing, g, origin.keys(), facts.similarRun( ing ) ), rows );
}

}   // namespace metric_kind
}   // namespace quality
}   // namespace rw
