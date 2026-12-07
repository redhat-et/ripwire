#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_coupling.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_coupling.h — the coupling kind of --quality-delta (#845) as one module (QD-KINDS step 4, DESIGN §2.2): what it records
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
};

// Record: the snapshot's part — the tree's coupling facts (Facts::coupling, gathered once per ingest).
inline void record( const IngestResult& ing, Facts& facts, Snapshot& part )
{
    part.coupling = facts.coupling( ing );
}

// Judge: the target's coupling facts against the baseline's, as rows: sym= is the unit (type, file, directory, or for new-cycle the
// first file the change put in the cycle), was=/now= are Ca+Ce (new-cycle: the cycle's size), the tail is the finding's attrs.
// A test-scope new cycle is sev="minor"; `gates` says the rest. The disclosures land in `notes` (the verb's root attributes).
inline void judge( const IngestResult& ing, const Snapshot& base, Facts& facts, std::vector<Regression>& rows, Notes& notes )
{
    PROFILE_SCOPE_DESCRIBE( "qd delta: coupling_kind::judge" );
    const CouplingSnap& now = facts.coupling( ing );   // QD-PASS-ONCE
    std::size_t   rowCount      = 0;
    std::uint32_t deferredEdges = 0;
    for( CouplingFinding& f : couplingFindings( base.coupling, now, base.renamedFrom, &deferredEdges ) )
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
        rows.push_back( std::move( r ) );
        ++rowCount;
    }
    notes.unreadLangs      = now.unreadLangs;
    notes.baseUnread       = !base.coupling.known;
    notes.rows             = rowCount > 0;
    notes.unreadTouched    = base.coupling.known ? couplingUnreadTouched( base.coupling, now ) : 0u;
    notes.classUnreadLangs = now.classUnreadLangs;
    notes.classNameEdges   = now.classNameEdges;
    notes.deferredEdges    = deferredEdges;
}

// The gate (#845 ruling): a new cycle gates outside test scope (a test-scope one is sev="minor"); coupling-change never.
inline bool gates( const Regression& r ) noexcept
{
    return !r.isMinor && r.facet == kCouplingNewCycle;
}

// The root disclosures, present-only, as { XML, JSON }. Always: a baseline with no coupling record
// (coupling_base="unread": a sidecar, so no coupling row was judged). Only beside a coupling row, so a clean answer pays nothing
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
    if( const std::uint32_t langs = x.unreadLangs | x.unreadTouched; langs != 0 && ( x.rows || x.unreadTouched != 0 ) )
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
    if( !x.rows )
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
    "a coupling row is a change the diff made to the dependency structure. facet=\"coupling-change\": Ca (what depends on it) or "
    "Ce (what it depends on) rose, or (at=\"class\" only) cbo= or rfc= rose with Ca and Ce unchanged; at= says over what: class (the primary level: distinct other types whose methods call this "
    "type, or that its methods call, from proven call edges only, for a type that existed at the baseline; cbo= the coupled "
    "types as one set, rfc= its methods plus the distinct methods they call), file (distinct in-repo files, the deps verb graph), "
    "dir (distinct directories, the arch verb's numbers, with a= abstractness and d= distance). ca= ce= i= (instability) cbo= rfc= a= d= read baseline..now, was=/now= are Ca+Ce. Report-only (sev=\"minor\"): "
    "cand=\"1\" marks a move of 3 or more in Ca or Ce, the first gating candidate. facet=\"new-cycle\": an import cycle new at the "
    "target over imports that run at module load, a file that joined an existing one (joined=), or existing cycles merged into one (merged=N); cycle= lists its files "
    "(the first 4, comma-separated, then +N), sym= is the first file the change put in it, was= is the largest baseline cycle it grew from and now= its size. "
    "It GATES unless every file the change put in a cycle is test code (sev=\"minor\" scope=\"test\"). ";

// Present-only: rides with the coupling_* attributes on the root.
inline constexpr const char* kRootLegend =
    "coupling_base=unread: the baseline carries no coupling record (a quality-baseline sidecar), so no coupling row was judged. "
    "coupling_deferred_edges=N: N import edges that would close a cycle the baseline did not have were set aside, because each "
    "is a Python import that does not run at module load (under if TYPE_CHECKING: or in a function body); the deps verb still lists them. "
    "Beside a coupling row only: coupling_unread_for_lang=: languages of non-test files whose imports this build does not read; "
    "their files get no coupling row, which means unknown, not unchanged (with no row, it is there when the change touched one "
    "of those files); coupling_class_unread_for_lang=: languages whose types have no method this build maps to them, "
    "so at=\"class\" is unknown there; coupling_class_unproven_edges=N: cross-type calls at=\"class\" left out because the "
    "resolver did not prove the target (by name alone, a split, an inferred implementor). ";

}   // namespace coupling_kind
}   // namespace quality
}   // namespace rw
