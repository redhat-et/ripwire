#pragma once
#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_parsepool.h is a SECTION of src/ingest.cpp's translation unit - include it only from ingest.cpp (see the ingest-family split note there)"
#endif

#include "clones.h"     // cloneBodyKey — CLONES-PERSIST: the per-def clone key the cache carries
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include "infra/tschildren.h" // ChildCursor — the RAII owner of a tree-sitter cursor
#include "poolworkers.h" // rw::choosePoolWorkers — ONE statement of a pool's worker count: its knob, its work, its ceiling, its memory
#include "memstats.h" // M0 MEM-STATS: RIPWIRE_STATS footprint readings at the pool join and after the cache write

#include <charconv>   // std::from_chars — the RIPWIRE_TEST_QUERY_DEPTH_LIMIT seam

// ingest_parsepool.h — the parallel parse pool, moved VERBATIM out of ingest() in the 2026-08-30
// decomposition: the per-thread raw-fact accumulators (one RawFacts each), the cold-path reserve
// calibration, the lock-free work-stealing worker (cache-hit reuse, hostile-input guards, the
// pending-parsed-tree queue that overlaps parsing with the async query compile), the single
// install/gate-open moment, the deterministic per-thread merge, and the dirty-gated saveCache.
// runParsePool is the phase contract ingest() calls; ParsePoolShared is the one named view of the
// state a worker touches. Same contract as every ingest_*.h: reopens `namespace rw` and the unnamed
// namespace inside it — one TU, one unnamed namespace, internal linkage unchanged, zero new API
// surface — under the RIPWIRE_INGEST_TU guard.

namespace rw
{

// QD-CONSTRUCTS-AT-INGEST (defined in the ingest_astquery.h section, below): one file's --quality-delta construct hits,
// from the tree the worker just built.
void collectConstructHits( const LangEntry& le, std::uint32_t fileId, std::string_view bytes, TSNode root, TSQueryCursor* cur,
                           std::vector<ConstructHit>& out );

// Per-worker capacity floor for the COLD parse pool, sized from the crawl's parseable byte count.
//
// WHY THIS EXISTS. The warm reserve sums cached FileFacts, so it only runs when a cache is loaded; a cold
// run reserved nothing and every accumulator doubled up from zero — ~500 whole-vector reallocations per
// run, on the one path where all workers hammer the allocator at once.
//
// WHAT IT IS WORTH, MEASURED, so nobody re-litigates it from the plausible-sounding story. Against pristine
// HEAD on three cold corpora (this repo at ~1.1k files, plus a 2.4k-file and a 0.7k-file ObjC++/C++ tree),
// --no-cache on both sides, 9 reps: heap allocations about -505 / -465 / -420, which is only -0.29% /
// -0.06% / -0.12% of each run's total. Peak live bytes is a WASH — repeat measurements of the very same
// binaries move it between -0.6 and +2.0 MB, i.e. the sign is not stable, so the "stranded buffers" story
// does not survive contact with an allocator that reuses them. Parse-pool wall clock is a NULL RESULT: two
// independent 15-pair interleaved runs disagreed in SIGN on two of the three corpora, so machine drift
// exceeds the effect. This removes real work; it does not make the tool measurably faster, and it does not
// measurably shrink it either. Not a speedup — do not cite it as one.
//
// BYTES, NOT FILE COUNT, IS THE PREDICTOR. Over ten corpora spanning C/C++, ObjC++, Rust, Swift, Python/TS
// and generated C, refs-per-FILE spans 190x (10.6 … 2017.6) while refs-per-BYTE spans 11x; binds-per-file
// spans 1325x against 432x per byte. A file count cannot size the two families that hold the memory. Each
// divisor is the bytes-per-element of roughly the LEAST dense corpus measured, so the estimate is a floor,
// not a forecast, and lands under the real total nearly everywhere.
//
// WHY THE CAP, which is the part that is easy to get wrong. Allocations saved grow like log2( reserve )
// while the memory risked grows like the reserve itself, so the efficient point is small: measured, a
// 256-element cap keeps 84-94% of the allocations an uncapped mean-sized reserve saves, bounded by
// 256 * ( 168 + 144 + 32 + 72 ) B * nthreads ~= 1.9 MB in the worst case where every worker finishes under
// it. Reserving each worker the corpus MEAN is worse than it looks: work is uneven (the busiest worker
// holds 1.3-5.2x the mean, median ~1.9x), so a mean-sized reserve over-allocates the below-mean majority
// to suit one worker — that variant measured 1-2.5 MB of extra peak live bytes for ~60 more allocations.
//
// ROUNDED DOWN TO A POWER OF TWO. An empty vector grows 1, 2, 4, 8, … so its final capacity for n elements
// is exactly the next power of two; starting from 2^j the ladder is 2^j, 2^(j+1), … — a SUBSEQUENCE of the
// same powers. Seeding with a power of two therefore lands on the identical final capacity for any worker
// that reaches it, and can only remove growth steps. An arbitrary seed cannot say that: a vector reserved
// to R that needs R+1 doubles to 2R and can finish above where it would have landed alone.
//
// FFI and route accumulators get nothing on purpose: across the same ten corpora they total 0-363 entries
// and are non-empty on only 0-11 of 18 workers, so a reserve there would be pure waste.
struct ColdParseReserve
{
    std::size_t defs;
    std::size_t refs;
    std::size_t incs;
    std::size_t binds;
};

// fileLang and fileByteSize are the crawl's two parallel per-file arrays; a file counts toward the estimate
// only when it has a grammar, which is the same predicate the divisors were calibrated under. Keeping the
// predicate next to the constants is deliberate: change one and the other stops being calibrated.
inline ColdParseReserve coldParseReserve( std::span<const LangEntry* const> fileLang,
                                          std::span<const std::uintmax_t> fileByteSize,
                                          unsigned nthreads ) noexcept
{
    ASSUME( nthreads >= 1 );   // caller derives it from min( hardware_concurrency, nfiles ) with nfiles >= 1
    ASSUME( fileLang.size() == fileByteSize.size() );

    std::size_t parseableBytes = 0;
    for( std::size_t fileId = 0; fileId < fileLang.size(); ++fileId )
    {
        const LangEntry* le = fileLang[ fileId ];
        if( le != nullptr && le->grammar != nullptr )
        {
            parseableBytes += static_cast<std::size_t>( fileByteSize[ fileId ] );
        }
    }

    // bytes per element, calibrated 2026-08-10 against the ten-corpus census described above
    constexpr std::size_t kBytesPerDef  =  2400;
    constexpr std::size_t kBytesPerRef  =   800;
    constexpr std::size_t kBytesPerInc  = 20000;
    constexpr std::size_t kBytesPerBind =  4000;
    constexpr std::size_t kCapPerThread =   256;

    // Integer division throughout: no float, and no overflow — parseableBytes is a byte count, every divisor
    // is a nonzero constant, and nthreads is at least 1. An all-documentation tree yields 0 for every family,
    // and reserve( 0 ) is a no-op.
    const auto perThread = [ parseableBytes, nthreads, cap = kCapPerThread ]( std::size_t bytesPerElem ) noexcept
    {
        return std::min( std::bit_floor( parseableBytes / bytesPerElem / nthreads ), cap );
    };

    const ColdParseReserve r{ perThread( kBytesPerDef ), perThread( kBytesPerRef ),
                              perThread( kBytesPerInc ), perThread( kBytesPerBind ) };

    // The two properties the whole argument above rests on: every value is a power of two (so the doubling
    // ladder is unchanged) and none exceeds the cap (so the waste stays bounded).
    ASSUME( r.defs  <= kCapPerThread && ( r.defs  == 0 || std::has_single_bit( r.defs  ) ) );
    ASSUME( r.refs  <= kCapPerThread && ( r.refs  == 0 || std::has_single_bit( r.refs  ) ) );
    ASSUME( r.incs  <= kCapPerThread && ( r.incs  == 0 || std::has_single_bit( r.incs  ) ) );
    ASSUME( r.binds <= kCapPerThread && ( r.binds == 0 || std::has_single_bit( r.binds ) ) );
    return r;
}

namespace
{

// One thread's (and, merged, the whole pool's) raw extraction output — the seven fact families the
// model-build tail consumes. Also the per-thread accumulator shape, so the merge is family-wise moves.
struct RawFacts
{
    std::vector<RawDef>       defs;
    std::vector<RawRef>       refs;
    std::vector<Include>      incs;
    std::vector<RawBind>      binds;       // P2-D Rule 2: local var→type bindings
    std::vector<BindingAlias> ffis;        // A4-R5: cross-language FFI binding declarations
    std::vector<RouteDef>     routeDefs;   // B6.3: HTTP server-side route registrations
    std::vector<RawRouteUse>  routeUses;   // B6.3: HTTP client-side calls (pre fromSymbol attribution)
    std::vector<ConstOpen>    constOpens;  // parser version 82: Ruby class/module opens (model.h ConstOpen)
    std::vector<ConstructHit> constructs;  // QD-CONSTRUCTS-AT-INGEST: --quality-delta construct hits (collectConstructHits)
    std::vector<PrunedLexStats> prunedLex; // MINIFIED-NEUTRAL: the dropped minified-line defs' corpus statistics, one row per file
};

// A parsed-but-unqueried file waiting for the tags-query gate: owns its bytes and its TSTree until
// the flush hands them to captureTagsFacts (move-only; the tree is freed on destruction if unflushed).
// It also owns the file's decided-dead byte ranges (#72 follow-up): those are walked ONCE, beside the
// side captures, and the tags pass that consumes them can run several files later — so they ride here
// rather than being re-derived at the flush, which would pay preprocdead.h's walk twice on every
// C-family file that owns an include guard (the shape whose cost audit P1-0 measured at 56.67% of busy
// leaf samples before the cursor fix).
struct PendingParsedFile
{
    std::uint32_t   fileId = 0;
    const LangEntry* le    = nullptr;
    std::string     bytes;
    TSTree*         tree   = nullptr;
    std::vector<PreprocDeadRange> ppDead;

