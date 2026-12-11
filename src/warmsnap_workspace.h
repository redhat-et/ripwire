#pragma once
// warmsnap_workspace.h — the warm snapshot of a MULTI-ROOT run (MULTIROOT-WARMSNAP, 2026-12-08).
//
// WHY. `ripwire omni vllm …` (a plugin repo beside its host) merged two per-root ingests on every call: each root's crawl
// was walked, each blob was decoded, the two were merged, and the graph was resolved again. The blobs were hit, so the
// parse was free, but the model and the graph were rebuilt from 1.06 GB of blobs: 12.9-19.3 s for a warm --callers and
// 50-81 s for a warm --for, where one root alone is served in about a second (repo-study BRIEF-multiroot-warmsnap).
//
// WHAT IS STORED. One snapshot file of the same format as a single root's (warmsnap.h), holding the MERGED model and the
// MERGED graph. Only its TREE section differs: it is an envelope of one TREE record per root, in canonical root order,
// each exactly the record that root's own crawl captures (warmsnap.h recordTree), beside the parse-cache facts that root's
// blob would print on a RIPWIRE_CACHE_STATS line. The per-root blobs stay as they are: an edit in one root still dirties
// only that root's blob.
//
// WHEN IT IS SERVED. Every root's TREE record replays (each root's crawl, stat for stat, as a single root's does), and then
// the MODEL and the GRAPH are read under the same guards a single root's are. One root that does not replay — an edit, a
// new file, a moved git input — and the run ingests every root as it always did (the roots that still replay skip their
// walk inside that ingest), merges, and records again. A refusal changes cost, never content.
//
// THE KEY. The options key (warmsnap.h optionsKeyOf, one per root) of every root in canonical order, beside its label, its
// spelling and its realpath, AND the roots as the user typed them, in that order. Root order is in the key because labels
// and id offsets follow it: `ripwire A B` and `ripwire B A` never share a snapshot (test/multirootsnapcheck.sh arm (O)).
// The name's blob field is the digest of every root's blob identity in order, so a rewritten blob in any root names
// another file. The name's root field is the FIRST canonical root's key: the snapshot is a companion of that root's
// served group (quality.h ServedGroupEviction), so the byte-budget sweep counts it, dates it by that group's last use and
// takes it with that root's last parse blob.
#include "warmsnap_model.h"
#include "workspace.h"   // WorkspaceRoot, appendLabeledCrawl / setWorkspaceRootTables: the merged crawl a load rebuilds
#include "ingest.h"      // warmSnapOptionsKey / warmSnapBlobIdentity: the per-root keys ingest() itself computes
#include "infra/emit.h"  // rw::emitTo, faultSwitchOnOnce: the per-root cache-stats lines, the gate's mutants

#include <chrono>     // the workspace session's start: the racy rule's reference for the GRAPH's dependency rows
#include <memory>     // one heap Session per root: Session is neither copyable nor movable
#include <optional>
#include <span>

