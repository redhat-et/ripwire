#pragma once
#if !defined( RIPWIRE_MAIN_TU )
#error "verbs_grep.h is a SECTION of src/main.cpp's translation unit - include it only from main.cpp (see the verb-family split note there)"
#endif

#include "infra/emit.h" // rw::emitTo — THE emitter (std::print, or std::format+fputs where <print> is absent)
#include "infra/enumcount.h" // rw::enumCountIsExact — kDisclosureWhyCount proved exact beside its enum
#include <array>             // std::to_array — the reads_skipped= name table, size deduced
#include <string_view>       // std::string_view — the %.*s (precision, pointer) pair collapses to one view

// verbs_grep.h — the --grep verb family, moved VERBATIM from main.cpp in the 2026-08-29 split:
// GrepEncOptions/GrepHandleAttrs, the five grep emitters (handle legend, enc rows, suggest,
// unindexed, tier), the term/corpus attribute builders, emitGrepReport and runGrep. The --match/
// --regex outcomes live in verbs_lint.h — their only caller is runLint's dispatch block. Same
// contract as every verbs_*.h: reopens main.cpp's unnamed namespace — one TU, one unnamed namespace,
// internal linkage unchanged, zero new API surface — under the RIPWIRE_MAIN_TU guard.

namespace
{

// --grep=STR: parallel literal search; each hit annotated with its enclosing symbol (code-aware, not just
// file:line). Shares grepCollect() with the MCP `grep` verb so they never diverge. Its own function (the
// named-verb-handler shape): §P8 added a windowing step over the
// hit list, and the emitter was all of runGrep.
// §P11.1: grepCollect() returns TIER-then-path order (source → test/bench → docs), so the row cap and the
// --limit/--offset window below both walk an order that puts code first. This emitter never re-sorts, which
// is what keeps the CLI verb and the MCP `grep` verb on one order.
//
// §A0/§A1 — COLLECT, then SORT, then WINDOW, and in that order. §P8 made `cap` BOTH the row cap and the
// scan's collection budget, so `--limit`/`--offset` decided what was ever collected: the tier sort then ran
// over a different set per page (rows dropped and duplicated across seams, `total=` growing as the offset
// advanced) and `cfg.pageOffset + rowCap` overflowed `int` at --limit=536870912 into a confident hits="0".
// Both die with the same rule: the window is a pure slice of the fully-collected, fully-sorted list, and
// nothing derived from --limit/--offset reaches grepCollect() at all.
// R1b <enc> emission, lifted out of emitGrepReport (the named-verb-handler shape — the emitter stays the
// window/disclosure logic, the enrichment block is its own concern). Row semantics live in search.h's
// grepEnclosingRows; this is pure serialization. amp/tested follow serialize.h's lean lens grammar:
// only when the vector exists AND the value is worth a token, max/any over the row's name group.
struct GrepEncOptions
{
    const std::vector<std::uint32_t>* amp;
    const std::vector<std::uint8_t>*  tested;
    bool                              handles;
    std::string_view                  root;
    std::vector<char>&                esc;
    std::span<const rw::GrepCarrier>  carriers;     // L4: parallel to the rows (grepcarrier.h), or empty when no row is a carrier
    bool                              singleRoot;   // reads_at= paths strip rootPrefix exactly when the hit rows' p= do
    std::string_view                  rootPrefix;
    bool                              slim;         // GREP-SLIM: print only the rows that say more than name/callers/defs/cx
};

// L4 (grepcarrier.h): a carrier row's reads=/reads_at= (the uses verb's read sites for its name; absent = not counted)
// and vals=/vals_total= (the function values it stores). Pure serialization of grepCarriers' verdict.
std::string grepCarrierAttrs( const rw::GrepCarrier& c, bool singleRoot, std::string_view rootPrefix, std::vector<char>& esc )
{
    const rw::GrepCarrierText t = rw::grepCarrierText( c, singleRoot, rootPrefix );
    const auto joined = [ & ]( const std::vector<std::string>& items )
    {
        std::string out;
        for( std::size_t k = 0; k < items.size(); ++k )
        {
            out += ( k > 0 ? " " : "" ) + std::string( rw::escapeXml( items[k], esc ) );
        }
        return out;
    };
    std::string out;
    if( !t.at.empty() )
    {
        out += " p=\"" + std::string( rw::escapeXml( t.at, esc ) ) + "\"";   // A3: the anchor of a path-less vals= @line
    }
    if( !t.readsAt.empty() )
    {
        out += " reads=\"" + std::to_string( c.reads ) + "\" reads_at=\"" + joined( t.readsAt ) + "\"";
    }
    if( !t.vals.empty() )
    {
        out += " vals=\"" + joined( t.vals ) + "\"";
        if( c.valsTotal > c.vals.size() )
        {
            out += " vals_total=\"" + std::to_string( c.valsTotal ) + "\"";
        }
    }
    return out;
}

class GrepHandleAttrs
{
public:
    GrepHandleAttrs( const rw::IngestResult& ing, const rw::Graph& g, bool enabled, std::string_view root )
        : ing_( ing ), g_( g ), enabled_( enabled ), root_( root ) {}

    std::string forRow( const rw::GrepEncRow& row )
    {
        if( !enabled_ )
        {
            return {};
        }
        const char*      omitted = nullptr;
        const rw::NodeId id      = rw::grepEncHandleCandidate( ing_, row, omitted );   // 0.6.7: the rule the MCP twin shares
        if( id == rw::kNoNode )
        {
            return std::string( " handle_omitted=\"" ) + omitted + "\"";
        }
        const rw::Symbol& s = ing_.symbols[id];
        const std::uint64_t contentHash = hashFor( s.fileId );
        const std::string handle = rw::sourceHandleFor( ing_, g_, root_, id, contentHash );
        return handle.empty() ? " handle_omitted=\"unreadable\"" : " h=\"" + handle + "\"";
    }

private:
    std::uint64_t hashFor( std::uint32_t fileId )
    {
        const auto cached = fileHashes_.find( fileId );
        if( cached != fileHashes_.end() )
        {
            return cached->second;
        }
        bool readOk = false;
        const std::string bytes = rw::mcpdetail::readFileBytes( rw::diskPath( ing_, fileId ), readOk );
        const std::uint64_t hash = readOk ? rw::mcpdetail::byteHash( bytes.data(), bytes.size() ) : 0;
        fileHashes_.emplace( fileId, hash );
        return hash;
    }