    PendingParsedFile( std::uint32_t fileIdIn, const LangEntry* leIn, std::string&& bytesIn, TSTree* treeIn, std::vector<PreprocDeadRange>&& ppDeadIn )
        : fileId( fileIdIn ), le( leIn ), bytes( std::move( bytesIn ) ), tree( treeIn ), ppDead( std::move( ppDeadIn ) )
    {
    }
    PendingParsedFile( const PendingParsedFile& ) = delete;
    PendingParsedFile& operator=( const PendingParsedFile& ) = delete;
    PendingParsedFile( PendingParsedFile&& other ) noexcept
        : fileId( other.fileId ), le( other.le ), bytes( std::move( other.bytes ) ), tree( other.tree ), ppDead( std::move( other.ppDead ) )
    {
        other.tree = nullptr;
    }
    PendingParsedFile& operator=( PendingParsedFile&& other ) noexcept
    {
        if( this != &other )
        {
            if( tree != nullptr )
            {
                ts_tree_delete( tree );
            }
            fileId = other.fileId;
            le     = other.le;
            bytes  = std::move( other.bytes );
            tree   = other.tree;
            ppDead = std::move( other.ppDead );
            other.tree = nullptr;
        }
        return *this;
    }
    ~PendingParsedFile()
    {
        if( tree != nullptr )
        {
            ts_tree_delete( tree );
        }
    }
};

// an unchanged file's cached facts, re-labelled with today's fileId and appended to the worker's
// accumulators — the warm path's whole per-file cost (health is a cached FACT, not a re-derivation).
// P1-11 (2026-09-10 full audit) — THE WARM-PATH GROWTH OBSERVABLE. §4e of that audit read ~30% of a warm
// llvm `--grep` as un-reserved vector growth on the cache path (RawRef/RawDef/RawBind push_back 21.7% of
// busy + 8.4% memmove). Two of the three suspects were already exact — loadCache reserves each per-file
// family from the record's own count, and mergeThreadFacts reserves each family's exact total — so the
// only accumulator that could still reallocate is THIS one, the per-thread warm-hit accumulator. Counting
// is what settles it: `growths` is incremented once per family per file when the append is about to cross
// capacity, and runParsePool publishes the total as `warm_growths=` on the RIPWIRE_CACHE_STATS line. That
// makes "the warm path does not reallocate" an executable fact instead of a profile reading — the same
// posture `reparsed=`/`cached_records=` already take for their claims. One capacity() compare per family
// per file; nothing in the per-element loops changes.
// One family of a cache hit: re-stamp today's fileId on every row and move it into the worker's accumulator.
template <typename Row>
inline void appendRelabelled( std::vector<Row>& rows, std::uint32_t fileId, std::vector<Row>& dst )
{
    for( Row& row : rows )
    {
        row.fileId = fileId;
        dst.push_back( std::move( row ) );
    }
}

inline std::size_t appendCacheHitFacts( FileFacts& hit, std::uint32_t fileId, IngestFileScan& scan, RawFacts& out )
{
    const auto willGrow = []( const auto& dst, std::size_t need ) noexcept
    {
        return std::size_t( need > dst.capacity() - dst.size() );
    };
    const std::size_t growths = willGrow( out.defs, hit.defs.size() )
                              + willGrow( out.refs, hit.refs.size() )
                              + willGrow( out.incs, hit.incs.size() )
                              + willGrow( out.binds, hit.binds.size() )
                              + willGrow( out.ffis, hit.ffis.size() )
                              + willGrow( out.routeDefs, hit.routeDefs.size() )
                              + willGrow( out.routeUses, hit.routeUses.size() )
                              + willGrow( out.constOpens, hit.constOpens.size() )
                              + willGrow( out.constructs, hit.constructs.size() );

    scan.health[ fileId ]          = hit.health;   // §L1
    scan.constructsKnown[ fileId ] = hit.constructsAbsent ? 0 : 1;   // QD-CONSTRUCTS-AT-INGEST: the record says whether it has them
    appendRelabelled( hit.defs, fileId, out.defs );
    appendRelabelled( hit.refs, fileId, out.refs );
    appendRelabelled( hit.incs, fileId, out.incs );
    appendRelabelled( hit.binds, fileId, out.binds );
    appendRelabelled( hit.ffis, fileId, out.ffis );
    appendRelabelled( hit.routeDefs, fileId, out.routeDefs );     // B6.3
    appendRelabelled( hit.routeUses, fileId, out.routeUses );     // B6.3
    appendRelabelled( hit.constOpens, fileId, out.constOpens );   // parser version 82
    appendRelabelled( hit.constructs, fileId, out.constructs );   // QD-CONSTRUCTS-AT-INGEST
    appendRelabelled( hit.prunedLex, fileId, out.prunedLex );     // MINIFIED-NEUTRAL
    return growths;
}

// P1-11 — the warm accumulators' EXACT sizing material: every cache hit's per-family fact count, summed.
// Four of these (defs/refs/incs/binds) were already summed inline in runParsePool; the other four were not,
// so ffis/routeDefs/routeUses/constOpens doubled up from zero on every warm run. The cold path skips those
// four ON PURPOSE (coldParseReserve's closing note: it has only a bytes-based ESTIMATE, and estimating a
// family that is empty on most workers is pure waste) — but this path is not estimating. The cached
// FileFacts carry the exact counts, summing them is one more add in a loop that already runs, and
// reserve( 0 ) is a no-op, so an empty family costs nothing and a non-empty one stops reallocating.
struct WarmHitTotals
{
    std::size_t defs = 0, refs = 0, incs = 0, binds = 0;
    std::size_t ffis = 0, routeDefs = 0, routeUses = 0, constOpens = 0, constructs = 0;
};

// One pass over the fileId space: fill `candidates` (a record head present in the blob, hash not yet compared) and `hits`
// (hash-verified), and total the hits' eight families on the way through. WARM-DIRECT: the totals come from the v49 head
// counts, so the reserve stays exact although no record body has been decoded yet.
inline WarmHitTotals markCacheHits( const CacheRecords& cache, const IngestFileScan& scan,
                                    std::vector<const CachedRecordHead*>& candidates, std::vector<const CachedRecordHead*>& hits )
{
    ASSUME_NO_ALIAS( candidates, hits );
    WarmHitTotals tot;
    for( std::size_t fileId = 0; fileId < candidates.size(); ++fileId )
    {
        const CachedRecordHead* head = cache.headOf( fileId );
        if( head == nullptr )
        {
            continue;
        }
        candidates[ fileId ] = head;
        if( head->hash != scan.hash[ fileId ] )
        {
            continue;
        }
        hits[ fileId ]   = head;
        tot.defs        += head->counts.defs;
        tot.refs        += head->counts.refs;
        tot.incs        += head->counts.incs;
        tot.binds       += head->counts.binds;
        tot.ffis        += head->counts.ffis;
        tot.routeDefs   += head->counts.routeDefs;
        tot.routeUses   += head->counts.routeUses;
        tot.constOpens  += head->counts.constOpens;
        tot.constructs  += head->counts.constructs;
    }
    return tot;
}

// Each worker gets its 1/nthreads share of every family. Exact when the pool runs one thread; on more, a
// worker that draws more than its share off the lock-free queue still reallocates, which is what
// `warm_growths=` on the RIPWIRE_CACHE_STATS line measures (golang/go, 11,003 files warm on 18 threads:
// 29-36 across 8 families x 18 workers). Ceiling division, so a family with fewer entries than threads
// still gets 1 apiece rather than 0.
inline void reserveWarmFamilies( std::vector<RawFacts>& tFacts, const WarmHitTotals& tot, unsigned nthreads )
{
    const auto share = [ nthreads ]( std::size_t total ) noexcept
    {
        return ( total + std::size_t( nthreads ) - 1 ) / std::size_t( nthreads );
    };
    for( RawFacts& tf : tFacts )
    {
        tf.defs.reserve( share( tot.defs ) );
        tf.refs.reserve( share( tot.refs ) );
        tf.incs.reserve( share( tot.incs ) );
        tf.binds.reserve( share( tot.binds ) );
        tf.ffis.reserve( share( tot.ffis ) );
        tf.routeDefs.reserve( share( tot.routeDefs ) );
        tf.routeUses.reserve( share( tot.routeUses ) );
        tf.constOpens.reserve( share( tot.constOpens ) );
        tf.constructs.reserve( share( tot.constructs ) );
    }
}

// Everything one parse worker touches, by reference, under one name — the worker function's whole
// contract. Lifetimes: all referents live in runParsePool's frame, which joins the pool before returning.
struct ParsePoolShared
{
    const std::vector<std::string>&  files;                 // the fileId space (result.files)
    const CacheRecords&              cache;                 // the warm plan: per-fileId record heads + the open blob
    IngestFileScan&                  scan;                  // lang/hash/stat/health per fileId
    QueryPrewarm&                    prewarm;               // .ready gates compiledQueryCache() reads
    const QueryReadyGate&            gate;                  // the cv wait bundle over prewarm's members
    const std::vector<const CachedRecordHead*>& cacheCandidateFacts;   // record head present in the blob (hash not yet compared)
    const std::vector<const CachedRecordHead*>& cacheHitFacts;         // hash-verified hits (prewarm-confirmed)
    std::vector<std::uint8_t>&       lateMiss;              // 1 ⇒ this hit's record failed in the worker; parsed after the join
    std::vector<RawFacts>&           tFacts;                // per-thread accumulators, slot t owned by worker t
    const std::vector<std::size_t>&  parseOrder;            // optional work order (empty ⇒ natural order)
    std::atomic<std::size_t>&        nextFile;              // lock-free work queue cursor
    std::atomic<bool>&               dirty;                 // any file re-parsed ⇒ cache must be re-saved
    std::atomic<std::size_t>&        reparsedCount;         // A1 drift observable
    std::atomic<std::size_t>&        warmGrowths;           // P1-11: warm-hit accumulator reallocations (RIPWIRE_CACHE_STATS)
    std::atomic<std::size_t>&        cudaHeaderReroutes;    // G2: parsed C++-spelled headers rerouteByContent sent to tree_sitter_cuda (RIPWIRE_STATS)
    std::size_t                      nfiles;
    bool                             needsCacheHash;
    bool                             captureValueUses;      // the RICH extraction: value-use rows + subtoken stats (every blob-writing run, ONE-PARSE)
    memguard::Watch*                 memWatch;              // #350: null = unguarded; else checked before each claim
};

// WARM-REWRITE: true when the blob's record for a file is exactly the record saveCache would write for it now —
// `expect` carries that record's key (hash, stat triple, health) and no facts, so the record must hold none in any
// of the eight families (WARM-DIRECT: the v49 head counts say so without decoding the body).
inline bool blobHoldsFactlessRecord( const CachedRecordHead* rec, const CachedRecordHead& expect ) noexcept
{
    return rec != nullptr && rec->hash == expect.hash && rec->sizeBytes == expect.sizeBytes && rec->mtimeNs == expect.mtimeNs
        && rec->ctimeNs == expect.ctimeNs && rec->health == expect.health && rec->counts.none() && !rec->constructsAbsent;
}

// A cache miss is about to change the blob: mark it dirty and count the file as drift (RIPWIRE_CACHE_STATS reparsed=).
inline void markMissDirty( ParsePoolShared& sh ) noexcept
{
    sh.dirty.store( true, std::memory_order_relaxed );
    sh.reparsedCount.fetch_add( 1, std::memory_order_relaxed );   // A1: drift-proportional observable
}

// WARM-REWRITE (reports/graph-efficiency-ideas.md #5): a cache miss that ends BEFORE the parse — unreadable,
// binary-sniffed, or nest-refused — extracts no facts, so the record saveCache writes for it is its hash, stat
// triple and health alone, and a refused file's hash and stat are forgotten to UNKNOWN (0, -1, -1, -1:
// forgetNestRefusalsForCache), which is what makes every warm run re-read and re-refuse it. When the blob already
// holds exactly that record, re-serializing the whole blob changes nothing: envoy rewrote its 146 MB cache on
// every warm run (a full re-serialize and write of the cache) for one refused deep_recursion.json. So such a miss dirties the
// blob only when the record differs: a path the blob lacks, a file that just became refused or binary, a record
// that held facts, a hash or stat that moved. A file that stops being refused reaches the parse, which dirties.
inline void noteFactlessMiss( ParsePoolShared& sh, std::size_t fileId, bool nestRefused ) noexcept
{
    const IngestFileScan& scan = sh.scan;
    CachedRecordHead      expect;
    expect.health = scan.health[ fileId ];
    if( !nestRefused )   // a refused file keeps the default UNKNOWN key (0, -1, -1, -1), as forgetNestRefusalsForCache writes it
    {
        expect.hash      = scan.hash[ fileId ];
        expect.sizeBytes = scan.statSize[ fileId ];
        expect.mtimeNs   = scan.statMtime[ fileId ];
        expect.ctimeNs   = scan.statCtime[ fileId ];
    }
    const bool same = blobHoldsFactlessRecord( sh.cacheCandidateFacts[ fileId ], expect );
    if( !same )
    {
        markMissDirty( sh );
    }
}

// One worker's cache-record scratch, reused across its hits.
struct RecordScratch
{
    std::string                bytes;   // one cache record's bytes
    std::vector<std::uint64_t> dict;    //   its subtoken dictionary (rich only)
    FileFacts                  facts;   //   its decoded facts; moved into the worker's arrays, capacity kept for the next hit
};

// CacheRecords::decode, with a throw (bad_alloc on the record buffer or a fact array) reported as the failure it is: the
// caller then schedules the file as a late miss and reparses it after the join, instead of the worker's catch-all
// marking it extract-partial with its facts missing.
inline bool decodeCachedRecordNoThrow( const CacheRecords& cache, std::size_t fileId, const std::string& path, RecordScratch& rec )
{
    try
    {
        return cache.decode( fileId, path, rec.bytes, rec.dict, rec.facts );
    }
    catch( ... )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "the affected files are reparsed from source: the answer is byte-identical, only slower",
                  "ingest: cache record decode threw — that file is reparsed" );
        return false;
    }
}

// one worker's whole life: grab files off the shared cursor, reuse cache hits, parse+capture misses,
// queueing parsed trees while the tags queries still compile. Body moved verbatim from the lambda in
// ingest() (accumulators renamed tDefs[t]→out.defs etc., shared state reached through `sh`).
// CLONES-PERSIST: a new def's clone key, from the span assignSymbols will give its Symbol (ingest_model.h: sigEndByte =
// bodyByte > startByte ? bodyByte : endByte) — so it hashes exactly the [sigEndByte, endByte) findClones compares.
// kCloneKeyNone for a def findClones never compares (not a Function/Method, or no body region).
inline std::uint64_t rawDefCloneKey( const std::string& fileBytes, const RawDef& d )
{
    const std::uint32_t sigEnd = d.bodyByte > d.startByte ? d.bodyByte : d.endByte;
    if( ( ( kCloneKeyKindBits >> unsigned( d.kind ) ) & 1u ) == 0 || d.endByte <= sigEnd )
    {
        return kCloneKeyNone;
    }
    return cloneBodyKey( fileBytes, sigEnd, d.endByte, d.lang );
}