namespace rw::warmsnap
{

inline constexpr std::uint64_t kWorkspaceTreeMagic = 0x3130'4545'5254'5357ull;   // "WSTREE01"

// Mutants for test/multirootsnapcheck.sh (dev builds only: rw::faultSwitchOnOnce is constexpr false under NDEBUG). Each
// breaks one property the gate's arms hold, so the gate shows it catches that break:
struct FaultWsKeyFirstRoot {};       // RIPWIRE_FAULT_WSSNAP_KEY_FIRST_ROOT=1: the key and the name hold the first root only (arm (K))
struct FaultWsTreeKeyFirstRoot {};   // RIPWIRE_FAULT_WSSNAP_TREEKEY_FIRST_ROOT=1: the tree key is the first root's only (arm (E))
struct FaultWsNoOrder {};            // RIPWIRE_FAULT_WSSNAP_NO_ORDER=1: the typed root order is out of the key (arm (O))

// One root's parse-cache facts as its own RIPWIRE_CACHE_STATS line would print them on a run the snapshot serves.
struct WorkspaceRootFacts
{
    std::uint64_t files = 0, cachedRecords = 0, blobEntries = 0;
};

// The per-root sessions of one multi-root run: each is armed around its root's ingest (ingest.cpp, Session::workspacePart),
// where it replays or records that root's crawl and pins its tree key. The workspace session (main.cpp's `warmSnap`) owns
// the file; these hold views into its TREE envelope.
struct WorkspaceParts
{
    std::vector<std::unique_ptr<Session>> roots;
    std::vector<std::string>              blobPaths;     // each root's parse cache blob (main.cpp defaultCachePath)
    std::vector<WorkspaceRootFacts>       storedFacts;   // from the file's envelope: what a served run prints per root
};

// The digest of every root's blob identity in order; nullopt when some root has no readable blob (nothing to name a
// snapshot after: the run is cold for that root, and records under the identities it leaves behind).
inline std::optional<std::uint64_t> workspaceBlobIdentity( const std::vector<std::string>& blobPaths )
{
    const bool firstRootOnly = rw::faultSwitchOnOnce<FaultWsKeyFirstRoot>( "RIPWIRE_FAULT_WSSNAP_KEY_FIRST_ROOT" );
    Out        o;
    for( const std::string& path : std::span( blobPaths ).first( firstRootOnly ? std::min<std::size_t>( 1, blobPaths.size() ) : blobPaths.size() ) )
    {
        const std::optional<std::uint64_t> id = warmSnapBlobIdentity( path );
        if( !id )
        {
            return std::nullopt;
        }
        o.u64( *id );
    }
    return depwatch::digest64( o.bytes );
}

inline std::string workspaceSnapshotPath( const Session& ws, const std::vector<std::string>& blobPaths )
{
    const std::optional<std::uint64_t> id = workspaceBlobIdentity( blobPaths );
    return id ? snapshotPath( ws.rootKey, ws.optionsKey, *id ) : std::string{};
}

// Split the file's TREE envelope into the per-root sessions: root i replays only its own record. A file with no envelope,
// or one for another number of roots, leaves every root to walk.
inline void splitWorkspaceTree( Session& ws, WorkspaceParts& parts )
{
    const std::size_t n = parts.roots.size();
    parts.storedFacts.assign( n, WorkspaceRootFacts{} );
    for( std::unique_ptr<Session>& p : parts.roots )
    {
        p->why = ws.fileOk ? Why::Ok : ws.why;
    }
    if( !ws.fileOk || ws.treeSection.empty() || !sectionIntact( ws, Sec::Tree ) )
    {
        return;
    }
    In                            in{ ws.treeSection };
    std::vector<std::string_view> trees( n );
    const bool                    shaped = in.u64() == kWorkspaceTreeMagic && in.u64() == n;
    for( std::size_t i = 0; shaped && i < n && in.ok; ++i )
    {
        parts.storedFacts[ i ] = { in.u64(), in.u64(), in.u64() };
        trees[ i ]             = in.view();
    }
    if( !VALIDATE( shaped && in.ok && in.p == in.e, "warmsnap: the workspace TREE envelope does not parse" ) )
    {
        parts.storedFacts.assign( n, WorkspaceRootFacts{} );
        return;
    }
    for( std::size_t i = 0; i < n; ++i )
    {
        Session& p = *parts.roots[ i ];
        p.fileOk   = !trees[ i ].empty();
        p.treeSection = trees[ i ];
        p.sectionState[ std::size_t( Sec::Tree ) ] = 1;   // the envelope's digest is the workspace section's, verified above
    }
}

// Arm the workspace session and one session per root, and open the snapshot this configuration names.
// `typedRoots`: the roots as the user typed them, in that order (the key's order field).
inline void armWorkspace( Session& ws, WorkspaceParts& parts, const std::vector<WorkspaceRoot>& roots, const std::vector<std::string>& typedRoots,
                          const std::vector<std::string>& excludes, std::size_t maxFileBytes, bool respectGitignore, bool rich )
{
    EXPECTS( parts.blobPaths.size() == roots.size() && !roots.empty(), "one blob path per workspace root" );
    const bool firstRootOnly = rw::faultSwitchOnOnce<FaultWsKeyFirstRoot>( "RIPWIRE_FAULT_WSSNAP_KEY_FIRST_ROOT" );
    Out        key;
    key.str( "multi-root" );
    if( !rw::faultSwitchOnOnce<FaultWsNoOrder>( "RIPWIRE_FAULT_WSSNAP_NO_ORDER" ) && !firstRootOnly )
    {
        key.strs( typedRoots );
    }
    key.u64( roots.size() );
    parts.roots.clear();
    for( const WorkspaceRoot& r : roots )
    {
        auto part           = std::make_unique<Session>();
        part->workspacePart = true;
        part->richView      = rich;
        if( parts.roots.empty() || !firstRootOnly )
        {
            key.str( r.label );
            key.str( r.arg );
            key.str( r.real );
            key.str( quality::cacheRootKeyHex( r.arg ) );
            key.u64( warmSnapOptionsKey( r.arg, excludes, maxFileBytes, r.label, respectGitignore ) );
        }
        parts.roots.push_back( std::move( part ) );
    }
    ws.blobPath   = parts.blobPaths.front();
    ws.rootKey    = quality::cacheRootKeyHex( roots.front().arg );   // a companion of the first root's served group
    ws.optionsKey = viewKeyOf( depwatch::digest64( key.bytes ), ws.ignoreTests );
    ws.richView   = rich;
    ws.startNs    = std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::system_clock::now().time_since_epoch() ).count();
    ws.path       = workspaceSnapshotPath( ws, parts.blobPaths );
    openSnapshot( ws );
    splitWorkspaceTree( ws, parts );
}

