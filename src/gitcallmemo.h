#pragma once

// gitcallmemo.h — one one-shot CLI process asks git each per-process fact ONCE (QD-SPAWN-DIET #980, GIT-SPAWN-DIET-2).
//
// WHY. A verb's git children run one after another, each popen'd through /bin/sh and git's launcher, so on a machine where
// exec is slow (L4 measured each spawn 5-35x slower under load) the verb's wall time is (number of children) x (cost of
// one). A logging shim over the 13 everyday verbs (ripwire tree, 2026-12-02) found the same questions asked again and again
// inside one process: `rev-parse --verify --quiet HEAD` three times in --edit-check and --merge-scout, `rev-parse
// --is-shallow-repository` twice in five verbs, `status --porcelain` twice in --merge-scout, HEAD's committer epoch three
// times in --quality-delta, the warm snapshot's git-inputs child twice in a cold --for. This table answers each once, and
// the first ask of the three HEAD facts answers all three with ONE child (CONSOLIDATED):
//
//     git rev-parse --is-shallow-repository --show-prefix --verify --quiet HEAD
//
// prints the shallow answer, then the prefix line, then HEAD's sha only when HEAD resolves (exit 1 and no sha line
// otherwise; nothing at all outside a repository). Each of the three answers is cut out of that output exactly as its
// own command would have printed it after popenTrimmed's trim (foldedFacts). `HEAD^{commit}` is remembered on its own:
// it is not folded in, because a HEAD file written by hand can name a non-commit, and then it and `HEAD` answer
// differently. A fold whose first line is not git's `true`/`false` did not run its flags (outside a repository, or a git
// that refuses one of them), so none of its lines is trusted: each question then asks its own command, as before.
//
// WHERE IT IS ARMED, and why a remembered answer cannot go stale. Only main.cpp arms it (Session), for a one-shot CLI run
// over one root, and only for that root's own spellings: the root as invoked and its realpath (a key is the exact command
// line, so another root, another spelling or another question always asks git). The table lives as long as that process,
// which reads one HEAD and one work tree for one answer — a HEAD that moved mid-run was a race before (two probes could
// already disagree), and is now one consistent reading. No ripwire verb moves HEAD. `status --porcelain` is remembered
// only when every cache the run writes resolves outside the work tree (the guard main.cpp hands Session::rememberStatusWhen, asked lazily
// at the first status question; test/gitspawncheck.sh (W) runs a cache inside the tree): otherwise the run's own writes
// could change what a second status says. The verbs that write a file under the root (--note-add, --quality-baseline,
// --quality-ack, --arch --baseline) ask no status at all (shim-logged 2026-12-02) — one that asks it AFTER its own write
// must stand the status memo down for its run (Session::arm's guard). The MCP and LSP servers
// never arm it, so a long-lived process asks git on every call exactly as before (test/qdspawncheck.sh (F) moves HEAD
// under one, test/gitspawncheck.sh (S) the work tree).
//
// WHAT IS NOT REMEMBERED. An answer read only in part (gitCommandLines' `abandoned`, the exit path's stop) is handed back
// and asked again next time, so a memo can never turn a cut read into the run's answer. A failed child's answer IS
// remembered — it is what every later ask of that same command would have read in the same process, and the caller's own
// failure test (an empty sha, a non-boolean shallow answer) reads it exactly as before.
//
// THE KILL SWITCH. RIPWIRE_NO_GIT_MEMO=1 leaves it unarmed for every verb; #980's RIPWIRE_NO_QD_GIT_MEMO=1 does the same.
// test/gitspawncheck.sh's control arm runs every verb with it and requires the same bytes.
//
// THE TRACKED DIFF (SKIPPED). workingTreeMatchesHead's `diff --quiet HEAD -- .` (--quality-delta) is remembered too (its
// exit status). When it said "differs" (exit 1), a tracked file under the root differs from HEAD, and `status --porcelain`
// would list it, so the at= stamp's +dirty bit needs no second child (trackedTreeDiffers). Any other status leaves the
// stamp to the porcelain, which also sees untracked files: the two commands are NOT the same question in general, so
// neither replaces the other — and `diff --numstat HEAD --` (the pre-PR verbs) is not used that way either, because it can
// list a stat-only change status never shows.
//
// Lower header on purpose: gitmine.h's popenTrimmed consults it, so it depends on nothing of gitmine's.

