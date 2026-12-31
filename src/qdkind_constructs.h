#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_constructs.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_constructs.h — the constructs module of --quality-delta in its own header (QD-KINDS step 9): its two kinds,
// error-masking and placeholder, come from ONE construct pass (Facts::constructCounts, quality.h constructCountsBySym) and ONE loop,
// interleaved row by row, so they stay one module. What it records into the snapshot (the per-canonId counts), how it judges a
// delta (a count that grew; the report-only shapes, the failure-default and debug-leftover facets) and its legends. The module's
// names and its `selected` test are declared in quality.h with record's forward declaration (addKindPasses, above Origin, reads
// them). It reopens `namespace rw::quality` below Origin and adds no API beyond `constructs_kind`. Still in quality.h: the construct
// pass itself (ConstructCounts, the tallies, constructCountsBySym, a Facts memo), the snapshot fields and their blob / sidecar I/O,
// kPlaceholderDebugFacet, the stale-ack rule (staleForConstructCount), the row-gates and facet-attribute tables, and the final
// erase of the unselected name (H6).

namespace rw
{
namespace quality
{
namespace constructs_kind
{

// Record: the baseline's per-canonId counts (the SUMs the delta compares), from one pass (Facts::constructCounts).
inline void record( const IngestResult& ing, std::string_view root, Facts& facts, Snapshot& part )
{
    ConstructCounts counts = facts.constructCounts( ing, root );   // a copy: a shared value is read again by the delta
    part.maskBySym         = std::move( counts.mask );
    part.maskReportBySym   = std::move( counts.maskReport );
    part.failureDefaultBySym = std::move( counts.failureDefault );
    part.placeholderBySym  = std::move( counts.placeholder );
    part.debugBySym        = std::move( counts.debug );
    part.debugKnown        = true;
}

// Judge — §D#4-1 error-masking (GitClear +47%) ──────────────────────────────────────────────────────────────
// NEW error-masking constructs vs baseline, per symbol: aggregate the current side to a per-canonId COUNT
// (SUM over overloads, mirroring computeSnapshot's constructCountsBySym), and flag a symbol whose count
// GREW vs the baseline count (was 0 for a symbol/mask absent from the baseline). No bar — any NEW masking
// construct is the regression; the count magnitude is the was/now signal. A pre-existing empty catch in an
// UNTOUCHED symbol keeps the same count on both sides → not flagged (the quality-delta contract).
//
// REPORT-ONLY SHAPES (noise control). The widened handler shapes (log-only / rethrow-only) gate only in a
// language kHandlerShapeGates lists; elsewhere they are counted in maskReportBySym as well. A row whose
// growth is entirely report-only shapes — the GATING part of the count (total minus report-only) did not
// grow — is still printed, as sev="minor", so it never fires exit 2. One row per symbol either way, so the
// ack identity (kind, key) and the magnitude it ratchets on stay what they were.
//
// PLACEHOLDER (the eleventh kind) rides the same pass: a stub or TODO the change ADDED, per symbol, the same
// grew-vs-baseline count. It never gates: the finding is the added placeholder itself, a statement about
// unfinished code, not something that worked getting worse. ORIGIN is the symbol's own, like every kind:
// origin="new-symbol" only when the symbol is new; in a symbol that existed the row is sev="minor" instead,
// which is what keeps it from gating (the minor tier, as the report-only defect-shape facets use it).
inline void judge( const IngestResult& ing, const Graph& g, const Origin& origin, std::string_view root, Facts& facts, std::vector<Regression>& rows )
{
    PROFILE_SCOPE_DESCRIBE( "qd delta: constructs_kind::judge" );
    const Snapshot&                   base      = origin.base();
    const std::vector<std::uint64_t>& keyByNode = origin.keys();
    // qd-memory-degrade: the construct pass only for its two kinds (computeDelta calls judge only when one is selected)
    const ConstructCounts& nowCounts = facts.constructCounts( ing, root );
    const auto countIn = []( const gtl::btree_map<std::uint64_t, std::uint32_t>& m, std::uint64_t key )
    {
        const auto it = m.find( key );
        return ( it == m.end() ) ? 0u : it->second;
    };
    // report each canonId once, at its first defining symbol (a mask count is a per-canonId magnitude).
    ScratchMap<std::uint8_t> maskSeen( ing.symbols.size() );
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( i >= g.canonId.size() || g.canonId[i].empty() )
        {
            continue;
        }
        const std::uint64_t key     = keyByNode[i];
        const std::uint32_t nowMask = countIn( nowCounts.mask, key );
        // the placeholder count holds the debug-leftover prints too (constructCountsBySym); a baseline that took no debug count
        // (an older sidecar: debugKnown false) is compared without them, so its existing prints never read as added
        const std::uint32_t nowDbgAll = countIn( nowCounts.debug, key );
        const std::uint32_t nowDbg    = base.debugKnown ? nowDbgAll : 0u;
        const std::uint32_t nowStub   = countIn( nowCounts.placeholder, key ) - ( base.debugKnown ? 0u : nowDbgAll );
        if( ( nowMask == 0 && nowStub == 0 ) || !insertScratchSeen( maskSeen, key ) )
        {
            continue; // nothing here now, or already reported at an earlier overload of this id
        }
        const std::uint32_t wasMask   = countIn( base.maskBySym, key );
        const std::uint32_t nowGating = nowMask - std::min( nowMask, countIn( nowCounts.maskReport, key ) );
        const std::uint32_t wasGating = wasMask - std::min( wasMask, countIn( base.maskReportBySym, key ) );
        // a report-only handler turned gating (a failure-default catch made empty) grows the gating count, not the total
        // (CodeRabbit 4577036262, #662): either growth is a row
        if( nowMask > wasMask || nowGating > wasGating )
        {
            // facet="failure-default" when that facet's own count grew: the row's growth includes a site it names
            const bool failureDefault = countIn( nowCounts.failureDefault, key ) > countIn( base.failureDefaultBySym, key );
            rows.push_back( { std::string( kMaskName ), g.canonId[i], wasMask, nowMask, key, nowGating <= wasGating,
                              failureDefault ? std::string( kShapeFailureDefault ) : std::string(), !origin.existed( key ) } );
            origin.stamp( rows, i );
        }
        // facet="debug-leftover" (placeholder's one facet): a native debug print the change ADDED, outside the exempt files and
        // symbols (debugPrintExemptPath / debugPrintExemptName). It is part of the placeholder count, the way failure-default is
        // part of error-masking's, so a symbol keeps ONE placeholder row and one ack identity; the facet names that the row's
        // growth includes a print. A row needs the TOTAL to grow (now > was, like every placeholder row): a TODO removed while
        // a print was added holds the total and makes no row — a stated miss, never a row whose was= is not below its now=.
        const std::uint32_t wasStub  = countIn( base.placeholderBySym, key );
        const bool          debugGrew = nowDbg > countIn( base.debugBySym, key );
        if( nowStub > wasStub )
        {
            const bool existed = origin.existed( key );   // origin tells the truth; an existing symbol's row is minor so it never gates
            rows.push_back( { std::string( kPlaceholderName ), g.canonId[i], wasStub, nowStub, key, existed,
                              debugGrew ? std::string( kPlaceholderDebugFacet ) : std::string(), !existed } );
            origin.stamp( rows, i );
        }
    }
}

// Emitted only when a placeholder row is in the document: why no placeholder row gates, whatever its origin.
inline constexpr const char* kPlaceholderLegend =
    "placeholder never gates: the finding is the stub or TODO the change added, never something that existed getting "
    "worse. origin= is the symbol's own; on one that existed at the baseline it is sev=\"minor\". ";

// Emitted only when a placeholder row carries facet="debug-leftover": what the facet counts.
inline constexpr const char* kDebugLeftoverLegend =
    "placeholder facet=\"debug-leftover\": the row's growth includes a native debug print the change added as a code line "
    "(print, console.log, fmt.Println, dbg!, System.out.println, NSLog, p/pp/puts...), counted outside tests, vendored code, "
    "CLI/script/tool paths and functions named for output; was= and now= count stubs, TODOs and prints together. ";
// Emitted only when an error-masking row is sev="minor" — the one way that kind is ever minor, so the
// sentence explains a state the reader is looking at and costs nothing on any other report.
inline constexpr const char* kMaskReportOnlyLegend =
    "An error-masking row is sev=\"minor\" when every construct it added is a widened shape that does not "
    "gate in that language yet: log-only (a broad handler whose body only logs and never names the error) "
    "or rethrow-only (the sole handler re-throws the error unchanged), or failure-default (below). ";

// Emitted only when an error-masking row carries facet="failure-default".
inline constexpr const char* kFailureDefaultLegend =
    "facet=\"failure-default\" on an error-masking row: the change added a read, parse or spawn failure returned as an empty "
    "success, in a function whose declared result cannot say it failed (a TypeScript catch or .catch returning [], null, {}, "
    "false, 0 or '' around JSON.parse, an fs read, exec/spawn or fetch; a C++ value_or( empty ) on a file read). Report-only in "
    "every language: a caller reads the failure as \"none\". A comment on the handler or the value_or line, a log call, or an "
    "if that tests the read first refuses it. ";

}   // namespace constructs_kind
}   // namespace quality
}   // namespace rw