    const rw::IngestResult& ing_;
    const rw::Graph&        g_;
    bool                    enabled_;
    std::string_view        root_;
    rw::HashMap<std::uint32_t, std::uint64_t> fileHashes_;
};

void emitGrepHandleLegend( bool enabled )
{
    if( !enabled )
    {
        return;
    }
    rw::emitTo( stdout, "<!-- ripwire grep handles: h= is sym#<stable-identity-hash>@<whole-file-content-hash>; "
                 "the content half pins the exact file bytes scanned, so an edit after any file change refuses as stale. "
                 "Only one editable enclosing definition receives h=. handle_omitted=ambiguous means the name grouped "
                 "several definitions; non-code means a document/data section has no safe definition span; unreadable "
                 "means no content hash could be proven. -->" );
}

// The two lens values a metrics co-run attaches to an <enc> row: max amp= and any tested= over the row's name group.
struct GrepEncLens
{
    std::uint32_t ampMax    = 0;
    bool          anyTested = false;
};

GrepEncLens grepEncLens( const rw::GrepEncRow& row, const GrepEncOptions& opt )
{
    GrepEncLens lens;
    for( const rw::NodeId id : row.ids )
    {
        if( opt.amp && id < opt.amp->size() )
        {
            lens.ampMax = std::max( lens.ampMax, (*opt.amp)[id] );
        }
        if( opt.tested && id < opt.tested->size() && (*opt.tested)[id] )
        {
            lens.anyTested = true;
        }
    }
    return lens;
}

// GREP-SLIM (11-27, legend-allowlist finding 3): a plain <enc> row (name, callers=, defs=, cx=, and the callers_floor=/
// floor_next= that qualify that count) repeats a name every hit's in= already prints, with stats no measured item read.
// Kept: a row the caller asked for (handles), a lens a metrics co-run computed (amp=/tested=), an L4 carrier verdict
// (reads=/vals=). The root's enc_cut= counts the rest, in both legend dialects (a payload cut, not a legend one: compact
// stays a legend-only change of the full answer). A route evidence render keeps every row (partialwarn reads
// callers_floor= there). RIPWIRE_GREP_SLIM=0 is the kill switch (base bytes).
inline constexpr std::size_t kGrepEncCutMinRows = 3;   // measured: one cut row beside a kept one grew s1.textual-16 by 53 B
inline constexpr const char* kGrepEncCutClause =
    "enc_cut= on the root counts the plain enc rows this answer leaves out (no lens, carrier or handle attribute: only a "
    "name with its callers/defs/cx); the in= of each hit still names its symbol, and the callers verb counts one. ";

bool grepSlimOn( const MainDispatch& d )
{
    const char* const off = std::getenv( "RIPWIRE_GREP_SLIM" );
    return !d.grepEncEveryRow && !( off != nullptr && std::string_view( off ) == "0" );
}

bool grepEncRowKept( std::span<const rw::GrepEncRow> rows, std::size_t r, const GrepEncOptions& opt )
{
    if( !opt.slim || opt.handles )
    {
        return true;
    }
    const GrepEncLens lens = grepEncLens( rows[r], opt );
    if( lens.ampMax > 0 || lens.anyTested )
    {
        return true;
    }
    return r < opt.carriers.size() && opt.carriers[r].isCarrier
        && !grepCarrierAttrs( opt.carriers[r], opt.singleRoot, opt.rootPrefix, opt.esc ).empty();
}

// What the slim tail does to one answer's enc rows: how many it leaves out (enc_cut=), and whether a row it PRINTS carries
// callers_floor= (the full legend's floor clause rides only then).
struct GrepEncCut
{
    std::size_t cutRows   = 0;
    bool        keptFloor = false;
};

GrepEncCut grepEncCut( std::span<const rw::GrepEncRow> rows, std::span<const rw::CallerFloor> floors, const GrepEncOptions& opt )
{
    GrepEncCut out;
    for( std::size_t r = 0; r < rows.size(); ++r )
    {
        const bool kept = grepEncRowKept( rows, r, opt );
        out.cutRows += kept ? 0 : 1;
        out.keptFloor = out.keptFloor || ( kept && r < floors.size() && floors[r].isFloor );
    }
    return out;
}

void emitGrepEncRows( const rw::IngestResult& ing, const rw::Graph& g, std::span<const rw::GrepEncRow> rows,
                      std::span<const rw::CallerFloor> floors, const GrepEncOptions& opt )
{
    using namespace rw;
    GrepHandleAttrs handleAttrs( ing, g, opt.handles, opt.root );
    EXPECTS( floors.size() == rows.size() );   // emitGrepReport computes both from the same page (grepEncFloors)
    for( std::size_t r = 0; r < rows.size(); ++r )
    {
        if( !grepEncRowKept( rows, r, opt ) )
        {
            continue;
        }
        const GrepEncRow& row = rows[r];
        const auto en = rw::escapeXml( row.chain, opt.esc );
        rw::emitTo( stdout, "<enc n=\"{}\" callers=\"{}\"", std::string_view( en.data(), en.size() ), row.callerCount );
        if( floors[r].isFloor )
        {
            rw::emitTo( stdout, " callers_floor=\"1\"{}", rw::nextAttrXml( floors[r].next, "floor_next" ) );
        }
        if( row.defCount > 1 )
        {
            rw::emitTo( stdout, " defs=\"{}\"", row.defCount );
        }
        if( row.cx > 0 )
        {
            rw::emitTo( stdout, " cx=\"{}\"", row.cx );
        }
        const GrepEncLens lens = grepEncLens( row, opt );
        if( lens.ampMax > 0 )
        {
            rw::emitTo( stdout, " amp=\"{}\"", lens.ampMax );
        }
        if( lens.anyTested )
        {
            rw::emitTo( stdout, " tested=\"1\"" );
        }
        if( r < opt.carriers.size() && opt.carriers[r].isCarrier )
        {
            std::fputs( grepCarrierAttrs( opt.carriers[r], opt.singleRoot, opt.rootPrefix, opt.esc ).c_str(), stdout );
        }
        std::fputs( handleAttrs.forRow( row ).c_str(), stdout );
        rw::emitTo( stdout, "/>" );
    }
}

// L4 (grepcarrier.h): the carrier verdict for a page's <enc> rows. vals= reads this run's own value index (both ingest
// families capture value references). reads= needs role="read" references, which only the RICH family captures, and
// --grep runs LEAN (cli.h needsValueUses): so when the TOP hit sits in a carrier the uses verb can read for
// (grepCarriersWantReads — the row the root next= is decided on) and this run is lean, the same root(s) are ingested once
// more, rich, and dropped before the answer prints. Any other page pays nothing: a lower carrier keeps its floor_next=
// (the uses verb on its name) as the clue instead of reads=.
//   * cache: the rich family's own warm blob per root (the uses verb's, so a tree that answered the uses verb already
//     pays a cache load, not a parse) — unless the user NAMED a cache (--cache=F): F holds the lean family, the rich
//     family would evict it (the two never cross-hit), and nothing else may be written behind the user's back, so the
//     second ingest then runs uncached. --no-cache: uncached too.
//   * workspace (multi-root): one rich ingest per root, merged exactly as main() merges the lean ones, so reads_at=
//     spells the same label/path the MCP workspace index (rich) prints.
//   * memory: the guard covers it like any ingest — the soft line inside it (--max-memory), then the hard line after
//     each root. A stop drops the rich ingest; the answer keeps the lean rows and its root says so in band
//     (reads_skipped= and reads_next=, the uses verb on the top hit's carrier), never a silent drop or stderr alone.
struct GrepCarrierReadsSource
{
    enum class DisclosureWhy : std::uint8_t { MemoryStop, HardLimit };
    static constexpr std::size_t kDisclosureWhyCount = std::size_t( DisclosureWhy::HardLimit ) + 1;
    std::optional<DisclosureWhy> stop;   // set by a stopped second ingest: reads= stays unknown and the root names why
    void disclose( DisclosureWhy why ) noexcept { stop = why; }
};
static_assert( rw::enumCountIsExact<GrepCarrierReadsSource::DisclosureWhy, GrepCarrierReadsSource::kDisclosureWhyCount>(),
               "kDisclosureWhyCount must equal the DisclosureWhy count — raise it with the append" );

// The root's reads_skipped= spelling of each stop, indexed by DisclosureWhy (the legends define both). Its size is DEDUCED and
// asserted against the enum's count, so an appended stop without a spelling is a compile error, never a read past the table.
inline constexpr auto kGrepReadsSkippedName = std::to_array<std::string_view>( { "memory_stop", "hard_limit" } );
static_assert( kGrepReadsSkippedName.size() == GrepCarrierReadsSource::kDisclosureWhyCount, "one reads_skipped= spelling per DisclosureWhy" );

struct GrepPageCarriers
{
    std::vector<rw::GrepCarrier> carriers;
    std::string                  skippedAttrs;   // " reads_skipped=… reads_next=…" on a memory-stopped second ingest, else ""
};

// The rich ingest of each root of this run, in order: one for a single root (uncached under --no-cache or a NAMED
// --cache=F, see above), one per workspace root (main()'s per-root auto-cache keying). A workspace stops adding roots
// at the first one the guard stopped or that left the footprint over the hard line.
std::vector<rw::IngestResult> grepReadsRoots( const MainDispatch& d )
{
    using namespace rw;
    const Config& cfg = d.cfg;
    const auto one = [ & ]( const std::string& dir, std::string_view label, std::string_view cachePath )
    {
        return ingest( dir.c_str(), cfg.excludes, cachePath, cfg.maxFileBytes, /*captureValueUses=*/true, label, /*respectGitignore=*/!cfg.noIgnore );
    };
    std::vector<IngestResult> parts;
    if( !d.multiRoot )
    {
        parts.push_back( one( d.root, {}, cfg.noCache || !cfg.cacheFile.empty() ? std::string() : defaultCachePath( d.root ) ) );
        return parts;
    }
    for( const WorkspaceRoot& r : d.ws )
    {
        parts.push_back( one( r.arg, r.label, cfg.noCache ? std::string() : defaultCachePath( r.arg ) ) );
        if( parts.back().memoryStop.isSet() || memguard::overHardLimit() )
        {
            break;   // the next root would only add to an ingest already over the line
        }
    }
    return parts;
}

// The second, rich ingest of this run's root(s), or nullopt when the memory guard stopped it (`source` then says why).
std::optional<rw::IngestResult> grepReadsIngest( const MainDispatch& d, GrepCarrierReadsSource& source )
{
    using namespace rw;
    std::vector<IngestResult> parts   = grepReadsRoots( d );
    const bool                stopped = std::ranges::any_of( parts, []( const IngestResult& p ) { return p.memoryStop.isSet(); } );
    if( stopped || parts.size() < ( d.multiRoot ? d.ws.size() : 1 ) || memguard::overHardLimit() )
    {
        memguard::answerStops();   // answered here: reads= stays absent (unknown), the rest of the answer is the lean run's
        if( stopped )
        {
            DISCLOSE( source, GrepCarrierReadsSource::DisclosureWhy::MemoryStop, "grep: the rich re-ingest for reads= stopped at the memory guard's soft line; the root carries reads_skipped=" );
        }
        else
        {
            DISCLOSE( source, GrepCarrierReadsSource::DisclosureWhy::HardLimit, "grep: over the memory guard's hard line after the rich re-ingest for reads=; the root carries reads_skipped=" );
        }
        return std::nullopt;
    }
    IngestResult rich = d.multiRoot ? mergeWorkspaceIngests( d.ws, parts ) : std::move( parts.front() );
    if( d.cfg.ignoreTests )
    {
        applyIgnoreTests( rich );   // the same population the lean ingest answers from
    }
    return rich;
}

GrepPageCarriers grepPageCarriers( const MainDispatch& d, std::span<const rw::GrepHit> hits, std::span<const rw::GrepEncRow> rows )
{
    const rw::IngestResult& ing = d.ing;
    if( std::ranges::none_of( rows, [ & ]( const rw::GrepEncRow& row ) { return rw::isGrepCarrierRow( ing, row ); } ) )
    {
        return {};
    }
    const rw::ValueRefIndex vri( ing );
    if( !rw::grepCarriersWantReads( ing, hits, rows ) )
    {
        return { rw::grepCarriers( ing, vri, rows, nullptr ), {} };
    }
    if( d.valueUses )
    {
        return { rw::grepCarriers( ing, vri, rows, &ing ), {} };
    }
    GrepCarrierReadsSource                source;
    const std::optional<rw::IngestResult> rich = grepReadsIngest( d, source );
    if( !rich )
    {
        ASSUME( source.stop.has_value(), "grepReadsIngest returns nothing only after a DISCLOSE named the stop" );
        const std::string next = rw::nextFlag( "--uses=", ing.symbols[ hits[0].enclosingId ].name );
        return { rw::grepCarriers( ing, vri, rows, nullptr ),
                 std::string( " reads_skipped=\"" ) + std::string( kGrepReadsSkippedName[ static_cast<std::size_t>( *source.stop ) ] ) + "\"" + rw::nextAttrXml( next, "reads_next" ) };
    }
    return { rw::grepCarriers( ing, vri, rows, &*rich ), {} };
}

// count-floor: callers= beside evidence of a miss for THAT row is a floor (countfloor.h). Computed once per page, before
// the legend, so the full dialect defines callers_floor= exactly when a row carries it; the MCP twin calls the same
// function over the same rows (mcpverbs.h grepEnclosingJson), so the two surfaces cannot disagree.
std::vector<rw::CallerFloor> grepEncFloors( const rw::IngestResult& ing, const rw::Graph& g, std::span<const rw::GrepEncRow> rows )
{
    std::vector<std::vector<rw::NodeId>> rowIds;
    rowIds.reserve( rows.size() );
    for( const rw::GrepEncRow& row : rows )
    {
        rowIds.push_back( row.ids );
    }
    return rw::callerFloors( ing, g, rowIds );
}

// count-floor (countfloor.h): the full dialect's reading of a row's own floor marker — no attribute=value literal (this
// legend's rule) — spliced only when a row on the page carries it, so a page without one keeps every byte.
// L4 (grepcarrier.h): the carrier attributes and the next= rule they switch, spliced only when a row on the page carries
// one (so a page without a carrier keeps every legend byte). No attribute=value literal (this legend's rule) and no
// double dash (an XML comment).
inline constexpr const char* kGrepCarrierClause =
    "On a row whose definitions are all variables, constants or initialisers (a carrier), reads= counts the read sites the "
    "uses verb lists for that NAME (matched by name, every same-named definition; present only when nonzero and only where "
    "that verb indexes reads, so its absence means none counted, never none exist) and reads_at= names the first three as "
    "file:line in tier, path, line order (source before tests, then path and line, not the order the uses verb prints); vals= names up to three function values the "
    "carrier itself stores (resolved by name to an indexed function), as slot=function@line: the slot key (absent for a "
    "plain assignment) and the line of the one definition that name resolves to (path:line when it is in another file, no "
    "line when the name resolves to several); vals_total= counts all of them when more than three. When the top hit sits in a "
    "carrier with reads=, the root next= is the uses verb on that carrier instead of the at verb. ";

// A3: p= beside vals= — its own present-only clause (the full legend's reading of the attribute), spliced only when a row on the
// page PRINTS p= (a reads-only carrier page and a defs=2 row with vals= define no p=). Same rules as the clause above.
inline constexpr const char* kGrepCarrierAtClause =
    "p= beside vals= is the carrier's own definition as file:line (a row of one definition), the file a path-less line is in. ";

// L4: the root's disclosure when the memory guard stopped the rich ingest that counts reads (grepReadsIngest) — spliced
// only on such an answer. Same rules as the clause above.
inline constexpr const char* kGrepCarrierSkipClause =
    "When the root carries reads_skipped, the top hit sits in a carrier whose reads were NOT counted: the second, rich index "
    "that counts them stopped at the memory guard (memory_stop: the soft line of the max memory flag or system pressure "
    "during it; hard_limit: the footprint was over the hard line after it), so no row has reads= or reads_at= and the root "
    "next= is unchanged; reads_next is the uses verb on that carrier, the call that lists those reads on its own. ";

inline constexpr const char* kGrepEncFloorClause =
    "callers_floor= (value 1, present only on such a row) marks a count the index holds evidence of a miss for: a declined or "
    "unbound call spelled like the name, a use as a value, or a kind used by reading or naming it (a variable, a class, an "
    "interface); it is not proof more callers exist, and its absence means the index holds no such evidence. floor_next= is "
    "the call that lists what that count could not see (the uses verb, or this literal scan where reads are never indexed); ";

// R1a <suggest> emission, lifted out of emitGrepReport for the same reason. What to suggest is
// search.h's grepZeroHitSuggestions (shared with the MCP twin); this is pure serialization.
void emitGrepSuggest( const rw::IngestResult& ing, const std::string& pat, bool regex, std::vector<char>& esc )
{
    using namespace rw;
    const GrepZeroHitSuggestions sug = grepZeroHitSuggestions( ing, pat, regex );
    if( sug.near.empty() && !sug.offerFor )
    {
        return;
    }
    rw::emitTo( stdout, "<suggest" );
    if( !sug.near.empty() )
    {
        const auto nn = rw::escapeXml( sug.near, esc );
        rw::emitTo( stdout, " near=\"{}\"", std::string_view( nn.data(), nn.size() ) );
    }
    if( sug.offerFor )
    {
        // NEXT-APOS-FINISH: the shell quoting is nextFlag's apostrophes, not `"`. Inside this "-delimited attribute a `"`
        // can only be &quot;, which a reader pasting the raw answer hands the shell as a literal entity (and an `&` that
        // backgrounds the command); a raw `'` is legal XML here, so `--for='total area'` is both well-formed and the call
        // a shell runs, and a one-word pattern needs no quotes at all (`--for=perimeterr`). As before, the value is a shell
        // line (it needs a shell or shlex to split), like every other next=. One next= escaper: nextverb.h.
        rw::emitTo( stdout, "{}", rw::nextAttrXml( rw::nextFlag( "--for=", pat ) ) );
    }
    rw::emitTo( stdout, "/>" );
}

// §R-J: the root attributes unindexed_hits=/unindexed_files_scanned=/unindexed_files_skipped=/
// unindexed_candidates_capped= as one string fragment — a pure function of the aux collection, lifted out
// so emitGrepReport's own body states only "compute aux, then ask what it discloses" rather than the
// attribute assembly itself. unindexed_files_scanned= is unconditional (0 is informative: it means
// no unsupported-ext candidate existed, or none survived the size/binary guard — never "this build lacks
// the feature"); the two skip attributes follow corpus_excluded='s convention above: absent means zero/false.
//
// H4 (capture-audit 2026-09-04 — lens1 F1, lens2 M3, lens8 #12): unindexed_hits= joins them, and is
// unconditional for the same reason files_scanned= is. hits=/shown=/total= on this root count the IN-INDEX
// population ONLY — that is what every consumer already reads, and redefining it to include the aux scan
// would be a silent redefinition of the number the whole verb is read by — so without a SECOND count on
// the same element the two populations cannot be reconciled from the header at all. That was the
// measurable half of the defect: an answer stating hits="75" shown="75" capped="0" emitted 98 hit sites,
// and no attribute anywhere let a reader learn it.
std::string grepUnindexedAttrs( const rw::GrepAuxCollection& aux )
{
    const std::uint32_t skipped = aux.filesSkippedOversize + aux.filesSkippedBinary + aux.filesUnreadable;
    std::string          attr    = " unindexed_hits=\"" + std::to_string( aux.hits.size() ) + "\"";
    attr += " unindexed_files_scanned=\"" + std::to_string( aux.filesScanned ) + "\"";
    if( skipped > 0 )
    {
        attr += " unindexed_files_skipped=\"" + std::to_string( skipped ) + "\"";
    }
    if( aux.candidatesCapped )
    {
        attr += " unindexed_candidates_capped=\"1\"";
    }
    return attr;
}

// The per-row tail both hit lists print after l= and in=: line_bytes= (the matched line was cut; absent = whole) and,
// honest-lex, occ= (the pattern occurs N times on this one line; absent = once).
std::string grepRowTailAttrs( std::uint32_t lineBytes, std::uint32_t occ )
{
    return rw::countAttrXmlOrEmpty( "line_bytes", lineBytes ) + rw::countAttrXmlOrEmpty( "occ", occ > 1 ? occ : 0 );
}

// honest-lex GREP-META: pattern_meta= on a LITERAL answer whose pattern reads as regex syntax (search.h grepPatternMeta
// states the rule); "" on a regex answer or a plain literal.
std::string grepMetaAttr( const rw::Config& cfg, std::string_view pat, std::vector<char>& esc )
{
    return rw::textFieldOrEmpty( "pattern_meta", cfg.grepRegex ? std::string_view() : rw::escapeXml( rw::grepPatternMeta( pat ), esc ), /*json=*/false );
}

// GREP-NEARMISS: which reading of a zero-hit LITERAL an answer is (emitGrepReport picks it; literal_hits="0" on all but None).
//   Regex     — the pattern reads as regex syntax (grepPatternMeta): its regex reading (grepMetaRegex), served even when it
//               too matches nothing, so the agent does not spend a call on the --regex re-run the literal's next= would name.
//   Respelled — the pattern does not: the same words in another case or separator spelling (grepRespellRegex), served only
//               when that finds something; respelled= names the spellings, pattern= stays the pattern as given.
enum class GrepZeroReading : std::uint8_t { None, Regex, Respelled };

// GREP-NEARMISS (3): respelled= on a Respelled answer — the spellings its printed rows (indexed page, then the off-index page
// emitGrepUnindexed prints, `auxPage`) hold. Present on EVERY Respelled answer, empty when no printed row shows a spelling (a line
// cut before its match, a page past the rows): without it literal_hits="0" would read as "pattern= ran as a regex" (CodeRabbit #1144).
std::string grepRespelledAttr( GrepZeroReading reading, const std::string& respellRegex, const std::vector<rw::GrepHit>& hits,
                               std::span<const rw::GrepAuxHit> auxPage, std::vector<char>& esc )
{
    if( reading != GrepZeroReading::Respelled )
    {
        return {};
    }
    std::vector<std::string_view> lines;
    lines.reserve( hits.size() + auxPage.size() );
    for( const rw::GrepHit& h : hits )
    {
        lines.emplace_back( h.text );
    }
    for( const rw::GrepAuxHit& h : auxPage )
    {
        lines.emplace_back( h.text );
    }
    return " respelled=\"" + std::string( rw::escapeXml( rw::grepRespelledSpellings( respellRegex, lines ), esc ) ) + "\"";
}

// GREP-NEARMISS (3): a Respelled answer keeps the <suggest near=> the literal zero carried (grepZeroHitSuggestions on the pattern
// AS GIVEN: the indexed name it nearly spells) unless that name is itself a spelling the respelled regex matches (then rows show
// it). R2 (tmp/orch-1227/grepnear): `alb_processor` respelled to mentions of an albProcessor local, `ws_context` to wsContext
// locals, while near=ALBProcessor / near=WSContext named the definitions; without it those answers cost a call more than the
// literal zero did.
void emitGrepRespelledNear( const rw::IngestResult& ing, std::string_view given, const std::string& respellRegex, std::vector<char>& esc )
{
    const rw::GrepZeroHitSuggestions sug = rw::grepZeroHitSuggestions( ing, std::string( given ), /*regex=*/false );
    if( sug.near.empty() )
    {
        return;
    }
    const rw::RegexCompile compiled = rw::compileGuardedRegex( respellRegex, rw::kGrepRegexSyntax );
    rw::RegexCaptures      captures;
    if( compiled.refusal || compiled.regex.search( sug.near, captures ) == rw::RegexVerdict::Hit )
    {
        return;
    }
    const auto nn = rw::escapeXml( sug.near, esc );
    rw::emitTo( stdout, "<suggest near=\"{}\"/>", std::string_view( nn.data(), nn.size() ) );
}

// #1064: a LITERAL answer whose pattern reads as regex syntax matched nothing, in the index or off it: the root says hint=.
bool grepMetaZeroHint( const rw::Config& cfg, std::string_view pat, std::size_t hitCount, const rw::GrepAuxCollection& aux )
{
    return !cfg.grepRegex && hitCount == 0 && aux.hits.empty() && !rw::grepPatternMeta( pat ).empty();
}

// The boolean AND/NOT terms as GrepTerms (G3). #1203: they read the run's case mode (`caseFold` fills the
// lowered needle ciFindLiteral reads), so `--grep=pageoffset --and=pageOffset` no longer answers a surprising empty.
std::vector<rw::GrepTerm> makeGrepTerms( const rw::Config& cfg )
{
    std::vector<rw::GrepTerm> terms;
    terms.reserve( cfg.grepAnd.size() + cfg.grepNot.size() );
    for( const std::string_view t : cfg.grepAnd )
    {
        terms.push_back( rw::GrepTerm{ std::string( t ), false, rw::strkern::lowerAsciiCopy( t ) } );
    }
    for( const std::string_view t : cfg.grepNot )
    {
        terms.push_back( rw::GrepTerm{ std::string( t ), true, rw::strkern::lowerAsciiCopy( t ) } );
    }
    return terms;
}

// #1203: a zero-hit answer that compared case-sensitively, where the folded reading would have hit: the root
// says case_hits= with that count. The probe runs the folded re-run's own pipeline, so the number it prints is
// that answer's hits=. Asked only on a zero-hit answer, and for whichever verb the answer did.
std::string grepCaseZeroAttr( const rw::Config& cfg, const rw::IngestResult& ing, std::string_view pat, std::size_t hitCount,
                              const rw::GrepAuxCollection& aux )
{
    if( hitCount != 0 || !aux.hits.empty() || pat.empty() || rw::grepCaseInsensitive( cfg.grepCase, pat, cfg.grepRegex ) )
    {
        return {};
    }
    // #1203: when NEITHER the pattern NOR any --and/--not term holds an ASCII letter, folding cannot change the
    // answer, so the probe could only print 0 — skip the re-scan. A letter-free pattern beside a lettered term
    // still folds (the term reads the smart rule), so the probe must run there.
    const auto hasLetter = []( std::string_view t ) { return std::any_of( t.begin(), t.end(), []( char c ) { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ); } ); };
    if( !hasLetter( pat ) && std::none_of( cfg.grepAnd.begin(), cfg.grepAnd.end(), hasLetter ) && std::none_of( cfg.grepNot.begin(), cfg.grepNot.end(), hasLetter ) )
    {
        return {};
    }
    rw::GrepCollection folded = rw::grepCollect( ing, std::string( pat ), cfg.grepRegex, /*noPrefilter=*/true, rw::kGrepScanStackBytes, /*caseFold=*/true );
    const std::vector<rw::GrepTerm> terms = makeGrepTerms( cfg );
    std::uint32_t                   termsSuppressed = 0;
    if( !terms.empty() )
    {
        folded = rw::grepApplyBooleanTerms( ing, std::move( folded ), std::span<const rw::GrepTerm>( terms ),
                                            cfg.grepScope == "file" ? rw::GrepScope::File : rw::GrepScope::Line, termsSuppressed,
                                            /*caseFold=*/true );   // the probe IS the folded read
    }
    rw::GrepTierReport tierReport;
    folded = rw::grepApplySpanTiers( ing, std::move( folded ), ( cfg.grepIn == "any" ) ? rw::GrepIn::Any : rw::GrepIn::Code, tierReport,
                                     /*useMemo=*/!cfg.noCache, cfg.grepRegex ? std::string_view() : std::string_view( pat ) );
    folded = rw::grepFoldLines( std::move( folded ) );   // one row per line, as hits= counts
    const std::size_t foldedHits = folded.raw.size();
    // #1203: the folded re-run also scans the unindexed files (grepCollectAux), and its rows live beside hits=
    // as unindexed_hits= — never inside it. So the probe reports them in their own attribute: a zero-hit answer
    // whose ONLY folded match is off-index would otherwise say nothing at all.
    rw::GrepAuxCollection foldedAux = grepCollectAux( ing.crawlSkips, std::string( pat ), cfg.grepRegex,
                                                      cfg.maxFileBytes == 0 ? rw::kDefaultMaxFileBytes : cfg.maxFileBytes,
                                                      rw::kGrepScanStackBytes, ing.skippedOversize, /*caseFold=*/true );
    if( !terms.empty() )
    {
        std::uint32_t auxSuppressed = 0;
        foldedAux = rw::grepApplyBooleanTermsAux( std::move( foldedAux ), std::span<const rw::GrepTerm>( terms ),
                                                 cfg.grepScope == "file" ? rw::GrepScope::File : rw::GrepScope::Line, auxSuppressed,
                                                 /*caseFold=*/true );
    }
    const std::size_t foldedAuxHits = foldedAux.hits.size();
    if( foldedHits == 0 && foldedAuxHits == 0 )
    {
        return {};
    }
    // #1203: a probe the scan budget cut, or one that could not read every file, is a FLOOR, not an exact count —
    // say so beside the number (the house counts_floor rule) rather than printing it as the folded answer's hits=.
    // `regexLinesSkipped` is the fourth cause: a line too long for the engine's stack was never searched, and it
    // does NOT set `degraded` (GrepCollection says nonzero makes hits= a floor), so it has to be read here.
    const bool floor = folded.isBudgetReached || folded.unreadableFiles > 0 || folded.degraded || folded.regexLinesSkipped > 0
                       || foldedAux.filesUnreadable > 0 || foldedAux.filesSkippedBinary > 0 || foldedAux.filesSkippedOversize > 0;
    return ( foldedHits == 0 ? std::string() : " case_hits=\"" + std::to_string( foldedHits ) + "\"" )
           + ( foldedAuxHits == 0 ? std::string() : " case_hits_unindexed=\"" + std::to_string( foldedAuxHits ) + "\"" )
           + ( floor ? " case_hits_floor=\"1\"" : "" );
}