// QD-CONSTRUCTS-AT-INGEST (lazy): a cache hit whose record was written by an ingest that ran no construct pass, in an
// ingest that wants the hits. Its facts came from the record; only the hits are missing, so the file is parsed for them
// alone — the tree the cold worker builds before its first use (the .h -> ObjC switch, the .astro frontmatter
// restriction), with no extraction — and the blob is marked dirty so the record is rewritten with them. A file that can
// no longer be read keeps "absent": the ingest then claims no hits, and --quality-delta re-parses (lintrules.h). A hit
// is never a nest-refused file (a refusal is written with an UNKNOWN hash, which never hits), so no refusal check here.
// The worker's view of the file a cache hit is for: its id, path, language entry, and whether `bytes` already holds it.
struct HitFile
{
    std::size_t        fileId;
    const std::string& path;
    const LangEntry*   le;
    bool               bytesLoaded;
};

inline void fillAbsentConstructHits( ParsePoolShared& sh, const HitFile& file, std::string& bytes, TSParser* parser, TSQueryCursor* constructCursor,
                                     RawFacts& out )
{
    const std::size_t  fileId      = file.fileId;
    const std::string& path        = file.path;
    const LangEntry*   le          = file.le;
    const bool         bytesLoaded = file.bytesLoaded;
    if( !bytesLoaded && ( !readFile( path, bytes ) || looksBinary( bytes ) ) )
    {
        return;
    }
    if( !bytesLoaded )
    {
        le = rerouteByContent( le, bytes );   // ObjC .h / CUDA C++-spelled header (ingest_crawl.h)
    }
    markMissDirty( sh );   // the record is rewritten with its hits (RIPWIRE_CACHE_STATS reparsed= counts this file)
    sh.scan.constructsKnown[ fileId ] = 1;
    if( !prepareParserFor( parser, *le ) )
    {
        return;   // the cold worker parses nothing here either: known, no hits
    }
    IncludedRangeGuard rangeGuard;
    if( restrictAstroToFrontmatter( parser, *le, bytes, rangeGuard ) != AstroFrontmatter::Ok )
    {
        return;   // the cold worker extracts nothing from such an .astro either: known, no hits
    }
    TreeGuard tree( underExtractScope<ExtractPhase::Parse>( le->lang, [ & ] { return parseTree( parser, bytes ); } ) );
    if( tree.get() != nullptr )
    {
        collectConstructHits( *le, static_cast<std::uint32_t>( fileId ), bytes, ts_tree_root_node( tree.get() ), constructCursor, out.constructs );
    }
}

// A decoded cache hit into the worker's arrays; a record without construct hits, in an ingest that wants them, is filled.
inline std::size_t takeCacheHit( ParsePoolShared& sh, FileFacts& hit, const HitFile& file, std::string& bytes, TSParser* parser,
                                 TSQueryCursor* constructCursor, RawFacts& out )
{
    const bool        hitsAbsent = hit.constructsAbsent;
    const std::size_t growths    = appendCacheHitFacts( hit, std::uint32_t( file.fileId ), sh.scan, out );
    if( hitsAbsent && sh.scan.wantConstructHits )
    {
        fillAbsentConstructHits( sh, file, bytes, parser, constructCursor, out );
    }
    return growths;
}

// The parse's construct pass, when this ingest wants it; otherwise the file's record is written "constructs absent".
inline void collectWantedConstructHits( IngestFileScan& scan, const LangEntry& le, std::size_t fileId, std::string_view bytes, TSNode root,
                                        TSQueryCursor* constructCursor, RawFacts& out )
{
    if( scan.wantConstructHits )
    {
        collectConstructHits( le, static_cast<std::uint32_t>( fileId ), bytes, root, constructCursor, out.constructs );
        // Test seam (test/qdconstructscheck.sh): a file holding this marker throws here, after its hits were collected, so the
        // worker's catch runs on a file whose construct pass began (FileExtractThrew then marks its hits unknown).
        static const char* const throwMarker = std::getenv( "RIPWIRE_TEST_EXTRACT_THROW" );
        if( throwMarker != nullptr && *throwMarker != '\0' && bytes.find( throwMarker ) != std::string_view::npos )
        {
            throw std::runtime_error( "RIPWIRE_TEST_EXTRACT_THROW" );
        }
    }
    else
    {
        scan.constructsKnown[ fileId ] = 0;
    }
}

// QD-CONSTRUCTS-AT-INGEST: the construct pass's own query cursor, released on every exit of the worker (ParserGuard's shape).
struct ConstructCursorGuard
{
    TSQueryCursor* c = ts_query_cursor_new();
    ConstructCursorGuard() = default;
    ConstructCursorGuard( const ConstructCursorGuard& )            = delete;
    ConstructCursorGuard& operator=( const ConstructCursorGuard& ) = delete;
    ~ConstructCursorGuard()
    {
        if( c )
        {
            ts_query_cursor_delete( c );
        }
    }
};

// #350: before a worker claims its next file. The previous file is done (every path through the worker's body ends its
// iteration), so it is reported first; then the stop flag is read BEFORE claiming, which is what keeps the finished set an
// unbroken prefix of the work order — a file once claimed is always completed. PARSE-POOL-MEM: once an explicit target's
// parse line is passed, worker 0 alone claims the rest; the worker that sees the crossing first says so at once, so a later
// stop or refusal cannot swallow the line (the overshoot line says it too, if the peak passes the target itself).
inline bool parseWorkerMayClaim( memguard::Watch& watch, bool reportFinished, unsigned t )
{
    if( reportFinished )
    {
        watch.parseFileDone();
        if( const std::uint64_t narrowedAt = watch.takeNarrowedNotice(); narrowedAt != 0 )
        {
            rw::emitTo( stderr, "ripwire: {}\n", memguard::narrowedLine( narrowedAt ) );
        }
    }
    return !watch.isStopped() && ( t == 0 || !watch.oneWorkerOnly() );
}

// MINIFIED-LEX (owner 12-07: "drop minified symbols but keep the file listed"; 12-08: "yes, switch it to per-line"). On a
// MINIFIED LINE (ingest_crawl.h minifiedLineSpans: long, packed code once its literals and comments are set aside) the nested
// defs that start there go — a top-level def (no other def and no function of the file encloses it) stays, so an exported name
// stays findable and its importers still resolve — with the references, binds and route uses on the line and the binds and
// route uses inside a dropped def, all before the defs' lex stats are built. Every other line of the file is indexed in full.
// vllm's swagger-ui-bundle.js nests ~6.8 K function scopes on one line: names like Mn/Re, ~46 K mostly name-only edges, and
// ~450 MiB of nested subtoken rows that cost the cold peak and the blob. The file stays crawled, hashed, listed (--skipped
// why=minified-suspect) and searchable by --grep. Also counted for RIPWIRE_STATS (`[mem] minified`).
struct MinifiedPruneTotals
{
    std::atomic<std::size_t> files{ 0 }, defsDropped{ 0 }, refsDropped{ 0 }, bindsDropped{ 0 };
};
inline MinifiedPruneTotals& minifiedPruneTotals() noexcept
{
    static MinifiedPruneTotals totals;
    return totals;
}

// The spans of the file's OUTERMOST function-boundary nodes (ingest_metrics.h isFunctionBoundaryKind: a function, method, lambda,
// arrow, closure), ascending; the walk does not descend into one. A webpack bundle wraps its modules in anonymous arrows that
// are no def of their own, so "no def encloses it" alone would keep every module-level function of the bundle as top-level.
inline std::vector<std::pair<std::uint32_t, std::uint32_t>> outermostFunctionSpans( TSNode root )
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> spans;
    if( ts_node_is_null( root ) )
    {
        return spans;
    }
    ChildCursor   owner( root );   // RAII: the cursor is freed on every exit, a throwing visit included
    TSTreeCursor& cursor = owner.cur;
    bool          descend = true;
    for( ;; )
    {
        if( descend && ts_tree_cursor_goto_first_child( &cursor ) )
        {
            const TSNode n = ts_tree_cursor_current_node( &cursor );
            descend = !isFunctionBoundaryKind( ts_node_type( n ) );
            if( !descend )
            {
                spans.emplace_back( ts_node_start_byte( n ), ts_node_end_byte( n ) );
            }
            continue;
        }
        while( !ts_tree_cursor_goto_next_sibling( &cursor ) )
        {
            if( !ts_tree_cursor_goto_parent( &cursor ) )
            {
                return spans;
            }
        }
        const TSNode n = ts_tree_cursor_current_node( &cursor );
        descend = !isFunctionBoundaryKind( ts_node_type( n ) );
        if( !descend )
        {
            spans.emplace_back( ts_node_start_byte( n ), ts_node_end_byte( n ) );
        }
    }
}

// the last of the ascending byte spans that starts at or before `byte` (nullptr: none does)
inline const std::pair<std::uint32_t, std::uint32_t>* spanStartingAtOrBefore( const std::vector<std::pair<std::uint32_t, std::uint32_t>>& spans,
                                                                              std::uint32_t byte )
{
    const auto after = rw::sortutil::upperBound( spans.begin(), spans.end(), byte, std::less<>{},
                                                 []( const std::pair<std::uint32_t, std::uint32_t>& span ) { return span.first; } );
    return after == spans.begin() ? nullptr : &*( after - 1 );
}

// One flag per def of the file (index - firstNewDefIndex), 1 = NESTED: inside another def of the file, or strictly inside a
// function-boundary node (a def that IS the function node, or that wraps it as `export function f` / `const f = () => …` does,
// is not inside it). One node captured twice (identical spans) keeps both.
inline std::vector<std::uint8_t> nestedDefFlags( const RawFacts& out, std::size_t firstNewDefIndex, TSNode root )
{
    // the file's defs by (start ascending, end descending): an enclosing def comes before everything it holds
    std::vector<std::size_t> order;
    for( std::size_t defIndex = firstNewDefIndex; defIndex < out.defs.size(); ++defIndex )
    {
        order.push_back( defIndex );
    }
    std::sort( order.begin(), order.end(), [ & ]( std::size_t a, std::size_t b )
    {
        const RawDef& da = out.defs[a];
        const RawDef& db = out.defs[b];
        return da.startByte != db.startByte ? da.startByte < db.startByte : ( da.endByte != db.endByte ? da.endByte > db.endByte : a < b );
    } );
    const std::vector<std::pair<std::uint32_t, std::uint32_t>> fnSpans = outermostFunctionSpans( root );
    const auto insideFunction = [ & ]( const RawDef& d )
    {
        const auto* span = spanStartingAtOrBefore( fnSpans, d.startByte );
        return span != nullptr && d.startByte < span->second && d.endByte <= span->second
            && !( d.startByte == span->first && d.endByte == span->second );
    };
    std::vector<std::uint8_t> nested( out.defs.size() - firstNewDefIndex, 0 );
    std::uint32_t outerStart = 0, outerEnd = 0;
    bool          haveOuter  = false;
    for( const std::size_t defIndex : order )
    {
        const RawDef& d           = out.defs[defIndex];
        const bool    sameSpan    = haveOuter && d.startByte == outerStart && d.endByte == outerEnd;
        const bool    insideOuter = haveOuter && d.startByte >= outerStart && d.endByte <= outerEnd && !sameSpan;
        if( insideOuter || insideFunction( d ) )
        {
            nested[ defIndex - firstNewDefIndex ] = 1;
            continue;
        }
        outerStart = d.startByte;
        outerEnd   = d.endByte;
        haveOuter  = true;
    }
    return nested;
}

// the flagged defs' byte spans, merged, ascending
inline std::vector<std::pair<std::uint32_t, std::uint32_t>> flaggedDefSpans( const std::vector<RawDef>& defs, std::size_t firstNewDefIndex,
                                                                             const std::vector<std::uint8_t>& flags )
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> spans;
    for( std::size_t defIndex = firstNewDefIndex; defIndex < defs.size(); ++defIndex )
    {
        if( flags[ defIndex - firstNewDefIndex ] != 0 )
        {
            spans.emplace_back( defs[defIndex].startByte, defs[defIndex].endByte );
        }
    }
    std::sort( spans.begin(), spans.end() );
    std::vector<std::pair<std::uint32_t, std::uint32_t>> merged;
    for( const auto& [spanStart, spanEnd] : spans )
    {
        if( !merged.empty() && spanStart <= merged.back().second )
        {
            merged.back().second = std::max( merged.back().second, spanEnd );
        }
        else
        {
            merged.emplace_back( spanStart, spanEnd );
        }
    }
    return merged;
}

