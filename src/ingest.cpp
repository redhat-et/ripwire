// ingest.cpp — Phase 2 INGEST. Deterministic crawl + tree-sitter tags-query extraction.
//
// Pipeline:
//   crawl -> skip-filter -> SORT paths (byte order) -> per-file parse + ONE tags query ->
//   collect raw defs/refs -> assign Symbol ids in (file,line,name) order ->
//   attribute each Reference to its enclosing definition by byte-span containment.
//
// Single-threaded (v1). Never throws: every recoverable problem degrades + DISCLOSE.

#include "ingest.h"
#include "docparse.h"          // P1-B: non-code document ingest (notebooks/html/csv + markitdown bridge)
#include "arch.h"              // T5: relForHash — root-relative path key, reused for cache portability
#include "quality.h"           // A5: cacheDirLadder + sweepStaleCacheBlobsOnce — the cache-dir hygiene hook (saveCache)
#include "warmsnap_model.h"    // the warm snapshot: ingest() replays the crawl from it, returns the stored model, and keys what main() stores
#include "verbfs.h"            // VERB-FS: the index main() armed a snapshot for also arms the verb-time file-system record
#include "verbfs_qmetrics.h"   // VERB-FS QMETRICS: ... and the per-index QMetrics / purity record, where that armed
#include "verbfs_slotreg.h"    // SLOTREG: ... and the record of its two query-independent --for indexes, keyed on this model
#include "embedded_queries.h"  // configure-generated constexpr tags.scm table; no runtime source-tree dependency
#include "infra/nodekind.h"    // rw::kindIs - the inline node-kind compare the per-AST-node dispatch chains run on (OPTREMARKS F3)
#include "infra/tsparent.h"    // rw::parentOf - ts_node_parent answered from one cached root-descent path per file (parent-carry lane)
#include "infra/fieldid.h"     // rw::fieldChild - the same defect one layer down: the field NAME resolved once per grammar, not per node
#include "infra/hashutil.h"    // sanitizer-clean modulo-2^64 FNV multiplication; packPair — orderBindings' sort key
#include "externalnames.h"     // FE-A: the JS/TS global tables the shadow walk keys on (ingest_jsimports.h jsNoteGlobalSpellings)
#include "infra/namesplit.h"   // H4: stripTemplateArgs for the C++ qualified-call re-split (shared with tracelocus.h)
#include "infra/jsonesc.h"     // rw::shSingleQuote - the git ignore probe quotes its root the same way every other git popen does
#include "infra/fixedStr.h"    // rw::findByte — the NEON/SSE2 byte scan buildNewlineOffsets rides
#include "infra/tspredicates.h" // rw::passesStringPredicates — the tags pass evaluates #eq?/#any-of?/#not-any-of? (#355); --match/--lint share the walk
#include "infra/ownedfile.h"   // rw::OwnedFile — readFile/readFilePrefix own their stream, so no return path skips the close
#include "infra/statclock.h"   // rw::saturatingNanoseconds — statSizeTimes' stat timestamps without signed overflow past 2262
#include "lexindex.h"          // B0.1/B0.2: shared subtoken state machine + per-def lexical statistics builder
#include "aliasdef.h"         // INDEX-ALIAS-CONST: the one alias reader (C++ alias forms; a TS arm is carded, TS-CONST-DEFS)
#include "langfacts.h"        // langFacts(l): the per-language facts the ingest sections read instead of a Lang:: compare
#include "tanglelang.h"      // tangleLang(l): the tangle walk's per-language node kinds (ingest_metrics.h)
#include "didyoumean.h"        // octocode F3: boundedEditDistance/nearestNameByEditDistance — the ONE near-miss
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include "memstats.h" // M0 MEM-STATS: the RIPWIRE_STATS footprint reading at the model at rest

                                // primitive, reused for a --match query's node-kind tokens (see nearestNodeKindHint)
#include "pattern.h"           // R2: the pattern surface's compiler + matcher — AstWalk::Pattern rides the shared file walk
#include "preprocdead.h"       // #62: the ONE literal `#if 0` rule (shared with slice.h) — dead call sites never become edges
#include "extentsuspect.h"     // extent honesty: the containment rules + the recovered/suspect bit vocabulary
#include "macroreparse.h"      // member-macro re-parse: the scanner, the offset-preserving blank, the adoption rule
#include "classheadmacro.h"    // class-head macro blank: `class LIB_API Name {` — the export macro the grammar misreads as the name
#include "rustusebounds.h"     // its Rust layer: precise-capturing use<..> bounds blanked for the same re-parse
#include "metalmask.h"         // its Metal layer: MSL stage/address-space qualifiers masked for the same re-parse
#include "regexguard.h"        // #match?/#not-match?: the screen, the compile and the guarded match (ingest_astquery.h)
#include "infra/stackthreads.h"   // kCallerStackBytesFloor — #match? bounds a captured node's text the same way skillscan.h/--arch do (F-B4)

#include "infra/Diagnostics.h"
#include "infra/profileScope.h"  // PROFILE_SCOPE self-profiling — gated by PROFILE_ENABLED (off unless -DRIPWIRE_PROFILE=ON)

#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <bit>                 // std::bit_floor — the cold-path reserve rounds to a power of two
#include <cctype>
#include <chrono>              // A4-P7: wall-clock cache-write timestamp for the racy-git rule
#include <cstdio>
#include <cstdlib>             // std::getenv — RIPWIRE_CACHE_STATS drift observable
#include <cstring>
#include "infra/os.h"          // rw::os — stat for the (size,mtime) warm-run shortcut (A4-P7); open/pread/fstat for the cache blob's own read descriptor (v15); getpid for the per-process cache temp name
#include <filesystem>
#include <fstream>
#include <limits>
#include <condition_variable>
#include <mutex>
#include <numeric>
#include <set>                 // std::set — ingest_valuerefs.h flowTokensOf
#include <string>
#include <span>
#include <string_view>
#include <atomic>
#include <thread>
#include <future>              // cli-perf-068: the git ignore probe on a worker (ingest_crawl.h IgnoreProbeSpeculation)
#include <type_traits>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