// #1064: the full-legend clause for hint=, present only on the answer that carries it (grepMetaZeroHint).
inline constexpr std::string_view kGrepMetaZeroHintClause =
    "hint= (a zero-hit literal beside pattern_meta= only) says that in one line, and the answer carries no stop=. ";

// #1203: a folded answer says how many rows match only through the fold (absent when byte-exact or zero).
std::string grepCaseOnlyAttr( const rw::Config& cfg, const rw::IngestResult& ing, const rw::GrepCollection& found, std::string_view pat )
{
    if( !rw::grepCaseInsensitive( cfg.grepCase, pat, cfg.grepRegex ) )
    {
        return {};
    }
    std::uint32_t       unread = 0;
    const std::uint32_t only   = rw::grepCountCaseOnlyRows( ing, found, cfg.grepRegex ? std::string_view() : pat, &unread );
    // a row whose file could not be read back is UNKNOWN, so the count is a floor whenever one exists
    return ( only == 0 ? std::string() : " case_only=\"" + std::to_string( only ) + "\"" )
           + ( unread == 0 ? std::string() : " case_only_unread=\"" + std::to_string( unread ) + "\"" );
}

// #1203: the full-legend clause for case_only=, present only on the folded answer that carries it.
inline constexpr std::string_view kGrepCaseOnlyClause =
    "case_hits_unindexed= (present when it is not zero) is the unindexed half of that folded reading: the rows the off-index "
    "scan found, the same split unindexed_hits= makes against hits=. "
    "case_only= (a folded scan only, present when it is not zero) is how many of this answer's rows match ONLY through "
    "the fold: the pattern does not occur byte-exact on that row's line. case_only_unread=N names rows whose file could "
    "not be read back: those are UNKNOWN, never counted case-only, so case_only= is a floor when it is present. ";
// #1203: the full-legend clause for case_hits=, present only on the answer that carries it (grepCaseZeroAttr).
inline constexpr std::string_view kGrepCaseHitsClause =
    "case_hits= (present only on a zero-hit answer that compared case-sensitively) is how many lines the SAME pattern would "
    "match read case-insensitively, so the zero is about the letter case and not about the name. Re-run with "
    "case=insensitive to see those rows; the count is lines, as hits= is. ";   // no leading dashes: this rides inside an XML comment

// The present-only legend clauses for honest-lex's two attributes (full legend; the compact one leans on the dict).
// GREP-WHY: the full-legend clause for literal_hits=, present only on the answer that carries it (emitGrepReport).
// GREP-NEARMISS: the reading is either the regex one (any pattern_meta= piece, not only a bare |) or the respelled one.
inline constexpr std::string_view kGrepLiteralHitsClause =
    "literal_hits= (present only on this kind of answer, value 0) means the pattern, read as a LITERAL, matched nothing, so THIS "
    "answer is another reading of it and, like every regex answer, never claims complete=. Without respelled=, the pattern reads "
    "as regex syntax (a bare | between words, a backslash escape, .* inside it, a leading ^, a bracket class) and pattern= is the "
    "regex that ran, even when it too matched nothing. With respelled=, pattern= is the pattern as given and the rows hold the "
    "same words in another case, or with _, - or a space where it has a separator or a camelCase hump (or none there); respelled= "
    "lists the spellings those rows hold, most frequent first, at most three (empty when no printed row shows one). ";
static_assert( rw::kGrepRespelledShown == 3 && kGrepLiteralHitsClause.find( "at most three" ) != std::string_view::npos,
               "the literal_hits= clause states respelled='s spelling cap" );

std::string grepHonestLexClause( bool metaOn, bool occOn )
{
    std::string clause;
    if( metaOn )
    {
        clause += "pattern_meta= (present only on a literal answer) lists the pieces of the pattern that read as regex syntax: | between "
                  "words, a backslash escape, .* or .+ inside the pattern, a leading ^ or trailing $, a bracket class. This scan matched "
                  "them as LITERAL text, so a zero or a short list here may only mean the pattern was meant as a regex; next= is then the "
                  "regex verb on it (a basic-grep alternation written backslash-bar rewritten to a bare bar), whatever the hit count. ";
    }
    if( occOn )
    {
        clause += "A hit is one LINE: occ= on a row (present only above one) counts the pattern's occurrences on that line, and hits=, "
                  "shown= and the window count lines, not occurrences. ";
    }
    return clause;
}

// P3 (L7, nextverb.h): the root's one follow-up. honest-lex first: a regex-shaped literal → the regex run (zero-hit or
// not, when the regex verb would accept it). Then a CUT answer → the next page, under the compact legend (the page is
// what the agent wants, not the prose it has already read); a carrier → its reads (L4); a hit → the enclosing-definition
// chain at the top hit (--at=FILE:LINE, the grep→at→expand chain lens 8 named); zero hits → the conceptual fallback.
// #1203: the --case= a continuation replays (empty at the default, and for a spelled `--case=smart`), with its
// leading space so a caller concatenates it onto an existing invocation.
inline std::string grepCaseNextFlag( const rw::Config& cfg )
{
    return cfg.grepCase.empty() || cfg.grepCase == "smart" ? std::string() : " " + rw::nextFlag( "--case=", cfg.grepCase );
}

template <class CarrierNextFn, class TopHitAtFn>
std::string grepRootNext( const rw::Config& cfg, const std::string& pat, bool isCut, std::size_t pageEnd,
                          CarrierNextFn&& carrierNext, TopHitAtFn&& topHitAt )
{
    if( const std::string metaRegex = cfg.grepRegex || rw::grepPatternMeta( pat ).empty() ? std::string() : rw::grepMetaRegex( pat ); !metaRegex.empty() )
    {
        return rw::nextFlag( "--regex=", metaRegex ) + grepCaseNextFlag( cfg );
    }
    if( isCut )
    {
        return rw::nextFlag( cfg.grepRegex ? "--regex=" : "--grep=", pat ) + " --offset=" + std::to_string( pageEnd ) + " --legend=compact"
               + reportSwitchNext( cfg ) + grepCaseNextFlag( cfg );   // I6: a spelled --answer-grade= continues; #1203: and so does the case mode
    }
    if( std::string carrier = carrierNext(); !carrier.empty() )
    {
        return carrier;   // L4: the top hit sits in a carrier the uses verb lists reads for — those reads are the next hop
    }
    if( const std::string at = topHitAt(); !at.empty() )
    {
        return rw::nextFlag( "--at=", at );
    }
    return rw::nextFlag( "--for=", pat );
}

// §R-J <unindexed> emission, lifted out of emitGrepReport for the same reason emitGrepEncRows/
// emitGrepSuggest above were: pure serialization of an already-collected list (search.h's grepCollectAux),
// so the "collapse by contiguous path" grouping loop is a helper's job, not emitGrepReport's. Omitted
// entirely (prints nothing) when there is nothing to say — the same "absent means none" convention
// corpus_excluded=/corpus_oversize= use, so a caller never needs an empty-check before calling this.
//
// H4: this list is a SECONDARY ROW CLASS inside a paged answer, and it now obeys the two rules such a
// class owes its reader — it carries its OWN count=/shown=/capped=, and it is WINDOWED by the same
// --limit/--offset the indexed list obeys. It carried neither: a `--grep=e --limit=1` answer said
// shown="1" and wrote 381,283 aux rows / 98 MB of stdout, and the default answer over-emitted by 29 rows
// nothing on the root counted. `window` is a slice of THIS list (the caller computes it with the same
// pageWindow()/rowCap the indexed half uses) — never derived inside the collector, so the §A1 rule holds
// here too: what was COLLECTED does not move with the page, only what is PRINTED does, which is why
// count= reads the same on every page of a walk. The shape is --impact's <f p=> importer row with
// shown_importers=/importers_capped=, restated on an element of this sub-list's own.
void emitGrepUnindexed( const std::vector<rw::GrepAuxHit>& hits, const rw::PageWindow& window, bool singleRoot,
                        const std::string& rootPrefix, std::vector<char>& esc )
{
    using namespace rw;
    if( hits.empty() )
    {
        return;
    }
    const auto        ex    = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
    const std::size_t shown = window.end - window.begin;
    // capped= is exactly "this element printed fewer rows than it holds" — the one reading that stays true
    // whether the cut came from --limit, from --offset, or from the default row cap.
    rw::emitTo( stdout, "<unindexed count=\"{}\" shown=\"{}\" capped=\"{}\">", hits.size(), shown, shown < hits.size() ? 1 : 0 );
    for( std::size_t i = window.begin; i < window.end; )
    {
        std::size_t j = i;
        rw::emitTo( stdout, "<f p=\"{}\">", ex( singleRoot ? rw::sarif::rootRelativeUri( hits[i].path, rootPrefix )
                                                     : std::string_view( hits[i].path ) ).c_str() );
        for( ; j < window.end && hits[j].path == hits[i].path; ++j )
        {
            const GrepAuxHit& h = hits[j];
            std::string        safe;
            appendCdataSafe( h.text, safe );
            // P12 (L7): no <m> wrapper here either. line_bytes= is the indexed row's own matched-line
            // disclosure, restated on this list because it is served by the SAME 512 B cut.
            rw::emitTo( stdout, "<hit l=\"{}\"{}><![CDATA[", h.line, grepRowTailAttrs( h.lineBytes, h.occ ) );
            std::fwrite( safe.data(), 1, safe.size(), stdout );
            rw::emitTo( stdout, "]]></hit>" );
        }
        rw::emitTo( stdout, "</f>" );
        i = j;
    }
    rw::emitTo( stdout, "</unindexed>" );
}

