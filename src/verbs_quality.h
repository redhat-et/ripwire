#pragma once
#if !defined( RIPWIRE_MAIN_TU )
#error "verbs_quality.h is a SECTION of src/main.cpp's translation unit - include it only from main.cpp (see the verb-family split note there)"
#endif

#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include <string_view>       // %.*s (precision, pointer) collapses to one view
#include "epmanifest.h"       // D1: collectManifestsAbove — the entry-point targets a setup.cfg / pyproject.toml names (unindexed by the crawl)
#include "forunused.h"        // forUnusedOn: --dead-code=PATH names the table only when the table is on
#include "infra/namesplit.h"  // afterLast — an entry-point target's attribute after its last dot
#include "infra/shquote.h"    // shSingleQuote: the --ack-only hint, paste-safe as printed
#include "infra/sortutil.h"   // svLess: the explicit byte order the test-only name vetting sorts by (portablebuildcheck #6)
#include "significance.h"     // SIG-0: RIPWIRE_QD_EVIDENCE=dump — the per-row evidence side dump (stderr), no answer change

// verbs_quality.h — the quality family, moved VERBATIM from main.cpp in the 2026-08-29 split:
// the delta-basis plumbing (noBaselineFatalMessage, loadRefPairDelta, resolveDeltaBasis),
// runQualityDelta, runDmm, the dead-code path filters, runQualityPanel, runQualityViews and
// runEditCheck. Same contract as every verbs_*.h: reopens main.cpp's unnamed namespace — one TU, one
// unnamed namespace, internal linkage unchanged, zero new API surface — under the RIPWIRE_MAIN_TU guard.

namespace
{

// The exit-1 "nothing to compare against" wording for --quality-delta, in one place. Three cases, and the
// distinction is what the w1 verifier caught: saying "no <file>" is TRUE only in the third. A stale sidecar DID
// exist — either it was just dropped by the self-heal, or the unlink failed and it is sitting there right now —
// and `sel.isStaleFileOnDisk()` (the seam's DISK fact, never the removeStaleFile intent) picks which. The
// stale halves mirror the MCP twin's errMsg in mcpverbs.h::computeQualityDelta, per-arm verbs aside; keeping
// this out of runQualityDelta keeps three branches out of a body that is already the file's largest.
std::string noBaselineFatalMessage( const std::string& baselineFile, const rw::quality::BaselineSelection& sel )
{
    // §B12.4 (CA4): the non-stale arm named only the missing sidecar and left out the OTHER half of the
    // condition it is reporting — this message is reached only when the git-HEAD fallback was attempted and
    // ALSO came back empty. Its MCP twin (mcpverbs.h::computeQualityDelta, the "and no git HEAD to
    // auto-compare against" errMsg) has always carried both halves for the identical state, so a CLI reader
    // could not tell the fallback had even been tried and would look for a bug in the sidecar. Same two
    // clauses, same order, same verb-name spelling convention as the stale arms below.
    if( sel.sidecarSymlinkRefused )
    {
        // Round 3 (pathguard.h): "no <file>" is false while a link sits at the name, so say what happened to it.
        return "ripwire: " + baselineFile + " is a symlink, which is refused on read exactly as on write (it was not opened), and there is no git HEAD to auto-compare against — "
               "replace the link with a regular copy of its target, or remove it and run `ripwire <dir> --quality-baseline` BEFORE the change you want to measure\n";
    }
    if( sel.sidecarUnreadable )
    {
        // Same "no <file>" falsehood about a file that is there — reached by every pre-v6 sidecar in a non-git root.
        return "ripwire: " + baselineFile + " exists but is not a readable baseline (unrecognizable, an older sidecar format, or a pre-Q1 sidecar without per-symbol loc "
               "records) and there is no git HEAD to auto-compare against — re-pin it with `ripwire <dir> --quality-baseline` BEFORE the change you want to measure\n";
    }
    if( sel.isSidecarForeign() )
    {
        // The producer rule (quality.h BaselineSource): the file is there and is a real floor, just not this
        // build's — "no <file>" would be false, and so would "delete it", since the build that pinned it may run.
        return "ripwire: " + baselineFile + " was pinned by another ripwire build (its producer stamp does not name this binary's sources, and a dead set depends on how "
               "calls were resolved) and there is no git HEAD to auto-compare against — it was left on disk: run --quality-delta with the build that pinned it, "
               "or re-pin on a clean tree (commit or stash first) with `ripwire <dir> --quality-baseline` BEFORE the change you want to measure\n";
    }
    if( !sel.isSidecarStale() )
    {
        return "ripwire: no " + baselineFile + " and no git HEAD to auto-compare against — run `ripwire <dir> --quality-baseline` BEFORE the change you want to measure\n";
    }

    return "ripwire: " + baselineFile + " was STALE (pinned at a different HEAD) and there is no current HEAD tree to fall back to — "
         + ( sel.isStaleFileOnDisk() ? "it is still on disk (could not be removed): delete it, or re-run `ripwire <dir> --quality-baseline` to re-pin it\n"
                                     : "it has been removed: re-run `ripwire <dir> --quality-baseline` BEFORE the change you want to measure\n" );
}

// ── R-I: --quality-delta=A..B, the WAVE-level form ───────────────────────────────────────────────────────
//
// What two COMMITTED trees leave behind for the comparison: the base tree's snapshot, and the target tree itself with
// its temp-dir teardown bound to the caller's scope. The target stays alive because computeDelta reads it, and reads
// file bytes through its materialized tree. The base tree does not: computeSnapshot is the only reader of it, so
// loadRefPairDelta scores it and releases its index, graph and temp dir before the target is materialized (#387 — both
// indexes together were most of what a 20,000-file repository's run held when the OOM killer took it).
//
// `sameRef` is the A==B case. It is a legal question with an empty answer, and it is answered by materializing
// ONE tree and comparing it with itself rather than by a special-cased early return: the empty delta then
// falls out of the ordinary machinery instead of being asserted by a branch nobody re-tests.
// qd-memory-degrade: a memory-guard stop in one phase of the range form. Recorded, never printed where it happens: the
// form first tries the changed files, and only if those do not fit either does it say anything (refPairStopRefusal).
struct PhaseStop
{
    bool              stopped = false;
    bool              hard    = false;   // the hard line (the limit itself); else a soft stop (soft below)
    std::string       where;             // "ingest of the base commit", "graph of the target commit", …
    rw::MemoryStop    soft;              // a soft stop's cause, copied off the cut ingest
    rw::FileGraphStop graph = rw::FileGraphStop::None;   // the fold's cause when the graph build failed (hard is then true)
};

struct RefPairDelta
{
    rw::quality::TmpTreeGuard targetGuard;           // declared BEFORE the tree so teardown outlives its use
    rw::quality::RefTree      targetTree;
    rw::quality::Snapshot     baseSnapshot;          // the floor: computeSnapshot over the base tree, which is gone
    bool                  sameRef = false;
    bool                  staleTree = false;                 // D3 QD-STALE-HEADER: the working tree is not target_ref's tree (rangeTreeIsStale)
    std::string           attrs;                     // XML:  ` base_ref="…" target_ref="…" churn="unavailable"`
    std::string           jsonAttrs;                 // JSON: the SAME three facts — built beside attrs so the
                                                     // two emitters cannot disclose different things
    std::string           rangeSpan;                 // R1: "<baseSha>..<targetSha>" — the range the rename
                                                     // record is read over, against the REAL repo (both trees
                                                     // here are temp dirs with no history of their own)
    // qd-memory-degrade — which kinds this answer runs, and, when the full trees did not fit, what it answers from instead
    rw::quality::KindMask     selected = rw::quality::kAllKinds;   // --quality-kinds (every kind when absent)
    rw::quality::KindMask     kinds    = rw::quality::kAllKinds;   // the kinds actually run: selected, less what the changed files cannot decide
    bool                      degraded = false;                    // answered from both commits' CHANGED files (ingest_scope="changed-files")
    std::string               memoryStop;                          // after a stop: "crawl" | "parse" | "hard"; empty when the projection decided
    bool                      memoryPressure = false;              // the stop was the OS pressure signal
    std::string               stopWhere;                           // the stop's phase, as its sentence names it
    std::uint64_t             needBytes = 0;                       // the projected need (the projection decided and measured it)
    std::uint64_t             ingestNeedBytes = 0;                 // the projection's ingest need (judged against half the limit)
    std::vector<std::string>  baseMacros;                          // the base commit's whole C-family macro-name set, when its full tree was read
    bool                      haveBaseMacros = false;
    std::vector<std::string>  targetFiles;                         // the target commit's files, for --scope's test (degraded + scoped only)
    std::string               baseSha, targetSha;
    PhaseStop                 stop;                                // the guard's stop in a full tree, when there was one
    std::uint64_t             ingestPeak = 0;                      // this process's peak at the end of the base commit's ingest (the projection's input)
    bool                      baseFromCache = false;               // QD-PAIR-BASE-CACHE: the base side came from its qbase blob (no base ingest to project from)
    // QD-BASE-CHILD: the base side was built by a child process (baseInChild), which wrote the qbase blob this one read. Its
    // readings stand in for this process's own in the projection, and its peak for the base phase's in the peak disclosure.
    bool                      baseFromChild  = false;
    std::uint64_t             childBefore    = 0;   // the child's footprint before its base phase
    std::uint64_t             childBasePeak  = 0;   // its peak at the end of the base phase
    std::uint64_t             childAfter     = 0;   // its footprint once the base tree was released
    std::uint64_t             childPeak      = 0;   // its peak when it exited (the blob written)
    std::uint64_t             childFixed     = 0;   // the construct tables its base phase compiled (memguard.h FIXED BYTES)
    // the base ingest refused no file for nesting and extracted none partially (quality.h baseScoreStorable): only then is its
    // score written to the qbase blob, by this process or by the child (CodeRabbit 4572576455 on #655)
    bool                      baseStorable   = false;

    const rw::quality::RefTree& target() const noexcept { return targetTree; }
    const std::vector<std::string>* macroOverride() const noexcept { return degraded && haveBaseMacros ? &baseMacros : nullptr; }
    const std::vector<std::string>* scopeFiles() const noexcept { return degraded ? &targetFiles : nullptr; }
};

// #387: what loadRefPairDelta prints and returns when one commit's tree could not be materialized at all — the environment,
// exit 1, with the sha named. A memory-guard stop is not this: it is a PhaseStop, and the range form falls to the changed
// files (qd-memory-degrade). QD-TRANSIENT: this partial-clone advice is printed only for that cause, or when the caller did
// not classify the failure (the changed-files subset); refTreeUnavailable names every other step.
int refPairUnavailable( const std::string& sha )
{
    rw::emitTo( stderr, "ripwire: --quality-delta: could not materialize or parse the tree at {} (on a partial clone, its blobs may be absent: ripwire never downloads them; to fetch them yourself, run `git archive {} >/dev/null` in that repository, then rerun)\n", sha.c_str(), sha.c_str() );
    return 1;
}

// QD-TRANSIENT: the refusal for a tree loadRefTree could not make, naming the failing step and its exit status. Release
// compiles DISCLOSE out, so before this every cause read as the partial-clone advice.
int refTreeUnavailable( const std::string& sha, const rw::quality::MaterializeFailure& failure )
{
    using Why = rw::quality::MaterializeFailure::Why;
    std::string step;
    switch( failure.why )
    {
        case Why::None:
        case Why::PartialClone:
            return refPairUnavailable( sha );
        case Why::IngestedEmpty:
            rw::emitTo( stderr, "ripwire: --quality-delta: could not materialize the tree at {}: the tree ingested empty\n", sha );
            return 1;
        case Why::RevisionUnresolved: step = std::format( "git rev-parse could not resolve {}", sha ); break;
        case Why::TempDirUnavailable: step = "cannot create the temp dir"; break;
        case Why::ArchiveFailed:      step = std::format( "git archive exited {}", failure.archiveRc ); break;
        case Why::ExtractFailed:      step = std::format( "tar extract exited {}", failure.extractRc ); break;
    }
    rw::emitTo( stderr, "ripwire: --quality-delta: could not materialize the tree at {}: {} (tried twice; the machine may be out of processes, memory or disk) — rerun when the load drops\n", sha, step );
    return 1;
}

// The load outcome of one tree → a PhaseStop, or an exit code for the environment. Loaded = nothing to record.
std::optional<int> recordLoad( rw::quality::RefTreeLoad load, const rw::quality::RefTree& tree, const std::string& sha, std::string_view side, PhaseStop& stop )
{
    using rw::quality::RefTreeLoad;
    if( load == RefTreeLoad::Loaded )
    {
        return std::nullopt;
    }
    if( load == RefTreeLoad::Unavailable )
    {
        return refTreeUnavailable( sha, tree.unavailable );
    }
    stop.stopped = true;
    stop.hard    = load == RefTreeLoad::OverHardLimit;
    stop.graph   = tree.graphStop;
    stop.where   = std::string( tree.graphStop != rw::FileGraphStop::None ? "graph of the " : "ingest of the " ) + std::string( side );
    stop.soft    = tree.ing.memoryStop;
    return std::nullopt;
}

// #387: the hard line between the range form's phases. main() checks it after the working-tree ingest and graph build,
// which this form dispatches before, so these are its only readings, in order: after each commit's ingest (loadRefTree,
// before the graph is built) and after its graph; for the base, after its snapshot and again once its index is
// released. Over the line the phase is RECORDED as a stop and nothing is printed (qd-memory-degrade: the changed files
// answer next, and refPairStopRefusal speaks only if they cannot) — where #387's refPairOverHardLimit refused on the spot.
bool hardLineStops( std::string_view phase, PhaseStop& stop )
{
    if( !rw::memguard::overHardLimit() )
    {
        return false;
    }
    stop.stopped = true;
    stop.hard    = true;
    stop.where   = std::string( phase );
    return true;
}

// The one line and exit 5 when the range form cannot answer at all: the stop (or the projection) that sent it to the
// changed files, and why those did not answer either. Every stop recorded so far is answered for by this refusal.
int refPairStopRefusal( const PhaseStop& stop, const RefPairDelta& refs, std::string_view why )
{
    using namespace rw;
    memguard::answerStops();
    DISCLOSE( Diagnostics::answerRefused, "--quality-delta=A..B: the full trees did not fit and the changed files did not answer either — exit 5, one stderr line" );
    if( stop.stopped && stop.hard )
    {
        rw::emitTo( stderr, "ripwire: {}\n", memguard::hardStopLine( stop.where, std::string( why ) + "; ", stop.graph ) );
    }
    else if( stop.stopped )
    {
        rw::emitTo( stderr, "ripwire: the memory guard stopped the {} {} in the {}; --quality-delta=A..B cannot answer from a partial index, and {} — {}\n",
                    memguard::phaseName( stop.soft.phase ), memguard::stopCause( stop.soft ), stop.where, why, memguard::kOverride );
    }
    else
    {
        rw::emitTo( stderr, "ripwire: memory limit {} ({}): the target phase of --quality-delta=A..B was projected to need ~{}; {}; stopped cleanly without an answer — {}\n",
                    memguard::limitSpelling( memguard::limits().hardBytes ), memguard::limitSourceClause(), memguard::limitSpelling( refs.needBytes ), why, memguard::kOverride );
    }
    return 5;
}

// #387: the base commit lives only in this function. Its snapshot is everything the comparison needs from it, so its
// index, graph and temp dir are released on return, before the target tree is materialized. qd-memory-degrade: it also
// keeps the base tree's C-family macro NAMES (defect-shape's one tree-wide input, names only) and reads this process's
// peak at the end of the ingest, for the projection. Exit code on an environment failure; a memory stop goes to `stop`.
// QD-PAIR-BASE-CACHE: the base side from its qbase blob (quality.h), when one validates for this sha and key. A refused blob
// is said once on stderr, in every build type (the HEAD qsnap's corrupt-cache line), and the caller recomputes and rewrites it.
bool takeCachedBase( const std::string& path, const std::string& sha, RefPairDelta& refs )
{
    using namespace rw;
    // 1 = a valid hit, 0 = a clean miss (absent, empty, not a regular file), -1 = present but refused
    quality::BaseCommitScore         cached;
    const std::optional<std::string> blob = quality::readQSnapBlob( path );
    const int                        hit  = !blob ? 0 : quality::deserializeBaseCommitScore( *blob, sha, cached ) ? 1 : -1;
    if( hit == -1 )
    {
        rw::emitRaw( stderr, "ripwire: quality: base Snapshot cache corrupt — recomputing\n" );
        DISCLOSE( Diagnostics::answerUnchanged, "the corrupt cache is recomputed from the base tree: same answer, slower", "quality: base Snapshot cache corrupt — recomputing" );
    }
    if( hit != 1 )
    {
        return false;
    }
    refs.baseSnapshot   = std::move( cached.snapshot );
    refs.baseMacros     = std::move( cached.macros );
    refs.haveBaseMacros = true;
    refs.baseFromCache  = true;
    return true;
}

// The cache key of the base side (QD-PAIR-BASE-CACHE): the base sha, the excludes, maxFileBytes, the selected kinds and the
// build. --no-cache neither reads nor writes it, so the flag that asks for a fresh answer gets one: `path` is then empty.
struct BaseCacheKey
{
    std::string repoHex, exclHex, path;
    bool        use() const noexcept { return !path.empty(); }
};
// #1064 CR: the A.. form under --ignore-tests scores its floor commit without tests, as main() reads the working tree it is
// compared with. Every other floor is read whole, as before.
bool floorDropsTests( const rw::Config& cfg ) noexcept
{
    return cfg.ignoreTests && rw::quality::refSpecTargetsWorkingTree( cfg.qualityDeltaRange );
}

BaseCacheKey baseCacheKey( const std::string& root, const std::string& sha, const rw::Config& cfg, rw::quality::KindMask selected )
{
    using namespace rw;
    if( cfg.noCache )
    {
        return {};
    }
    BaseCacheKey key;
    key.repoHex = quality::cacheRootKeyHex( root );
    // the qsnap key (excludes, maxFileBytes, scheme, producer identity) plus the selected kinds: a base Snapshot holds only those
    key.exclHex = quality::qsnapExclHex( cfg.excludes, cfg.maxFileBytes ) + "k" + std::to_string( selected ) + ( floorDropsTests( cfg ) ? "t" : "" );
    key.path    = quality::qbaseCachePath( key.repoHex, key.exclHex, sha );
    return key;
}

// One commit's tree for the range form, materialized, ingested and graphed under the memory guard (#387): an exit code on
// an environment failure; a stop goes to `stop` (the hard line read after the graph). `ingestPeak`, when given, takes this
// process's peak at the end of the ingest (the projection's input).
std::optional<int> loadGuardedTree( const std::string& root, const std::string& sha, const rw::Config& cfg, const char* tag, std::string_view side,
                                    rw::quality::TmpTreeGuard& guard, rw::quality::RefTree& tree, PhaseStop& stop, std::uint64_t* ingestPeak )
{
    using namespace rw;
    const quality::RefTreeLoad load = quality::loadRefTree( root, sha, cfg.excludes, cfg.maxFileBytes, tag, guard, tree, floorDropsTests( cfg ) );
    if( ingestPeak != nullptr )
    {
        *ingestPeak = os::mem_footprint_peak();
    }
    if( const std::optional<int> failed = recordLoad( load, tree, sha, side, stop ) )
    {
        return failed;
    }
    if( !stop.stopped )
    {
        (void)hardLineStops( "graph of the " + std::string( side ), stop );
    }
    return std::nullopt;
}

// The base commit, scored in this process: its snapshot and macro names kept, the tree released on return. Exit code on an
// environment failure; a memory stop goes to refs.stop. Writes nothing: whether its score may be stored is refs.baseStorable.
std::optional<int> buildBaseInProcess( const std::string& root, const std::string& sha, const rw::Config& cfg, RefPairDelta& refs )
{
    using namespace rw;
    quality::TmpTreeGuard baseGuard;
    quality::RefTree      baseTree;
    if( const std::optional<int> failed = loadGuardedTree( root, sha, cfg, "qdpair-base", "base commit", baseGuard, baseTree, refs.stop, &refs.ingestPeak ) )
    {
        return failed;
    }
    if( refs.stop.stopped )
    {
        return std::nullopt;
    }
    refs.baseSnapshot   = quality::computeSnapshot( baseTree.ing, baseTree.g, baseTree.root, nullptr, { refs.selected } );
    refs.baseMacros     = quality::cFamilyMacroNames( baseTree.ing );
    refs.haveBaseMacros = true;
    refs.baseStorable   = quality::baseScoreStorable( baseTree.ing );
    (void)hardLineStops( "snapshot of the base commit", refs.stop );
    return std::nullopt;
}

// ── QD-BASE-CHILD: the base phase in a child process ─────────────────────────────────────────────────────────────────
// The base tree is built and released before the target is read (#387), but on macOS the allocator keeps the freed pages
// (~80 % fragmented, qd-pair-residue): the target then either reuses them or stacks on top of them, and vscode's cold A..B
// peak was bimodal at 933-1327 MiB. So on a qbase miss the CLI re-runs itself (os::spawn_self, the same argv) as a child
// that builds the base side and writes the qbase blob, and this process reads the blob as a cache hit: the child's pages
// go back to the system when it exits. No new format — the cold path becomes "the child fills the cache, then the warm
// path". The protocol is the child's stderr, one pipe: what it prints before `begin` (this process printed the same lines
// already) is dropped, what it prints between `begin` and `end` (the base phase's own diagnostics) is passed through on
// stderr where the in-process run would have printed it, and the `end` line carries the outcome and the readings.
// Anything else — no posix_spawn (Windows), a spawn that fails, a non-zero exit, a missing end line, a blob that does not
// validate — runs the base phase in-process instead, the answer this form always gave (its own child output dropped, so
// the base-phase lines are printed once).
constexpr const char*      kBaseChildEnv   = "RIPWIRE_QBASE_CHILD";   // "<parent pid>:<temp blob path>"
constexpr std::string_view kBaseChildBegin = "ripwire-qbase-child: begin\n";
constexpr std::string_view kBaseChildEnd   = "ripwire-qbase-child: end ";

// The argv of a CLI run that may re-run itself: main() offers it just before runQualityDeltaRangeBeforeIngest, which takes
// it back when it declines, so the MCP server, a --quality-ack run and any other route that reaches the range form score
// the base in-process.
char**& baseChildArgv() noexcept
{
    static char** argv = nullptr;
    return argv;
}

// main()'s offer: its argv without --refetch. The child then reuses the clone of a git-URL root this process just made
// (resolveRemoteRoot's .git check) instead of deleting it and cloning again under the parent (CodeRabbit 4577036256, #662).
void offerBaseChildArgv( char** argv )
{
    static std::vector<char*> kept;
    kept.clear();
    for( char** arg = argv; *arg != nullptr; ++arg )
    {
        if( arg == argv || std::string_view( *arg ) != "--refetch" )
        {
            kept.push_back( *arg );
        }
    }
    kept.push_back( nullptr );
    baseChildArgv() = kept.data();
}

// RIPWIRE_TEST_QBASE_CHILD (gates only): `inproc` never spawns; `force` spawns below the size floor (a fixture is small);
// `spawnfail` hands the spawn a bad descriptor so the real spawn fails; `exit` makes the child exit 70 before its base phase;
// `partial` makes it write half the blob; `crash` makes it abort inside its base phase; `badline` makes its end line say
// peak="12x". The last five imply `force`; each falls back to the in-process answer: byte for byte, but for a crash, whose
// own lines are passed through so it is never silent.
std::string_view baseChildSeam() noexcept
{
    const char* const v = std::getenv( "RIPWIRE_TEST_QBASE_CHILD" );
    return v == nullptr ? std::string_view() : std::string_view( v );
}

// This process's role when it is the child its parent spawned: the two commits the parent already resolved (so the child
// asks git nothing to find them) and the temp blob path. The variable names the parent's pid, so a stray value in a user's
// environment is ignored: `child` is then false and the process runs as any other.
struct BaseChildRole
{
    bool        child = false;
    std::string baseSha, targetSha, tempPath;
};
BaseChildRole baseChildRole()
{
    BaseChildRole     role;
    const char* const v = std::getenv( kBaseChildEnv );
    if( v == nullptr )
    {
        return role;
    }
    // "<pid>:<base sha>:<target sha>:<temp path>" — the path last, so it may hold a ':'
    std::string_view rest( v );
    std::string_view fields[ 3 ];
    for( std::string_view& field : fields )
    {
        const std::size_t colon = rest.find( ':' );
        if( colon == std::string_view::npos )
        {
            return role;
        }
        field = rest.substr( 0, colon );
        rest.remove_prefix( colon + 1 );
    }
    if( fields[ 0 ] != std::to_string( rw::os::getppid() ) || fields[ 1 ].empty() || fields[ 2 ].empty() || rest.empty() )
    {
        return role;
    }
    role.child     = true;
    role.baseSha   = std::string( fields[ 1 ] );
    role.targetSha = std::string( fields[ 2 ] );
    role.tempPath  = std::string( rest );
    return role;
}

// The size floor: below it the base phase runs in-process. A small tree's freed pages are a small residue, while the
// child's fixed cost — a second process start, its own query compilation and the blob round trip — is a large share of a
// short run (measured 11-14 on the loaded M2: hono, a 35 KB index, 7.3 → 9.9 s; textual, 68 KB, 9.9 → 11.8 s; envoy,
// cockroach and vscode, 1.9-3.0 MB, within 1.3 % of the in-process CPU). The proxy is the repository's git index, one
// stat: ~70-100 bytes per tracked file, so 1 MiB is ~10,000-15,000 files. No index found (not a plain .git, an unusual
// layout) reads as small: the in-process phase, the answer this form always gave.
inline constexpr std::uint64_t kBaseChildMinIndexBytes = std::uint64_t( 1 ) << 20;

// The git dir a `.git` entry at `dir` names: itself, or — a worktree or submodule's `.git` file — its "gitdir: <path>".
// Empty when the file does not say.
std::string gitDirAt( const std::string& dir, const rw::os::stat_t& dotGit )
{
    using namespace rw;
    std::string gitDir = dir + "/.git";   // not const: the early return below moves it out
    if( !S_ISREG( dotGit.st_mode ) )
    {
        return gitDir;
    }
    const std::optional<std::string> file = pathguard::readRegularFileNoFollow( gitDir );
    if( !file || !file->starts_with( "gitdir: " ) )
    {
        return {};
    }
    const std::string target = file->substr( 8, file->find( '\n' ) == std::string::npos ? std::string::npos : file->find( '\n' ) - 8 );
    return target.starts_with( "/" ) ? target : dir + "/" + target;
}

std::uint64_t gitIndexBytes( const std::string& root )
{
    using namespace rw;
    char resolved[ PATH_MAX ];
    if( os::realpath( root.c_str(), resolved ) == nullptr )
    {
        return 0;
    }
    std::string dir( resolved );
    for( int levelIndex = 0; levelIndex < 64 && !dir.empty(); ++levelIndex )   // the bound: a hostile-symlink guard, as hasEnclosingGitRepo
    {
        os::stat_t st;
        if( os::stat( ( dir + "/.git" ).c_str(), &st ) == 0 )
        {
            const std::string gitDir = gitDirAt( dir, st );
            os::stat_t        index;
            return !gitDir.empty() && os::stat( ( gitDir + "/index" ).c_str(), &index ) == 0 && S_ISREG( index.st_mode ) ? std::uint64_t( index.st_size ) : 0;
        }
        const std::size_t slash = dir.rfind( '/' );
        if( dir == "/" || slash == std::string::npos )
        {
            break;
        }
        dir.resize( slash == 0 ? 1 : slash );
    }
    return 0;
}

// The child's blob: the cache when it may and can be written, else the parent's temp path. Where it went: "cache", "temp" or
// "" (nowhere). A base whose ingest refused or partially extracted a file is never cached (quality.h baseScoreStorable,
// CodeRabbit 4572576455 on #655): it goes to the temp path, the hand-over the parent reads once and removes, so this run
// answers as in-process — the disclosures that ingest printed are passed through — and the next one builds the base again.
std::string_view writeChildBlob( const std::string& root, const rw::Config& cfg, const RefPairDelta& out, const std::string& tempPath )
{
    using namespace rw;
    std::string blob = quality::serializeBaseCommitScore( { out.baseSnapshot, out.baseMacros }, out.baseSha );
    if( baseChildSeam() == "partial" )
    {
        blob.resize( blob.size() / 2 );
    }
    const BaseCacheKey key = baseCacheKey( root, out.baseSha, cfg, out.selected );
    if( out.baseStorable && key.use() && quality::atomicWriteFile( key.path, blob ) )
    {
        quality::evictOldCacheFamily( quality::cacheDirLadder(), "ripwire-qbase-" + key.repoHex + "-" + key.exclHex + "-", key.path, 2 );
        return "cache";
    }
    return quality::atomicWriteFile( tempPath, blob ) ? "temp" : "";
}

// The child's side: the base phase, the blob, the end line. The process's exit code: 0 once the end line is out, the
// refusal's own code after an environment failure (said in the line).
int runBaseChild( const std::string& root, const rw::Config& cfg, RefPairDelta& out, std::uint64_t before, const std::string& tempPath )
{
    using namespace rw;
    if( baseChildSeam() == "exit" )
    {
        return 70;
    }
    rw::emitRaw( stderr, std::string( kBaseChildBegin ).c_str() );
    if( baseChildSeam() == "crash" )
    {
        rw::emitRaw( stderr, "ripwire: test seam: the base child aborts\n" );
        std::abort();
    }
    const std::uint64_t      fixedBefore = constructTablesFootprint();
    const std::optional<int> failed      = buildBaseInProcess( root, out.baseSha, cfg, out );
    const std::uint64_t      basePeak    = os::mem_footprint_peak();
    const std::uint64_t      after       = memguard::measuredFootprint();
    // a stopped side is never persisted: the parent re-runs it in-process (an unstorable base is handed over, writeChildBlob)
    const std::string_view where  = failed || out.stop.stopped ? std::string_view() : writeChildBlob( root, cfg, out, tempPath );
    const std::string_view status = failed ? "failed" : out.stop.stopped ? "stopped" : where.empty() ? "nowrite" : "ok";
    memguard::answerStops();   // the parent answers for a stop (it re-runs the phase): this process prints no backstop of its own
    const std::string peak = baseChildSeam() == "badline" ? std::string( "12x" ) : std::to_string( os::mem_footprint_peak() );
    rw::emitTo( stderr, "{}status=\"{}\" rc=\"{}\" blob=\"{}\" before=\"{}\" ingest_peak=\"{}\" base_peak=\"{}\" after=\"{}\" fixed=\"{}\" peak=\"{}\" type3_runs=\"{}\" type3_pairs=\"{}\"\n",
                kBaseChildEnd, status, failed ? *failed : 0, where, before, out.ingestPeak, basePeak, after, constructTablesFootprint() - fixedBefore,
                peak,
                gType3PassRuns.load( std::memory_order_relaxed ), gType3PassPairs.load( std::memory_order_relaxed ) );
    return failed ? *failed : 0;
}

// The parent's reading of the child's end line, whose fields are spelled as attributes: `name`'s value (metbridge_detail::
// attrOf, the one attribute reader), and its unsigned value: nullopt when absent, not a number, cut by trailing text or past
// 64 bits — never a silent 0 (the line is another process's output; CodeRabbit 4577036263, #662).
std::string_view baseChildWord( std::string_view line, std::string_view name )
{
    return rw::metbridge_detail::attrOf( line, name );
}
std::optional<std::uint64_t> baseChildField( std::string_view line, std::string_view name )
{
    std::uint64_t                value = 0;
    const std::string_view       text  = baseChildWord( line, name );
    const std::from_chars_result read  = std::from_chars( text.data(), text.data() + text.size(), value );
    if( !VALIDATE( !text.empty() && read.ec == std::errc() && read.ptr == text.data() + text.size(), "a base child's end-line field is a whole unsigned number" ) )
    {
        return std::nullopt;
    }
    return value;
}

// What baseInChild did: the base side is in `refs` (Answered), the child refused with an exit code (Failed — its line is
// on stderr), or nothing usable came back (Fallback — the caller scores the base in-process).
enum class BaseChildOutcome : std::uint8_t
{
    Answered,
    Failed,
    Fallback,
};
struct BaseChildResult
{
    BaseChildOutcome outcome = BaseChildOutcome::Fallback;
    int              rc      = 0;
    std::string_view why;    // the fallback's cause, for the stats line
    std::string_view blob;   // where an answering child left its blob: "cache", or "temp" (--no-cache, an unstorable base)
};

// The child run, read to its end: everything it printed on stderr, and its wait status.
struct BaseChildRun
{
    std::string text;
    int         status = 0;
    bool        spawned = false;
};
BaseChildRun spawnBaseChild( const std::string& tempPath, const RefPairDelta& refs )
{
    using namespace rw;
    BaseChildRun run;
    int          fds[ 2 ] = { -1, -1 };
    if( os::pipe_cloexec( fds ) != 0 )
    {
        return run;
    }
    const std::string env = std::string( kBaseChildEnv ) + "=" + std::to_string( os::getpid() ) + ":" + refs.baseSha + ":" + refs.targetSha + ":" + tempPath;
    const os::pid_t   pid = os::spawn_self( baseChildArgv(), env, baseChildSeam() == "spawnfail" ? -1 : fds[ 1 ] );
    os::close( fds[ 1 ] );
    if( pid < 0 )
    {
        os::close( fds[ 0 ] );
        return run;
    }
    run.spawned = true;
    char buf[ 1 << 14 ];
    for( ;; )
    {
        const os::ssize_t got = os::read( fds[ 0 ], buf, sizeof( buf ) );
        if( got > 0 )
        {
            run.text.append( buf, std::size_t( got ) );
        }
        else if( got == 0 || errno != EINTR )
        {
            break;
        }
    }
    os::close( fds[ 0 ] );
    while( os::waitpid( pid, &run.status, 0 ) < 0 && errno == EINTR )
    {
    }
    return run;
}

// The child's end line read: its outcome, and on success its blob taken into `refs` with the readings. `said` is what the
// child printed between `begin` and `end`, passed through here as the in-process phase would have printed it.
BaseChildResult takeChildEnd( std::string_view line, int exitRc, const std::string& said, const std::string& blobPath, RefPairDelta& refs )
{
    using namespace rw;
    BaseChildResult        result;
    const std::string_view status = baseChildWord( line, "status" );
    if( status == "failed" && exitRc != 0 && baseChildField( line, "rc" ) == std::optional<std::uint64_t>( std::uint64_t( exitRc ) ) )
    {
        rw::emitRaw( stderr, said.c_str() );   // the refusal, said once, by the child
        return { BaseChildOutcome::Failed, exitRc, {} };
    }
    if( status != "ok" || exitRc != 0 )
    {
        result.why = status == "stopped" ? "stopped" : "exit";
        return result;
    }
    // the readings, each required whole before the blob is taken: a malformed one falls back (why=line), never reads as 0
    constexpr std::string_view   kReadings[] = { "ingest_peak", "before", "base_peak", "after", "peak", "fixed", "type3_runs", "type3_pairs" };
    std::array<std::uint64_t, 8> reading{};
    for( std::size_t readingIndex = 0; readingIndex < reading.size(); ++readingIndex )
    {
        const std::optional<std::uint64_t> value = baseChildField( line, kReadings[ readingIndex ] );
        if( !value )
        {
            result.why = "line";
            return result;
        }
        reading[ readingIndex ] = *value;
    }
    quality::BaseCommitScore         score;
    const std::optional<std::string> blob = quality::readQSnapBlob( blobPath );
    if( !blob || !quality::deserializeBaseCommitScore( *blob, refs.baseSha, score ) )
    {
        os::remove( blobPath.c_str() );   // never left for the next run to refuse: the in-process phase rewrites the cache
        result.why = "blob";
        return result;
    }
    rw::emitRaw( stderr, said.c_str() );
    Diagnostics::ConsoleLog::adoptNotices( said.c_str() );   // a site the child's phase already noted stays silent here, as in-process
    refs.baseSnapshot   = std::move( score.snapshot );
    refs.baseMacros     = std::move( score.macros );
    refs.haveBaseMacros = true;
    refs.baseFromChild  = true;
    refs.ingestPeak     = reading[ 0 ];
    refs.childBefore    = reading[ 1 ];
    refs.childBasePeak  = reading[ 2 ];
    refs.childAfter     = reading[ 3 ];
    refs.childPeak      = reading[ 4 ];
    refs.childFixed     = reading[ 5 ];
    // the Type-3 cost counters (RIPWIRE_STATS' quality-passes line) count the child's passes too, as they did in-process
    gType3PassRuns.fetch_add( std::uint32_t( reading[ 6 ] ), std::memory_order_relaxed );
    gType3PassPairs.fetch_add( reading[ 7 ], std::memory_order_relaxed );
    return { BaseChildOutcome::Answered, 0, {}, baseChildWord( line, "blob" ) == "cache" ? "cache" : "temp" };
}

// The parent's side: spawn, read the child to its end, take its blob. `key` is the cache key (empty under --no-cache).
BaseChildResult baseInChild( const BaseCacheKey& key, RefPairDelta& refs )
{
    using namespace rw;
    // a temp path of this process's own (pid-suffixed, beside the materialized trees), removed on every path
    const std::string tempPath = quality::cacheDirLadder() + "/ripwire-qbase-child-" + std::to_string( os::getpid() ) + ".bin";
    os::remove( tempPath.c_str() );   // a crashed earlier run's leftover
    struct RemoveOnExit
    {
        const std::string& path;
        ~RemoveOnExit() { rw::os::remove( path.c_str() ); }
    } removeTemp{ tempPath };

    const BaseChildRun run = spawnBaseChild( tempPath, refs );
    if( !run.spawned )
    {
        return { BaseChildOutcome::Fallback, 0, "spawn" };
    }
    const std::size_t begin   = run.text.find( kBaseChildBegin );
    const std::size_t endLine = run.text.rfind( kBaseChildEnd );
    if( !WIFEXITED( run.status ) )
    {
        // a crash is a bug, never a quiet fallback: what the child said after `begin` (a sanitizer report, an abort's
        // line) is passed through before the in-process phase runs, at the cost of its base-phase lines printing twice
        rw::emitRaw( stderr, run.text.substr( begin == std::string::npos ? 0 : begin + kBaseChildBegin.size() ).c_str() );
        return { BaseChildOutcome::Fallback, 0, "signal" };
    }
    if( begin == std::string::npos || endLine == std::string::npos || endLine < begin )
    {
        return { BaseChildOutcome::Fallback, 0, "exit" };
    }
    const std::string_view line = std::string_view( run.text ).substr( endLine, run.text.find( '\n', endLine ) - endLine );
    const std::string      said = run.text.substr( begin + kBaseChildBegin.size(), endLine - begin - kBaseChildBegin.size() );
    return takeChildEnd( line, WEXITSTATUS( run.status ), said, baseChildWord( line, "blob" ) == "cache" ? key.path : tempPath, refs );
}

// QD-BASE-CHILD's decision and attempt. Fallback with no `why` when the phase is this process's anyway: not the CLI's own
// route (MCP, --quality-ack: its ledger lock is this process's), a memory-guard test seam (its counters are this process's
// ordinals), or a repository under the size floor.
BaseChildResult tryBaseChild( const std::string& root, const rw::Config& cfg, const BaseCacheKey& key, RefPairDelta& refs )
{
    using namespace rw;
    const std::string_view seam = baseChildSeam();
    if( baseChildArgv() == nullptr || cfg.qualityAck || std::getenv( "RIPWIRE_TEST_MEMGUARD" ) != nullptr || seam == "inproc" )
    {
        return {};
    }
    const bool          stats = std::getenv( "RIPWIRE_STATS" ) != nullptr;
    const std::uint64_t index = gitIndexBytes( root );
    if( index < kBaseChildMinIndexBytes && seam.empty() )
    {
        if( stats )
        {
            rw::emitTo( stderr, "ripwire: stats qbase-child outcome=inproc why=small index_bytes={}\n", index );
        }
        return {};
    }
    const BaseChildResult child = baseInChild( key, refs );
    if( stats )
    {
        constexpr std::string_view kOutcome[] = { "child", "failed", "fallback" };
        rw::emitTo( stderr, "ripwire: stats qbase-child outcome={} why={} child_peak_mib={} blob={}\n", kOutcome[ std::size_t( child.outcome ) ],
                    child.why.empty() ? std::string_view( "-" ) : child.why, refs.childPeak / ( std::uint64_t( 1024 ) * 1024 ), child.blob.empty() ? std::string_view( "-" ) : child.blob );
    }
    if( child.outcome == BaseChildOutcome::Fallback )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "the base phase runs in this process instead: the same answer, with the base tree's freed pages kept here",
                  "quality: --quality-delta=A..B base child unavailable — scoring the base in-process" );
    }
    return child;
}

std::optional<int> scoreBaseCommit( const std::string& root, const std::string& sha, const rw::Config& cfg, RefPairDelta& refs )
{
    using namespace rw;
    if( const BaseChildRole role = baseChildRole(); role.child )
    {
        return runBaseChild( root, cfg, refs, os::mem_footprint(), role.tempPath );   // QD-BASE-CHILD: this process is the child, and ends here
    }
    const BaseCacheKey key = baseCacheKey( root, sha, cfg, refs.selected );
    if( key.use() && takeCachedBase( key.path, sha, refs ) )
    {
        return std::nullopt;
    }
    if( const BaseChildResult child = tryBaseChild( root, cfg, key, refs ); child.outcome != BaseChildOutcome::Fallback )
    {
        return child.outcome == BaseChildOutcome::Failed ? std::optional<int>( child.rc ) : std::nullopt;
    }
    if( const std::optional<int> failed = buildBaseInProcess( root, sha, cfg, refs ) )
    {
        return failed;
    }
    // A stopped side is never persisted: the next call must not read a partial floor as whole. Nor is a base whose ingest
    // refused or partially extracted a file: a hit would answer without that disclosure (quality.h baseScoreStorable).
    if( key.use() && !refs.stop.stopped && refs.baseStorable )
    {
        (void)quality::atomicWriteFile( key.path, quality::serializeBaseCommitScore( { refs.baseSnapshot, refs.baseMacros }, sha ) );
        quality::evictOldCacheFamily( quality::cacheDirLadder(), "ripwire-qbase-" + key.repoHex + "-" + key.exclHex + "-", key.path, 2 );
    }
    return std::nullopt;
}

// #387: the target commit, held in `out` for computeDelta. For A==A it is also the floor, so its snapshot is taken here.
std::optional<int> loadTargetCommit( const std::string& root, const std::string& sha, const rw::Config& cfg, RefPairDelta& out )
{
    using namespace rw;
    if( const std::optional<int> failed = loadGuardedTree( root, sha, cfg, "qdpair-target", "target commit", out.targetGuard, out.targetTree, out.stop, nullptr ) )
    {
        return failed;
    }
    if( !out.stop.stopped && out.sameRef )
    {
        out.baseSnapshot = quality::computeSnapshot( out.targetTree.ing, out.targetTree.g, out.targetTree.root, nullptr, { out.selected } );
        (void)hardLineStops( "snapshot of the base commit", out.stop );
    }
    return std::nullopt;
}

// review C1: the degraded line's last clause — the kinds memory skipped, or, when it skipped none (a selector of kinds
// the changed files decide), that every selected kind ran: never an empty "skipped" list
std::string memorySkippedClause( rw::quality::KindMask memorySkipped )
{
    return memorySkipped != 0 ? "; skipped " + rw::quality::kindList( memorySkipped, ", " ) : std::string( "; every selected kind ran" );
}

// qd-memory-degrade — the stderr line of a degraded answer: the limit, why the full trees were not read, the kinds it
// skipped, the replay. One line, beside the gating line, so a caller reading only $? and stderr knows the answer is partial.
std::string degradedStderrLine( const RefPairDelta& refs, rw::quality::KindMask memorySkipped, std::string_view kindsNext )
{
    using namespace rw;
    const std::uint64_t limit = memguard::limits().hardBytes;
    std::string why = refs.memoryStop.empty()
                    ? "the target phase was projected to need ~" + memguard::limitSpelling( refs.needBytes )
                    : refs.memoryStop == "hard" ? "the memory limit was reached during the " + refs.stopWhere + "; the full need was not measured"
                    : "the memory guard stopped the " + refs.stopWhere + ( refs.memoryPressure ? " under critical system memory pressure" : "" ) + "; the full need was not measured";
    std::string line = "memory limit " + ( limit == 0 ? std::string( "unknown" ) : memguard::limitSpelling( limit ) ) + " (" + std::string( memguard::limitSourceClause() )
                     + "): --quality-delta=A..B answered from the changed files only (" + why + ")" + memorySkippedClause( memorySkipped );
    if( !kindsNext.empty() )
    {
        line += " — run them with " + std::string( kindsNext );
        if( refs.memoryStop.empty() )
        {
            const std::uint64_t machine = memguard::machineMemoryBytes();
            if( machine != 0 && refs.needBytes >= machine )
            {
                line += " (more than this machine's " + memguard::limitSpelling( machine ) + ": recoverable only on a larger machine)";
            }
        }
        else
        {
            line += " (its --max-memory is a guess, twice the limit: no need was measured)";
        }
    }
    return line;
}

// qd-memory-degrade — THE CHANGED-FILES ANSWER. The full trees are gone (released, or never read); both commits' changed
// files are ingested alone (never through a cache) and the base snapshot is taken from the base's. A kind runs here only
// if its rows are decided by those files: the LOCAL kinds always, defect-shape when the changed files define the same
// C-family macro names on both sides (then the tree's set is unchanged) and either the base's whole set was read or no
// changed file is C++ (the only scanner that reads it). Exit code on a refusal; nullopt when `out` is ready.
std::optional<int> loadChangedFiles( const std::string& root, const rw::Config& cfg, RefPairDelta& out, const PhaseStop& stop )
{
    using namespace rw;
    if( cfg.qualityAck )
    {
        return refPairStopRefusal( stop, out, "--quality-ack needs every kind's rows, so nothing was acked (the ledger is untouched)" );
    }
    out.kinds = out.selected & static_cast<quality::KindMask>( ~quality::kWholeTreeKinds );
    if( out.kinds == 0 )
    {
        return refPairStopRefusal( stop, out, "the selected kinds are whole-tree kinds, which the changed files cannot decide" );
    }
    if( memguard::overHardLimit() )
    {
        // the footprint still held after the full tree was released (on macOS the allocator keeps its pages): nothing of
        // the changed files was ingested, so the line says they were not tried — never that they did not fit
        return refPairStopRefusal( stop, out, "this process still held more than the limit after releasing the full tree, so the changed files were not tried" );
    }
    quality::ChangedFiles changed = quality::changedFilesBetween( root, out.baseSha, out.targetSha, !cfg.qualityScope.empty() );
    if( !changed.ok )
    {
        memguard::answerStops();
        rw::emitTo( stderr, "ripwire: --quality-delta={}..{}: the full trees did not fit the memory limit, and git could not list the changed files to answer from\n",
                    out.baseSha.c_str(), out.targetSha.c_str() );
        return 1;
    }
    if( !changed.refusal.empty() )
    {
        return refPairStopRefusal( stop, out, "the changed files cannot stand in for the trees: " + changed.refusal );
    }
    PhaseStop             subsetStop;
    quality::TmpTreeGuard baseGuard;
    quality::RefTree      baseTree;
    quality::RefTreeLoad  load = quality::loadRefSubset( root, out.baseSha, changed.base, cfg.excludes, cfg.maxFileBytes, "qdpair-base-changed", baseGuard, baseTree );
    if( const std::optional<int> failed = recordLoad( load, baseTree, out.baseSha, "changed files of the base commit", subsetStop ) )
    {
        return failed;
    }
    load = subsetStop.stopped ? quality::RefTreeLoad::Loaded
                              : quality::loadRefSubset( root, out.targetSha, changed.target, cfg.excludes, cfg.maxFileBytes, "qdpair-target-changed", out.targetGuard, out.targetTree );
    if( const std::optional<int> failed = recordLoad( load, out.targetTree, out.targetSha, "changed files of the target commit", subsetStop ) )
    {
        return failed;
    }
    if( subsetStop.stopped )
    {
        return refPairStopRefusal( subsetStop, out, "the changed files alone were cut too" );
    }
    // defect-shape's one tree-wide input (see the header comment of this function)
    const std::vector<std::string> baseChanged   = quality::cFamilyMacroNames( baseTree.ing );
    const std::vector<std::string> targetChanged = quality::cFamilyMacroNames( out.targetTree.ing );
    const auto anyCpp = []( const IngestResult& ing ) { return std::any_of( ing.files.begin(), ing.files.end(), []( const std::string& f ) { return langFacts( langOfPath( f ) ).defectShapeNeedsMacroSet; } ); };
    if( baseChanged != targetChanged || ( !out.haveBaseMacros && ( anyCpp( baseTree.ing ) || anyCpp( out.targetTree.ing ) ) ) )
    {
        out.kinds &= static_cast<quality::KindMask>( ~quality::kindBit( "defect-shape" ) );
    }
    if( out.kinds == 0 )   // the selection was defect-shape (with whole-tree kinds) and the changed files cannot decide it: never an empty pass
    {
        return refPairStopRefusal( stop, out, "the selected kinds need the whole tree (defect-shape too: the changed files' C-family macro names differ, or a C++ file changed without the base's whole set)" );
    }
    out.degraded     = true;
    out.baseSnapshot = quality::computeSnapshot( baseTree.ing, baseTree.g, baseTree.root, nullptr, { out.kinds, out.macroOverride() } );
    if( !cfg.qualityScope.empty() )
    {
        out.targetFiles = std::move( changed.targetTree );
    }
    out.memoryStop     = !stop.stopped ? std::string() : stop.hard ? std::string( "hard" ) : std::string( memguard::phaseName( stop.soft.phase ) );
    out.memoryPressure = stop.stopped && !stop.hard && stop.soft.byPressure;
    out.stopWhere      = stop.stopped ? ( stop.hard ? stop.where : std::string( memguard::phaseName( stop.soft.phase ) ) + " of the " + stop.where.substr( stop.where.find( "the " ) + 4 ) ) : std::string();
    memguard::answerStops();   // the degraded answer answers for the stop that sent it here
    return std::nullopt;
}

// qd-memory-degrade: the two full trees, as #387 reads them — the base scored and released, then the target — with the
// projection between them. A stop in either is recorded in out.stop; `projectedNoFit` says the projection chose the
// changed files before the target was read. The projection is asked only when the changed files could answer a selected
// kind for certain: a selection of whole-tree kinds (with or without defect-shape, which the changed files may not
// decide) gains nothing from pre-empting the full attempt — that is the replay kinds_next= names, and it runs in full,
// refused only by a real stop. Exit code on an environment failure only.
// The base phase's readings for the projection: this process's own, or — QD-BASE-CHILD — the child's, the phase this
// process never ran. `before` is this process's footprint before the base phase and `fixedBefore` its construct tables
// then; `fixed` is what the phase added to them (memguard.h FIXED BYTES).
struct BaseReadings
{
    std::uint64_t before = 0, basePeak = 0, after = 0, fixed = 0;
};
BaseReadings baseReadings( const RefPairDelta& out, std::uint64_t before, std::uint64_t fixedBefore )
{
    if( out.baseFromChild )
    {
        return { out.childBefore, out.childBasePeak, out.childAfter, out.childFixed };
    }
    return { before, rw::os::mem_footprint_peak(), rw::memguard::measuredFootprint(), rw::constructTablesFootprint() - fixedBefore };
}

std::optional<int> loadFullTrees( const std::string& root, const rw::Config& cfg, RefPairDelta& out, bool& projectedNoFit )
{
    using namespace rw;
    // --quality-ack needs every kind's rows, which the changed files never give: like a whole-tree selection it is never
    // pre-empted by the projection, and only a real stop refuses it (review C2: base acked within the cap, head refused)
    const quality::KindMask certainLocal = cfg.qualityAck ? quality::KindMask( 0 )
                                         : static_cast<quality::KindMask>( out.selected & ~( quality::kWholeTreeKinds | quality::kindBit( "defect-shape" ) ) );
    if( !out.sameRef )
    {
        const std::uint64_t before      = os::mem_footprint();
        const std::uint64_t fixedBefore = constructTablesFootprint();   // construct tables an earlier ingest compiled are in `before`
        if( const std::optional<int> failed = scoreBaseCommit( root, out.baseSha, cfg, out ) )
        {
            return failed;
        }
        // #387: the base tree's index, graph and temp dir were released when scoreBaseCommit returned. QD-PAIR-BASE-CACHE: a base
        // read from its qbase blob built no tree, so there is no base ingest to project the target from: the target is read in
        // full, and only a real stop in it sends the answer to the changed files.
        if( out.stop.stopped || hardLineStops( "base commit's snapshot, with its index released", out.stop ) || certainLocal == 0 || out.baseFromCache )
        {
            return out.stop.stopped ? std::nullopt : loadTargetCommit( root, out.targetSha, cfg, out );
        }
        const auto [ baseBefore, basePeak, after, fixed ] = baseReadings( out, before, fixedBefore );
        const memguard::TargetProjection proj             = memguard::projectTargetPhase(
            { .before = baseBefore, .ingestPeak = out.ingestPeak, .basePeak = basePeak, .after = after, .fixedBytes = fixed } );
        out.needBytes       = proj.needBytes;
        out.ingestNeedBytes = proj.ingestNeedBytes;
        projectedNoFit = !proj.fits;
        if( std::getenv( "RIPWIRE_STATS" ) )   // the projection's own readings, the calibration's instrument (kProjectionScalePct)
        {
            rw::emitTo( stderr, "ripwire: memory-projection before={} ingest_peak={} base_peak={} after={} fixed={} need={} ingest_need={} measured={} fits={}\n",
                        memguard::limitSpelling( baseBefore ), memguard::limitSpelling( out.ingestPeak ), memguard::limitSpelling( basePeak ),
                        memguard::limitSpelling( after ), memguard::limitSpelling( proj.fixedBytes ), memguard::limitSpelling( proj.needBytes ),
                        memguard::limitSpelling( proj.ingestNeedBytes ), proj.measured ? 1 : 0, proj.fits ? 1 : 0 );
        }
        if( projectedNoFit )
        {
            return std::nullopt;
        }
    }
    return loadTargetCommit( root, out.targetSha, cfg, out );
}

// A cut target is never scored: its index, graph and temp dir go before the changed files are read, and so does the full
// base snapshot (the changed files' own base snapshot replaces it).
void releaseFullTrees( RefPairDelta& out )
{
    out.targetTree   = {};
    out.baseSnapshot = {};
    rw::quality::TmpTreeGuard dropped;
    std::swap( dropped.p, out.targetGuard.p );   // its destructor removes the cut tree's temp dir now
}

// D3 QD-STALE-HEADER — a range answer judges target_ref's COMMITTED tree, while a reader acts on the files in front of
// it: a check run before the last edit (or before a commit moved HEAD) cannot pass for the current tree, and nothing
// in the document said which one it was. True when HEAD's tree is not target_ref's tree, or the working tree has
// tracked changes or untracked files (the porcelain listing gitstamp's +dirty reads). False when git cannot say:
// the attribute is a disclosure that may only appear on evidence, never a guess. Two git subprocesses per range call.
inline bool rangeTreeIsStale( const std::string& root, const std::string& targetSha )
{
    const std::string headTree   = rw::quality::gitOneLine( root, "rev-parse --verify --quiet HEAD^{tree} 2>/dev/null" );
    const std::string targetTree = rw::quality::gitOneLine( root, "rev-parse --verify --quiet " + targetSha + "^{tree} 2>/dev/null" );
    if( headTree.empty() || targetTree.empty() )
    {
        return false;
    }
    return headTree != targetTree || !rw::quality::gitOneLine( root, "status --porcelain --ignore-submodules=dirty 2>/dev/null" ).empty();
}

// The range forms' refusals: a revision that does not resolve is a typo the caller can fix, everything else is the machine (the
// line --dmm's handler draws). Exit 1 with its stderr line, or nullopt when `ref` resolved.
std::optional<int> refSpecRefusal( const std::string& root, std::string_view spec, const rw::quality::RefSpec& ref )
{
    using namespace rw;
    switch( ref.status )
    {
        case quality::RefSpecStatus::BadRev:
            // The did-you-mean here cannot be a spelling neighbourhood — git already owns the ref namespace and
            // has no cheap enumeration of it — so the adjacent help names the PROBE and the three causes that
            // actually produce this on an agent's machine, which is more use than a guessed nearest ref.
            // 0.6.7: the cause list below GUESSES; on a depth-limited clone the probe KNOWS, so the first line names it
            // (gitstamp::shallowRefHint — the same sentence pr-context and merge-scout print; "" on a full clone).
            rw::emitTo( stderr, "ripwire: --quality-delta: '{}' does not resolve to a commit in {}{}\n"
                                  "  check it with `git -C {} rev-parse --verify {}^{{commit}}`; the usual causes are a typo, a ref that\n"
                                  "  lives only on a remote you have not fetched, or a shallow clone whose history stops before it\n",
                          ref.badToken.c_str(), root.c_str(), rw::gitstamp::shallowRefHint( root ), root.c_str(), ref.badToken.c_str() );
            return 1;
        case quality::RefSpecStatus::BadRange:
            rw::emitTo( stderr, "ripwire: --quality-delta: '{}' uses the three-dot form; this compares two TREES, so spell it A..B "
                                  "(or --quality-delta=$(git merge-base A B)..B if the merge base is what you meant)\n", ref.badToken.c_str() );
            return 1;
        case quality::RefSpecStatus::NoGit:
        case quality::RefSpecStatus::NoParent:
            // Environment, not a typo — and unlike --dmm (a measurement that reports UNAVAILABLE and exits 0)
            // this verb has nothing to report at all, so it takes the same exit 1 the bare form's
            // "nothing to compare against" path takes.
            rw::emitTo( stderr, "ripwire: --quality-delta={}: {}\n", std::string_view( spec.data(), spec.size() ), ref.reason.c_str() );
            return 1;
        case quality::RefSpecStatus::Ok:
            break;
    }
    return std::nullopt;
}

// Resolve the spec and materialize both sides. Returns an EXIT CODE on any refusal or environment failure
// (already reported on stderr), or nullopt when `out` is ready to compare. Splitting user error from
// environment failure is the same line --dmm's handler draws: a revision that does not resolve is a typo the
// caller can fix, everything else is the machine.
//
// qd-memory-degrade — THE LADDER. Full trees first, exactly as before, so a run that fits is the run it always was. A
// memory-guard stop in either commit's full tree (a soft crawl/parse stop or the hard line), or a projection after the
// base phase that says the target phase will not fit, releases what was loaded and answers from both commits' changed
// files instead (loadChangedFiles); exit 5 only when those do not fit or cannot stand in for the trees.
std::optional<int> loadRefPairDelta( const std::string& root, std::string_view spec, const rw::Config& cfg, RefPairDelta& out )
{
    using namespace rw;

    // QD-BASE-CHILD: the child takes the two commits its parent resolved, and asks git nothing to find them again
    const BaseChildRole    role = baseChildRole();
    const quality::RefSpec ref  = role.child ? quality::RefSpec{ quality::RefSpecStatus::Ok, role.baseSha, role.targetSha } : quality::resolveRefSpec( root, spec );
    if( const std::optional<int> refused = refSpecRefusal( root, spec, ref ) )
    {
        return refused;
    }
    // resolveRefSpec reports Ok for a working-tree target only on an EMPTY spec, which the flag table refuses, or on A..,
    // which resolveDeltaBasis sends to the working-tree floor (worktreeRangeBasis) before this; the guard is belt-and-braces so
    // a future grammar change cannot silently compare a materialized tree against a working tree whose keys are spelled
    // against a different root.
    if( ref.targetIsWorkingTree || ref.baseSha.empty() || ref.targetSha.empty() )
    {
        rw::emitRaw( stderr, "ripwire: --quality-delta needs TWO commits (A..B); use the bare --quality-delta for the working tree\n" );
        return 1;
    }
    out.baseSha   = ref.baseSha;
    out.targetSha = ref.targetSha;
    out.kinds     = out.selected;

    // DISTINCT tags — see quality::loadRefTree's header. The base tree is gone before the target is extracted, but
    // a shared tag would still let one side's extraction delete the other's directory if that order ever changed.
    out.sameRef = ( ref.baseSha == ref.targetSha );
    bool projectedNoFit = false;
    if( const std::optional<int> failed = loadFullTrees( root, cfg, out, projectedNoFit ) )
    {
        return failed;
    }
    if( out.stop.stopped || projectedNoFit )
    {
        releaseFullTrees( out );
        if( const std::optional<int> refused = loadChangedFiles( root, cfg, out, out.stop ) )
        {
            return refused;
        }
    }

    // Both values are bare 40-char object names straight out of `rev-parse --verify` (resolveRefSpec accepts
    // nothing else), so they carry no XML-significant byte and are spliced rather than escaped — the same
    // reasoning gitstamp::atAttr states for its own hex value.
    out.attrs     = " base_ref=\"" + ref.baseSha + "\" target_ref=\"" + ref.targetSha + "\" churn=\"unavailable\"";
    out.jsonAttrs = ",\"base_ref\":\"" + ref.baseSha + "\",\"target_ref\":\"" + ref.targetSha + "\",\"churn\":\"unavailable\"";
    // D3: present only when true (absent means the working tree IS target_ref's tree, or git could not say); the base
    // child's document is never the answer, so it asks git nothing.
    out.staleTree = !role.child && rangeTreeIsStale( root, ref.targetSha );
    if( out.staleTree )
    {
        out.attrs += " stale_tree=\"1\"";
        out.jsonAttrs += ",\"stale_tree\":1";
        rw::emitRaw( stderr, "ripwire: --quality-delta: stale_tree=1 - the working tree is not the target commit's tree (uncommitted edits, or "
                             "HEAD is elsewhere), so this answer is about the target commit, not the files on disk\n" );
    }
    // R1: the same two resolved shas as a range, for the rename record. Empty when the target IS the working
    // tree — `A..` is not a range git will walk, and the working-tree form's own uncommitted+window query is
    // the right scope there anyway.
    out.rangeSpan = ref.targetSha.empty() ? std::string{} : ( ref.baseSha + ".." + ref.targetSha );
    return std::nullopt;
}

// WHAT this delta is measured AGAINST, and on WHICH tree — the one place --quality-delta decides that.
// Extracted from runQualityDelta when the ref-pair form landed: floor selection was previously a single
// straight-line arm inside that body, and adding a second, differently-shaped floor turned it into the kind
// of branch pile the verb itself measures (runQualityDelta's own complexity crossed the bar on this lane's
// --quality-delta before this extraction). Everything downstream — acks, counters, both emitters, the exit
// code — reads these three fields and does not care which floor produced them.
//
// `deltaRoot` is WHICH SIDE was judged, and every root-relative key and displayed symbol downstream is
// spelled against it rather than against the repo root. In the ref-pair form the judged tree is a
// materialized temp dir: its keys must match the floor tree's key-for-key (S2), and its PID-suffixed path
// must never reach stdout — a temp path in the output would make two runs of the same comparison differ
// byte for byte, which is a determinism bug even when every finding is correct.
struct DeltaBasis
{
    rw::quality::BaselineSelection       baseSel;
    std::vector<rw::quality::Regression> regs;
    std::string                          deltaRoot;   // see above — NOT interchangeable with the repo root
    // R1 IDENTITY — the ack ledger, plus the healing pre-pass that re-files BOTH sidecars into the identity
    // the current tree uses (quality::healIdentity). The ledger is read HERE, before computeDelta, because
    // the healing needs both sidecars at once and has to run before anything reads either: heal the baseline
    // after the delta is computed and the delta has already been taken against the stale identity.
    gtl::btree_map<std::string, rw::quality::AckRecord> acks;
    rw::quality::IdentityHealing                        healing;
    std::size_t acksBadLines = 0;   // 2026-09-06: .ripwire_quality_acks lines skipped as unparseable (disclosed on the root)
    bool        ackHealingSkipped = false;   // qd-memory-degrade: a changed-files answer with a non-empty ledger (also_skipped ack-healing)
    // #228: WHICH basis produced baseSel.snapshot when the marker is one of the git-HEAD family, and WHY when
    // the fast one was refused for a reason the caller can act on. nullptr = the attribute is absent, which is
    // the ordinary archived comparison every git-HEAD marker has always meant. See quality::HeadBasis.
    const char* headBasis = nullptr;
    bool        treeIsHead = false;   // CHECK-DEFAULTS: the identity basis with no file HEAD lacks, so nothing changed (worktreeUnscannedLangs)
    // QD-IDENTITY-ONCE: the facts of the judged ingest (d.ing or tree B), gathered once for the delta and overlap display.
    // In the working-tree form the identity-basis and --show-stale snapshots share them too.
    rw::quality::Facts                       facts;
    // What computeDelta hands back beside the rows, one part per kind (QD-KINDS step 3): the dead-code exemption counts, api-new-surface=,
    // the QD-CREDIT-ROW improvements, the ratchet's and coupling's disclosures, unread_history= (exit 6), and every CURRENT-tree clone
    // group's (member-set hash, idiom verdict). The idioms are a copy of what computeDelta already had, consumed ONLY by the legacy-ack
    // backfill (quality::backfillCloneAckProvenance) on the --quality-ack path; a read-only --quality-delta fills them and never looks,
    // which keeps the two runs' reported findings identical.
    rw::quality::DeltaNotes                  notes;
    // DEP-DELTA: the dependency facts of the comparison (qddepdelta.h) — a section beside the rows, never a row, never gating
    rw::quality::DepFacts                    deps;
    // the comparison's changed paths, asked of git ONCE: <deps> and unscanned_langs= both read it (worktreeChangedListing /
    // rangeChangedPaths)
    rw::crossref::GitListing                 changedPaths;
};

// The REF-PAIR floor's comparison, once loadRefPairDelta has both sides: the base snapshot is the floor, tree B the judged
// tree, the ledger healed against it, the delta taken.
void refPairBasis( const rw::Config& cfg, const std::string& root, RefPairDelta& refs, DeltaBasis& out )
{
    using namespace rw;
    out.baseSel.snapshot = std::move( refs.baseSnapshot );
    out.baseSel.marker   = "ref-pair";
    out.deltaRoot        = refs.target().root;
    // R1 IDENTITY. The SPAN is what makes this honest here: both trees are materialized OUT of the repo
    // into temp dirs, so asking them about renames answers "not a git repo" — the renames are recorded in
    // the REAL repo, over exactly the range this comparison is about. `root` (the repo) supplies the
    // record; `refs.rangeSpan` scopes it to the pair. Everything else is identical to the working-tree
    // form, which is the point of having one healIdentity.
    // qd-memory-degrade: over the changed files the two tree-wide rescues are skipped (healIdentity's header) — said
    // as also_skipped ack-healing when the ledger holds any row they could have re-filed. The clone-idiom export is
    // asked for only where it is read (the --quality-ack backfill), so a kind selection without the clone kinds skips
    // the clone passes.
    out.acks              = quality::readAckRecords( quality::acksPath( root ) );
    out.ackHealingSkipped = refs.degraded && !out.acks.empty();
    out.healing = quality::healIdentity( out.baseSel.snapshot, out.acks, refs.target().ing, refs.target().g,
                                         out.deltaRoot, root, cfg.qualityAck, refs.rangeSpan, /*treeWideRescues=*/!refs.degraded );
    // QD-SHRINK-PAIR: the base commit's bodies, read from the REAL repo (both trees here are temp dirs) for the clone rows that need them
    quality::DeltaSources sources;
    sources.baseBodies = [ root, baseSha = refs.baseSha ]( const std::vector<std::string>& relPaths ) { return quality::cloneBodiesAt( root, baseSha, relPaths ); };
    auto [ regs, notes ] = quality::computeDelta( refs.target().ing, refs.target().g, out.baseSel.snapshot, out.deltaRoot, cfg.excludes, cfg.maxFileBytes,
                                                  quality::KindScope{ refs.kinds, refs.macroOverride(), /*cloneIdioms=*/cfg.qualityAck }, sources, &out.facts );
    out.regs  = std::move( regs );
    out.notes = std::move( notes );
}

// The WORKING-TREE floors' comparison, once out.baseSel holds the floor: the judged tree is the working tree (d.ing, d.g),
// `floorRef` the commit the floor was taken at (HEAD, or A in the A.. form) and `renameSpan` the range its rename record
// is read over ("" = the uncommitted renames plus the window, as the bare form always read it).
void worktreeDelta( const MainDispatch& d, const RefPairDelta& refs, DeltaBasis& out, const std::string& floorRef, const std::string& renameSpan )
{
    using namespace rw;
    const Config&      cfg  = d.cfg;
    const std::string& root = d.root;
    // R1 IDENTITY — heal both sidecars into the current tree's identity BEFORE the delta is taken against
    // them. One root here: the judged tree and the git record are the same directory in this form.
    out.acks    = quality::readAckRecords( quality::acksPath( root ), out.acksBadLines );
    out.healing = quality::healIdentity( out.baseSel.snapshot, out.acks, d.ing, d.g,
                                         std::string( cfg.rootPath ), root, cfg.qualityAck, renameSpan );
    const std::string     ratchetRoot( cfg.rootPath );
    quality::DeltaSources sources;
    sources.bestSince  = [ ratchetRoot ]( const std::vector<std::string>& relPaths ) { return quality::tangleBestSince( ratchetRoot, "HEAD", relPaths ); };
    sources.baseBodies = [ ratchetRoot, floorRef ]( const std::vector<std::string>& relPaths ) { return quality::cloneBodiesAt( ratchetRoot, floorRef, relPaths ); };   // QD-SHRINK-PAIR
    auto [ regs, notes ] = quality::computeDelta( d.ing, d.g, out.baseSel.snapshot, cfg.rootPath, cfg.excludes, cfg.maxFileBytes,
                                                  quality::KindScope{ refs.kinds, nullptr, /*cloneIdioms=*/true }, sources, &out.facts );
    out.regs  = std::move( regs );
    out.notes = std::move( notes );
    // hwh-fix4 (N1): against a pinned sidecar the rename record re-files baseline rows; refused on a partial clone, it is unread history
    out.notes.historyUnread.renames = out.healing.renames.refusedPartial && out.baseSel.marker == std::string_view( "sidecar" );
}

// #1064 — --quality-delta=A..: the WORKING TREE against commit A, uncommitted edits included, so a multi-commit branch is
// checked before its next commit instead of commit → check → amend. The floor is A's snapshot, scored exactly as the range
// form scores its base (scoreBaseCommit: the qbase cache, else an in-process build); the judged side is the working tree the
// bare form judges. No sidecar is read, written or deleted. Its rename record is the committed range A..HEAD (a rename still
// uncommitted is followed by body content alone). A memory stop in A's tree refuses (exit 5): this form has no changed-files
// answer to fall back to.
std::optional<int> worktreeRangeBasis( const MainDispatch& d, RefPairDelta& refs, DeltaBasis& out )
{
    using namespace rw;
    const Config&          cfg = d.cfg;
    const quality::RefSpec ref = quality::resolveRefSpec( d.root, cfg.qualityDeltaRange );
    if( const std::optional<int> refused = refSpecRefusal( d.root, cfg.qualityDeltaRange, ref ) )
    {
        return refused;
    }
    refs.baseSha = ref.baseSha;
    refs.kinds   = refs.selected;
    if( const std::optional<int> failed = scoreBaseCommit( d.root, ref.baseSha, cfg, refs ) )
    {
        return failed;
    }
    if( refs.stop.stopped )
    {
        return refPairStopRefusal( refs.stop, refs, "the A.. form reads the base commit whole" );
    }
    out.baseSel.snapshot = std::move( refs.baseSnapshot );
    out.baseSel.marker   = "worktree-range";
    out.deltaRoot        = std::string( cfg.rootPath );
    // Its own name, not base_ref=/target_ref=: those say two COMMITTED trees with at= omitted, and this answer has at=.
    refs.attrs     = " worktree_base=\"" + ref.baseSha + "\"";
    refs.jsonAttrs = ",\"worktree_base\":\"" + ref.baseSha + "\"";
    worktreeDelta( d, refs, out, ref.baseSha, ref.baseSha + "..HEAD" );
    return std::nullopt;
}

// Returns an EXIT CODE when there is nothing to compare against (already reported), nullopt when `out` holds
// a usable comparison. `refs` is the CALLER's because it owns the materialized trees' teardown, and those
// trees must outlive every read of `out.regs`.
std::optional<int> resolveDeltaBasis( const MainDispatch& d, const std::string& baselineFile,
                                      RefPairDelta& refs, DeltaBasis& out )
{
    PROFILE_SCOPE_DESCRIBE( "qd verb: resolveDeltaBasis (baseline select + snapshot + heal + delta)" );
    using namespace rw;
    const Config&       cfg  = d.cfg;
    const std::string&  root = d.root;

    // ── #1064: A.. — the working tree against commit A ─────────────────────────────────────────────────
    if( quality::refSpecTargetsWorkingTree( cfg.qualityDeltaRange ) )
    {
        return worktreeRangeBasis( d, refs, out );
    }
    // ── the REF-PAIR floor: two COMMITTED trees, neither of them the working tree ─────────────────────────
    if( !cfg.qualityDeltaRange.empty() )
    {
        if( const std::optional<int> refused = loadRefPairDelta( root, cfg.qualityDeltaRange, cfg, refs ) )
        {
            return refused;
        }
        // No sidecar is read, written or DELETED by this form. Deliberate, and disclosed in --help: the
        // sidecar's whole contract is "pinned at the current HEAD", which says nothing about a pair of
        // arbitrary commits — and the bare form's self-heal deleting a user's pinned floor as a side effect
        // of a wave-level measurement would be a side effect nobody asked for.
        refPairBasis( cfg, root, refs, out );
        return std::nullopt;
    }

    // ── the WORKING-TREE floors, unchanged ───────────────────────────────────────────────────────────────
    // Precedence: (1) an explicit `.ripwire_quality_baseline` sidecar (from --quality-baseline) wins whenever
    // it is pinned at the CURRENT HEAD — the mid-task convergence loop (baseline once, edit, re-check) is
    // unchanged; (2) else — no sidecar, or a STALE one (see R3 below) — if the root is a git repo with a HEAD
    // tree, auto-baseline against HEAD so the "before I push" loop works with no start-of-task ritual (T0.1);
    // (3) else degrade to the exit-1 "run --quality-baseline first" guidance (non-git / unborn /
    // detached-no-tree — unchanged).
    //
    // STALENESS + the self-heal live in ONE place, quality::selectBaseline — R3 owner ruling (2026-07-29): a
    // sidecar whose pinned sha != the CURRENT HEAD sha is STALE, full stop. The B10.1b "reachable ancestor is
    // a deliberately-pinned floor" carve-out this arm used to apply (gitIsAncestor) is REVOKED: a parallel
    // session's sidecar pinned at a commit that merely happened to be an ancestor of this session's HEAD made
    // THIS arm report 31 phantom regressions while the MCP quality_delta verb — same binary, same repo, same
    // second — correctly reported zero. That divergence was only possible because each arm carried its own
    // copy of the test; there is now exactly one, in quality.h.
    //
    // What remains this arm's own POLICY is the `removeStaleFile=true` argument: the stale sidecar is silently
    // UNLINKED (best-effort) so the NEXT run sees no file at all rather than rediscovering the same dead pin,
    // and the ONLY record is the `baseline=` XML attribute ("git-HEAD (stale sidecar removed)") — no stderr
    // spam, which is the B10.1b noise fix that survives the ruling intact. The read-only MCP arm passes false
    // and reports "…ignored" instead. When the unlink FAILS (read-only parent dir) this arm degrades to the
    // read-only story — marker "…ignored", one DISCLOSE from the seam — because the pin is still
    // on disk; `isStaleFileOnDisk()` is the fact, and the fatal message words itself from it, not the intent.
    refs.kinds    = refs.selected;   // CHECK-DEFAULTS: the kinds selector runs here too (applyKindSelector); every kind when absent
    out.deltaRoot = std::string( cfg.rootPath );
    out.baseSel   = quality::selectBaseline( root, baselineFile, /*removeStaleFile=*/true );
    if( !out.baseSel.isSidecarHonored() )
    {
        // #228 part 1 — the IDENTITY BASIS (quality.h): when the tracked tree already IS HEAD, the baseline is
        // this tree's own snapshot, so a no-op diff is empty by construction instead of by luck. Falls back to
        // the archived HEAD snapshot on any modified tree, unchanged.
        quality::HeadBasis basis = quality::computeHeadBasis( root, d.ing, d.g, cfg.rootPath, cfg.maxFileBytes, cfg.excludes, &out.facts );
        if( !basis.ok )
        {
            // w1 MED: this used to say "no <file>" in BOTH cases — factually false when the file is a STALE
            // sidecar that was just dropped, and doubly so when the self-heal unlink FAILED and the thing is
            // still sitting on disk. The stale-aware wording (and the MCP twin it mirrors) lives in
            // noBaselineFatalMessage above. Exit code is unchanged (1) in every branch.
            std::fputs( noBaselineFatalMessage( baselineFile, out.baseSel ).c_str(), stderr );
            return 1;
        }
        out.baseSel.snapshot   = std::move( basis.snapshot );
        out.headBasis          = basis.basis;
        out.treeIsHead         = basis.treeIsHead();
        if( basis.notAtHead != 0 )
        {
            // The basis is stated where it is not the obvious one: these files are in the tree and in the graph,
            // so they shape every verdict, but HEAD does not hold them and the baseline therefore does not
            // either — their own symbols read as new, exactly as they do against an archived HEAD.
            rw::emitTo( stderr, "ripwire: {} indexed file(s) are not tracked at HEAD — their symbols are judged as NEW; tracked symbols are compared "
                                  "with HEAD's own content in this same tree\n", basis.notAtHead );
        }
        if( out.baseSel.sidecarUnreadable )
        {
            // 2026-09-06 stranger audit: this used to print "no <file>" about a file sitting on disk.
            rw::emitTo( stderr, "ripwire: {} exists but is not a readable baseline (unrecognizable, an older sidecar format, or a pre-Q1 sidecar without per-symbol loc records) — IGNORED; "
                                  "auto-comparing the working tree vs git HEAD; re-pin it with --quality-baseline\n", baselineFile.c_str() );
        }
        else if( out.baseSel.isSidecarForeign() )
        {
            // Said on stderr like the unreadable case above and unlike the stale one: a stale pin is removed, so its
            // silence costs one run, while a foreign pin stays on disk and is ignored on every run until re-pinned.
            rw::emitTo( stderr, "ripwire: {} was pinned by another ripwire build (its producer stamp does not name this binary's sources, and a dead set depends on how "
                                  "calls were resolved) — IGNORED and left on disk; auto-comparing the working tree vs git HEAD; run --quality-delta with the build that "
                                  "pinned it, or re-pin on a clean tree (commit or stash first) with --quality-baseline\n", baselineFile.c_str() );
        }
        else if( !out.baseSel.isSidecarStale() && !out.baseSel.sidecarSymlinkRefused )
        { // the stale/healed case is silent by design — only the true "never baselined" case is informative. A refused
          // link (pathguard.h round 3) is not "never baselined" either, and pathguard has already said why on stderr.
            rw::emitTo( stderr, "ripwire: no {} — auto-comparing the working tree vs git HEAD; no pin needed (a --quality-baseline pin lapses at the next commit)\n",
                          baselineFile.c_str() );
        }
    }
    worktreeDelta( d, refs, out, "HEAD", {} );
    return std::nullopt;
}

// P1.2 — expand the reserved `diff` token into one literal path pattern per changed INDEXED file. It lives
// in the verb because reading git is the verb's job and quality::Scope is a pure value; and it runs BEFORE
// refuseUnusableScope, so the expanded set is what the "names nothing indexed" test sees.
//
// FOUR refusals, all of the same shape and for the same reason — under a scope, a silent zero reads as
// "you're clean", which is the most dangerous sentence this verb can say.
std::optional<int> expandScopeDiff( rw::quality::Scope& scope, std::string_view range, const rw::IngestResult& judged,
                                    const std::string& root, std::string_view deltaRoot, std::size_t& diffFileCount )
{
    const bool worktreeRange = rw::quality::refSpecTargetsWorkingTree( range );   // #1064: A.. judges the working tree against A
    const bool refPair       = !range.empty() && !worktreeRange;
    if( !rw::quality::scopeUsesDiffToken( scope ) || !rw::quality::scopeSpecIsSpellable( scope.spec ) )
    {
        return std::nullopt;   // not our token, or a spec refuseUnusableScope is about to refuse anyway
    }
    if( refPair )
    {
        // The token names the WORKING TREE's changes, and this form compares two committed trees — the
        // working tree is not part of the comparison at all, so the answer would describe a different tree
        // than the one being judged.
        rw::emitRaw( stderr, "ripwire: --scope=diff scopes to the WORKING TREE's changes, but --quality-delta=A..B compares two COMMITTED trees —\n"
                              "  spell the scope as paths there (e.g. --scope=src/quality.h), or drop the range to measure the working tree\n" );
        return 1;
    }
    if( worktreeRange )
    {
        // #1064: the token is the changes against HEAD, and A.. compares against A — the commits between would fall out of scope.
        rw::emitRaw( stderr, "ripwire: --scope=diff scopes to the working tree's changes against HEAD, but --quality-delta=A.. compares against A —\n"
                              "  spell the scope as paths there (e.g. --scope=src/quality.h)\n" );
        return 1;
    }
    std::vector<char> changed( judged.files.size(), 0 );
    if( !rw::gitChangedFiles( root, judged, changed ) )
    {
        rw::emitTo( stderr, "ripwire: --scope=diff needs git to say what changed, and {} is not a readable git repository —\n"
                              "  name the paths instead (e.g. --scope=src/quality.h,src/verbs_quality.h)\n", root.c_str() );
        return 1;
    }
    std::vector<std::string> expanded;
    for( const std::string& p : scope.patterns )
    {
        if( p != rw::quality::kScopeDiffToken )
        {
            expanded.push_back( p );   // the token composes by UNION with any literal patterns beside it
        }
    }
    for( std::size_t fileIndex = 0; fileIndex < changed.size(); ++fileIndex )
    {
        if( changed[ fileIndex ] )
        {
            expanded.emplace_back( rw::relForHash( judged.files[ fileIndex ], deltaRoot ) );
            ++diffFileCount;
        }
    }
    if( diffFileCount == 0 )
    {
        rw::emitRaw( stderr, "ripwire: --scope=diff expanded to NO changed indexed file — the working tree matches the baseline (or the edits are in files\n"
                              "  this index does not carry), so the scope owns nothing and an exit 0 under it would say nothing about your change\n" );
        return 1;
    }
    rw::sortutil::sortUnique( expanded );
    scope.patterns.swap( expanded );
    return std::nullopt;
}

// P1 — the scope flag's two REFUSALS, in their own symbol. They live in the verb rather than in cli.h for
// the reason --quality-panel=PRESET's refusal does: the vocabulary belongs to quality.h, and cli.h is a leaf
// that includes only ingest.h. Returns an exit code (already reported on stderr) or nullopt when the scope
// is usable. `judged` is the tree the findings were taken from — the working tree, or tree B in the
// ref-pair form — because "names nothing indexed" has to be asked of the corpus that was actually measured.
// `commitFiles` (qd-memory-degrade): a changed-files answer indexed only the changed files, so a scope naming an UNCHANGED
// file is not a typo there — the test reads the target commit's whole file list instead (its root-relative paths).
std::optional<int> refuseUnusableScope( const rw::Config& cfg, const rw::quality::Scope& scope,
                                        const rw::IngestResult& judged, std::string_view deltaRoot,
                                        const std::vector<std::string>* commitFiles = nullptr )
{
    if( !scope.active() )
    {
        return std::nullopt;
    }
    if( !rw::quality::scopeSpecIsSpellable( cfg.qualityScope ) )
    {
        // The spec is recorded VERBATIM as a whitespace-delimited by= token in the ack ledger and echoed into
        // an XML attribute. A pattern that cannot round-trip through both is refused here rather than mangled
        // at the emitter: matching against something the caller never typed is the one outcome worse than
        // not matching at all.
        rw::emitTo( stderr, "ripwire: --scope={} contains whitespace or an XML metacharacter — a scope is recorded verbatim in the ack ledger and in the report,\n"
                              "  so each pattern must be spellable as one token (e.g. --scope=src/quality.h,src/verbs_quality.h)\n", std::string_view( cfg.qualityScope.data(), cfg.qualityScope.size() ) );
        return 1;
    }
    // A scope that names nothing INDEXED is a typo, not a measurement — and a typo here reads as "you're
    // clean", which is the single most dangerous thing this verb can say. Refuse loudly, the same ruling
    // --dead-code=DIR already carries.
    for( const std::string& indexedPath : judged.files )
    {
        if( scope.matchesPath( rw::relForHash( indexedPath, deltaRoot ) ) )
        {
            return std::nullopt;
        }
    }
    if( commitFiles != nullptr && std::any_of( commitFiles->begin(), commitFiles->end(), [ & ]( const std::string& p ) { return scope.matchesPath( p ); } ) )
    {
        return std::nullopt;
    }
    rw::emitTo( stderr, "ripwire: --scope={} matches no indexed path — an exit 0 under a scope that owns nothing is a failure, not a clean tree\n"
                          "  (patterns are matched ROOT-RELATIVE, the same spelling p= prints: --scope=src or --scope=src/quality.h, not an absolute path)\n", std::string_view( cfg.qualityScope.data(), cfg.qualityScope.size() ) );
    return 1;
}

// P1 — the partition itself: move every finding the scope does not cover into `outOfScope`, and return how
// many of the disclosed rows WOULD have gated. Called before the in-scope ratchet so acked= counts this
// scope's suppressions rather than the whole tree's.
//
// F-05 fix (audit 2026-09-02, item 2): this USED to ack-ratchet outOfScope too ("a sibling's ALREADY-ACKED
// row is answered over there, so disclosing it again would be noise") — but kScopeLegend promises the
// out-of-scope element is "not dropped: … every one of them is printed", unconditionally, and an ack
// written by ANYONE (not just the row's own owner — applyAckRatchet does not check by= at all) made a row
// vanish from that element entirely: a sibling's exclusive debt, acked once under its OWN scope for an
// unrelated reason, silently stopped being disclosed to every other scope's report. Confirmed live: acking
// two of an owner's four exclusive findings under --scope=alpha made a LATER --scope=beta run's
// <out-of-scope> show zero of that owner's rows instead of the two still-unacked, non-straddling ones.
// Disclosure is now unconditional — outOfScope keeps every row the scope does not cover, acked or not.
// wouldGate stays ack-aware (an already-acked row would not have gated even inside its owner's own scope),
// computed via findSuppressingAck so nothing is removed from what gets printed.
std::size_t partitionByScope( const rw::quality::Scope& scope, std::vector<rw::quality::Regression>& regs,
                              std::vector<rw::quality::Regression>& outOfScope,
                              const gtl::btree_map<std::string, rw::quality::AckRecord>& acks )
{
    ASSUME_NO_ALIAS( regs, outOfScope );   // push_back into outOfScope while iterating regs: the same vector twice is UB
    if( !scope.active() )
    {
        return 0;
    }
    std::vector<rw::quality::Regression> mine;
    mine.reserve( regs.size() );
    for( rw::quality::Regression& r : regs )
    {
        ( rw::quality::scopeCovers( scope, r ) ? mine : outOfScope ).push_back( std::move( r ) );
    }
    regs.swap( mine );
    std::size_t wouldGate = 0;
    for( const rw::quality::Regression& r : outOfScope )
    {
        if( !rw::quality::rowGates( r ) )
        {
            continue;
        }
        if( rw::quality::findSuppressingAck( r, acks ) != nullptr )
        {
            continue;   // acked (by whoever) — would not have gated even in its own scope
        }
        ++wouldGate;
    }
    return wouldGate;
}

// P1 — THE RUBBER-STAMP GUARD, in its own symbol because it is the point of the whole flag. Under a scope an
// out-of-scope finding is not in the ack SELECTION at all: there is no spelling of --quality-ack that writes
// one. That leaves exactly one case worth a hard refusal rather than a silent skip — an --ack-only pattern
// that NAMES a row belonging to someone else. It is the difference between "the flag narrowed what I
// accepted" and "I asked for that row and did not get it", so the whole ack is refused, nothing is written,
// and the rows are named. `selected` is the caller's ack predicate, passed rather than rebuilt so the two
// sites can never disagree about what a pattern selects.
template<typename Selector>
std::optional<int> refuseForeignAckSelection( const rw::Config& cfg, const rw::quality::Scope& scope,
                                              const std::vector<rw::quality::Regression>& outOfScope,
                                              std::string_view deltaRoot, Selector&& selected )
{
    if( !scope.active() || cfg.qualityAckOnly.empty() )
    {
        return std::nullopt;
    }
    std::string named;
    std::size_t namedCount = 0;
    for( const rw::quality::Regression& r : outOfScope )
    {
        if( !selected( r, /*inScope=*/false ) )
        {
            continue;
        }
        ++namedCount;
        if( namedCount <= 8 )   // a listing, not a dump: the count in the sentence above it is the total
        {
            named += "\n    " + r.kind + " " + rw::quality::displaySym( r.sym, deltaRoot );
            if( rw::quality::rowShowsLocator( r ) )
            {
                named += " at " + r.path + ":" + std::to_string( r.line );
            }
        }
    }
    if( namedCount == 0 )
    {
        return std::nullopt;
    }
    rw::emitTo( stderr, "ripwire: --ack-only={} selects {} finding(s) OUT OF SCOPE for --scope={} — refusing, and writing nothing at all:{}{}\n"
                          "  those rows belong to whoever is editing those paths. Acking them here writes their debt into a committed ledger under YOUR\n"
                          "  reason string, which is how a per-finding ratchet becomes a rubber stamp. Narrow the pattern, or widen the scope if they really are yours.\n", std::string_view( cfg.qualityAckOnly.data(), cfg.qualityAckOnly.size() ), namedCount, scope.spec.c_str(),
                  named.c_str(), namedCount > 8 ? "\n    …" : "" );
    return 1;
}

// ── quality-delta legend, SECTIONED (density round 2026-09-02, lane B) ────────────────────────────
//
// WHY THIS SHAPE. --quality-delta ranks first in this tool's measured call mix — CLAUDE.md tells every
// agent to run it before calling work done — and its legend was ONE 8,574 B constant (10,512 B with the
// scope half) emitted
// unconditionally against a 572 B payload on a clean run — 93.7% of every "am I done?" checkpoint was
// fixed text the reader had already met. The fix generalizes the rule kScopeLegend below already
// followed alone: A DEFINITION IS EMITTED WHEN THE THING IT DEFINES IS IN THE DOCUMENT. Nothing is
// dropped and no limit is softened — a reader still can never meet an undefined name, because a name
// and its sentence appear together or not at all. What went away is (a) four baseline= markers this
// run did not use, (b) the identity/rekey/duplication paragraphs for attributes this run did not emit,
// and (c) prose that restated --help. --help is the catalog; this is the key to THIS document.
//
// G4, for every constant below: an XML comment may never contain the literal byte pair "--", so flag
// names are written bare ("quality-baseline", "the scope flag"), and no "%" appears anywhere because
// these reach stdout through one-argument writes. NO ATTRIBUTE=VALUE NUMERIC LITERAL may be spelled in
// this prose either: several gates grep the header counters (regressions=, gating=, stale=) and a
// quoted example here would be matched ahead of the real one.

// Always. The verb, the sixteen kinds, the three axes, the exit predicate, and the two counters that are
// printed even at zero. Every row in the document — finding rows and stale-ack rows alike — carries
// kind=, so it is defined here rather than in either conditional row dictionary.
// P8 (L7): the bar= literals in emitRow mirror quality.h's constants — pinned here so a moved bar cannot drift the row
static_assert( rw::quality::kCcxBar == 15 && rw::quality::kLocBar == 60 && rw::quality::kNestBar == 4 && rw::quality::kParamBar == 5,
               "verbs_quality.h emitRow spells the four bars as literals — update them with quality.h" );

// P8 (L7): bar= beside the number it judges, on the numeric kinds (the literals the static_assert above pins), "" on every other kind.
inline const char* qdBarAttrOf( std::string_view kind ) noexcept
{
    static constexpr std::pair<std::string_view, const char*> kBars[] = {
        { "complexity", " bar=\"15\"" }, { "verbosity", " bar=\"60\"" }, { "nesting", " bar=\"4\"" }, { "params", " bar=\"5\"" }, { "tangle", " bar=\"6\"" },
    };
    const auto* it = std::find_if( std::begin( kBars ), std::end( kBars ), [ kind ]( const auto& b ) { return b.first == kind; } );
    return it == std::end( kBars ) ? "" : it->second;
}

inline constexpr const char* kQdLegendCore =
    "<!-- ripwire quality-delta: only what a change made WORSE against the floor baseline= names below. "
    "Descriptive: weigh and fix the real ones, do not game the number (a wrong abstraction beats a low "
    "score). SIXTEEN KINDS; kind= on every row names which one: complexity over the ccx bar, verbosity "
    "(LOC), nesting, params, duplication, dead-code, api-surface (new public contract drift), "
    "error-masking, short-horizon-churn, new-clone-of-reused-helper, placeholder (added stub/TODO), "
    "defect-shape (defect= names it), tangle (a long function's nesting, deep share and steering locals), "
    "coupling, super-linear (report-only), perf-shape (a hint: rule= names the shape). "
    "THREE independent axes, in this "
    "order: (1) acked findings are suppressed entirely (acked= counts them); (2) ORIGIN — a finding on a "
    "symbol that EXISTED at the baseline is preexisting-worse (no origin attribute), one that exists only "
    "because the code is NEW carries origin=\"new-symbol\"; (3) MATERIALITY — a small numeric delta is "
    "sev=\"minor\", and minor= counts them. EXIT 2 fires only on a gating row (gating=): unacked, in-scope, major, and "
    "preexisting-worse or a new-symbol exception — new-symbol rows never gate, except defect-shape format-arity/npos-wrap/unsigned-wrap, "
    "a new function at the ceiling and a tangled new function. Exit 0 is no verdict on new or minor rows: read them. Clone kinds are new-symbol only when EVERY member is new; short-horizon-churn is "
    "preexisting by construction. preexisting-worse= and new-symbol= partition regressions=. stale= is a "
    "FOURTH axis, never gating and never counted in regressions=: rows in the .ripwire_quality_acks ledger "
    "whose target no longer applies. "
    "api-new-surface= COUNTS the new PUBLIC symbols (never gates, not in regressions=, printed even at zero). "
    "register-macro-excluded= is a FLOOR, not a finding: symbols this run excluded from the dead-code kind "
    "because their own definition is a registered self-registering test/benchmark macro call. Never gates, "
    "never counted in regressions=, printed even at zero (zero: none excluded, not a skipped check). "
    // P3 (L7): next= on gating rows, defined where the reader meets it
    "A gating row's next= is the one pasteable follow-up: expand on FILE:NAME, the body to fix (a duplication row names a SET and carries none). "
    // P8 (L7): the threshold beside the number
    "bar= on a complexity/verbosity/nesting/params row is the threshold now= is judged against (ccx 15, loc 60, nest 4, params 5). ";

// CR712-SHSTATUS-DEPTH — present-only: rides with shell_cut= on the root (QdRootFields::shellCut), absent at 0.
inline constexpr const char* kQdShellCutLegend =
    "shell_cut=N: shell files whose parse stopped at nesting depth 64; such a file's Bash defect-shape scan is discarded "
    "whole, so defect-shape judged no line of it. ";

static_assert( rw::shstatus::kMaxShellNest == 64, "kQdShellCutLegend's and compactlegend.h's shell_cut= sentences say depth 64" );

// CHECK-DEFAULTS (audit U1) — present-only: rides with unscanned_langs= on the root (QdRootFields::unscannedLangs), absent when every
// changed code file was scanned. The kind's own "not checked" sentences print only beside a defect-shape row, so this is the one
// place a clean answer says what it did not read.
inline constexpr const char* kQdUnscannedLangsLegend =
    "unscanned_langs= lists, alphabetically, the languages of this change's code files that defect-shape has no scanner for (it "
    "scans C, C++, Python, Bash and Markdown only), so no defect-shape row there is no verdict; \"unknown\": git could not list "
    "the changed files. ";

// The five languages the sentence above (and compactlegend.h's unscanned_langs= entry) names are exactly LangFacts' scanned set.
inline constexpr bool kQdDefectScanLangsAreTheNamedFive = []
{
    std::size_t scanned = 0;
    for( const rw::LangFacts& facts : rw::kLangFacts )
    {
        scanned += facts.defectScan != rw::DefectScan::None ? 1u : 0u;
    }
    return scanned == 5 && rw::langFacts( rw::Lang::C ).defectScan != rw::DefectScan::None && rw::langFacts( rw::Lang::Cpp ).defectScan != rw::DefectScan::None
        && rw::langFacts( rw::Lang::Python ).defectScan != rw::DefectScan::None && rw::langFacts( rw::Lang::Bash ).defectScan != rw::DefectScan::None
        && rw::langFacts( rw::Lang::Markdown ).defectScan != rw::DefectScan::None;
}();
static_assert( kQdDefectScanLangsAreTheNamedFive, "kQdUnscannedLangsLegend and compactlegend.h's unscanned_langs= name the five languages defect-shape scans" );

// API-SURFACE-LANGS — present-only: rides with api-unread= on the root (QdRootFields::apiUnread), absent when no changed definition is in one.
inline constexpr const char* kQdApiUnreadLegend =
    "api-unread=: the languages (short tags) of definitions this change added or whose parameter count moved, whose public surface "
    "api-surface does not read; it made no api-surface row for them either way. ";

// API-SURFACE-LANGS — present-only: rides when an api-surface row is sev="minor" because its language's rows do not gate yet.
inline constexpr const char* kQdApiReportOnlyLegend =
    "An api-surface row outside C/C++/Objective-C (CUDA, Metal), TS/JS and C# is sev=\"minor\" whatever its size: report-only until "
    "that language's precision is measured. ";
// The legend and --help name the gating set; every other language with a read surface is report-only. Proved over the whole table.
inline constexpr bool apiGatingSetIsTheNamedOne() noexcept
{
    for( std::size_t l = 0; l < rw::kLangCount; ++l )
    {
        const rw::Lang lang  = static_cast<rw::Lang>( l );
        const bool     named = lang == rw::Lang::Cpp || lang == rw::Lang::C || lang == rw::Lang::ObjC || lang == rw::Lang::TypeScript
                            || lang == rw::Lang::JavaScript || lang == rw::Lang::CSharp;
        if( rw::langFacts( lang ).api.rowsGate != named )
        {
            return false;
        }
    }
    return true;
}
static_assert( apiGatingSetIsTheNamedOne(), "kQdApiReportOnlyLegend and --help name the languages whose api-surface rows gate" );

// The macro FAMILIES, and why a member of one cannot be judged dead — printed only when the run actually
// excluded something, because on a repo with no such macro the roster explains an empty set.
inline constexpr const char* kQdRegisterMacroLegend =
    "The registered families are doctest/Catch2 TEST_CASE, GoogleTest TEST/TEST_F/TEST_P, Google Benchmark "
    "BENCHMARK, plus any name a .ripwire_config register_macros= line adds; each registers itself through a "
    "static initializer the call graph cannot see, so zero in-edges on one is not evidence of anything. ";

// issue #499 — present-only: printed only when register-macro-excluded= is non-zero AND the tree holds a Rust test-harness
// function (DeltaBasis::rustTestExcluded), so a tree with no Rust test pays no byte for it.
inline constexpr const char* kQdRustTestLegend =
    "Rust #[test] and #[tokio::test] functions count too: the test harness calls them, and no call in the tree names them. ";

// F-13 (audit 2026-09-02) — printed only when .ripwire_config itself has something wrong with it, which
// used to be a silent no-op: a typo'd key was skipped with no trace, and a register_macros= name that
// matched nothing in the corpus looked exactly like one that was quietly doing its job. config-warnings=
// is the one root count covering both; the specific keys/names are on stderr (never guessed at in the XML
// — a name a hand-edited config carries is not free text this attribute repeats).
inline constexpr const char* kQdRegisterMacroWarnLegend =
    "config-warnings= is a FLOOR, never gating and printed only when non-zero: it counts two DISCLOSED "
    ".ripwire_config problems, each also written to stderr — an unrecognized key (the keys this file "
    "reads are register_macros and vendored_paths) and a register_macros= name that matched no indexed symbol, either a typo or "
    "a macro this corpus does not use. Neither refuses the run; a misconfigured exemption is not a broken "
    "tree, but a silent one used to read as a working one. ";

// One sentence per baseline= marker, and ONLY the marker this run actually used. The five are not
// interchangeable — three of them compare against HEAD, so anything already committed cannot appear —
// and the state a reader is in is the state they need spelled out.
inline constexpr const char* kQdBaseSidecar =
    "baseline=\"sidecar\" is the pinned .ripwire_quality_baseline snapshot, honored because it was pinned "
    "at the CURRENT git HEAD: the one floor YOU chose. ";
inline constexpr const char* kQdBaseHead =
    "baseline=\"git-HEAD\" means no sidecar existed, so the working tree was auto-compared against the "
    "HEAD tree — anything already committed cannot appear. ";
inline constexpr const char* kQdBaseHeadRemoved =
    "baseline=\"git-HEAD (stale sidecar removed)\" means a sidecar existed, was pinned at a DIFFERENT sha, "
    "and this run DELETED it from your working tree before falling back to the HEAD tree (re-pin with "
    "quality-baseline) — so anything already committed cannot appear. ";
inline constexpr const char* kQdBaseHeadUnreadable =
    "baseline=\"git-HEAD (sidecar unreadable)\" means a .ripwire_quality_baseline EXISTS but could not be read as one "
    "(no recognizable structure, an older sidecar format, or a pre-Q1 sidecar without per-symbol loc records), so it was IGNORED and the "
    "working tree was compared against the HEAD tree, and an allow-dirty pin's absorbed findings are not in force — re-pin it on a "
    "clean tree (commit or stash first) with quality-baseline. baseline_bad_lines= and "
    "acks_bad_lines=, when present, count sidecar lines of a known kind whose payload did not parse and were "
    "skipped (absent means none). ";
inline constexpr const char* kQdBaseHeadSymlinkRefused =
    "baseline=\"git-HEAD (symlinked sidecar refused)\" means .ripwire_quality_baseline is a SYMLINK, which is refused on "
    "read exactly as on write: it was not opened, so the working tree was compared against the HEAD tree — replace "
    "the link with a regular copy of its target, or remove it and re-pin with quality-baseline. ";
inline constexpr const char* kQdBaseHeadIgnored =
    "baseline=\"git-HEAD (stale sidecar ignored)\" is the same staleness verdict, but the file was left on "
    "disk (the read-only MCP arm, or an unlink that failed), and the comparison fell back to the HEAD "
    "tree — so anything already committed cannot appear. ";
// The producer rule (quality.h BaselineSource). Spelled for a reader who pinned on purpose and is looking at a
// floor they did not choose: why their file was not used, that it is still there, and the two ways back.
inline constexpr const char* kQdBaseHeadForeign =
    "baseline=\"git-HEAD (foreign sidecar ignored)\" means a .ripwire_quality_baseline pinned at the CURRENT HEAD was "
    "written by ANOTHER ripwire build: its producer stamp does not name this binary's sources, or it has none. A dead "
    "set depends on how calls were resolved, so that floor could invent a dead-code regression or hide a real one; it "
    "was IGNORED, left on disk, and the working tree was compared against the HEAD tree this build computed — so "
    "anything already committed cannot appear, and an allow-dirty pin's absorbed findings are not in force. Run the "
    "delta with the build that pinned it, or re-pin on a clean tree (commit or stash first) with quality-baseline. ";
// H11 — emitted ONLY when baseline_absorbed= is on the root, i.e. when the honored sidecar was pinned with
// --allow-dirty on a tree that already gated. NB: the sentence itself spells the flag WITHOUT its leading
// dashes, because this text lands inside an XML comment and G4 forbids a literal double-hyphen there (the
// same reason kQdBaseHeadRemoved says "re-pin with quality-baseline"). The attribute changes what a GREEN exit means, so its sentence
// has to say so in those words: without it a reader takes gating="0" for "clean", which is precisely the
// sentence the silent absorb used to manufacture.
inline constexpr const char* kQdBaselineAbsorbedLegend =
    "baseline_absorbed=\"N\" means that sidecar was pinned with the allow-dirty flag on a tree that ALREADY held N "
    "gating finding(s) against HEAD, and those N are inside the floor: a green exit beside this attribute "
    "reads \"clean since the pin\", never \"clean\". Re-pin on a committed tree to clear it. ";
inline constexpr const char* kQdBaseRefPair =
    "baseline=\"ref-pair\" means neither a sidecar nor the working tree: the verb was given a RANGE, so it "
    "compared two COMMITTED trees and no sidecar was read, written or deleted. base_ref= and target_ref= "
    "are the two RESOLVED shas, at full length because a wave number gets quoted into handoffs, and they "
    "are the anchor, so at= is omitted. churn= is reported unavailable there, which is the honest statement "
    "that one kind, short-horizon-churn, cannot be measured at all in that form: it needs git "
    "history at the tree being judged, and both trees are materialized OUT of the repo into temp dirs. Its "
    "silence in such a report is not evidence that nothing churned. ";
// #1064 — the A.. form: the working tree against a named commit.
inline constexpr const char* kQdBaseWorktreeRange =
    "baseline=\"worktree-range\" means the verb was given A.. (a range with no right side): the WORKING TREE, uncommitted edits "
    "included, was compared against commit A, whose full sha is worktree_base=. No sidecar was read, written or deleted. ";
// D3 QD-STALE-HEADER — emitted ONLY when stale_tree= is on the root (a range answer whose target is not the tree on disk).
inline constexpr const char* kQdStaleTreeLegend =
    "stale_tree=\"1\" means the working tree is NOT target_ref's tree: it has uncommitted edits or untracked files, or HEAD "
    "is another commit. This answer is about target_ref as committed, so a clean result here does not pass the files on "
    "disk; commit and re-run, or run the bare form on the working tree. Never gating. ";
// #228 — emitted only when head_basis= is on the root, i.e. only when the identity basis produced the floor.
// The attribute exists because a zero from a self-comparison and a zero from an archived comparison are
// DIFFERENT CLAIMS, and the honesty rule is that a zero means "none found", never "none exists". Its absence
// on a git-HEAD run is not a silent no: it is the archived HEAD tree, which is what every git-HEAD marker
// meant before this attribute existed.
inline constexpr const char* kQdHeadBasisIdentityLegend =
    "head_basis=\"identity\" means the tracked files already WERE HEAD, so the floor is this tree's own "
    "snapshot: a comparison with itself. Files HEAD does not TRACK are crawled but are not in that floor, so "
    "their symbols read as new. Absent: the archived HEAD tree. ";
// The REFUSAL, named on the answer rather than left to silence — its own constant so the clean form, which is
// the posture this verb is most often called in, never pays for a sentence about a state it is not in.
inline constexpr const char* kQdHeadBasisArchivedLegend =
    "head_basis=\"archived-index-hidden\" means the tracked files match HEAD by git's own diff, but a tracked "
    "path carries skip-worktree or assume-unchanged, which git is SPECIFIED not to read: the tree could differ "
    "from HEAD in a way nothing can see, so the faster self-comparison was refused and the archived HEAD tree "
    "was used. That tree is not sparse-aware, so on a sparse checkout an excluded caller can read as vanished "
    "and gate; clear the bit, or read such a row as a population difference rather than a change. ";

// at= is absent in the ref-pair form, so its sentence is too.
inline constexpr const char* kQdAtLegend =
    "at= is the git commit (plus a dirty marker when the working tree differs) this list was computed at. ";

// Emitted only when the identity re-filing actually ran, i.e. when the run carries its renames= family.
inline constexpr const char* kQdIdentityLegend =
    "IDENTITY across a rename or a move: a finding is keyed path::scope::name, which a rename would "
    "destroy, so the baseline and the .ripwire_quality_acks ledger are both re-filed into the CURRENT "
    "tree's identity before either is read, by two EXACT mechanisms — git's own rename record, and equality "
    "of a whitespace-and-name-scrubbed body hash — never a similarity heuristic. renames= is how many "
    "rename pairs were read (with no ledger, only the uncommitted renames or the A..B range, and the family "
    "appears only when one was read), rename_window_commits= how deep the commit window went, acked_by_rename= and "
    "acked_by_content= how many of the acked= suppressions each mechanism is responsible for. Three appear "
    "ONLY when true, so an absent one is not a silent no: renames_window_truncated= (history is deeper than "
    "the window), renames_truncated= (the pair cap was hit), renames_ambiguous= (an ancestor two current "
    "symbols both claim — refused rather than guessed). ORIGIN reads the re-filed baseline too, so a "
    "regression carried in with a rename is judged preexisting-worse and GATES instead of slipping through "
    "as new-symbol. FLOORS, stated because silence here would read as a guarantee: the two clone kinds key "
    "on a member-SET hash and are NOT re-filed, so a clone ack still dies on a rename (a clone group itself is "
    "held across a file rename git recorded); ORIGIN follows the "
    "rename record and an unchanged body (whitespace and its own name aside): a function keeps its identity "
    "across a rename or move git recorded no rename for when its body did not change; one whose body also "
    "changed reads as new-symbol, or as moved (never gating) when it is over a bar and nearly unchanged. ";

// How the two mechanisms decide, in full — printed only when an ack was actually SUPPRESSED by one of
// them (acked= is non-zero), which is the only state in which a reader has a suppression to audit. The
// determinism properties are the audit: an identity claim nobody can re-derive is not a disclosure.
inline constexpr const char* kQdIdentityMechLegend =
    "The two mechanisms in full, because a suppression is a claim about identity: git's rename record is "
    "read with rename detection and the similarity threshold PINNED in the command, never inherited from "
    "the repo config, over a fixed COMMIT window rather than a wall-clock one, so the answer is the same "
    "everywhere; the content match is equality of a body hash scrubbed of whitespace and of the symbol's "
    "own name, for a move git recorded no rename for. A body that CHANGED is a different finding and is "
    "matched by neither. ";

// Emitted only when the scheme re-keying actually moved or refused a row — i.e. when acks_rekeyed_by_scheme=
// or scheme_ambiguous= is on the root. Both are git-INDEPENDENT, so this is not folded into the paragraph
// above: it survives a run where git could not be read at all.
inline constexpr const char* kQdSchemeLegend =
    "A THIRD re-filing, git-independent: on 2026-08-25 the per-symbol quality key stopped being a "
    "canonical-id hash (which degraded to a BARE NAME for a scope-less symbol, folding every same-named one "
    "in the tree into a single identity) and became the path-qualified key the churn kind has used since "
    "the churn-keying round. Ack rows written under the old rule replay forward into the new one, both "
    "being pure functions of the same path, scope and name — no git, no similarity threshold. "
    "acks_rekeyed_by_scheme= counts the rows that replay moved, and is absent once a ledger has been "
    "written back under the new rule, which is the normal steady state rather than a failure. "
    "scheme_ambiguous= counts rows it REFUSED to move: the old key of a name that folded across N files "
    "maps to N new keys, so which symbol the ack was written for is unknowable from the ledger; those rows "
    "keep their old key and surface under stale= rather than being fanned out to all N or guessed. "
    "The same replay re-files a defect-shape ack written under a RETIRED facet WIDTH: a site value's low bits "
    "carried the facet in two bits (v0.6.10 and earlier), in three from the unchecked-status facet, and in "
    "four since the borrowed-verdict facet. The row's sites are re-hashed under every retired width, oldest "
    "first, and an ack at any of those keys moves to the current one, counted in acks_rekeyed_by_scheme= too. ";

// The sa ROW dictionary — emitted only when there are sa rows. The stale= axis itself is defined in the
// core paragraph, because the counter is on the root of every report whether or not any row follows it.
inline constexpr const char* kQdStaleLegend =
    "Each sa row carries key= (the ack identity as stored) and why=, which is target-gone (the key names no "
    "symbol or group any more) or finding-gone (the target survived, this kind just does not fire on it). "
    "sym= and p=path:line name WHICH ack it is, and are present exactly when the key still names a live "
    "symbol: on every finding-gone row, on none of the target-gone rows (there is nothing left to name), "
    "and on neither clone kind — a clone key hashes a member SET that no single symbol carries, so those "
    "rows are unnameable by construction rather than guessed at. "
    "Hygiene disclosure only — the ledger file is never auto-edited. ";

// Emitted only when the document actually has finding rows (in scope or disclosed out of scope).
inline constexpr const char* kQdRowLegend =
    "ROWS: sym= is the canonical id the finding regressed on; was= and now= carry the before/after value for "
    "the numeric kinds; p=\"path:line\" is the locator (root-relative; the first-sorting member for the "
    "clone kinds; omitted, never faked, when none resolves). churn= and surface= are per-kind "
    "classification facets (short-horizon-churn's self/ambient split; api-surface's new-symbol/"
    "contract-change tier). churn= facets never gate alone: the kind gates only on 2+ COMMITTED in-window "
    "rewrites of the edited lines. "
    "Every row the header's gating= counter counts also carries a gating attribute "
    "set to 1 — marked positively, never by the ABSENCE of sev or origin. ";

// Emitted only when a defect-shape row is in the document: the facets defect= names, which one gates and
// why, what a file-anchored row's sym= is, and what the kind does NOT check (so no row is not a verdict there).
inline constexpr const char* kQdDefectShapeLegend =
    "defect-shape rows name a known defect SHAPE this change added, in defect=: format-arity (a literal "
    "std::format/print/format_to, fmt::, rw::emitTo/formatTo or Python \"literal\".format format whose "
    "fields do not match its arguments), utf8-cut (C++ display text cut at a byte cap and given an ellipsis "
    "with no UTF-8 boundary back-off in the function), dedup-first (C++ std::unique keeping the first of a "
    "run over a type with a severity field that neither the predicate nor the sort before it reads) and "
    "vacuous-assert (a Bash test script's assertion that PASSES on an empty text - an absence grep, [ -z ], a "
    "cmp/diff/= of two texts - read off a run whose failure nothing checks: a capture, a pipe without pipefail, a "
    "file it redirected into, a wrapper whose status is dropped; also a FAIL reporter called inside $( ), whose "
    "flag dies with the subshell, an rc=$? no test reads, and a `| head || fallback` that reads head's status), "
    "so a crash reads as PASS. A site is new only when its normalized text occurs more often than "
    "at the baseline (repo-wide, per shape), so a moved or renamed one is not; was= and now= count the shape's sites "
    "in the anchor, the innermost definition or, for top-level code, the file (then sym= is the path). "
    "format-arity gates on any origin: a placeholder/argument mismatch is a defect, not debt; npos-wrap and unsigned-wrap "
    "gate in a changed function. utf8-cut, "
    "dedup-first and vacuous-assert are always sev=\"minor\": report-only by facet, not by size. Python "
    "percent-formatting and f-strings are not checked, nor the C printf family (printf, fprintf, snprintf), nor a format held in a named constant, a macro or a "
    "runtime wrapper, a pack expansion, an argument that may be a macro (a name the file #defines, a function-like "
    "macro the tree defines, or an ALL_CAPS name called; an object-like macro defined only in another file is not "
    "seen), a call with a preprocessor directive inside it or under a literal #if 0 (#if false, #if (0), #if 0 && X "
    "and the #else of #if 1 read as live), an escape that "
    "spells a brace, an unqualified format() call, a named dedup predicate, a utf8 cut in a function that "
    "backs off a continuation byte anywhere, or a vacuous-assert comparison of counts (a failed run counts 0 rows), "
    "a text read off stderr, or a sentinel a helper prints on failure: no row there is no verdict. ";

// Emitted only when a defect-shape unchecked-status row is in the document (beside kQdDefectShapeLegend): the shape, what
// its p= and call= name, the fix, and the floors.
inline constexpr const char* kQdUncheckedStatusLegend =
    "unchecked-status: a call whose return is an I/O or child status, dropped, so a failure reads as success - C/C++ "
    "pclose, rename, write, system or fflush, an fclose of a stream or a close of a descriptor the function wrote, or a waitpid "
    "that drops the child's status too, made as a whole statement; Python subprocess.run with no check=, subprocess.call or "
    "os.system as a whole statement or bound to a name no later line reads, or subprocess.run( ... ).stdout. p= is the first new "
    "site's line and call= the call. Fix: check the status (check=True), or cast to (void) / bind to _ with a reason. Not "
    "checked: a call inside a macro or helper argument, a stream written through another spelling, Go's _ = f() and Rust's "
    "let _ = f(): no row there is no verdict. ";

// Emitted only when a defect-shape unhandled-arm row is in the document (beside kQdDefectShapeLegend): the shape, what
// its p= and why= name, the fix, and the floors.
inline constexpr const char* kQdUnhandledArmLegend =
    "unhandled-arm: a classifier over a closed set that gives a value it does not name no outcome - a C/C++ switch with no "
    "default: over an in-tree enum that decides a value (an arm returns one, or every arm assigns one name) and leaves "
    "an enumerator out (count sentinels and aliases are owed no arm); a shell case with no *) arm that ends its function with "
    "every arm a return/echo/printf, or whose arms each set one name read after esac; a Python if/elif chain or match that "
    "ends a value-returning function with no else, so an unmatched value returns None (an Enum this file defines is checked "
    "for coverage). p= is the first new site's line and why= what is left without an outcome. Fix: add the arm, or a "
    "default/else/*) that states the decision. Not checked: an enum defined outside the indexed tree or under #if, a switch "
    "over an int, a comment in the switch that states the omission, a Python enum from another module, a chain of range "
    "tests (score >= 90 ... elif score >= 80: only equality against a closed set is read), TypeScript (no never-check "
    "reading) and Rust (the compiler checks match): no row there is no verdict. ";

// Emitted only when a defect-shape zero-evidence row is in the document (beside kQdDefectShapeLegend): the shape, its
// twin rule, and the floors.
inline constexpr const char* kQdZeroEvidenceLegend =
    "zero-evidence: a Bash test script's arm that PASSES when every run it reads exits 0 and prints nothing - an "
    "absence grep, a cmp/diff/= of two answers (a determinism or warm==cold arm) - and that no TWIN can catch: no other "
    "arm that reads the same run, the file its stdout or stderr went to, or a variable captured from them can go red "
    "on that empty answer. A checked exit status does not help: exit 0 with an empty answer passes it. Not a row: an arm "
    "whose claim IS emptiness ([ -z ], [ ! -s ] and no text compared), a statement a vacuous-assert shape already names. "
    "Fix: add the positive twin - assert the answer holds the row or root the absence is judged in. Not checked: a twin "
    "reached only through a helper's parameterized path ($TMP/$1.out), a verdict echoed by a helper (say $(hasnt ...)), and a "
    "file two runs write in turn (a twin on the first write counts for the second): no row there is no verdict. One line, "
    "one row: when the arm also chains `&& ok ... || no ...`, this row stands for the line and no borrowed-verdict row is added. ";

// Emitted only when a defect-shape status-unread row is in the document (beside kQdDefectShapeLegend): the shape, what it
// shares with vacuous-assert, the fix, and the floors.
inline constexpr const char* kQdStatusUnreadLegend =
    "status-unread: a Bash test script that captures a command under test, x=$( cmd ), reads that command's exit status nowhere "
    "(no rc=$? that is tested, no ||, no if around it, no set -e), and then judges $x with an arm that NEEDS text: a grep -q "
    "without -v, a [ \"$x\" = LITERAL ], a case whose passing arm is a specific pattern. A run that prints the expected line and "
    "then crashes passes that arm: the test reports a binary that died as one that worked. It is vacuous-assert's other half: "
    "a crash that prints nothing passes an ABSENCE arm, a crash that prints the line passes a PRESENCE arm, and both come "
    "from the same dropped status. The status verdict is the exit-status matcher's (the one gateexitcheck holds equal to "
    "test/lib/exitstatus.py). Fix: read it, `x=$( cmd ) || exit 1` or `rc=$?` and a test of rc before the judgment. "
    "Report-only: the row is a question, since a run meant to fail may be judged on its message alone. Not a row: a "
    "capture whose status is read, a negative arm (grep -qv, [ -z ], a case whose only passing arm is *) or one for \"\"), a bare [ -n ] "
    "or [ -s ] (the premise zero-evidence asks for), a command the exit-status matcher does not call under test (jq, a python3 "
    "script, ls), an arm that also reads a run whose status IS read, an rc=$? taken and never compared (the unread-rc shape owns "
    "that statement), a statement a vacuous-assert or zero-evidence row already names (one line, one row), a run read inline "
    "(\"$( cmd )\" in the test), a pipe straight into the arm, and a [[ ]] test: no row there is no verdict. The run may instead "
    "write a FILE the arm reads, `cmd >\"$out\"` then `grep -q X \"$out\"` or `cmp \"$out\" GOLDEN` (also through a function whose "
    "writer takes the file as an argument): the same status rule, and a `>>` append is not read. ";

// Emitted only when a super-linear row is in the document (the fifteenth kind, report-only in stage 1): what multiplies,
// the order alphabet, call=, and what stage 1 does not read. docs/SUPERLINEAR_IDIOMS.md holds the per-language idioms.
inline constexpr const char* kQdSuperLinearLegend =
    "super-linear (report-only, never gates): work inside a loop that grows faster than linearly in a container the code "
    "can grow - a scan (find, count, erase, contains, an insert at the front, a copy or a substring of the whole) or an inner "
    "loop, repeated on each trip of an enclosing loop over the same or a growing container. The order is N^k: k is the "
    "operation's own cost plus each enclosing loop whose trip does not hand it a fresh piece; one sort (N log N) is never a "
    "row. why= is the order token (N^2, N^2 log N, N^3, N^3 log N, N^4+), the containers outer to inner (\"grows in the "
    "loop\" when the loop appends to it), then what repeats; call= the repeated operation (loop: an inner loop, or the "
    "callback algorithm it names). A row names a shape, not a measured cost: a container that stays small keeps it cheap. "
    "Fix: hoist the invariant work out of the loop, index the container once before it (a hash set or map), or walk the "
    "smaller side; or ack the row with why the input stays small. Stage 1 reads one function's own loops in C and C++: a "
    "loop in a caller, a callee's own cost, and a site whose every container is a parameter (its size is the caller's) "
    "are not rows. ";

// Emitted only when a defect-shape silent-cap row is in the document (beside kQdDefectShapeLegend): the stop shapes, what
// counts as a trace, and the floors. The measured precision is stated: 12 of 17 rows on this project's own tree are real
// (docs/EVALS.md, SILENT-CAP-2), so the row is a question to answer, not a verdict.
inline constexpr const char* kQdSilentCapLegend =
    "silent-cap: a C++ loop or walk that STOPS at a constant limit and leaves no trace. The site: a counter the function "
    "grows (++n, n + 1 passed on, C.size() of a list it appends to) against a constant or a fixed array's size, as a loop "
    "condition beside another one (more && n < kMax), a bare stop (if n >= kMax: break / continue / return), a keep with no "
    "else (if n < kMax: append), or X.substr( a, kMax ). Silent: the limit is named nowhere else in the function or in "
    "another function of the tree outside such a stop, no static_assert names it, nothing counts or flags beside the stop, "
    "the counter and the walked list's size are not read after it, and a returned value is one the function returns "
    "elsewhere too. Also not a row: a loop that appends nothing and calls nothing, a list that grows again after the "
    "loop, a keep whose caller counts beside the call, a name with total in it beside the list. why= names the limit. Fix: record the stop where a reader sees it (a capped / floor attribute, a "
    "DISCLOSE), or say why it cannot change an answer and ack the row. About six rows in ten are real on the measured trees; "
    "the others are work bounds that cut no answer and stops disclosed in a way this check does not read. Not checked: a "
    "number as the limit (a runaway guard), a limit that is a parameter or a member (the caller's requested size), a "
    "search that leaves on a find, a size filter on one input (if x.size() > kMax: skip), a std::min clamp, a fixed "
    "format buffer, a flag the stop sets that no reader emits, C and the other languages: no row there is no verdict. ";

// Emitted only when a defect-shape count-drift row is in the document (beside kQdDefectShapeLegend): the two checks and
// the floors.
inline constexpr const char* kQdCountDriftLegend =
    "count-drift: a count word that introduces a list of names (\"the six facets: a, b, ...\", \"three verbs (a, b, c)\") in "
    "Markdown or a C/C++ string literal, and the count is wrong: the list holds another number of names, or every name is "
    "in one of the tree's string-literal name arrays (a kind table, a facet table) and that array holds another number - "
    "why= says which, and names the members the list leaves out. Fix: correct the count or the list (a new member of the "
    "array is usually what the text missed). Not checked: a count with no list after it, a list of prose or of glosses "
    "that list (memguardcheck (B6b, B21)), a set held in an enum, a switch or a struct rather than a string array, a "
    "Markdown file's own tables, and in an ingest_scope=\"changed-files\" answer an array in an unchanged file: no row "
    "there is no verdict. ";

// Emitted only when a defect-shape borrowed-verdict row is in the document (beside kQdDefectShapeLegend): the shape, where
// its definition lives, and why the wrapped spelling is not one.
inline constexpr const char* kQdBorrowedVerdictLegend =
    "borrowed-verdict: a Bash test script that reports a verdict through `cmd && ok \"...\" || no \"...\"` on ONE physical "
    "line. `||` binds to the whole `&&` chain, so the FAIL reporter fires when the PASS reporter ITSELF returns non-zero: a "
    "failed write of the PASS line (a closed stdout, a full disk) runs the FAIL reporter for an arm that PASSED, in that "
    "arm's own words. Fix: give the PASS reporter a contract it cannot break (`...; return 0`, so the `||` can only read "
    "the condition), or split the two reports so that neither one's status reaches the other: an if/else, or a "
    "`|| { no \"...\"; return 1; }` whose FAIL arm ends the arm before the `ok \"...\"` on the next statement (a bare "
    "`|| no \"...\"` falls through and prints both). Report-only: whether a given chain misreports "
    "depends on that reporter's return contract, which this check does not read. Not a row: the same chain spelled across "
    "backslash-continued lines (the identical construct, left alone on purpose), the reverse polarity (`&& no ... || ok "
    "...`, whose FAIL arm runs first), a chain inside a $( ) or a heredoc body, a PASS reporter the script never defines "
    "and does not name like one, a script outside a test path, and a line a zero-evidence or vacuous-assert row already "
    "names (one line, one row: that row is the deeper defect): no row there is no verdict. ";

// Emitted only when a new-clone-of-reused-helper row is in the document: why no duplication row stands beside it.
inline constexpr const char* kQdReusedCloneLegend =
    "new-clone-of-reused-helper is the one row for its clone group: duplication finds the same group, so no duplication "
    "row is printed beside it. sym= is the member list, helper= the reused helper, now= its fan-in (tokens= and at= read as on every "
    "clone row). ";

// Emitted only when a defect-shape npos-wrap row is in the document (beside kQdDefectShapeLegend): the shape, where it gates,
// what clears it, the fix, and the floors.
inline constexpr const char* kQdNposWrapLegend =
    "npos-wrap: C++ `x.find( c ) + K` (find, rfind or a find_*_of; K any addend but a literal 0) with no npos test of that value "
    "earlier in the function. On a miss npos + K wraps to K - 1 (npos + 1 is 0, the start of the text): a Release build silently "
    "reads it as a position, and -fsanitize=integer "
    "traps it. GATES in a changed function (one the change added or edited); in a function it did not edit the row is "
    "sev=\"minor\". p= is the first new site's line. Cleared by any earlier test the scan "
    "can read: the same call, or a name bound to it, compared with npos (a ?: arm, an if, an early return, a loop condition); "
    "a find on the same receiver whose literal holds this needle, compared with npos (find( \"::\" ) proves rfind( ':' ); a find "
    "that has a start position is cleared only by one with the same start, token for token, searching the same way: not by "
    "one with no start, another start, or the other direction, rfind for find); or a "
    "starts_with / ends_with / contains on it with such a literal. Fix: branch on npos (`p == npos ? whole : s.substr( p + 1 )`), "
    "or ack the row naming the invariant that makes the byte present. Not checked: a guard after the site, a helper or "
    "invariant that proves the byte, a value parenthesized before the +, `K + x.find( c )`: no row there is no verdict. ";

// Emitted only when a defect-shape npos-stored row is in the document (beside kQdDefectShapeLegend): the shape and why it is
// report-only.
inline constexpr const char* kQdNposStoredLegend =
    "npos-stored: C++ `p = x.find( c ); ... p + K` where nothing compares p (==, !=, <, >, a std::min / std::max clamp) "
    "earlier in the function and no presence test clears the find. p= is the first new use's line. Report-only: whether a "
    "test the scan sees dominates the use is not proven, so it is debt to read; npos-wrap is the gating inline form. ";

// Emitted only when a defect-shape unsigned-wrap row is in the document (beside kQdDefectShapeLegend): the shape, where it
// gates, the fix, and the floors.
inline constexpr const char* kQdUnsignedWrapLegend =
    "unsigned-wrap: a C++ counter n post-decremented inside its own test against zero (the `> 0` and `== 0` forms) where the "
    "nearest declaration of n in scope earlier in the function (its parameters included) is unsigned (size_t, size_type, "
    "unsigned, a uintN_t) and nothing rules a zero n out first: no left operand of && tests n nonzero, and no earlier "
    "`if( n == 0 )` / `if( !n )` in the same or an enclosing block leaves on zero (return, continue, break, throw, co_return) "
    "with n unwritten and unaliased (no &n or std::addressof, no reference or std::ref to it, no [&] lambda) and the "
    "decrement running once past it (not in a loop, lambda or local class opened after it, no case label, #if arm or "
    "structured binding of n between, no goto in the function). The final test still decrements, so a counter at 0 "
    "wraps to its type's maximum: a Release build is silent, and -fsanitize=integer traps it. GATES in a changed function, like "
    "npos-wrap. p= is the first new site's line. Fix: count a 1-based cursor down (test c > 0, then pre-decrement c; index "
    "c - 1), or ack the row. Not checked: a member, global or auto counter, a post-decrement alone or tested with != 0, a "
    "pre-decrement, `size() - 1`, n passed by reference to a call between the guard and the decrement (std::swap, >>), a "
    "preprocessor directive that does not begin its line (`/* c */ #ifdef`): no row there is no verdict. ";

// Emitted only when a placeholder row is in the document: why no placeholder row gates, whatever its origin.
inline constexpr const char* kQdPlaceholderLegend =
    "placeholder never gates: the finding is the stub or TODO the change added, never something that existed getting "
    "worse. origin= is the symbol's own; on one that existed at the baseline it is sev=\"minor\". ";

// Emitted only when a placeholder row carries facet="debug-leftover": what the facet counts.
inline constexpr const char* kQdDebugLeftoverLegend =
    "placeholder facet=\"debug-leftover\": the row's growth includes a native debug print the change added as a code line "
    "(print, console.log, fmt.Println, dbg!, System.out.println, NSLog, p/pp/puts...), counted outside tests, vendored code, "
    "CLI/script/tool paths and functions named for output; was= and now= count stubs, TODOs and prints together. ";
// Emitted only when a perf-shape row is in the document: what the row is (a hint), its one rule today, and its floors.
inline constexpr const char* kQdPerfShapeLegend =
    "perf-shape is a hint and never gates: the change added a shape that costs later, inside a symbol it wrote; rule= names "
    "the shape. rule=\"deprecated-call\": the symbol now calls more in-repo names whose definitions are marked deprecated "
    "(an attribute, annotation, decorator or doc tag on the definition; Python also a DeprecationWarning warn at the body's "
    "own indent) than at the baseline; was/now count distinct names and why= lists the ones called now. Matched by name: a "
    "name with an unmarked definition too is skipped, and a marker on a prototype with no indexed body is not seen, so no "
    "row is not no call. origin= is the symbol's own; on one that existed at the baseline it is sev=\"minor\". ";

// Emitted only when an error-masking row is sev="minor" — the one way that kind is ever minor, so the
// sentence explains a state the reader is looking at and costs nothing on any other report.
inline constexpr const char* kQdMaskReportOnlyLegend =
    "An error-masking row is sev=\"minor\" when every construct it added is a widened shape that does not "
    "gate in that language yet: log-only (a broad handler whose body only logs and never names the error) "
    "or rethrow-only (the sole handler re-throws the error unchanged), or failure-default (below). ";

// Emitted only when an error-masking row carries facet="failure-default".
inline constexpr const char* kQdFailureDefaultLegend =
    "facet=\"failure-default\" on an error-masking row: the change added a read, parse or spawn failure returned as an empty "
    "success, in a function whose declared result cannot say it failed (a TypeScript catch or .catch returning [], null, {}, "
    "false, 0 or '' around JSON.parse, an fs read, exec/spawn or fetch; a C++ value_or( empty ) on a file read). Report-only in "
    "every language: a caller reads the failure as \"none\". A comment on the handler or the value_or line, a log call, or an "
    "if that tests the read first refuses it. ";

// QD-TANGLE — emitted only when a tangle row is in the document.
inline constexpr const char* kQdTangleLegend =
    "a tangle row GATES when the function is new, crossed the bar or its score grew while over it (not a moved body, not test "
    "code); a row an input rose on while the score did not grow is sev=\"minor\". was= and now= are the score S = T x log2(loc/50), "
    "T = nesting levels past 3 + deep%/5 + steering locals per 100 lines (deep%: the share of lines inside regions at nesting 4+, "
    "short arms of a flat switch or else-if chain of 4+ arms left out); bar= 6. Length only AMPLIFIES: a function of 50 lines or "
    "fewer, a long flat body and an orchestrator of named steps all score 0. A row means the change made it so: the function is "
    "new, crossed the bar, its score grew against the baseline while over the bar (the ratchet: a tenth counts), or an input rose "
    "(nesting +1, deep lines +5, a new steering local); why= names the inputs that changed, fix= the "
    "shape the rise calls for with its lines, locals= the steering locals: a primitive local written again after its "
    "declaration and read by a branch condition 10 or more statements after that write. "
    "In Swift, Kotlin, Dart, PHP, Ruby, Bash, GDScript, Elixir, Clojure, Lua and Zig a tangle row that would gate is sev=\"minor\" "
    "instead and never exits 2 (why= ends \"minor: tangle does not gate for lang=... yet\"): there a flat switch or else-if "
    "dispatch and independent top-level loops can still rate over the bar. ";

// D4 — present when the ratchet read its reference point (ratchet_ref= on the root). A ratchet= facet needs that read, so this one
// sentence defines both.
inline constexpr const char* kQdRatchetLegend =
    "ratchet_ref= is the reference point the tangle rows' history read, the last tag reachable from HEAD: each tangle row on a function "
    "that existed at the baseline is compared with its BEST since that tag (the lowest of each input and of the score over every first-parent "
    "version since it, or since the function's creation); ratchet_judged= counts those that had history, ratchet_unread= versions "
    "that could not be measured, ratchet_cut=\"1\" that only the 512 newest versions were read. ratchet=\"TAG\" on a tangle row: "
    "the score is above its best since TAG and an input rose over its minimum by the rise rule, so a function that crept up across "
    "changes says so; why= then adds \"best since TAG: ...\". A facet only: it makes no row and changes no severity. ";

// QD-CREDIT-ROW — present when the document carries an <improved> section.
inline constexpr const char* kQdImprovedLegend =
    "improved lists what this change made BETTER; it is never a row, never counted in regressions= and never gating. Each i is a "
    "function over its kind's bar at the baseline (complexity 15, verbosity 60, nesting 4, params 5, tangle 6) that is lower now by "
    "at least the kind's minor delta (tangle: an input fell by its rise step and none rose); kind= sym= was= now= p= read as on a row, n= is the "
    "count and more= the entries past the first 20 (in path and line order). ";

// Q3 ASSERTION-STRENGTH LADDER — emitted only when the <asserts> section is in the document.
inline constexpr const char* kQdAssertsLegend =
    "asserts grades the new test functions, and the existing ones this change rewrote, by their strongest assertion. It is never a row, "
    "never counted in regressions= and never gating: no link between a grade and a test's power to catch a fault is established. strong= "
    "a value is compared (assertEqual, assert_eq, testify Equal, assert a == b, if got != want then t.Errorf); weak= truthiness or presence "
    "only (assertTrue, assertIsNotNone, NotNil, assert x, is None, len(x) > 0, err != nil); mock_only= only a mock's calls are checked "
    "(assert_called_with, verify, AssertExpectations); trivial= both sides are literals; none= no assertion the framework table knows. "
    "judged= counts the tests graded, each grade its share of them; base_below= is the share below strong of base_n= untouched tests (at "
    "most 256, in key order; a dash when none). Each ta is a judged test below strong: p= n= grade=, via= the assertion that set the grade, "
    "changed=1 an existing test (else a new one); more= the rows past the first 20. A test is a function or method in a test file or "
    "scope named test or Test, or with a test attribute above it; JS and TS it() blocks are anonymous and not graded, and Bash test "
    "scripts carry vacuous-assert instead. ";

// Q4 NEAR-NAMESAKE — emitted only when the <namesakes> section is in the document.
inline constexpr const char* kQdNamesakesLegend =
    "namesakes lists NEW functions named after an existing function in a file this change added no function to. It is never a row, never "
    "counted in regressions= and never gating: a name match is report-only until a per-language ledger of judged matches exists. Each nn "
    "is one new function, p= n=, and its closest existing namesake, of= of_p=: name-subtoken Jaccard sim= of 0.5 or more at the same "
    "parameter count arity=; callee_sim= is the Jaccard of the two callee sets (high: a second implementation of one role; 0: likely a "
    "homonym). chance= is the share of existing functions of the same language and size band (log2 of lines) that have such a namesake in "
    "another file, measured on chance_n= of them (at most 256, in key order; chance= is absent when chance_n=0: no sample, the rate "
    "unknown); expected= sums chance= over the banded= new functions whose band "
    "had a sample, so n= well above expected= is more name reuse than size alone predicts. new_fns= counts the new functions judged (two or "
    "more name subtokens; tests and fixtures excluded), pool= the existing functions compared, more= the rows past the first 20. ";

// QD-MONSTER-GROWTH — emitted only when a monster="1" row is in the document.
inline constexpr const char* kQdMonsterLegend =
    "monster=\"1\" marks a complexity row on a function over 5x the ccx bar (was= 75 or more) that grew by now= minus was= "
    "(10 or more) in this change: major whatever the percentage, since tangle in a giant function is a small share of it "
    "forever. Put the new branch in a helper. ";

// QD-SWAP-1117 — emitted only when a params row carries similar=. The compact dialect's reading is compactlegend.h's
// "similar" row (it is in the session dictionary, --legend-dict).
inline constexpr const char* kQdSimilarArgsLegend =
    "similar=\"N\" on a params row: the function is new or its parameter list grew, and it now holds N (3 or more) adjacent "
    "parameters of one written type with different names, so a call that swaps two of them compiles. similar= never gates "
    "and never changes a row's sev= or the exit status; a row it adds is sev=\"minor\": was= and now= are still parameter "
    "counts, and now= may be under bar=. C and C++ only, read off the signature text: a run of two, unnamed parameters, and bool "
    "and iterator types are not counted, and two spellings of one type are two types. "
    "Pass a small named struct, so the call names each field. ";

// Emitted only when a clone-family row (duplication / new-clone-of-reused-helper) is in the document,
// which is what puts members=, tokens= and idiom= on a first screen. A clean tree has none.
inline constexpr const char* kQdCloneLegend =
    "CLONE ROWS name the whole group: members= its ids (sym= on new-clone-of-reused-helper, whose now= is the helper's fan-in), "
    "tokens= its size in normalized tokens (a near pair's larger member), at= each member's file:line, in members=/sym= order. "
    "idiom= is a RECOGNIZED BODY SHAPE all members spell, "
    "from a closed set of five (threshold-ladder, "
    "switch-name-table, builder-chain, one-statement, call-sequence). idiom= alone changes nothing; a group that ALSO shares no "
    "non-keyword identifier between any two members, sits in pairwise-distinct enclosing contexts, and "
    "stays under 80 normalized tokens is an idiom COLLISION rather than a copy, and is reported minor "
    "instead of gating. Break any one of those and it gates as before, idiom= and all: two bucketing "
    "ladders over the SAME enum are a copy. The shape is read off the body's token stream and not a parse "
    "tree, so a macro-assembled body classifies as whatever its raw tokens spell — the name is printed so "
    "a reader can overrule it. ";

// LAND-809 — printed only when a clone row carries sim= (quality.h cloneRowAttrs prints sim= and cover= together, and neither
// when a body was unreadable). Registered present-only in test/legend_over_target.tsv (qd-clone-sim).
inline constexpr const char* kQdCloneSimLegend =
    "sim= % alike, floored: 100 exact, else 2*LCS/(|a|+|b|) over the whole normalized bodies (the near matcher's ratio, 80-99); "
    "cover= % of a member's own body the copy shares, LCS/|body|, least over members (200 tokens sharing 40 reads 20); both absent if a body was unreadable, changed since the scan, or past 4096 tokens. ";

// NEARCLONE-BLOCK — printed only when a clone row carries block_at= (quality.h cloneBlockLocations).
inline constexpr const char* kQdCloneBlockLegend =
    "block_at= on a duplication row: the two bodies are not alike as wholes but share one contiguous run of 60+ normalized tokens "
    "(8+ lines, 3+ statements; a block pasted inside a bigger function, or one half of a split), at these lines in at= order; "
    "tokens= is the run, sim=/cover= count it as the shared part; it gates only when the run is at least half the smaller body, "
    "else minor. Fix: call one shared helper from both. ";

// #809 — printed only when a row IS a merge of overlapping exact and near groups (quality.h mergeOverlappingCloneRows sets
// Regression::cloneMerged), so an answer without one keeps its legend bytes.
inline constexpr const char* kQdCloneMergedLegend =
    "Overlapping gating exact/near groups merge into one row: members=/sym= the union, tokens= the largest component's, "
    "sim=/cover= the least, idiom= the representative's; two near pairs never merge, so a member can sit in two rows. ";

// QD-IDIOM-ELEMTYPE — printed only when a clone row carries why= (cloneidiom.h's operand path demoted it).
inline constexpr const char* kQdOperandLegend =
    "why= on a clone row: its members operate on DIFFERENT DATA, so the shared shape is reported minor: no literal in common "
    "(0 and 1 left out), or the same number of concrete parameters with a different type at some position; under 80 tokens, "
    "in distinct contexts. A type alias reads as a different type. ";

// QD-PRECISION (WRAPPER-FAMILY) — printed only when a clone row's why= is the forwarder family's (cloneidiom.h kCloneForwarderWhy).
inline constexpr const char* kQdForwarderLegend =
    "why=\"thin forwarders, different targets\" on a clone row: every member carries a decorator, annotation, attribute or "
    "registration macro, and its body is one or two statements that only pass arguments on to functions this repository defines; "
    "no member calls only what another calls, so the shared text is the signature and the plumbing, not the work; reported minor. ";

// QD-SHRINK-PAIR — printed only when a clone row's why= says it crossed the bar because a member shrank (quality.h demoteShrinkOnlyClones).
inline constexpr const char* kQdShrinkLegend =
    "why=\"... crossed the bar because X shrank N->M tok\" on a clone row: every member existed at the base, a member's body lost "
    "tokens (none was cut to under half) and no pair's shared LCS grew, so the similarity rose by removal, not by copying; reported minor. ";

// QD-REPEATED-DECISION — printed only when a complexity or tangle row's fix= names a repeated decision (repeateddecision.h).
inline constexpr const char* kQdRepeatedDecisionLegend =
    "fix= \"name the decision once\" / \"name the loop once\" on a complexity or tangle row: the function tests one condition (6+ "
    "tokens, verbatim) twice, or repeats a loop body, at the lines named; deciding it once is the cheapest fix. Report-only. ";

// The one-statement / call-sequence half of the clone paragraph, printed only when a row carries one of those two
// idioms: their narrowed shared-identifier test is the one rule a reader of THAT row needs, and a ladder-only
// document should not pay for it (the same G4 rule as every conditional section here).
inline constexpr const char* kQdOneStatementLegend =
    "one-statement is a body of one return statement (leading EXPECTS/ASSUME/DASSERT/VALIDATE asserts aside); "
    "call-sequence is a body of call statements only (no return, declaration, assignment or control flow), where the "
    "callees are the meaning; for both, the shared-identifier test leaves out each member's own parameter names, "
    "every std:: chain and standard container/string words (size, find, npos, first, second and the like), and a "
    "pair identical once its parameters are renamed always gates. ";

// P1 — the SCOPE half of the quality-delta legend, printed ONLY when the report actually contains a
// scope partition or a foreign-ack row. That is a G4 (token density) decision, not a hedge: the
// paragraph defines scope=, the out-of-scope element and foreign-acks=, and on an unscoped run none
// of the three is in the document — charging every quality-delta call ~500 tokens to define
// attributes it did not emit is exactly the padding this legend exists to avoid. A reader can never
// meet one of those names undefined, because the names and this paragraph appear together or not at
// all. It lives out here rather than inline so runQualityDelta measures as the code it is.
// G4 again: no flag name spelled with the double dash anywhere inside an XML comment, so this says
// "the scope flag" throughout.
inline constexpr const char* kScopeLegend =
                        "SCOPE, present only when the scope flag was given, and it NARROWS WHAT THIS REPORT "
                        "CLAIMS: scope= is the pattern list it was given, verbatim. Every counter above "
                        "(regressions=, minor=, acked=, preexisting-worse=, new-symbol=, gating=) is then over "
                        "the IN-SCOPE findings alone, and the exit code follows gating= as always. The rest are "
                        "not dropped: scoped-out= counts the findings filed to somebody else, and every one of "
                        "them is printed inside an out-of-scope element carrying n= (the same count), would-gate= "
                        "and note= (the do-not-ack banner). scoped-out-gating= repeats would-gate= on the root "
                        "because it is the number a reader must not miss: it is how many disclosed rows WOULD "
                        "have fired the exit code, so exit 0 under a scope means \"nothing of YOURS is broken\", "
                        "never \"the tree is clean\". Rows inside that element carry the identical attributes to "
                        "the ones above it and never carry the gating attribute, since they are not what this "
                        "exit code fires on. HOW A FINDING IS FILED: by its p= path, matched root-relative "
                        "against the patterns; a clone kind is in scope when ANY member matches, not just the "
                        "first-sorting one; and a finding with no locator at all is filed OUT of scope, because "
                        "under a scope \"we cannot say where this is\" honestly reads as not provably yours. ";

// foreign-acks= is itself "present only when non-zero", so its paragraph follows the same rule the
// attribute does. Split out of kScopeLegend on 2026-09-02: a scoped run with no foreign ack was paying
// ~590 B to define an attribute, a why= value and a by= token none of which were in its document.
inline constexpr const char* kForeignAcksLegend =
                        "foreign-acks= is a SEPARATE axis, never gating and present only when non-zero: an "
                        "ack row records the scope that wrote it as a by= token, and this counts the acks that "
                        "are suppressing a finding whose path that recorded scope does not cover — a session "
                        "having accepted somebody else's debt. Those rows appear among the sa rows with "
                        "why set to foreign-scope and carry by= (the recorded scope). TWO FLOORS on that number: "
                        "only acks suppressing a finding RIGHT NOW can be checked (one whose finding no longer "
                        "fires has no path to test against), and a row with no by= at all is never counted, "
                        "since absence of provenance is not evidence of foreign provenance. ";

// The section table. One struct rather than seven parameters because every field is a property OF THE
// DOCUMENT being introduced, and a caller that has to remember an argument ORDER is the seam where a
// legend starts describing a run it is not attached to.
struct QualityDeltaLegendParts
{
    std::string_view                              marker;        // baseSel.marker — the ONE spelling table (quality::selectBaseline)
    bool                                          refPair;       // the RANGE form: base_ref=/target_ref= are the anchor, at= is absent
    std::string_view                              identityAttrs; // the exact string spliced into the root open tag
    bool                                          anySaRow;      // sa rows present => key= and the why= taxonomy are on screen
    bool                                          anyAcked;      // acked= is non-zero => there is a suppression to audit
    bool                                          anyRegisterMacro; // register-macro-excluded= is non-zero => the family roster describes a real set
    bool                                          anyRegisterMacroWarning; // F-13: config-warnings= is non-zero
    const std::vector<rw::quality::Regression>&   rows;          // in-scope findings
    const std::vector<rw::quality::Regression>&   disclosedRows; // out-of-scope findings — identical attribute set
    bool                                          scoped;        // a scope partition or a foreign-ack row is in the document
    bool                                          anyForeignAck; // foreign-acks= is on the root, with foreign-scope sa rows under it
    std::size_t                                   baselineAbsorbed; // H11: baseline_absorbed= on the root (0 = attribute absent)
    const char*                                   headBasis;     // #228: head_basis= value on the root (nullptr = attribute absent)
    bool                                          anyDeclinedCallExcluded = false;   // declined-call-excluded= is on the root
    bool                                          anyValueRefExcluded     = false;   // value-ref-excluded= is on the root
    bool                                          staleCollapsed          = false;   // idea #11: stale_by_kind=/stale_next= are on the root
    bool                                          kindsSkipped            = false;   // qd-memory-degrade: kinds_skipped=/skipped_why= are on the root
    bool                                          degraded                = false;   // ... ingest_scope= memory_limit= memory_need= also_skipped= kinds_next=
    bool                                          memoryStopped           = false;   // ... memory_stop= (and memory_pressure= when it was pressure)
    bool                                          memoryPeak              = false;   // ... memory_peak= (any range answer whose peak went over the limit)
    bool                                          memorySkippedShare      = false;   // ... memory_skipped= (skipped_why="selector,memory")
    bool                                          historyUnread           = false;   // hwh-fix4 (N1): unread_history= is on the root
    bool                                          anyRustTestExcluded     = false;   // issue #499: the excluded set holds Rust test functions
    bool                                          staleTree               = false;   // D3 QD-STALE-HEADER: stale_tree= is on the root
    bool                                          ratchetRead             = false;   // D4: ratchet_ref= is on the root
    bool                                          anyImproved             = false;   // QD-CREDIT-ROW: the <improved> section is in the document
    bool                                          anyNamesakes            = false;   // Q4: the <namesakes> section is in the document
    bool                                          anyAsserts              = false;   // Q3: the <asserts> section is in the document
    bool                                          shellCut                = false;   // CR712-SHSTATUS-DEPTH: shell_cut= is on the root
    bool                                          unscannedLangs          = false;   // CHECK-DEFAULTS: unscanned_langs= is on the root
    bool                                          apiUnread               = false;   // API-SURFACE-LANGS: api-unread= is on the root
    bool                                          apiReportOnly           = false;   // API-SURFACE-LANGS: a row is minor by language
    bool                                          couplingRoot            = false;   // QD-COUPLING: a coupling_* attribute is on the root
    bool                                          anyDeps                 = false;   // DEP-DELTA: the <deps> section is in the document
    bool                                          verdict                 = false;   // DONE-VERDICT: the <verdict> row leads the rows
};

// DONE-VERDICT — defined only on an answer that carries the row (a working-tree answer over a changed tree). No double dash
// (it sits inside the legend comment): flags are named by their words.
inline constexpr const char* kQdVerdictLegend =
    "<verdict> is the first row: is this change done? v=\"block\": gating= rows gate (exit 2); first= is the first gating row "
    "(kind p:line). Fix it, or say in your summary why it stays; run quality-delta again only after editing a gating row's "
    "symbol, and a row still gating after that one fix round is reported, not chased. v=\"warn\": nothing gates, but "
    "broken_callers= 1-hop callers of the contract_changes= changed public signatures are flagged incompatible (edit-check's "
    "arity test), or contract_unchecked= changed public signatures were not checked (past the first 8, or no single definition), or tests= test files (registered shell gates included) reach the change, or the answer is partial (exit 6); "
    "next= is the one follow-up (the edit check of the first broken contract, else of the first unchecked one, else the first test's run command). "
    "v=\"pass\": nothing gates, no flagged caller, no test reaches the change as far as the call graph sees (counts are floors): "
    "done. untested= impacted symbols no test reaches (test-gate's u rows), a floor, never a verdict by itself. ";

// qd-memory-degrade — present-only: each rides only with the attributes it defines. No double dash anywhere in them
// (they sit inside the legend comment): a flag is named by its words, never by its spelling.
inline constexpr const char* kQdKindsSkippedLegend =
    "kinds_skipped= names the kinds this answer did NOT run (alphabetical): no row of them is in this document, which is not a "
    "statement that none exists, and regressions=, gating= and every count cover only the kinds that ran; a count only a "
    "skipped kind feeds (register-macro-excluded=) is absent, never 0. skipped_why=\"selector\": the caller chose the kinds "
    "(the kinds selector), and stale acks were judged for the chosen kinds only; skipped_why=\"memory\": see ingest_scope=. ";
inline constexpr const char* kQdMemorySkippedLegend =
    "skipped_why=\"selector,memory\": both; memory_skipped= names memory's share (what kinds_next= runs), the rest the caller left out. ";
inline constexpr const char* kQdDegradedLegend =
    "ingest_scope=\"changed-files\": the two full trees did not fit the memory guard's limit (memory_limit=, the max-memory value "
    "that sets it), so both commits' CHANGED files were ingested alone and the kinds those files decide ran with the same code and "
    "bars as a full answer: their rows are the full answer's rows of those kinds, and the skipped kinds can only ADD rows. "
    "memory_need= is the full answer's projected need, from the base commit's measured peak (a run within that margin of the "
    "limit may be answered this way though it would have fit), or \"unmeasured\" after a stop. also_skipped= names the "
    "whole-answer facts not computed because they read the whole target tree: config-warnings (the .ripwire_config check), "
    "stale-acks (no stale= and no stale sa rows), ack-healing (acks matched by their recorded key only: a row that only a "
    "legacy-scheme re-key or a content-id match would hide in the full answer is shown here, and can gate). kinds_next= is the "
    "call that runs exactly the skipped kinds over the same two commits, at a max-memory just above memory_need= (after a stop: "
    "twice the limit, a guess, since no need was measured); it carries no output flag (rows only). EXIT 2 when a row of a kind that ran gates (final: the skipped kinds "
    "only add rows, though with ack-healing skipped that row may be one an identity-healed ack hides in the full answer); "
    "otherwise EXIT 6, a partial answer with no gating row, never 0 — even when every selected kind ran, since the also_skipped= "
    "facts are still missing. ";
inline constexpr const char* kQdMemoryStopLegend =
    "memory_stop= names the guard's stop that sent this answer to the changed files: crawl (the crawl line, an eighth of the "
    "limit grown) or parse (half the limit) is a soft line, memory_pressure=1 when the OS pressure signal stopped it instead, "
    "hard is the limit itself; a soft stop does not show the full need exceeds the limit. ";
// hwh-fix4 (N1) — present-only, with unread_history= on the root.
inline constexpr const char* kQdHistoryUnreadLegend =
    "unread_history= names git history a gating kind needed and could not read (a partial clone refuses to download, a failed "
    "blame, a git walk cut by its budget): churn-window (the window commit counts were cut, so a file under the bar is not known "
    "to be under it), churn-tree (the window reference tree was not read: no short-horizon-churn row could be judged), "
    "churn-blame (rows with churn=\"unknown\": the edited lines' blame failed, so self/ambient and gating are not known), renames "
    "(the floor is a pinned sidecar and the git rename record was not read: a baseline row under a renamed path reads as a new "
    "symbol, which does not gate). Rows "
    "it would have produced may be missing, so gating= is a floor: EXIT 6 when no row gates, never 0. Full history (a full clone, "
    "or the missing blobs fetched) answers it. ";
inline constexpr const char* kQdMemoryPeakLegend =
    "memory_peak= is this process's peak footprint when it went OVER the memory limit: the answer and its exit code are what "
    "they would be without it (complete, or the changed-files answer ingest_scope= names), but the last stretch of the "
    "comparison ran past the limit the guard holds between phases. ";

// Whether any in-scope or disclosed row satisfies `pred` — the present-only test of a legend sentence.
template <typename Pred>
inline bool qdAnyLegendRow( const QualityDeltaLegendParts& p, Pred pred )
{
    return std::ranges::any_of( p.rows, pred ) || std::ranges::any_of( p.disclosedRows, pred );
}

// The three readings of a clone row's why=: the operand path's (QD-IDIOM-ELEMTYPE), the shrink rule's (QD-SHRINK-PAIR) and the
// forwarder family's (QD-PRECISION). Row order IS the enum's declaration order.
enum class CloneWhyReading : std::uint8_t { Operands, Shrink, Forwarders };
inline constexpr const char* kQdCloneWhyLegends[] = { kQdOperandLegend, kQdShrinkLegend, kQdForwarderLegend };
static_assert( std::size( kQdCloneWhyLegends ) == std::size_t( CloneWhyReading::Forwarders ) + 1, "one legend sentence per CloneWhyReading" );

// Which reading a non-empty clone why= is.
inline CloneWhyReading cloneWhyReadingOf( std::string_view why ) noexcept
{
    return rw::quality::isShrinkOnlyWhy( why ) ? CloneWhyReading::Shrink : why == rw::kCloneForwarderWhy ? CloneWhyReading::Forwarders : CloneWhyReading::Operands;
}

// The sentence for `reading` when a clone row's why= is of that reading, else "" (kept out of emitQualityDeltaLegend's own branches).
inline const char* qdCloneWhyLegendFor( const QualityDeltaLegendParts& p, CloneWhyReading reading )
{
    const bool any = qdAnyLegendRow( p, [ reading ]( const rw::quality::Regression& r )
                                     { return ( r.kind == "duplication" || r.kind == "new-clone-of-reused-helper" ) && !r.why.empty() && cloneWhyReadingOf( r.why ) == reading; } );
    return any ? kQdCloneWhyLegends[ std::size_t( reading ) ] : "";
}

// QD-REPEATED-DECISION's sentence when a row's fix= names a repeated decision or loop, else "".
inline const char* qdRepeatedDecisionLegendFor( const QualityDeltaLegendParts& p )
{
    const bool any = qdAnyLegendRow( p, []( const rw::quality::Regression& r )
                                     { return r.fix.contains( rw::decision::kNameDecisionFix ) || r.fix.contains( rw::decision::kNameLoopFix ); } );
    return any ? kQdRepeatedDecisionLegend : "";
}

// The row dictionary's reading sentences, one per row reading a document can carry: a sentence is emitted only when a row
// (gating or disclosed) carries that reading, and kQdRowReadings' order is the legend's byte order.
using QdRowReadingTest = bool ( * )( const rw::quality::Regression& );
struct QdRowReadingLegend
{
    QdRowReadingTest carries;
    const char*      legend;
};
inline constexpr QdRowReadingLegend kQdRowReadings[] = {
    { []( const rw::quality::Regression& r ) { return r.kind == "error-masking" && r.isMinor; },      kQdMaskReportOnlyLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "error-masking" && !r.facet.empty(); }, kQdFailureDefaultLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "placeholder"; },                       kQdPlaceholderLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "placeholder" && !r.facet.empty(); },   kQdDebugLeftoverLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "perf-shape"; },                        kQdPerfShapeLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "new-clone-of-reused-helper"; },        kQdReusedCloneLegend },
    { []( const rw::quality::Regression& r ) { return !r.blockAt.empty(); },                            kQdCloneBlockLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "defect-shape"; },                      kQdDefectShapeLegend },
    { []( const rw::quality::Regression& r ) { return !r.call.empty() && r.kind != "super-linear"; },  kQdUncheckedStatusLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::UnhandledArm ); }, kQdUnhandledArmLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::ZeroEvidence ); }, kQdZeroEvidenceLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::CountDrift ); }, kQdCountDriftLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::BorrowedVerdict ); }, kQdBorrowedVerdictLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::SilentCap ); }, kQdSilentCapLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::NposWrap ); }, kQdNposWrapLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::NposStored ); }, kQdNposStoredLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::UnsignedWrap ); }, kQdUnsignedWrapLegend },
    { []( const rw::quality::Regression& r )
      { return r.kind == "defect-shape" && r.facet == rw::defectshape::facetName( rw::defectshape::Facet::StatusUnread ); }, kQdStatusUnreadLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "complexity" && !r.facet.empty(); },    kQdMonsterLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "params" && !r.facet.empty(); },        kQdSimilarArgsLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "super-linear"; },                      kQdSuperLinearLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == "tangle"; },                            kQdTangleLegend },
    { []( const rw::quality::Regression& r ) { return r.kind == rw::quality::coupling_kind::kName; },    rw::quality::coupling_kind::kLegend },
};

// Section (5) of emitQualityDeltaLegend: the row dictionary, and its clone-family half. Called only when the document has a row.
inline void emitQualityDeltaRowLegend( const QualityDeltaLegendParts& p, std::FILE* out )
{
    std::fputs( kQdRowLegend, out );
    // QD-ENTRY-CEILING: the two NEW-code readings are defined only on an answer that carries them (present-only), so every
    // other answer keeps its legend bytes.
    if( std::any_of( p.rows.begin(), p.rows.end(), []( const rw::quality::Regression& r ) { return r.isNewSymbol && r.isMoved; } ) )
    {
        rw::emitRaw( out, "origin=\"moved\": the same or a nearly identical body (a clone-sketch match) left another name or file in this diff; it never gates. " );
    }
    if( std::any_of( p.rows.begin(), p.rows.end(), []( const rw::quality::Regression& r ) { return r.ceiling != 0; } ) )
    {
        rw::emitRaw( out, "ceiling= on a NEW complexity or verbosity row: it reached 4x the bar (ccx 60 or 240 lines; not a moved body, not test "
                          "code), so it gates. " );
    }
    if( qdAnyLegendRow( p, []( const rw::quality::Regression& r ) { return r.kind == "duplication" || r.kind == "new-clone-of-reused-helper"; } ) )
    {
        std::fputs( kQdCloneLegend, out );
        if( qdAnyLegendRow( p, []( const rw::quality::Regression& r ) { return r.cloneMeasure.simPct != 0; } ) )
        {
            std::fputs( kQdCloneSimLegend, out );
        }
        if( qdAnyLegendRow( p, []( const rw::quality::Regression& r ) { return r.cloneMerged; } ) )
        {
            std::fputs( kQdCloneMergedLegend, out );
        }
        if( qdAnyLegendRow( p, []( const rw::quality::Regression& r )
                            { return r.facet == rw::cloneIdiomName( rw::CloneIdiom::OneStatement ) || r.facet == rw::cloneIdiomName( rw::CloneIdiom::CallSequence ); } ) )
        {
            std::fputs( kQdOneStatementLegend, out );
        }
        rw::emitRaw( out, qdCloneWhyLegendFor( p, CloneWhyReading::Operands ) );
        rw::emitRaw( out, qdCloneWhyLegendFor( p, CloneWhyReading::Shrink ) );
        rw::emitRaw( out, qdCloneWhyLegendFor( p, CloneWhyReading::Forwarders ) );
    }
    for( const QdRowReadingLegend& reading : kQdRowReadings )
    {
        if( qdAnyLegendRow( p, reading.carries ) )
        {
            rw::emitRaw( out, reading.legend );
        }
    }
    rw::emitRaw( out, qdRepeatedDecisionLegendFor( p ) );
}

// A DEFINITION IS EMITTED WHEN THE THING IT DEFINES IS IN THE DOCUMENT. Nothing is dropped and no limit is
// softened: a reader can never meet an undefined name, because a name and its sentence appear together or
// not at all. See the constants above for what each section covers and why it is conditional.
inline void emitQualityDeltaLegend( const QualityDeltaLegendParts& p, std::FILE* out = stdout )
{
    std::fputs( kQdLegendCore, out );

    // (1) the ONE floor in force. Keyed off the same pointer the element prints, so the sentence cannot
    // drift from the attribute. A marker with no sentence would be a disclosure gap, so the fallthrough is
    // the git-HEAD sentence — what every non-sidecar, non-ref-pair marker degrades to.
    if     ( p.marker == "sidecar"                          ) { std::fputs( kQdBaseSidecar,     out ); }
    else if( p.marker == "ref-pair"                         ) { std::fputs( kQdBaseRefPair,     out ); }
    else if( p.marker == "worktree-range"                   ) { std::fputs( kQdBaseWorktreeRange, out ); }
    else if( p.marker == "git-HEAD (stale sidecar removed)" ) { std::fputs( kQdBaseHeadRemoved, out ); }
    else if( p.marker == "git-HEAD (stale sidecar ignored)" ) { std::fputs( kQdBaseHeadIgnored, out ); }
    else if( p.marker == "git-HEAD (sidecar unreadable)"     ) { std::fputs( kQdBaseHeadUnreadable, out ); }
    else if( p.marker == "git-HEAD (symlinked sidecar refused)" ) { std::fputs( kQdBaseHeadSymlinkRefused, out ); }
    else if( p.marker == "git-HEAD (foreign sidecar ignored)"   ) { std::fputs( kQdBaseHeadForeign, out ); }
    else                                                      { std::fputs( kQdBaseHead,        out ); }
    if( p.staleTree )
    {
        std::fputs( kQdStaleTreeLegend, out );   // D3 — the attribute that says the answer is not about the files on disk
    }
    if( p.baselineAbsorbed > 0 )
    {
        std::fputs( kQdBaselineAbsorbedLegend, out );   // H11 — the attribute that re-reads the exit code
    }
    // #228 — the attribute that says WHICH git-HEAD floor this is, one sentence per value it can carry.
    if( p.headBasis != nullptr )
    {
        std::fputs( std::string_view( p.headBasis ) == "identity" ? kQdHeadBasisIdentityLegend : kQdHeadBasisArchivedLegend, out );
    }

    // (2) at= is omitted in the ref-pair form, so its sentence follows the attribute, not the verb.
    if( !p.refPair )
    {
        std::fputs( kQdAtLegend, out );
    }
    if( p.anyRegisterMacro )
    {
        std::fputs( kQdRegisterMacroLegend, out );
    }
    if( p.anyRustTestExcluded )
    {
        std::fputs( kQdRustTestLegend, out );
    }
    if( p.anyRegisterMacroWarning )
    {
        std::fputs( kQdRegisterMacroWarnLegend, out );
    }
    if( p.anyDeclinedCallExcluded )
    {
        std::fputs( "declined-call-excluded= is a FLOOR, not a finding: symbols this run kept out of the dead-code kind only because a call "
                    "the resolver declined to bind (the map's declined=) could have meant them. Never gates; absent at zero. ", out );
    }
    if( p.anyValueRefExcluded )
    {
        rw::emitRaw( out, "value-ref-excluded= is a FLOOR, not a finding: symbols this run kept out of the dead-code kind only because a table, "
                             "field, argument or registering decorator holds them as a VALUE (matched by name; it is not a proven call; the callers "
                             "verb lists the sites; @classmethod-style wrappers do not count), "
                             "the dead-code verb's own rule. Never gates; absent at zero. " );
    }

    // (3) the two identity re-filings, each keyed to the attribute family it defines. The second is
    // git-INDEPENDENT, so it is a separate condition rather than a clause of the first.
    if( !p.identityAttrs.empty() )
    {
        std::fputs( kQdIdentityLegend, out );
        if( p.anyAcked )
        {
            std::fputs( kQdIdentityMechLegend, out );
        }
    }
    if( p.identityAttrs.find( "acks_rekeyed_by_scheme=" ) != std::string_view::npos
        || p.identityAttrs.find( "scheme_ambiguous=" ) != std::string_view::npos )
    {
        std::fputs( kQdSchemeLegend, out );
    }

    // (4) key= and the why= taxonomy exist only in a document that has sa rows. stale= itself is a header
    // counter, always printed, and is defined in the core paragraph's axis list.
    if( p.anySaRow )
    {
        std::fputs( kQdStaleLegend, out );
    }

    // (5) the row dictionary, and its clone-family half. A clean tree emits neither attribute set, so at the
    // "done" checkpoint an agent actually makes, the reader pays for neither.
    if( !p.rows.empty() || !p.disclosedRows.empty() )
    {
        emitQualityDeltaRowLegend( p, out );
    }
    if( p.ratchetRead )
    {
        rw::emitRaw( out, kQdRatchetLegend );   // D4 — ratchet_ref= and the ratchet= facet it can put on a tangle row
    }
    if( p.anyImproved )
    {
        rw::emitRaw( out, kQdImprovedLegend );   // QD-CREDIT-ROW
    }
    if( p.anyNamesakes )
    {
        rw::emitRaw( out, kQdNamesakesLegend );   // Q4
    }
    if( p.anyAsserts )
    {
        rw::emitRaw( out, kQdAssertsLegend );   // Q3
    }
    if( p.anyDeps )
    {
        rw::emitRaw( out, rw::quality::kQdDepsLegend );   // DEP-DELTA
    }
    if( p.shellCut )
    {
        rw::emitRaw( out, kQdShellCutLegend );   // CR712-SHSTATUS-DEPTH
    }
    if( p.unscannedLangs )
    {
        rw::emitRaw( out, kQdUnscannedLangsLegend );   // CHECK-DEFAULTS
    }
    if( p.apiUnread )
    {
        rw::emitRaw( out, kQdApiUnreadLegend );   // API-SURFACE-LANGS
    }
    if( p.apiReportOnly )
    {
        rw::emitRaw( out, kQdApiReportOnlyLegend );   // API-SURFACE-LANGS
    }
    if( p.couplingRoot )
    {
        rw::emitRaw( out, rw::quality::coupling_kind::kRootLegend );   // QD-COUPLING (qdkind_coupling.h)
    }

    if( p.scoped )
    {
        std::fputs( kScopeLegend, out );
    }
    if( p.anyForeignAck )
    {
        std::fputs( kForeignAcksLegend, out );
    }
    if( p.kindsSkipped )
    {
        std::fputs( kQdKindsSkippedLegend, out );
    }
    if( p.degraded )
    {
        std::fputs( kQdDegradedLegend, out );
    }
    if( p.memorySkippedShare )
    {
        std::fputs( kQdMemorySkippedLegend, out );
    }
    if( p.memoryStopped )
    {
        std::fputs( kQdMemoryStopLegend, out );
    }
    if( p.memoryPeak )
    {
        std::fputs( kQdMemoryPeakLegend, out );
    }
    if( p.historyUnread )
    {
        std::fputs( kQdHistoryUnreadLegend, out );
    }
    if( p.staleCollapsed )
    {
        // idea #11: the collapse, named where its attributes are. No flag spelling (a double dash is illegal in a comment).
        std::fputs( "stale_by_kind= splits stale= by ack kind (kind:N, comma-separated): the stale sa rows are always collapsed to these "
                    "counts (r rows never are), and stale_next= is the call that prints them. ", out );
    }
    if( p.verdict )
    {
        std::fputs( kQdVerdictLegend, out );
    }
    std::fputs( "-->", out );   // every section constant above ends with its own separating space
}

// F-13 — the one place both --dead-code and --quality-delta turn a RegisterMacroConfigDiagnostics into
// output: the specific keys/names on stderr (never guessed at in the XML — a hand-edited config's tokens
// are not free text an attribute repeats; emitRegisterMacroConfigWarnings), and the shared `config-warnings="N"`
// attribute, present only when non-zero (this file's standing convention for every optional root attribute;
// --quality-delta spells it as a QdRootField). One pair of functions so the two verbs cannot report the same
// misconfiguration two different ways.
inline void emitRegisterMacroConfigWarnings( const rw::quality::RegisterMacroConfigDiagnostics& diag )
{
    const auto joined = [] ( const std::vector<std::string>& v ) -> std::string
    {
        std::string out;
        for( std::size_t i = 0; i < v.size(); ++i )
        {
            if( i ) { out += ", "; }
            out += v[i];
        }
        return out;
    };
    if( !diag.unrecognizedKeys.empty() )
    {
        rw::emitTo( stderr, "ripwire: .ripwire_config has an unrecognized key (the keys this file reads are register_macros and vendored_paths): {}\n",
                      joined( diag.unrecognizedKeys ).c_str() );
    }
    if( !diag.inertNames.empty() )
    {
        rw::emitTo( stderr, "ripwire: .ripwire_config's register_macros= names a macro matching no indexed symbol (typo, or unused): {}\n",
                      joined( diag.inertNames ).c_str() );
    }
}

// --dead-code's half of F-13: the stderr lines, then the attribute.
inline std::string registerMacroConfigWarningAttr( const rw::quality::RegisterMacroConfigDiagnostics& diag )
{
    emitRegisterMacroConfigWarnings( diag );
    return diag.total() == 0 ? std::string() : " config-warnings=\"" + std::to_string( diag.total() ) + "\"";
}

// H10 (capture-audit 2026-09-04): the --quality-ack run that has NOTHING to accept. It used to re-serialise
// the ledger unconditionally ("acknowledged 0 finding(s)"), so a committed ledger with one hand-merged row out
// of btree order moved that row under a run that changed no fact — a spurious diff in the caller's tree. But
// the rewrite is also the ledger's HEALING path (duplicate lines collapsed to one canonical row, legacy kinds
// migrated, misfiled rows re-sorted), and healing IS a change worth a diff. So the rule is the byte-level one:
// a ledger already equal to its own canonical bytes is left alone and the run says so; a non-canonical one is
// rewritten and the run says that instead. Neither creates a ledger out of nothing. Returns the exit code.
int ackNothingToAccept( const std::string& acksFile, const gtl::btree_map<std::string, rw::quality::AckRecord>& acks,
                        const rw::quality::Scope& scope, std::size_t outOfScopeCount )
{
    // `acks.empty()` first, so a ledger that is not a regular file (already refused on read) is not read and disclosed twice.
    if( acks.empty() || rw::quality::renderAckRecords( acks ) == rw::docparse::detail::readRegularFile( "the quality-acks ledger", acksFile ).value_or( std::string() ) )
    {
        if( scope.active() && outOfScopeCount > 0 )
        {
            rw::emitTo( stderr, "ripwire: nothing to acknowledge — 0 finding(s) in --scope={} ({} out of scope, not yours); {} left untouched\n",
                          scope.spec.c_str(), outOfScopeCount, acksFile.c_str() );
        }
        else
        {
            rw::emitTo( stderr, "ripwire: nothing to acknowledge — the report has 0 finding(s); {} left untouched\n", acksFile.c_str() );
        }
        return 0;
    }
    if( !rw::quality::writeAckRecords( acksFile, acks ) )
    {
        rw::emitTo( stderr, "ripwire: could not write {}\n", acksFile.c_str() );
        return 1;
    }
    rw::emitTo( stderr, "ripwire: nothing to acknowledge — the report has 0 finding(s), but {} was not in canonical form "
                          "(duplicate, legacy or misfiled rows) and has been re-serialised\n", acksFile.c_str() );
    return 0;
}

// ─── H11 (capture-audit 2026-09-04) — WHAT A PIN ON THIS TREE WOULD ABSORB ────────────────────────────
//
// THE DEFECT. `--quality-baseline` snapshotted the WORKING TREE and wrote it as the floor, with no regard
// for whether that tree already held debt. Pinned mid-edit — which is exactly what the quality-bar skill's
// "run --quality-baseline FIRST" advice produces — every regression already in the tree became the floor,
// and the next --quality-delta read `baseline="sidecar" regressions="0" gating="0"` on a tree whose own
// --edit-check said `contract-change incompatible="4"`. A green report, silently manufactured, by the verb
// whose entire job is to say when you are not green.
//
// So the pin now ASKS the question first: taken against git HEAD, how many GATING findings does this tree
// already hold? Zero (a clean tree, or one whose edits gate nothing) ⇒ the pin is what it always was. More
// ⇒ refuse, naming the count and the first row, unless the caller says --allow-dirty — in which case the
// count is STAMPED into the sidecar so every later report can carry it.
//
// The ack ratchet is applied, and identity healed, exactly as the delta arm does it: a finding the caller
// has already accepted with a reason is not debt this pin is hiding from them, so it must not refuse over
// one. A root with no HEAD tree (non-git, unborn, detached-no-tree) can answer nothing here — the honest
// degrade is to pin as before, since there is no baseline to have absorbed anything against.
struct DirtyPinVerdict
{
    std::size_t              absorbed = 0;    // gating findings this tree already holds vs HEAD
    std::string              firstRow;        // the first of them, spelled for a human ("" when absorbed==0)
    rw::quality::HistoryUnread historyUnread;   // hwh-fix4 (N1): history the check needed and could not read, so absorbed= is a floor
};

DirtyPinVerdict inspectDirtyBaselinePin( const MainDispatch& d, const std::string& acksFile )
{
    using namespace rw;
    const Config& cfg  = d.cfg;
    const std::string& root = d.root;

    DirtyPinVerdict verdict;
    // The SAME basis the delta arm takes (quality::computeHeadBasis) — the refusal this verdict feeds is a
    // statement about the delta, so computing it another way is how the two would come to disagree. #228: on a
    // tree whose tracked files are HEAD this now absorbs nothing, which is what unblocks --quality-baseline on
    // exactly the repositories that needed the escape hatch.
    quality::Facts     facts;   // QD-IDENTITY-ONCE: one gather for the identity snapshot and the delta below
    quality::HeadBasis basis = quality::computeHeadBasis( root, d.ing, d.g, cfg.rootPath, cfg.maxFileBytes, cfg.excludes, &facts );
    if( !basis.ok )
    {
        return verdict;   // no HEAD tree to compare against — nothing can be absorbed, so nothing is claimed
    }
    gtl::btree_map<std::string, quality::AckRecord> acks = quality::readAckRecords( acksFile );
    quality::healIdentity( basis.snapshot, acks, d.ing, d.g, std::string( cfg.rootPath ), root, /*wantContentIds=*/false );
    quality::DeltaSources pinSources;   // QD-SHRINK-PAIR: the delta arm's base-body reading, so a pin refuses over exactly the rows the delta gates
    const std::string     pinRoot( cfg.rootPath );
    pinSources.baseBodies = [ pinRoot ]( const std::vector<std::string>& relPaths ) { return quality::cloneBodiesAt( pinRoot, "HEAD", relPaths ); };
    auto [ regs, notes ] = quality::computeDelta( d.ing, d.g, basis.snapshot, cfg.rootPath, cfg.excludes, cfg.maxFileBytes, quality::KindScope{}, pinSources, &facts );
    verdict.historyUnread = notes.historyUnread;
    quality::applyAckRatchet( regs, acks );
    quality::mergeOverlappingCloneRows( regs, facts, d.g, d.ing, cfg.rootPath );

    for( const quality::Regression& r : regs )
    {
        if( !quality::rowGates( r ) )
        {
            continue;   // the exit predicate — the one rowGates every surface asks
        }
        ++verdict.absorbed;
        if( verdict.firstRow.empty() )
        {
            verdict.firstRow = r.kind + " " + quality::displaySym( r.sym, cfg.rootPath )
                             + " (was=" + quality::rowValueText( r, r.was ) + " now=" + quality::rowValueText( r, r.now ) + ")";   // CR721: tangle in display units
        }
    }
    return verdict;
}


// The --quality-baseline arm, whole. Extracted from runQualityDelta when H11 gave the pin a DECISION to make
// (see inspectDirtyBaselinePin above): the arm shares nothing with the delta arm below it but the two sidecar
// paths, which are parameters here, and leaving it inline would have grown a 228-branch function for a
// question that is entirely its own.
int runQualityBaselinePin( const MainDispatch& d, const std::string& baselineFile, const std::string& acksFile )
{
    using namespace rw;
    const DirtyPinVerdict pin = inspectDirtyBaselinePin( d, acksFile );
    if( pin.absorbed > 0 && !d.cfg.allowDirty )
    {
        rw::emitTo( stderr, "ripwire: --quality-baseline: this tree already holds {} gating finding(s) against HEAD — pinning here would absorb\n"
                              "  them into the floor, and every later --quality-delta would read clean. First: {}\n"
                              "  Commit the tree first, or pass --allow-dirty to pin anyway (the sidecar then records the {} absorbed, and every\n"
                              "  report against it carries baseline_absorbed=\"{}\").\n",
                      pin.absorbed, pin.firstRow.c_str(), pin.absorbed, pin.absorbed );
        return 1;
    }
    if( pin.absorbed == 0 && pin.historyUnread.any() && !d.cfg.allowDirty )
    {
        // hwh-fix4 (N1): "absorbs nothing" was not established — the check could not read the history a gating kind needs, and a
        // pin is the one write that would make a missed finding permanent (every later --quality-delta reads against it).
        rw::emitTo( stderr, "ripwire: --quality-baseline: could not tell whether this tree holds gating findings against HEAD: git history the check needs "
                            "could not be read ({}; a partial clone does not download it) — pinning here could absorb one unseen.\n"
                            "  Run it in a full clone or with the history fetched, commit the tree first, or pass --allow-dirty to pin anyway.\n",
                      quality::historyUnreadDisclosure( pin.historyUnread ).first.substr( 1 ).c_str() );
        return 1;
    }
    const quality::Snapshot snap  = quality::computeSnapshot( d.ing, d.g, d.cfg.rootPath );
    const bool              wrote = quality::writeBaseline( snap, baselineFile, gitHeadSha( d.root ), pin.absorbed );
    if( wrote && pin.absorbed > 0 )
    {
        rw::emitTo( stderr, "ripwire: --quality-baseline --allow-dirty: pinned with {} gating finding(s) ABSORBED into the floor "
                              "(stamped in the sidecar; every --quality-delta against it carries baseline_absorbed=\"{}\")\n",
                      pin.absorbed, pin.absorbed );
    }
    // §L10b LOW tail: this used to report ing.symbols.size() — every raw indexed symbol — while the sidecar
    // computeSnapshot() actually WRITES one row per DISTINCT canonId (overloads collapse to their MAX, and a
    // symbol with no canonId at all — g.canonId[i].empty() — is skipped entirely), a smaller number by
    // construction (12,854 vs 13,358 on this tree at the time this was found). ccxBySym is computed for every
    // one of those rows without exception, so its size is the true count of what the file holds.
    // Split from one ternary over two format strings into the two calls it always was. printf let a
    // 1-conversion format be handed 3 arguments and quietly ignore the extra two; std::format_string is
    // consteval and checks arity per format, so the shape has to be honest. Same bytes on both branches.
    if( wrote )
    {
        rw::emitTo( stderr, "ripwire: wrote {} (snapshot of {} per-symbol rows, {} indexed symbols total)\n",
                    baselineFile.c_str(), snap.ccxBySym.size(), d.ing.symbols.size() );
    }
    else
    {
        rw::emitTo( stderr, "ripwire: could not write {}\n", baselineFile.c_str() );
    }
    return wrote ? 0 : 1;
}


// runQualityViews was NOT a dispatch chain — it held two
// branches, one of which was 298 lines. That one body is now runQualityDelta below; the residual
// runQualityViews keeps only --dead-code. ONE extraction, verbatim: the 298-line body is unsplit, because
// its interior is a sequential pipeline over shared locals, not independent arms.
// qd-memory-degrade: --quality-kinds=K[,K] (cli.h refuses it beside --quality-ack and --quality-baseline) — the kinds to run. The vocabulary
// is quality.h's, so an unknown name is refused here, before any tree is read. nullopt when absent or valid.
std::optional<int> applyKindSelector( const rw::Config& cfg, RefPairDelta& refs )
{
    if( cfg.qualityKinds.empty() )
    {
        return std::nullopt;
    }
    std::string bad;
    refs.selected = rw::quality::parseKindList( cfg.qualityKinds, bad );
    if( refs.selected != 0 )
    {
        return std::nullopt;
    }
    rw::emitTo( stderr, "ripwire: --quality-kinds: '{}' is not a kind — name one or more of: {}\n", bad, rw::quality::kindList( rw::quality::kAllKinds, ", " ) );
    return 1;
}

// L2 stale acks under --quality-kinds: only the selected kinds' acks are judged, against a snapshot of those kinds (`snapshotOf`
// takes the KindScope): a dead-code ack read against a snapshot that never computed the dead set would read finding-gone, which
// is false (R9). Every kind selected: the whole ledger against the whole snapshot, the answer every form has always given.
template<class SnapshotOf>
std::vector<rw::quality::StaleAck> staleAcksOfKinds( const gtl::btree_map<std::string, rw::quality::AckRecord>& acks, rw::quality::KindMask selected,
                                                     SnapshotOf&& snapshotOf )
{
    using namespace rw;
    if( selected == quality::kAllKinds )
    {
        return quality::computeStaleAcks( acks, snapshotOf( quality::KindScope{} ) );
    }
    gtl::btree_map<std::string, quality::AckRecord> selectedAcks;
    for( const auto& [ mapKey, rec ] : acks )
    {
        if( quality::kindSelected( selected, std::string_view( rec.kind ).substr( 0, rec.kind.find( ':' ) ) ) )   // the kind, without an origin facet
        {
            selectedAcks.emplace( mapKey, rec );
        }
    }
    return selectedAcks.empty() ? std::vector<quality::StaleAck>{} : quality::computeStaleAcks( selectedAcks, snapshotOf( quality::KindScope{ selected } ) );
}

// L2 stale acks in the range form. A changed-files answer holds no whole target tree to check the ledger against, so it
// judges none (also_skipped= says so).
std::vector<rw::quality::StaleAck> refPairStaleAcks( const gtl::btree_map<std::string, rw::quality::AckRecord>& acks, const RefPairDelta& refs )
{
    using namespace rw;
    if( refs.degraded )
    {
        return {};
    }
    return staleAcksOfKinds( acks, refs.selected, [ & ]( const quality::KindScope& ks )
                             { return quality::computeSnapshot( refs.target().ing, refs.target().g, refs.target().root, nullptr, ks ); } );
}

// qd-memory-degrade — what an answer that did not run every kind says about it, built ONCE for both emitters (the
// identityDisclosure rule: the two surfaces cannot disclose different things). Empty strings on a full answer, which then
// keeps every byte it had. kindsNext is the replay of the kinds memory skipped (empty when none).
struct KindsDisclosure
{
    std::string           xml, json, kindsNext;
    rw::quality::KindMask memorySkipped = 0;
    std::uint64_t         peakOver      = 0;   // memory_peak=: the peak, when it went over the limit (0 = absent)
};
KindsDisclosure kindsDisclosure( const rw::Config& cfg, const RefPairDelta& refs, const DeltaBasis& basis, bool refPair )
{
    using namespace rw;
    KindsDisclosure out;
    const auto add = [ & ]( std::string_view name, const std::string& value, bool list )
    {
        out.xml += " " + std::string( name ) + "=\"" + value + "\"";
        if( !list )
        {
            out.json += ",\"" + std::string( name ) + "\":\"" + rw::jsonesc::escapeMcp( value ) + "\"";
            return;
        }
        out.json += ",\"" + std::string( name ) + "\":[";
        for( std::size_t at = 0; at <= value.size(); )
        {
            const std::size_t comma = std::min( value.find( ',', at ), value.size() );
            out.json += ( at == 0 ? "\"" : ",\"" ) + value.substr( at, comma - at ) + "\"";
            at = comma + 1;
        }
        out.json += "]";
    };
    // review C1: the kinds the CALLER left out and the kinds MEMORY skipped are two sets with two reasons — a selector's
    // exclusions are never disclosed as memory cuts, and kinds_next= replays exactly the memory set
    const quality::KindMask skipped  = static_cast<quality::KindMask>( quality::kAllKinds & ~refs.kinds );
    const quality::KindMask selector = static_cast<quality::KindMask>( quality::kAllKinds & ~refs.selected );
    if( refs.degraded )
    {
        out.memorySkipped = static_cast<quality::KindMask>( refs.selected & ~refs.kinds );
    }
    if( skipped != 0 )
    {
        add( "kinds_skipped", quality::kindList( skipped, "," ), true );
        const bool both = out.memorySkipped != 0 && selector != 0;   // then memory_skipped= names memory's share
        add( "skipped_why", both ? "selector,memory" : out.memorySkipped != 0 ? "memory" : "selector", false );
        if( both )
        {
            add( "memory_skipped", quality::kindList( out.memorySkipped, "," ), true );
        }
    }
    if( !refPair )
    {
        return out;   // CHECK-DEFAULTS: the working tree has a selector but no memory degrade and no peak disclosure
    }
    if( refs.degraded )
    {
        const std::uint64_t limit = memguard::limits().hardBytes;
        add( "ingest_scope", "changed-files", false );
        if( limit != 0 )
        {
            add( "memory_limit", memguard::limitSpelling( limit ), false );
        }
        if( !refs.memoryStop.empty() )
        {
            add( "memory_stop", refs.memoryStop, false );
            if( refs.memoryPressure )
            {
                add( "memory_pressure", "1", false );
            }
        }
        add( "memory_need", refs.memoryStop.empty() ? memguard::limitSpelling( refs.needBytes ) : std::string( "unmeasured" ), false );
        add( "also_skipped", basis.ackHealingSkipped ? "ack-healing,config-warnings,stale-acks" : "config-warnings,stale-acks", true );
        if( out.memorySkipped != 0 )
        {
            out.kindsNext = "--quality-delta=" + refs.baseSha + ".." + refs.targetSha + " --quality-kinds=" + quality::kindList( out.memorySkipped, "," );
            if( limit != 0 )
            {
                out.kindsNext += " --max-memory=" + memguard::limitSpelling( memguard::replayLimitBytes( refs.needBytes, refs.ingestNeedBytes, refs.memoryStop.empty() ) );
            }
            if( !cfg.qualityScope.empty() )
            {
                out.kindsNext += " " + rw::nextFlag( "--scope=", cfg.qualityScope );   // the same partition, so the union keeps its gating
            }
            add( "kinds_next", out.kindsNext, false );
        }
    }
    out.peakOver = memguard::peakOverLimit();
    // QD-BASE-CHILD: the base phase's peak was the child's; in-process it was this process's, so the disclosure reads both
    if( refs.baseFromChild && memguard::limits().hardBytes != 0 && refs.childPeak > memguard::limits().hardBytes )
    {
        out.peakOver = std::max( out.peakOver, refs.childPeak );
    }
    if( out.peakOver != 0 )
    {
        memguard::stopCounts().peakSaid.store( true, std::memory_order_relaxed );   // main() need not say it again
        add( "memory_peak", memguard::limitSpelling( out.peakOver ), false );
    }
    return out;
}

// qd-memory-degrade: the stderr lines of kindsDisclosure's facts — the degraded answer's one line, and the peak's.
void emitMemoryLines( const KindsDisclosure& kd, const RefPairDelta& refs )
{
    using namespace rw;
    if( refs.degraded )
    {
        rw::emitTo( stderr, "ripwire: {}\n", degradedStderrLine( refs, kd.memorySkipped, kd.kindsNext ) );
    }
    if( kd.peakOver != 0 )
    {
        rw::emitTo( stderr, "ripwire: memory peak {} went over the {} limit ({}): {}, but its last stretch ran past the limit the guard holds "
                            "between phases — {}\n",
                    memguard::limitSpelling( kd.peakOver ), memguard::limitSpelling( memguard::limits().hardBytes ), memguard::limitSourceClause(),
                    refs.degraded ? "the changed-files answer stands as stated above" : "the answer is complete", memguard::kOverride );
    }
}

// The exit code every --quality-delta emitter returns: 2 when a row gates; a changed-files answer with no gating row is 6
// (a partial answer, never a clean pass — the kinds it skipped could still gate), and so is an answer whose gating history
// could not be read (hwh-fix4, N1: unread_history= — a refused tree or blame is not "nothing got worse"); otherwise 0.
// `partial` = refs.degraded || basis.notes.historyUnread.any(): the two ways an answer is short of the whole question.
int qualityDeltaExit( std::size_t gatingCount, bool partial ) noexcept
{
    return gatingCount > 0 ? 2 : partial ? 6 : 0;
}

// P2.5 — the stderr line NAMING the first gating finding of a --quality-delta answer (the sorted list's first row that
// gates), so a caller that only checks `$?` has a subject on the channel a human reads. Nothing when no row gates.
inline void emitQdGatingLine( const std::vector<rw::quality::Regression>& regs, std::size_t gatingCount, const std::string& deltaRoot )
{
    using namespace rw;
    const auto firstGating = std::find_if( regs.begin(), regs.end(), []( const quality::Regression& r ) { return quality::rowGates( r ); } );
    if( gatingCount == 0 || firstGating == regs.end() )
    {
        return;
    }
    const quality::Regression* const first = &*firstGating;
    const std::string at = first->path.empty() ? std::string{}
                                               : " at " + first->path + ":" + std::to_string( first->line );
    // M12: displaySym, not first->sym raw — the XML/JSON rows both normalize sym's path segment
    // for display (quality::displaySym); this stderr line was the one caller that skipped it,
    // so it named "./src/…::rw::…" beside a row that named the same finding "src/…::rw::…".
    // a gating row on NEW code is defect-shape format-arity/npos-wrap/unsigned-wrap, a new function at the ceiling or a tangled new function (rowGates); the line names
    // either part only when there is one, so every run without them keeps its bytes.
    const std::size_t newGating = static_cast<std::size_t>( std::count_if( regs.begin(), regs.end(), []( const quality::Regression& r )
                                                                           { return r.isNewSymbol && quality::rowGates( r ); } ) );
    const std::size_t ceilingGating = static_cast<std::size_t>( std::count_if( regs.begin(), regs.end(), []( const quality::Regression& r )
                                                                               { return r.ceiling != 0 && quality::rowGates( r ); } ) );
    // a new-symbol tangle row gates under rule (b) (QD-LESSONS-2); was=/now= read as every surface prints them (a tangle score's tenths)
    const std::size_t newTangleGating = static_cast<std::size_t>( std::count_if( regs.begin(), regs.end(), []( const quality::Regression& r )
                                                                                 { return r.isNewSymbol && r.kind == "tangle" && quality::rowGates( r ); } ) );
    const std::string was = quality::rowValueText( *first, first->was ), now = quality::rowValueText( *first, first->now );
    if( ceilingGating != 0 )
    {
        const std::string tangled = newTangleGating == 0 ? std::string()
                                                         : std::format( ", {} a tangled new function (tangle {} or more)", newTangleGating, quality::metricValueText( "tangle", rw::kTangleBar10 ) );
        rw::emitTo( stderr, "ripwire: --quality-delta gating: {} gating finding(s), {} of them a new function at the ceiling (ccx {} / {} lines){}; first: {} {}{} (was={} now={})\n",
                      gatingCount, ceilingGating, quality::newSymbolCeiling( quality::kCcxBar ), quality::newSymbolCeiling( quality::kLocBar ), tangled,
                      first->kind.c_str(), quality::displaySym( first->sym, deltaRoot ).c_str(), at.c_str(), was, now );
    }
    else if( newGating == 0 )
    {
        rw::emitTo( stderr, "ripwire: --quality-delta gating: {} preexisting-worse major finding(s); first: {} {}{} (was={} now={})\n",
                      gatingCount, first->kind.c_str(), quality::displaySym( first->sym, deltaRoot ).c_str(), at.c_str(), was, now );
    }
    else if( newTangleGating != 0 )
    {
        rw::emitTo( stderr, "ripwire: --quality-delta gating: {} gating finding(s), {} of them a tangled new function (tangle {} or more); first: {} {}{} (was={} now={})\n",
                      gatingCount, newTangleGating, quality::metricValueText( "tangle", rw::kTangleBar10 ), first->kind.c_str(),
                      quality::displaySym( first->sym, deltaRoot ).c_str(), at.c_str(), was, now );
    }
    else
    {
        rw::emitTo( stderr, "ripwire: --quality-delta gating: {} gating finding(s), {} of them defect-shape format-arity/npos-wrap/unsigned-wrap on new code; first: {} {}{} (was={} now={})\n",
                      gatingCount, newGating, first->kind.c_str(), quality::displaySym( first->sym, deltaRoot ).c_str(), at.c_str(), was, now );
    }
}

// ACK-ONLY-DISCOVERY (#1027): a reporter acked 23 rows to accept one, because bare --quality-ack accepts the whole report and the
// narrowing flag sat in the help. When the gating rows name at most kAckHintIds canonical ids, a second stderr line prints the
// narrow ack ready to paste: the ids as --ack-only= matches them (the rows' own display spelling, a substring of the stored id).
// Nothing when nothing gates, when this run is itself an ack, or when an id cannot be one comma-list item (a clone row's member
// set, an empty id), or when the list would also select a visible row of another symbol (an id is a substring selector: f0
// also selects f01, so the line would accept more than "only these"). It never acks: the reader still writes the reason.
bool ackOnlySelects( std::string_view ackOnly, const rw::quality::Regression& r, bool inScope, std::string_view mergedSym );   // defined below
inline constexpr std::size_t kAckHintIds = 3;

// The hint's id list, paste-safe as printed: bare when every byte is one a POSIX shell reads as plain word text (every
// common id, so those lines keep their bytes), else single-quoted (a C++ operator() id: the shell reads the parentheses
// as syntax).
inline std::string ackHintShellWord( const std::string& list )
{
    const bool plain = list.find_first_not_of( "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_./:,+=@%-" ) == std::string::npos;
    return plain ? list : rw::shSingleQuote( list );
}

// Would `--ack-only=list` also select a visible row of a symbol not in `ids`? The ids are sorted, so each row costs one
// binary search beside the selector's own match.
inline bool ackHintSelectsOthers( const std::string& list, const std::vector<std::string>& sortedIds, const std::vector<rw::quality::Regression>& regs,
                                  const std::string& deltaRoot )
{
    return std::ranges::any_of( regs, [ & ]( const rw::quality::Regression& r )
                                { return !rw::sortutil::binarySearch( sortedIds.begin(), sortedIds.end(), rw::quality::displaySym( r.sym, deltaRoot ) ) && ackOnlySelects( list, r, /*inScope=*/true, {} ); } );
}
inline void emitQdAckHintLine( const std::vector<rw::quality::Regression>& regs, const std::string& deltaRoot )
{
    std::vector<std::string> ids;
    for( const rw::quality::Regression& r : regs )
    {
        if( !rw::quality::rowGates( r ) )
        {
            continue;
        }
        std::string id = rw::quality::displaySym( r.sym, deltaRoot );
        if( id.empty() || id.find_first_of( ", " ) != std::string::npos )
        {
            return;
        }
        if( std::ranges::find( ids, id ) == ids.end() )
        {
            ids.push_back( std::move( id ) );
        }
        if( ids.size() > kAckHintIds )
        {
            return;
        }
    }
    if( ids.empty() )
    {
        return;
    }
    std::string list;
    for( const std::string& id : ids )
    {
        list.append( list.empty() ? "" : "," ).append( id );
    }
    std::ranges::sort( ids );
    if( ackHintSelectsOthers( list, ids, regs, deltaRoot ) )
    {
        return;
    }
    rw::emitTo( stderr, "ripwire: to accept only these, not the whole report: --quality-ack=\"<reason>\" --ack-only={}\n", ackHintShellWord( list ) );
}

// A present-only JSON string member of a --quality-delta row: `,"name":"value"` when `v` is non-empty, empty otherwise.
inline std::string presentJsonMember( std::string_view name, const std::string& v )
{
    return v.empty() ? std::string() : ",\"" + std::string( name ) + "\":\"" + rw::jsonStr( v ) + "\"";
}

// A present-only XML attribute of a --quality-delta row: ` name="escaped"` when `v` is non-empty, empty otherwise;
// `esc` is the row's XML escaper.
template<class Escape>
inline std::string presentXmlAttr( std::string_view name, const std::string& v, const Escape& esc )
{
    return v.empty() ? std::string() : " " + std::string( name ) + "=\"" + esc( v ) + "\"";
}

// ── --quality-delta, in phases: SCOPE + RATCHET, then either WRITE ACKS or COMPUTE the report and RENDER it ──────────────
// GE-RUNQD: runQualityDelta used to compute the answer and render it in one 744-line body, with the JSON and XML row
// emitters written twice inside it. The phases are now named functions: applyScopeAndAcks returns what the partition and
// the ratchet decided (QdPartition); runQualityAckWrite is the --quality-ack arm; computeQdReport builds every count and
// root disclosure once, silently (QdReport, with each root attribute a QdRootField spelled for both formats); the stderr
// lines print from emitQdStderrLines; one row model (QdRowModel) decides each row's printed facts for both formats.

// What the scope partition and the ack ratchet decided over basis.regs (applyScopeAndAcks): the rows that belong to someone
// else, the acks suppressing a finding in a session other than the one that wrote them, and the two counts they feed.
struct QdPartition
{
    std::vector<rw::quality::Regression> outOfScope;
    std::vector<rw::quality::StaleAck>   foreignAcks;
    std::size_t                          scopedOutGating = 0;   // out-of-scope rows that would have gated (would-gate=)
    std::size_t                          ackedCount      = 0;   // in-scope rows the ack ledger suppressed (acked=)
    std::vector<char>                    ackOnlyMerged;         // --quality-ack: rows a merged clone row's --ack-only match selects
};

// SCOPE + RATCHET — split basis.regs by --scope, then suppress what the ack ledger already accepted. basis.regs keeps only
// the in-scope, unsuppressed rows.
// Signal-to-noise round — the per-finding ACK RATCHET. Suppress findings already accepted (with a
// reason) in .ripwire_quality_acks, honestly (acked="N"); a finding that WORSENED past its acked
// magnitude survives the filter and reappears. --quality-ack writes the surviving in-scope findings
// by their original keys. Matching a merged display row selects all of its component findings.
// R1 IDENTITY: the ledger was read and HEALED inside resolveDeltaBasis (it had to be — the baseline
// half of the same healing has to precede computeDelta), so this step takes the already-current map
// rather than re-reading the file and undoing it.
QdPartition applyScopeAndAcks( const rw::quality::Scope& scope, DeltaBasis& basis )
{
    using namespace rw;
    std::vector<quality::Regression>&                      regs = basis.regs;
    const gtl::btree_map<std::string, quality::AckRecord>& acks = basis.acks;
    QdPartition                                            out;
    quality::countAckRescues( regs, acks, basis.healing.ackRemap, basis.healing.ackedByRename, basis.healing.ackedByContent );
    // P1.4 PROVENANCE — the foreign-ack sweep reads the PRE-ratchet list on purpose (computeForeignAcks'
    // header states why: the question is about acks that are suppressing something right now).
    out.foreignAcks = quality::computeForeignAcks( regs, acks );
    // P1 — the partition runs BEFORE the ratchet so acked="N" counts THIS scope's suppressions rather
    // than the whole tree's (partitionByScope owns the rest of the rule).
    out.scopedOutGating = partitionByScope( scope, regs, out.outOfScope, acks );
    out.ackedCount      = quality::applyAckRatchet( regs, acks );
    quality::coupling_kind::foldCounts( regs, &out.outOfScope, basis.notes.coupling );   // COUPLING-NARROW-A: counts after scope + acks
    return out;
}

// A FACET NAME selects that facet alone: --ack-only=silent-cap must not also ack a format-arity row in src/silent-cap.cpp
// because its canonical id holds the word (CR758). The api-surface facets and every defect-shape facet are names.
inline bool isAckFacetName( std::string_view pat )
{
    return pat == "contract-change" || pat == "new-symbol" || std::ranges::find( rw::defectshape::kFacetNames, pat ) != rw::defectshape::kFacetNames.end();
}

// --ack-only=SUBSTR[,SUBSTR]: ack a SUBSET instead of everything on screen. Without it, the only way to accept one
// deliberate contract change was to accept the whole report — which is how a ratchet quietly becomes a rubber stamp. A
// finding matches if a pattern occurs in its kind, its canonical id or its FACET (so "api-surface", "src/quality.h", one
// exact id, or "format-arity" all work); a pattern that IS a facet name matches that facet exactly, never an id holding it. The facet is what makes this precise enough to be honest: "api-surface" also
// covers the never-gating new-symbol rows, so acking by kind would sweep in 59 findings to accept 8;
// --ack-only=contract-change accepts exactly the deliberate ones. The pseudo-token "gating" selects whatever would
// actually exit 2.
// P1: `inScope` is a parameter because the predicate is asked about BOTH halves of the partition — once to choose what to
// write, once to detect an ack selection that NAMES a row belonging to someone else. It is also what keeps `gating` honest
// under a scope: an out-of-scope row does not gate, so `gating` must not select it.
bool ackOnlySelects( std::string_view ackOnly, const rw::quality::Regression& r, bool inScope, std::string_view mergedSym = {} )
{
    if( ackOnly.empty() )
    {
        return true;
    }
    const bool gates = rw::quality::rowGates( r ) && inScope;
    const std::string_view sym = mergedSym.empty() ? std::string_view( r.sym ) : mergedSym;
    // "gating" is RESERVED: the exact token answers only "would this row exit 2", never a substring of a symbol such as
    // gatingHelper (CR721 — a substring hit acked a never-gating row, or refused the command on an out-of-scope one).
    const auto patternSelects = [ & ]( std::string_view pat )
    {
        if( pat == "gating" )
        {
            return gates;
        }
        if( isAckFacetName( pat ) )
        {
            return r.facet == pat;
        }
        return !pat.empty() && ( r.kind.find( pat ) != std::string::npos || sym.find( pat ) != std::string_view::npos
                                 || ( !r.facet.empty() && r.facet.find( pat ) != std::string::npos ) );
    };
    for( std::string_view rest = ackOnly; !rest.empty(); )
    {
        const std::size_t comma = rest.find( ',' );
        if( patternSelects( rest.substr( 0, comma ) ) )
        {
            return true;
        }
        rest = comma == std::string_view::npos ? std::string_view() : rest.substr( comma + 1 );
    }
    return false;
}

// THE LEGACY-ACK BACKFILL's disclosure. A reconstructed row is a weaker claim than a measured one, so a reader is told how
// many rows just changed confidence class and how many could not be healed at all. The unresolved count is a FLOOR on
// what is missing, not a total of what is wrong: a member set that no longer clones in THIS tree is unanswerable here,
// not proven gone. Silent when the backfill touched nothing.
void discloseAckBackfill( const rw::quality::AckBackfill& backfilled )
{
    if( backfilled.resolved == 0 && backfilled.refreshed == 0 && backfilled.unverified == 0 && backfilled.unresolved == 0 )
    {
        return;
    }
    rw::emitTo( stderr, "ripwire: ack provenance backfill — {} clone row(s) reconstructed from the current tree, {} re-derived, {} left UNVERIFIED (their group was not found here — a floor, not proof it is gone), "
                          "{} left legacy (member set not found cloning here — a floor, not proof it is gone), {} ineligible (no current-tree fact answers their kind), {} already measured (left alone). "
                          "prov=recon is what the idiom is NOW, as of the last run that could check it — not what was measured when the row was accepted.\n",
                  backfilled.resolved, backfilled.refreshed, backfilled.unverified, backfilled.unresolved, backfilled.ineligible, backfilled.measured );
}

// Fold ONE accepted finding into the ack ledger `acks`, then prove the re-score formula agrees with the live one. `cidByKey`
// is the healing pre-pass's content-id index; `scopeSpec` is the --scope this run names (nullptr: none, so an existing row
// keeps its `by`); `reason` is --quality-ack's text (empty: an existing row keeps its reason).
void acceptFinding( gtl::btree_map<std::string, rw::quality::AckRecord>& acks, const gtl::btree_map<std::uint64_t, std::uint64_t>& cidByKey,
                    const rw::quality::Regression& r, const std::string* scopeSpec, std::string_view reason )
{
    using namespace rw;
    // P0.3: the ack IDENTITY is ackKindToken, not the bare kind — a zero-magnitude finding
    // (was==now==0: dead-code, api-surface tier A) acks per ORIGIN, so acking the never-gating
    // new-symbol row can no longer blank-check the gating contract-change row on the same symbol.
    const std::string   ackKind = quality::ackKindToken( r );
    quality::AckRecord& rec     = acks[ quality::ackMapKey( ackKind, r.key ) ];
    // R1 IDENTITY: stamp the finding's SCRUBBED CONTENT ID alongside the key, so this ack can
    // still be found after a move git records no rename for. Absent (0) for the two clone kinds —
    // their key is a member-SET hash with no single body behind it — and the row is then written
    // exactly as it is today. A REFRESH, not a preserve: re-acking a finding re-reads the body, so
    // the stored cid always describes the code as accepted, never as it was two edits ago.
    const auto          cidIt   = cidByKey.find( r.key );
    const std::uint64_t cid     = ( cidIt == cidByKey.end() ) ? 0u : cidIt->second;
    // P1.4 PROVENANCE: `by` follows the SAME rule the reason does one line down — set from this
    // run when this run supplies one, PRESERVED otherwise. A later scope-less re-ack therefore
    // refreshes the magnitude without erasing the record of who accepted the row originally,
    // which is the only reading under which the foreign-ack sweep means anything.
    // REASON CLOBBER FIX (round 2026-08-29): a re-ack that supplies a DIFFERENT reason no longer
    // overwrites the row's existing one outright — composeAckReason folds it in as
    // "<new> | prior: <old>" (capped at one hop; a no-op when the reason is unchanged), so a
    // shared row re-acked by unrelated sessions keeps both justifications instead of the last
    // writer silently erasing the one before it. See quality.h's composeAckReason for the rule.
    // RE-SCORE PROVENANCE: was/now/facet/path/line are a REFRESH, not a preserve, same posture as
    // cid= above — a re-ack re-reads the finding, so the stored triple always describes the row AS
    // JUST ACCEPTED, never as it was some earlier run. See AckRecord's doc comment for what each
    // one is and why a later run can re-score from them alone.
    rec = quality::AckRecord{ ackKind, r.key, std::max( rec.ackNow, r.now ), cid,
                              scopeSpec != nullptr ? *scopeSpec : rec.by,
                              r.was, r.now, r.facet, r.path, r.line, quality::AckProvenance::Measured,
                              reason.empty() ? rec.reason : quality::composeAckReason( rec.reason, std::string( reason ) ) };
    // SELF-CHECK, not a one-off test: every magnitude-bearing ack proves that the TABLE-DRIVEN
    // re-score formula agrees with the LIVE one on the row it just built. NOT a full round trip —
    // rescoreAckRecord runs here on the in-memory `rec` directly; it never goes through
    // renderAckRecords/readAckRecords, so this does not exercise the ledger's text grammar (order-
    // tolerant token parsing, splitAckLocator, the takeAckNamedToken family) at all — that half of
    // the contract is what qackconcurrencycheck.sh's grammar arm (2) and byte-identity arm (7) pin
    // instead, over the actual file. What THIS catches: rescoreNumericMajor's kMaterialityBars
    // lookup (by kind name) silently drifting from the kMaterialityBars row perSymbolKind is handed
    // by index (computeDelta; the static_assert beside the table pins the order) — two ways
    // to reach the same constants that a future edit could break in only one place. A drift there means the live
    // formula (numericRegressionIsMajor, via perSymbolKind) and the re-score formula
    // (rescoreNumericMajor) have silently diverged — see quality.h's MaterialityBar table, the one
    // place both are meant to agree. ENSURES, not ASSUME: this is this function's OWN postcondition
    // on the row it just built, not a fact something else already guarantees.
    const std::optional<bool> rescored      = quality::rescoreAckRecord( rec );
    const bool                rescoreAgrees = !rescored.has_value() || *rescored == !r.isMinor;   // plain bool, so the promise below is a bare accessor-free read
    ENSURES( rescoreAgrees,
             "ack provenance re-score (in-memory, not a ledger round trip) must reproduce the just-computed severity" );
}

// An --ack-only that matched NO finding: refused with exit 1, and nothing accepted.
// M1 FOLLOW-UP (round train-18, rv-ack-provenance-backfill.md): this refusal used to discard the backfill unconditionally —
// `backfillCloneAckProvenance` already mutated `acks` in memory, but returning without ever calling writeAckRecords threw
// that healing away, so a rubber-stamp-guarded --ack-only that (correctly) refused to accept anything ALSO silently un-did
// an otherwise-independent repair to the ledger's provenance. Same canonical-bytes rule H10's ackNothingToAccept applies
// when there is nothing to accept at all: a ledger already equal to its own canonical bytes is left untouched (no spurious
// diff); a non-canonical one — including one this run's backfill just healed — is rewritten and the run says so. This
// never accepts a finding and the refusal's exit code is unchanged.
int refuseUnmatchedAckOnly( std::string_view ackOnly, const std::string& acksFile,
                            const gtl::btree_map<std::string, rw::quality::AckRecord>& acks, std::size_t findingCount )
{
    using namespace rw;
    const bool nonCanonical = !acks.empty()
        && quality::renderAckRecords( acks ) != docparse::detail::readRegularFile( "the quality-acks ledger", acksFile ).value_or( std::string() );
    if( !nonCanonical )
    {
        rw::emitTo( stderr, "ripwire: --ack-only={} matched none of the {} finding(s) — nothing written\n", ackOnly, findingCount );
        return 1;
    }
    // A failed heal is said, not folded into "nothing written" (CodeRabbit on #331): the same "could not write"
    // ackNothingToAccept prints for the same failure. writeAckRecords has already DISCLOSEd on its answerRefused sink; the
    // exit code is 1 either way.
    if( !quality::writeAckRecords( acksFile, acks ) )
    {
        rw::emitTo( stderr, "ripwire: --ack-only={} matched none of the {} finding(s) — nothing accepted; could not write {} "
                              "(it was not in canonical form, and re-serialising it failed)\n",
                      ackOnly, findingCount, acksFile.c_str() );
        return 1;
    }
    rw::emitTo( stderr, "ripwire: --ack-only={} matched none of the {} finding(s) — nothing accepted, but {} was not in canonical form "
                          "(ack provenance backfill / legacy rows) and has been re-serialised\n",
                  ackOnly, findingCount, acksFile.c_str() );
    return 1;
}

// What one --quality-ack run counted, for writeAcceptedAcks's report.
struct QdAckTally
{
    std::size_t findings     = 0;       // visible findings this run could accept
    std::size_t alreadyAcked = 0;       // suppressed by an earlier ack (acked=)
    std::size_t accepted     = 0;
    std::size_t skipped      = 0;       // visible but not selected by --ack-only
    bool        narrowed     = false;   // --ack-only was given
};

// Rewrite the ledger with this run's accepted findings and say what was written. Returns the exit code.
int writeAcceptedAcks( const std::string& acksFile, const gtl::btree_map<std::string, rw::quality::AckRecord>& acks, const QdAckTally& tally,
                       const rw::quality::Scope& scope, std::size_t outOfScopeCount )
{
    using namespace rw;
    if( !quality::writeAckRecords( acksFile, acks ) )
    {
        rw::emitTo( stderr, "ripwire: could not write {}\n", acksFile.c_str() );
        return 1;
    }
    if( tally.narrowed )
    {
        rw::emitTo( stderr, "ripwire: acknowledged {} of {} finding(s) ({} left UNACKED by --ack-only, {} already acked) → {}\n",
                      tally.accepted, tally.findings, tally.skipped, tally.alreadyAcked, acksFile.c_str() );
    }
    else
    {
        rw::emitTo( stderr, "ripwire: acknowledged {} finding(s) ({} already acked) → {}\n", tally.findings, tally.alreadyAcked, acksFile.c_str() );
    }
    // P1 — the skip is DISCLOSED, never silent: the count of rows this ack deliberately did not
    // touch is the whole reason the caller passed a scope, and a quiet success would leave them
    // believing the ledger now covers the report they were looking at.
    if( scope.active() && outOfScopeCount != 0 )
    {
        rw::emitTo( stderr, "ripwire: {} finding(s) OUT OF SCOPE for --scope={} were left unacked — not yours to accept "
                              "(they are still in the report, under the out-of-scope element)\n",
                      outOfScopeCount, scope.spec.c_str() );
    }
    return 0;
}

// --ack-only over merged clone rows: the original rows whose merged display row (mergeOverlappingCloneRows) it matches.
// The rows themselves stay unmerged, so each is acked under its own key.
std::vector<char> ackOnlyMergedRows( std::string_view ackOnly, DeltaBasis& basis, const rw::Graph& judgedGraph, const rw::IngestResult& judgedIndex )
{
    rw::quality::CloneOverlapSelection overlap{ .matches = [ & ]( const rw::quality::Regression& r, const std::string& sym )
    {
        return ackOnlySelects( ackOnly, r, /*inScope=*/true, rw::quality::displaySym( sym, basis.deltaRoot ) );
    } };
    if( !ackOnly.empty() )
    {
        rw::quality::mergeOverlappingCloneRows( basis.regs, basis.facts, judgedGraph, judgedIndex, basis.deltaRoot, rw::quality::kAllKinds, &overlap );
    }
    return std::move( overlap.rows );
}

// WRITE ACKS — the --quality-ack arm: fold the VISIBLE findings --ack-only selects into the ledger (basis.acks, then the
// file) instead of printing the report. Returns the exit code.
int runQualityAckWrite( const rw::Config& cfg, const rw::quality::Scope& scope, const QdPartition& part, DeltaBasis& basis,
                        const std::string& acksFile )
{
    using namespace rw;
    const std::string_view ackOnly  = cfg.qualityAckOnly;
    const auto             selected = [ & ]( const quality::Regression& r, bool inScope ) { return ackOnlySelects( ackOnly, r, inScope ); };

    // P1 — THE RUBBER-STAMP GUARD (refuseForeignAckSelection owns the rule and the message).
    if( const std::optional<int> refused = refuseForeignAckSelection( cfg, scope, part.outOfScope, basis.deltaRoot, selected ) )
    {
        return *refused;
    }

    // THE LEGACY-ACK BACKFILL, run on the map this process already holds the write lock over and
    // BEFORE this run's own acks are folded in, so a row healed here can still be overwritten by a
    // live measurement of the same finding in the loop below — measured always beats reconstructed,
    // and ordering is what guarantees it rather than a check. It runs even when this run accepts
    // NOTHING: healing the ledger's provenance is the same class of forward repair the identity
    // remap already performs on every ack, and H10's ackNothingToAccept re-renders and notices.
    // quality::backfillCloneAckProvenance owns the rule, what it refuses to touch, and why.
    discloseAckBackfill( quality::backfillCloneAckProvenance( basis.acks, basis.notes.cloneIdioms ) );

    const std::string* const scopeSpec = scope.active() ? &scope.spec : nullptr;
    QdAckTally               tally{ .findings = basis.regs.size(), .alreadyAcked = part.ackedCount, .narrowed = !ackOnly.empty() };
    for( std::size_t i = 0; i < basis.regs.size(); ++i )
    {
        const quality::Regression& r = basis.regs[i];
        if( ( part.ackOnlyMerged.empty() || !part.ackOnlyMerged[i] ) && !selected( r, /*inScope=*/true ) )
        {
            ++tally.skipped;
            continue;
        }
        ++tally.accepted;
        acceptFinding( basis.acks, basis.healing.cids.cidByKey, r, scopeSpec, cfg.qualityAckReason );
    }
    if( tally.accepted == 0 && tally.narrowed )
    {
        return refuseUnmatchedAckOnly( ackOnly, acksFile, basis.acks, tally.findings );
    }
    // H10: nothing to accept — leave a canonical ledger alone, heal a non-canonical one (ackNothingToAccept)
    if( basis.regs.empty() )
    {
        return ackNothingToAccept( acksFile, basis.acks, scope, part.outOfScope.size() );
    }
    return writeAcceptedAcks( acksFile, basis.acks, tally, scope, part.outOfScope.size() );
}

// r26 ORIGIN SPLIT — three counts over the VISIBLE (post-ack) findings, one pass:
//   minor      — the materiality tier (unchanged axis).
//   newSymbol  — findings that exist only because the code is NEW (quality.h's origin axis).
//   gating     — the EXIT PREDICATE (quality::rowGates): major AND preexisting-worse, or a defect-shape
//                format-arity row of any origin. Emitted as gating= so the header alone tells you
//                the exit code (it used to be "regressions > minor").
// preexisting-worse = regressions − new-symbol by construction (the axis is a partition), so the two
// header counters always sum to regressions= — an invariant the gate asserts.
struct QdCounts
{
    std::size_t minor = 0, newSymbol = 0, gating = 0, preexisting = 0;
};
QdCounts countQdRows( const std::vector<rw::quality::Regression>& regs )
{
    QdCounts c;
    for( const rw::quality::Regression& r : regs )
    {
        c.minor     += r.isMinor ? 1 : 0;
        c.newSymbol += r.isNewSymbol ? 1 : 0;
        c.gating    += rw::quality::rowGates( r ) ? 1 : 0;
    }
    c.preexisting = regs.size() - c.newSymbol;
    return c;
}

// The finished comparison every report step reads, READ-ONLY: the floor and the delta (basis), the range form's trees
// (refs), the scope and what the partition and the ratchet decided. Built once, after the last write to any of them.
// Every path and symbol downstream is spelled against basis.deltaRoot rather than against `root` (DeltaBasis's header).
struct QdComparison
{
    const rw::Config&         cfg;
    const std::string&        root;
    const RefPairDelta&       refs;
    const DeltaBasis&         basis;
    const rw::quality::Scope& scope;
    const QdPartition&        part;
    const rw::IngestResult&   judgedIndex;     // the JUDGED tree's index: tree B in the range form, else the working tree
    bool                      refPair;         // the range form (--quality-delta=A..B)
    std::size_t               diffFileCount;   // P1.2: files the reserved diff token expanded to (0 = not used)
};

// Which spelling of a root disclosure an emitter wants.
enum class QdFormat : std::uint8_t
{
    Xml,
    Json
};

// One optional root disclosure of the --quality-delta answer, decided ONCE and spelled for both formats: `xml` is spliced
// into the root element, `json` into the top-level object. Both are empty when the fact is absent — absent means "never
// happened" or "not run", never 0. A field the JSON object has never carried keeps `json` empty.
struct QdRootField
{
    std::string xml, json;

    const std::string& in( QdFormat format ) const noexcept { return format == QdFormat::Xml ? xml : json; }
};

// A count as a root disclosure: ` name="N"` / `,"name":N` (rw::countField) when `present`, else absent.
QdRootField qdCountField( std::string_view name, std::size_t count, bool present )
{
    return present ? QdRootField{ rw::countField( name, count, /*json=*/false ), rw::countField( name, count, /*json=*/true ) } : QdRootField{};
}

// Every root disclosure, each built once (qdRootFieldsOf). `stale` and `registerMacroExcluded` sit between the fixed
// counts; the rest form the root's tail in qdRootTail's order.
struct QdRootFields
{
    // qd-memory-degrade: stale= and register-macro-excluded= are absent (never 0) when their pass did not run
    QdRootField stale, registerMacroExcluded;
    QdRootField at;                      // at=: commit+dirty state; the range form omits it in XML and says null in JSON
    QdRootField rangeRefs;               // R-I: base_ref= target_ref= churn= (RefPairDelta::attrs / jsonAttrs)
    QdRootField identity;                // R1 IDENTITY: renames and acks re-filed by rename or content (quality::identityDisclosure)
    QdRootField scopeDisclosure;         // P1/P1.4: --scope, out-of-scope and foreign-ack counts (quality::scopeDisclosure)
    QdRootField configWarnings;          // F-13: .ripwire_config keys/names that did nothing
    QdRootField baselineAbsorbed;        // H11: debt the honored sidecar absorbed
    QdRootField baselineBadLines, acksBadLines;   // 2026-09-06: unparseable sidecar lines skipped (XML only, as always)
    QdRootField headBasis;               // #228: which basis produced a git-HEAD floor (absent = the archived HEAD tree)
    QdRootField declinedCallExcluded, valueRefExcluded;   // dead-code exemptions, absent at zero
    QdRootField kinds;                   // qd-memory-degrade: kinds not run, why, the replay, the peak (kindsDisclosure)
    QdRootField history;                 // hwh-fix4 (N1): history a gating kind could not read (unread_history=)
    QdRootField ratchet;                 // D4: the ratchet's reference point and what it could not read
    QdRootField shellCut;                // CR712-SHSTATUS-DEPTH: shell files whose defect-shape scan the nesting budget cut
    QdRootField unscannedLangs;          // CHECK-DEFAULTS: changed code files' languages defect-shape has no scanner for
    QdRootField apiUnread;               // API-SURFACE-LANGS: languages of changed definitions whose public surface api-surface does not read
    QdRootField coupling;                // QD-COUPLING: coupling_unread_for_lang= coupling_base= coupling_class_* (quality::coupling_kind::rootAttrs)
};

// The root's tail in one order for both formats. `foldAttrs` (XML only) is the stale fold's stale_by_kind=/stale_next=,
// which sits between the exclusion counts and the kinds disclosure.
std::string qdRootTail( const QdRootFields& f, QdFormat format, std::string_view foldAttrs )
{
    std::string out;
    for( const QdRootField* field : { &f.at, &f.rangeRefs, &f.identity, &f.scopeDisclosure, &f.configWarnings, &f.baselineAbsorbed,
                                      &f.baselineBadLines, &f.acksBadLines, &f.headBasis, &f.declinedCallExcluded, &f.valueRefExcluded } )
    {
        out += field->in( format );
    }
    out += foldAttrs;
    for( const QdRootField* field : { &f.kinds, &f.history, &f.ratchet, &f.shellCut, &f.unscannedLangs, &f.apiUnread, &f.coupling } )
    {
        out += field->in( format );
    }
    return out;
}

// Everything one --quality-delta answer renders, computed before the format is chosen (computeQdReport): the JSON and XML
// emitters read only this and the comparison it points at, so the two formats cannot disagree about a fact.
struct QdReport
{
    const QdComparison&                         c;
    std::vector<rw::quality::StaleAck>          staleAcks;
    std::vector<rw::quality::StaleAck>          saRows;             // stale + foreign acks: the one <sa> / "sa" list
    QdCounts                                    counts;
    std::size_t                                 baselineAbsorbed = 0;
    rw::quality::RegisterMacroConfigDiagnostics configDiag;         // its stderr lines are emitQdStderrLines'
    KindsDisclosure                             kd;
    QdRootFields                                root;

    // The exit code every rendering returns (qualityDeltaExit): r26 — only a PREEXISTING-worse AND major regression gates
    // (== gating=); a changed-files answer, or one whose gating history could not be read, is partial.
    int exitCode() const noexcept { return qualityDeltaExit( counts.gating, c.refs.degraded || c.basis.notes.historyUnread.any() ); }
};

// Every root disclosure of `rep`, each decided here once for both formats.
QdRootFields qdRootFieldsOf( const QdReport& rep )
{
    using namespace rw;
    const QdComparison& c     = rep.c;
    const DeltaBasis&   basis = c.basis;
    const bool          deadRan = quality::kindSelected( c.refs.kinds, "dead-code" );   // dead-code's side counts exist only when it ran
    const auto          fromPair = []( std::pair<std::string, std::string> p ) { return QdRootField{ std::move( p.first ), std::move( p.second ) }; };
    std::vector<char>   esc;
    QdRootFields        f;
    f.stale                 = qdCountField( "stale", rep.staleAcks.size(), !c.refs.degraded );
    f.registerMacroExcluded = qdCountField( "register-macro-excluded", basis.notes.dead.registerMacroExcluded, deadRan );
    // R-I: the range form's list was not computed "at" any working-tree state — base_ref= and target_ref= are its anchor, so
    // XML omits at= and JSON says null (never a fake sha); a non-git root is null too.
    const std::string atValue = c.refPair ? std::string() : gitstamp::stampAt( c.root );
    f.at                    = { atValue.empty() ? std::string() : " at=\"" + atValue + "\"",
                                ",\"at\":" + ( atValue.empty() ? std::string( "null" ) : "\"" + atValue + "\"" ) };
    f.rangeRefs             = { c.refs.attrs, c.refs.jsonAttrs };
    f.identity              = fromPair( quality::identityDisclosure( basis.healing ) );
    f.scopeDisclosure       = fromPair( quality::scopeDisclosure( c.scope, c.part.outOfScope.size(), c.part.scopedOutGating, c.part.foreignAcks.size(), c.diffFileCount ) );
    f.configWarnings        = qdCountField( "config-warnings", rep.configDiag.total(), rep.configDiag.total() != 0 );
    f.baselineAbsorbed      = qdCountField( "baseline_absorbed", rep.baselineAbsorbed, rep.baselineAbsorbed != 0 );
    f.baselineBadLines      = { qdCountField( "baseline_bad_lines", basis.baseSel.sidecarBadLines, basis.baseSel.sidecarBadLines != 0 ).xml, {} };
    f.acksBadLines          = { qdCountField( "acks_bad_lines", basis.acksBadLines, basis.acksBadLines != 0 ).xml, {} };
    if( basis.headBasis != nullptr )
    {
        f.headBasis = { std::string( " head_basis=\"" ) + basis.headBasis + "\"", std::string( ",\"head_basis\":\"" ) + basis.headBasis + "\"" };
    }
    f.declinedCallExcluded  = qdCountField( "declined-call-excluded", basis.notes.dead.declinedCallExcluded, basis.notes.dead.declinedCallExcluded != 0 );
    f.valueRefExcluded      = qdCountField( "value-ref-excluded", basis.notes.dead.valueRefExcluded, basis.notes.dead.valueRefExcluded != 0 );
    f.kinds                 = { rep.kd.xml, rep.kd.json };
    f.history               = fromPair( quality::historyUnreadDisclosure( basis.notes.historyUnread ) );
    f.ratchet               = { quality::ratchetAttrsXml( basis.notes.ratchet, [ & ]( std::string_view s ) { return std::string( escapeXml( s, esc ) ); } ),
                                quality::ratchetAttrsJson( basis.notes.ratchet ) };
    f.shellCut              = qdCountField( "shell_cut", basis.notes.shellCut, basis.notes.shellCut != 0 );
    // CHECK-DEFAULTS (audit U1): read only when defect-shape ran — a selection without it already names it in kinds_skipped=
    if( quality::kindSelected( c.refs.kinds, "defect-shape" ) )
    {
        const std::string langs = c.refPair ? quality::unscannedLangsOf( basis.changedPaths, c.refs.target().ing, c.refs.target().root )
                                            : quality::worktreeUnscannedLangs( basis.changedPaths, c.judgedIndex, c.cfg.rootPath, basis.treeIsHead );
        if( !langs.empty() )
        {
            f.unscannedLangs = { " unscanned_langs=\"" + langs + "\"", ",\"unscanned_langs\":\"" + langs + "\"" };
        }
    }
    if( basis.notes.api.unread != 0 )
    {
        const std::string langs = publicapi::unreadLangList( basis.notes.api.unread );
        f.apiUnread = { " api-unread=\"" + langs + "\"", ",\"api-unread\":\"" + langs + "\"" };
    }
    f.coupling              = fromPair( quality::coupling_kind::rootAttrs( basis.notes.coupling, [ & ]( std::string_view s ) { return std::string( escapeXml( s, esc ) ); } ) );
    return f;
}

// COMPUTE — the counts, the <sa> rows and every root disclosure of one answer. Prints nothing: its stderr lines are
// emitQdStderrLines'. `staleAcks` are the ledger rows the judged tree no longer supports (the caller computes them, since
// the bare form's snapshot writes the shared facts).
QdReport computeQdReport( const QdComparison& c, std::vector<rw::quality::StaleAck> staleAcks, const std::string& baselineFile )
{
    PROFILE_SCOPE_DESCRIBE( "qd verb: computeQdReport" );
    using namespace rw;
    QdReport rep{ .c = c, .staleAcks = std::move( staleAcks ) };
    // P1.4 — the <sa> family now carries THREE whys, and the third is counted SEPARATELY: stale= means
    // "this ack no longer applies", and a foreign ack applies fine — it is the SESSION that was wrong,
    // not the target. Merging the rows into one list keeps the two emitters from growing a second loop
    // each; keeping the COUNTS apart keeps stale= meaning what it has always meant.
    rep.saRows = rep.staleAcks;
    rep.saRows.insert( rep.saRows.end(), c.part.foreignAcks.begin(), c.part.foreignAcks.end() );
    // M21(a): name the rows the tree can still name, against the SAME tree computeStaleAcks judged
    // (tree B in the ref-pair form) — naming a stale ack after the working tree would print an identity
    // the verdict was never computed from. Costs one walk over the judged symbols, and only when there are rows.
    quality::stampStaleAckIdentity( rep.saRows, c.judgedIndex, c.refPair ? std::string_view( c.refs.target().root ) : std::string_view( c.cfg.rootPath ) );

    rep.counts = countQdRows( c.basis.regs );
    // H11 — the absorbed-debt stamp on the honored sidecar, or 0. Read ONLY when the sidecar is the floor
    // in force: on the git-HEAD and ref-pair floors there is no pin whose contents could have absorbed
    // anything, and printing a 0 there would define an attribute about a file this run did not use.
    rep.baselineAbsorbed = ( c.basis.baseSel.marker == std::string_view( "sidecar" ) ) ? quality::readBaselineAbsorbed( baselineFile ) : 0;
    // F-13 — the .ripwire_config diagnosis. #387: the inert-name test reads the JUDGED tree's index, which in the ref-pair
    // form is tree B — the working tree is not indexed there at all (runQualityDeltaRangeBeforeIngest).
    // qd-memory-degrade: not over a changed-files index, which cannot tell an inert name from one the tree defines (also_skipped=)
    rep.configDiag = c.refs.degraded ? quality::RegisterMacroConfigDiagnostics{} : quality::diagnoseRegisterMacroConfig( c.judgedIndex, c.root );
    // qd-memory-degrade: the kinds this answer did not run, why, and the replay — plus the peak, read once now that the
    // comparison is done (kindsDisclosure).
    rep.kd   = kindsDisclosure( c.cfg, c.refs, c.basis, c.refPair );
    rep.root = qdRootFieldsOf( rep );
    return rep;
}

// The human channel's lines of one answer, in the order they have always printed, before stdout is written: a stdout
// answer that is partial, ran past the memory limit or gates says so first on the channel a human reads.
void emitQdStderrLines( const QdReport& rep )
{
    using namespace rw;
    const QdComparison& c = rep.c;
    if( std::getenv( "RIPWIRE_STATS" ) )   // QD-ENVOY-TIME cost bound: Type-3 passes this call ran (test/qdtype3oncecheck.sh)
    {
        rw::emitTo( stderr, "ripwire: quality-passes type3_runs={} type3_pairs={}\n", gType3PassRuns.load( std::memory_order_relaxed ),
                    gType3PassPairs.load( std::memory_order_relaxed ) );
        const quality::QdPassRunCounts& runs = quality::qdPassRuns();   // QD-PASS-ONCE cost bound (test/qdpassoncecheck.sh): whole-tree passes this process ran
        rw::emitTo( stderr, "ripwire: quality-pass-runs keys={} code_loc={} public_api={} body_hash={} defect_sites={} coupling={} macro_ids={} dead_evidence={}\n",
                    runs.keys.load( std::memory_order_relaxed ), runs.codeLoc.load( std::memory_order_relaxed ), runs.publicApi.load( std::memory_order_relaxed ),
                    runs.bodyHash.load( std::memory_order_relaxed ), runs.defectSites.load( std::memory_order_relaxed ), runs.coupling.load( std::memory_order_relaxed ),
                    runs.macroIds.load( std::memory_order_relaxed ), runs.deadEvidence.load( std::memory_order_relaxed ) );
        const quality::FileWalkCounts& walk = quality::fileWalkCounts();   // QD-SPEED-2 (test/qdfilewalkcheck.sh): the per-file walks this process ran
        rw::emitTo( stderr, "ripwire: quality-file-walk walks={} files_read={} workers={}\n", walk.walks.load( std::memory_order_relaxed ), walk.filesRead.load( std::memory_order_relaxed ),
                    walk.workers.load( std::memory_order_relaxed ) );
    }
    if( rep.counts.gating == 0 && c.basis.notes.historyUnread.any() )
    {
        rw::emitTo( stderr, "ripwire: --quality-delta: not a clean pass - git history a gating kind needs could not be read ({}; a partial clone "
                            "does not download it), so a gating row may be missing: exit 6\n", rep.root.history.xml.substr( 1 ).c_str() );
    }
    emitRegisterMacroConfigWarnings( rep.configDiag );   // F-13: the specific keys and names, never guessed at in the attribute
    emitMemoryLines( rep.kd, c.refs );
    // P2.5 — one stderr line NAMING the gating finding, in --token-budget's style ("ripwire: --token-budget
    // exceeded: est_tokens=… > budget=…"). stdout is the machine artifact and a caller that only checks
    // `$?` gets a number with no subject; this puts the WHICH on the channel a human reads, without
    // touching the XML contract. Names the first gating row in the already-sorted list (deterministic).
    // §A4 (minor): emitted BEFORE the format fork — the line is about the EXIT CODE, which both formats share, so it
    // belongs to neither (under --json the fork used to return first, and a script reading `$?` got no subject).
    emitQdGatingLine( c.basis.regs, rep.counts.gating, c.basis.deltaRoot );
    if( rep.counts.gating != 0 && !c.cfg.qualityAck && c.cfg.qualityAckReason.empty() )
    {
        emitQdAckHintLine( c.basis.regs, c.basis.deltaRoot );   // ACK-ONLY-DISCOVERY (#1027)
    }
}

// ── the ROW MODEL: one --quality-delta row's printed facts, decided once for the XML and JSON emitters ─────────────────
// P1: both formats print the in-scope rows and the disclosed out-of-scope rows with this one model — a disclosed row
// carries the identical attribute set, because nothing about a finding changes by belonging to someone else. `gating` is
// the one difference: an out-of-scope row is not what the exit code fires on, and claiming gating on it would contradict
// the header's own gating counter inside the same document.
struct QdRowModel
{
    // duplication carries a member LIST (members=) + token count; dead-code and an api-surface row whose counts did not
    // change are sym-only; every other kind carries was/now.
    // B10.2e: api-surface carries two shapes — a brand-new/newly-public symbol (was=now=0, no param comparison to show)
    // and a param-count contract-change (was/now = the real counts). was/now print whenever they differ from each other,
    // so the contract-change case's was=/now= is visible while the new-symbol case's meaningless was="0" now="0" is
    // omitted, matching its old sym-only shape.
    enum class RowShape : std::uint8_t { Members, SymOnly, WasNow };
    RowShape    shape     = RowShape::WasNow;
    std::string sym;                   // quality::displaySym, unescaped: members= for Members, sym= otherwise
    bool        gating    = false;     // P2.5: the exit predicate (quality::rowGates), stated per row; never on a disclosed row
    // B10.2 — the optional classification facet: its attribute NAME is chosen by kind (quality::facetAttrName, the ONE
    // kind→name table for every emitter, MCP included); r.facet carries only the VALUE. nullptr = no facet attribute.
    const char* facetName = nullptr;
    // r26 — the ORIGIN axis (quality::originValue): present only on new-symbol rows (absent = preexisting-worse), the same
    // "mark the exception" convention sev= uses. origin= is what the exit gate reads.
    const char* origin    = nullptr;
};
QdRowModel qdRowModel( const rw::quality::Regression& r, bool gatingAllowed, std::string_view deltaRoot )
{
    using namespace rw;
    QdRowModel m;
    m.shape     = r.kind == "duplication" ? QdRowModel::RowShape::Members
                : ( r.kind == "dead-code" || ( r.kind == "api-surface" && r.was == r.now ) ) ? QdRowModel::RowShape::SymOnly
                                                                                               : QdRowModel::RowShape::WasNow;
    m.sym       = quality::displaySym( r.sym, deltaRoot );
    m.gating    = gatingAllowed && quality::rowGates( r );
    m.facetName = r.facet.empty() ? nullptr : quality::facetAttrName( r.kind );
    m.origin    = quality::originValue( r );
    return m;
}

// P3 (L7, nextverb.h): a GATING row hands the agent the body to fix — --expand=FILE:NAME (the file-qualified selector, so
// a same-named symbol elsewhere cannot answer). The name is the sym key's last :: segment. Only the sym-carrying shapes ask:
// a Members row (duplication) names a SET and has no single body to open; nor does new-clone-of-reused-helper, whose sym= is
// the same member list (CR721: its "last :: segment" was "a | b", and p= belongs to the first member). Nor does a
// FILE-anchored defect-shape row (top-level code: sym= is the path, and --expand=FILE:FILE matches no symbol). Empty when
// the row offers no body.
std::string qdExpandNextAttr( const rw::quality::Regression& r, const QdRowModel& m )
{
    if( !m.gating || !rw::quality::rowShowsLocator( r ) || r.kind == "new-clone-of-reused-helper" || ( r.kind == "defect-shape" && r.sym == r.path ) )
    {
        return std::string();
    }
    const std::size_t sep  = r.sym.rfind( "::" );
    const std::string bare = sep == std::string::npos ? r.sym : r.sym.substr( sep + 2 );
    return rw::nextAttrXml( rw::nextFlag( "--expand=", r.path + ":" + bare ) );
}

// One XML <r> row. The attribute order is the contract every gate reads: kind/sym (or members/tokens), was/now with bar=,
// then sev= facet= origin= and the P2.5 pair p= gating= (appended after every pre-r27 attribute), then the per-kind tail.
// `ex` is the document's XML escaper.
template<class Escape>
void emitQdXmlRow( std::FILE* out, const rw::quality::Regression& r, const QdRowModel& m, const Escape& ex )
{
    using namespace rw;
    // sev="minor" marks a below-materiality delta (never gates); absent = major.
    std::string common = r.isMinor ? " sev=\"minor\"" : "";
    if( m.facetName != nullptr )
    {
        common += std::string( " " ) + m.facetName + "=\"" + ex( r.facet ) + "\"";   // escaped: a ratchet facet is a tag name
    }
    if( m.origin != nullptr )
    {
        common += std::string( " origin=\"" ) + m.origin + "\"";
    }
    // P2.5 — p="path:line": sym= is a canonical id whose display tail is often a bare one-letter local (`sym="cc"`), i.e.
    // ungreppable. Omitted, never faked, when no locator was resolvable. gating="1" marks exactly the rows the header's
    // gating= counts — until r27 a gating row was identifiable only by the ABSENCE of sev="minor" and origin=.
    if( rw::quality::rowShowsLocator( r ) )
    {
        common += " p=\"" + ex( r.path ) + ":" + std::to_string( r.line ) + "\"";
    }
    common += m.gating ? " gating=\"1\"" : "";
    switch( m.shape )
    {
        case QdRowModel::RowShape::Members:
            rw::emitTo( out, "<r kind=\"duplication\" members=\"{}\" tokens=\"{}\"{}{}{}/>", ex( m.sym ), r.now, common,
                        quality::cloneRowAttrs( r, /*json=*/false ) + quality::cloneLocationAttrs( r, /*json=*/false, ex ), quality::tangleRowAttrs( r, /*json=*/false, ex ) );   // QD-IDIOM-ELEMTYPE: why= when the operand path demoted it
            return;
        case QdRowModel::RowShape::SymOnly:
            rw::emitTo( out, "<r kind=\"{}\" sym=\"{}\"{}{}/>", r.kind, ex( m.sym ), common, qdExpandNextAttr( r, m ) );
            return;
        case QdRowModel::RowShape::WasNow:
            // P8 (L7): bar= is the threshold beside the number it judges, on the four numeric kinds (quality.h's
            // kCcxBar/kLocBar/kNestBar/kParamBar), so was=/now= read without the legend. QD-ENTRY-CEILING: ceiling= is the
            // ceiling a NEW function reached, beside the gating= it causes; QD-UNCHECKED-STATUS: call= is the call whose
            // status a defect-shape unchecked-status row drops; QD-TANGLE: why= / fix= / locals=. All present-only.
            rw::emitTo( out, "<r kind=\"{}\" sym=\"{}\" was=\"{}\" now=\"{}\"{}{}{}{}{}{}{}/>", r.kind, ex( m.sym ),
                        quality::rowValueText( r, r.was ), quality::rowValueText( r, r.now ), qdBarAttrOf( r.kind ), common,
                        r.ceiling != 0 ? " ceiling=\"" + std::to_string( r.ceiling ) + "\"" : std::string(), presentXmlAttr( "call", r.call, ex ),
                        qdExpandNextAttr( r, m ), quality::cloneRowAttrs( r, /*json=*/false ) + quality::cloneLocationAttrs( r, /*json=*/false, ex ), quality::tangleRowAttrs( r, /*json=*/false, ex ) );
            return;
    }
}

// One JSON row object: the keys mirror the XML attribute names, in the order the --json contract has always used.
void emitQdJsonRow( std::FILE* out, const rw::quality::Regression& r, const QdRowModel& m )
{
    using namespace rw;
    rw::emitTo( out, "{{\"kind\":\"{}\"", jsonStr( r.kind ) );
    if( m.shape == QdRowModel::RowShape::Members )
    {
        rw::emitTo( out, ",\"members\":\"{}\",\"tokens\":{}", jsonStr( m.sym ), r.now );
    }
    else
    {
        rw::emitTo( out, ",\"sym\":\"{}\"", jsonStr( m.sym ) );
    }
    if( m.shape == QdRowModel::RowShape::WasNow )
    {
        rw::emitTo( out, ",\"was\":{},\"now\":{}", quality::rowValueText( r, r.was ), quality::rowValueText( r, r.now ) );
    }
    if( rw::quality::rowShowsLocator( r ) )
    {
        rw::emitTo( out, ",\"p\":\"{}:{}\"", jsonStr( r.path ), r.line ); // P2.5 locator
    }
    rw::emitRaw( out, m.gating ? ",\"gating\":true" : "" );   // P2.5 — the exit predicate, stated per row
    rw::emitRaw( out, r.isMinor ? ",\"sev\":\"minor\"" : "" );
    if( m.facetName != nullptr )
    {
        rw::emitTo( out, ",\"{}\":\"{}\"", m.facetName, jsonStr( r.facet ) );
    }
    if( m.origin != nullptr )
    {
        rw::emitTo( out, ",\"origin\":\"{}\"", m.origin ); // absent = preexisting-worse (mirrors the XML)
    }
    if( r.ceiling != 0 )
    {
        rw::emitTo( out, ",\"ceiling\":{}", r.ceiling ); // QD-ENTRY-CEILING (mirrors the XML)
    }
    rw::emitRaw( out, presentJsonMember( "call", r.call ).c_str() );   // QD-UNCHECKED-STATUS (mirrors the XML)
    std::fputs( ( quality::cloneRowAttrs( r, /*json=*/true ) + quality::cloneLocationAttrs( r, /*json=*/true, []( std::string_view s ) { return jsonStr( s ); } ) ).c_str(), out );   // LAND-809 (mirrors the XML)
    std::fputs( quality::tangleRowAttrs( r, /*json=*/true, []( std::string_view s ) { return jsonStr( s ); } ).c_str(), out );   // QD-TANGLE (mirrors the XML)
    rw::emitRaw( out, "}" );
}

// A comma-separated run of JSON rows (the "r" array's body, or "oos"'s).
void emitQdJsonRows( std::FILE* out, const std::vector<rw::quality::Regression>& rows, bool gatingAllowed, std::string_view deltaRoot )
{
    bool first = true;
    for( const rw::quality::Regression& r : rows )
    {
        rw::emitRaw( out, first ? "" : "," );
        first = false;
        emitQdJsonRow( out, r, qdRowModel( r, gatingAllowed, deltaRoot ) );
    }
}

// RENDER, --json — same regressions, keys mirror the XML attr names (kind/sym/members/tokens/was/now/sev/churn/surface).
// jsonUnsupportedVerb already refused --quality-baseline/--quality-ack, so reaching here with cfg.json means the plain
// --quality-delta report. Every optional root member is the JSON spelling of a QdRootField. This is the document up to
// its stale rows: the root, "r" and "oos" (emitQdJsonDocument, after the stale fold, closes it).
void emitQdJsonDocumentHead( std::FILE* out, const QdReport& rep )
{
    using namespace rw;
    const QdComparison& c     = rep.c;
    const DeltaBasis&   basis = c.basis;
    rw::emitTo( out, "{{\"baseline\":\"{}\",\"regressions\":{},\"minor\":{},\"acked\":{}{},"
                 "\"preexisting-worse\":{},\"new-symbol\":{},\"gating\":{}{},\"api-new-surface\":{}{},\"r\":[",
                 jsonStr( basis.baseSel.marker ), basis.regs.size(), rep.counts.minor, c.part.ackedCount, rep.root.stale.json,
                 rep.counts.preexisting, rep.counts.newSymbol, rep.counts.gating, rep.root.registerMacroExcluded.json, basis.notes.api.newSurface,
                 qdRootTail( rep.root, QdFormat::Json, {} ) );
    emitQdJsonRows( out, basis.regs, /*gatingAllowed=*/true, basis.deltaRoot );
    rw::emitRaw( out, "]," );
    if( c.scope.active() )
    {
        // The JSON sibling of the XML out-of-scope element: a SEPARATE array, never a flag on a row
        // in "r", so a consumer that reads "r" and checks "gating" cannot accidentally count someone
        // else's debt as this run's. Emitted (possibly empty) whenever a scope was given, so its
        // absence means "no scope", never "no disclosed rows".
        rw::emitRaw( out, "\"oos\":[" );
        emitQdJsonRows( out, c.part.outOfScope, /*gatingAllowed=*/false, basis.deltaRoot );
        rw::emitRaw( out, "]," );
    }
}

// idea #11 — THE STALE FOLD. An answer folds its stale-ack rows to counts (stale= and stale_by_kind=), and stale_next= is
// the call that prints them; on a tree that IS its HEAD (head_basis="identity": the floor is this tree's own snapshot) with
// nothing else to disclose, the verdict is the whole answer when that saves a quarter of the bytes. The stale rows fold
// ALWAYS, whatever the saving (owner 12-06: "always fold stale acks"). Foreign-scope rows are never folded: they are about findings
// suppressed RIGHT NOW. Regression and out-of-scope rows are never folded either: stale acks never gate, so the rows an
// agent acts on stay whole beside the count (STALE-ACK-FOLD, 2026-12-06: on this repo's 5-commit range the 234 stale rows
// were 20 KB of a 25.7 KB answer whose 11 regression rows were 1.9 KB). --show-stale restores today's document byte for
// byte, so every folded row and attribute is one flag away (PROCESS rule 5).
struct QdStaleFold
{
    bool        verdictOnly = false;   // the identity-tree VERDICT: the root line alone (qdNothingElseToDisclose)
    std::string attrs;                 // stale_by_kind= + stale_next=, on the folded XML root
    std::string json;                  // the same two, as the "stale_by_kind"/"stale_next" members of the folded --json document
};

// The identity-tree verdict's precondition: a working-tree answer whose floor is this tree's own snapshot
// (head_basis="identity") with no scope, foreign or accepted ack, config warning, absorbed debt, new public surface,
// unreadable sidecar line, shell scan the nesting budget cut (shell_cut=, CR721), kind selection or unscanned language
// (CHECK-DEFAULTS) to disclose — so the root line alone
// loses nothing.
bool qdNothingElseToDisclose( const QdReport& rep )
{
    const QdComparison& c     = rep.c;
    const DeltaBasis&   basis = c.basis;
    return !c.refPair && basis.headBasis != nullptr && std::string_view( basis.headBasis ) == "identity" && basis.regs.empty()
        && !c.scope.active() && c.part.foreignAcks.empty() && c.part.ackedCount == 0 && rep.configDiag.total() == 0 && rep.baselineAbsorbed == 0
        && basis.notes.api.newSurface == 0 && basis.baseSel.sidecarBadLines == 0 && basis.acksBadLines == 0 && basis.notes.shellCut == 0
        && c.refs.kinds == rw::quality::kAllKinds && rep.root.unscannedLangs.xml.empty() && basis.notes.api.unread == 0
        && basis.deps.rows.empty() && basis.deps.unread == 0;
}

// The stale fold this answer ships (always; whether its identity-tree verdict PAYS is emitQdWithStaleFold's to measure), or
// nullopt when it has no stale ack or --show-stale was passed.
std::optional<QdStaleFold> qdStaleFold( const QdReport& rep )
{
    using namespace rw;
    const QdComparison& c = rep.c;
    if( c.cfg.showStale || rep.staleAcks.empty() )
    {
        return std::nullopt;
    }
    const std::string kinds  = quality::staleByKindValue( rep.staleAcks );   // shared with the MCP twin (lane lean2b)
    std::vector<char> esc;
    // A range replay names the two commits this answer compared (CR721), not the symbolic range: HEAD~1..HEAD followed after
    // HEAD moved would compare another pair. It carries the --quality-kinds selector too, so the replay lists the stale acks
    // of the kinds this answer counted and no others, in either form.
    std::string replay = c.refPair                         ? "--quality-delta=" + c.refs.baseSha + ".." + c.refs.targetSha
                       : !c.cfg.qualityDeltaRange.empty() ? "--quality-delta=" + c.refs.baseSha + ".."   // #1064: the A.. form, A resolved
                                                          : std::string( "--quality-delta" );
    if( !c.cfg.qualityKinds.empty() )
    {
        replay += " " + rw::nextFlag( "--quality-kinds=", c.cfg.qualityKinds );
    }
    if( c.scope.active() )
    {
        replay += " " + rw::nextFlag( "--scope=", c.cfg.qualityScope );
    }
    return QdStaleFold{ .verdictOnly = qdNothingElseToDisclose( rep ),
                        .attrs       = " stale_by_kind=\"" + std::string( escapeXml( kinds, esc ) ) + "\"" + rw::nextAttrXml( replay + " --show-stale", "stale_next" ),
                        .json        = "\"stale_by_kind\":\"" + jsonStr( kinds ) + "\"" + rw::nextFieldJson( replay + " --show-stale --json", "stale_next" ) };
}

// THE CHOOSER, both formats. Stale rows ALWAYS fold, whatever the saving (owner 12-06, "always fold stale acks": they never
// gate, and --show-stale is the one flag that prints them). The identity-tree VERDICT is a second collapse — it drops the
// header too — and keeps the margin rule that governs it (compactlegend.h foldPays, owner ruling 5): it ships only when it
// pays against the full document, else the stale-folded document does. `render( out, fold, verdict )` writes one whole
// document; a failed render falls back to the stale-folded document.
template<class Render>
void emitQdWithStaleFold( const std::optional<QdStaleFold>& fold, const Render& render )
{
    using namespace rw;
    if( !fold || !fold->verdictOnly )
    {
        render( stdout, fold ? &*fold : nullptr, /*verdict=*/false );
        return;
    }
    const Rendered full    = renderToString( [ & ]( std::FILE* f ) { render( f, nullptr, /*verdict=*/false ); } );
    const Rendered verdict = renderToString( [ & ]( std::FILE* f ) { render( f, &*fold, /*verdict=*/true ); } );
    if( !full.ok || !verdict.ok || !foldPays( verdict.text, full.text ) )   // compactlegend.h: the margin and why
    {
        render( stdout, &*fold, /*verdict=*/false );   // a failed render was DISCLOSEd by renderToString
        return;
    }
    std::fwrite( verdict.text.data(), 1, verdict.text.size(), stdout );
}

// The whole --json document over one FILE*. `fold` null renders every stale row as "sa"; otherwise "sa" carries only the
// foreign-scope rows (absent when there are none) and the fold's "stale_by_kind"/"stale_next" stand where the rest were —
// the MCP quality_delta twin's folded shape.
void emitQdJsonDocument( std::FILE* out, const QdReport& rep, const QdStaleFold* fold )
{
    using namespace rw;
    emitQdJsonDocumentHead( out, rep );
    const std::vector<quality::StaleAck>& served = fold != nullptr ? rep.c.part.foreignAcks : rep.saRows;
    if( fold == nullptr || !served.empty() )
    {
        std::fputs( quality::staleAcksJsonArray( served ).c_str(), out );   // L2 — "sa":[...], same taxonomy as the XML sa= rows
        rw::emitRaw( out, fold != nullptr ? "," : "" );
    }
    std::fputs( fold != nullptr ? fold->json.c_str() : "", out );
    std::fputs( quality::improvedJson( rep.c.basis.notes.improved, rep.c.basis.deltaRoot ).c_str(), out );   // QD-CREDIT-ROW (absent when none)
    std::fputs( quality::sectionJsonOf( rep.c.basis.notes.namesakes ).c_str(), out );   // Q4 (absent when no new function was judged)
    std::fputs( quality::sectionJsonOf( rep.c.basis.notes.asserts ).c_str(), out );   // Q3 (absent when no test was judged)
    std::fputs( quality::depsJson( rep.c.basis.deps ).c_str(), out );   // DEP-DELTA (absent when no manifest dependency changed)
    rw::emitRaw( out, "}" );
}

// RENDER, --json.
void emitQualityDeltaJson( const QdReport& rep )
{
    std::optional<QdStaleFold> fold = qdStaleFold( rep );
    if( fold )
    {
        fold->verdictOnly = false;   // --json has no verdict form: the stale fold is its only collapse
    }
    emitQdWithStaleFold( fold, [ & ]( std::FILE* out, const QdStaleFold* f, bool ) { emitQdJsonDocument( out, rep, f ); } );
}

// DONE-VERDICT (owner 12-07): the working-tree answer's first row says whether the change is done — pass, warn or block, and
// the ONE follow-up. It folds the two calls agents issued after this one in the measured 0.7.1 agent sessions (DONE-VERDICT card):
// the edit check of each changed public signature (the api-surface contract-change rows) and test-gate's tests to run, both
// read off the index and graph this answer already holds. The exit code is untouched: 2 still means gating=, nothing else.
struct QdDoneVerdict
{
    std::string_view level;                 // "pass" | "warn" | "block"
    std::size_t      gating          = 0;
    std::string      first;                 // block: the first gating row, "kind p:line" (emitQdGatingLine's row)
    std::size_t      contractChanges = 0;   // contract-change rows whose 1-hop callers were checked
    std::size_t      brokenCallers   = 0;   // their callers flagged incompatible (editCheckCallers' arity test)
    std::size_t      contractUnchecked = 0; // contract-change rows past kQdVerdictContractCap or with no single definition: never "pass"
    std::size_t      tests           = 0;   // test files that reach the change (test-gate's t rows) plus registered shell gates it obligates
    std::size_t      untested        = 0;   // impacted symbols no test reaches (test-gate's u rows)
    std::string      next;                  // the one pasteable follow-up, or empty
};

// The changed public signatures' callers, through the edit-check verb's own walk (editCheckOverloadSet + editCheckCallers):
// how many contracts were checked, how many of their callers are flagged, and the selector of the first broken one.
struct QdBrokenContracts
{
    std::size_t checked = 0, broken = 0, unchecked = 0;   // unchecked: past the cap, or no single definition the selector names
    std::string firstSelector, firstUnchecked;
};
inline constexpr std::size_t kQdVerdictContractCap = 8;   // a wider change is past the verdict's one-call reach: --edit-check per symbol

QdBrokenContracts qdBrokenContracts( const MainDispatch& d, const std::vector<rw::quality::Regression>& regs )
{
    using namespace rw;
    QdBrokenContracts out;
    for( const quality::Regression& r : regs )
    {
        if( r.kind != "api-surface" || r.facet != "contract-change" )
        {
            continue;
        }
        const std::size_t         sep      = r.sym.rfind( "::" );
        const std::string         selector = r.path.empty() ? std::string() : r.path + ":" + ( sep == std::string::npos ? r.sym : r.sym.substr( sep + 2 ) );
        const auto                unchecked = [ & ]
        {
            ++out.unchecked;   // a contract this row cannot vouch for: the verdict is never "pass" over it (contract_unchecked=)
            if( out.firstUnchecked.empty() ) { out.firstUnchecked = selector; }
        };
        if( selector.empty() || out.checked == kQdVerdictContractCap )
        {
            unchecked();
            continue;
        }
        const std::vector<NodeId> matches  = resolveAllByNameQualified( d.ing, selector );
        const auto                atLine   = std::find_if( matches.begin(), matches.end(), [ & ]( NodeId n ) { return d.ing.symbols[ n ].line == r.line; } );
        if( atLine == matches.end() && matches.size() != 1 )
        {
            unchecked();   // the row's definition is not the one a selector names: no caller count is claimed for it
            continue;
        }
        const NodeId              focus     = atLine != matches.end() ? *atLine : matches.front();
        const std::vector<NodeId> overloads = editCheckOverloadSet( d.ing, d.g, focus );
        EditCheckCalleeTest       callee( d.ing, d.ing.symbols[ focus ], overloads, d.g.provenSites );
        const auto [ callerIds, callerIncompatible ] = editCheckCallers( d.ing, d.g, overloads, callee );
        const std::size_t flagged = static_cast<std::size_t>( std::count_if( callerIds.begin(), callerIds.end(), [ & ]( NodeId c ) { return callerIncompatible[ c ] != 0; } ) );
        ++out.checked;
        out.broken += flagged;
        if( flagged != 0 && out.firstSelector.empty() )
        {
            out.firstSelector = selector;
        }
    }
    return out;
}

// block: the first gating row is the one action, so the folds (and their git child) wait for the fix round.
QdDoneVerdict qdBlockVerdict( const QdReport& rep )
{
    using namespace rw;
    const std::vector<quality::Regression>& regs = rep.c.basis.regs;
    const auto firstGating = std::find_if( regs.begin(), regs.end(), []( const quality::Regression& r ) { return quality::rowGates( r ); } );
    QdDoneVerdict v{ .level = "block", .gating = rep.counts.gating };
    if( firstGating != regs.end() )
    {
        v.first = firstGating->kind + ( firstGating->path.empty() ? std::string() : " " + firstGating->path + ":" + std::to_string( firstGating->line ) );
    }
    return v;
}

// warn or pass, from the edit check of the changed public signatures and test-gate over the same hunks.
QdDoneVerdict qdFoldedVerdict( const MainDispatch& d, const QdComparison& c, const std::vector<char>& changed, const rw::HunkDiffAll& hunks )
{
    using namespace rw;
    const QdBrokenContracts contracts = qdBrokenContracts( d, c.basis.regs );
    const TestGateResult    tg        = computeTestGate( d.root, d.ing, d.g, changed, /*narrowByDiff=*/true, &hunks );
    QdDoneVerdict           v{ .contractChanges = contracts.checked, .brokenCallers = contracts.broken, .contractUnchecked = contracts.unchecked,
                               .tests    = tg.tests.size() + tg.shellGates.obligations.size(),   // a shell gate is a test file the graph cannot walk
                               .untested = tg.untested.size() };
    if( !contracts.firstSelector.empty() )
    {
        v.next = nextFlag( "--edit-check=", contracts.firstSelector );
    }
    else if( !contracts.firstUnchecked.empty() )
    {
        v.next = nextFlag( "--edit-check=", contracts.firstUnchecked );   // the first contract this row did not check
    }
    else if( v.tests != 0 )
    {
        const std::string run = testGateNextInvocation( d.ing, tg, TestRunnerIndex( d.ing, d.root ) );
        v.next                = run.starts_with( "--" ) ? std::string( "--test-gate" ) : run;   // no runner: the gate lists them
    }
    // a partial answer (unread history, a changed-files index) never reads as done
    const bool partial = c.refs.degraded || c.basis.notes.historyUnread.any();
    v.level            = ( v.brokenCallers != 0 || v.contractUnchecked != 0 || v.tests != 0 || partial ) ? "warn" : "pass";
    return v;
}

// The verdict, or nullopt where it has nothing to say: the range form, JSON, a multi-root run, a clean tree (it keeps its
// bytes and its git children: the at= stamp already read it clean), or — when nothing gates — no changed tracked file (an
// untracked file alone is no tracked change, as test-gate reads it). A gating answer on any dirty tree blocks.
std::optional<QdDoneVerdict> qdDoneVerdict( const MainDispatch& d, const QdReport& rep )
{
    const QdComparison& c = rep.c;
    if( c.refPair || c.cfg.json || d.multiRoot || rep.root.at.xml.find( "+dirty" ) == std::string::npos )
    {
        return std::nullopt;
    }
    if( rep.counts.gating != 0 )
    {
        return qdBlockVerdict( rep );
    }
    // ONE git child for the whole fold: the working tree's hunks vs the floor commit name the changed files AND seed test-gate's
    // symbol change set (qdspawncheck bounds the children; a separate numstat mask would be a second). The floor is HEAD, or A
    // in the A.. form (#1064 CR): its verdict covers the commits after A, not only the uncommitted edits.
    const bool            worktreeRange = rw::quality::refSpecTargetsWorkingTree( c.cfg.qualityDeltaRange );
    const rw::HunkDiffAll hunks         = rw::gitDiffHunksAllVsHead( d.root, worktreeRange ? std::string_view( c.refs.baseSha ) : std::string_view( "HEAD" ) );
    std::vector<char>     changed( d.ing.files.size(), 0 );
    if( hunks.ok )
    {
        rw::forEachBoundGitPath( hunks.byPath, d.ing, UINT32_MAX, [ & ]( std::uint32_t fileId, const auto& ) { changed[ fileId ] = 1; } );
    }
    if( std::find( changed.begin(), changed.end(), char( 1 ) ) == changed.end() )
    {
        return std::nullopt;   // no git, or no changed indexed file: nothing to fold
    }
    return qdFoldedVerdict( d, c, changed, hunks );
}

// The <verdict> row: v= first, then only the facts its level names (block: gating= first=; else the fold's counts and next=).
template<class Escape>
void emitQdDoneVerdictRow( std::FILE* out, const QdDoneVerdict& v, const Escape& ex )
{
    if( v.level == "block" )
    {
        rw::emitTo( out, "<verdict v=\"block\" gating=\"{}\"{}/>", v.gating, v.first.empty() ? std::string() : " first=\"" + ex( v.first ) + "\"" );
        return;
    }
    const std::string contracts = ( v.contractChanges == 0 ? std::string()
                                  : std::format( " contract_changes=\"{}\" broken_callers=\"{}\"", v.contractChanges, v.brokenCallers ) )
                                + ( v.contractUnchecked == 0 ? std::string() : std::format( " contract_unchecked=\"{}\"", v.contractUnchecked ) );
    rw::emitTo( out, "<verdict v=\"{}\"{} tests=\"{}\" untested=\"{}\"{}/>", v.level, contracts, v.tests, v.untested,
                v.next.empty() ? std::string() : rw::nextAttrXml( v.next ) );
}

// The whole XML document over one FILE*: legend, root, rows, improvements, the out-of-scope disclosure and the <sa> rows.
// `fold` null renders every stale row; otherwise only the foreign-scope rows, with fold->attrs on the root.
void emitQdXmlDocument( std::FILE* out, const QdReport& rep, const QdStaleFold* fold, const QdDoneVerdict* verdict )
{
    using namespace rw;
    const QdComparison& c     = rep.c;
    const DeltaBasis&   basis = c.basis;
    const RefPairDelta& refs  = c.refs;
    std::vector<char>   esc;
    const auto          ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
    const std::vector<quality::StaleAck>& served = fold != nullptr ? c.part.foreignAcks : rep.saRows;
    // the legend is passed the same values the root element below prints, so "the legend defines what the header emits" is
    // read off one set of values rather than restated as a second condition that could drift from it
    emitQualityDeltaLegend( { .marker = basis.baseSel.marker, .refPair = c.refPair, .identityAttrs = rep.root.identity.xml,
                              .anySaRow = !served.empty(), .anyAcked = c.part.ackedCount > 0,
                              .anyRegisterMacro = basis.notes.dead.registerMacroExcluded > 0, .anyRegisterMacroWarning = rep.configDiag.total() > 0,
                              .rows = basis.regs, .disclosedRows = c.part.outOfScope,
                              .scoped = c.scope.active() || !c.part.foreignAcks.empty(), .anyForeignAck = !c.part.foreignAcks.empty(),
                              .baselineAbsorbed = rep.baselineAbsorbed, .headBasis = basis.headBasis,
                              .anyDeclinedCallExcluded = basis.notes.dead.declinedCallExcluded > 0, .anyValueRefExcluded = basis.notes.dead.valueRefExcluded > 0,
                              .staleCollapsed = fold != nullptr, .kindsSkipped = refs.kinds != quality::kAllKinds, .degraded = refs.degraded,
                              .memoryStopped = !refs.memoryStop.empty(), .memoryPeak = rep.kd.peakOver != 0,
                              .memorySkippedShare = rep.kd.memorySkipped != 0 && refs.selected != quality::kAllKinds,
                              .historyUnread = basis.notes.historyUnread.any(), .anyRustTestExcluded = basis.notes.dead.rustTestExcluded,
                              .staleTree = refs.staleTree, .ratchetRead = !basis.notes.ratchet.ref.empty(),
                              .anyImproved = !basis.notes.improved.empty(), .anyNamesakes = quality::sectionShown( basis.notes.namesakes ), .anyAsserts = quality::sectionShown( basis.notes.asserts ), .shellCut = basis.notes.shellCut > 0,
                              .unscannedLangs = !rep.root.unscannedLangs.xml.empty(), .apiUnread = basis.notes.api.unread != 0, .apiReportOnly = basis.notes.api.reportOnly, .couplingRoot = !rw::quality::coupling_kind::rootAttrs( basis.notes.coupling, []( std::string_view s ) { return std::string( s ); } ).first.empty(),
                              .anyDeps = !basis.deps.rows.empty() || basis.deps.unread > 0, .verdict = verdict != nullptr }, out );
    // at= anchors this regression list to the commit (+dirty state) it was computed against (QdRootFields::at). R-I: the range
    // form's base_ref= and target_ref= carry FULL shas because a wave measurement gets quoted into handoffs where a 9-char
    // prefix is one collision from unverifiable.
    rw::emitTo( out, "<quality-delta baseline=\"{}\" regressions=\"{}\" minor=\"{}\" acked=\"{}\"{} preexisting-worse=\"{}\" new-symbol=\"{}\" gating=\"{}\"{} api-new-surface=\"{}\"{}>",
                 basis.baseSel.marker, basis.regs.size(), rep.counts.minor, c.part.ackedCount, rep.root.stale.xml, rep.counts.preexisting,
                 rep.counts.newSymbol, rep.counts.gating, rep.root.registerMacroExcluded.xml, basis.notes.api.newSurface,
                 qdRootTail( rep.root, QdFormat::Xml, fold != nullptr ? std::string_view( fold->attrs ) : std::string_view() ) );
    if( verdict != nullptr )
    {
        emitQdDoneVerdictRow( out, *verdict, ex );   // DONE-VERDICT: the first row
    }
    for( const quality::Regression& r : basis.regs )
    {
        emitQdXmlRow( out, r, qdRowModel( r, /*gatingAllowed=*/true, basis.deltaRoot ), ex );
    }
    std::fputs( quality::improvedXml( basis.notes.improved, basis.deltaRoot, ex ).c_str(), out );   // QD-CREDIT-ROW: never a row, never gating
    std::fputs( quality::sectionXmlOf( basis.notes.namesakes, ex ).c_str(), out );   // Q4 near-namesake: never a row, never gating
    std::fputs( quality::sectionXmlOf( basis.notes.asserts, ex ).c_str(), out );   // Q3 assertion-strength ladder: never a row, never gating
    std::fputs( quality::depsXml( basis.deps, ex ).c_str(), out );   // DEP-DELTA: never a row, never gating
    if( c.scope.active() )
    {
        // P1 — the DISCLOSURE half. Dropping these rows would make a scoped report a quieter lie than
        // the unscoped one it replaces: the debt is real, it is in the same tree, and it will be in
        // someone's report. So they are printed, in their own element, marked non-gating, with the one
        // sentence a reader needs written where they meet it. Emitted even when EMPTY — an absent
        // element then means "no scope was given", never "nobody else has anything open".
        rw::emitTo( out, "<out-of-scope n=\"{}\" would-gate=\"{}\" note=\"not yours - do not ack: these rows lie outside the scope this run named. "
                     "They are disclosed rather than hidden, they never gate this exit code, and the ack refuses to write them.\">",
                     c.part.outOfScope.size(), c.part.scopedOutGating );
        for( const quality::Regression& r : c.part.outOfScope )
        {
            emitQdXmlRow( out, r, qdRowModel( r, /*gatingAllowed=*/false, basis.deltaRoot ), ex );
        }
        rw::emitRaw( out, "</out-of-scope>" );
    }
    // L2 — one <sa> row per stale ack (quality::staleAcksXml). M21(a): the escaper is passed in because sym= carries a
    // canonical id (corpus text), unlike the closed-vocabulary kind=/why=.
    std::vector<char> saEsc;
    std::fputs( quality::staleAcksXml( served, [ & ]( std::string_view t ) { return std::string( escapeXml( t, saEsc ) ); } ).c_str(), out );
    rw::emitRaw( out, "</quality-delta>" );
}

// The identity-tree VERDICT (QdStaleFold::verdictOnly): the root line alone.
void emitQdVerdict( std::FILE* out, const QdReport& rep, const QdStaleFold& fold )
{
    rw::emitTo( out, "<!-- ripwire quality-delta: the tracked files ARE their git HEAD (head_basis=\"identity\"), so the floor (baseline= "
                     "names it) is this tree's own snapshot and nothing that existed can be worse: regressions= and gating= are 0, and this line stands in "
                     "for the full document because it saves at least a quarter of the bytes. stale= counts ack "
                     "ledger rows whose target no longer applies (never gating), by kind in stale_by_kind=; stale_next= is the call "
                     "that prints them with the full header (its exclusion and rename counts included). at=: commit+dirty+shallow. -->"
                     "<quality-delta baseline=\"{}\" regressions=\"0\" gating=\"0\" stale=\"{}\"{} head_basis=\"identity\"{}></quality-delta>",
                rep.c.basis.baseSel.marker, rep.staleAcks.size(), rep.root.at.xml, fold.attrs );
}

// RENDER, XML.
// §B7.1 (CA4) — the heading used to open "only what changed for the WORSE vs .ripwire_quality_baseline", which is FALSE in
// every state but one: three of the five floors this verb can use are not that file, and in one of them the file was judged
// stale and DELETED from the user's tree during this very run. The floor actually used is named by baseline= on the root,
// so the heading points at that attribute instead of asserting a floor.
// 2026-09-02 (lane B): the marker states are still defined on the first screen — the only place a reader meets them — but
// ONE state per run, the one in force, rather than all five on every call (emitQualityDeltaLegend).
// Fix round 1 (rv-lean-trio item 5, owner ruling 5): the identity-tree verdict ships only when it PAYS (compactlegend.h
// foldPays: shorter by its margin, as written AND as the compact layer delivers it). The whole XML document is one renderer
// over a FILE*, so emitQdWithStaleFold renders and measures both. The stale rows themselves always fold (owner 12-06), even
// where that costs bytes (fx, dirty tree, one stale ack: 1512 B folded vs 1481 B full).
void emitQualityDeltaXml( const QdReport& rep, const QdDoneVerdict* verdict )
{
    emitQdWithStaleFold( qdStaleFold( rep ),
                         [ & ]( std::FILE* out, const QdStaleFold* fold, bool identityVerdict )
                         {
                             if( identityVerdict ) { emitQdVerdict( out, rep, *fold ); }
                             else { emitQdXmlDocument( out, rep, fold, verdict ); }
                         } );
}

// --quality-baseline / --quality-delta (the convergence-loop oracle): snapshot ccx + clone groups + dead candidates to
// .ripwire_quality_baseline; then report ONLY what a change made WORSE vs it. The "delta not absolute" discipline — a refine
// loop targets the regression it introduced, not absolute numbers (the defense against metric-gaming). exit 2 if any new
// debt, like --arch. The phases: resolve the floor and the delta (resolveDeltaBasis), the scope and the ack ratchet
// (applyScopeAndAcks), then either WRITE ACKS (runQualityAckWrite) or COMPUTE the report (computeQdReport), print its
// stderr lines (emitQdStderrLines) and RENDER it as JSON or XML.
std::optional<int> runQualityDelta( const MainDispatch& d )
{
    using namespace rw;
    const Config& cfg = d.cfg;
    if( !cfg.qualityBaseline && !cfg.qualityDelta )
    {
        return std::nullopt;
    }
    quality::setQualityOff( cfg.qualityOff );   // the super-linear kill switch, read by the site pass on both sides
    // D1 fix (HIGH): resolve BOTH sidecars against the analyzed ROOT, not the process CWD —
    // see quality::rootQualifiedSidecar's comment for why a bare relative filename is unsafe here
    // (a foreign cwd's sidecar could be silently rewritten, or even deleted by the stale-baseline
    // self-heal). Computed once; every read/write/remove site downstream uses it.
    const std::string baselineFile = quality::baselinePath( d.root );
    const std::string acksFile     = quality::acksPath( d.root );
    if( cfg.qualityBaseline )
    {
        return runQualityBaselinePin( d, baselineFile, acksFile );
    }

    // Precedence for the baseline: (1) an explicit `.ripwire_quality_baseline` sidecar (from
    // --quality-baseline) wins whenever it is pinned at the CURRENT HEAD — the mid-task convergence loop
    // (baseline once, edit, re-check) is unchanged; (2) else — no sidecar, or a STALE one (see R3 below) —
    // if the root is a git repo with a HEAD tree, auto-baseline against HEAD so the "before I push" loop
    // works with no start-of-task ritual (T0.1); (3) else degrade to the exit-1 "run --quality-baseline
    // first" guidance (non-git / unborn / detached-no-tree — unchanged).
    //
    // STALENESS + the self-heal now live in ONE place, quality::selectBaseline — R3 owner ruling
    // (2026-07-29): a sidecar whose pinned sha != the CURRENT HEAD sha is STALE, full stop. The B10.1b
    // "reachable ancestor is a deliberately-pinned floor" carve-out this arm used to apply (gitIsAncestor)
    // is REVOKED: a parallel session's sidecar pinned at a commit that merely happened to be an ancestor of
    // this session's HEAD made THIS arm report 31 phantom regressions while the MCP quality_delta verb —
    // same binary, same repo, same second — correctly reported zero. That divergence was only possible
    // because each arm carried its own copy of the test; there is now exactly one, in quality.h.
    //
    // What remains this arm's own POLICY is the `removeStaleFile=true` argument: the stale sidecar is
    // silently UNLINKED (best-effort) so the NEXT run sees no file at all rather than rediscovering the
    // same dead pin, and the ONLY record is the `baseline=` XML attribute ("git-HEAD (stale sidecar
    // removed)") — no stderr spam, which is the B10.1b noise fix that survives the ruling intact. The
    // read-only MCP arm passes false and reports "…ignored" instead. When the unlink FAILS (read-only
    // parent dir) this arm degrades to the read-only story — marker "…ignored", one DISCLOSE
    // from the seam — because the pin is still on disk; `baseSel.isStaleFileOnDisk()` is the fact, and the
    // fatal message words itself from it rather than from the intent.
    //
    // F-04 (round-4 audit) — SERIALIZE THE ACK LEDGER'S READ-MODIFY-WRITE, cross-process.
    //
    // --quality-ack reads the whole ledger (inside resolveDeltaBasis just below — the heal has to happen
    // before computeDelta), folds this run's accepted findings into that map, then rewrites the file from
    // it. Nothing serialized that. Three sessions acking DISJOINT rows in one shared checkout — the exact
    // scenario --scope exists for — lost two of the three acks on 8 of 8 measured runs, because whichever
    // process rewrote last overwrote a map the other two had already published into.
    //
    // The lock therefore has to span the READ as well as the write, which is why it is taken HERE and not
    // inside writeAckRecords: a lock held only around the final rewrite still lets two processes read the
    // same stale map first and then take turns clobbering. Engaged ONLY under --quality-ack — a read-only
    // --quality-delta never waits, never creates the lockfile, and is byte-for-byte the run it always was.
    // RAII: released when this function returns, on every path including the refusals below. quality.h's
    // SidecarWriteLock has the lockfile's location (per-user cache dir, never a repo-tree sidecar), the
    // wait budget, and the honest limits.
    std::optional<quality::SidecarWriteLock> ackLock;
    if( cfg.qualityAck )
    {
        ackLock.emplace( acksFile );
    }

    // `refs` is declared HERE because it owns both materialized trees' teardown and they must outlive every read of the
    // delta (QdComparison's header).
    RefPairDelta refs;
    DeltaBasis   basis;
    if( const std::optional<int> refused = applyKindSelector( cfg, refs ) )
    {
        return refused;
    }
    if( const std::optional<int> refused = resolveDeltaBasis( d, baselineFile, refs, basis ) )
    {
        return refused;
    }
    const bool          worktreeRange = quality::refSpecTargetsWorkingTree( cfg.qualityDeltaRange );   // #1064: A.. judges the working tree
    const bool          refPair       = !cfg.qualityDeltaRange.empty() && !worktreeRange;
    const IngestResult& judgedIndex   = refPair ? refs.target().ing : d.ing;   // the JUDGED tree's index: tree B in the range form

    // ── P1 SCOPE — the OWNERSHIP partition for a working tree with several writers in it ─────────────
    quality::Scope scope         = quality::parseScope( cfg.qualityScope );
    std::size_t    diffFileCount = 0;   // P1.2: 0 = the reserved diff token was not used
    if( const std::optional<int> refused = expandScopeDiff( scope, cfg.qualityDeltaRange, judgedIndex, d.root, basis.deltaRoot, diffFileCount ) )
    {
        return refused;
    }
    if( const std::optional<int> refused = refuseUnusableScope( cfg, scope, judgedIndex, basis.deltaRoot, refs.scopeFiles() ) )
    {
        return refused;
    }
    const Graph& judgedGraph = refPair ? refs.target().g : d.g;
    QdPartition part = applyScopeAndAcks( scope, basis );
    if( cfg.qualityAck )
    {
        part.ackOnlyMerged = ackOnlyMergedRows( cfg.qualityAckOnly, basis, judgedGraph, judgedIndex );
        return runQualityAckWrite( cfg, scope, part, basis, acksFile );
    }
    quality::mergeOverlappingCloneRows( basis.regs, basis.facts, judgedGraph, judgedIndex, basis.deltaRoot, refs.kinds );

    // L2 — stale-ack disclosure (rationale: quality.h's computeStaleAcks). Checked against the CURRENT tree, not the baseline,
    // so it costs one more computeSnapshot; skipped when the ledger is empty. Reported, never gated — the exit code reads the
    // rows alone. R-I: "the CURRENT tree" is the JUDGED tree, which in the range form is tree B — checking the ledger against
    // the working tree there would report acks as stale because of edits that have nothing to do with the comparison.
    // qd-memory-degrade: refPairStaleAcks owns the two range-form departures (a changed-files answer judges none; a kind
    // selection judges its own kinds' acks only). The bare form's snapshot is the working tree's own (d.ing, d.g) and reuses
    // the facts the delta already gathered (QD-IDENTITY-ONCE), so it writes basis.facts — here, in view.
    std::vector<quality::StaleAck> staleAcks = basis.acks.empty() ? std::vector<quality::StaleAck>{}
                                             : refPair            ? refPairStaleAcks( basis.acks, refs )
                                                                  : staleAcksOfKinds( basis.acks, refs.selected, [ & ]( const quality::KindScope& ks )
                                                                                      { return quality::computeSnapshot( d.ing, d.g, cfg.rootPath, nullptr, ks, &basis.facts ); } );
    // DEP-DELTA: the manifests the compared pair touched (the working-tree form: HEAD against the files on disk, untracked included),
    // found in the changed-path listing unscanned_langs= reads too, so the facts start no listing child of their own
    basis.changedPaths = refPair         ? quality::rangeChangedPaths( d.root, refs.baseSha, refs.targetSha )
                       : worktreeRange ? crossref::worktreeChangedPaths( d.root, refs.baseSha )   // #1064: the files on disk against A
                                       : quality::worktreeChangedListing( d.root, basis.treeIsHead );
    basis.deps         = refPair ? quality::dependencyDelta( d.root, basis.changedPaths, refs.baseSha, refs.targetSha, judgedIndex )
                                 : quality::dependencyDelta( d.root, basis.changedPaths, worktreeRange ? refs.baseSha : quality::gitHeadSha( d.root ), {}, judgedIndex );
    const QdComparison comparison{ .cfg = cfg, .root = d.root, .refs = refs, .basis = basis, .scope = scope, .part = part,
                                   .judgedIndex = judgedIndex, .refPair = refPair, .diffFileCount = diffFileCount };
    const QdReport     report = computeQdReport( comparison, std::move( staleAcks ), baselineFile );
    emitQdStderrLines( report );
    if( cfg.json )
    {
        emitQualityDeltaJson( report );
    }
    else
    {
        const std::optional<QdDoneVerdict> verdict = qdDoneVerdict( d, report );   // DONE-VERDICT
        emitQualityDeltaXml( report, verdict ? &*verdict : nullptr );
    }
    // SIG-0: RIPWIRE_QD_EVIDENCE=dump writes the answer's rows with their evidence on stderr, after the answer; off, it returns at once
    significance::dumpEvidenceWhenAsked( stderr, basis.regs, judgedIndex, refPair ? refs.target().g : d.g, basis.deltaRoot, d.root );
    return report.exitCode();
}

// #387: the range form compares two COMMITTED trees, each materialized and indexed by loadRefPairDelta, and reads the
// working tree only for its path. main() used to index and graph that tree anyway before dispatch, so a one-commit range
// on a 20,000-file repository held three indexes at once and was OOM-killed at 8 GiB. When --quality-delta=A..B is the
// verb that answers (dispatch winner; a typed task or --quality-baseline beside it still outranks it), main() calls this
// before the working-tree ingest, and the handler reads only the judged tree's index. --pin-census keeps the old path:
// it writes the working tree's census as a side effect of any run that asks for it.
std::optional<int> runQualityDeltaRangeBeforeIngest( const rw::Config& cfg, const char* dispatchWinner, const std::string& root,
                                                      const std::vector<rw::WorkspaceRoot>& ws )
{
    if( cfg.qualityDeltaRange.empty() || rw::quality::refSpecTargetsWorkingTree( cfg.qualityDeltaRange ) || !cfg.pinCensus.empty() || dispatchWinner == nullptr
        || std::string_view( dispatchWinner ) != "--quality-delta" )   // #1064: A.. judges the working tree, so it needs that ingest
    {
        baseChildArgv() = nullptr;   // QD-BASE-CHILD: main() offered its argv for this route only; any other route scores in-process
        return std::nullopt;
    }
    const rw::IngestResult           noWorkingTree;
    const rw::Graph                  noGraph;
    const rw::QMetrics               noMetrics;
    const std::vector<std::uint32_t> noFanIn;
    std::vector<std::uint32_t>       noChurn;
    rw::RedactCounts                 redactCounts;
    rw::RedactCounts* const          redactPtr = cfg.noRedact ? nullptr : &redactCounts;
    const MainDispatch dsp{ cfg, noWorkingTree, noGraph, root, /*multiRoot=*/false, ws, noFanIn, nullptr, noMetrics,
                            nullptr, nullptr, nullptr, nullptr, nullptr, noChurn, redactCounts, redactPtr, nullptr,
                            false, nullptr, false };
    return runQualityDelta( dsp );
}

// ── --dmm ────────────────────────────────────────────────────────────────────────────────────────────────
// The Delta Maintainability Model scalar — the TRENDABLE complement to --quality-delta above, and it sits
// here because the two answer the same question at different resolutions ("which kinds got worse" vs "how
// did this change score, on one scale"). dmm.h owns the whole computation and the emission; this handler
// resolves the flag, splits the ONE user-error case (a revision that does not resolve → a refusal that
// names the offending token, exit 1) from every environment case (no git, a root commit, an archive that
// failed → an UNAVAILABLE report, exit 0), and never gates: a maintainability score with a threshold on it
// is a score people write code to.
std::optional<int> runDmm( const MainDispatch& d )
{
    using namespace rw;
    const Config& cfg = d.cfg;

    if( !cfg.dmm )
    {
        return std::nullopt;
    }

    const dmm::Result r = dmm::computeDmm( d.root, cfg.dmmRange, d.ing, cfg.excludes, cfg.maxFileBytes, cfg.ignoreTests );
    if( r.status == dmm::Status::BadRev )
    {
        rw::emitTo( stderr, "ripwire: --dmm: '{}' does not resolve to a commit in {}{}\n", r.badToken.c_str(), d.root.c_str(),
                      rw::gitstamp::shallowRefHint( d.root ) );   // 0.6.7: the likeliest cause on a depth-limited clone, "" otherwise
        return 1;
    }
    if( r.status == dmm::Status::BadRange )
    {
        rw::emitTo( stderr, "ripwire: --dmm: '{}' uses the three-dot form; --dmm compares two TREES, so spell it A..B "
                              "(or --dmm=$(git merge-base A B)..B if the merge base is what you meant)\n", r.badToken.c_str() );
        return 1;
    }
    return dmm::writeDmmReport( r );
}

// §A10.6: strips a REPEATED leading "./" so `./src`, `././src`, and `src` all compare on the same text —
// used to normalize both the user's --dead-code=DIR filter and every indexed path it is matched against.
inline std::string_view deadCodeStripDotSlash( std::string_view p ) noexcept
{
    while( p.size() >= 2 && p[0] == '.' && p[1] == '/' )
    {
        p.remove_prefix( 2 );
    }
    return p;
}

// §A10.6: the --dead-code=DIR path filter, hoisted out of runQualityViews so the branch lives on its own
// symbol instead of inflating that function's complexity. `anchoredAtRoot` (a LEADING ./ on the RAW arg,
// decided by the caller before dirFilter is normalized) restricts the match to path position 0 — the
// repo ROOT — instead of the default component-anywhere match (leading dir, trailing filename, or an
// interior directory, all at '/' boundaries so `sr` never matches `src/`). Allocation-free: called once
// per indexed file and once per candidate symbol.
//
// W3FIX: position 0 is only the repo root when the indexed path is ROOT-RELATIVE, which it is for
// `ripwire .` (paths read "./src/x.h") and is NOT for `ripwire /abs/repo` (paths read "/abs/repo/src/x.h").
// So the anchored arm matched nothing at all under an absolute root spelling, and --dead-code=./src refused
// with "matches no indexed path" on a tree that plainly has one — the same root-spelling class arch.h's
// relForHash header comment describes for baseline hashes. The fix is that same normalization, reused rather
// than re-derived: strip the ingest root LEXICALLY first, then compare. `root` empty ⇒ the leading-./ strip
// alone, i.e. byte-identical to the pre-fix relative-root behavior.
inline bool deadCodeFilterMatchesPath( std::string_view path, std::string_view dirFilter, bool anchoredAtRoot,
                                       std::string_view root = {} ) noexcept
{
    const std::string_view p = anchoredAtRoot ? rw::relForHash( path, root ) : deadCodeStripDotSlash( path );
    if( anchoredAtRoot )
    {
        if( dirFilter.size() > p.size() || p.substr( 0, dirFilter.size() ) != dirFilter )
        {
            return false;
        }
        const std::size_t afterEnd = dirFilter.size();
        return afterEnd == p.size() || p[ afterEnd ] == '/';
    }
    for( std::size_t at = p.find( dirFilter ); at != std::string_view::npos; at = p.find( dirFilter, at + 1 ) )
    {
        const std::size_t afterEnd = at + dirFilter.size();
        const bool leftOnBoundary  = at == 0 || p[ at - 1 ] == '/';
        const bool rightOnBoundary = afterEnd == p.size() || p[ afterEnd ] == '/';
        if( leftOnBoundary && rightOnBoundary )
        {
            return true;
        }
    }
    return false;
}

// --quality-panel[=PRESET]: THE SINGLE COMMAND (qualitypanel.h owns the join, the preset selection AND its
// emission, the way --ensemble owns its own). Its own function rather than a block inside runQualityViews:
// that dispatcher is already the tree's third-most complex symbol, and this verb needs three statements the
// other branches there do not (a preset parse, a refusal, a churn mining pass).
//
// It is dispatched from runQualityViews rather than from runMaintenanceViews beside --ensemble because two of
// its six families need what that dispatcher has and this one does not: the call graph (the state family's
// closure) and the value-use references (both new families) — see needsValueUses below.
//
// THE PRESET REFUSAL LIVES HERE, not in validateModifierGuards, and that is deliberate: the preset vocabulary
// belongs to the verb (qualitypanel.h), and cli.h is a leaf that includes only ingest.h. Pulling the whole
// lens stack into the argument parser to spell three names would be a worse trade than refusing one step
// later. Refusing at all is the point — silently substituting `default` for a preset the caller did not name
// answers a different question under the label they typed.
//
// GIT IS OPTIONAL, exactly as it is for --ensemble: five of the six families need no history, so a failed
// mining pass hands the join a nullptr and the historical family is reported UNAVAILABLE rather than as
// "did not fire". --since is deliberately not plumbed in — the churn window is part of the disclosed
// threshold set and one fixed 12-month window keeps hrank= comparable between runs.
int runQualityPanel( const MainDispatch& d )
{
    using namespace rw;
    const Config&       cfg = d.cfg;
    const IngestResult& ing = d.ing;

    qpanel::Preset preset = qpanel::Preset::Default;
    if( !cfg.qualityPanelPreset.empty() && !qpanel::parsePreset( cfg.qualityPanelPreset, preset ) )
    {
        rw::emitTo( stderr, "ripwire: --quality-panel: unknown preset '{}' (supported: strict|default|lenient; "
                              "bare --quality-panel is default)\n", std::string_view( cfg.qualityPanelPreset.data(), cfg.qualityPanelPreset.size() ) );
        return 1;
    }

    std::vector<std::uint32_t> churn( ing.files.size(), 0 );
    const rw::SinceScope       noScope;
    const bool                 churnOk = mineChurnPerFile( ing, d.root, d.multiRoot, d.ws, std::string_view(), noScope,
                                                           rw::ensemble::kEnsembleChurnSince, churn );
    return qpanel::writePanelReport( ing, d.g, churnOk ? &churn : nullptr, d.root, preset, cfg.pageLimit, cfg.pageOffset );
}

// --dead-code's row order, shared by its <d> and <to> rows: file path asc, then line asc, then name asc (stable across runs).
inline void sortDeadCodeRows( const rw::IngestResult& ing, std::vector<rw::NodeId>& rows )
{
    using namespace rw;
    std::sort( rows.begin(), rows.end(), [ & ]( NodeId a, NodeId b )
    {
        const Symbol& sa = ing.symbols[a];  const Symbol& sb = ing.symbols[b];
        const std::string& pa = ing.files[ sa.fileId ];  const std::string& pb = ing.files[ sb.fileId ];
        if( pa != pb )
        {
            return pa < pb;
        }
        if( sa.line != sb.line )
        {
            return sa.line < sb.line;
        }
        return sa.name < sb.name;
    } );
}

// One --dead-code row, `<TAG n= t= p= l=/>`; name and path may contain & < > " — both are escaped so output is valid XML.
// DEAD-CODE-SCOPE runaway guards (knob census ADDENDUM), each cut disclosed: files= of files_total=, shown= of total=.
inline constexpr std::size_t kDeadExportedFiles     = rw::kForUnusedDirFiles;   // the --for table's own directory cap: one text pass per file
inline constexpr std::size_t kDeadExportedRowsShown = 100; // exported rows printed (shown= capped=1; total= stays whole)
inline constexpr std::string_view kDeadExportedLegend =
    "<exported linkage=\"exported\"> (absent with no filter, or when no filtered file holds one): PUBLIC free functions of the filtered "
    "files with no non-test caller in the graph, as <e n= t= p= l= v=> rows after the d and to rows; not dead and not in count=. "
    "linkage=\"exported\": the name is visible outside its file (no static, no leading underscore; a TS/JS export, a Go capital, a Rust pub), "
    "so code outside this tree may call it, and zero means none found here, never unused. evidence=\"no-non-test-caller\": every caller "
    "the graph holds is a test, or there is none. v=unused: the name appears in no text file under the root outside its own definition, "
    "declarations and comments (prose docs are not read); v=test-only: every reference found is in a test; v=file-only: only same-file words, "
    "no call; v=unknown: something may reach it, why= says what: string a string literal is its name (__all__, getattr, a registry key), value "
    "a table or argument holds it, framework a decorator, attribute or runtime hook, import a re-export or import names it, barrel its file is "
    "star re-exported, api a published package or header surface, name a non-test word no edge explains (a member call, a callback), by-name, "
    "declined, built-name a built string could name it, dispatch, members, manifest, in-file, unimported its module is imported by no file, "
    "unseen a file could not be read. tests= text= str= imp= same= count test, code, string, import and same-file words; defs= an overload "
    "set; at= sites to read. total= rows found, shown= printed (first page only), capped=1 rows were cut; files= files read of files_total= filtered files holding "
    "a non-internal free function no non-test caller reaches (the first by path; the verdict pass may still drop its rows, so total=0 can follow); unseen=N is a floor on text files not read, unseen_by= names the cap or failure behind each (size, total, files, read, walk); "
    "extra=\"skipped\": every verdict was fixed by the indexed files, so the unindexed text files were not read (the counts and at= sites are floors). ";

// The filtered files that hold a PUBLIC free function (the table's isPublicDef) with no non-test caller and no internal-linkage mark, the
// first kDeadExportedFiles by path; total counts them all. `matches` is the verb's --dead-code=DIR filter, `staticLinkage` its `static`
// reading, `sourceOf` the verb's cached bytes of a file: a file it could not read gives no linkage evidence, so none of its functions is
// called exported (the group's unseen= still counts it, from classifyFiles' own read).
struct DeadExportedFiles
{
    std::vector<std::uint32_t> files;
    std::size_t                total = 0;
};

template<class Matches, class StaticLinkage, class SourceOf>
inline DeadExportedFiles deadExportedFiles( const rw::IngestResult& ing, const rw::Graph& g, const Matches& matches, const StaticLinkage& staticLinkage, const SourceOf& sourceOf )
{
    using namespace rw;
    DeadExportedFiles out;
    std::vector<char> holds( ing.files.size(), 0 );
    std::uint32_t                 jsFile = ~std::uint32_t( 0 );
    std::vector<std::string_view> jsExports;
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId < holds.size() && holds[ s.fileId ] == 0 && unusedfile::exportedCandidateShape( ing, s ) && matches( ing.files[ s.fileId ] ) && !sourceOf( s.fileId ).empty()
            && !staticLinkage( s ) && !quality::underscorePrivateDef( rootRelPath( ing, s.fileId ), s ) && unusedfile::noNonTestCaller( ing, g, s.id ) )
        {
            if( jsFile != s.fileId )
            {
                jsFile    = s.fileId;
                jsExports = unusedfile::jsExportsOf( ing, s.fileId );
            }
            if( !unusedfile::isPublicDef( ing, s, sourceOf( s.fileId ), jsExports, nullptr ) )
            {
                continue; // a TS function no export names: the group would print no row for it, so its file takes no place under the cap
            }
            holds[ s.fileId ] = 1;
            out.files.push_back( s.fileId );
        }
    }
    std::ranges::sort( out.files, [ & ]( std::uint32_t a, std::uint32_t b ) { return rootRelPath( ing, a ) < rootRelPath( ing, b ); } );
    out.total = out.files.size();
    if( out.files.size() > kDeadExportedFiles )
    {
        out.files.resize( kDeadExportedFiles );
    }
    return out;
}

// <exported ...><e .../></exported>: each row is the unused table's row (forunused.h appendRowEvidence) under its own head with p=.
inline std::string deadExportedGroupXml( const rw::IngestResult& ing, const rw::unusedfile::ExportedGroup& exported, std::size_t filesRead, std::size_t filesTotal,
                                         bool singleRoot, std::string_view rootPrefix )
{
    using namespace rw;
    const std::size_t shown = std::min( exported.rows.size(), kDeadExportedRowsShown );
    std::string       out = std::format( "<exported linkage=\"exported\" evidence=\"no-non-test-caller\" total=\"{}\" shown=\"{}\" files=\"{}\" files_total=\"{}\"",
                                         exported.rows.size(), shown, filesRead, filesTotal );
    if( shown < exported.rows.size() )
    {
        out += " capped=\"1\"";
    }
    if( exported.classified.walkSkipped )
    {
        out += " extra=\"skipped\"";
    }
    if( const unusedfile::ExtraFiles& extra = exported.classified.extra; extra.unseen() > 0 )
    {
        // a floor: the --for table's own unseen_by= names each cause (a cap, an unreadable file, a failed walk)
        out += std::format( " unseen=\"{}\" unseen_by=\"", extra.unseen() );
        for( std::size_t k = 0; k < unusedfile::kUnseenByWords.size(); ++k )
        {
            out += std::format( "{}{}={}", k == 0 ? "" : ",", unusedfile::kUnseenByWords[ k ], extra.by[ k ] );
        }
        out += '"';
    }
    out += '>';
    std::vector<char> esc;
    for( std::size_t k = 0; k < shown; ++k )
    {
        const unusedfile::Row& r = *exported.rows[ k ].row;
        const Symbol&          s = ing.symbols[ exported.rows[ k ].def ];
        const std::string_view rp = singleRoot ? sarif::rootRelativeUri( ing.files[ s.fileId ], rootPrefix ) : std::string_view( ing.files[ s.fileId ] );
        const std::string_view verdict = unusedfile::verdictOf( r );
        out += "<e n=\"";
        out += escapeXml( r.name, esc );
        out += std::format( "\" t=\"{}\" p=\"", symTag( s.kind ) );
        out += escapeXml( rp, esc );
        out += std::format( "\" l=\"{}\" v=\"{}\"", s.line, verdict );
        unusedfile::appendRowEvidence( out, ing, exported.classified.extra, r, verdict, esc );
    }
    out += "</exported>";
    return out;
}

inline void emitDeadCodeRow( const rw::IngestResult& ing, rw::NodeId id, std::string_view tag, bool singleRoot, std::string_view rootPrefix, std::vector<char>& esc )
{
    using namespace rw;
    const Symbol& s = ing.symbols[ id ];
    const auto en = rw::escapeXml( s.name, esc );
    rw::emitTo( stdout, "<{} n=\"{}\" t=\"{}\"", tag, std::string_view( en.data(), en.size() ), symTag( s.kind ) );
    const std::string_view rp = singleRoot ? rw::sarif::rootRelativeUri( ing.files[ s.fileId ], rootPrefix ) : std::string_view( ing.files[ s.fileId ] );
    const auto ep = rw::escapeXml( rp, esc );
    rw::emitTo( stdout, " p=\"{}\" l=\"{}\"/>", std::string_view( ep.data(), ep.size() ), s.line );
}

// D1 TESTONLY-DEAD: every in-edge of `id` comes from a test symbol (filter.h isTestSymbol: the shared test-path rule plus the
// in-file test conventions). Only callers decide it, so an edge a test reaches by name alone can only add a test caller.
inline bool everyCallerIsTest( const rw::IngestResult& ing, const rw::Graph& g, rw::NodeId id ) noexcept
{
    using namespace rw;
    const auto* ro = g.inEdges.rowOffsets();
    const auto* ci = g.inEdges.colIndices();
    return std::all_of( ci + ro[ id ], ci + ro[ id + 1 ], [ & ]( NodeId caller ) { return isTestSymbol( ing, caller ); } );
}

// D1: `name` spelled whole-word in `text` (file `fileId`) anywhere but inside the signature span of one of `rows` it names.
inline bool spelledOutsideOwnSignature( const rw::IngestResult& ing, std::string_view text, std::uint32_t fileId, std::string_view name,
                                        const std::vector<rw::NodeId>& rows ) noexcept
{
    using namespace rw;
    const auto isIdent = []( char c ) noexcept { return std::isalnum( static_cast<unsigned char>( c ) ) || c == '_'; };
    const auto ownSignature = [ & ]( std::size_t at )
    {
        return std::ranges::any_of( rows, [ & ]( NodeId id )
        {
            const Symbol& def = ing.symbols[ id ];
            return def.fileId == fileId && def.name == name && at >= def.sigStartByte && at < def.sigEndByte;
        } );
    };
    for( std::size_t at = text.find( name ); at != std::string_view::npos; at = text.find( name, at + 1 ) )
    {
        const std::size_t end      = at + name.size();
        const bool        bounded  = ( at == 0 || !isIdent( text[ at - 1 ] ) ) && ( end == text.size() || !isIdent( text[ end ] ) );
        if( bounded && !ownSignature( at ) )
        {
            return true;
        }
    }
    return false;
}

// D1: the text a library file contributes to the name vetting, or nullopt when it contributes none: a test file, a prose file
// (markdown, .txt: a mention there is documentation, not a use) or an unreadable one. A notebook is CODE in a JSON container,
// so its code and markdown cells are read as text (docparse::extractIpynb) — a def only a notebook calls is in use.
// CR 4396503875: an EXCLUDED file (libraryFileExcluded: a test or a prose file) and an UNREADABLE one both return nullopt here,
// and the vetting tells them apart through libraryFileExcluded — a failed read is not an exclusion.
inline bool libraryFileExcluded( const rw::IngestResult& ing, std::uint32_t fileId )
{
    using namespace rw;
    const std::string_view rel = rootRelPath( ing, fileId );
    const std::string      ext = docparse::lowerExtOf( rel );
    return isTestPath( rel ) || ( ext != ".ipynb" && docparse::isProseExtension( ext ) );
}
inline std::optional<std::string> libraryFileText( const rw::IngestResult& ing, std::uint32_t fileId )
{
    using namespace rw;
    if( libraryFileExcluded( ing, fileId ) )
    {
        return std::nullopt;
    }
    const std::string          ext   = docparse::lowerExtOf( rootRelPath( ing, fileId ) );
    std::optional<std::string> bytes = docparse::detail::readWholeFile( diskPath( ing, fileId ) );
    if( bytes && ext == ".ipynb" )
    {
        return docparse::extractIpynb( *bytes );
    }
    return bytes;
}

// CR 4396503875: the stderr lines of a vetting that could not read every library file (each file, then the consequence).
inline void reportUnreadLibraryFiles( const rw::IngestResult& ing, const std::vector<std::uint32_t>& unread )
{
    for( const std::uint32_t fileId : unread )
    {
        rw::emitTo( stderr, "ripwire: --dead-code: cannot read {} — its uses of the test-only candidates are unknown\n", rw::rootRelPath( ing, fileId ) );
    }
    rw::emitTo( stderr, "ripwire: --dead-code: {} library file(s) could not be read, so no test-only row is listed (a row fewer, never a use missed)\n", unread.size() );
}

// D1 name vetting: drop every row whose name a NON-test, non-prose indexed file spells whole-word outside the def's own
// signature, and every row whose module a library file glob-imports (`from ._impl import *` re-exports the module's public
// names through the package). Text, not references: an aliased import (`from m import dump as binary_dump`) and a module-level
// call carry no edge to the def, and a comment or string mention costs only a missed row, never a used function on the list.
// Each file is read once, uncached (the scan may cover the whole tree). The survivors are left in --dead-code's row order.
inline void dropTestOnlySpelledInLibrary( const rw::IngestResult& ing, std::vector<rw::NodeId>& testOnly )
{
    using namespace rw;
    std::vector<std::string_view> names;
    names.reserve( testOnly.size() );
    for( NodeId id : testOnly ) { names.push_back( ing.symbols[ id ].name ); }
    sortutil::sortUnique( names, sortutil::svLess );
    std::vector<std::string_view> spelled;
    std::vector<std::string>      globbed;   // module tails a library file glob-imports (owned: the file text is gone after its turn)
    std::vector<std::uint32_t>    unread;   // library files the index lists that this vetting could not read
    for( std::uint32_t fileId = 0; fileId < ing.files.size(); ++fileId )
    {
        if( libraryFileExcluded( ing, fileId ) )
        {
            continue;
        }
        const std::optional<std::string> text = libraryFileText( ing, fileId );
        if( !text )
        {   // CR 4396503875: a file whose uses are unknown vets nothing, so no test-only claim is made on its behalf
            unread.push_back( fileId );
            continue;
        }
        for( std::string_view name : names )
        {
            if( spelledOutsideOwnSignature( ing, *text, fileId, name, testOnly ) )
            {
                spelled.push_back( name );
            }
        }
        for( std::string_view tail : quality::pythonGlobImportTails( *text ) )
        {
            globbed.emplace_back( tail );
        }
    }
    if( !unread.empty() )
    {
        reportUnreadLibraryFiles( ing, unread );
        testOnly.clear();
        return;
    }
    std::ranges::sort( spelled, sortutil::svLess );
    std::ranges::sort( globbed, sortutil::svLess );
    std::erase_if( testOnly, [ & ]( NodeId id )
    {
        const Symbol& def = ing.symbols[ id ];
        return rw::sortutil::binarySearch( spelled, std::string_view( def.name ), sortutil::svLess )
            || rw::sortutil::binarySearch( globbed, quality::pythonModuleTail( rootRelPath( ing, def.fileId ) ), sortutil::svLess );
    } );
    sortDeadCodeRows( ing, testOnly );
}

// D1 fix round 1 (F2): drop every row a package manifest names as an entry point. setup.cfg and pyproject.toml entry-point
// tables (`console_scripts`, plugin groups) call their target by `module:attr`, an invocation no source file spells; the
// crawl does not index setup.cfg, so the name vetting never sees it. epmanifest.h already reads both formats (EP-MANIFEST); this
// asks it for the manifests above the candidates' files and keeps off any def whose name is a target's attribute (last dotted
// segment). The wide side on purpose: a same-named def in another module is dropped too, never listed.
inline void dropTestOnlyEntryPoints( const rw::IngestResult& ing, std::vector<rw::NodeId>& testOnly )
{
    using namespace rw;
    std::vector<std::string>        seenDirs;
    std::vector<epdetail::Manifest> manifests;
    const std::uint8_t              moduleAttr = epFormatsOfForm( EpTargetForm::ModuleAttr );   // setup.cfg + pyproject: module:attr targets
    for( NodeId id : testOnly )
    {
        epdetail::collectManifestsAbove( ing, ing.symbols[ id ].fileId, moduleAttr, seenDirs, manifests );
    }
    const auto isEntryAttr = [ & ]( std::string_view name )
    {
        return std::ranges::any_of( manifests, [ & ]( const epdetail::Manifest& m )
        {
            return std::ranges::any_of( m.entries, [ & ]( const EpEntry& e )
            {
                const std::size_t colon = e.target.find( ':' );
                if( colon == std::string::npos ) { return false; }
                const std::string_view attr = std::string_view( e.target ).substr( colon + 1 );
                return rw::namesplit::afterLast( attr, "." ) == name;
            } );
        } );
    };
    std::erase_if( testOnly, [ & ]( NodeId id ) { return isEntryAttr( ing.symbols[ id ].name ); } );
}


// The residual of §6.3's extraction: --dead-code, the only branch left in runQualityViews. main() calls it
// immediately after runQualityDelta, i.e. in the position the old two-branch chain evaluated it.
std::optional<int> runQualityViews( const MainDispatch& d )
{
    using namespace rw;
    const Config&                     cfg          = d.cfg;
    const IngestResult&               ing          = d.ing;
    const Graph&                      g            = d.g;
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h) — shared
    // across every lens dispatched from this function.
    const bool         qvSingleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string  qvRootPrefix = qvSingleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string();
    std::vector<char>  qvRootEsc;
    const std::string  qvRootAttr   = qvSingleRoot ? ( " root=\"" + std::string( escapeXml( cfg.roots[0], qvRootEsc ) ) + "\"" ) : std::string();

    // --biggest-first (was --readability): the Posnett/Hindle/Devanbu (MSR 2011) closed-form lens, per
    // function, LARGEST Halstead volume/token-count/length first — a size proxy, not a readability order
    // (the ordering claim is WITHDRAWN, docs/EVALS.md §8; readability.h owns the measurement AND its
    // emission, the way --handoff owns its packet). It reads only the symbol table and the files on
    // disk, so it needs neither the graph nor git — and it is a LENS: exit 0 always, no verdict, no threshold.
    if( cfg.readability )
    {
        return writeReadabilityReport( ing, cfg.pageLimit, cfg.pageOffset, qvRootPrefix, qvRootAttr );
    }

    // --comment-coherence: two published content measures per documented function/method (Steidl c_coeff
    // + Scalabrino CIC) — commentcoherence.h owns the measurement AND its emission, the same shape as
    // --biggest-first. Symbol table + files on disk only; no graph, no git; a LENS: exit 0 always.
    if( cfg.commentCoherence )
    {
        return writeCommentCoherenceReport( ing, cfg.pageLimit, cfg.pageOffset, qvRootPrefix, qvRootAttr );
    }

    // --nonlocal-state: per function, the non-local MUTABLE state it or its transitive callees reach, reads
    // and writes kept apart (nonlocalstate.h owns the discovery, the closure AND its emission, the way
    // --biggest-first does). It needs the symbol table, the value-use references and the call graph — but
    // no git — and it is a LENS: exit 0 always, no verdict, no threshold, every count a disclosed floor.
    if( cfg.nonlocalState )
    {
        return nonlocal::writeNonLocalStateReport( ing, g, cfg.pageLimit, cfg.pageOffset, qvRootPrefix, qvRootAttr );
    }

    if( cfg.qualityPanel )
    {
        return runQualityPanel( d );
    }

    // --naming-calibration: §9.5 — the naming-* lint rules judged against the repo's OWN rename history
    // (renamemine.h owns the mining, the join, the scoring AND the emission, the way --biggest-first does).
    // It walks git and reads the symbol table; it needs no graph. Exit 0 always — a measurement, not a
    // verdict: test/namingcalibrationcheck.sh is where the per-rule floor lives.
    if( cfg.namingCalibration )
    {
        return renamemine::writeNamingCalibrationReport( ing, d.root );
    }

    // --naming-consistency: §9.2 TIER A convention normalization — the corpus's own case-convention vote,
    // read-only, graph-free (namingconsistency.h owns the scan, the decision and the emission). Exit 0
    // always — a lens, not a gate.
    if( cfg.namingConsistency )
    {
        return namingconsistency::writeNamingConsistencyReport( ing, cfg.pageLimit, cfg.pageOffset, qvRootPrefix, qvRootAttr );
    }

    // --dead-code[=DIR]: HIGH-CONFIDENCE candidates only. Zero callers is incomplete whole-program evidence,
    // so the default reports source-defined free functions with explicit internal (`static`) linkage. External
    // entry points, methods, header definitions and declarations are excluded. There is no broad product mode,
    // so do not overload the directory filter with lower-confidence behavior.
    // Output: deterministic (sorted by file path then line), terse XML consistent with other report verbs.
    if( cfg.deadCode )
    {
        const auto* inRo = g.inEdges.rowOffsets();    // in-edge CSR row offsets: inDeg(i) = inRo[i+1]-inRo[i]
        std::vector<std::string> sourceByFile( ing.files.size() );
        std::vector<char>        sourceLoaded( ing.files.size(), 0 );
        const auto sourceFor = [ & ]( std::uint32_t fileId ) -> const std::string&
        {
            if( sourceLoaded[fileId] )
            {
                return sourceByFile[fileId];
            }
            sourceLoaded[fileId] = 1;
            std::FILE* file = std::fopen( diskPath( ing, fileId ).c_str(), "rb" );
            if( !file )
            {
                return sourceByFile[fileId];
            }
            std::fseek( file, 0, SEEK_END );
            const long byteCount = std::ftell( file );
            std::fseek( file, 0, SEEK_SET );
            if( byteCount > 0 )
            {
                sourceByFile[fileId].resize( std::size_t( byteCount ) );
                const std::size_t bytesRead = std::fread( sourceByFile[fileId].data(), 1, std::size_t( byteCount ), file );
                sourceByFile[fileId].resize( bytesRead );
            }
            std::fclose( file );
            return sourceByFile[fileId];
        };
        // lane/safe-delete: the scan itself now lives in sourceHasStaticToken (near isHeaderPath, above) —
        // --safe-delete's dead_code_candidate= asks the identical question for one already-resolved symbol
        // and needs the same predicate, not a second derivation of it. This lambda keeps only what is
        // --dead-code's own: the per-file sourceFor() cache amortizing the scan across every candidate.
        const auto hasStaticToken = [ & ]( const Symbol& symbol ) -> bool
        {
            return quality::symbolHasStaticLinkage( symbol, sourceFor( symbol.fileId ) );
        };

        // P2.2 (agent-friction round, 2026-08-29): a symbol whose OWN signature text is a registered
        // self-registering macro call (doctest/Catch2 TEST_CASE family, GoogleTest TEST/TEST_F/TEST_P,
        // Google Benchmark BENCHMARK family, plus any name a .ripwire_config register_macros= line adds —
        // see quality::kBuiltinRegisterMacros) is EXEMPT here too, not only from --quality-delta's dead
        // kind. hasStaticToken alone does not structurally exclude these: it scans [sigStartByte,
        // sigEndByte), which for a doctest/Catch2 title INCLUDES the title text — a TEST_CASE titled
        // "handles static config" contains the whole-word token "static" and was reported as high-
        // confidence dead-code before this fix (test/registermacrocheck.sh pins the repro). Reuses this
        // block's own sourceFor() cache rather than re-reading files via forEachSymbolBody.
        const std::vector<std::string> registerMacroNames = quality::registeredMacroNames( d.root );
        // F-13 — same disclosure --quality-delta's runQualityDelta prints, built once here too: an
        // unrecognized .ripwire_config key or an inert register_macros= name used to be a silent no-op on
        // this verb as well.
        const quality::RegisterMacroConfigDiagnostics dcConfigDiag  = quality::diagnoseRegisterMacroConfig( ing, d.root );
        const std::string                             dcConfigWarn = registerMacroConfigWarningAttr( dcConfigDiag );
        const auto isRegisteredMacroSymbol = [ & ]( const Symbol& symbol ) -> bool
        {
            const std::string& src = sourceFor( symbol.fileId );
            if( symbol.sigStartByte >= src.size() )
            {
                return false;
            }
            return quality::registersItself( symbol, src, std::string_view( src ).substr( symbol.sigStartByte ), registerMacroNames );
        };
        std::size_t registerMacroExcluded = 0;   // P2.2: disclosed count — see the header comment below
        std::size_t runnerRootExcluded    = 0;   // 0.6.6 D4: disclosed count (runner-root-excluded=, absent at 0)
        std::size_t decoratedExcluded     = 0;   // 0.6.6 D4 review: decorated Python defs, counted apart (decorated-excluded=)
        std::size_t valueRefExcluded      = 0;   // reference-as-value round: held as a VALUE by a table/field/argument (value-ref-excluded=)
        const rw::ValueRefIndex dcVri( ing );    // valuerefs.h — the same rows --callers shows, under its visibility rules
        // The value walk's depth cut over EVERY armed family (ingest_valuerefs.h kVrMaxDepth): a table entry below it was never
        // seen, so a listed function may still be held as a value there — disclosed beside value-ref-excluded=, absent when none.
        const rw::ValueRefIndex::DepthCuts dcDepthCut = dcVri.depthCutsFor( {}, /*everyFamily=*/true );

        // Optional path filter (--dead-code=DIR). §P0.3: this was a bare SUFFIX test, so it could only ever
        // match a FILENAME — every directory argument produced count="0" with confidence="high", and a typo'd
        // directory was byte-identical to a real one. It now matches a directory PREFIX, a trailing path
        // component, or the whole path, all at directory boundaries so `src` never matches `srcmut/` —
        // UNLESS the filter carries a leading ./, which anchors it at the repo root instead (§A10.6,
        // deadCodeFilterMatchesPath above: `./src` matches only the top-level src/ subtree, never an
        // interior `*/src/*` component that the bare `src` spelling also, correctly, matches).
        //
        // W3FIX: `root` is handed to the anchored arm so "position 0" means the repo root under EVERY root
        // spelling. Without it the anchored match compared the filter against an ABSOLUTE indexed path and
        // could never hit, so `ripwire /abs/repo --dead-code=./src` refused where `ripwire . --dead-code=./src`
        // answered. The unanchored (component-anywhere) arm never read the root and is untouched.
        const std::string_view dirFilterRaw = cfg.deadCodeDir;
        std::string_view       dirFilter = deadCodeStripDotSlash( dirFilterRaw );
        while( !dirFilter.empty() && dirFilter.back() == '/' )
        {
            dirFilter.remove_suffix( 1 ); // `test/` ≡ `test`
        }
        const bool anchoredAtRoot = dirFilterRaw.size() >= 2 && dirFilterRaw[ 0 ] == '.' && dirFilterRaw[ 1 ] == '/';
        const auto filterMatchesPath = [ & ]( std::string_view path ) noexcept -> bool
        {
            return deadCodeFilterMatchesPath( path, dirFilter, anchoredAtRoot, d.root );
        };

        // A filter that names nothing in the indexed tree is a user error, not a measurement: refuse loudly
        // rather than ship `count="0" confidence="high"` about a directory that was never crawled.
        if( !dirFilter.empty() )
        {
            bool filterHitsIndex = false;
            for( const std::string& indexedPath : ing.files )
            {
                if( filterMatchesPath( indexedPath ) ) { filterHitsIndex = true; break; }
            }
            if( !filterHitsIndex )
            {
                rw::emitTo( stderr, "ripwire: --dead-code={} matches no indexed path — a zero here would be a failure, not a measurement "
                                      "(pass a directory or file that exists in the tree, e.g. ripwire <dir> --dead-code=src)\n", std::string_view( dirFilterRaw.data(), dirFilterRaw.size() ) );
                return 1;
            }
        }

        // D1 TESTONLY-DEAD: a library function (not itself test code) whose EVERY indexed caller is a test symbol
        // (filter.h isTestSymbol: the shared test-path rule plus the in-file test conventions). Not dead and never in
        // count=: a test reaches it, a library caller nowhere in the index does. Only callers decide it, so an edge a
        // test reaches by name alone can only add a test caller, never hide a library one. Decorated and value-held
        // defs stay off (a registry or table may be the library's use). The name vetting below drops any row whose
        // name a non-test code file spells at all (a module-level call, an aliased import, a value), so a site the call
        // graph did not attribute cannot leave a used function on this list.
        std::vector<NodeId> testOnly;
        const auto testOnlyCandidate = [ & ]( const Symbol& s ) -> bool
        {
            return !isTestSymbol( ing, s.id ) && !quality::isConftestFile( ing.files[ s.fileId ] ) && !quality::pythonDecoratedDef( s, sourceFor( s.fileId ) ) && !dcVri.isValueReferenced( s.id )
                && everyCallerIsTest( ing, g, s.id );
        };

        // collect candidates: in-degree == 0, not exported, sorted for determinism
        std::vector<NodeId> candidates;
        candidates.reserve( 64 );
        for( const Symbol& s : ing.symbols )
        {
            if( s.kind != SymKind::Function )
            {
                continue; // methods and non-callable nodes are out of scope
            }
            if( s.sigEndByte >= s.endByte )
            {
                continue; // declarations have no deletion evidence
            }
            if( isHeaderPath( ing.files[s.fileId] ) )
            {
                continue; // may be instantiated by external TUs
            }
            // optional path filter: directory prefix, trailing component, or the whole path. Tested before the `static` read below, so a
            // filtered run reads only the filtered files (the filter has no side effect, and nothing between the two counted).
            if( !dirFilter.empty() && !filterMatchesPath( ing.files[s.fileId] ) )
            {
                continue;
            }

            // D1 TESTONLY-DEAD: Python's module-private convention is internal-interface evidence for the test-only rows
            // ONLY; a zero-caller row (count=) still needs the `static` token, exactly as before.
            const bool staticLinkage = hasStaticToken( s );
            if( !staticLinkage && !quality::underscorePrivateDef( rootRelPath( ing, s.fileId ), s ) )
            {
                continue; // external linkage may be an entry point/API
            }

            // in-degree == 0 → no call in the indexed tree reaches this symbol
            const std::uint32_t inDeg = inRo[ s.id + 1 ] - inRo[ s.id ];
            if( inDeg != 0 )
            {
                if( testOnlyCandidate( s ) )
                {
                    testOnly.push_back( s.id );   // vetted by name below, against every non-test reference
                }
                continue;
            }
            if( !staticLinkage )
            {
                continue; // Python private, zero callers: no `static` evidence, so never a count= row
            }
            if( isRegisteredMacroSymbol( s ) )
            {
                ++registerMacroExcluded;   // P2.2: self-registers via a static initializer — never dead-code
                continue;
            }
            if( quality::pythonDecoratedDef( s, sourceFor( s.fileId ) ) )
            {
                ++decoratedExcluded;   // 0.6.6 D4: decorated — a decorator may register it; its only "linkage" was a token
                continue;
            }
            if( quality::pythonRunnerRoot( ing.files[ s.fileId ], s, sourceFor( s.fileId ) ) )
            {
                ++runnerRootExcluded;   // 0.6.6 D4: a test runner reaches it — never dead-code
                continue;
            }
            // One entity, one reason: checked LAST, so a def a reason above already excluded is counted there only.
            if( dcVri.isValueReferenced( s.id ) )
            {
                ++valueRefExcluded;     // a dispatch table / field / argument holds it — not dead, not a proven call either
                continue;
            }
            candidates.push_back( s.id );
        }

        sortDeadCodeRows( ing, candidates );   // deterministic order: file path asc, then line asc, then name asc
        if( !testOnly.empty() )
        {
            dropTestOnlyEntryPoints( ing, testOnly );
            dropTestOnlySpelledInLibrary( ing, testOnly );
        }

        // DEAD-CODE-SCOPE: a filter is a question about those files, and an internal-linkage list says count=0 about a file of public
        // functions. So the PUBLIC free functions of the filtered files that no non-test caller reaches print after the d and to
        // rows, as the exported group (forunused.h collectExportedGroup: the --for table's verdicts, so a name a string, registry,
        // decorator or re-export holds reads v=unknown why=). Files are the first kDeadExportedFiles by path that hold such a
        // function; files_total= counts them all. Absent with no filter or no such file, so those answers are byte-identical.
        // First page only: the page offset is fixed for the verb, so a later page computes no group and its legend carries no clause for one.
        const bool wantExported = !dirFilter.empty() && cfg.pageOffset == 0;
        const auto [ exportedFiles, exportedFilesTotal ] = !wantExported ? DeadExportedFiles{} : deadExportedFiles( ing, g, filterMatchesPath, hasStaticToken, sourceFor );
        const auto listedAsRow = [ & ]( NodeId id ) { return std::ranges::contains( candidates, id ) || std::ranges::contains( testOnly, id ); };
        // the verb's own reads of the filtered files serve the group's text pass (classifyFiles reads only the rest)
        const auto heldSource = [ & ]( std::uint32_t f ) -> const std::string* { return f < sourceLoaded.size() && sourceLoaded[ f ] != 0 ? &sourceByFile[ f ] : nullptr; };
        const rw::unusedfile::ExportedGroup exported = exportedFiles.empty() ? rw::unusedfile::ExportedGroup{}
                                                                             : rw::unusedfile::collectExportedGroup( ing, g, dcVri, exportedFiles, listedAsRow, heldSource );

        rw::emitTo( stdout, "<!-- ripwire dead-code: source functions with internal linkage and no caller found in the indexed tree — a name-based "
                     "graph reading, not a confidence judgement (dynamic dispatch, reflection and macro-generated callers are invisible to it). "
                     "A bare-name filter matches by path COMPONENT: filter=\"src\" keeps any path with a src segment at any depth "
                     "(test/x/src/y.cpp included); anchor with ./ (filter=\"./src\") to pin the root-level directory only. "
                     "register-macro-excluded= counts symbols excluded because their OWN definition is a registered "
                     "self-registering test/benchmark macro call (doctest/Catch2 TEST_CASE family, GoogleTest TEST/TEST_F/TEST_P, "
                     "Google Benchmark BENCHMARK family, plus any name a .ripwire_config register_macros= line adds), or a Rust "
                     "#[test] or #[tokio::test] function: such a symbol registers itself through a static initializer or the test "
                     "harness, which the call graph cannot see, so zero in-edges on it is "
                     "not evidence of anything — never a finding, never gating, absent nothing (0 is printed, not omitted). "
                     "config-warnings= counts two DISCLOSED .ripwire_config problems, each also written to stderr — an "
                     "unrecognized key, and a register_macros= name matching no indexed symbol — never gating, present "
                     "only when non-zero. "
                     "runner-root-excluded= counts Python defs excluded because a test runner reaches them (pytest "
                     "test*/xunit hooks in test_*.py or *_test.py; test*/setUp-family methods of a class whose own bases name a "
                     "TestCase); decorated-excluded= counts decorated Python defs, excluded because a decorator MAY register "
                     "them (wrappers such as @staticmethod/@property/@lru_cache are included, and register nothing): Python has "
                     "no internal linkage, so such a row rested on a `static` token alone. Both are FLOORS, never findings, "
                     "absent at 0. A `static` inside a comment, or in a language where it is not the storage class (a Python "
                     "parameter, a TypeScript literal, a Rust lifetime), is not linkage evidence. "
                     "Graph evidence is local to the indexed tree; verify before deleting. {}{}-->",
                     // Reference-as-value round: beside its hyphenated siblings above, exactly when the root carries it.
                     ( std::string( rw::forUnusedOn() && cfg.deadCodeDir.find_first_of( "./" ) != std::string_view::npos ? "next= the for-verb table of this path's public defs, which this verb does not judge. " : "" )
                       + std::string( testOnly.empty() ? "" : "test-only=N (absent when 0): library functions whose every indexed caller "
                                                           "is test code (a test path, or an in-file test scope), listed as <to n= t= p= l=> rows "
                                                           "after the d rows on the first page; not dead and not in count=, the index holds no "
                                                           "library caller. Internal evidence as for d rows, or a Python leading-underscore name or "
                                                           "module/package (module-level defs); the name spelled whole-word in any non-test code file, outside its own "
                                                           "signature, or in a setup.cfg or pyproject entry point, or glob-imported (from m import *), keeps it off; "
                                                           "conftest.py defs are test code. A test helper "
                                                           "outside a test path, fixture files and test binaries named only in a build "
                                                           "file read as library callers (a miss), and a public helper package such as testing/ is listed as library code. A candidate, not proof: a use only in an unindexed "
                                                           "file (an .inc table, setup.py), a docs page or a name built at run time is invisible, so "
                                                           "verify before deleting. " )
                       + std::string( valueRefExcluded > 0 ? "value-ref-excluded=N (absent when 0): internal functions kept off this list because "
                                                           "a table, field or argument in ANOTHER function or at file scope holds them as a VALUE "
                                                           "(matched by name; it is not a proven call; the callers verb lists the sites); a function "
                                                           "that only stores itself is still listed. One entity, one reason: a def a reason above "
                                                           "already excluded is counted there only. "
                                                         : "" )
                       + std::string( exportedFiles.empty() ? "" : kDeadExportedLegend )
                       + rw::valueRefsDepthLegend( dcDepthCut.files > 0 ) ).c_str(),   // exactly when the root carries the depth disclosure
                     rw::graphCountFloorBrief( rw::graphGaugeClauses( g ) ).c_str() );
        // §P15/§P16: candidates is already deterministically sorted (path asc, line asc, name asc) and used to
        // print every candidate unconditionally — completeness was the whole contract, matching --uses' shape,
        // so it pages the same way: no historic display cap, discloseCap=false (un-paginated tag byte-identical).
        const PageWindow  dcPw = pageWindow( candidates.size(), cfg.pageLimit, cfg.pageOffset );
        char              dcAb[ kPageDisclosureCap ];
        // V2-7: a FILTERED zero must not be byte-identical to an unfiltered clean tree — with the ./-anchor
        // and component spellings now giving different answers for the same word, the root says which
        // filter produced this count. Absent = no filter, whole tree (never an empty filter="").
        std::string dcFilterAttr;
        if( !cfg.deadCodeDir.empty() )
        {
            std::vector<char> dcFiltEsc;
            dcFilterAttr = " filter=\"" + std::string( escapeXml( cfg.deadCodeDir, dcFiltEsc ) ) + "\"";
            // UNUSED-IN-FILE (forunused.h): this verb answers for internal linkage; a filter that names a path is often asking about public defs, so it names the verb that does
            if( rw::forUnusedOn() && cfg.deadCodeDir.find_first_of( "./" ) != std::string_view::npos )
            {
                dcFilterAttr += rw::nextAttrXml( rw::nextFlag( "--for=", std::string( "unused functions in " ) + std::string( cfg.deadCodeDir ) ) );
            }
        }
        // 0.6.6 D4: runner-root-excluded= is absent at 0, so a tree with no Python test/decorated root is byte-identical
        const std::string runnerRootAttr = ( runnerRootExcluded == 0 ? std::string() : std::format( " runner-root-excluded=\"{}\"", runnerRootExcluded ) )
                                         + ( decoratedExcluded == 0 ? std::string() : std::format( " decorated-excluded=\"{}\"", decoratedExcluded ) )
                                         + ( valueRefExcluded == 0 ? std::string() : std::format( " value-ref-excluded=\"{}\"", valueRefExcluded ) )
                                         + rw::valueRefsDepthAttrXml( ing, dcDepthCut, rw::VrRender{ qvSingleRoot, qvRootPrefix } );   // absent when no cut
        const std::string testOnlyAttr = testOnly.empty() ? std::string() : std::format( " test-only=\"{}\"", testOnly.size() );   // D1: absent at 0
        rw::emitTo( stdout, "<dead-code count=\"{}\" evidence=\"internal-linkage+zero-callers\" register-macro-excluded=\"{}\"{}{}{}{}{}{}{}>",
                     candidates.size(), registerMacroExcluded, runnerRootAttr, testOnlyAttr,
                     dcFilterAttr.c_str(),
                     pageDisclosure( dcAb, sizeof( dcAb ), dcPw.end - dcPw.begin, candidates.size(), dcPw.end,
                                     cfg.pageLimit, cfg.pageOffset, false ),
                     qvRootAttr.c_str(), dcConfigWarn.c_str(),
                     rw::graphCountFloorAttrXml( g ).c_str()  );   // H5/M15: gauge + marker; "zero callers" is a claim about the name-based CSR — a floor
        std::vector<char> dcEsc;
        for( std::size_t candidateIndex = dcPw.begin; candidateIndex < dcPw.end; ++candidateIndex )
        {
            emitDeadCodeRow( ing, candidates[ candidateIndex ], "d", qvSingleRoot, qvRootPrefix, dcEsc );
        }
        for( std::size_t testOnlyIndex = 0; cfg.pageOffset == 0 && testOnlyIndex < testOnly.size(); ++testOnlyIndex )   // first page only (offset 0): never repeated
        {
            emitDeadCodeRow( ing, testOnly[ testOnlyIndex ], "to", qvSingleRoot, qvRootPrefix, dcEsc );
        }
        if( !exportedFiles.empty() )   // first page only (wantExported), like the to rows
        {
            rw::emitRaw( stdout, deadExportedGroupXml( ing, exported, exportedFiles.size(), exportedFilesTotal, qvSingleRoot, qvRootPrefix ).c_str() );
        }
        rw::emitRaw( stdout, "</dead-code>" );
        return 0;
    }
    return std::nullopt;
}

// --edit-check=SYM (B11/L5): "did MY edit change a contract someone depends on", at edit time, for ONE
// symbol — --quality-delta answers the same question per-DIFF at commit time; this is the fast targeted
// entry point. Resolves SYM exactly like --around/--lego
// (resolveFocus — file:name disambiguates), then compares the WORKING-TREE symbol against the git-HEAD
// baseline (computeHeadSnapshot — the SAME qheadsnap/qsnap cache family --quality-delta's T0.1 auto-baseline
// uses, so a warm run is a cache-blob read, never a fresh git-archive/ingest/clone-detection pass — that is
// what keeps this under the ≤100ms warm budget the gate asserts, unlike --quality-delta's own ~250ms+
// per-call clone recompute over the whole tree). Reuses B10.2's per-canonId MAX-aggregation over the overload
// set (same file+scope+name share one g.canonId) for the was/now params + publicness comparison — NOT a
// single arbitrarily-iterated overload — so a low-param overload can never manufacture a phantom
// contract-change (the exact trap B10 fixed in quality.h; re-implementing it single-overload here would
// reintroduce it). status is exactly one of unchanged / new-symbol / contract-change, and it is the JOIN of
// three facts, not of the was/now pair alone (editcheck.h's editCheckVerdict owns the derivation and its
// reasoning; change= names which fact carried a contract-change):
//   new-symbol       — SYM's canonical id has no baseline record at all (absent from base.locBySym, the same
//                       "existed at baseline in ANY form" test quality.h's api-surface kind uses). Never
//                       escalated: there was no contract to change.
//   contract-change   — SYM existed at baseline AND at least one of THREE was-vs-now facts moved: the params
//                       MAX, publicness, or the definition COUNT (defs_was= vs the root's defs=). The third
//                       exists because the MAX fold is blind to an overload REMOVED below it — both sides keep
//                       the same max while a call site stops binding, and answering "unchanged" there is a
//                       false reassurance from the one verb whose value is the headline word. change= names
//                       which fact carried it; it adds broken-callers as corroboration but never as the sole
//                       cause, because incompatible= describes the CURRENT tree rather than the edit.
//   unchanged         — SYM existed at baseline and none of the three moved (a body-only edit is unchanged by
//                       design: this checks the CONTRACT, not the body — that is --quality-delta's
//                       short-horizon-churn kind's job).
// A non-git root / no HEAD degrades to new-symbol (nothing to compare against) with a DISCLOSE —
// never a crash; only an unresolvable SYM refuses loudly (below).
//
// 1-hop callers (reuse the --callers 1-hop in-edge walk, unioned over the whole overload set) are listed with
// any call-site flagged INCOMPATIBLE when its argument count is reliably counted (argCountKnown) AND no
// surviving overload could accept it — every overload with a FIXED arity (arityExact!=0) disagrees, and none
// is a variadic/default-arg/implicit-receiver wildcard that an argument count could never disprove
// (editcheck.h::editCheckImplicitReceiver adds the Python/Ruby half that arityExact cannot express), evaluated
// against the CURRENT (post-edit) overload set.
//
// One-sided IN THE ARITY, not a proof of BINDING — and the emitted legend says so rather than promising
// "provably … never a guess". Call edges are name-based, so a receiver-qualified call to a same-named callee
// this tool does not index is measured against the one definition it does index; an untouched, compiling tree
// therefore carries a nonzero incompatible= on a handful of shared names. See editcheck.h's measurement note
// for the swept numbers and why no cheap sound filter exists.
//
// The contract-comparison core (EditCheckContract / editCheckOverloadSet / editCheckContractVsHead /
// editCheckIncompatibleFlags / editCheckCallers / the whole <edit-check> XML assembler) now lives in
// editcheck.h (L4) as editCheckBundleText() — shared verbatim with the MCP edit_check verb (mcpverbs.h's
// editCheckText()). This handler only resolves the CLI's symbol spec (the shared resolver + the did-you-mean
// refusal message + the §A6a ambiguity refusal) and hands the resolved node to that ONE assembler, this round
// also passing d.notesPtr so a note targeting SYM (or its file) surfaces as a <note> child, the same row
// grammar --for/--expand already use (editCheckBundleText's `ni` parameter defaults to nullptr, so the MCP
// call site is untouched and stays notes-inert for now).
//
// §A6a — an AMBIGUOUS bare name is REFUSED, not silently narrowed. resolveFocus() answers "the tower-front
// definition with this name", which is the right answer for --around's ego graph and the WRONG one here: this
// verb's whole value is "did I break a contract?", and answered about a definition the agent never edited it
// returns status="unchanged" — reassurance for the wrong symbol. Its siblings can union (--callers reports
// defs="3" and lists the union); a CONTRACT cannot be unioned, so the only honest answers are one definition
// or a refusal that says how to name one. The resolver moves to resolveAllByNameQualified (every match, not
// one tower pick) — byte-identical on any selector that matched exactly one definition site, and it accepts a
// canonical id too, which is the spelling the refusal has to offer when a file alone cannot separate two
// scopes in one file.
std::optional<int> runEditCheck( const MainDispatch& d )
{
    using namespace rw;
    const Config&        cfg = d.cfg;
    const IngestResult&  ing = d.ing;

    if( cfg.editCheckSym.empty() )
    {
        return std::nullopt;
    }

    // H1: the out-param is the decl→def widening's RESIDUE — same-named definitions this selector found and could not tie
    // to the file it named. callers=/incompatible= are read from the one definition picked below, so unreported, a drop
    // reached the reader as incompatible="0": a no-broken-callers reading about a definition nobody read. The --dry-run
    // preview re-resolves on the tree it measures and reports its own (editpreview.h).
    std::size_t               ecUnprovenDefs = 0;
    const std::vector<NodeId> matches        = resolveAllByNameQualified( ing, cfg.editCheckSym, &ecUnprovenDefs );
    if( matches.empty() )
    {
        // §B4.2: the shared refusal — see selectorrefuse.h. A `file:name` whose FILE half is the fault used
        // to read as "that symbol does not exist", which sends an agent hunting for a rename that never was.
        rw::emitTo( stderr, "{}\n", selectorNotFoundMessage( ing, "ripwire: --edit-check symbol not found: ",
                                                               cfg.editCheckSym, "--edit-check=" ).c_str() );
        return 1;
    }

    // the C/C++ declaration/definition fold is the post-hoc verb's (editcheck.h editCheckFoldDeclGroups); the preview
    // below splices over ONE definition span, so it keeps one group per (file, scope) and refuses as before
    const std::vector<EditCheckGroup> groups = editCheckGroups( ing, d.g, matches,
                                                                EditCheckFold{ !editPreviewRequested( cfg ),
                                                                               editCheckStaleProofFor( d.root, cfg.maxFileBytes, cfg.excludes ) } );
    if( groups.size() > 1 )
    {
        rw::emitTo( stderr, "ripwire: --edit-check: {}\n",
                      editCheckAmbiguousMessage( cfg.editCheckSym, groups, "--edit-check=", matches.size() ).c_str() );
        return 1;
    }
    const NodeId focus = groups[0].focusNode;

    // card A1 — the PRE-APPLY fork. Everything above (resolution, the not-found refusal, the §A6a ambiguity
    // refusal) is shared verbatim, because a preview that resolved its target differently from the post-hoc
    // verb would be answering about a different definition. Below the fork the preview splices the payload
    // over THIS definition's span, re-derives the tree, and calls the SAME assembler; refusals from it are
    // the same shape as this handler's own (stderr, exit 1, nothing on stdout).
    if( editPreviewRequested( cfg ) )
    {
        std::string payload, payloadErr;
        if( !rw::editpreview::readPayload( cfg.editPayload, cfg.maxFileBytes, payload, payloadErr ) )
        {
            rw::emitTo( stderr, "ripwire: --edit-check --dry-run: {}\n", payloadErr.c_str() );
            return 1;
        }
        const rw::editpreview::Outcome preview = rw::editpreview::run( ing, d.g, d.root, cfg.maxFileBytes, cfg.excludes,
                                                                        d.valueUses, cfg.editCheckSym, focus, payload, d.notesPtr,
                                                                        cfg.pageLimit, cfg.pageOffset );
        if( !preview.ok )
        {
            rw::emitTo( stderr, "ripwire: --edit-check --dry-run: {}\n", preview.message.c_str() );
            return 1;
        }
        std::fwrite( preview.xml.data(), 1, preview.xml.size(), stdout );
        return 0;
    }

    // 2026-09-10: --limit/--offset window the UNFLAGGED context rows and nothing else (editcheck.h,
    // editCheckRowWindow). cli.h's honorsPaging() lists this verb, so the pair reaches here rather than
    // being refused, and 0/0 — the un-spelled window — is the default cap, not "unbounded".
    const std::string xml = editCheckBundleText( ing, d.g, d.root, cfg.maxFileBytes, cfg.excludes, focus, d.notesPtr,
                                                  /*preview=*/false,
                                                  // idea #11: an unchanged, unflagged contract is its verdict line under EVERY legend
                                                  // posture (L1: the legend dial never moves the payload); --limit lists the rows
                                                  EditCheckPage{ cfg.pageLimit, cfg.pageOffset, /*verdictOnly=*/true, cfg.editCheckSym },
                                                  ecUnprovenDefs, d.notesDegraded );   // L3 follow-up (CodeRabbit 4053600616)
    if( !cfg.laneTask.empty() )
    {
        // LIKELY TO CHANGE TOO (forgiven.h): the --task's final --for order, SYM the one anchor — spliced after the contract part
        std::string withLikely = xml;
        editCheckSpliceLikely( withLikely, ing, d.root, likelyPartners( ing, d.g, computeLensRanking( d, cfg.laneTask ).rank, { focus } ) );
        std::fwrite( withLikely.data(), 1, withLikely.size(), stdout );
        return 0;
    }
    std::fwrite( xml.data(), 1, xml.size(), stdout );
    return 0;
}

}   // namespace — verbs_quality.h section of main.cpp
