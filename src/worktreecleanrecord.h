#pragma once

// worktreecleanrecord.h — NOTFOUND-EXTERNAL item 2: the CLEAN-TREE record, which lets the not-found rename probe skip its git
// children on a working tree that git already said holds no indexed file changed against HEAD.
//
// WHY. crossref.h worktreeRenameOf asks git three questions before it can say "no rename" (gitRepoHasHistory, then `diff HEAD`
// and `ls-files --others` for the changed paths). On a loaded machine each child costs seconds (repo-study BRIEF-notfound-
// external.md: 90 % of a not-found --callers' main thread on vllm-omni). The probe's answer is a function of WHICH indexed files
// differ from HEAD: a rename candidate must sit in one of them. When that set was empty and nothing it depends on has moved, it
// is still empty, and the probe's answer is still "none".
//
// WHAT IT HOLDS. gitstampcache.h's record (its dependency set: discovery, HEAD, the branch ref, packed-refs and history files,
// every config file git read, the process environment's key) plus two rows of its own, and ONE answer:
//   * the git index, as a whole-file digest — staging, unstaging and a tracked/untracked switch all rewrite it;
//   * the TREE SIGNATURE, a digest over every indexed file's root-relative path and its lstat signature (size, mtime and ctime in
//     nanoseconds, inode, device: warmsnap.h StatSig, the snapshot's own replay test) — an edit, a new, moved or deleted indexed
//     file, and an ignore-rule change that adds or drops an indexed file all move it;
//   * the answer row `rename-probe clean <signature>`, written only after a probe whose git listing named no indexed path.
// Paths git quoted (a byte forced it) cannot be matched to an indexed path, so a listing with any quoted path records nothing.
//
// WHEN IT IS WRITTEN. Only by a probe that asked git, and only when every dependency and the tree signature read the same AFTER
// the git listing as they did before it (the bracket gitstampcache.h uses). Anything that cannot vouch — doubt in a dependency
// read, a GIT_* variable that may redirect discovery (gitstampcache.h isBypassedByEnvironment, RIPWIRE_NO_GITSTAMP_CACHE too) —
// records nothing and serves nothing.
//
// WHO USES IT. The CLI's not-found answers (selectorrefuse.h notFoundNear, the caller passes !--no-cache). The MCP and LSP servers
// never do, as with the STAMP record. Test hook RIPWIRE_TEST_NOTFOUND_MUTANT=probeclean: never served ([M-probeclean]).
// Gate: test/notfoundexternalcheck.sh ([P-clean], the [C-*] rename cases after a clean record).

#include "gitstampcache.h"        // Record / collectRecord / serialize / deserialize / readDep / depsStillRead / environmentKey
#include "notfoundmutant.h"       // notFoundMutant — [M-probeclean]
#include "quality.h"              // shaKeyedCachePath / cacheRootKeyHex / readQSnapBlob / atomicWriteFile
#include "warmsnap.h"             // statSig / Out
#include "model.h"
#include "infra/emit.h"   // rw::formatTo — the answer row's key
#include "infra/os.h"
#include "infra/sortutil.h"
#include "infra/Diagnostics.h"
#include "infra/profileScope.h"

#include <climits>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rw::cleanrecord
{

// Every indexed file under `root`: its root-relative path and its lstat signature, digested in ing.files order (deterministic).
inline std::uint64_t treeSignature( const IngestResult& ing, const std::string& root )
{
    PROFILE_SCOPE_DESCRIBE( "cleanrecord: lstat every indexed file for the clean-tree record" );
    warmsnap::Out o;
    o.bytes.reserve( ing.files.size() * 64 );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        o.str( relForHash( ing.files[ f ], root ) );
        o.pod( warmsnap::statSig( diskPath( ing, f ).c_str(), /*follow=*/false ) );
    }
    return depwatch::digest64( o.bytes );
}

inline std::string answerKey( std::uint64_t signature )
{
    char key[ 64 ];
    rw::formatTo( key, sizeof( key ), "rename-probe clean {:016x}", static_cast<unsigned long long>( signature ) );
    return key;
}