// erase the flagged defs (from firstNewDefIndex on), keeping the rest in order; returns how many went
inline std::size_t eraseFlaggedDefs( std::vector<RawDef>& defs, std::size_t firstNewDefIndex, const std::vector<std::uint8_t>& flags )
{
    std::size_t keptDefs = firstNewDefIndex;
    for( std::size_t defIndex = firstNewDefIndex; defIndex < defs.size(); ++defIndex )
    {
        if( flags[ defIndex - firstNewDefIndex ] != 0 )
        {
            continue;
        }
        if( keptDefs != defIndex )
        {
            defs[keptDefs] = std::move( defs[defIndex] );
        }
        ++keptDefs;
    }
    const std::size_t dropped = defs.size() - keptDefs;
    defs.resize( keptDefs );
    return dropped;
}

// THE TEST SEAM: RIPWIRE_TEST_MINIFIED_DROPS (any non-empty value) prints one `[minified-drop] path:line name` stderr line per
// def the per-line rule drops, so test/minifiedlexpeakcheck.sh arm RECALL can list them over real repos; the value `keep` lists
// them and drops nothing, the no-minified-rule parse arm D compares a blob against.
enum class MinifiedDropSeam : std::uint8_t { Off, List, ListAndKeep };
inline MinifiedDropSeam minifiedDropSeam() noexcept
{
    static const MinifiedDropSeam seam = []
    {
        const char* const value = std::getenv( "RIPWIRE_TEST_MINIFIED_DROPS" );
        if( value == nullptr || *value == '\0' )
        {
            return MinifiedDropSeam::Off;
        }
        return std::string_view( value ) == "keep" ? MinifiedDropSeam::ListAndKeep : MinifiedDropSeam::List;
    }();
    return seam;
}

// THE TEST SEAM: RIPWIRE_TEST_QUERY_DEPTH_LIMIT=N (a decimal uint32) replaces kQueryEngineMaxStartDepth (ingest.h) as the
// depth past which a tree is disclosed extract-partial. With tree_sitter/002 vendored the real bound is UINT32_MAX and the
// fallback never fires, so vendorpatchcheck arm N sets a small N to keep the disclosure path (treeDeeperThan's walk, the
// shortfall, the --skipped row) exercised in CI. Unset, empty or unparsable = the real bound (unparsable fails a VALIDATE). A cache written under the
// seam never holds a disclosed file whole, but one written without it is served warm: the arm uses its own RIPWIRE_HOME.
inline std::uint32_t queryDepthLimit() noexcept
{
    static const std::uint32_t limit = []
    {
        const char* const value = std::getenv( "RIPWIRE_TEST_QUERY_DEPTH_LIMIT" );
        std::uint32_t     parsed = 0;
        if( value == nullptr || *value == '\0' )
        {
            return kQueryEngineMaxStartDepth;
        }
        const std::string_view text( value );
        const auto [ end, ec ] = std::from_chars( text.data(), text.data() + text.size(), parsed );
        return VALIDATE( ec == std::errc{} && end == text.data() + text.size(), "RIPWIRE_TEST_QUERY_DEPTH_LIMIT is a decimal uint32" ) ? parsed : kQueryEngineMaxStartDepth;
    }();
    return limit;
}

inline bool insideSpans( const ByteSpans& spans, std::uint32_t byte )
{
    const auto* span = spanStartingAtOrBefore( spans, byte );
    return span != nullptr && byte < span->second;
}

// One parsed file as the minified-line prune sees it: its defs are out.defs[firstNewDefIndex..]; `path` names it for the test seam alone.
struct MinifiedPruneFile
{
    std::uint32_t    fileId           = 0;
    std::size_t      firstNewDefIndex = 0;
    TSNode             root{};
    const std::string& bytes;
    std::string_view   path;
    DecoratorForm      form = DecoratorForm::None;   // #1031: the doc above a def's attribute lines is its doc
};

// MINIFIED-NEUTRAL (owner 12-08, option B): the flagged defs leave the index, but not --for's corpus statistics. Their count,
// summed length and per-subtoken document frequency ride the file as one PrunedLexStats row (model.h; lexindex.h
// FileDefLexStats::prunedStats), so BM25 ranks every kept unit exactly as it did with them indexed. Built here, while the
// file's bytes are in memory, before the defs go.
inline void notePrunedDefStats( RawFacts& out, const MinifiedPruneFile& file, const std::vector<std::uint8_t>& dropDef )
{
    std::vector<FileDefLexStats::PrunedDef> pruned;
    for( std::size_t defIndex = file.firstNewDefIndex; defIndex < out.defs.size(); ++defIndex )
    {
        if( dropDef[ defIndex - file.firstNewDefIndex ] != 0 )
        {
            const RawDef& d = out.defs[defIndex];
            pruned.push_back( { d.startByte, d.endByte, d.name } );
        }
    }
    if( pruned.empty() )
    {
        return;
    }
    FileDefLexStats                       walk;
    HashMap<std::uint64_t, std::uint32_t> scratch;
    walk.reset( file.bytes, file.form );
    PrunedLexStats stats = walk.prunedStats( file.bytes, pruned, scratch );
    stats.fileId         = file.fileId;
    out.prunedLex.push_back( std::move( stats ) );
}

// The file's facts on its minified lines (above): call only when its health holds some (hasMinifiedLines).
inline void pruneMinifiedLineFacts( RawFacts& out, const MinifiedPruneFile& file, const ByteSpans& minifiedLines )
{
    std::vector<std::uint8_t> dropDef = nestedDefFlags( out, file.firstNewDefIndex, file.root );
    for( std::size_t defIndex = file.firstNewDefIndex; defIndex < out.defs.size(); ++defIndex )
    {
        std::uint8_t& drop = dropDef[ defIndex - file.firstNewDefIndex ];
        drop = std::uint8_t( drop != 0 && insideSpans( minifiedLines, out.defs[defIndex].startByte ) );
        if( drop != 0 && minifiedDropSeam() != MinifiedDropSeam::Off )
        {
            rw::emitTo( stderr, "[minified-drop] {}:{} {}\n", file.path, out.defs[defIndex].line, out.defs[defIndex].name );
        }
    }
    if( minifiedDropSeam() == MinifiedDropSeam::ListAndKeep )
    {
        return;
    }
    notePrunedDefStats( out, file, dropDef );
    const std::uint32_t fileId  = file.fileId;
    const ByteSpans     dropped = flaggedDefSpans( out.defs, file.firstNewDefIndex, dropDef );
    const auto          deadAt  = [ & ]( std::uint32_t byte ) { return insideSpans( minifiedLines, byte ) || insideSpans( dropped, byte ); };
    const std::size_t defsDropped  = eraseFlaggedDefs( out.defs, file.firstNewDefIndex, dropDef );
    const std::size_t refsDropped  = std::erase_if( out.refs, [ & ]( const RawRef& r ) { return r.fileId == fileId && insideSpans( minifiedLines, r.startByte ); } );
    const std::size_t bindsDropped = std::erase_if( out.binds, [ & ]( const RawBind& b ) { return b.fileId == fileId && deadAt( b.startByte ); } );
    std::erase_if( out.routeUses, [ & ]( const RawRouteUse& u ) { return u.fileId == fileId && deadAt( u.startByte ); } );

    MinifiedPruneTotals& totals = minifiedPruneTotals();
    totals.files.fetch_add( 1, std::memory_order_relaxed );
    totals.defsDropped.fetch_add( defsDropped, std::memory_order_relaxed );
    totals.refsDropped.fetch_add( refsDropped, std::memory_order_relaxed );
    totals.bindsDropped.fetch_add( bindsDropped, std::memory_order_relaxed );
}

// the parse pool's one call: only a file whose health counted minified lines pays for finding them again
inline void pruneMinifiedLinesOf( RawFacts& out, const FileHealth& health, Lang lang, const MinifiedPruneFile& file )
{
    if( !hasMinifiedLines( health ) )
    {
        return;
    }
    MinifiedPruneFile inLang = file;
    inLang.form              = docAttributeForm( lang );
    pruneMinifiedLineFacts( out, inLang, minifiedLineSpans( file.root, file.bytes, lang ) );
}

