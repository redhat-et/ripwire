#pragma once

// gitcallmemo.h — QD-SPAWN-DIET: one bare --quality-delta process asks git each HEAD fact ONCE.
//
// WHY. A bare --quality-delta ran its git children one after another on the main thread: 18-21 warm, 21-23 cold on
// restic (L4 wave 2b, 2026-12-02), each popen'd through /bin/sh and git's launcher. Five of them were the same
// `rev-parse --verify --quiet HEAD` (gitRepoHasHistory twice, gitHeadSha, gitUncommittedRenameMap, the at= stamp), two
// more were `--is-shallow-repository` and `--show-prefix`, and on a machine where exec is slow the verb's wall time is
// (number of children) x (cost of one). This table answers each of those questions once per process, and the first ask
// answers three of them with ONE child:
//
//     git rev-parse --is-shallow-repository --show-prefix --verify --quiet HEAD
//
// prints the shallow answer, then the prefix line, then HEAD's sha only when HEAD resolves (exit 1 and no sha line
// otherwise; nothing at all outside a repository). Each of the three answers is cut out of that output exactly as its
// own command would have printed it after popenTrimmed's trim (foldedFacts). `HEAD^{commit}` is remembered on its own
// (rememberedAnswer): it is not folded in, because a HEAD file written by hand can name a non-commit, and then it and
// `HEAD` answer differently.
//
// WHERE IT IS ARMED, and why a remembered HEAD cannot go stale. Only main.cpp arms it, for a one-shot CLI bare
// --quality-delta over one root (Session), and only for that root's own spelling: the key is the exact command line
// (gitOneLineCmd below), so another root, another spelling or another question always asks git. The table lives as long
// as that process, which reads one HEAD for one answer — a HEAD that moved mid-run was a race before (two probes could
// already disagree), and is now one consistent reading. The MCP and LSP servers never arm it, so a long-lived process
// asks git on every call exactly as before. RIPWIRE_NO_QD_GIT_MEMO=1 leaves it unarmed (test/qdspawncheck.sh's control
// arm runs the old serial path with it and requires the same bytes).
//
// THE TRACKED DIFF. workingTreeMatchesHead's `diff --quiet HEAD -- .` is remembered too (its exit status). When it said
// "differs" (exit 1), a tracked file under the root differs from HEAD, and `status --porcelain` would list it, so the
// at= stamp's +dirty bit needs no second child (trackedTreeDiffers). Any other status leaves the stamp to the porcelain,
// which also sees untracked files: the two commands are NOT the same question, so neither replaces the other.
//
// Lower header on purpose: gitmine.h's popenTrimmed consults it, so it depends on nothing of gitmine's.

#include "gitcmd.h"            // rw::gitCmd — the hardened prefix every key is spelled with
#include "infra/os.h"          // WIFEXITED / WEXITSTATUS on every platform
#include "infra/shquote.h"     // rw::shSingleQuote

#include <atomic>
#include <cstdlib>
#include <iterator>    // std::size — the folded tails
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// The command line of one short git query against `root`: `tail` is everything after `git -C <root>`, redirects
// included. THE spelling every one-liner reader uses (quality::gitOneLineCmd), and so the memo's key.
inline std::string gitOneLineCmd( const std::string& root, const std::string& tail )
{
    return gitCmd( " -c core.quotepath=false -C " ) + shSingleQuote( root ) + " " + tail;
}

