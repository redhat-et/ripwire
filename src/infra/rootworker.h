#pragma once

// rootworker.h — a step started EARLY on a worker for one root, and joined where its answer is consumed.
//
// A run that knows up front it will need a slow, independent step (a git child, an archive) starts it beside the work it
// does not depend on, and the consumer joins it later instead of starting it then. Two users, one shape:
//   * gitstamp.h DirtyPrefetch — `git status --porcelain` beside a served --for's snapshot load (C1-STAMP);
//   * quality.h HeadTreePrefetch — HEAD's archive beside a bare --quality-delta's working-tree ingest (QD-SPAWN-DIET).
// Each owns one process-wide slot: one pending worker per slot, the root it was started for, and its own answer fields,
// written by the worker and read only after the join. A consumer asking about another root, a worker that never started
// and a worker that threw all leave the answer unset, and the consumer runs the same step inline: same bytes.

#include "Diagnostics.h"   // DISCLOSE — the two same-bytes fallbacks below

#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace rw
{

struct RootWorkerSlot
{
    std::mutex  lock;
    std::string root;
    std::thread worker;   // joinable: a step is pending for `root`
};

// The pending worker for `*root` (any root when null), handed to the caller to join; an empty thread when there is none.
inline std::thread takeRootWorker( RootWorkerSlot& slot, const std::string* root )
{
    const std::lock_guard<std::mutex> guard( slot.lock );
    if( !slot.worker.joinable() || ( root != nullptr && *root != slot.root ) )
    {
        return {};
    }
    return std::move( slot.worker );
}

// Start `body` for `root` unless a worker is already pending in `slot` (one per process). `reset` runs first, under the
// slot's lock, to clear the previous answer. A throw inside `body` is caught on the worker (one crossing the thread would
// be std::terminate) and leaves the answer unset.
template <class Reset, class Body>
void startRootWorker( RootWorkerSlot& slot, const std::string& root, Reset&& reset, Body&& body )
{
    const std::lock_guard<std::mutex> guard( slot.lock );
    if( slot.worker.joinable() )
    {
        return;
    }
    slot.root = root;
    reset();
    try
    {
        slot.worker = std::thread( [ work = std::forward<Body>( body ) ]() mutable
        {
            try
            {
                work();
            }
            catch( ... )
            {
                DISCLOSE( Diagnostics::answerUnchanged, "an early worker failed, so its consumer runs the same step inline: same bytes" );
            }
        } );
    }
    catch( ... )   // no thread: the consumer runs the step inline, exactly as before
    {
        DISCLOSE( Diagnostics::answerUnchanged, "an early worker could not start a thread, so its consumer runs the same step inline: same bytes" );
    }
}

// Join whatever worker is pending in `slot`, whichever root it is for.
inline void joinRootWorker( RootWorkerSlot& slot )
{
    std::thread worker = takeRootWorker( slot, nullptr );
    if( worker.joinable() )
    {
        worker.join();
    }
}

}   // namespace rw