inline void runParseWorker( ParsePoolShared& sh, unsigned t )
{
    IngestFileScan& scan = sh.scan;
    RawFacts&       out  = sh.tFacts[ t ];
    std::size_t     warmGrowths = 0;   // P1-11: thread-local, folded into sh.warmGrowths once at the end (never an atomic in the loop)
    std::size_t     cudaReroutes = 0;  // G2: thread-local, folded into sh.cudaHeaderReroutes once at the end

    // Neither allocation can come back null: tree-sitter's allocator aborts rather than return null (third_party/deps/tree_sitter/lib/src/alloc.c), and no ripwire code calls ts_set_allocator — so there is no degrade here to disclose.
    ParserGuard pg;
    ASSUME( pg.p != nullptr, "ts_parser_new: the default tree-sitter allocator aborts on failure" );
    TSQueryCursor* cursor = ts_query_cursor_new();
    ASSUME( cursor != nullptr, "ts_query_cursor_new: the default tree-sitter allocator aborts on failure" );
    // QD-CONSTRUCTS-AT-INGEST: its own cursor, never configured, like astQueryGrouped's — the tags cursor above carries
    // whatever the tags capture set on it.
    const ConstructCursorGuard constructCursorOwner;
    TSQueryCursor* const       constructCursor = constructCursorOwner.c;
    ASSUME( constructCursor != nullptr, "ts_query_cursor_new: the default tree-sitter allocator aborts on failure" );

    // B0.2: per-worker subtoken-stats builder — after a file's defs are extracted (and the file's
    // bytes are STILL in memory), tokenize each new def's doc/body spans ONCE into its persisted
    // stats (lexindex.h). Rich ingests only; a def's stats ride the RawDef through dedup/sort/cache
    // so alignment with the eventual Symbol is free. scratch is reused across defs (no rehash churn).
    HashMap<std::uint64_t, std::uint32_t> lexScratch;
    FileDefLexStats                       fileLex;   // MINIFIED-LEX: per-file token walk the defs' stats are summed from
    if( sh.captureValueUses )
    {
        lexScratch.reserve( 1024 );
    }
    MemberMacroReparse macroWork;                        // member-macro re-parse (src/macroreparse.h): per-worker scratch
    MacroArgScratch    macroArgWork;                     // RUST-MACRO-ARGS (ingest_rustmacroargs.h): per-worker fragment parser and scratch
    RecordScratch              record;                   // WARM-DIRECT: one cache record's bytes, dictionary and decoded facts, reused across hits
    macroWork.captureValueUses = sh.captureValueUses;
    // CLONES-PERSIST: every family keys each new Function/Method body for findClones (rawDefCloneKey) from
    // the same in-memory bytes, so the key rides the cache record and a warm clone pass reads no file to group.
    const auto finishNewDefs = [ & ]( std::vector<RawDef>& defs, std::size_t firstNewDefIndex, const std::string& fileBytes, Lang lang )
    {
        for( std::size_t defIndex = firstNewDefIndex; defIndex < defs.size(); ++defIndex )
        {
            RawDef& d  = defs[ defIndex ];
            d.cloneKey = rawDefCloneKey( fileBytes, d );
        }
        if( !sh.captureValueUses )
        {
            return;
        }
        if( firstNewDefIndex >= defs.size() )
        {
            return;
        }
        fileLex.reset( fileBytes, docAttributeForm( lang ) );   // MINIFIED-LEX: the file walked once, every def summed from it (lexindex.h FileDefLexStats)
        for( std::size_t defIndex = firstNewDefIndex; defIndex < defs.size(); ++defIndex )
        {
            fileLex.build( fileBytes, defs[ defIndex ].startByte, defs[ defIndex ].endByte, lexScratch, defs[ defIndex ].lex );
        }
        fileLex.trim();
    };

    constexpr std::size_t kMaxPendingParsedFiles = 4;
    constexpr std::size_t kMaxPendingParsedBytes = 8u * 1024u * 1024u;
    std::vector<PendingParsedFile> pendingParsed;
    pendingParsed.reserve( kMaxPendingParsedFiles );
    std::size_t pendingParsedBytes = 0;
    const auto flushPendingParsed = [ & ]()
    {
        if( pendingParsed.empty() )
        {
            return;
        }

        {
            PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: flush pending parsed tags" );
            waitForQueryPrewarm( &sh.gate );
            for( PendingParsedFile& pending : pendingParsed )
            {
                if( pending.le == nullptr || pending.tree == nullptr )
                {
                    continue;
                }
                const TSNode root = ts_tree_root_node( pending.tree );
                const std::size_t firstNewDefIndex = out.defs.size();
                ExtractShortfall  tagsShortfall;
                underExtractScope<ExtractPhase::TagsFacts>( pending.le->lang, [ & ]
                {
                    captureTagsFacts( cursor, *pending.le, pending.fileId, pending.bytes, root, out.defs, out.refs, out.binds, out.incs, pending.ppDead, tagsShortfall,
                                      TagsCapture::Full, cjsExportStem( pending.le->lang, sh.files[ pending.fileId ] ), &out.routeDefs );   // #448: the @route.def capture's sink
                    rereadMacroArguments( macroArgWork, cursor, { *pending.le, pending.fileId, pending.bytes, root, std::span<const RawDef>( out.defs ).subspan( firstNewDefIndex ) },
                                          { out.refs, out.defs }, tagsShortfall );
                } );
                notePartialExtract( scan, pending.fileId, tagsShortfall, pending.bytes.size() );
                pruneMinifiedLinesOf( out, scan.health[ pending.fileId ], pending.le->lang,
                                      { pending.fileId, firstNewDefIndex, root, pending.bytes, sh.files[ pending.fileId ] } );   // MINIFIED-LEX: before the defs' lex stats
                finishNewDefs( out.defs, firstNewDefIndex, pending.bytes, pending.le->lang );   // B0.2: bytes still in memory
                ts_tree_delete( pending.tree );
                pending.tree = nullptr;
            }
        }
        pendingParsed.clear();
        pendingParsedBytes = 0;
    };

    std::string bytes;
    bool        claimedAny = false;   // #350: the file this worker claimed last has finished by the loop's top
    for( ;; )   // lock-free work-stealing: grab the next file via the atomic counter (balances the big-file tail)
    {
        if( sh.prewarm.ready.load( std::memory_order_acquire ) && !pendingParsed.empty() )
        {
            flushPendingParsed();
        }

        // #350: the memory guard, before the claim (parseWorkerMayClaim says why there)
        if( sh.memWatch != nullptr && !parseWorkerMayClaim( *sh.memWatch, claimedAny, t ) )
        {
            break;
        }

        const std::size_t orderIndex = sh.nextFile.fetch_add( 1, std::memory_order_relaxed );
        if( orderIndex >= sh.nfiles )
        {
            break;
        }
        // #350, the parse seam (parse:N): the claim of work-order slot N and later is abandoned unparsed and trips the
        // stop, so exactly the first N files of the parse order are parsed (applyMemoryParseCut counts them the same way)
        if( sh.memWatch != nullptr && orderIndex >= sh.memWatch->seamParseCutoff() )
        {
            sh.memWatch->tripParseSeam();
            break;
        }
        claimedAny = true;
        const std::size_t fileId = sh.parseOrder.empty() ? orderIndex : sh.parseOrder[ orderIndex ];
        // per-file try/catch: a throw (bad_alloc, filesystem_error, …) escaping a
        // std::thread entry would std::terminate the whole process. Degrade per file,
        // honouring the "never throws" contract (the worse-than-v1 parallel hazard).
        try
        {
            const std::string& path = sh.files[ fileId ];

            const LangEntry* le = scan.lang[ fileId ];
            if( le == nullptr )
            {
                continue; // defensive (filtered in crawl)
            }

            // If the prewarm miss-detection pass already read+hashed this file, the hash
            // is already in scan.hash[fileId] — skip the re-read for the hash check.
            // We still need `bytes` for actual parsing, so the fast path (cache hit) avoids readFile entirely.
            std::uint64_t h = scan.hash[ fileId ];
            bool bytesLoaded = false;
            if( h == 0 )
            {
                // Not pre-hashed: read the file now (first time we see it in the pool)
                if( !readFile( path, bytes ) )
                {
                    continue;
                }
                {
                    const LangEntry* const crawled = le;
                    le = rerouteByContent( le, bytes );   // ObjC .h / CUDA C++-spelled header — the SAME reroute every grammar pick applies (ingest_crawl.h)
                    cudaReroutes += ( le != crawled && le->ext == ".cuh" ) ? 1 : 0;
                }
                if( sh.needsCacheHash )
                {
                    h = contentHash64( bytes );
                    scan.hash[ fileId ] = h;
                    // A4-P7: capture (size,mtime) at hash time so saveCache can persist a stat-gate
                    // record for this file (cold run / new file / prewarm-skipped path).
                    const StatInfo si = statSizeTimes( path );
                    scan.statSize[ fileId ]  = si.sizeBytes >= 0 ? si.sizeBytes : (long long)bytes.size();
                    scan.statMtime[ fileId ] = si.mtimeNs;
                    scan.statCtime[ fileId ] = si.ctimeNs;
                }
                // Sniffed AFTER the hash: a binary file skipped unhashed was stored as hash 0, which the next run's prewarm
                // hash never matches, so every first warm run re-read it as a re-parse (reparsed=5 on llvm's NUL-byte tests).
                if( looksBinary( bytes ) )
                {
                    continue;
                }
                bytesLoaded = true;
            }

            if( !sh.cache.empty() )
            {
                const CachedRecordHead* hit = sh.cacheHitFacts[ fileId ];
                if( hit == nullptr )
                {
                    const CachedRecordHead* candidate = sh.cacheCandidateFacts[ fileId ];
                    if( candidate != nullptr && candidate->hash == h )
                    {
                        hit = candidate;
                    }
                }
                if( hit != nullptr )   // unchanged → decode its record straight into this worker's arrays, skip parse
                {
                    if( decodeCachedRecordNoThrow( sh.cache, fileId, path, record ) )
                    {
                        warmGrowths += takeCacheHit( sh, record.facts, { fileId, path, le, bytesLoaded }, bytes, pg.p, constructCursor, out );
                    }
                    else
                    {
                        sh.lateMiss[ fileId ] = 1;   // its grammar may not be compiled: runParsePool parses it after the join
                    }
                    continue;
                }
            }

            // cache miss (new file or hash changed) → need to actually parse. The blob is marked dirty once the
            // outcome is known: below, at the parse, or in noteFactlessMiss for a file that ends before it.

            // ensure bytes are loaded (may have been pre-hashed without loading the body)
            if( !bytesLoaded )
            {
                if( !readFile( path, bytes ) )
                {
                    noteFactlessMiss( sh, fileId, false );
                    continue;
                }
                if( looksBinary( bytes ) )
                {
                    noteFactlessMiss( sh, fileId, false );
                    continue;
                }
                {
                    const LangEntry* const crawled = le;
                    le = rerouteByContent( le, bytes );   // ObjC .h / CUDA C++-spelled header — the SAME reroute every grammar pick applies (ingest_crawl.h)
                    cudaReroutes += ( le != crawled && le->ext == ".cuh" ) ? 1 : 0;
                }
            }

            // hostile/degenerate nesting guard — MUST run BEFORE the parse (that is the whole point). #157:
            // one call (ingest_prewarm.h refuseNesting), covering json/yaml/markdown/kotlin — json is a
            // performance guard, the other three are MEMORY-SAFETY / PROCESS-SURVIVAL load-bearing (see
            // ingest.h's per-ceiling comments for each defect's arithmetic; the vendored scanner patches
            // under third_party/patches/ are the SECOND, independent layer for those three).
            // Itemized in --skipped (why="nest-refused") for every language now, not just Kotlin.
            // A reST file takes no grammar, so the guard has nothing to protect: ingest_rest.h's scan is flat and bounds itself.
            const std::string restExt = lowerExtensionOf( path );
            const bool        isRest  = docparse::isRestExtension( restExt );
            if( !isRest && refuseNesting( *le, bytes, path.c_str(), fileId, scan ) )
            {
                noteFactlessMiss( sh, fileId, true );
                continue;
            }
            markMissDirty( sh );   // this file's facts are re-extracted below: the blob's record for it is rewritten

            if( isRest )
            {
                const std::string stem             = fs::path( path ).stem().string();
                const std::size_t firstNewDefIndex = out.defs.size();
                ExtractShortfall  restShort;
                extractRest( static_cast<std::uint32_t>( fileId ), bytes, stem, restExt, out.defs, out.refs, restShort );
                finishNewDefs( out.defs, firstNewDefIndex, bytes, le->lang );
                notePartialExtract( scan, fileId, restShort, bytes.size() );
            }
            else if( isDocLang( le->lang ) )
            {
                if( !prepareParserFor( pg.p, *le ) )
                {
                    continue;
                }
                TreeGuard mdTree( underExtractScope<ExtractPhase::Parse>( le->lang, [ & ] { return parseTree( pg.p, bytes ); } ) );
                if( mdTree.get() == nullptr )
                {
                    continue;
                }
                scan.health[ fileId ] = measureFileHealth( ts_tree_root_node( mdTree.get() ), bytes );
                const std::string stem = fs::path( path ).stem().string();
                const std::size_t firstNewDefIndex = out.defs.size();
                extractMarkdown( static_cast<std::uint32_t>( fileId ), bytes, stem, ts_tree_root_node( mdTree.get() ), out.defs, out.refs );
                finishNewDefs( out.defs, firstNewDefIndex, bytes, le->lang );   // B0.2: md sections/file nodes get stats too
            }
            else
            {
                if( !prepareParserFor( pg.p, *le ) )
                {
                    continue;
                }

                // .astro: restrict the parse to the `---` frontmatter. The guard lifts the restriction on
                // EVERY exit from this scope, including the queued-tags `continue` below — pg.p is reused.
                IncludedRangeGuard rangeGuard;
                const AstroFrontmatter astro = restrictAstroToFrontmatter( pg.p, *le, bytes, rangeGuard );
                if( astro != AstroFrontmatter::Ok )
                {
                    // A template-only .astro is ordinary and says nothing. An UNTERMINATED fence is a file whose
                    // frontmatter we can see the start of and cannot extract — a silent zero unless disclosed, so
                    // it rides the existing extract-partial channel and lands in --skipped rather than vanishing.
                    if( astro == AstroFrontmatter::Unterminated )
                    {
                        ExtractShortfall astroShort;
                        DISCLOSE( astroShort, ExtractShortfall::DisclosureWhy::AstroFrontmatterUnterminated,
                                  "ingest: an .astro opened a `---` fence and never closed it — frontmatter not extracted (--skipped why=extract-partial)" );
                        notePartialExtract( scan, fileId, astroShort, bytes.size() );
                    }
                    continue;
                }

                TreeGuard tree( underExtractScope<ExtractPhase::Parse>( le->lang, [ & ] { return parseTree( pg.p, bytes ); } ) );
                if( tree.get() == nullptr )
                {
                    continue;
                }
                // QD-CONSTRUCTS-AT-INGEST: from THIS tree, before the member-macro re-parse below can swap it — the tree
                // findQualityConstructs' own parse would build (ingest_astquery.h collectConstructHits says why).
                // Only an ingest that wants them runs the pass (ingest.h WantConstructHits); otherwise the record says absent.
                // A Metal source is the one exception: the query pass adopts the Metal layer's re-parse for it (adoptMetalMaskReparse),
                // so its constructs are read from the tree that survives the adoption below, not from this one.
                const bool isMetalCandidate = isMetalReparseCandidate( *le, bytes, tree.get(), macroWork );
                if( !isMetalCandidate )
                {
                    collectWantedConstructHits( scan, *le, fileId, bytes, ts_tree_root_node( tree.get() ), constructCursor, out );
                }

                // §L1 — before `bytes` can be moved below. May swap `tree` for the member-macro re-parse (macroreparse.h).
                scan.health[ fileId ] = measureHealthAdoptingMemberMacroReparse( pg.p, *le, bytes, tree, macroWork );
                scan.health[ fileId ].minifiedLineBytes = minifiedLineBytesOf( ts_tree_root_node( tree.get() ), bytes, le->lang );   // MINIFIED-LEX
                scan.health[ fileId ].copyrightHolder   = copyrightHolderOf( bytes );   // NOISE-TIERS: the leading comment's holder (fornoisetier.h)
                if( isMetalCandidate )
                {
                    collectWantedConstructHits( scan, *le, fileId, bytes, ts_tree_root_node( tree.get() ), constructCursor, out );
                }
                const TSNode root = ts_tree_root_node( tree.get() );
                // #72 follow-up: ONE preprocdead.h walk per file, shared by both capture drivers. It must
                // be taken from the ADOPTED tree (the member-macro re-parse may have swapped it just
                // above), which is why it is computed here and not inside either driver.
                std::vector<PreprocDeadRange> ppDead = preprocDeadRangesFor( *le, root, bytes );
                ExtractShortfall shortfall;   // every pass's disclosure for THIS file; noted on its slot once both have run
                if( treeDeeperThan( root, queryDepthLimit() ) )   // F8: both passes below query this tree, and the engine would drop captures
                {
                    DISCLOSE( shortfall, ExtractShortfall::DisclosureWhy::TreeDeeperThanQueryRange,
                              "ingest: a syntax tree nests deeper than the query engine's depth range — its captures are unreliable (--skipped why=extract-partial)" );
                }
                underExtractScope<ExtractPhase::SideFacts>( le->lang, [ & ]
                {
                    captureSideFacts( *le, static_cast<std::uint32_t>( fileId ), bytes, root, out.refs, out.incs, out.binds, out.ffis, out.routeDefs, out.routeUses, out.constOpens, sh.captureValueUses, ppDead, shortfall );
                } );
                notePartialExtract( scan, fileId, shortfall, bytes.size() );   // before a queued file's tags pass, which notes its own
                appendBlankedMacroUses( macroWork, le->lang, static_cast<std::uint32_t>( fileId ), bytes, out.refs, ppDead );

                const bool canQueueParsed = !sh.prewarm.ready.load( std::memory_order_acquire )
                                         && pendingParsed.size() < kMaxPendingParsedFiles
                                         && pendingParsedBytes + bytes.size() <= kMaxPendingParsedBytes;
                if( canQueueParsed )
                {
                    pendingParsedBytes += bytes.size();
                    pendingParsed.emplace_back( static_cast<std::uint32_t>( fileId ), le, std::move( bytes ), tree.release(), std::move( ppDead ) );
                    bytes.clear();   // moved-from is "valid but unspecified": make it empty. Every path refills it (readFile) before a read
                    continue;
                }

                {
                    PROFILE_SCOPE_DESCRIBE( "ingest/extractFile: wait query prewarm" );
                    waitForQueryPrewarm( &sh.gate );
                }
                const std::size_t firstNewDefIndex = out.defs.size();
                underExtractScope<ExtractPhase::TagsFacts>( le->lang, [ & ]
                {
                    captureTagsFacts( cursor, *le, static_cast<std::uint32_t>( fileId ), bytes, root, out.defs, out.refs, out.binds, out.incs, ppDead, shortfall,
                                      TagsCapture::Full, cjsExportStem( le->lang, path ), &out.routeDefs );   // #448: the @route.def capture's sink
                    rereadMacroArguments( macroArgWork, cursor, { *le, static_cast<std::uint32_t>( fileId ), bytes, root, std::span<const RawDef>( out.defs ).subspan( firstNewDefIndex ) },
                                          { out.refs, out.defs }, shortfall );
                } );
                notePartialExtract( scan, fileId, shortfall, bytes.size() );
                pruneMinifiedLinesOf( out, scan.health[ fileId ], le->lang,
                                      { static_cast<std::uint32_t>( fileId ), firstNewDefIndex, root, bytes, path } );   // MINIFIED-LEX: before the defs' lex stats
                finishNewDefs( out.defs, firstNewDefIndex, bytes, le->lang );   // B0.2: bytes still in memory
            }
        }
        catch( ... )
        {
            // the facts gathered before the throw are KEPT, so this is a partial file, not a skipped one
            DISCLOSE( ( FileExtractThrew{ scan, fileId } ), FileExtractThrew::DisclosureWhy::WorkerThrew,
                      "ingest: worker exception on a file — its facts so far are kept and it is marked extract-partial" );
        }
    }
    flushPendingParsed();
    ts_query_cursor_delete( cursor );
    sh.warmGrowths.fetch_add( warmGrowths, std::memory_order_relaxed );   // P1-11: one relaxed add per worker, ordered by the pool join
    sh.cudaHeaderReroutes.fetch_add( cudaReroutes, std::memory_order_relaxed );   // G2: same shape, read after the join
}