namespace gitcallmemo
{

inline constexpr std::string_view kHeadTail        = "rev-parse --verify --quiet HEAD 2>/dev/null";
inline constexpr std::string_view kShallowTail     = "rev-parse --is-shallow-repository 2>/dev/null";
inline constexpr std::string_view kPrefixTail      = "rev-parse --show-prefix 2>/dev/null";
inline constexpr std::string_view kFoldedTail      = "rev-parse --is-shallow-repository --show-prefix --verify --quiet HEAD 2>/dev/null";
inline constexpr std::string_view kHeadCommitTail  = "rev-parse --verify --quiet 'HEAD^{commit}' 2>/dev/null";   // gitResolveCommitSha( root, "HEAD" )

// The three answers one folded rev-parse gives, each as its own command's trimmed output would read.
struct HeadFacts
{
    std::string shallow;   // "true" / "false" / "" (no repository)
    std::string prefix;    // "" at the top level, else "dir/" — always ends in '/'
    std::string headSha;   // "" when HEAD does not resolve
};

using ShaTest = bool ( * )( std::string_view );

// Cut the folded output (already trimmed) into its three answers. The sha is the LAST line, present only when it is a
// bare object name: a prefix line always ends in '/', so it can never be mistaken for one.
inline HeadFacts foldedFacts( std::string_view out, ShaTest isSha )
{
    HeadFacts         facts;
    const std::size_t firstBreak = out.find( '\n' );
    facts.shallow                = std::string( out.substr( 0, firstBreak ) );
    if( firstBreak == std::string_view::npos )
    {
        return facts;
    }
    const std::string_view rest      = out.substr( firstBreak + 1 );
    const std::size_t      lastBreak = rest.rfind( '\n' );
    if( lastBreak != std::string_view::npos && isSha( rest.substr( lastBreak + 1 ) ) )
    {
        facts.headSha = std::string( rest.substr( lastBreak + 1 ) );
        facts.prefix  = std::string( rest.substr( 0, lastBreak ) );
        return facts;
    }
    facts.prefix = std::string( rest );
    return facts;
}

struct Answer
{
    std::string cmd;
    std::string out;
};

struct Table
{
    std::atomic<bool>        isArmed { false };   // the unarmed fast path reads only this
    std::mutex               lock;                // held across a first ask, so two threads never start the same child
    std::string              root;
    bool                     isFolded = false;
    HeadFacts                facts;
    std::vector<Answer>      remembered;          // HEAD^{commit}
    std::optional<int>       trackedDiffStatus;   // workingTreeMatchesHead's wait status
};

inline Table& table()
{
    static Table t;
    return t;
}

inline bool isArmedFor( const std::string& root )
{
    Table& t = table();
    if( !t.isArmed.load( std::memory_order_acquire ) )
    {
        return false;
    }
    const std::lock_guard<std::mutex> guard( t.lock );
    return t.root == root;
}

// The memo's answer to `cmd`, or nullopt when the table is unarmed or `cmd` is not one of its questions for the armed
// root (the caller then runs it as always). `readTrimmed` is the caller's own trimmed reader, used for the one child a first
// ask starts.
template <class Reader>
std::optional<std::string> answer( const std::string& cmd, Reader&& readTrimmed, ShaTest isSha )
{
    Table& t = table();
    if( !t.isArmed.load( std::memory_order_acquire ) )
    {
        return std::nullopt;
    }
    const std::lock_guard<std::mutex> guard( t.lock );
    const std::string_view            tails[] = { kHeadTail, kShallowTail, kPrefixTail };
    for( std::size_t tailIndex = 0; tailIndex < std::size( tails ); ++tailIndex )
    {
        if( cmd != gitOneLineCmd( t.root, std::string( tails[ tailIndex ] ) ) )
        {
            continue;
        }
        if( !t.isFolded )
        {
            t.facts    = foldedFacts( readTrimmed( gitOneLineCmd( t.root, std::string( kFoldedTail ) ) ), isSha );
            t.isFolded = true;
        }
        return tailIndex == 0 ? t.facts.headSha : tailIndex == 1 ? t.facts.shallow : t.facts.prefix;
    }
    if( cmd != gitOneLineCmd( t.root, std::string( kHeadCommitTail ) ) )
    {
        return std::nullopt;
    }
    for( const Answer& known : t.remembered )
    {
        if( known.cmd == cmd )
        {
            return known.out;
        }
    }
    t.remembered.push_back( { cmd, readTrimmed( cmd ) } );
    return t.remembered.back().out;
}

// workingTreeMatchesHead's wait status for the armed root: the remembered one, else `run()`'s, remembered. Unarmed or
// another root: `run()`, as always.
template <class Run>
int trackedDiffStatus( const std::string& root, Run&& run )
{
    Table& t = table();
    if( !t.isArmed.load( std::memory_order_acquire ) )
    {
        return run();
    }
    const std::lock_guard<std::mutex> guard( t.lock );
    if( t.root != root )
    {
        return run();
    }
    if( !t.trackedDiffStatus )
    {
        t.trackedDiffStatus = run();
    }
    return *t.trackedDiffStatus;
}

// True only when this process already asked `diff --quiet HEAD -- .` for `root` and git answered "differs" (exit 1):
// then `status --porcelain` is provably non-empty. False means "not known", never "clean".
inline bool trackedTreeDiffers( const std::string& root )
{
    Table& t = table();
    if( !t.isArmed.load( std::memory_order_acquire ) )
    {
        return false;
    }
    const std::lock_guard<std::mutex> guard( t.lock );
    if( t.root != root || !t.trackedDiffStatus )
    {
        return false;
    }
    const int status = *t.trackedDiffStatus;
    return WIFEXITED( status ) && WEXITSTATUS( status ) == 1;
}

// RAII arming for one process's run (main.cpp: a one-shot CLI bare --quality-delta). Disarms and forgets on scope exit.
class Session
{
public:
    Session() = default;
    Session( const Session& )            = delete;
    Session& operator=( const Session& ) = delete;
    void arm( const std::string& root, bool isWanted )
    {
        if( !isWanted || std::getenv( "RIPWIRE_NO_QD_GIT_MEMO" ) != nullptr )
        {
            return;
        }
        Table&                            t = table();
        const std::lock_guard<std::mutex> guard( t.lock );
        t.root     = root;
        t.isFolded = false;
        t.facts    = {};
        t.remembered.clear();
        t.trackedDiffStatus.reset();
        t.isArmed.store( true, std::memory_order_release );
        isOwner = true;
    }
    bool isArmed() const { return isOwner; }
    ~Session()
    {
        if( !isOwner )
        {
            return;
        }
        Table&                            t = table();
        const std::lock_guard<std::mutex> guard( t.lock );
        t.isArmed.store( false, std::memory_order_release );
        t.root.clear();
        t.remembered.clear();
        t.trackedDiffStatus.reset();
    }

private:
    bool isOwner = false;
};

}   // namespace gitcallmemo
}   // namespace rw