#include "gitcmd.h"            // rw::gitCmd — the hardened prefix every key is spelled with
#include "infra/os.h"          // WIFEXITED / WEXITSTATUS on every platform; os::realpath for the root's second spelling
#include "infra/shquote.h"     // rw::shSingleQuote

#include <algorithm>   // std::ranges::find — an entry by its key
#include <atomic>
#include <climits>     // PATH_MAX
#include <cstdlib>
#include <deque>       // the entries: an entry's address is stable while later ones are added
#include <functional>  // Session::rememberStatusWhen's status guard
#include <iterator>    // std::size — the folded tails
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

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
inline constexpr std::string_view kStatusTail      = "status --porcelain --ignore-submodules=dirty 2>/dev/null";   // the +dirty probe and its two twins
inline constexpr std::string_view kTrackedDiffKey  = "\x01tracked-diff";   // workingTreeMatchesHead's exit status (never a command line)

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

// One child's answer: its wait status and its output as the caller reads it. `isWhole` false = a read that stopped early;
// it is handed back but never remembered.
struct Ran
{
    int         status = 0;
    std::string out;
    bool        isWhole = true;
};

// One remembered question. `lock` is held across the first ask, so two threads never start the same child; the table's
// own lock never is, so a slow question (status) does not hold up a different one.
struct Entry
{
    explicit Entry( std::string key ) : cmd( std::move( key ) ) {}
    std::string cmd;
    std::mutex  lock;
    bool        isKnown = false;
    Ran         ran;
};

struct Table
{
    std::atomic<bool>     isArmed { false };   // the unarmed fast path reads only this
    std::mutex            lock;                // guards the fields below; never held across a child
    std::string           root;
    std::string           rootReal;            // root's realpath ("" when it does not resolve): the warm snapshot's spelling
    std::function<bool()> statusGuard;         // empty: status is not remembered; else asked once, at the first status ask
    std::optional<bool>   isStatusRemembered;
    std::deque<Entry>     entries;
};

inline Table& table()
{
    static Table t;
    return t;
}

// The entry for `key`, made on first sight. Caller holds t.lock.
inline Entry& entryLocked( Table& t, const std::string& key )
{
    const auto known = std::ranges::find( t.entries, key, &Entry::cmd );
    return known != t.entries.end() ? *known : t.entries.emplace_back( key );
}