// R-H span tiers: the legend clause and the root attributes, lifted out of emitGrepReport for exactly the
// reason emitGrepUnindexed/grepUnindexedAttrs above were — pure serialization of an already-computed
// report, gated on ONE predicate (GrepTierReport::hasDisclosure), so the emitter's own body says "print the
// tier disclosure" rather than carrying six conditional appends. Both return empty when the run held
// nothing back, which is the byte-identical-to-untiered contract.
//
// Kept DENSE on purpose (G4): this clause rides every answer that holds a row back, and on a small answer
// legend prose IS the answer — an early draft cost ~1.2 KB and ate the row saving whole.
std::string grepTierLegend( const rw::GrepTierReport& tier )
{
    if( !tier.hasDisclosure() )
    {
        return {};
    }
    // idea #5: the lift's second trigger, its order and its count, said only where they apply (a code+string answer),
    // so every other tiered answer keeps its bytes.
    const char* const liftClause = tier.servedString == 0 ? ""
        : "A literal no identifier can spell (holding a dash, slash, dot or space) or written in capitals, or one with fewer than 8 "
          "code hits, also serves strings WITH code while source and test files hold fewer than 8 of its code hits (a hit there no "
          "parse classified counts as one); under that same count either lift is ranked. On such an answer the rows run: source files whose NAME holds the literal, "
          "other source code (files with a code hit first), then everything else (shell/YAML/TOML/JSON, tests, docs) in the usual order; string_hits= is how many "
          "of hits= are string-tier, and ref= on a hit whose enclosing definition has no caller edge is the first site outside it "
          "that names it as a whole word in code, never in a comment or string (where a table entry is registered; one site, a floor). ";
    return std::string( "SPAN TIERS: each hit is classified by the tree-sitter span it sits in (code/comment/string) and this answer serves "
           "the CODE tier, or — when no hit is code — comment and string TOGETHER; tier= names what was served when it is not "
           "code, so a pattern living only in prose is answered, never emptied. When every code hit is a USE of the literal (a "
           "test/doc file, or a shell, YAML, TOML or JSON file) and source code (not one of those) holds it as a string, the string tier is "
           "served WITH code, labelled code+string; comments stay held back. "
           // M17 (capture-audit 2026-09-04, lens1 F4): the label is a CLAIM, and this sentence is the
           // difference between a proven one and an unproven one. Deliberately no attribute=value literal
           // (this verb's own rule — gates parse the header counters by grep).
           "tier_partial= (value 1, present only then) qualifies that label: it was elected over the CLASSIFIED hits ALONE while "
           "tier_unclassified= hits were never classified, so read it as the tightest tier PROVEN present, never as proof that no "
           "hit is code. Nothing past the budget is suppressed, so the partiality narrows what the LABEL may be read to mean, never "
           "which rows you got; its absence beside a tier= means the label is a fact. "
           "suppressed_comment=/suppressed_string= are the classified hits held back: not in hits=, and the "
           "reason complete= cannot appear. Pass grep-in=any (dashes omitted) for every tier. Hit files are parsed on demand "
           "under a fixed budget: tier_parsed= how many were classified, tier_budget= which ceiling stopped it (files or bytes, "
           "present only then, beside tier_files= the hit files it had to cover — and the root then also carries counts_floor=\"1\": "
           "the tier counts are floors while hits= stays exact and every row is served), tier_unclassified= hits in files nothing "
           "classified or parse_degraded — always EMITTED, never suppressed. " ) + liftClause;
}

// Present only when this answer actually held something back or stopped short — absent-means-nothing-was-
// tiered, the same convention corpus_excluded= follows. tier= is narrowed further to the NON-DEFAULT case:
// naming the code tier on every answer would be ~12 bytes restating the default on the overwhelming
// majority that serve it.
// `floorAlreadyEmitted` (N2, capture-audit verify-wave1 2026-09-04): tier_budget= means the span-tier classification
// stopped under its file/byte budget, so suppressed_comment=/suppressed_string=/tier_parsed= are FLOORS — the root
// carries counts_floor="1" (H8's enumeration named tier_budget=; the first implementation covered three of its five).
// NOT through pageDisclosure's collectionCapped path: every hit row was served, only the classification is partial, so
// forcing capped="1" there would claim rows no page holds. The caller says whether the disclosure already spelled the
// floor (hits_capped fired), so the attribute is never spelled twice.
// BX2 step 2 (test/grepdegradedcheck.sh P3-P5): the files whose EVERY hit the tier held back — no <f> row names them, so the root
// does: held_files= the count, held= the first rw::kGrepHeldFilesListed paths (collection order), held_next= the call that serves
// them (every tier). "" when no file was wholly held back. The bytes ride only an answer that already discloses a suppression.
template<class PathFor>
std::string grepHeldAttrs( const rw::GrepTierReport& tier, const rw::Config& cfg, const std::string& pat, PathFor&& pathFor, std::vector<char>& esc )
{
    if( tier.heldFiles == 0 )
    {
        return {};
    }
    std::string held;
    for( const std::uint32_t f : tier.heldFileIds )
    {
        held += ( held.empty() ? "" : "," ) + std::string( pathFor( f ) );
    }
    const std::string next = rw::nextFlag( cfg.grepRegex ? "--regex=" : "--grep=", pat ) + " --grep-in=any" + grepCaseNextFlag( cfg );
    return " held_files=\"" + std::to_string( tier.heldFiles ) + "\" held=\"" + std::string( rw::escapeXml( held, esc ) ) + "\" held_next=\""
         + std::string( rw::escapeXml( next, esc ) ) + "\"";
}
inline constexpr std::string_view kGrepHeldLegend =
    "held_files=N: N files whose EVERY hit was held back (no row names them); held= the first 5 paths; held_next= serves every tier. ";

std::string grepTierAttrs( const rw::GrepTierReport& tier, bool floorAlreadyEmitted )
{
    if( !tier.hasDisclosure() )
    {
        return {};
    }
    std::string attrs;
    if( tier.suppressedComment > 0 )
    {
        attrs += " suppressed_comment=\"" + std::to_string( tier.suppressedComment ) + "\"";
    }
    if( tier.suppressedString > 0 )
    {
        attrs += " suppressed_string=\"" + std::to_string( tier.suppressedString ) + "\"";
    }
    if( std::strcmp( tier.emittedTier, "code" ) != 0 )
    {
        attrs += std::string( " tier=\"" ) + tier.emittedTier + "\"";
        if( tier.servedString > 0 )
        {
            attrs += " string_hits=\"" + std::to_string( tier.servedString ) + "\"";   // idea #5: the per-tier count a served tier keeps
        }
        // M17: the label was elected over the CLASSIFIED hits only (search.h's grepApplySpanTiers — an
        // unclassified hit may not vote for a tier nobody proved it belongs to, which is right). What was
        // wrong is that the RESULT was then stated as a fact about the whole answer: live,
        // --grep=deterministic said tier="comment+string" — legend-read as "no hit is code" — over 128
        // classified files while 892 of 1,357 hits were unclassified, and served the code-tier
        // deterministicShuffle DEFINITION plus three call sites. Emitted exactly when the election was
        // partial, so a fully classified label still pays nothing and reads as the proof it is.
        if( tier.unclassifiedHits > 0 )
        {
            attrs += " tier_partial=\"1\"";
        }
    }
    attrs += " tier_parsed=\"" + std::to_string( tier.tieredFileCount ) + "\"";
    // C5 (harvest-B 2026-09-05): UNCONDITIONAL, like tier_parsed= beside it. The legend above has always
    // said "always EMITTED, never suppressed" and this line used to guard the field behind `> 0`, so a fully
    // classified answer printed the promise and withheld the field. The reading is why the promise was made:
    // tier_unclassified= qualifies the tier= LABEL, so "0" is the PROOF the label was elected over EVERY
    // hit, and absence is the one state a reader cannot interpret — it reads equally as "none" and as "the
    // emitter dropped it". 24 bytes, and only on answers that already carry a tier disclosure at all.
    // Gate: test/emittertruthcheck.sh (Z2a)/(Z2b).
    attrs += " tier_unclassified=\"" + std::to_string( tier.unclassifiedHits ) + "\"";
    if( tier.budgetHit != nullptr )
    {
        // tier_files= (cut-fix lane D): the TOTAL beside tier_parsed='s shown. tier_budget= named WHICH ceiling cut the
        // classification but never how much it left, and files= cannot stand in for it (it counts files AFTER suppression,
        // so a file whose every hit was held back is in tier_parsed= and not in files=). ~16 B, only on a budgeted answer.
        attrs += std::string( " tier_budget=\"" ) + tier.budgetHit + "\" tier_files=\"" + std::to_string( tier.hitFileCount ) + "\""
               + ( floorAlreadyEmitted ? "" : rw::kGraphCountFloorAttrXml );   // N2: the floor rides with its cause
    }
    return attrs;
}

// A --regex answer's long-line disclosure: regex_lines_skipped= ALWAYS (0 is the proof that no line was kept from the
// engine), and, when it is not 0, regex_line_max= (the longest line the engine was handed) and the floor marker, which
// rides with its cause unless the page disclosure or tier_budget= already spelled it. Literal --grep answers never
// reach the engine and carry none of it — byte-identical to before.
std::string grepRegexSkipAttrs( const rw::Config& cfg, const rw::GrepCollection& found, const rw::GrepAuxCollection& aux, bool floorAlreadyEmitted )
{
    if( !cfg.grepRegex )
    {
        return {};
    }
    // Each scan settled ONE stack for all its threads (search.h); the unindexed scan never asks for more than the indexed
    // one got, so the smaller of the two, and the bound it gives, are the ones a reader can rely on for every line.
    const std::uint64_t skipped      = found.regexLinesSkipped + aux.regexLinesSkipped;
    const std::size_t   stackBytes   = ( found.regexStackBytes == 0 || aux.regexStackBytes == 0 ) ? std::max( found.regexStackBytes, aux.regexStackBytes )
                                                                                                 : std::min( found.regexStackBytes, aux.regexStackBytes );
    const std::size_t   lineMax      = found.regexStackBytes == 0 ? aux.regexLineBytesMax
                                     : aux.regexStackBytes == 0   ? found.regexLineBytesMax
                                                                  : std::min( found.regexLineBytesMax, aux.regexLineBytesMax );
    const bool          isStackShort = stackBytes != 0 && stackBytes < rw::kGrepScanStackBytes;
    std::string         attrs        = " regex_lines_skipped=\"" + std::to_string( skipped ) + "\"";
    if( ( skipped != 0 || isStackShort ) && lineMax != SIZE_MAX )
    {
        attrs += " regex_line_max=\"" + std::to_string( lineMax ) + "\"";
    }
    if( isStackShort )
    {
        attrs += " regex_stack_bytes=\"" + std::to_string( stackBytes ) + "\"";
    }
    if( skipped != 0 && !floorAlreadyEmitted )
    {
        attrs += rw::kGraphCountFloorAttrXml;
    }
    return attrs;
}

void emitCompactGrepLegend()
{
    rw::emitTo( stdout, "<!-- ripwire grep ripwire.grep/v1: files group source-ordered hits; l=line, m=matched text, "
                 "in=enclosing name when known. shown/capped disclose the printed window; hits_capped=1 makes hits a floor; "
                 "complete=1 only for an exhaustive literal scan (beside pattern_meta=, of the literal reading only) whose whole unfiltered window printed. root anchors relative p; "
                 "enc callers remain a call-graph floor; tier/suppressed and corpus attrs disclose excluded populations, tier_partial=1 "
                 "meaning that label was elected over a partial classification. files/hits/shown/total/complete are IN-INDEX only; "
                 "unindexed_hits sizes the second population, whose element carries its own count/shown/capped under the same window. -->" );
}

std::string grepTermsAttrs( std::string_view pattern, std::span<const rw::GrepTerm> terms, rw::GrepScope scope,
                            std::uint32_t suppressed, std::vector<char>& esc )
{
    if( terms.empty() ) { return {}; }
    std::string termsList( rw::escapeXml( pattern, esc ) );
    for( const rw::GrepTerm& term : terms )
    {
        termsList += term.negated ? " -" : " +";
        termsList += rw::escapeXml( term.term, esc );
    }
    return " terms=\"" + termsList + "\" scope=\"" + ( scope == rw::GrepScope::File ? "file" : "line" )
         + "\" terms_suppressed=\"" + std::to_string( suppressed ) + "\"";
}

std::string grepCorpusAttrs( const rw::IngestResult& ing )
{
    std::string attrs;
    if( ing.crawlSkips.excludedFiles > 0 )
    {
        attrs += " corpus_excluded=\"" + std::to_string( ing.crawlSkips.excludedFiles ) + "\"";
    }
    if( !ing.skippedOversize.empty() )
    {
        attrs += " corpus_oversize=\"" + std::to_string( ing.skippedOversize.size() ) + "\"";
    }
    // THE THIRD WAY A FILE LEAVES THE CORPUS, and until 2026-09-09 the only one --grep did not name.
    // corpus_excluded= counts an --exclude= hit; corpus_oversize= counts the size ceiling. Neither fires
    // for the BUILT-IN crawl denylist (rw::kCrawlSkipDirs — vendor, third_party, build, dist, out,
    // target, node_modules, captures, …), which prunes those subtrees whole and increments a DIRECTORY
    // counter (CrawlSkips::prunedDirs) that only the skipped verb reported. So a grep answer could carry
    // complete="1" over a corpus that had silently lost entire trees. Measured on this repository at
    // 4c10be9d: `--grep='malloc('` served 33 hits with complete="1" where `rg -F 'malloc(' .` found 78 —
    // the missing 45 are every line under third_party/, 58% of the truth, behind a completeness claim.
    // A DIRECTORY count is the honest cheap unit: files under a pruned subtree are never stat'd, so a
    // file count would cost a second walk to report a number nothing else needs. Same convention as its
    // two siblings — present only when non-zero, absent means zero — and the same spelling the skipped
    // verb already uses (pruned_dirs=), prefixed corpus_ like the rest of this family.
    if( ing.crawlSkips.prunedDirs > 0 )
    {
        attrs += " corpus_pruned_dirs=\"" + std::to_string( ing.crawlSkips.prunedDirs ) + "\"";
    }
    return attrs;
}

