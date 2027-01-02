#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_deadcode.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_deadcode.h — the dead-code kind of --quality-delta in its own header (QD-KINDS step 7): what it records into the
// snapshot (the dead set), how it judges a delta (a symbol now dead that was not, with the moved and renamed marks on its own
// rows), and the legends of its root attributes. It reopens `namespace rw::quality` below Origin, sees every type quality.h
// declared above its include, and adds no API beyond `deadcode_kind`. Still in quality.h: the dead-set predicate the --dead-code
// verb shares (isDeadCandidate and its exemptions, declinedCallMayReach, ValueRefIndex), the gathered facts (DeadEvidence,
// Facts::macroIds, Facts::deadEvidence), the disclosed floors (DeltaNotes::Dead, which DeltaNotes holds above this point),
// ContentMoves::markMovedDeadRows, the snapshot record (Snapshot::dead, its blob and sidecar I/O) and the stale-ack rule.

namespace rw
{
namespace quality
{
namespace deadcode_kind
{

inline constexpr std::string_view kName = "dead-code";

// Record: the snapshot's part, the dead set — every dead-code candidate the --dead-code verb's rule leaves dead, keyed like every
// per-symbol record (computeSnapshot sorts it with the rest; the order of insertion never reaches a reader). Its own pass so a
// snapshot computed for kinds without dead-code skips it. The facts: Facts::macroIds (registeredMacroSymbolIds against
// registeredMacroNames( root ): P2.2, built-ins + .ripwire_config) and Facts::deadEvidence, each built once for both sides.
inline void record( const IngestResult& ing, const Graph& g, std::string_view root, const std::vector<char>* fileInBaseline, Facts& facts, Snapshot& part )
{
    PROFILE_SCOPE_DESCRIBE( "qd: deadcode_kind::record (dead-code set of the snapshot side)" );
    const std::vector<NodeId>& macroIds = facts.macroIds( ing );
    const DeadEvidence&        evidence = facts.deadEvidence( ing );
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( i >= g.canonId.size() || g.canonId[i].empty() || !fileIsInBaseline( fileInBaseline, ing.symbols[i].fileId ) )
        {
            continue;
        }
        if( isDeadCandidate( ing, g, i, evidence.topLevelCallees, macroIds, evidence.pythonDispatch, evidence.dropIds ) && !declinedCallMayReach( g, i )
            && !evidence.valueRefs.isValueReferenced( i ) )
        {
            part.dead.push_back( qualityKey( ing, i, root ) );
        }
    }
}

// QD-GIT-RENAME-HEAL — dead-code rows from `from` on whose symbol the git rename record re-filed: non-gating, origin="moved", as a
// ContentMoves match reads (a move does not decide reachability; a caller the move left pointing at the old path, or one the
// resolver cannot follow to the new one, would otherwise gate as a live function that died).
inline void markRenamedRows( std::vector<Regression>& regs, std::size_t from, const std::vector<std::uint64_t>& renamedKeys )
{
    for( std::size_t k = from; k < regs.size() && !renamedKeys.empty(); ++k )
    {
        if( !regs[k].isNewSymbol && rw::sortutil::binarySearch( renamedKeys.begin(), renamedKeys.end(), regs[k].key ) )
        {
            regs[k].isNewSymbol = regs[k].isMoved = true;
        }
    }
}

// Judge: a dead candidate the --dead-code verb's rule leaves dead, not dead at the baseline. computeDelta runs it, and builds its
// four evidence structures, only when the kind is asked for (qd-memory-degrade). The exclusion counts (`excluded`, DeltaNotes::Dead)
// are the disclosed floors computeDelta's caller prints. The facts are record's (Facts::macroIds, Facts::deadEvidence: each built
// once for both sides). Then the moved and renamed marks on its own rows: a matched or git-renamed symbol dead now is
// non-gating, origin="moved".
inline void judge( const IngestResult& ing, const Graph& g, const Origin& origin, Facts& facts, DeltaNotes::Dead& excluded, std::vector<Regression>& rows )
{
    PROFILE_SCOPE_DESCRIBE( "qd delta: deadcode_kind::judge (dead-code candidates of the current tree)" );
    const std::size_t                 from            = rows.size();
    const std::vector<NodeId>&        macroIds        = facts.macroIds( ing );
    const DeadEvidence&               evidence        = facts.deadEvidence( ing );
    const std::vector<std::uint64_t>& topLevelCallees = evidence.topLevelCallees;
    const std::vector<NodeId>&        dropIds         = evidence.dropIds;
    const std::vector<NodeId>&        pythonDispatch  = evidence.pythonDispatch;
    const ValueRefIndex&              valueRefs       = evidence.valueRefs;
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( i >= g.canonId.size() || g.canonId[i].empty() )
        {
            continue;
        }
        bool macroExempt = false;
        if( !isDeadCandidate( ing, g, i, topLevelCallees, macroIds, pythonDispatch, dropIds, &macroExempt ) )
        {
            excluded.registerMacroExcluded += macroExempt ? 1u : 0u;   // P2.2: would be dead-code but for the macro exemption — disclosed count
            continue;
        }
        if( declinedCallMayReach( g, i ) )
        {
            ++excluded.declinedCallExcluded;   // would be dead-code but for a declined call that may reach it — disclosed count
            continue;
        }
        if( valueRefs.isValueReferenced( i ) )   // checked LAST: one entity, one reason (the --dead-code verb's order)
        {
            ++excluded.valueRefExcluded;       // a table, field or argument holds it as a value — disclosed count
            continue;
        }
        if( !rw::sortutil::binarySearch( origin.base().dead.begin(), origin.base().dead.end(), origin.keys()[i] ) )
        {
            rows.push_back( { std::string( kName ), g.canonId[i], 0, 0, origin.keys()[i], false, {},
                              !origin.existed( origin.keys()[i] ) } );          // origin: born uncalled (new) vs lost its last caller (preexisting)
            origin.stamp( rows, i );
        }
    }
    excluded.rustTestExcluded = excluded.registerMacroExcluded > 0 && anyRustTestScopeDef( ing );   // issue #499 (the legend reads it)
    origin.contentMoves().markMovedDeadRows( rows, from );   // QD-RENAME-IDENTITY
    markRenamedRows( rows, from, origin.base().renamedKeys );   // QD-GIT-RENAME-HEAL: the same reading for a file rename git recorded
}

// The macro FAMILIES, and why a member of one cannot be judged dead — printed only when the run actually
// excluded something, because on a repo with no such macro the roster explains an empty set.
inline constexpr const char* kRegisterMacroLegend =
    "The registered families are doctest/Catch2 TEST_CASE, GoogleTest TEST/TEST_F/TEST_P, Google Benchmark "
    "BENCHMARK, plus any name a .ripwire_config register_macros= line adds; each registers itself through a "
    "static initializer the call graph cannot see, so zero in-edges on one is not evidence of anything. ";

// issue #499 — present-only: printed only when register-macro-excluded= is non-zero AND the tree holds a Rust test-harness
// function (DeltaBasis::rustTestExcluded), so a tree with no Rust test pays no byte for it.
inline constexpr const char* kRustTestLegend =
    "Rust #[test] and #[tokio::test] functions count too: the test harness calls them, and no call in the tree names them. ";

// Printed only when declined-call-excluded= is on the root (DeltaNotes::Dead::declinedCallExcluded non-zero).
inline constexpr const char* kDeclinedCallLegend =
    "declined-call-excluded= is a FLOOR, not a finding: symbols this run kept out of the dead-code kind only because a call "
    "the resolver declined to bind (the map's declined=) could have meant them. Never gates; absent at zero. ";

// Printed only when value-ref-excluded= is on the root (DeltaNotes::Dead::valueRefExcluded non-zero).
inline constexpr const char* kValueRefLegend =
    "value-ref-excluded= is a FLOOR, not a finding: symbols this run kept out of the dead-code kind only because a table, "
    "field, argument or registering decorator holds them as a VALUE (matched by name; it is not a proven call; the callers "
    "verb lists the sites; @classmethod-style wrappers do not count), "
    "the dead-code verb's own rule. Never gates; absent at zero. ";

}   // namespace deadcode_kind
}   // namespace quality
}   // namespace rw