// The remembered answer of `e`, else `run()`'s, remembered when it is whole.
template <class Run>
Ran askOnce( Entry& e, Run&& run )
{
    const std::lock_guard<std::mutex> guard( e.lock );
    if( e.isKnown )
    {
        return e.ran;
    }
    Ran fresh = run();
    if( fresh.isWhole )
    {
        e.ran     = fresh;
        e.isKnown = true;
    }
    return fresh;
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

// Is `dir` one of the armed root's two spellings? Caller holds t.lock.
inline bool isArmedRootLocked( const Table& t, std::string_view dir )
{
    return dir == t.root || ( !t.rootReal.empty() && dir == t.rootReal );
}

// The table entry that answers `cmd`, or nullptr when `cmd` is not one of its questions for the armed root. `folded` says
// the entry is the folded rev-parse, whose output is cut per question. Caller holds t.lock.
inline Entry* questionEntryLocked( Table& t, const std::string& cmd, std::size_t& foldedIndex )
{
    const std::string_view tails[] = { kHeadTail, kShallowTail, kPrefixTail };
    for( std::size_t tailIndex = 0; tailIndex < std::size( tails ); ++tailIndex )
    {
        if( cmd == gitOneLineCmd( t.root, std::string( tails[ tailIndex ] ) ) )
        {
            foldedIndex = tailIndex;
            return &entryLocked( t, gitOneLineCmd( t.root, std::string( kFoldedTail ) ) );
        }
    }
    if( cmd == gitOneLineCmd( t.root, std::string( kHeadCommitTail ) ) )
    {
        return &entryLocked( t, cmd );
    }
    if( cmd == gitOneLineCmd( t.root, std::string( kStatusTail ) ) && t.statusGuard )
    {
        if( !t.isStatusRemembered )
        {
            t.isStatusRemembered = t.statusGuard();
        }
        return *t.isStatusRemembered ? &entryLocked( t, cmd ) : nullptr;
    }
    return nullptr;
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
    Entry*      e           = nullptr;
    std::size_t foldedIndex = SIZE_MAX;
    {
        const std::lock_guard<std::mutex> guard( t.lock );
        e = questionEntryLocked( t, cmd, foldedIndex );
    }
    if( e == nullptr )
    {
        return std::nullopt;
    }
    const Ran ran = askOnce( *e, [ & ] { return Ran { 0, readTrimmed( e->cmd ), true }; } );
    if( foldedIndex == SIZE_MAX )
    {
        return ran.out;
    }
    HeadFacts facts = foldedFacts( ran.out, isSha );
    if( facts.shallow != "true" && facts.shallow != "false" )
    {
        // The fold did not get as far as its first answer (outside a repository, or a git that refuses one of its flags): none
        // of its lines can be trusted, so this question asks its own command — remembered on its own, as the base run read it.
        Entry* own = nullptr;
        {
            const std::lock_guard<std::mutex> guard( t.lock );
            own = &entryLocked( t, cmd );
        }
        return askOnce( *own, [ & ] { return Ran { 0, readTrimmed( cmd ), true }; } ).out;
    }
    return foldedIndex == 0 ? std::move( facts.headSha ) : foldedIndex == 1 ? std::move( facts.shallow ) : std::move( facts.prefix );
}

// `cmd`'s remembered answer when `dir` is the armed root (either spelling), else `run()`'s. For a reader with a shape of
// its own (a status, a line list, a byte stream): `run` returns that reader's answer as a Ran.
template <class Run>
Ran remembered( std::string_view dir, const std::string& cmd, Run&& run )
{
    Table& t = table();
    if( !t.isArmed.load( std::memory_order_acquire ) )
    {
        return run();
    }
    Entry* e = nullptr;
    {
        const std::lock_guard<std::mutex> guard( t.lock );
        if( !isArmedRootLocked( t, dir ) )
        {
            return run();
        }
        e = &entryLocked( t, cmd );
    }
    return askOnce( *e, run );
}

// workingTreeMatchesHead's wait status for the armed root: the remembered one, else `run()`'s, remembered. Unarmed or
// another root: `run()`, as always.
template <class Run>
int trackedDiffStatus( const std::string& root, Run&& run )
{
    return remembered( root, root + std::string( kTrackedDiffKey ), [ & ] { return Ran { run(), {}, true }; } ).status;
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
    Entry* e = nullptr;
    {
        const std::lock_guard<std::mutex> guard( t.lock );
        if( !isArmedRootLocked( t, root ) )
        {
            return false;
        }
        e = &entryLocked( t, root + std::string( kTrackedDiffKey ) );
    }
    const std::lock_guard<std::mutex> guard( e->lock );
    return e->isKnown && WIFEXITED( e->ran.status ) && WEXITSTATUS( e->ran.status ) == 1;
}

// RAII arming for one process's run (main.cpp: a one-shot CLI run over one root). Disarms on scope exit; the entries stay,
// unreachable, until the process ends, so a thread still inside one never sees it destroyed.
class Session
{
public:
    Session() = default;
    Session( const Session& )            = delete;
    Session& operator=( const Session& ) = delete;
    void arm( const std::string& root, bool isWanted )
    {
        if( !isWanted || std::getenv( "RIPWIRE_NO_GIT_MEMO" ) != nullptr || std::getenv( "RIPWIRE_NO_QD_GIT_MEMO" ) != nullptr )
        {
            return;
        }
        Table&                            t = table();
        const std::lock_guard<std::mutex> guard( t.lock );
        if( t.isArmed.load( std::memory_order_acquire ) )
        {
            return;   // one arming per process: a nested run keeps the outer one's table
        }
        char resolved[ PATH_MAX ];
        t.root        = root;
        t.rootReal    = os::realpath( root.c_str(), resolved ) != nullptr ? std::string( resolved ) : std::string();
        t.statusGuard = nullptr;
        t.isStatusRemembered.reset();
        t.entries.clear();
        t.isArmed.store( true, std::memory_order_release );
        isOwner = true;
    }
    // Remember `status --porcelain` too, when `guard` says so; it is asked once, at the first status question. Call it right
    // after arm(), before anything this run starts can ask status. Without it (or unarmed) status is asked every time.
    void rememberStatusWhen( std::function<bool()> guard )
    {
        if( !isOwner )
        {
            return;
        }
        Table&                            t = table();
        const std::lock_guard<std::mutex> lock( t.lock );
        t.statusGuard = std::move( guard );
        t.isStatusRemembered.reset();
    }
    bool isArmed() const { return isOwner; }
    ~Session()
    {
        if( isOwner )
        {
            table().isArmed.store( false, std::memory_order_release );
        }
    }

private:
    bool isOwner = false;
};

}   // namespace gitcallmemo
}   // namespace rw