// The merged crawl of the replayed roots: mergeWorkspaceIngests' file and root tables, without a parse (the MODEL holds the rest).
inline IngestResult mergedWorkspaceCrawl( std::vector<IngestResult>& crawls, const std::vector<WorkspaceRoot>& roots )
{
    IngestResult m;
    for( std::size_t i = 0; i < roots.size(); ++i )
    {
        appendLabeledCrawl( m, crawls[ i ], roots[ i ], std::uint32_t( i ) );
    }
    setWorkspaceRootTables( m, roots );
    return m;
}

// RIPWIRE_CACHE_STATS on a served workspace: each root's parse pool line, for the runs it did not have to make.
inline void replayWorkspaceCacheStats( const WorkspaceParts& parts )
{
    if( std::getenv( "RIPWIRE_CACHE_STATS" ) == nullptr )
    {
        return;
    }
    for( const WorkspaceRootFacts& f : parts.storedFacts )
    {
        rw::emitTo( stderr, "ripwire: cache-stats reparsed=0 reused={} files={} cached_records={} blob_entries={} warm_growths=0 parse_threads=0\n",
                    f.files, f.files, f.cachedRecords, f.blobEntries );
    }
}

// The merged model for a workspace whose every root replays, or false (`out` untouched) and the run ingests every root.
inline bool loadWorkspaceModel( Session& ws, WorkspaceParts& parts, const std::vector<WorkspaceRoot>& roots, IngestResult& out )
{
    const auto refuse = [ & ]( Why why ) noexcept
    {
        ws.modelWhy = why;
        ws.refuse( why );
        return false;
    };
    if( !ws.fileOk )
    {
        return false;   // why= already says absent / version / options / ...
    }
    std::vector<IngestResult> crawls( roots.size() );
    for( std::size_t i = 0; i < roots.size(); ++i )
    {
        Session& p = *parts.roots[ i ];
        if( !replayTree( p, crawls[ i ] ) )
        {
            return refuse( p.why == Why::Ok ? Why::NoSection : p.why );
        }
    }
    if( ws.modelSection.empty() )
    {
        return refuse( Why::NoSection );
    }
    if( !sectionIntact( ws, Sec::Model ) )
    {
        return refuse( Why::Checksum );
    }
    if( const Why richRefused = richSectionWhy( ws ); richRefused != Why::Ok )
    {
        ws.richWhy = richRefused;
        return refuse( richRefused );
    }
    IngestResult m = mergedWorkspaceCrawl( crawls, roots );
    BlobFacts    blob;
    if( !readModel( ws.modelSection, ws.richView ? ws.richSection : std::string_view{}, m, blob ) || ( ws.richView && !readRich( ws.richSection, m ) ) )
    {
        return refuse( Why::Checksum );
    }
    ws.treeReplayed = true;
    ws.modelLoaded  = true;
    ws.modelWhy     = Why::Ok;
    ws.richLoaded   = ws.richView;
    ws.richWhy      = ws.richView ? Why::Ok : ws.richWhy;
    ws.treeKey      = ws.fileTreeKey;   // every root replayed the tree the file was keyed on
    ws.treeKeyValid = true;
    replayWorkspaceCacheStats( parts );
    out = std::move( m );
    refreshServedMtime( ws );   // the sweep dates the first root's group by its last served run (CACHE-KEY)
    return true;
}