// One fact family of the merge: reserve its exact total, move every thread's rows in, and free each thread's array as soon
// as its rows have moved. WARM-DIRECT: the merge used to reserve all eight families up front and free the per-thread
// arrays only after the last one, so the join held two full sets of fact arrays (the merged one and the moved-from
// per-thread ones). Family by family, it holds one set plus the family being moved. The freed arrays are large blocks,
// which src/largealloc.cpp hands back to the OS on macOS.
template <typename Row>
inline void mergeFamily( std::vector<RawFacts>& tFacts, std::vector<Row> RawFacts::*family, std::vector<Row>& dst )
{
    std::size_t total = 0;
    for( const RawFacts& tf : tFacts )
    {
        total += ( tf.*family ).size();
    }
    dst.reserve( total );
    for( RawFacts& tf : tFacts )
    {
        std::vector<Row>& src = tf.*family;
        dst.insert( dst.end(), std::make_move_iterator( src.begin() ), std::make_move_iterator( src.end() ) );
        std::vector<Row>().swap( src );   // the moved-from rows and their array, released now
    }
}

// The parse pool's worker count through the ONE sizing function every pool shares (src/poolworkers.h choosePoolWorkers):
// one per core, or RIPWIRE_PARSE_THREADS=<n> workers (1 <= n <= kMaxParseWorkers); at most one per file; at most the
// ceiling below; and at most the workers whose parse trees fit the room — the PARSE line (half memguard's limit: crossing
// it is what stops, or under an explicit target narrows, the parse) less the footprint now, and never more than the OS has
// available now. The knob exists for the determinism gate (test/snapdeterminismcheck.sh): a one-worker run and a
// many-worker run of one build must write the same bytes, and only a run that picks its worker count can show it. n may
// exceed the cores, so a small CI runner still interleaves several workers. A value that is not a whole number in range
// is refused with one stderr line, and the pool keeps one worker per core.
inline constexpr unsigned kMaxParseWorkers = 256;

// ── WHAT ONE PARSE WORKER COSTS (PARSE-POOL-MEM, measured 12-06) ──────────────────────────────────────────────────
// Not a per-symbol constant like resolve's: a worker holds the tree-sitter tree and the bytes of the file in flight, and
// the parse runs biggest file first, so k workers hold the k largest files of the parse order at once. The cost of k
// workers is therefore a prefix sum over the input: costOf( k ) = k x kParseWorkerFixedBytes + sum over the k largest
// files to parse of kParseTreeBytesPerSourceByte x their size.
//
// The tree term, one worker, single-file corpora, peak at the pool join minus the empty run's (MEM-AWARE-WORKERS pilot):
//
//     file                                          bytes        added peak   B per source byte
//     ripwire src/main.cpp (C++)                      457,562     4.8 MiB      11
//     ccxt php/async/binance.php                      780,124    15.3 MiB      21
//     ripwire src/graph.h (C++)                     1,090,950    22.5 MiB      22
//     cpython Parser/parser.c                       1,349,643    29.5 MiB      23
//     cpython Modules/unicodename_db.h (dense data) 2,302,602   164   MiB      75
//
// Ordinary code is 11-25 B per source byte; a dense literal table is 75. Rounded UP past the worst case, to 80: an
// estimate that is low spends memory the machine does not have, one that is high only runs a worker fewer. The largest
// file the crawl admits is 4 MiB (kDefaultMaxFileBytes), so one worker's tree term is at most 320 MiB.
inline constexpr std::uint64_t kParseTreeBytesPerSourceByte = 80;
// Known low case, measured 12-06: a synthetic table of one-character literals ("1,1,1,...", 320 KB) costs ~150 B per source
// byte of tree on top of ~90 of facts, so on such a file the estimate is about half the truth. No corpus above holds one;
// where one appears, memguard's parse line is still what catches it (the parse narrows or stops there, as before).
//
// The fixed term: a TSParser, two TSQueryCursors, the lexScratch map and the macro and record scratch, measured as the
// slope of the pool-join peak over the worker count on a corpus of 2,100 one-function files in seven languages (no tree
// worth counting): 17.6 -> 19.0-20.3 MiB from 1 to 10 workers, about 0.2 MiB per worker, lean and rich alike. Rounded UP to
// 1 MiB, for the scratch that grows with real code (macro arguments, records).
inline constexpr std::uint64_t kParseWorkerFixedBytes = 1024ull * 1024ull;

// ── THE DIMINISHING-RETURNS CEILING ──────────────────────────────────────────────────────────────────────────────
// One worker per core is not the right default here either. Measured 12-06 on a 10-core M2 (16 GiB), plain build, cold
// (--no-cache), RIPWIRE_RESOLVE_THREADS=1 so only the parse pool varies, 3 runs per cell with the order of N interleaved,
// every output byte-identical to N=1. The machine was shared and LOADED (load average 12-20 throughout), so the wall
// column is the fastest of the three runs and only its direction is trusted; the peak at the pool join is not sensitive
// to load. wall s / pool-join peak MiB:
//
//     workers   cpython (4,482 files)   ccxt (6,806)    zulip (7,969)   ripwire (6,045)
//     1         28.9 / 217              49.3 / 206      13.9 / 137      21.2 / 146
//     2         17.0 / 279              30.0 / 172       7.1 /  97      11.6 / 211
//     4         12.5 / 282              18.9 / 196       8.3 / 104       6.9 / 245
//     8          9.4 / 278              15.4 / 215       4.7 / 121       6.2 / 264
//     10        12.1 / 326              15.5 / 292       6.7 / 100       6.8 / 314
//
// 4 -> 8 still buys 10-43% of the wall on every corpus for 0-16% more peak; 8 -> 10 buys nothing on any of them (the
// fastest run is slower or equal) and costs +17% (cpython), +36% (ccxt) and +19% (ripwire) at the pool join.
//
// A FIXED 8 was the wrong shape on a bigger machine (measured 12-13 on an 18-core M5, 48 GiB, openclaw 66,209 files, cold
// --for, one measurement build with the ceiling lifted and RIPWIRE_PARSE_THREADS picking N, 3 runs per cell with the order
// rotated; the machine LOADED, load average 20-55, so the fastest of the three is the trusted column). Every 0.7.2 cold run
// there said `n=8 cap=ceiling` with 8-12 GiB of room, and 0.7.1's one-per-core parse beat it. wall s (fastest / all) / overall
// peak MiB / user s:
//
//     workers   wall fastest   wall, the three          peak            user
//     8         44.9           56.5  58.2  44.9         2663 2655 2685  ~225
//     12        37.0           37.3  44.6  37.0         2730 2384 2707  ~225
//     18        35.2           41.4  44.2  35.2         2872 2862 2875  ~225
//
// 8 -> 12 buys 18% of the fastest wall (about a quarter of the typical one) for the same CPU and the same peak; 12 -> 18 buys
// 2 s more for +8% peak (the growth lands in the graph phase, after the pool joined: allocator caches, not parse trees). So
// the ceiling is two thirds of the cores, and never under the 8 the M2 sweep measured: 8 on that 10-core M2 (two thirds is
// 6), 12 on the 18-core M5. RIPWIRE_PARSE_THREADS still asks for fewer.
//
// And never over kMaxParseWorkers, the most the knob may ask for: the memory projection (parsePoolSizing's costOf) sums the
// sizes parsedFirstBytes collects, at most kMaxParseWorkers + 1 of them (the bound and choosePoolWorkers' one-worker
// lookahead). A ceiling past that on a many-core host (341 on 512 cores) would size workers the projection never charged.
inline constexpr std::size_t kParseWorkerCeilingFloor = 8;

constexpr std::size_t parseWorkerCeilingFor( std::size_t cores ) noexcept
{
    return std::clamp( cores * 2 / 3, kParseWorkerCeilingFloor, std::size_t( kMaxParseWorkers ) );
}
static_assert( parseWorkerCeilingFor( 1 ) == 8 && parseWorkerCeilingFor( 10 ) == 8 && parseWorkerCeilingFor( 18 ) == 12, "the M2 and M5 ceilings" );
static_assert( parseWorkerCeilingFor( 384 ) == 256 && parseWorkerCeilingFor( 512 ) == kMaxParseWorkers, "a many-core ceiling stops at the knob's maximum" );

inline std::size_t parseWorkerCeiling() noexcept
{
    return parseWorkerCeilingFor( std::max( std::thread::hardware_concurrency(), 1u ) );
}

struct ParsePoolSizing
{
    rw::PoolChoice choice;
    rw::PoolBudget room;
    std::uint64_t  cost      = 0;   // costOf( choice.workers )
    std::uint64_t  oneWorker = 0;   // costOf( 1 ): the projection's need on top of the footprint
    std::uint64_t  inUse     = 0;   // the footprint the room was measured from
};