// R1 (the 2026-08-12 usage mine) widened the signature beyond (cfg, ing): `g` feeds the <enc> rows'
// callers= (in-edge CSR — data the graph already holds, zero new analysis), and amp/tested ride along
// ONLY when a co-run (--metrics) already computed them — grep itself never triggers the qmetrics pass
// or the git popen. Null pointers are the normal case and emit nothing.
// ─── §P4.1 — the grep SCAN PHASES, liftable ahead of the graph ────────────────────────────────────
//
// WHY THIS EXISTS. The three phases below (the parallel literal scan, the boolean post-filter + span
// tiering it feeds, and the unindexed aux scan) read ONLY `cfg` and `ing`. They do not touch the call
// graph — the graph enters this verb in exactly one place, the <enc> rows' callers= count. But the
// pipeline built the graph FIRST and then ran them, so on a warm answer two independent CPU-bound
// stretches ran back to back: buildGraph on the main thread (~40 ms on the measured corpus) followed by
// ~47 ms of scan work. Lifting them into a struct lets main() start them on one thread while buildGraph
// runs on another, so the answer pays max(graph, scan) instead of their sum. See bench/PROFILE.md.
//
// IT IS AN OVERLAP, NOT A SHORTCUT. Every phase computes exactly what it computed before, from exactly
// the same inputs, and the result is consumed after the join in a fixed order — so nothing about the
// output can depend on which finished first (determinism is a contract, and a concurrency change is
// precisely where that gets lost). A run whose answering verb is not grep never starts the thread and a
// prefetch that degrades sets valid=false, which makes this verb recompute inline — in BOTH cases the
// bytes are the ones the serial path produced, which is what test/grepfastcheck.sh arm (6) pins.
struct GrepScanPhases
{
    rw::GrepCollection        found;
    rw::GrepTierReport        tier;
    rw::GrepAuxCollection     aux;
    std::vector<rw::GrepTerm> terms;                 // owned: argv string_views become owned strings exactly once
    rw::GrepScope             scope           = rw::GrepScope::Line;
    std::uint32_t             termsSuppressed = 0;
    bool                      valid           = false;   // false ⇒ never computed (or degraded) — recompute inline
};

GrepScanPhases collectGrepScanPhases( const rw::Config& cfg, const rw::IngestResult& ing )
{
    using namespace rw;
    const std::string pat( cfg.grep );
    GrepScanPhases    phases;
    // #1203: the case mode this run scans under (smart at the default).
    const bool caseFold = grepCaseInsensitive( cfg.grepCase, cfg.grep, cfg.grepRegex );
    {
        PROFILE_SCOPE_DESCRIBE( "grep/1: grepCollect scan" );
        phases.found = grepCollect( ing, pat, cfg.grepRegex, cfg.noPrefilter, kGrepScanStackBytes, caseFold );
    }
    // G3 (2026-08-15 harvest, report-ugrep §F2): boolean AND/NOT as a post-filter over the collected raw
    // hits — literal-only, already refused together with --regex in validateConfig. Built here (not in
    // Config) so the CLI value strings (string_views into argv) become owned std::strings exactly once.
    phases.terms = makeGrepTerms( cfg );
    phases.scope = ( cfg.grepScope == "file" ) ? GrepScope::File : GrepScope::Line;
    if( !phases.terms.empty() )
    {
        phases.found = grepApplyBooleanTerms( ing, std::move( phases.found ), std::span<const GrepTerm>( phases.terms ),
                                              phases.scope, phases.termsSuppressed,
                                              grepTermsCaseInsensitive( cfg.grepCase, cfg.grep, cfg.grepRegex ) );   // #1203: the terms read the smart RULE
    }
    // R-H (2026-08-15 harvest report-ugrep §F3/§F4, funded by wave-2 E5): SPAN TIERS — classify each
    // surviving hit by the tree-sitter span it sits in and serve the tightest NON-EMPTY tier. Runs AFTER the
    // boolean filter on purpose: tiering the survivors is both cheaper and the only reading that matches
    // what this answer will print. The bounded on-demand parse and its disclosed bail-out live in
    // search.h::grepApplySpanTiers (which owns the budget), never in astQuery — see its header.
    {
        PROFILE_SCOPE_DESCRIBE( "grep/2: span tiers" );
        phases.found = grepApplySpanTiers( ing, std::move( phases.found ), ( cfg.grepIn == "any" ) ? GrepIn::Any : GrepIn::Code,
                                           phases.tier, /*useMemo=*/!cfg.noCache, cfg.grepRegex ? std::string_view() : std::string_view( pat ) );
    }
    phases.found = grepFoldLines( std::move( phases.found ) );   // honest-lex: one row per line, occ= for the rest
    // §R-J: additive scan over CrawlSkips::unsupported — the "unsupported-ext, text-looking" population the
    // crawl already computed at ingest time (queries/*/tags.scm and its siblings). Reuses the SAME per-file
    // ceiling the crawl applies to indexed files, so a huge unsupported-ext file is excluded exactly like an
    // oversized indexed one would be. See search.h's grepCollectAux for the honesty fields and why this is a
    // separate hit type rather than a widened GrepRawHit::fileId domain (the lane report has the option write-up).
    {
        PROFILE_SCOPE_DESCRIBE( "grep/3: aux unindexed scan" );
        const std::size_t maxAuxFileBytes = cfg.maxFileBytes == 0 ? kDefaultMaxFileBytes : cfg.maxFileBytes;
        phases.aux = grepCollectAux( ing.crawlSkips, pat, cfg.grepRegex, maxAuxFileBytes,
                                     phases.found.regexStackBytes != 0 ? phases.found.regexStackBytes : kGrepScanStackBytes, ing.skippedOversize, caseFold );
        // #1203: the terms apply to the unindexed rows too (they never did; the folded default exposed it)
        if( !phases.terms.empty() )
        {
            std::uint32_t auxSuppressed = 0;
            std::uint32_t auxUnread     = 0;
            phases.aux = grepApplyBooleanTermsAux( std::move( phases.aux ), std::span<const GrepTerm>( phases.terms ), phases.scope, auxSuppressed,
                                                   grepTermsCaseInsensitive( cfg.grepCase, cfg.grep, cfg.grepRegex ), &auxUnread );
            phases.termsSuppressed += auxSuppressed;
            // a row whose file could not be read back is UNKNOWN, so it is disclosed rather than counted as a rejection
            phases.aux.filesUnreadable += auxUnread;
        }
    }
    phases.valid = true;
    return phases;
}

// §P4.1 launch seam — the whole of the overlap, so main()'s pipeline body stays three statements with no
// branch of its own. The three scan phases read only `cfg` and `ing`; the call graph enters this verb in
// exactly one place, the <enc> rows' caller counts. Serially that meant a warm answer paid buildGraph and
// then an equally CPU-bound scan one after the other; started here they overlap, and the answer pays the
// larger of the two rather than their sum (bench/PROFILE.md has the measured split).
//
// WHEN is not re-derived here: the caller hands in §B11.4's precedence-table WINNER — the single source of
// dispatch order, pinned pair-by-pair by test/dispatchordercheck.sh — so a run some other verb answers
// starts no thread and pays nothing. Returns a non-joinable thread whenever nothing should run: the
// caller's join is then a no-op, `out` keeps valid=false, and the verb computes the phases inline, which is
// the pre-P4.1 control path verbatim. The result is consumed ONLY after the join, in a fixed order, so no
// byte of the output can depend on which thread finished first — the determinism contract a concurrency
// change is most likely to break, and the one test/grepfastcheck.sh arm (6) exists to pin.
std::thread startGrepScanPrefetch( const rw::Config& cfg, const rw::IngestResult& ing, const char* winningVerbFlag, GrepScanPhases& out )
{
    // Two narrowing conditions, both here so main() carries neither: grep must be the verb that will ANSWER
    // (the caller hands in §B11.4's own winner, never a re-derived guess), and a --regex that will be REFUSED
    // scans nothing — exactly as the serial path refuses before scanning.
    const bool grepAnswers  = winningVerbFlag != nullptr && std::strcmp( winningVerbFlag, "--grep" ) == 0;
    const bool regexRefused = cfg.grepRegex && rw::regexCompileError( std::string( cfg.grep ), rw::grepCaseInsensitive( cfg.grepCase, cfg.grep, true ) ).has_value();
    if( !grepAnswers || regexRefused )
    {
        return {};
    }
    return std::thread( [ &out, &cfg, &ing ]()
                        {
                            try
                            {
                                out = collectGrepScanPhases( cfg, ing );
                            }
                            catch( ... )   // a throw crossing this thread boundary would be std::terminate
                            {
                                out.valid = false;
                                DISCLOSE( Diagnostics::answerUnchanged, "the verb recomputes the prefetched phases inline: same bytes, no overlap",
                                          "grep: scan prefetch degraded (exception swallowed) — the verb recomputes inline" );
                            }
                        } );
}

// The matching join. A one-line seam rather than an `if` in the pipeline body, so the caller reads as three
// statements with no branch of its own: a prefetch that never started is simply not joinable.
void joinGrepScanPrefetch( std::thread& worker )
{
    if( worker.joinable() )
    {
        worker.join();
    }
}

// A --regex scan whose engine ABANDONED a match (RegexVerdict::Exhausted, src/regexguard.h) — in an indexed file or
// an unindexed one — has no count to report: the hits it kept are the ones found before the engine gave up, and
// how many lie past that point is unknown. Before the seam the file was skipped with an alert NDEBUG deletes,
// and the run printed hits= as a measurement at exit 0. Refused here, by name, before a byte reaches stdout —
// the same shape and exit code as the pattern refusal above, so a caller handles both the one way it already
// does. The file named is the lowest-fileId indexed one (else the first unindexed one): deterministic.
//
// A stopped scan has ONE cause: the ENGINE abandoning a match. It had two until the PR #397 review removed the
// guard's per-file match budget (round 4 had split the message per cause, because one run could stop files both
// ways); with the budget gone the split carried nothing, so the refusal is one sentence again — the engine's own
// count, reason and first file.

// One stopped scan resolved to the four facts its sentence needs: how many files it stopped, the reason sentence
// to quote, the file to name, and the advice that fixes it.
struct AbandonedRegexCause
{
    std::uint32_t    count = 0;
    std::string_view reason;
    std::string_view firstPath;
    std::string_view advice;
};

// The file named for a stopped scan: the lowest-fileId INDEXED one, else the first UNINDEXED one. A single real
// root rewrites an indexed path root-relative — the same spelling every other verb reports a file with.
inline std::string_view abandonedRegexFirstPath( const rw::Config& cfg, const rw::IngestResult& ing,
                                                 const rw::GrepCollection& found, const rw::GrepAuxCollection& aux )
{
    if( found.regexAbandonedFiles == 0 )
    {
        return std::string_view( aux.firstRegexAbandonedPath );
    }
    const std::uint32_t fileId     = found.firstRegexAbandonedFile;
    const bool          singleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    return singleRoot ? rw::sarif::rootRelativeUri( ing.files[ fileId ], rw::sarif::rootPrefixOf( std::string( cfg.roots[0] ) ) )
                      : std::string_view( ing.files[ fileId ] );
}

// The trailing advice: the engine's own offence, fixed by narrowing what it must try — bounding the outer
// quantifier or narrowing the search — never by rewriting an alternation the screen has already refused.
inline constexpr std::string_view kAbandonedEngineAdvice =
    "bound the OUTER quantifier of the pattern, or narrow the search, so it cannot backtrack on the subject";

// The refusal sentence. Its head — the pattern, the reason, the count and the file — is one shape; the reason word
// and the trailing advice name the one cause. When an engine abandonment reaches this seam the reason is
// kRegexAbandonedReason and the advice kAbandonedEngineAdvice, on purpose (and NOT byte-identical to any
// pre-round-4 message: the reason named the engine's give-up and the advice named the outer quantifier from that
// round on).
inline void emitAbandonedRegexRefusal( std::string_view pattern, const AbandonedRegexCause& cause )
{
    rw::emitTo( stderr, "ripwire: --regex='{}' refused, no hit is reported: {} in {} file(s), first {} — the hits collected before that "
                        "point would be a floor this verb cannot state ({})\n",
                pattern, cause.reason, cause.count, cause.firstPath, cause.advice );
}

static bool refuseAbandonedRegexScan( const rw::Config& cfg, const rw::IngestResult& ing, const rw::GrepCollection& found, const rw::GrepAuxCollection& aux )
{
    const std::uint32_t stoppedCount = found.regexAbandonedFiles + aux.regexAbandonedFiles;
    if( !cfg.grepRegex || stoppedCount == 0 )
    {
        return false;
    }
    const AbandonedRegexCause cause{ stoppedCount, rw::kRegexAbandonedReason,
                                     abandonedRegexFirstPath( cfg, ing, found, aux ), kAbandonedEngineAdvice };
    emitAbandonedRegexRefusal( cfg.grep, cause );
    return true;
}

// idea #5: ref= on a code+string answer — for each distinct callerless enclosing definition of a hit in a file whose
// NAME holds the literal (the first rank group, search.h grepRankLiftedStrings), the first site naming it (search.h
// grepFirstRefSite). At most kGrepHitRefsMax definitions per page, so the extra scans stay bounded.
inline constexpr std::size_t kGrepHitRefsMax = 4;

struct GrepHitRef
{
    rw::NodeId      enclosingId = rw::kNoNode;
    rw::GrepRefSite site;
};

std::vector<GrepHitRef> grepHitRefs( const rw::Config& cfg, const rw::IngestResult& ing, const rw::GrepTierReport& tier,
                                     std::span<const rw::GrepEncRow> encRows, std::span<const rw::GrepHit> hits )
{
    std::vector<GrepHitRef> refs;
    if( tier.servedString == 0 || cfg.grepRegex )
    {
        return refs;
    }
    const std::string_view pat( cfg.grep );
    for( const rw::GrepHit& h : hits )
    {
        if( refs.size() >= kGrepHitRefsMax )
        {
            break;
        }
        if( h.enclosingId == rw::kNoNode || h.enclosingId >= ing.symbols.size()
            || std::ranges::any_of( refs, [ & ]( const GrepHitRef& r ) { return r.enclosingId == h.enclosingId; } ) )
        {
            continue;
        }
        const std::string_view rel   = rw::rootRelPath( ing, h.fileId );
        const std::size_t      slash = rel.rfind( '/' );
        if( ( slash == std::string_view::npos ? rel : rel.substr( slash + 1 ) ).find( pat ) == std::string_view::npos )
        {
            continue;
        }
        const auto row = std::ranges::find_if( encRows, [ & ]( const rw::GrepEncRow& r ) { return r.chain == h.enclosing; } );
        if( row == encRows.end() || row->callerCount != 0 )
        {
            continue;   // a definition something calls is reached by its callers, not registered
        }
        refs.push_back( GrepHitRef{ h.enclosingId, rw::grepFirstRefSite( ing, ing.symbols[h.enclosingId].name, h.enclosingId,
                                                                               /*useMemo=*/!cfg.noCache ) } );
    }
    return refs;
}