#ifdef RIPWIRE_FUSE_PROBE
// ── Side-capture walk probe (compile-time opt-in; absent from every shipped build) ────────────────────
// The instrument behind the walk fusion in captureSideFacts. It separates the two things that "one more
// pass" can mean, because only one of them is what the fusion removes:
//   * STREAM POPS  — frames popped off a walk stack. One per node PER WALK, so N back-to-back walks over
//                    the same tree cost N x. This is the tree-streaming cost the fusion attacks.
//   * VISITOR CALLS — per-node matching work for one pass. Fusion does NOT reduce these; a pass still
//                    inspects every node it used to. If these move, a fact was dropped or double-counted.
// Compiled out entirely unless -DRIPWIRE_FUSE_PROBE is on the command line, so the plain/asan/profile
// builds are unaffected. Everything lands on STDERR — stdout is the XML map under a byte-identity gate.
//
//    cmake -S . -B build_probe -DCMAKE_CXX_FLAGS=-DRIPWIRE_FUSE_PROBE && cmake --build build_probe -j
//    TMPDIR=$(mktemp -d) ./build_probe/ripwire <corpus> >/dev/null      # TMPDIR forces a cold parse
namespace fuseprobe
{
// Rust's `impl … for` visitor (captureRustImpls) left the stream in slice 4d (#489): queries/rust/tags.scm reads it now.
enum PassId : int { kInc = 0, kFfi = 1, kRoutes = 2, kBinds = 3, kUses = 4, kPassCount = 5 };
inline const char* const kPassName[] = { "captureIncludes", "captureFfi", "captureRoutes", "captureBindings", "captureUses" };
static_assert( std::size( kPassName ) == kPassCount, "kPassName is indexed by PassId — one name per pass" );

inline thread_local std::uint64_t tlNodes[ kPassCount ] = {};   // visitor calls, this thread, cumulative
inline std::atomic<std::uint64_t> gNodes[ kPassCount ];         // visitor calls per pass, corpus-wide
inline std::atomic<std::uint64_t> gFiles[ kPassCount ];         // files on which the pass saw >=1 node
inline std::atomic<std::uint64_t> gHist[ kPassCount + 1 ];      // files by count of passes that saw a node
inline std::atomic<std::uint64_t> gFilesTotal { 0 };
inline std::atomic<std::uint64_t> gNodesMaxPass { 0 };          // sum of the per-file LARGEST pass = AST-size proxy
inline std::atomic<std::uint64_t> gStreamPops { 0 };            // THE fusion metric: frames popped, all walks

inline void bump( int pass ) noexcept { ++tlNodes[ pass ]; }
inline void pop() noexcept { gStreamPops.fetch_add( 1, std::memory_order_relaxed ); }

struct Dump
{
    ~Dump()
    {
        const std::uint64_t files = gFilesTotal.load();
        std::uint64_t       calls = 0;
        for( int p = 0; p < kPassCount; ++p )
        {
            calls += gNodes[ p ].load();
        }
        rw::emitTo( stderr, "\n[fuseprobe] files_with_a_parsed_tree={}\n", (unsigned long long) files );
        rw::emitTo( stderr, "[fuseprobe] {:<18} {:>13} {:>10} {:>8}\n", "pass", "visitor_calls", "files", "%files" );
        for( int p = 0; p < kPassCount; ++p )
        {
            const std::uint64_t f = gFiles[ p ].load();
            rw::emitTo( stderr, "[fuseprobe] {:<18} {:>13} {:>10} {:7.1f}%\n", kPassName[ p ], (unsigned long long) gNodes[ p ].load(),
                          (unsigned long long) f, files ? 100.0 * double( f ) / double( files ) : 0.0 );
        }
        const std::uint64_t astProxy = gNodesMaxPass.load();
        const std::uint64_t pops     = gStreamPops.load();
        rw::emitTo( stderr, "[fuseprobe] visitor_calls={}  ast_size_proxy(sum of per-file max pass)={}\n",
                      (unsigned long long) calls, (unsigned long long) astProxy );
        rw::emitTo( stderr, "[fuseprobe] STREAM_POPS={}  streams_per_node={:.2f}x  <-- the number fusion moves\n",
                      (unsigned long long) pops, astProxy ? double( pops ) / double( astProxy ) : 0.0 );
        rw::emitRaw( stderr, "[fuseprobe] files by number of passes that SAW a node:\n" );
        for( int k = 0; k <= kPassCount; ++k )
        {
            const std::uint64_t f = gHist[ k ].load();
            if( f != 0 )
            {
                rw::emitTo( stderr, "[fuseprobe]   {} pass{} : {:>10} files ({:5.1f}%)\n", k, k == 1 ? " " : "es", (unsigned long long) f,
                              files ? 100.0 * double( f ) / double( files ) : 0.0 );
            }
        }
        std::fflush( stderr );
    }
};
inline Dump gDump;
}   // namespace fuseprobe
    #define FUSEPROBE_BUMP( p ) ::fuseprobe::bump( ::fuseprobe::p )
    #define FUSEPROBE_POP()     ::fuseprobe::pop()
#else
    #define FUSEPROBE_BUMP( p ) ( (void) 0 )
    #define FUSEPROBE_POP()     ( (void) 0 )
#endif

// ---- tree-sitter grammar entry points (each grammar's OBJECT lib exports one) ----
extern "C"
{
    const TSLanguage* tree_sitter_cpp( void );
    const TSLanguage* tree_sitter_python( void );
    const TSLanguage* tree_sitter_go( void );
    const TSLanguage* tree_sitter_rust( void );
    const TSLanguage* tree_sitter_typescript( void );
    const TSLanguage* tree_sitter_tsx( void );
    const TSLanguage* tree_sitter_swift( void );
    const TSLanguage* tree_sitter_objc( void );
    const TSLanguage* tree_sitter_javascript( void );
    const TSLanguage* tree_sitter_bash( void );
    const TSLanguage* tree_sitter_java( void );
    const TSLanguage* tree_sitter_ruby( void );
    const TSLanguage* tree_sitter_json( void );
    const TSLanguage* tree_sitter_toml( void );
    const TSLanguage* tree_sitter_yaml( void );
    const TSLanguage* tree_sitter_c_sharp( void );
    const TSLanguage* tree_sitter_c( void );
    const TSLanguage* tree_sitter_cuda( void );
    const TSLanguage* tree_sitter_markdown( void );
    const TSLanguage* tree_sitter_php( void );
    const TSLanguage* tree_sitter_lua( void );
    const TSLanguage* tree_sitter_elixir( void );
    const TSLanguage* tree_sitter_dart( void );
    const TSLanguage* tree_sitter_kotlin( void );
    const TSLanguage* tree_sitter_gdscript( void );
    const TSLanguage* tree_sitter_clojure( void );
    const TSLanguage* tree_sitter_proto( void );
    const TSLanguage* tree_sitter_smali( void );
    const TSLanguage* tree_sitter_zig( void );
#ifdef RIPWIRE_HAVE_SYSTEMVERILOG
    const TSLanguage* tree_sitter_systemverilog( void );
#endif
}