// After every root's ingest: the workspace's tree key (every root's, in order), its TREE envelope (every root's carried
// record), and the snapshot's name under the blobs as they stand now (a root that re-parsed rewrote its blob).
inline void recordWorkspaceTree( Session& ws, WorkspaceParts& parts )
{
    Out key, tree;
    key.u64( parts.roots.size() );
    tree.u64( kWorkspaceTreeMagic );
    tree.u64( parts.roots.size() );
    bool valid = true, replayed = true;
    const bool firstTreeOnly = rw::faultSwitchOnOnce<FaultWsTreeKeyFirstRoot>( "RIPWIRE_FAULT_WSSNAP_TREEKEY_FIRST_ROOT" );
    for( std::unique_ptr<Session>& p : parts.roots )
    {
        if( p == parts.roots.front() || !firstTreeOnly )
        {
            key.u64( p->treeKey );
        }
        valid    = valid && p->treeKeyValid;
        replayed = replayed && p->treeReplayed;
        ws.coldBlob        = ws.coldBlob || p->coldBlob;
        ws.blobUnpublished = ws.blobUnpublished || p->blobUnpublished;
        const BlobFacts facts = p->partFacts.value_or( BlobFacts{} );
        tree.u64( p->partFiles );
        tree.u64( facts.cachedRecords );
        tree.u64( facts.blobEntries );
        tree.str( carriedSection( *p, Sec::Tree ) );   // a root without facts (a bridge document): recordWorkspaceModel records no MODEL
    }
    ws.treeKey          = depwatch::digest64( key.bytes );
    ws.treeKeyValid     = valid;
    ws.treeReplayed     = replayed;
    ws.treeOut          = std::move( tree.bytes );
    ws.treeSectionFresh = true;
    ws.path             = workspaceSnapshotPath( ws, parts.blobPaths );
}

// Store the merged model (recordWarmModel's rules, for the workspace): not when it is already on disk for this tree, not
// when the rule says a run that parsed holds back, not when any root's blob write failed or its facts could not be pinned.
inline void recordWorkspaceModel( Session& ws, const WorkspaceParts& parts, const IngestResult& merged )
{
    const bool stored = ws.fileOk && ws.fileTreeKey == ws.treeKey && !ws.modelSection.empty() && sectionIntact( ws, Sec::Model );
    if( ( stored && richStoredFor( ws ) ) || !mayStoreBuilt( ws, merged.reparsedFiles, merged.memoryStop.isSet() ) || ws.blobUnpublished )
    {
        return;
    }
    if( stored )
    {
        recordWarmRich( ws, merged );
        return;
    }
    BlobFacts facts;
    for( const std::unique_ptr<Session>& p : parts.roots )
    {
        if( !p->partFacts )
        {
            return;
        }
        facts.cachedRecords += p->partFacts->cachedRecords;
        facts.blobEntries   += p->partFacts->blobEntries;
        facts.bridgeBlobs.insert( facts.bridgeBlobs.end(), p->partFacts->bridgeBlobs.begin(), p->partFacts->bridgeBlobs.end() );
    }
    recordSection( ws, Sec::Model, [ & ]( Out& o ) { writeModel( o, merged, facts ); } );
    recordWarmRich( ws, merged );
}

}   // namespace rw::warmsnap