// The dispatch context whole: amp/tested are non-null only when a co-run (--metrics) computed them at dispatch build
// time — grep itself never asks for the analysis (R1's no-new-analysis rule); root and valueUses feed L4's reads pass.
// The grep answer for `cfg` (d.cfg, or emitGrepReport's other reading of it). `prefetched` is the scan of THAT cfg when one
// exists; `reading` says when the answer is another reading of a literal that matched nothing (literal_hits= on the root).
int emitGrepAnswer( const MainDispatch& d, const rw::Config& cfg, const GrepScanPhases* prefetched, GrepZeroReading reading )
{
    const bool literalZero = reading != GrepZeroReading::None;
    using namespace rw;
    const IngestResult&               ing        = d.ing;
    const Graph&                      g          = d.g;
    const std::vector<std::uint32_t>* amp        = d.ampPtr;
    const std::vector<std::uint8_t>*  tested     = d.testedPtr;
    const std::string&                root       = d.root;
    const bool                        valueUses  = d.valueUses;
    const std::string          pat( cfg.grep );

    // §P0.4: an invalid --regex used to scan nothing and print hits="0" at exit 0 with an EMPTY stderr —
    // indistinguishable from a true negative on every channel. Refuse before scanning, so the prefilter
    // and --no-prefilter paths refuse identically and no <grep> element is produced at all.
    if( cfg.grepRegex )
    {
        if( const std::optional<std::string> reErr = regexCompileError( pat, grepCaseInsensitive( cfg.grepCase, pat, true ) ) )
        {
            // The lead-in is deliberately NEUTRAL ("refused", not "invalid"): regexCompileError() also
            // refuses patterns that are perfectly valid ECMAScript — L5's non-portable escapes and M2's
            // catastrophic-backtracking family — so "is not a valid regular expression" would be false
            // for two of its three verdicts. The reason string itself names which case it was.
            rw::emitTo( stderr, "ripwire: --regex='{}' refused, nothing was scanned: {} "
                                  "(a hits=\"0\" here would be a failure, not a measurement — fix the pattern, e.g. ripwire <dir> --regex='fnv1a\\w+')\n",
                          pat.c_str(), reErr->c_str() );
            return 1;
        }
    }

    // --regex uses the sound Russ-Cox trigram prefilter by default; --no-prefilter forces a full scan
    // (the oracle the soundness gate compares against — prefiltered must equal full-scan).
    // grepBefore/grepAfter default to 0 (--grep-context/-before/-after unset) ⇒ GrepHit::before/after
    // stay empty and the <hit> emission below takes the ORIGINAL self-closing path byte-for-byte —
    // this is the byte-identical-when-unset contract.
    //
    // §P4.1: the scan phases are collectGrepScanPhases()'s (above) — main() may already have run them
    // alongside buildGraph. `prefetched` is that result when it exists; nullptr, or a degraded prefetch,
    // recomputes them right here from the same inputs, which is the pre-P4.1 control path verbatim.
    GrepScanPhases        localPhases;
    const GrepScanPhases* phases = ( prefetched != nullptr && prefetched->valid ) ? prefetched : nullptr;
    if( phases == nullptr )
    {
        localPhases = collectGrepScanPhases( cfg, ing );
        phases      = &localPhases;
    }
    const GrepCollection&           found           = phases->found;
    const GrepTierReport&           tierReport      = phases->tier;
    // idea #5: a RANKED code+string answer's default window is kGrepLiftRowCap — its first rows are the ranked answer (the file
    // whose name holds the literal, then source), and the rest is where the literal is typed; next= pages on. servedString is
    // set only on that posture (search.h GrepStringLift::Ranked: fewer than kGrepLiftCodeFloor program-code hits, unclassified
    // ones included), so main's literal lift on a full count keeps the 100-row default (rv-lean-trio2 item 1).
    // PG1: d.pageRowCap is the cap runGrepServed (main.cpp) chose to keep a default page under the output ceiling (0 = every row).
    const int                       histCap         = d.pageRowCap >= 0 ? d.pageRowCap : cfg.packTopN > 0 ? cfg.packTopN : tierReport.servedString > 0 ? kGrepLiftRowCap : 100;
    const int                       rowCap          = effectiveRowCap( cfg.pageLimit, histCap );
    const GrepAuxCollection&        aux             = phases->aux;
    const std::vector<GrepTerm>&    grepTerms       = phases->terms;
    const GrepScope                 grepScopeVal    = phases->scope;
    const std::uint32_t             termsSuppressed = phases->termsSuppressed;
    if( refuseAbandonedRegexScan( cfg, ing, found, aux ) )
    {
        return 1;
    }
    PROFILE_SCOPE_DESCRIBE( "grep/4: window + enrich + emit" );

    const std::size_t          hitCount = found.raw.size();
    const bool                 metaZeroHint = grepMetaZeroHint( cfg, pat, hitCount, aux );   // #1064: hint= on the root, its clause in the legend
    // #1203: the two case disclosures — case_hits= on a case-only zero, case_only= on a folded answer.
    const std::string          caseZeroAttr = grepCaseZeroAttr( cfg, ing, pat, hitCount, aux );
    const std::string          caseOnlyAttr = grepCaseOnlyAttr( cfg, ing, found, pat );
    // files= counts the whole COLLECTED set, never the printed page — it is a property of the search, so it
    // must read the same on every page of a walk (it used to be counted over the window's rows).
    std::uint32_t prev = UINT32_MAX;  int filesMatched = 0;
    for( const GrepRawHit& r : found.raw )
    {
        if( r.fileId != prev )
        {
            ++filesMatched;
            prev = r.fileId;
        } // hits sorted by file
    }
    // the WINDOW: a pure slice of the sorted list. pageWindow() clamps a past-the-end offset to an empty
    // page, so a 64-bit offset can never index out of range.
    const PageWindow           grepPage = pageWindow( hitCount, rowCap, cfg.pageOffset );
    const std::vector<GrepHit> hits     = grepEnrichPage( ing, found, grepPage.begin, grepPage.end - grepPage.begin, cfg.grepBefore, cfg.grepAfter );
    const std::vector<GrepEncRow>  encRows   = grepEnclosingRows( ing, g, std::span<const GrepHit>( hits ) );   // R1b, before the legend
    const std::vector<CallerFloor> encFloors = grepEncFloors( ing, g, encRows );
    const GrepPageCarriers         pageCarriers = grepPageCarriers( d, hits, encRows );   // L4, before the legend
    const std::vector<GrepCarrier>& encCarriers = pageCarriers.carriers;
    const bool anyCarrierAttr = std::ranges::any_of( encCarriers, []( const GrepCarrier& c ) { return ( c.readsKnown && c.reads > 0 ) || !c.vals.empty(); } );
    const bool anyCarrierAt   = std::ranges::any_of( encCarriers, []( const GrepCarrier& c ) { return !grepCarrierAt( c, true, {} ).empty(); } );   // p= prints iff this is non-empty
    const std::vector<GrepHitRef> hitRefs = grepHitRefs( cfg, ing, tierReport, encRows, hits );   // idea #5: ref= (empty off a code+string answer)
    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
    // A context block (<b>/<a>) is arbitrary file bytes like the matched line: appendCdataSafe (serialize.h) splits any ]]>,
    // scrubs C0 AND invalid UTF-8. A local copy that scrubbed only C0 printed Latin-1 bytes raw here (H2 EMIT-WELLFORMED).
    const auto cdataSafe = []( std::string_view body ) -> std::string
    {
        std::string safe;
        safe.reserve( body.size() );
        appendCdataSafe( body, safe );
        return safe;
    };
    // P2.1: hits= counted everything, the listing stopped at the row cap, and nothing said so.
    // shown=/capped= (the --communities / --graph-query vocabulary) close it.
    // hits_capped= is a SECOND, deeper cut this emitter does not own: grepCollect() stops COLLECTING at the
    // fixed kGrepCollectionBudget raw matches (search.h), so on a pattern common enough to exhaust it
    // `hits=` is itself a FLOOR, not a total. §A1: that ceiling no longer moves with --limit/--offset, so
    // hits=/files=/total= now read the SAME on every page of a walk.
    const int         hitsCapped = found.isBudgetReached ? 1 : 0;
    // The scan's OWN shortfall, which no ceiling explains: an indexed file the scan could not read, or a scan that threw
    // part-way (the DISCLOSE sinks in search.h set `degraded`; an abandoned regex also sets it, but that answer was
    // refused above and never reaches here). Either one makes hits= a floor, so each is named on the root with
    // counts_floor="1" — withholding complete= alone left a count that read as a total.
    const bool        isScanDegraded = ( found.degraded && found.regexAbandonedFiles == 0 ) || ( aux.degraded && aux.regexAbandonedFiles == 0 );
    const bool        isScanShort    = isScanDegraded || found.unreadableFiles != 0;
    // T1 (completeness claims — the mirror of the floor vocabulary). complete="1" appears on the root
    // exactly when this listing is EXHAUSTIVE over the index, so a consumer need not re-derive (re-grep)
    // the answer. Four conditions, each with a mutation arm in test/completecheck.sh:
    //   scan   — every indexed file read end to end: LITERAL scans only. A regex answer never claims, in
    //            EITHER prefilter mode: prefiltered, the claim would rest on the analyzer rather than on a
    //            full read; and no-prefilter may not claim what prefiltered does not, because the two modes
    //            are contractually byte-identical (test/regexcheck.sh's soundness oracle diffs them — the
    //            prefilter is a performance switch, never an answer switch);
    //   ceiling — the collection budget was not reached (hits_capped="0"), or hits= is itself a floor;
    //   read   — no indexed file was unreadable and no worker degraded (found's own honesty bits);
    //   window — the printed page starts at row 0 and reaches the last hit (shown == hits).
    // A FALSE claim here is the worst bug this tool can ship; when any condition fails, NOTHING is added
    // (the floor/truncation vocabulary already covers partial answers — no complete="0" noise).
    //   tier   — R-H: a tier-filtered listing did NOT print every hit it found, so it may not wear the
    //            claim either. This is the same rule the window arm applies to a page: complete= says "a hit
    //            absent above is absent from every indexed file", and that is false the moment a comment or
    //            string row was held back. --grep-in=any (no filtering) keeps the claim, which is what makes
    //            the claim recoverable rather than lost.
    // LARGE-PARTIAL-1: corpus_oversize= files are read by the unindexed scan now; one it could not read whole withholds the claim.
    // AG-EDGES-984: so does any short off-index scan (aux.readWhole: a capped candidate list, an unreadable file, a budget stop).
    const bool scanExhaustive = found.cleanScan() && !cfg.grepRegex && !ing.memoryStop.isSet() && aux.readWhole();   // notfound-on-cut: a cut index never claims it (the CLI refuses one first; this is the twin of the MCP term)
    // the window arm spans BOTH lists the page prints: the unindexed rows obey the same window (auxPage below), so a page that cut
    // them did not print every hit either (CodeRabbit #984: --limit=1 over 3 unindexed hits said complete="1" set="exact")
    const PageWindow auxWindow = pageWindow( aux.hits.size(), rowCap, cfg.pageOffset );
    const bool windowWhole    = grepPage.begin == 0 && grepPage.end == hitCount && auxWindow.begin == 0 && auxWindow.end == aux.hits.size();
    const bool nothingHeldBack = tierReport.suppressedComment == 0 && tierReport.suppressedString == 0;
    const char* const completeAttr = ( scanExhaustive && windowWhole && nothingHeldBack ) ? " complete=\"1\"" : "";
    // S3 GRADE-REACH (answergrade.h gradeGrepListing): complete= mapped to set= on the served answer — exact exactly when complete="1"
    // prints, else floor naming the conditions that withheld it; its one-sentence legend rides as its own comment before the root.
    const std::string grepGrade = !d.gradeSet || cfg.json ? std::string()
                                : rw::answergrade::gradeAttrs( rw::answergrade::gradeGrepListing(
                                      { .regex       = cfg.grepRegex,
                                        .scanClean   = found.cleanScan() && !ing.memoryStop.isSet() && aux.readWhole(),
                                        .windowWhole = windowWhole,
                                        .heldBack    = tierReport.suppressedComment + tierReport.suppressedString } ) );
    char              grab[ 192 ];
    // G1 (2026-08-15 harvest, report-memgraph §F6): a single-root run's `ing.files` carry the crawl root's
    // OWN spelling (a leading "./" for a relative root, the full absolute path for an absolute one — see
    // sarif.h's rootRelativeUri, which this reuses rather than re-deriving the same strip). Multi-root
    // workspaces already carry the compact `<label>/<relpath>` identity (model.h) and are left untouched —
    // scoped out here, not silently degraded: `root=` is simply absent and `p=` reads as it always did.
    const bool        singleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string rootPrefix = singleRoot ? rw::sarif::rootPrefixOf( std::string( cfg.roots[0] ) ) : std::string();
    // R1b + GREP-SLIM: the <enc> block's options, fixed before the legend and the root, so both can name the rows the block leaves out (enc_cut=).
    GrepEncOptions encOpt{ amp, tested, cfg.grepHandles,
                          cfg.roots.size() == 1 ? cfg.roots[0] : std::string_view(), esc, encCarriers, singleRoot, rootPrefix,
                          grepSlimOn( d ) };
    GrepEncCut encCut = grepEncCut( encRows, encFloors, encOpt );
    // Tight-size rule: enc_cut= and its clause cost about 100 B. Cutting every row also drops the rows' own clauses, which
    // always pays; beside a kept row (whose clauses stay) fewer than kGrepEncCutMinRows plain rows can cost more than they save.
    if( encCut.cutRows > 0 && encCut.cutRows < encRows.size() && encCut.cutRows < kGrepEncCutMinRows )
    {
        encOpt.slim = false;
        encCut      = grepEncCut( encRows, encFloors, encOpt );   // every row printed: cutRows 0, keptFloor = any floor
    }
    const std::string encCutAttr = encCut.cutRows > 0 ? " enc_cut=\"" + std::to_string( encCut.cutRows ) + "\"" : std::string();
    const auto         pathFor   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return singleRoot ? rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix ) : std::string_view( ing.files[ fileId ] );
    };
    std::string rootAttr;
    if( singleRoot )
    {
        rootAttr = " root=\"" + ex( cfg.roots[0] ) + "\"";
    }
    // Collapse (byte-identical match text within one file folding into one <hit> + <at> sites, search.h's
    // grepGroupByFile) is safe only on the UNPAGINATED default view: paging math runs upstream in RAW-hit
    // space (the §A0/§A1 seam contract, test/grepseamcheck.sh) and a paged window's <hit> COUNT must stay
    // the window size shown= already promises. Context lines are per-site too — folding would drop them.
    const bool collapseOn = cfg.pageLimit == 0 && cfg.pageOffset == 0 && cfg.grepBefore == 0 && cfg.grepAfter == 0;
    // §P8 collision, documented not renamed: both `in=` meanings are load-bearing (10 and 13+ consumers,
    // two byte-exact goldens, five SKILL.md files), so the legend names the other one instead.
    // §A10.3: the ORDER is stated, because the rows are silently reordered otherwise — whereis's legend
    // states its ordering in full and grep's said nothing.
    // §B12.4 in-band (W3FIX): same shared clause as --impact, so limit="0" is DEFINED on the first screen of
    // the two verbs an agent walks most, not only in --help and pageview.h.
    if( cfg.legend == "compact" )
    {
        emitCompactGrepLegend();
    }
    else
    {
    rw::emitRaw( stdout, "<!-- ripwire grep: parallel literal/regex scan; hits GROUP by file under <f p=\"…\">, each <hit> carrying its LINE (l=), its matched text as the hit's own CDATA (line_bytes= rides a row whose line was too long to print whole and gives that WHOLE line's byte length — absent means the CDATA IS the whole line) and enclosing symbol (in=, a NAME here; the same spelling is a fan-in COUNT in for/pack-task/exemplar; ABSENT (never an empty in= value) when no symbol encloses the hit, which is NOT the same claim as file scope — and on a file row carrying parse_degraded=\"1\" it is NO CLAIM AT ALL: that file's parse holds ERROR/MISSING nodes (the skipped verb itemizes err=/err_ratio=), symbols there may be unextracted, so read in= absence inside it as UNKNOWN, not as file scope; absence of parse_degraded= on a row means the parse was clean, except that a file the ingest never parsed at all — doc-format, binary-sniffed, unreadable — is also unmarked, the skipped verb's unmeasured class). root= on the root element is the crawl root every <f p=…> is now RELATIVE to (single-root runs only; absent ⇒ p= is the path ingest itself used, unchanged). ORDER: SOURCE files before test/bench files before docs, then path and line. shown=/capped= = rows printed vs found (a count of underlying HITS, the same unit hits= uses, not of printed <hit> elements); hits_capped=\"1\" ⇒ hits= is a FLOOR (collection budget reached) and the root then also carries counts_floor=\"1\" and capped=\"1\" — rows exist that no page holds. " );
    // G3 (2026-08-15 harvest): terms=/scope=/terms_suppressed= appear ONLY when the run passed and/not —
    // deliberately no literal "--and"/"--not" substring (illegal "--" digraph inside an XML comment; spelled
    // without the leading dashes, matching this legend's own convention) — and so does the PROSE defining
    // them. It is ~630 B that used to ride on EVERY answer, including the overwhelming majority that can
    // never emit those three attributes: a zero-hit answer paid 631 of its bytes defining what was not
    // there. Legend text is the one part of a grep answer that does NOT amortize over hits, so on small
    // answers it IS the answer. legendcoveragecheck is unharmed by construction — it asks whether every
    // attribute the answer EMITS is defined where the reader meets it, and a clause gated on exactly its
    // attributes' own condition is present precisely when it can be needed. Gates: grepbytescheck's
    // uncapped small-hit arm; grepandcheck (4d)/(4e) still assert the prose IS there on an and/not run.
    if( !grepTerms.empty() )
    {
        rw::emitTo( stdout, "terms= (present only with and/not) restates the whole boolean query as it was EVALUATED: the base pattern, then "
                     "each and term prefixed +, each not term prefixed -. scope=line (default) requires every term on the SAME matched "
                     "line as the base pattern; scope=file requires every term ANYWHERE in the file, independent of which line matched. "
                     "terms_suppressed= counts the raw hits the boolean filter REJECTED — a different axis from hits_capped= (a collection-"
                     "budget ceiling): hits=/shown=/etc. already read the FILTERED count, so terms_suppressed= exists only so a reader can "
                     "recover how many the un-filtered scan would have shown. " );
    }
    // R-H span tiers: the prose is gated on exactly the condition its own attributes are (the terms= clause
    // above set the precedent, and legendcoveragecheck's rule is "define what you EMIT"). An answer that
    // held nothing back emits no tier attribute and pays no tier prose — byte-identical to the pre-tier
    // verb, which is the "purely additive" contract. Helper above; empty string when there is nothing to say.
    rw::emitTo( stdout, "{}{}", grepTierLegend( tierReport ), tierReport.heldFiles > 0 ? kGrepHeldLegend : std::string_view() );   // BX2 step 2
    // The long-line clause rides only on a regex answer — the only one that can carry the attributes it defines.
    if( cfg.grepRegex )
    {
        rw::emitRaw( stdout, "LONG LINES: regex_lines_skipped= (regex only, always present) counts lines the regex engine was never handed "
                             "because they were longer than its thread's stack can take (libstdc++ recurses once per character matched): a match "
                             "on one of them is neither found nor ruled out, and a value of 0 means no line was skipped. When it is not 0, "
                             "regex_line_max= is the longest line the engine could take on that stack and the root also carries counts_floor: hits= is a "
                             "floor. regex_stack_bytes= appears only when the system refused the scan threads their full stack: it is the ONE smaller "
                             "stack every thread was held to, and regex_line_max= then rides even beside a 0 wherever the engine's bound is finite. A pattern that is a literal (or literals joined by |) never reaches the engine, so no line is too long "
                             "for it; neither is a line holding none of the pattern's required literal text. " );
    }
    // Gated on its own attributes' condition, like the clauses above: a clean scan pays nothing for it.
    if( isScanShort )
    {
        rw::emitRaw( stdout, "SHORT SCAN: unread_files= counts indexed files the scan could not read when it ran (removed or unreadable since the "
                             "index); scan_degraded=\"1\" means a scan stopped part-way on an internal failure, keeping the hits it had. Either one "
                             "makes hits= a floor, so the root also carries counts_floor: a match may sit in what was not read. " );
    }
    rw::emitTo( stdout,
                 // G1 (2026-08-15 harvest): byte-identical match text within one file's hits on the UNPAGINATED default view folds into
                 // ONE <hit> row plus <at l=… in=…/> children for the extra sites — n= on the <hit> (present only when >1) is 1+the <at>
                 // count, so summing n= across a page's <hit> rows recovers shown=. Paging or --grep-context/-before/-after disables the
                 // fold (a paged window's row count must stay honest; context lines are per-site and would be lost by folding).
                 // Deliberately no literal "<at " substring above (space after the tag name): row-counting
                 // gates that scan this legend's OWN comment for "<hit "/"<at " row markers (test/pagingsweepcheck.sh's
                 // disclose()) would double-count the illustrated example as a real row otherwise.
                 "A byte-identical match at OTHER sites in the SAME file folds into the first <hit>'s n= (default 1, unset) and an at-tagged "
                 "sibling element (l=/in=, self-closing) per extra site — never on a paged or grep-context/-before/-after answer (dashes "
                 "omitted, illegal in an XML comment), where every site keeps its own <hit>. "
                 // R1 (the 2026-08-12 usage mine): the two follow-up answers, defined in-band — the legend is the only prose a mid-task agent
                 // reads, so it carries the honesty duties: <suggest> is labeled SUGGESTIONS (a zero stays "none found"), callers= carries the FLOOR caveat.
                 // Deliberately NO attribute=value literal in the added sentences ("a zero-hit answer", never a quoted hits value): several gates
                 // parse this verb's header counters by grep, and a quoted numeric example here would be matched first — the quality-delta legend's rule.
                 "After the hit rows, <enc> rows list each DISTINCT enclosing symbol NAME of THIS page (first-appearance order, bounded by the page) with callers= its 1-hop DISTINCT-caller count, "
                 "unioned across same-named defs like the callers verb (a FLOOR — dynamic dispatch contributes no edge), defs= how many defs the name grouped (only when more than one), cx= complexity; "
                 "{}{}{}{}"   // count-floor: kGrepEncFloorClause, present-only (a row on this page carries callers_floor=); L4: kGrepCarrierClause, kGrepCarrierAtClause (p=) and kGrepCarrierSkipClause, the same
                 "amp=/tested= join only when a metrics co-run already computed that lens. On a zero-hit answer a <suggest> element may follow: SUGGESTIONS, never matches — near= the nearest indexed "
                 "symbol name (did-you-mean), next= a ready-to-paste conceptual fallback; absent for regex/non-word-like patterns or when nothing plausible exists. "
                 // T1: the completeness claim, defined where it appears (no attribute=value literal in these
                 // sentences, same rule as the R1 additions above — gates parse this legend by grep).
                 "COMPLETENESS: complete= on the root (value 1) means this listing is EXHAUSTIVE and a consumer need not re-derive it: "
                 "a LITERAL scan read every indexed file end to end, hit no collection ceiling, and printed every hit it found — so on "
                 "this answer a zero really is zero and a hit absent above is absent from every indexed file. The claim is "
                 "complete-within-the-index ONLY: most files the ingest skipped were never scanned (the skipped verb lists exactly "
                 "which, with reasons; the ONE exception is the unindexed_files_scanned= class right below, itself never covered by "
                 "complete=), and files outside the indexed roots are outside the claim. The largest single subtraction is named on "
                 "the root itself: corpus_pruned_dirs= below counts the subtrees the built-in crawl denylist removed WHOLE, so read "
                 "this claim as exhaustive over what was indexed, never over what is on disk. It never appears on a regex answer (the "
                 "prefilter is a performance switch that may not change the answer, so neither mode claims), a capped or paged listing, "
                 "or a scan that could not read a file; its ABSENCE claims nothing. The enc rows' caller counts stay FLOORS regardless "
                 "— complete= speaks for the hit rows alone. "
                 // §R-J (Wave-2 harvest item R-J): queries/*/tags.scm (and any other unsupported-ext file that
                 // still reads as text) used to be invisible to EVERY verb — including the H-severity bug hunt
                 // whose root cause lived at that exact path. This is the fix: additively scan the crawl's own
                 // unsupported-ext/text-looking population and print its hits in a trailing block, never
                 // folded into the indexed count above and never claimed by complete=.
                 "unindexed_files_scanned= counts files outside the index (unsupported-ext, but text-looking — the skipped verb's "
                 "own unsupported-ext class — and the files corpus_oversize= counts, read whole however large) that THIS answer "
                 "additionally scanned for the same pattern; their hits print inside a "
                 "trailing unindexed element (present only when it found something), holding its own <f> rows in the same shape as "
                 "above, and never carry in= — there is no symbol table to check for such a file, which is not the same claim as file "
                 "scope. "
                 // H4 (capture-audit 2026-09-04): the two populations, and the rule that keeps them reconcilable.
                 // Deliberately no attribute=value literal in these sentences (the quality-delta legend's rule,
                 // restated on this verb because several gates extract its counters by grep). Kept DENSE for
                 // the reason the tier clause above is: on a small page this legend IS the answer.
                 "THE TWO POPULATIONS: every count above — files, hits, shown, capped, total, complete — is the IN-INDEX search "
                 "ALONE. unindexed_hits= sizes the second one, always stated (a zero included); the trailing unindexed element "
                 "carries that same number as its own count= beside shown=/capped= and obeys the SAME window limit/offset set here "
                 "(dashes omitted), so a one-row page is one row on BOTH lists and a page past its end is empty, not repeated. "
                 "unindexed_files_skipped= (present only when nonzero) counts "
                 "candidates this scan saw but did not read: sniffed binary, or unreadable (no size ceiling applies to this text scan). "
                 "unindexed_candidates_capped=\"1\" (present only when true) means the CANDIDATE list itself (the skipped verb's own "
                 "500-row-per-class cap) was already a floor, so files past it were never considered here either — see the skipped verb "
                 "for every row. "
                 // G4 (2026-08-15 harvest): corpus_excluded=/corpus_oversize= — present only when non-zero,
                 // same absent-means-none convention as skippedOversize itself (model.h). Deliberately no
                 // literal 'hits="0"' example below (a quoted numeric example — the quality-delta legend's
                 // own rule, restated here after it bit a naive ` hits="N"` extraction downstream twice).
                 "corpus_excluded= counts files a caller's own exclude filter kept OUT of the index entirely; "
                 "corpus_oversize= counts files the crawl SAW but did not index for exceeding the size ceiling (this answer still "
                 "greps them, in the unindexed list); "
                 "corpus_pruned_dirs= counts the DIRECTORIES the BUILT-IN crawl denylist pruned whole — vendor, third_party, "
                 "build, dist, out, target, node_modules and the rest — a directory count and not a file count, because files "
                 "beneath a pruned subtree are never stat'd and so were never counted. All three answer what an "
                 "otherwise-empty answer alone cannot: not in this repo, or in a file that was never scanned — the skipped "
                 "verb itemizes the rows behind the first two and reports the third as its own pruned_dirs=. "
                 // P3 (L7): next= on the root, defined where the reader meets it
                 "next= is the one pasteable follow-up: the at verb on the top hit; the next page (compact legend) when cut; "
                 "the conceptual lens on a zero-hit answer. "
                 "{}{}{} -->", encCut.keptFloor ? kGrepEncFloorClause : "", anyCarrierAttr ? kGrepCarrierClause : "", anyCarrierAt ? kGrepCarrierAtClause : "",
                 pageCarriers.skippedAttrs.empty() ? "" : kGrepCarrierSkipClause,
                 encCut.cutRows > 0 ? kGrepEncCutClause : "",   // GREP-SLIM: after the next= sentence (its trailing space), before the page clause
                 grepHonestLexClause( !grepMetaAttr( cfg, pat, esc ).empty(), !found.occ.empty() )
                     + std::string( metaZeroHint ? kGrepMetaZeroHintClause : std::string_view() ) + std::string( literalZero ? kGrepLiteralHitsClause : std::string_view() )
                     + std::string( caseZeroAttr.empty() ? std::string_view() : kGrepCaseHitsClause )   // #1203: define case_hits= where the reader meets it
                     + std::string( caseOnlyAttr.empty() ? std::string_view() : kGrepCaseOnlyClause ),
                 rw::kPageRaiseCapClause );
    }
    emitGrepHandleLegend( cfg.grepHandles );
    // G3: terms=/scope=/suppressed= — only when AND/NOT was actually given, so a plain --grep answer
    // stays byte-identical to before G3 landed (the "purely additive" rule every ripwire flag follows).
    const std::string termsAttr = grepTermsAttrs( pat, grepTerms, grepScopeVal, termsSuppressed, esc ) + grepMetaAttr( cfg, pat, esc )
                                + ( literalZero ? " literal_hits=\"0\"" : "" )   // GREP-WHY: this is another reading of a zero-hit literal
                                + grepRespelledAttr( reading, pat, hits, std::span<const rw::GrepAuxHit>( aux.hits ).subspan( auxWindow.begin, auxWindow.end - auxWindow.begin ), esc )   // GREP-NEARMISS (3): which spellings the printed rows hold
                                + caseZeroAttr   // #1203: a case-only zero names what the folded reading finds
                                + caseOnlyAttr   // #1203: a folded answer names the rows that match only through the fold
                                + rw::textFieldOrEmpty( "hint", metaZeroHint ? rw::kGrepMetaZeroHint : std::string_view(), /*json=*/false );
    // G4 (2026-08-15 harvest, report-ugrep §F6): corpus_excluded=/corpus_oversize= — so hits="0" can
    // distinguish "not in this repo" from "in a file the crawl never scanned" (an --exclude= match, or a
    // file past --max-file-size). Absent when zero, matching skippedOversize's own "absent means nothing
    // was skipped" convention (model.h) — never a re-run hint (--skipped already itemizes the rows).
    const std::string corpusAttr = grepCorpusAttrs( ing );
    // R-H: the tier disclosure (helper above) — empty when nothing was held back.
    const std::string tierAttr = grepTierAttrs( tierReport, /*floorAlreadyEmitted=*/hitsCapped != 0 )   // N2: tier_budget= floors the root too
                               + grepHeldAttrs( tierReport, cfg, pat, pathFor, esc );                      // BX2 step 2: the wholly held-back files
    // §R-J: unindexed_files_scanned=/unindexed_files_skipped=/unindexed_candidates_capped= (helper above).
    const std::string auxAttr = grepUnindexedAttrs( aux ) + renderHistoryUnread( DiscloseAs::XmlAttrs );   // K51: absent unless the amp= walk (--metrics) could not be read
    const std::string regexSkipAttr = grepRegexSkipAttrs( cfg, found, aux, /*floorAlreadyEmitted=*/hitsCapped != 0 || tierReport.budgetHit != nullptr );
    std::string       scanShortAttr;
    if( found.unreadableFiles != 0 )
    {
        scanShortAttr += " unread_files=\"" + std::to_string( found.unreadableFiles ) + "\"";
    }
    if( isScanDegraded )
    {
        scanShortAttr += " scan_degraded=\"1\"";
    }
    const bool isFloorAlreadyEmitted = hitsCapped != 0 || tierReport.budgetHit != nullptr
                                    || regexSkipAttr.find( rw::kGraphCountFloorAttrXml ) != std::string::npos;
    if( isScanShort && !isFloorAlreadyEmitted )
    {
        scanShortAttr += rw::kGraphCountFloorAttrXml;
    }
    scanShortAttr += pageCarriers.skippedAttrs;   // L4: the reads the memory guard stopped (reads_skipped=, reads_next=), or ""
    const char* schemaAttr = cfg.legend == "compact" ? " schema=\"ripwire.grep/v1\"" : "";
    // P3 (L7) + honest-lex: the one follow-up (grepRootNext above states the order).
    // PG1: the unindexed list obeys the SAME window (H4 below), so a page is cut while EITHER list has rows past it — before, the
    // chain stopped with the in-index list and the unindexed rows past it were reached by no next=. hits_capped= alone continues
    // only from a page that printed rows: a page past the last row has nothing after it (it used to name itself forever).
    const PageWindow  auxPage  = pageWindow( aux.hits.size(), rowCap, cfg.pageOffset );
    const std::size_t pageEnd  = std::max( grepPage.end, auxPage.end );
    if( d.pageRowsOut != nullptr )
    {
        *d.pageRowsOut = std::max( grepPage.end - grepPage.begin, auxPage.end - auxPage.begin );
    }
    const std::string grepNext = grepRootNext( cfg, pat, grepPage.end < hitCount || auxPage.end < aux.hits.size() || ( hitsCapped != 0 && grepPage.end > grepPage.begin ), pageEnd,
                                               [ & ] { return rw::grepCarrierNext( ing, hits, encRows, encCarriers ); },
                                               [ & ] { return hits.empty() ? std::string() : std::string( pathFor( hits[ 0 ].fileId ) ) + ":" + std::to_string( hits[ 0 ].line ); } );
    if( !grepGrade.empty() )
    {
        rw::emitTo( stdout, "<!-- {}-->", rw::answergrade::kGrepSetLegend );
    }
    rw::emitTo( stdout, "<grep pattern=\"{}\"{}{}{} files=\"{}\" hits=\"{}\"{} hits_capped=\"{}\"{}{}{}{}{}{}{}{}>",
                 ex( reading == GrepZeroReading::Respelled ? std::string_view( d.cfg.grep ) : std::string_view( pat ) ).c_str(),   // respelled: the pattern AS GIVEN
                 schemaAttr, rootAttr.c_str(), termsAttr.c_str(), filesMatched, hitCount,
                 pageDisclosureChained( grab, sizeof( grab ), grepPage.end - grepPage.begin, hitCount, grepPage.end,
                                        cfg.pageLimit, cfg.pageOffset,
                                        /*collectionCapped=*/ hitsCapped != 0,   // H8: the cap hits_capped= names floors the root
                                        auxPage.end < aux.hits.size(), pageEnd ),   // ruling 192: has_more= spans the unindexed list too
                 hitsCapped, completeAttr, grepGrade, tierAttr.c_str(), corpusAttr.c_str(), auxAttr.c_str(), regexSkipAttr.c_str(),
                 ( scanShortAttr + encCutAttr ).c_str(), rw::nextAttrXml( grepNext ).c_str() );
    rw::emitTo( stdout, "{}", renderHistoryUnread( DiscloseAs::LegendComment ) );   // K51: its own definition, behind the root it marks
    // G1 (2026-08-15 harvest): hits GROUP by file under <f p="…">, root-relative when this is a single-root
    // run (report-memgraph §F6: the absolute root prefix alone was 42.5% of a real --grep payload; the
    // repeated-per-hit path was report-octocode §F1's 31.4%). Byte-identical text within one file's group
    // folds via grepGroupByFile (search.h) when collapseOn — n= on the row (present only >1) plus <at l=…
    // in=…/> children carry the folded sites (report-graphrag Finding 2, 18.7% on a real corpus).
    // <m> = the Matched line itself, in the same one-letter CDATA shape as <b>efore and <a>fter (P5:
    // a hit used to say WHERE the pattern is but never WHAT it matched — with the context flags it
    // printed the lines around the hit and skipped the hit's own line, and without them it printed no
    // text at all, so in either mode the agent had to re-read the file to see what it had searched
    // for). Always emitted, in before → matched → after reading order, so a <hit> is never
    // self-closing now. Every CDATA here goes through appendCdataSafe (serialize.h): the lines are arbitrary file
    // bytes, so invalid UTF-8 must be scrubbed too, not just C0.
    for( const GrepFileGroup& group : grepGroupByFile( std::span<const GrepHit>( hits ), collapseOn ) )
    {
        // parse_degraded routing (2026-08-30, degradedhintcheck): join the health fact the skipped verb
        // already computed — over a shredded parse the in=-absent claim below is unknowable, and the
        // reader must not be sent hunting for a rename (the looksObjC misroute cost exactly that hunt).
        rw::emitTo( stdout, "<f p=\"{}\"{}>", ex( pathFor( group.fileId ) ).c_str(),
                     fileParseDegraded( ing, group.fileId ) ? " parse_degraded=\"1\"" : "" );
        for( const GrepCollapsedHit& c : group.hits )
        {
            const GrepHit& h = c.hit;
            rw::emitTo( stdout, "<hit l=\"{}\"", h.line );
            if( !h.enclosing.empty() )                // in= honesty: ABSENT means no enclosing symbol, never in=""
            {
                rw::emitTo( stdout, " in=\"{}\"", ex( h.enclosing ).c_str() );
            }
            rw::emitTo( stdout, "{}", grepRowTailAttrs( h.lineBytes, h.occ ) );   // line_bytes= (cut line), occ= (honest-lex)
            if( !c.more.empty() )
            {
                rw::emitTo( stdout, " n=\"{}\"", c.more.size() + 1 );   // 1 (this row) + the folded sites — sums to shown=
            }
            for( const GrepHitRef& ref : hitRefs )
            {
                if( ref.enclosingId == h.enclosingId && ref.site.line != 0 )
                {
                    rw::emitTo( stdout, " ref=\"{}:{}\"", ex( pathFor( ref.site.fileId ) ).c_str(), ref.site.line );
                }
            }
            rw::emitTo( stdout, ">" );
            if( !h.before.empty() )
            {
                const std::string safe = cdataSafe( h.before );
                rw::emitTo( stdout, "<b><![CDATA[" );  std::fwrite( safe.data(), 1, safe.size(), stdout );  rw::emitTo( stdout, "]]></b>" );
            }
            {
                // P12 (L7): the matched line is the hit's OWN text — no <m> wrapper (9 B/hit, ~900 B on a 100-row page);
                // with context on, the reading order is <b>…</b> then this CDATA then <a>…</a>
                std::string safe;
                appendCdataSafe( h.text, safe );
                rw::emitTo( stdout, "<![CDATA[" );  std::fwrite( safe.data(), 1, safe.size(), stdout );  rw::emitTo( stdout, "]]>" );
            }
            if( !h.after.empty() )
            {
                const std::string safe = cdataSafe( h.after );
                rw::emitTo( stdout, "<a><![CDATA[" );  std::fwrite( safe.data(), 1, safe.size(), stdout );  rw::emitTo( stdout, "]]></a>" );
            }
            for( const GrepHitSite& site : c.more )
            {
                rw::emitTo( stdout, "<at l=\"{}\"", site.line );
                if( !site.enclosing.empty() )
                {
                    rw::emitTo( stdout, " in=\"{}\"", ex( site.enclosing ).c_str() );
                }
                rw::emitTo( stdout, "/>" );
            }
            rw::emitTo( stdout, "</hit>" );
        }
        rw::emitTo( stdout, "</f>" );
    }

    // ── §R-J: the aux block — files OUTSIDE the index (see unindexed_files_scanned= above), wrapped in its
    // OWN <unindexed> element (helper above) rather than left as bare <f> rows appended to the indexed
    // list. That boundary is load-bearing, not decoration: without it a reader (or a naive tag-walker)
    // cannot tell an indexed hit from a query/config file the crawl never parsed, which is exactly the
    // ambiguity complete= and in='s honesty rules exist to prevent elsewhere in this answer. Printed
    // strictly AFTER the indexed block (indexed source always outranks a query/config file for a reader's
    // attention) — and deliberately never folded/collapsed like grepGroupByFile does above: the candidate
    // population is already crawl-bounded (kMaxSkipRowsPerClass), so the folding machinery would add
    // complexity for a set too small to need it. No in= — see GrepAuxHit's own comment in search.h for why
    // that is a missing FIELD, not an omitted attribute.
    // H4: the SAME window the indexed list above obeys, applied to this list's own length. Computed here
    // rather than inside the collector for the §A1 reason: nothing derived from --limit/--offset may reach
    // what is COLLECTED, so count= stays a property of the search and only shown= moves with the page.
    emitGrepUnindexed( aux.hits, auxPage, singleRoot, rootPrefix, esc );

    // ── R1b: the <enc> block — the map's context on the answer, no second call (helper above) ──────
    emitGrepEncRows( ing, g, encRows, encFloors, encOpt );

    // ── R1a: the zero-hit follow-up — suggestions, labeled as such, never matches (helper above) ───
    // §R-J: also suppressed when the AUX block found the pattern — a real hit in queries/cpp/tags.scm is not
    // a zero-hit answer just because it sits outside the index, and printing SUGGESTIONS beside real matches
    // would misdescribe an answer that already found what it was looking for.
    if( hitCount == 0 && aux.hits.empty() )
    {
        emitGrepSuggest( ing, pat, cfg.grepRegex, esc );
    }
    else if( reading == GrepZeroReading::Respelled )
    {
        emitGrepRespelledNear( ing, d.cfg.grep, pat, esc );
    }
    rw::emitTo( stdout, "</grep>" );
    return 0;
}