// ── the ingest-family sections (2026-08-29 split; ingest() phases followed 2026-08-30) ──────────────
// Each ingest_*.h below is a SECTION of this translation unit, not a library header: it reopens
// `namespace rw` AND the unnamed namespace inside it (one TU, one unnamed namespace), sees every
// #include and grammar entry point above, and is included exactly once, right here — the same
// mechanism as main.cpp's verb-family split, with RIPWIRE_INGEST_TU as the enforcement: any other
// includer is a compile error. Order matters — a later section may call an earlier one (the
// side-capture section calls the metrics section's complexityOf; everything may call the crawl
// section's language table; the four PHASE sections at the bottom — prewarm/parsepool/docpass/model,
// the named stages of ingest() itself — call into everything above them, and parsepool calls
// prewarm's install helper). The --match/--lint tail (ingest_astquery.h) is rw-level rather than
// unnamed and is included at the very END of this file, exactly where its content sat before the
// split.
#define RIPWIRE_INGEST_TU 1
#include "ingest_crawl.h"
#include "ingest_cache.h"
#include "ingest_metrics.h"
#include "handlershape.h"   // --quality-delta's handler/placeholder shapes — AstWalk::HandlerShapes rides the shared file walk (reads nodeTextOf above)
#include "ingest_relations.h"
#include "ingest_jsimports.h"
#include "infra/mdslug.h"      // mdSlugOf — shared with graph.h (the cross-file link bind)
#include "ingest_docs.h"
#include "ingest_rest.h"
#include "ingest_names.h"
#include "ingest_binds.h"
#include "ingest_inert.h"
#include "ingest_elixir.h"
#include "ingest_clojure.h"
#include "ingest_smali.h"       // Smali (#596): the class->signature key and the method body start
#include "ingest_ruby.h"      // Ruby Rails/DSL capture lane (schema columns, Jbuilder typing, factories, class-side DSL walks) - carved verbatim 2026-10-12
#include "ingest_importcap.h"
#include "ingest_valuerefs.h"
#include "ingest_rustslots.h"   // FN-SLOT part 2: Rust's slot-join records (callSide ParenFieldCall)
#include "ingest_sidecap.h"
#include "ingest_rustmacroargs.h"   // RUST-MACRO-ARGS: the calls written inside a Rust macro invocation's arguments
#include "ingest_prewarm.h"
#include "ingest_parsepool.h"
#include "ingest_docpass.h"
#include "ingest_model.h"