// `parsedFirstBytes`: the sizes of the files the parse order puts first among those that need a parse, largest first.
inline ParsePoolSizing parsePoolSizing( std::span<const std::uintmax_t> parsedFirstBytes, std::size_t nfiles )
{
    const auto costOf = [ parsedFirstBytes ]( std::size_t workers ) noexcept
    {
        std::uint64_t bytes = std::uint64_t( workers ) * kParseWorkerFixedBytes;
        for( std::size_t slot = 0; slot < workers && slot < parsedFirstBytes.size(); ++slot )
        {
            bytes += kParseTreeBytesPerSourceByte * std::uint64_t( parsedFirstBytes[ slot ] );   // a file is at most 4 MiB: no overflow
        }
        return bytes;
    };
    ParsePoolSizing sizing;
    sizing.inUse     = memguard::measuredFootprint();
    sizing.room      = rw::poolBudget( rw::PoolLine::Parse );
    sizing.choice    = rw::choosePoolWorkers( rw::poolWorkersFromEnv( "RIPWIRE_PARSE_THREADS", kMaxParseWorkers ), nfiles, parseWorkerCeiling(), sizing.room, costOf );
    sizing.cost      = costOf( sizing.choice.workers );
    sizing.oneWorker = costOf( 1 );
    return sizing;
}

// The pool's disclosure, never a byte of stdout: the projection line on stderr when even ONE worker's need passes the parse
// line (said before the parse starts, with the --max-memory that fits), and the `[mem] pool name=parse` stats line.
inline void sayParsePoolSizing( const ParsePoolSizing& sizing )
{
    const std::uint64_t hard = memguard::limits().hardBytes;
    const std::uint64_t need = sizing.inUse + sizing.oneWorker;
    // RIPWIRE_TEST_SOFTLINES=0 drops the parse line itself (memguard.h), so there is no line left for the projection to pass
    if( hard != 0 && sizing.inUse != 0 && need > hard / 2 && !memguard::softLinesOffForTest() )
    {
        rw::emitTo( stderr, "ripwire: {}\n", memguard::oneWorkerProjectionLine( need ) );
    }
    if( memstats::enabled() )
    {
        rw::emitTo( stderr, "[mem] pool name=parse n={} cap={} room_mib={} cost_mib={} one_worker_mib={} ceiling={}\n", sizing.choice.workers, sizing.choice.cap,
                    sizing.room.capped ? std::to_string( sizing.room.bytes / memguard::kMiB ) : std::string( "none" ), sizing.cost / memguard::kMiB,
                    sizing.oneWorker / memguard::kMiB, parseWorkerCeiling() );
    }
}

// DET-INCLUDES: the families the model-build tail does NOT re-sort (ingest.cpp moves includes, constant opens and
// construct hits into the IngestResult as they are) are put in fileId order here, once, after the merge. A worker
// emits one file's rows in one deterministic sequence (a cache hit replays the record, which stored that sequence),
// but the threads' interleave of FILES depends on the work-stealing schedule, so the merged order changed from run
// to run and the warm snapshot's MODEL bytes with it. The sort is stable, so (fileId, capture position) is the total
// order: equal-file rows keep the sequence their worker emitted. It is the (fileId, ...) order every other per-file
// table already has (editpreview.h splices at the fileId seam on that assumption). A single-thread pool usually
// merges in order already, and the is_sorted pass then costs one read.
template <typename Row>
inline void orderByFile( std::vector<Row>& rows )
{
    if( !std::ranges::is_sorted( rows, {}, &Row::fileId ) )
    {
        std::ranges::stable_sort( rows, {}, &Row::fileId );
    }
}

// merge per-thread results into one RawFacts, one family at a time (mergeFamily). The cross-thread order is the
// schedule's: refs, defs, binds, FFI aliases and both route families are re-sorted by the model-build tail
// (ingest_model.h), and the three it keeps as they are get their fileId order here (orderByFile).
inline RawFacts mergeThreadFacts( std::vector<RawFacts>& tFacts )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: merge per-thread facts" );
    RawFacts raw;
    mergeFamily( tFacts, &RawFacts::refs, raw.refs );
    mergeFamily( tFacts, &RawFacts::defs, raw.defs );
    mergeFamily( tFacts, &RawFacts::binds, raw.binds );
    mergeFamily( tFacts, &RawFacts::incs, raw.incs );
    mergeFamily( tFacts, &RawFacts::ffis, raw.ffis );
    mergeFamily( tFacts, &RawFacts::routeDefs, raw.routeDefs );
    mergeFamily( tFacts, &RawFacts::routeUses, raw.routeUses );
    mergeFamily( tFacts, &RawFacts::constOpens, raw.constOpens );
    mergeFamily( tFacts, &RawFacts::constructs, raw.constructs );
    mergeFamily( tFacts, &RawFacts::prunedLex, raw.prunedLex );
    orderByFile( raw.incs );
    orderByFile( raw.constOpens );
    orderByFile( raw.constructs );
    orderByFile( raw.prunedLex );
    return raw;
}

// 2) parse every file IN PARALLEL — one TSParser per worker thread (parsers aren't thread-safe),
//    per-thread raw lists merged after. Determinism is preserved: defs/refs are re-sorted by the
//    model-build tail, and the families it keeps as they are are put in fileId order at the merge
//    (orderByFile). Also owns the two flags that ride the pool (the Win-2 dirty flag and the A1
//    reparsed counter), the install/gate-open moment, and the dirty-gated saveCache — everything
//    between the prewarm launch and the doc post-pass.
// WARM-DIRECT: after the pool join, parse the hits whose cached record failed in a worker (CacheRecords::decode: a short
// read, a torn record, a corrupt body, a key that moved). The prewarm counted them as hits, so their grammar may not be
// compiled; the pool is joined, so installing it here is the single-writer moment compiledQueryCache() needs. They run
// on this thread, through the worker body itself (slot 0's accumulators), as ordinary misses: their scan hash is
// cleared so the file is read and hashed again, and the blob is dirtied so the record is rewritten. Unguarded by the
// memory watch: these files were claimed by the parse already, and leaving them empty would be a silent hole.
inline std::size_t parseLateMisses( const ParsePoolShared& pool, std::vector<const CachedRecordHead*>& candidates,
                                    std::vector<const CachedRecordHead*>& hits, const std::vector<std::uint8_t>& lateMiss )
{
    std::vector<std::size_t> late;
    for( std::size_t fileId = 0; fileId < lateMiss.size(); ++fileId )
    {
        if( lateMiss[ fileId ] != 0 )
        {
            late.push_back( fileId );
        }
    }
    if( late.empty() )
    {
        return 0;
    }
    PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: late misses (cached record failed)" );
    std::vector<const LangEntry*> grammars;
    for( const std::size_t fileId : late )
    {
        candidates[ fileId ]     = nullptr;
        hits[ fileId ]           = nullptr;
        pool.scan.hash[ fileId ] = 0;
        for( const LangEntry* candidate : rerouteCandidates( pool.scan.lang[ fileId ] ) )
        {
            if( candidate != nullptr )
            {
                grammars.push_back( candidate );   // its own row, and every row the worker's content sniff may reroute it to
            }
        }
    }
    installLateQueries( grammars );
    std::atomic<std::size_t>  next{ 0 };
    std::vector<std::uint8_t> noLateMiss;   // never written: no file of this pass is a hit
    ParsePoolShared           shared{ pool.files, pool.cache, pool.scan, pool.prewarm, pool.gate, candidates, hits, noLateMiss,
                                      pool.tFacts, late, next, pool.dirty, pool.reparsedCount, pool.warmGrowths, pool.cudaHeaderReroutes, late.size(),
                                      pool.needsCacheHash, pool.captureValueUses, nullptr };
    runParseWorker( shared, 0 );
    return late.size();
}

// #350: after the pool join, a memory-guard stop while files remained. Workers look at the stop flag BEFORE claiming a
// file, so every claimed file completed and the parsed set is the first K entries of the parse ORDER (cache misses,
// then cache hits, then grammarless files, each largest first, then fileId — or plain fileId order when the query
// prewarm was already ready, i.e. no grammar-bearing file needed a fresh parse (every one an ingest-cache hit, so the
// prewarm had nothing to compile: ingest_prewarm.h builds toCompile from cache-miss files only); deterministic
// for a given tree and cache), which is what memory_parsed=K counts (claimed slots: one may reuse cached facts or fail
// to read); a partial answer therefore repeats for a given K. Under the parse seam an abandoned claim at slot N or later
// is not a parse, hence the min with the seam's cutoff. A stop after the last claim cut nothing. Returns whether cut.
inline bool applyMemoryParseCut( IngestResult& result, memguard::Watch* memWatch, std::size_t claimedSlots, std::size_t nfiles )
{
    const std::size_t parsed = std::min( { claimedSlots, nfiles, memWatch != nullptr ? memWatch->seamParseCutoff() : nfiles } );
    if( memWatch == nullptr || !memWatch->tripped() || parsed >= nfiles )
    {
        return false;
    }
    result.memoryStop.limitBytes  = memWatch->stopLimitBytes();
    result.memoryStop.parsedFiles = static_cast<std::uint32_t>( parsed );
    if( memWatch->trippedByPressure() )
    {
        DISCLOSE( result.memoryStop, MemoryStop::DisclosureWhy::ParseUnderPressure, "ingest: the memory guard stopped the parse pool — the files after the parsed prefix of the parse order carry no facts" );
    }
    else
    {
        DISCLOSE( result.memoryStop, MemoryStop::DisclosureWhy::ParseOverLimit, "ingest: the memory guard stopped the parse pool — the files after the parsed prefix of the parse order carry no facts" );
    }
    return true;
}

// ONE-PARSE (kCacheVersion 56): what only the rich family reads, dropped from a lean ingest's facts once the one blob holds
// them — the value-use rows (RawRef::valueUse) and each def's subtoken stats. Every other row is the one a lean parse
// extracts, in the order it extracts it: the rich-only passes append to their own rows and read nothing the lean passes
// write (ingest_sidecap.h captureSideFacts arms them; appendBlankedMacroUses), so the lean facts are a projection of the
// rich ones. test/cachesplitcheck.sh holds that to the recorded MODEL and GRAPH sections of a lean parse.
inline void dropRichOnlyFacts( RawFacts& raw )
{
    PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: drop the rich-only rows for a lean ingest (ONE-PARSE)" );
    std::erase_if( raw.refs, []( const RawRef& r ) noexcept { return r.valueUse; } );
    for( RawDef& d : raw.defs )
    {
        d.lex = RawDefLex{};
    }
}

// The parse ORDER: priority (cache misses, then hits, then grammarless files), each largest first, then fileId — so the
// big-file tail is spread across the workers and the first files claimed are the ones the pool's memory term charges for.
template <class Priority>
inline std::vector<std::size_t> buildParseOrder( std::span<const std::uintmax_t> fileByteSize, const Priority& priority )
{
    std::vector<std::size_t> order( fileByteSize.size() );
    std::iota( order.begin(), order.end(), std::size_t( 0 ) );
    // one key, descending: priority, then size, then the fileId inverted (so equal sizes keep fileId order); a total order
    std::ranges::sort( order, std::greater<>{}, [ & ]( std::size_t fileId ) noexcept { return std::tuple( priority( fileId ), fileByteSize[ fileId ], SIZE_MAX - fileId ); } );
    return order;
}

// PARSE-POOL-MEM: the files the first workers claim are the head of the parse order — the cache misses (priority 2),
// largest first — so their sizes are what k workers hold in flight. Hits and grammarless files charge the fixed cost only,
// and so does a run whose order is plain fileId order (`order` empty: nothing needed a fresh parse, the prewarm was ready).
template <class Priority>
inline std::vector<std::uintmax_t> parsedFirstBytes( std::span<const std::size_t> order, std::span<const std::uintmax_t> fileByteSize, const Priority& priority )
{
    std::vector<std::uintmax_t> bytes;
    for( std::size_t slot = 0; slot < order.size() && bytes.size() <= kMaxParseWorkers && priority( order[ slot ] ) == 2; ++slot )
    {
        bytes.push_back( fileByteSize[ order[ slot ] ] );
    }
    return bytes;
}

// Cold: no cache to size from, so each worker's accumulators are sized from the crawl's parseable byte count
// (coldParseReserve carries the calibration and the reasoning behind the numbers).
inline void reserveColdFamilies( std::vector<RawFacts>& tFacts, const ColdParseReserve& cold )
{
    for( RawFacts& tf : tFacts )
    {
        tf.defs.reserve( cold.defs );
        tf.refs.reserve( cold.refs );
        tf.incs.reserve( cold.incs );
        tf.binds.reserve( cold.binds );
    }
}