// The answer for `pattern`: another reading of d.cfg's zero-hit literal, run as a regex (`phases`: its scan when one was run).
// Config::grep is a view, so `pattern` owns the bytes for the call.
int emitGrepOtherReading( const MainDispatch& d, const std::string& pattern, const GrepScanPhases* phases, GrepZeroReading reading )
{
    rw::Config readingCfg = d.cfg;
    readingCfg.grepRegex  = true;
    readingCfg.grep       = pattern;
    return emitGrepAnswer( d, readingCfg, phases, reading );
}

// GREP-NEARMISS (3): the respelled reading of a zero-hit literal that finds something — the word-case spelling first, then the
// all-capitals one (search.h grepRespellRegex) — with the regex that ran; nullopt when the pattern has no respelling or
// neither finds anything.
struct GrepRespelled
{
    std::string    pattern;
    GrepScanPhases phases;
};
std::optional<GrepRespelled> findRespelledReading( const rw::Config& cfg, const rw::IngestResult& ing )
{
    rw::Config respellCfg = cfg;
    respellCfg.grepRegex  = true;
    for( const rw::GrepRespellCase spelling : { rw::GrepRespellCase::Words, rw::GrepRespellCase::Upper } )
    {
        GrepRespelled reading{ rw::grepRespellRegex( cfg.grep, spelling ), {} };
        if( reading.pattern.empty() )
        {
            return std::nullopt;
        }
        respellCfg.grep = reading.pattern;   // a view, read only by the scan on the next line
        reading.phases  = collectGrepScanPhases( respellCfg, ing );
        if( !reading.phases.found.raw.empty() || !reading.phases.aux.hits.empty() )
        {
            return reading;
        }
    }
    return std::nullopt;
}