namespace rw
{

// ---- index-identity disclosure (declared in ingest.h; contract and motivation there) ----
// Two thin exports out of this TU's unnamed namespace, so `--doctor` reads the SAME constants the cache
// guard is compiled against and runs the SAME openCacheFrame the read path runs. Nothing here parses, so
// both are safe to call from doctor's pre-ingest phase.
CacheIdentity cacheIdentity() noexcept
{
    CacheIdentity id;
    id.cacheVersion  = kCacheVersion;
    id.parserVer     = kBuildParserVer;
    id.artifactArch  = kArtifactArch;
    return id;
}

const char* cacheArtifactVerdict( const std::string& path )
{
    return cacheRejectName( inspectCacheArtifact( path ) );
}

// Every prefix a cwd-spelled selector path can carry before its root-relative part (IngestResult::crawlRootPrefixes), in
// the order selectorRootTail tries them: the root as typed, the root relative to the cwd, the root's absolute spellings.
// $PWD is trusted only when its realpath IS getcwd, so a stale inherited PWD is ignored; a spelling that cannot be
// computed is left out, never guessed. Lexical throughout, apart from the one realpath of the root and of $PWD.
static std::vector<std::string> selectorRootPrefixes( const std::string& root )
{
    const auto normal = []( const std::filesystem::path& p ) {
        std::string s = p.lexically_normal().string();
        while( s.size() > 1 && s.back() == '/' ) { s.pop_back(); }
        return s;
    };
    std::vector<std::string> out;
    const auto add = [ & ]( std::string s ) {
        if( !s.empty() && std::find( out.begin(), out.end(), s ) == out.end() ) { out.push_back( std::move( s ) ); }
    };
    const std::filesystem::path rootPath( root.empty() ? std::string( "." ) : root );
    add( normal( rootPath ) );   // as typed: "test/fixture", "../repo", "/abs/repo", "."
    char cwdBuf[ PATH_MAX ];
    const char* const cwd = os::getcwd( cwdBuf, sizeof( cwdBuf ) );
    std::vector<std::string> cwds;   // the cwd's absolute spellings: logical first
    if( cwd != nullptr )
    {
        const char* const pwd = std::getenv( "PWD" );
        char pwdBuf[ PATH_MAX ];
        if( pwd != nullptr && pwd[0] == '/' && os::realpath( pwd, pwdBuf ) != nullptr && std::strcmp( pwdBuf, cwd ) == 0 )
        {
            cwds.push_back( normal( pwd ) );
        }
        cwds.push_back( normal( cwd ) );
    }
    std::vector<std::string> absolutes;
    if( rootPath.is_absolute() )
    {
        absolutes.push_back( normal( rootPath ) );
    }
    for( const std::string& c : cwds )
    {
        if( !rootPath.is_absolute() ) { absolutes.push_back( normal( std::filesystem::path( c ) / rootPath ) ); }
    }
    char realBuf[ PATH_MAX ];
    if( os::realpath( os::path_arg( rootPath ).c_str(), realBuf ) != nullptr )
    {
        absolutes.push_back( normal( realBuf ) );
    }
    for( const std::string& a : absolutes )
    {
        for( const std::string& c : cwds )
        {
            if( a == c )
            {
                add( "." );
            }
            else if( a.size() > c.size() + 1 && a.compare( 0, c.size(), c ) == 0 && ( c == "/" || a[ c.size() ] == '/' ) )
            {
                add( a.substr( c == "/" ? 1 : c.size() + 1 ) );   // the root relative to the cwd
            }
        }
    }
    for( std::string& a : absolutes )
    {
        add( std::move( a ) );
    }
    return out;
}

// The warm snapshot's TREE KEY (warmsnap.h): every crawled file's root-relative path and content hash. A file the parse
// pool left unhashed (a document the doc pass reads, a nest-refused or unreadable file) is digested here, and — because
// that read is later than the one the model came from — only trusted when the file is old enough that no change can
// hide between the two (the racy rule). A document's extracted text is keyed too: a bridge format's text depends on
// whether markitdown ran, not on the bytes alone.
static void keyWarmSnapshot( warmsnap::Session& snap, const IngestResult& result, std::string_view rootDir, const IngestFileScan& scan )
{
    PROFILE_SCOPE_DESCRIBE( "ingest: warm snapshot tree key" );
    std::vector<std::uint64_t> extra;
    bool                       pinned = !result.memoryStop.isSet();
    for( std::uint32_t f = 0; f < result.files.size(); ++f )
    {
        const auto text = result.docText.find( f );
        if( text != result.docText.end() )
        {
            extra.push_back( f );
            extra.push_back( depwatch::digest64( text->second ) );
        }
        if( scan.hash[ f ] != 0 )
        {
            continue;
        }
        const warmsnap::StatSig          before = warmsnap::statSig( result.files[ f ].c_str(), true );
        const std::optional<std::string> bytes  = docparse::detail::readWholeFile( result.files[ f ] );
        const long long                  racyFrom = snap.startNs - warmsnap::kRacySlackNs;
        pinned = pinned && before.mtimeNs < racyFrom && before.ctimeNs < racyFrom && before == warmsnap::statSig( result.files[ f ].c_str(), true );
        extra.push_back( f );
        extra.push_back( bytes ? depwatch::digest64( *bytes ) : depwatch::kAbsent );
    }
    warmsnap::setTreeKey( snap, result.files, rootDir, scan.hash, extra, pinned );
}

// The stored model for a tree replayTree() just vouched for, or false with `result` holding the crawl alone, as before.
static bool loadWarmModel( warmsnap::Session& snap, IngestResult& result )
{
    const auto refuse = [ & ]( warmsnap::Why why ) noexcept
    {
        snap.modelWhy = why;
        snap.refuse( why );
        return false;
    };
    if( snap.modelSection.empty() )
    {
        return refuse( warmsnap::Why::NoSection );
    }
    if( !warmsnap::sectionIntact( snap, warmsnap::Sec::Model ) )
    {
        return refuse( warmsnap::Why::Checksum );
    }
    // The blob this model was built from IS the blob that named the file this section came out of (warmsnap.h kVersion 2:
    // the name carries the blob's identity, ingest_cache.h cacheBlobIdentity). Deleted, rewritten by another
    // configuration, or replaced by a run that re-parsed: in every case this run resolves a different name, or none, and
    // there is nothing here to serve. That used to be a stat signature of the blob stored in the section and compared
    // here — a field that could be wrong about the binding, where the name cannot be.
    warmsnap::BlobFacts blob;
    if( const warmsnap::Why richRefused = warmsnap::richSectionWhy( snap ); richRefused != warmsnap::Why::Ok )
    {
        snap.richWhy = richRefused;
        return refuse( richRefused );
    }
    if( !warmsnap::readModel( snap.modelSection, snap.richView ? snap.richSection : std::string_view{}, result, blob ) || ( snap.richView && !warmsnap::readRich( snap.richSection, result ) ) )
    {
        IngestResult crawl;   // a section that does not parse leaves nothing of itself behind
        crawl.files             = std::move( result.files );
        crawl.crawlRoot         = std::move( result.crawlRoot );
        crawl.crawlRootPrefixes = std::move( result.crawlRootPrefixes );
        crawl.skippedOversize   = std::move( result.skippedOversize );
        const bool reread = warmsnap::replayTree( snap, crawl );   // crawlSkips was overwritten by the model's: take the crawl's own again
        result      = std::move( crawl );
        return reread ? refuse( warmsnap::Why::Checksum ) : refuse( warmsnap::Why::TreeMoved );
    }
    snap.modelLoaded  = true;
    snap.modelWhy     = warmsnap::Why::Ok;
    snap.richLoaded   = snap.richView;
    snap.richWhy      = snap.richView ? warmsnap::Why::Ok : snap.richWhy;
    snap.treeKey      = snap.fileTreeKey;   // the tree the file was keyed on is the tree replayTree found
    snap.treeKeyValid = true;
    if( std::getenv( "RIPWIRE_CACHE_STATS" ) != nullptr )   // the parse pool's line, for the run it did not have to make
    {
        rw::emitTo( stderr, "ripwire: cache-stats reparsed=0 reused={} files={} cached_records={} blob_entries={} warm_growths=0 parse_threads=0\n", result.files.size(), result.files.size(),
                    blob.cachedRecords, blob.blobEntries );
    }
    return true;
}

// The blob facts a recorded model replays on a served run (RIPWIRE_CACHE_STATS), or nullopt when the model may not be recorded
// at all: a tree holding a bridge document whose text is markitdown's or a cached extraction's. One root of a multi-root run
// hands them to the workspace session (warmsnap_workspace.h), which records the merged model under every root's.
static std::optional<warmsnap::BlobFacts> recordableBlobFacts( const warmsnap::Session& snap, const IngestResult& result, const CacheLoadStats& cacheStats,
                                                               const CacheSaveFacts& saved )
{
    const bool parsed = result.reparsedFiles != 0;
    // a run that parsed replays the blob it published (every record of this crawl); one that parsed nothing, the blob it read
    warmsnap::BlobFacts facts = parsed ? warmsnap::BlobFacts{ saved.ownRecords, saved.entries, {} }
                                       : warmsnap::recordedBlobFacts( snap, cacheStats.recordsRead, cacheStats.blobEntries, result.files.size() );
    for( std::uint32_t f = 0; f < result.files.size(); ++f )
    {
        if( docparse::docKindOf( lowerExtensionOf( result.files[ f ] ) ) != docparse::DocKind::Markitdown )
        {
            continue;
        }
        // a bridge document: its text is markitdown's, or a cached extraction's. Only "neither exists" is a fact a later run can re-check cheaply.
        const std::optional<std::string> bytes = docparse::detail::readWholeFile( result.files[ f ] );
        if( !bytes || result.docText.find( f ) != result.docText.end() || docparse::markitdownMayRun() )
        {
            return std::nullopt;
        }
        facts.bridgeBlobs.push_back( quality::resolveCacheBlobPath( quality::cacheDirLadder(), std::format( "ripwire-docmd-{:016x}.bin", fnv1a64( *bytes ) ) ) );   // docTextViaBridgeCache's name
    }
    if( !warmsnap::bridgeDocsStillEmpty( facts.bridgeBlobs ) )
    {
        return std::nullopt;
    }
    return facts;
}

// Store the model this run assembled. Not for a tree with a bridge-extracted document.
// RECORD-FIRST (#729 stage 2): a run that parsed records too, so the NEXT call is served, after an edit as after the
// first run (warmsnap.h recordsWhatItBuilt). The cache-stats facts a served run replays are then the blob this run
// published: every record of this crawl, and the entries the blob holds. A run whose blob write failed records nothing
// (no facts to replay), and RIPWIRE_NO_RECORD_FIRST=1 restores the edit rule.
static void recordWarmModel( warmsnap::Session& snap, const IngestResult& result, const CacheLoadStats& cacheStats, const CacheSaveFacts& saved )
{
    // an intact MODEL for this tree is already on disk (a racy-window run that did not load it still checks its digest,
    // so a corrupt one is replaced on this run rather than the next)
    const bool stored = snap.fileOk && snap.fileTreeKey == snap.treeKey && !snap.modelSection.empty() && snap.modelWhy != warmsnap::Why::Stale &&
                        warmsnap::sectionIntact( snap, warmsnap::Sec::Model );
    const bool parsed = result.reparsedFiles != 0;
    snap.blobUnpublished = parsed && !saved.written;   // buildGraphRecorded reads it: neither MODEL nor GRAPH is filed under a blob this run did not write
    if( ( stored && warmsnap::richStoredFor( snap ) ) || !warmsnap::mayStoreBuilt( snap, result.reparsedFiles, result.memoryStop.isSet() ) || snap.blobUnpublished )   // the edit rule: warmsnap.h recordsWhatItBuilt
    {
        return;
    }
    if( stored )
    {
        warmsnap::recordWarmRich( snap, result );   // the lean MODEL is on disk; a rich run that had none of its own rows adds them
        return;
    }
    const std::optional<warmsnap::BlobFacts> facts = recordableBlobFacts( snap, result, cacheStats, saved );
    if( !facts )
    {
        return;
    }
    warmsnap::recordSection( snap, warmsnap::Sec::Model, [ & ]( warmsnap::Out& o ) { warmsnap::writeModel( o, result, *facts ); } );
    warmsnap::recordWarmRich( snap, result );
}

// MULTIROOT-WARMSNAP: the warm snapshot's options key for one root (warmsnap.h optionsKeyOf, before the --ignore-tests view),
// computed exactly as ingest() computes it, so a multi-root run can key one snapshot on every root before any ingest runs.
std::uint64_t warmSnapOptionsKey( std::string_view rootDir, const std::vector<std::string>& excludes, std::size_t maxFileBytes, std::string_view excludeLabel,
                                  bool respectGitignore )
{
    return warmsnap::optionsKeyOf( rootDir, excludes, maxFileBytes == 0 ? kDefaultMaxFileBytes : maxFileBytes, excludeLabel, respectGitignore,
                                   kCacheVersion * 100000u + kBuildParserVer, tlIngestWantsConstructHits, tlCrawlTreeAllTracked );
}

std::optional<std::uint64_t> warmSnapBlobIdentity( const std::string& blobPath )
{
    return cacheBlobIdentity( blobPath );
}

IngestResult ingest( const char* rootDir, const std::vector<std::string>& excludeSubstr, std::string_view cacheFile,
                     std::size_t maxFileBytes, bool captureValueUses, std::string_view excludeLabel, bool respectGitignore,
                     IngestLayout )
{
    PROFILE_SCOPE_DESCRIBE( "ingest: total (crawl + parse + model)" );
    // Cheap (one default row per family serialized) and runs once per invocation — catches a
    // writer whose default row changed size without updating its kMin*RecordBytes constant immediately
    // in any debug/ASan run, before it can silently weaken the cache record-count bounds check.
    verifyCacheRecordMinimaTripwire();

    IngestResult result;
    // A4-F17 said the root is a runtime-falsifiable input, and its CONTENT is: the crawl below degrades on a root that does
    // not exist or cannot be read. Its POINTER is not: every caller hands a std::string's c_str() or an argv entry behind an
    // argc check (main.cpp, mcpverbs.h, mcpindex.h, quality.h, dmm.h, mergescout.h, editpreview.h, tsprobe.cpp and the
    // test harnesses, traced 2026-09-19), so a null here is a caller bug, which EXPECTS blames.
    EXPECTS( rootDir != nullptr, "ingest: the caller passes a root path, never null" );

    // a zero/absurd ceiling would silently crawl nothing — clamp to the default (degrade, never trap).
    if( maxFileBytes == 0 )
    {
        maxFileBytes = kDefaultMaxFileBytes;
    }

    // SLOTREG (verbfs_slotreg.h): no IngestResult is a vouched-for model until this call says which one it returns
    verbfs::slotreg::forgetModel();

    // #350 layer 3: one memory watch for this ingest, shared by the crawl and the parse pool (memguard.h)
    memguard::Watch memWatch;

    // cli-perf-068: the git ignore probe runs beside the walk and the cache load, on the previous call's answer, and is
    // checked against this call's own answer before the parse pool (ingest_crawl.h IgnoreProbeSpeculation). No sidecar
    // under --no-cache: the probe then runs inside the crawl, as it always did.
    IgnoreProbeSpeculation ignoreSpeculation( !cacheFile.empty() );

    // The warm snapshot (warmsnap.h), when main() armed one for this call and a cache file names the blob it is derived
    // from. Which snapshot that is depends on the blob's identity, so a run with no readable blob has none to read —
    // it still records at the end, under the identity of the blob it leaves behind.
    warmsnap::Session* const snap = cacheFile.empty() ? nullptr : warmsnap::tlSession;
    if( snap != nullptr && snap->workspacePart )
    {
        // MULTIROOT-WARMSNAP: one root of a multi-root run (warmsnap_workspace.h). Its TREE record came out of the workspace's
        // file; this ingest replays or records the crawl and pins the tree key, and the workspace session stores the merged
        // model. No VERB-FS arming: those records answer for one root's index, and a workspace has none.
        snap->blobPath   = std::string( cacheFile );
        snap->startNs    = wallClockNs();
        snap->rootKey    = quality::cacheRootKeyHex( rootDir );
        snap->optionsKey = warmSnapOptionsKey( rootDir, excludeSubstr, maxFileBytes, excludeLabel, respectGitignore );
        snap->richView   = captureValueUses;
        snap->coldBlob   = !cacheBlobIdentity( snap->blobPath ).has_value();
    }
    else if( snap != nullptr )
    {
        snap->blobPath   = std::string( cacheFile );
        snap->startNs    = wallClockNs();
        snap->rootKey    = quality::cacheRootKeyHex( rootDir );   // the field the cache-dir sweep pins a root's whole family by
        verbfs::arm( rootDir, snap->rootKey );                     // the same run, root and cache directory (src/verbfs.h)
        verbfs::armQMetrics();                                     // ... where that armed: the QMetrics / purity record (src/verbfs_qmetrics.h)
        verbfs::slotreg::arm();                                    // its SLOTREG seams, where VERB-FS armed (src/verbfs_slotreg.h)
        snap->optionsKey = warmsnap::viewKeyOf( warmSnapOptionsKey( rootDir, excludeSubstr, maxFileBytes, excludeLabel, respectGitignore ), snap->ignoreTests );
        snap->richView   = captureValueUses;   // OPENCLAW-SNAP: one snapshot for both classes; a rich run also reads and writes MODEL-RICH
        if( const std::optional<std::uint64_t> blobId = cacheBlobIdentity( snap->blobPath ) )
        {
            snap->path = warmsnap::snapshotPath( snap->rootKey, snap->optionsKey, *blobId );
        }
        warmsnap::openSnapshot( *snap );
    }

    // 1) deterministic crawl -> sorted file list (this list IS result.files / the fileId space). A lambda because a lost
    //    ignore speculation runs it a second time, on git's fresh answer (below, before the parse pool).
    const auto crawlInto = [ & ]()
    {
        PROFILE_SCOPE_DESCRIBE( "ingest: crawl (collectSources)" );
        if( snap != nullptr )
        {
            snap->capture = warmsnap::TreeCapture{};
            snap->capture.on = true;
        }
        auto [ crawledPaths, oversizeSkipped, taxonomySkips ] = collectSources( rootDir, excludeSubstr, maxFileBytes, excludeLabel, respectGitignore, &memWatch,
                                                                                &ignoreSpeculation, snap != nullptr ? &snap->capture : nullptr );
        result.files           = std::move( crawledPaths );
        // #228: record the root once, for rootRelPath (model.h). A directory crawl joins it onto every path; a
        // single-file root IS its one path, so the root-relative view anchors at that file's directory instead.
        const std::string_view rootArg( rootDir );
        result.crawlRoot = rootArg;
        if( result.files.size() == 1 && result.files.front() == rootArg )
        {
            const std::size_t lastSlash = rootArg.rfind( '/' );
            result.crawlRoot = ( lastSlash == std::string_view::npos ) ? std::string_view{} : rootArg.substr( 0, std::max<std::size_t>( lastSlash, 1 ) );
        }
        result.crawlRootPrefixes = selectorRootPrefixes( result.crawlRoot );   // #281: a selector typed from the cwd (graph.h selectorRootTail)
        result.skippedOversize = std::move( oversizeSkipped );
        result.crawlSkips      = std::move( taxonomySkips );   // §L1: excluded / unsupported-ext / unindexed exts
        if( memWatch.tripped() )
        {
            result.memoryStop.limitBytes = memWatch.hardBytes();
            if( memWatch.trippedByPressure() )
            {
                DISCLOSE( result.memoryStop, MemoryStop::DisclosureWhy::CrawlUnderPressure, "ingest: the memory guard stopped the crawl — files= is what it saw, a floor of the tree" );
            }
            else
            {
                DISCLOSE( result.memoryStop, MemoryStop::DisclosureWhy::CrawlOverLimit, "ingest: the memory guard stopped the crawl — files= is what it saw, a floor of the tree" );
            }
        }
    };
    // A snapshot whose every watched path still carries its recorded signature IS the crawl's answer: no directory is read
    // and no git child starts (the speculation below then has nothing pending, so it stands).
    const bool crawlReplayed = snap != nullptr && warmsnap::replayTree( *snap, result );
    if( crawlReplayed )
    {
        // where THIS process stands (its cwd and $PWD), which the options key no longer names (warmsnap.h optionsKeyOf):
        // the replayed tree's own prefixes were the recording process's, so a cwd-relative selector is resolved afresh
        result.crawlRootPrefixes = selectorRootPrefixes( result.crawlRoot );
        // the crawl's escaped-root disclosure, replayed: the walk that refused those links is not run, and its one-per-site trace
        // (a dev build's stderr line) would otherwise depend on whether this call was served (WARMTREE-DISCLOSE-REPLAY). The SAME
        // site runs on a scratch sink, so the line is byte for byte the crawl's; the replayed count stays the recorded one.
        if( result.crawlSkips.escapedFiles > 0 )
        {
            CrawlSkips scratch;
            recordRootEscape( scratch, std::string{}, {} );
        }
    }
    if( !crawlReplayed )
    {
        crawlInto();
    }
    else if( !snap->workspacePart && loadWarmModel( *snap, result ) )   // a workspace root's model is the workspace session's
    {
        warmsnap::refreshServedMtime( *snap );   // the sweep dates this root by its last served run (CACHE-KEY)
        memstats::mark( "model" );   // the model at rest, as the build path marks it
        verbfs::slotreg::noteModel( result, *snap );   // the model the snapshot served
        warmsnap::modelProbe( result );                // test seam: the served model's reference order
        return result;
    }

    // Win 1 (PERF.md P1) — lazy grammar compilation: load the cache FIRST, then compile only the
    // grammars needed by cache-miss files (new or hash-changed). On a fully-warm zero-change run,
    // zero grammars need compiling → ~70ms saved (72% of warm canyon). On a partial-change run,
    // only the grammars touched by changed files are compiled (typically 1 for a single .cpp edit).
    //
    // Implementation: a pre-pass reads+hashes each file and checks against the loaded cache;
    // misses mark their grammar. Hashes are stored so the parse pool reuses them (no double-read).
    // The constraint: compiledQueryCache() is single-writer and worker reads happen only after the ready gate
    // opens. Cold query compilation is launched before the parse pool; the main thread installs the shared
    // cache and notifies workers while they are already doing parse-side work.

    // incremental: load the content-hash cache BEFORE the prewarm. Empty cacheFile ⇒ full parse.
    // scan.hash: pre-sized to nfiles here (0 = not yet hashed); the prewarm miss-detection pass
    // populates entries for files it reads; the parse pool fills the rest during normal processing.
    // A4-P7: cacheStats.blobWriteNs is the loaded blob's own mtime — the racy-rule reference for the
    // warm-run stat-gate. -1 (no/rejected cache) makes every stat check see a racy entry → always
    // read+hash (safe). v15: result.files is passed in because the blob's offset table lets the load
    // deserialise ONLY the records for the files THIS crawl asked for — a wider configuration's blob is
    // never walked past its table (docs/EVALS.md, the offset-table retry).
    // The [grammar][field] TSFieldId table (src/infra/fieldid.h), filled before ANY thread exists. Every
    // AST walk downstream — the parse pool, --slice, --lint, the preprocessor reader — reads it lock-free.
    warmFieldIdTable();

    CacheLoadStats cacheStats;
    CacheRecords cache =
        cacheFile.empty() ? CacheRecords{} : loadCache( std::string( cacheFile ), rootDir, result.files, cacheStats );
    // per-fileId scan arrays (language classify + hash/stat-gate + health slots) — ingest_prewarm.h
    IngestFileScan scan = makeFileScan( result.files );

    // The ignore speculation is decided HERE: nothing past this point has run on the crawl's file list but the cache load
    // and the scan arrays, and both are redone. A lost speculation (the previous call's ignore answer differs from git's
    // answer for this call) re-walks on the fresh answer; the crawl's memory stop is re-armed and re-recorded with it.
    if( !ignoreSpeculation.crawlStands() )
    {
        result.memoryStop = MemoryStop{};
        memWatch.rearmForParse();   // clears the crawl's stop flags: the second walk is measured on its own
        crawlInto();
        cacheStats = CacheLoadStats{};
        cache      = cacheFile.empty() ? CacheRecords{} : loadCache( std::string( cacheFile ), rootDir, result.files, cacheStats );
        scan       = makeFileScan( result.files );
    }
    ENSURES( scan.lang.size() == result.files.size(), "the scan arrays describe the crawl the parse pool will read" );
    if( snap != nullptr && !crawlReplayed )
    {
        warmsnap::recordTree( *snap, result, canonicalCrawlRoot( rootDir ), respectGitignore );   // the crawl that stands, its paths stat'd
    }
    const long long cacheWriteNs = cacheStats.blobWriteNs;

    // lazy tags.scm prewarm: detect the cache-miss set (prefilling scan.hash/stat), launch the async
    // grammar compiles, and hand the compile/ready state to the parse pool via `prewarm` (ingest_prewarm.h).
    scan.wantConstructHits = tlIngestWantsConstructHits;   // QD-CONSTRUCTS-AT-INGEST: read once, on the caller's thread, before the miss set
    QueryPrewarm   prewarm;
    prewarmTagsQueries( result.files, cache, cacheWriteNs, scan, prewarm );

    // 2) the parallel parse pool — per-thread accumulators, cache-hit reuse, hostile-input guards,
    //    the pending-parsed-tree overlap with the async query compile, the install/gate-open moment,
    //    the deterministic merge, and the dirty-gated saveCache (ingest_parsepool.h).
    // A crawl the guard stopped is still parsed, under the parse's own (higher) line: the crawl line — an eighth of the
    // limit — is what leaves the parse that room (memguard.h).
    memWatch.rearmForParse();
    CacheSaveFacts saved;
    RawFacts       raw = runParsePool( result, rootDir, cacheFile, captureValueUses, cache, cacheStats, scan, prewarm, &memWatch, &saved );

    // The warm plan is only needed by the parse pool, which has already released it (WARM-DIRECT: the blob closes and its
    // per-file table is freed at the pool join); this covers the paths that never reach the pool.
    cache.release();

    result.fileHealth = std::move( scan.health );   // §L1: after saveCache, before the (unmeasured) doc pass
    collectNestRefusals( scan, result );             // the nesting guards' refusals, as --skipped rows (ingest_prewarm.h)
    collectExtractPartials( scan, result );          // files whose facts came back partial, as --skipped rows (ingest_prewarm.h)

    // #157: the EXACT per-file twin of the (capped) rows collectNestRefusals just wrote, so a caller that needs
    // "was THIS fileId refused" (the --match/--pattern/--lint structural-query walk, ingest_astquery.h) can ask
    // an O(1) array instead of re-running the prescan or scanning a possibly-truncated row list. Cheap: one byte
    // per file, filled once, right beside the row collection it mirrors.
    result.nestRefusedFile.assign( scan.nestRefusedBytes.size(), 0u );
    for( std::size_t nestFileId = 0; nestFileId < scan.nestRefusedBytes.size(); ++nestFileId )
    {
        result.nestRefusedFile[ nestFileId ] = scan.nestRefusedBytes[ nestFileId ] != 0 ? 1u : 0u;
    }
    // ENSURES, not a degrade: every reader of nestRefusedFile (ingest_astquery.h's structural-query walk)
    // bounds-checks it defensively against a SHORTER-than-files array from an older/lean IngestResult, but
    // THIS ingest path must always hand back one flag per crawled file — a silent short array here would
    // turn every one of those defensive checks into a silent "never refused" for every file past its end.
    ENSURES( result.nestRefusedFile.size() == result.files.size(), "ingest: nestRefusedFile must be sized one entry per crawled file" );

    // ── doc post-pass (P1-B): every collected document file (notebook/html/csv/…) becomes a docText
    //    override + one whole-file Section node — parallel extract, deterministic ascending-fileId merge
    //    (ingest_docpass.h, with the markitdown-bridge byte cache).
    if( !result.memoryStop.parseCut )   // #350: a stopped parse runs no second parse
    {
        runDocPostPass( result, raw.defs, !cacheFile.empty(), captureValueUses );
    }
    if( snap != nullptr )
    {
        keyWarmSnapshot( *snap, result, rootDir, scan );
    }

    PROFILE_SCOPE_DESCRIBE( "ingest: build model (dedup + symbols/refs)" );

    // 3a) dedup definitions — overlapping tags patterns collapse to one node per real symbol (ingest_model.h)
    dedupRawDefs( raw.defs );

    // 3a-bis) same-FILE decl/def collapse (ObjC only) — @interface decl vs @implementation def (ingest_model.h)
    collapseObjCDeclDefs( raw.defs );

    // 3a-ter) member-variable round: FIELD defs leave the symbol universe here (IngestResult::fields side table)
    std::vector<RawDef> fieldDefs = partitionFieldDefs( raw.defs );
    assignFields( result, fieldDefs );

    // 3a-quater) module-scope owners (#60) — one synthetic whole-file def per file whose top-level
    //    statements or anonymous callback bodies hold a call, so those calls have a caller node to hang an
    //    edge on. Runs AFTER the parse cache is released, so no cached record format changes and a warm run
    //    mints exactly what a cold run does (ingest_model.h).
    mintModuleScopeOwners( result, raw.defs, raw.refs );

    // 3b) assign Symbol ids in (fileId, line, name) order + the rich-ingest lex-stats CSR (ingest_model.h)
    assignSymbols( result, raw.defs, captureValueUses );

    // 4) attribute each reference to its enclosing definition (innermost span containing it) — the
    //    per-file DefSpanIndex + DefSweep cursor every fact family below shares (ingest_model.h).
    DefSpanIndex spanIndex = buildDefSpanIndex( result, raw.defs );

    // 4a) extent honesty — the containment rules over the same sorted spans; bits land on Symbol::extentSuspect.
    markExtentSuspects( result, raw.defs, spanIndex );

    // references: order a uint32 index permutation (radix by startByte), then MOVE each RawRef's strings
    // into its Reference while the shared sweep attributes fromSymbol (ingest_model.h; it spends refOrder).
    std::vector<std::uint32_t> refOrder = orderReferences( raw.refs, result.files.size() );
    emitReferences( result, raw.refs, refOrder, spanIndex );
    std::vector<std::uint32_t>().swap( refOrder );
    std::vector<RawRef>().swap( raw.refs );
    dropFieldDefinitionSites( result, fieldDefs );   // member-variable round: a field's defining assignment is not a use of it
    std::vector<RawDef>().swap( fieldDefs );

    // Symbol names/scopes and the definition spans have been transferred to the model/index; the raw definition
    // object array is no longer read after this point.
    std::vector<RawDef>().swap( raw.defs );

    // P2-D Rule 2 bindings, A4-R5 FFI aliases, B6.3 route defs/uses — each in its deterministic total
    // order, span-attributed families over the same DefSpanIndex (ingest_model.h).
    emitBindings( result, raw.binds, spanIndex );
    std::vector<RawBind>().swap( raw.binds );
    retargetRustMacroAliases( result );   // RUST-MACRO-PATH: `define_rejection!` through `use … as define_rejection;` names the macro

    result.includes = std::move( raw.incs );   // physical dependencies (#include / import), for --deps
    result.constOpens = std::move( raw.constOpens );   // parser version 82: Ruby class/module opens → resolve.h's constant index
    result.prunedLex = std::move( raw.prunedLex );     // MINIFIED-NEUTRAL: the dropped minified-line defs' corpus statistics (lexical.h)
    // QD-CONSTRUCTS-AT-INGEST: the --quality-delta construct hits of every file the pool parsed or read from its record.
    // A memory-cut parse left files without them, and so did a pool that ran without the pass (ingest.h
    // WantConstructHits) or carried a record that lacked it: then it hands back no claim and the reader re-parses.
    const bool everyFileKnown    = std::ranges::find( scan.constructsKnown, std::uint8_t( 0 ) ) == scan.constructsKnown.end();
    result.constructHits         = std::move( raw.constructs );
    result.constructHitsForFiles = !result.memoryStop.parseCut && everyFileKnown ? result.files.size() : SIZE_MAX;

    emitBindingAliases( result, raw.ffis );
    emitRouteDefs( result, raw.routeDefs );
    emitRouteUses( result, raw.routeUses, spanIndex );
    std::vector<RawRouteUse>().swap( raw.routeUses );

    // No later model pass needs the containment index. Drop it before the macro/shadow passes, which operate on
    // the assembled result and can otherwise overlap its storage with a dead span table.
    spanIndex = DefSpanIndex{};

    // macro-edges round: the corpus-wide role="macro" retag (model.h). AFTER the model is assembled and
    // AFTER saveCache (which stores the per-file truth, role=Call) — a #define added in one file must
    // re-judge every OTHER file's cached call sites on the next run, so the retag can never be persisted.
    {
        PROFILE_SCOPE_DESCRIBE( "ingest/build-model: macro retag (corpus-wide post-pass)" );
        retagMacroCallReferences( result );
    }

    // r9 shadow suppression (model.h): a reference inside a function whose LOCAL declarations bind the same
    // name as a variable belongs to the local, not to any same-named indexed symbol — erase it here, the one
    // choke point BOTH consumers sit downstream of (--uses reads result.references; buildGraph resolves call
    // edges from them), so the false --uses rows and the false call edge die in the same pass. AFTER the
    // macro retag (role="macro" is preprocessor evidence and stays) and AFTER saveCache (per-file truth is
    // persisted unsuppressed; the collision gate depends on the whole corpus' symbols, so the judgment can
    // never be cached per-file — same reasoning as the retag above).
    {
        PROFILE_SCOPE_DESCRIBE( "ingest/build-model: shadow suppression (r9 post-pass)" );
        suppressShadowedReferences( result );
    }

    // PY-PROPERTY-READ (ingest_binds.h dropReadsOfNoProperty): an attribute read whose name no property getter in the corpus carries
    // cannot be a getter call — erased at the same choke point and for the same reason as the two passes above.
    dropReadsOfNoProperty( result );

    if( snap != nullptr && snap->workspacePart )
    {
        // one root of a multi-root run: what the workspace session needs to record the merged model (warmsnap_workspace.h)
        snap->blobUnpublished = result.reparsedFiles != 0 && !saved.written;
        snap->partFacts       = recordableBlobFacts( *snap, result, cacheStats, saved );
        snap->partFiles       = result.files.size();
    }
    else if( snap != nullptr )
    {
        // The snapshot is named after the blob, and the parse pool above has published the blob this run leaves behind
        // (saveCache, for a run that re-parsed or grew a record). Re-read its identity so what this run records is found
        // by the NEXT run rather than filed under the blob this one opened. No readable blob: nothing is recorded.
        const std::optional<std::uint64_t> blobId = cacheBlobIdentity( snap->blobPath );
        snap->path = blobId ? warmsnap::snapshotPath( snap->rootKey, snap->optionsKey, *blobId ) : std::string{};
        recordWarmModel( *snap, result, cacheStats, saved );
        verbfs::slotreg::noteModel( result, *snap );   // the model this run recorded, when it recorded one
        warmsnap::modelProbe( result );                // test seam: the built model's reference order
    }
    memstats::mark( "model" );   // M0 MEM-STATS: the model at rest, what buildGraph's side tables stack on (src/memstats.h)
    if( result.memoryStop.isSet() )
    {
        memguard::recordStop();   // #350: the caller must answer for this partial ingest (memguard.h, the backstop)
    }
    return result;
}
}   // namespace rw

// The --match/--lint tail: rw-level query services, a SECTION of this same TU (see the split note
// at the top). Included last, exactly where its content sat before the 2026-08-29 split.
#include "ingest_astquery.h"
// rw::wrappedDeclStart (declwrap.h): where a declaration starts, wrapper prefix included. After ingest_astquery.h: it asks
// sliceGrammarForFile for the grammar.
#include "ingest_declwrap.h"
