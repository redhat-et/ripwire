#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_coupling.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_coupling.h — the coupling kind of --quality-delta (#845) in its own header (QD-KINDS step 4): what it records
// into the snapshot, how it judges a delta, the notes it writes beside its rows and the root attributes they print as, its gate
// rule and its legends. The facts and the rules themselves are qcoupling.h's (CouplingSnap, couplingFindings); this header is the
// kind's whole surface to the engine (computeSnapshot, computeDelta, rowGates, the verb's root and legend). It reopens
// `namespace rw::quality`, sees every type quality.h declared above its include, and adds no API beyond `coupling_kind`.

namespace rw
{
namespace quality
{
namespace coupling_kind
{

inline constexpr std::string_view kName = "coupling";

// What the kind writes beside its rows (DeltaNotes::coupling): the verb's root disclosures (rootAttrs).
struct Notes
{
    std::uint32_t unreadLangs      = 0;       // languages whose file edges are not read (coupling_unread_for_lang=)
    bool          rows             = false;   // a coupling row is in the answer (the row-borne disclosures below ride with one)
    std::uint32_t unreadTouched    = 0;       // unread languages the change touched a non-test file of (couplingUnreadTouched)
    std::uint32_t classUnreadLangs = 0;       // languages with types but no owner fact (coupling_class_unread_for_lang=)
    std::uint32_t classNameEdges   = 0;       // cross-type edges left out of at="class" (coupling_class_unproven_edges=)
    bool          baseUnread       = false;   // the baseline carries no coupling record (a sidecar): coupling_base="unread"
    std::uint32_t deferredEdges    = 0;       // #995: cycle-closing edges new-cycle set aside as type-only or deferred (coupling_deferred_edges=)
    // COUPLING-NARROW-A (owner 12-15): the findings folded into counts instead of rows (judge's `listEvery` false)
    std::uint32_t changes          = 0;       // coupling-change findings (coupling_changes=)
    std::uint32_t candidates       = 0;       //   of them cand="1" (coupling_cand=)
    std::uint32_t cyclesFolded     = 0;       // new-cycle findings that do not newly cross two areas (coupling_cycles_folded=)
};

// COUPLING-NARROW-A: whether a finding prints as a row when the kind runs beside others. Only a cycle that crosses two areas now
// and did not at the baseline (qcoupling.h crossesNewly: fresh, or a join or merge that made two areas cyclic) does; every coupling-change finding and every other cycle is a count. Owner 12-15: 0 of 998
// replayed coupling-change rows were acted on, and the 8 standing cycles a blind labeller read were all idiomatic, one area each.
inline bool printsBesideOtherKinds( const CouplingFinding& f ) noexcept
{
    return f.facet == kCouplingNewCycle && f.crossesNewly;
}

// COUPLING-NARROW-A (fix round 1, M3): the count-only coupling rows (Regression::countOnly) out of `inScope` into the three counts
// of `notes`, and out of `outOfScope` (when given) uncounted. Run AFTER the scope partition and the ack ratchet, so an acked or
// out-of-scope finding is in no count, the way it is in no row. Every surface that renders a delta calls it before it counts rows.
inline void foldCounts( std::vector<Regression>& inScope, std::vector<Regression>* outOfScope, Notes& notes )
{
    const auto countOnly = []( const Regression& r ) { return r.countOnly && r.kind == kName; };
    for( const Regression& r : inScope )
    {
        if( countOnly( r ) )
        {
            const bool change = r.facet == kCouplingChange;
            const bool cand   = std::ranges::any_of( r.attrs, []( const auto& a ) { return a.first == "cand"; } );
            notes.changes += change ? 1u : 0u;
            notes.candidates += change && cand ? 1u : 0u;
            notes.cyclesFolded += change ? 0u : 1u;
        }
    }
    std::erase_if( inScope, countOnly );
    if( outOfScope != nullptr )
    {
        std::erase_if( *outOfScope, countOnly );
    }
}

// A finding as the engine's row (sym= the unit, was=/now= its numbers, the finding's attrs as the tail).
inline Regression rowOf( CouplingFinding&& f )
{
    Regression r;
    r.kind        = std::string( kName );
    r.sym         = std::move( f.unit );
    r.path        = std::move( f.path );
    r.line        = f.line;
    r.was         = f.was;
    r.now         = f.now;
    r.key         = f.key;
    r.isMinor     = f.reportOnly;
    r.facet       = std::string( f.facet );
    r.isNewSymbol = f.isNew;
    r.unitRank    = f.rank;
    r.attrs       = std::move( f.attrs );
    return r;
}

// Record: the snapshot's part — the tree's coupling facts (Facts::coupling, gathered once per ingest).
inline void record( const IngestResult& ing, Facts& facts, Snapshot& part )
{
    part.coupling = facts.coupling( ing );
}

// Judge: the target's coupling facts against the baseline's, as rows: sym= is the unit (type, file, directory, or for new-cycle the
// first file the change put in the cycle), was=/now= are Ca+Ce (new-cycle: the cycle's size), the tail is the finding's attrs.
// Every row is sev="minor" (report-only). With `listEvery` (coupling the only kind selected: --quality-kinds=coupling) every
// finding is a row; otherwise only printsBesideOtherKinds' are, and the rest are counted into `notes` (COUPLING-NARROW-A).
// The disclosures land in `notes` (the verb's root attributes).
inline void judge( const IngestResult& ing, const Snapshot& base, Facts& facts, std::vector<Regression>& rows, Notes& notes, bool listEvery )
{
    PROFILE_SCOPE_DESCRIBE( "qd delta: coupling_kind::judge" );
    const CouplingSnap& now = facts.coupling( ing );   // QD-PASS-ONCE
    std::size_t   rowCount      = 0;
    std::uint32_t deferredEdges = 0;
    for( CouplingFinding& f : couplingFindings( base.coupling, now, base.renamedFrom, &deferredEdges ) )
    {
        const bool countOnly = !listEvery && !printsBesideOtherKinds( f );
        rowCount += countOnly ? 0u : 1u;
        rows.push_back( rowOf( std::move( f ) ) );
        rows.back().countOnly = countOnly;   // counted by foldCounts after the scope partition and the ack ratchet
    }
    notes.unreadLangs      = now.unreadLangs;
    notes.baseUnread       = !base.coupling.known;
    notes.rows             = rowCount > 0;
    notes.unreadTouched    = base.coupling.known ? couplingUnreadTouched( base.coupling, now ) : 0u;
    notes.classUnreadLangs = now.classUnreadLangs;
    notes.classNameEdges   = now.classNameEdges;
    notes.deferredEdges    = deferredEdges;
}

// The gate: none (owner 12-15, COUPLING-NARROW-A: the narrowed new-cycle row is untested at PR time, so it ships report-only;
// coupling-change never gated). #845 had gated a new cycle outside test scope.
inline bool gates( const Regression& ) noexcept
{
    return false;
}

// The root disclosures, present-only, as { XML, JSON }. Always: a baseline with no coupling record
// (coupling_base="unread": a sidecar, so no coupling row was judged). Only beside a coupling finding (a row, or one folded into
// coupling_changes=/coupling_cand=/coupling_cycles_folded=), so a clean answer pays nothing
// (owner 12-03, #990): the languages whose file edges this build does not read (coupling_unread_for_lang=, never zero rows; also
// with no row when the change touched a non-test file of one, else "unknown" would read as "unchanged"), the languages
// whose types have no owner fact (coupling_class_unread_for_lang=), and the cross-type call edges at="class" left out because
// the resolver did not prove them (coupling_class_unproven_edges=N: by name alone, a split arm, an inferred implementor).
template <class Escape>
inline std::pair<std::string, std::string> rootAttrs( const Notes& x, Escape&& esc )
{
    std::pair<std::string, std::string> out;
    const auto add = [ & ]( std::string_view name, const std::string& value )
    {
        out.first += " " + std::string( name ) + "=\"" + std::string( esc( value ) ) + "\"";
        out.second += ",\"" + std::string( name ) + "\":\"" + rw::jsonesc::escapeMcp( value ) + "\"";
    };
    const auto addCount = [ & ]( std::string_view name, std::uint32_t n )   // a count: a JSON number, as gating= and acked= are
    {
        out.first += " " + std::string( name ) + "=\"" + std::to_string( n ) + "\"";
        out.second += ",\"" + std::string( name ) + "\":" + std::to_string( n );
    };
    const bool findings = x.rows || x.changes != 0 || x.candidates != 0 || x.cyclesFolded != 0;   // a row, or one folded into a count
    if( const std::uint32_t langs = x.unreadLangs | x.unreadTouched; langs != 0 && ( findings || x.unreadTouched != 0 ) )
    {
        add( "coupling_unread_for_lang", noFileEdgeLangTags( langs ) );   // | touched: a language the change removed every file of
    }
    if( x.baseUnread )
    {
        add( "coupling_base", "unread" );
    }
    if( x.deferredEdges != 0 )   // #995: with or without a row — the row it would have been is the point
    {
        add( "coupling_deferred_edges", std::to_string( x.deferredEdges ) );
    }
    // COUPLING-NARROW-A: the folded findings, present-only, with or without a row
    if( x.changes != 0 )
    {
        addCount( "coupling_changes", x.changes );
    }
    if( x.candidates != 0 )
    {
        addCount( "coupling_cand", x.candidates );
    }
    if( x.cyclesFolded != 0 )
    {
        addCount( "coupling_cycles_folded", x.cyclesFolded );
    }
    if( !findings )
    {
        return out;
    }
    if( x.classUnreadLangs != 0 )
    {
        add( "coupling_class_unread_for_lang", langTagsWhere( [ & ]( Lang l ) { return ( ( x.classUnreadLangs >> static_cast<std::uint32_t>( l ) ) & 1u ) != 0; } ) );
    }
    if( x.classNameEdges != 0 )
    {
        add( "coupling_class_unproven_edges", std::to_string( x.classNameEdges ) );
    }
    return out;
}

// Emitted only when a coupling row is in the document. Class first: the owner's primary level.
inline constexpr const char* kLegend =
    "a coupling row is a change the diff made to the dependency structure. Beside other kinds one case prints, facet=\"new-cycle\": "
    "an import cycle at the target that crosses two areas of the tree (two of its files in directories neither of which holds the "
    "other; a file at the repo root is an area of its own) where no baseline cycle it grew from did: a new cycle, or a file or "
    "cycle that joined one-area cycles. Over imports that run at module load. The rest are root counts; the coupling kind "
    "alone (quality-kinds=coupling) lists them all as rows. facet=\"coupling-change\": Ca (what depends on it) or "
    "Ce (what it depends on) rose, or (at=\"class\" only) cbo= or rfc= rose with Ca and Ce unchanged; at= says over what: class (the primary level: distinct other types whose methods call this "
    "type, or that its methods call, from proven call edges only, for a type that existed at the baseline; cbo= the coupled "
    "types as one set, rfc= its methods plus the distinct methods they call), file (distinct in-repo files, the deps verb graph), "
    "dir (distinct directories, the arch verb's numbers, with a= abstractness and d= distance). ca= ce= i= (instability) cbo= rfc= a= d= read baseline..now, was=/now= are Ca+Ce. Report-only (sev=\"minor\"): "
    "cand=\"1\" marks a move of 3 or more in Ca or Ce. facet=\"new-cycle\" also lists, with the kind alone, a cycle that stays "
    "inside one area or already crossed areas at the baseline; joined= the files the change put in an existing cycle, merged=N "
    "the existing cycles it merged into one; cycle= lists its files "
    "(the first 4, comma-separated, then +N), sym= is the first file the change put in it, was= is the largest baseline cycle it grew from and now= its size; "
    "scope=\"test\" when every file the change put in it is test code. Every coupling row is report-only (sev=\"minor\"): none gates. ";

// Present-only: rides with the coupling_* attributes on the root.
inline constexpr const char* kRootLegend =
    "coupling_base=unread: the baseline carries no coupling record (a quality-baseline sidecar), so no coupling row was judged. "
    "coupling_deferred_edges=N: N import edges that would close a cycle the baseline did not have were set aside, because each "
    "is an import that does not run at module load (Python under if TYPE_CHECKING: or in a function body, a TypeScript import type or "
    "export type statement, an import in a .d.ts declaration file); the deps verb still lists them. "
    "coupling_changes=N: N units (a class, a file or a directory) whose incoming or outgoing dependencies rose in this change; "
    "coupling_cand=M of them moved by 3 or more. coupling_cycles_folded=K: K import cycles this change made or grew that print no row "
    "(the cycle stays inside one area, or it already crossed areas at the baseline). These are counts, not findings: nothing "
    "to fix; the coupling kind alone (quality-kinds=coupling) lists them. Like the rows, they cover only what is in scope and not acked. "
    "Beside a coupling row only: coupling_unread_for_lang=: languages of non-test files whose imports this build does not read; "
    "their files get no coupling row, which means unknown, not unchanged (with no row, it is there when the change touched one "
    "of those files); coupling_class_unread_for_lang=: languages whose types have no method this build maps to them, "
    "so at=\"class\" is unknown there; coupling_class_unproven_edges=N: cross-type calls at=\"class\" left out because the "
    "resolver did not prove the target (by name alone, a split, an inferred implementor). ";

}   // namespace coupling_kind
}   // namespace quality
}   // namespace rw