// GREP-WHY (L4 trace audit 2026-11-29, tmp/orch-1129/grep-why finding 4): MEASURED 4 times in 2 where-defined sessions,
// an agent sent `--grep="A|B|C"`, the literal scan matched the bars as text and answered hits=0 complete=1, and the
// agent ignored next=--regex= and re-ran its native Grep. GREP-NEARMISS (tmp/orch-1227/grepnear: 36 zero-hit greps of 206,
// 23 of them regex-shaped) widened it: a LITERAL pattern whose literal scan found NOTHING — no indexed hit, no unindexed hit,
// nothing held back by a span tier, no and/not terms, every indexed file read whole — answers with another reading of it,
// and says so in literal_hits=:
//   any regex-shaped piece (grepPatternMeta: `\(`, `.*`, `a\|b`, `^(`, `[Tt]`, not only a bare |) → its regex reading
//   (grepMetaRegex, the same regex next= names), served whatever it finds: a second zero then says both readings are empty;
//   otherwise → the respelled reading (grepRespellRegex), served only when it finds something.
// A pattern the literal reading matched, or one with no reading the parser accepts, is answered exactly as before. complete=
// stays honest: another reading never claims it (emitGrepAnswer's scanExhaustive).
int emitGrepReport( const MainDispatch& d )
{
    const rw::Config& cfg = d.cfg;
    if( cfg.grepRegex )
    {
        return emitGrepAnswer( d, cfg, d.grepPhases, GrepZeroReading::None );
    }
    GrepScanPhases        localPhases;
    const GrepScanPhases* literal = ( d.grepPhases != nullptr && d.grepPhases->valid ) ? d.grepPhases : nullptr;
    if( literal == nullptr )
    {
        localPhases = collectGrepScanPhases( cfg, d.ing );
        literal     = &localPhases;
    }
    // the zero must be a TOTAL over what the scan listed: a literal scan that skipped an unreadable indexed file, degraded, or left
    // an oversize file unread (found.cleanScan(), aux.readEveryListed()) keeps its own answer, which discloses that shortfall.
    // GREP-NEARMISS: the unindexed candidate cap alone no longer blocks the other reading. Every repo past 500 unsupported-ext
    // files sets it (R1: zulip, transmission ×2, the three largest), so the zero-hit fallback never fired where it was needed
    // most; the other reading's own root carries the same unindexed_candidates_capped= disclosure.
    const bool literalZero = literal->found.raw.empty() && literal->aux.hits.empty() && literal->terms.empty() && literal->found.cleanScan()
                          && literal->aux.readEveryListed() && literal->tier.suppressedComment == 0 && literal->tier.suppressedString == 0;
    if( !literalZero )
    {
        return emitGrepAnswer( d, cfg, literal, GrepZeroReading::None );
    }
    if( rw::grepPatternMeta( cfg.grep ).empty() )
    {
        const std::optional<GrepRespelled> respelled = findRespelledReading( cfg, d.ing );
        return respelled ? emitGrepOtherReading( d, respelled->pattern, &respelled->phases, GrepZeroReading::Respelled )
                         : emitGrepAnswer( d, cfg, literal, GrepZeroReading::None );
    }
    const std::string regexPattern = rw::grepMetaRegex( cfg.grep );
    return regexPattern.empty() ? emitGrepAnswer( d, cfg, literal, GrepZeroReading::None )
                                : emitGrepOtherReading( d, regexPattern, nullptr, GrepZeroReading::Regex );
}

std::optional<int> runGrep( const MainDispatch& d )
{
    if( d.cfg.grep.empty() )
    {
        return std::nullopt; // not this verb — fall through the dispatch chain
    }
    return emitGrepReport( d );   // body: emitGrepReport() above
}

}   // namespace — verbs_grep.h section of main.cpp