// Whether the changed-path listing names no indexed path (false on a git-quoted line: it cannot be matched).
inline bool namesNoIndexedPath( const IngestResult& ing, const std::string& root, const std::vector<std::string>& changedSorted )
{
    if( std::ranges::any_of( changedSorted, []( const std::string& p ) { return !p.empty() && p.front() == '"'; } ) )
    {
        return false;
    }
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( sortutil::binarySearch( changedSorted.begin(), changedSorted.end(), relForHash( ing.files[ f ], root ) ) )
        {
            return false;
        }
    }
    return true;
}

// One probe's use of the record: served() before any git child; recordIfClean() after the listing.
class Probe
{
public:
    Probe( const IngestResult& ing, const std::string& root, bool isWanted ) : ing_( ing ), root_( root )
    {
        isWanted_ = isWanted && notFoundMutant() != NotFoundMutant::ProbeClean && !gitstampcache::isBypassedByEnvironment()
                 && hasEnclosingGitRepo( root );
        char real[ PATH_MAX ];
        if( !isWanted_ || os::realpath( root.c_str(), real ) == nullptr )
        {
            isWanted_ = false;
            return;
        }
        rootReal_ = real;
        path_     = quality::shaKeyedCachePath( "qclean", quality::cacheRootKeyHex( root ), std::string{}, root + '\x1f' + rootReal_ );
    }

    // true: the record proves no indexed file differs from HEAD, so the probe can answer "none" with no git child
    bool served()
    {
        if( !isWanted_ )
        {
            return false;
        }
        const std::optional<std::string> bytes = quality::readQSnapBlob( path_ );
        if( !bytes )
        {
            return false;
        }
        const std::optional<gitstampcache::Record> rec = gitstampcache::deserialize( *bytes );
        if( !rec || rec->root != root_ || rec->rootReal != rootReal_ || rec->answers.size() != 1
            || rec->envKey != gitstampcache::environmentKey( rec->topDir, rec->gitDir ) || !gitstampcache::depsStillRead( rec->deps ) )
        {
            return false;
        }
        return rec->answers.front().cmd == answerKey( signature() );
    }

    // Before the git listing: the dependency set and the signature the bracket compares against (one git child, memoized).
    void arm()
    {
        if( !isWanted_ )
        {
            return;
        }
        std::optional<gitstampcache::Record> fresh = gitstampcache::collectRecord( root_, rootReal_ );
        if( !fresh )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "no clean-tree record this run: the next not-found probe asks git again" );
            return;
        }
        depwatch::Dep index{ fresh->gitDir + "/index", depwatch::Seam::WholeFile, 0 };
        index.answer = gitstampcache::readDep( index );
        if( index.answer == gitstampcache::kDoubt )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "the git index cannot vouch (a symlink, unreadable or over 64 MiB): no clean-tree record" );
            return;
        }
        fresh->deps.push_back( std::move( index ) );
        armedSig_ = signature();
        armed_    = std::move( fresh );
    }

    // After the listing: when it named no indexed path and nothing moved since arm(), record the clean answer.
    void recordIfClean( const std::vector<std::string>& changedSorted )
    {
        if( !armed_ || !namesNoIndexedPath( ing_, root_, changedSorted ) )
        {
            return;
        }
        if( armed_->envKey != gitstampcache::environmentKey( armed_->topDir, armed_->gitDir ) || !gitstampcache::depsStillRead( armed_->deps )
            || treeSignature( ing_, root_ ) != armedSig_ )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "a dependency moved during the probe: no clean-tree record, the next probe asks git again" );
            return;
        }
        armed_->answers = { gitstampstore::Answer{ answerKey( armedSig_ ), 0, {} } };
        if( !quality::atomicWriteFile( path_, gitstampcache::serialize( *armed_ ) ) )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "the clean-tree record could not be written: the next probe asks git again" );
        }
    }

private:
    std::uint64_t signature()
    {
        if( !sig_ )
        {
            sig_ = treeSignature( ing_, root_ );
        }
        return *sig_;
    }

    const IngestResult&                  ing_;
    std::string                          root_, rootReal_, path_;
    bool                                 isWanted_ = false;
    std::optional<std::uint64_t>         sig_;
    std::uint64_t                        armedSig_ = 0;
    std::optional<gitstampcache::Record> armed_;
};

}   // namespace rw::cleanrecord