inline RawFacts runParsePool( IngestResult& result, const char* rootDir, std::string_view cacheFile, bool captureValueUses,
                              CacheRecords& cache, const CacheLoadStats& cacheStats,
                              IngestFileScan& scan, QueryPrewarm& prewarm, memguard::Watch* memWatch = nullptr,
                              CacheSaveFacts* savedOut = nullptr )   // set: what the blob write published (RECORD-FIRST's cache-stats facts)
{
    RawFacts raw;
    const bool needsCacheHash = !cacheFile.empty();
    // ONE-PARSE: a run that writes the one blob writes the rich records, whichever verb class it is; a lean run with no
    // blob (--no-cache) has nothing to share and parses lean.
    const bool parseRich = captureValueUses || !cacheFile.empty();
    QueryReadyGate queryReadyGate{ &prewarm.ready, &prewarm.mutex, &prewarm.cv };

    // Win 2 (PERF.md P2) — dirty flag: skip saveCache when nothing changed.
    // Set by any worker that re-parses a file (cache miss or new file). On a zero-change run,
    // dirty stays false and the 7 MB re-serialization + write is skipped entirely (~11ms on full repo).
    std::atomic<bool> dirty{ false };

    // A1 (team-index) — drift-proportional observable: count files that actually RE-PARSED (cache miss /
    // changed / new). Emitted to stderr only when RIPWIRE_CACHE_STATS is set (off by default → zero
    // perturbation to any output/determinism gate), so a test can assert "restore cost is proportional to
    // drift" (modify N of F files → reparsed=N) as an executable fact, not just prose. Relaxed: a monotone
    // counter whose only reader is the post-join print, ordered by the pool join below.
    std::atomic<std::size_t> reparsedCount{ 0 };

    // P1-11: how many times a warm-hit append had to reallocate its accumulator. Zero is the contract on a
    // fully warm single-threaded run; a non-zero number on a multi-threaded one is the work-queue's own
    // skew (a worker that draws more than its 1/nthreads share), not a missing reserve. Reported only under
    // RIPWIRE_CACHE_STATS, like reparsed=/cached_records= beside it.
    std::atomic<std::size_t> warmGrowths{ 0 };

    // G2: how many PARSED headers the CUDA content sniff rerouted (a warm hit is not parsed and not counted). Printed under
    // RIPWIRE_STATS only when non-zero, so a tree with no CUDA-marked header prints exactly what it printed before.
    std::atomic<std::size_t> cudaHeaderReroutes{ 0 };

    const std::size_t nfiles = result.files.size();
    if( nfiles )
    {
        PROFILE_SCOPE_DESCRIBE( "ingest: parse pool (tree-sitter, parallel)" );
        // scan.hash is already pre-sized to nfiles (done by makeFileScan, before the prewarm).
        // Entries pre-filled by the prewarm miss-detection pass (cache-present files that were read+hashed
        // there) stay as-is. Workers fill the remaining 0-valued entries for files they process.
        ASSUME( scan.hash.size() == nfiles );
        std::vector<const CachedRecordHead*> cacheCandidateFacts( nfiles, nullptr );
        std::vector<const CachedRecordHead*> cacheHitFacts( nfiles, nullptr );
        std::vector<std::uint8_t>            lateMiss( nfiles, 0 );   // WARM-DIRECT: hits whose record failed in a worker

        // Per-file byte sizes are wanted in three places below — the cold-path reserve, the longest-file-first work order
        // and the pool's memory term. Fill at most once, on demand, so a warm run that also skips the work order still
        // performs no stat pass at all (exactly as before this was hoisted).
        std::vector<std::uintmax_t> fileByteSize;
        const auto ensureFileByteSize = [ & ]()
        {
            if( !fileByteSize.empty() )
            {
                return;
            }
            fileByteSize.assign( nfiles, 0 );
            std::error_code ec;
            for( std::size_t fileId = 0; fileId < nfiles; ++fileId )
            {
                ec.clear();
                fileByteSize[ fileId ] = fs::file_size( result.files[ fileId ], ec );
                if( ec )
                {
                    fileByteSize[ fileId ] = 0;
                }
            }
        };

        const bool    warmRun = !cache.empty();   // a cache to reuse records from: hits are marked, and reserved from their counts
        WarmHitTotals warmHits;
        if( warmRun )
        {
            PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: mark cache hits" );

            warmHits = markCacheHits( cache, scan, cacheCandidateFacts, cacheHitFacts );
        }
        std::vector<std::size_t> parseOrder;
        const auto parsePriority = [ & ]( std::size_t fileId ) noexcept
        {
            const LangEntry* le = scan.lang[ fileId ];
            if( le == nullptr || le->grammar == nullptr )
            {
                return 0;   // docs/markdown and unknowns do not consume the tags-query barrier
            }
            if( warmRun && cacheHitFacts[ fileId ] != nullptr )
            {
                return 1;   // warm cache hit: cheap copy, no parse/query work
            }
            return 2;       // cache miss/no-cache: full parse + tags query
        };
        if( !prewarm.ready.load( std::memory_order_acquire ) )
        {
            PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: build work order" );

            ensureFileByteSize();
            parseOrder = buildParseOrder( fileByteSize, parsePriority );
        }
        const ParsePoolSizing sizing   = parsePoolSizing( parsedFirstBytes( parseOrder, fileByteSize, parsePriority ), nfiles );
        const unsigned        nthreads = static_cast<unsigned>( sizing.choice.workers );
        sayParsePoolSizing( sizing );

        std::vector<RawFacts> tFacts( nthreads );
        if( warmRun )
        {
            PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: prepare cache-hit reuse" );

            reserveWarmFamilies( tFacts, warmHits, nthreads );
        }
        else
        {
            // Cold: no cache to size from, so size the accumulators from the crawl's parseable byte
            // count. coldParseReserve() carries the calibration and the reasoning behind the numbers.
            PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: prepare cold reserve" );

            ensureFileByteSize();
            reserveColdFamilies( tFacts, coldParseReserve( scan.lang, fileByteSize, nthreads ) );
        }
        std::vector<std::thread> pool;
        pool.reserve( nthreads );
        std::atomic<std::size_t>          nextFile{ 0 };   // lock-free work queue: threads fetch_add for the next parseOrder slot

        ParsePoolShared shared{ result.files, cache, scan, prewarm, queryReadyGate, cacheCandidateFacts, cacheHitFacts, lateMiss,
                                tFacts, parseOrder, nextFile, dirty, reparsedCount, warmGrowths, cudaHeaderReroutes, nfiles, needsCacheHash, parseRich,
                                memWatch };

        for( unsigned t = 0; t < nthreads; ++t )
        {
            pool.emplace_back( [ &shared, t ]() noexcept { runParseWorker( shared, t ); } );
        }

        installCompiledQueriesAndOpenGate( prewarm );   // join async compiles, publish, open the gate (ingest_prewarm.h)

        {
            PROFILE_SCOPE_DESCRIBE( "ingest/parse-pool: workers run + join" );
        for( std::thread& th : pool )
        {
            th.join();
        }
        }

        // WARM-DIRECT: a hit whose record failed in the worker (read, checksum, decode, key) is parsed now, with its
        // grammar installed, so the answer is the cold one. Then the blob closes and its per-file table is freed.
        const std::size_t lateMisses = parseLateMisses( shared, cacheCandidateFacts, cacheHitFacts, lateMiss );
        cache.release();

        raw = mergeThreadFacts( tFacts );

        const bool parseCut = applyMemoryParseCut( result, memWatch, nextFile.load( std::memory_order_relaxed ), nfiles );   // #350

        // The aggregate owns the moved fact payloads now. Release the per-thread vector storage before the
        // cache write and before returning to the model-build tail; keeping these empty-but-capacious vectors
        // alive needlessly raises the cold-run peak on large trees.
        std::vector<RawFacts>().swap( tFacts );
        memstats::mark( "pool-join" );   // M0 MEM-STATS: the merged families, per-thread storage released (src/memstats.h)
        if( memstats::enabled() )        // MINIFIED-LEX: defs whose subtoken stats came from the one file walk, and those that walked their own spans
        {
            rw::emitTo( stderr, "[mem] def_lex served={} fallback={}\n", FileDefLexStats::servedTotal.load( std::memory_order_relaxed ),
                        FileDefLexStats::fallbackTotal.load( std::memory_order_relaxed ) );
            const MinifiedPruneTotals& pruned = minifiedPruneTotals();
            rw::emitTo( stderr, "[mem] minified files={} defs_dropped={} refs_dropped={} binds_dropped={}\n", pruned.files.load( std::memory_order_relaxed ),
                        pruned.defsDropped.load( std::memory_order_relaxed ), pruned.refsDropped.load( std::memory_order_relaxed ),
                        pruned.bindsDropped.load( std::memory_order_relaxed ) );
        }

        // P1-15: the SAME drift count, carried out of the function instead of only to stderr. The MCP
        // server discloses it per incremental pass (`_reingest`), which it could not do from an env-gated
        // print. Read once here, after the pool join that orders every worker's increment.
        result.reparsedFiles = reparsedCount.load( std::memory_order_relaxed );

        // A1 (team-index) — drift-proportional observable: report how many files re-parsed vs reused,
        // ONLY when RIPWIRE_CACHE_STATS is set (off by default → no stdout/stderr perturbation on any
        // normal run or gate). A warm restore over a tree with N-of-F files changed prints reparsed=N,
        // making the "restore cost is proportional to drift, not tree size" claim executable.
        // v15 adds the two OFFSET-TABLE observables next to them, and they are the ones that make "a
        // subset configuration reads only its own records" an executable fact rather than a wall-clock
        // claim: blob_entries is how many files the shared superset blob holds, cached_records is how
        // many of them this configuration actually deserialised (test/cacheoffsetcheck.sh band (2)).
        if( std::getenv( "RIPWIRE_CACHE_STATS" ) != nullptr )
        {
            const std::size_t reparsed = reparsedCount.load( std::memory_order_relaxed );
            rw::emitTo( stderr, "ripwire: cache-stats reparsed={} reused={} files={} cached_records={} blob_entries={} warm_growths={} parse_threads={}\n",
                          reparsed, ( nfiles >= reparsed ? nfiles - reparsed : std::size_t( 0 ) ), nfiles,
                          cacheStats.recordsRead - std::min( lateMisses, cacheStats.recordsRead ), cacheStats.blobEntries,
                          warmGrowths.load( std::memory_order_relaxed ), nthreads );
        }

        // G2 disclosure: the CUDA header reroute is a grammar choice the map does not show (the file keeps Lang::Cpp), so the
        // stats channel names how many parsed headers took it. Silent when zero: a non-CUDA tree's stderr is unchanged.
        if( const std::size_t cudaRerouted = cudaHeaderReroutes.load( std::memory_order_relaxed ); cudaRerouted > 0 && std::getenv( "RIPWIRE_STATS" ) != nullptr )
        {
            rw::emitTo( stderr, "ripwire: stats cuda-header-reroute parsed={} files={}\n", cudaRerouted, nfiles );
        }

        // Win 2: rewrite cache only when at least one file changed (dirty flag set by workers above).
        // Skips the ~11ms / 7 MB serialization+write on a no-change warm run.
        if( parseCut && !cacheFile.empty() && dirty.load() )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "ingest: a memory-guard partial parse is not written to the cache — the next run re-parses instead of serving the gap as empty files" );
        }
        if( !parseCut && !cacheFile.empty() && dirty.load() )
        {
            forgetNestRefusalsForCache( scan );   // a refused file is written UNKNOWN, so a warm run re-refuses it (ingest_prewarm.h)
            const CacheSaveFacts saved = saveCache( std::string( cacheFile ), rootDir, result.files, scan.hash, scan.statSize, scan.statMtime, scan.statCtime, scan.health, raw.defs, raw.refs, raw.incs, raw.binds, raw.ffis, raw.routeDefs, raw.routeUses, raw.constOpens, { raw.constructs, scan.constructsKnown }, raw.prunedLex );
            memstats::mark( "save-cache" );   // M0: peak_mib holds the cache blob's own peak (card C1)
            if( savedOut != nullptr )
            {
                *savedOut = saved;
            }
        }
        if( parseRich && !captureValueUses )
        {
            dropRichOnlyFacts( raw );
        }
    }
    return raw;
}

}   // namespace

}   // namespace rw
