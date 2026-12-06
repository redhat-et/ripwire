#pragma once

// qdfilewalk.h — QD-SPEED-2: the worker pool --quality-delta's per-file passes run on (quality.h QdPassMemo::walkFiles).
//
// THE COST. A warm --quality-delta ran its whole-tree per-file passes one after another on the main thread, and each opened
// and read every file again: the code-line counts with the move identities, the raw-body hashes, the defect sites, the
// public surface, the register-macro scan, the trailing-default and similar-argument signatures (round 1's ccxt profile:
// 7-8 whole-corpus open + read passes, a third of the call). QdPassMemo::walkFiles reads each file ONCE and runs every
// pass that call needs on it, on up to kMaxWorkers workers.
//
// THE DETERMINISM RULE. A worker writes only its own file's slots: a per-node value at a node of that file, or the file's
// own slot of a per-file list. The merge then walks the slots in file-id order on one thread, which is the order the
// serial pass appended in, so the answer is the serial answer for ANY worker count and any schedule. A throw is held
// per file and the lowest file's is rethrown after the join: the failure the serial loop would have raised first.
//
// THE KNOBS. RIPWIRE_QD_SERIAL=1 is the kill switch: no walk runs and every pass reads its own files on this thread, as
// before (test/qdfilewalkcheck.sh's reference arm). RIPWIRE_QD_WORKERS=N (1..64) fixes the worker count for the
// determinism arm; unset, one per core up to kMaxWorkers.

#include "poolworkers.h"   // rw::poolWorkersFromEnv — the one "how many workers" rule every pool reads

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace rw::quality::filewalk
{
// The resolve pool's diminishing-returns ceiling (resolveworker.h kResolveWorkerDiminishing), for the same two reasons: the
// marginal worker past 8 buys little wall, and every worker holds a file's bytes and its scanners' scratch at once.
inline constexpr std::size_t kMaxWorkers = 8;
// Below this many files per worker a thread costs more than it saves: a small tree walks on this thread, creating none.
inline constexpr std::size_t kMinFilesPerWorker = 64;
// Files a worker claims at a time: small enough to balance a tree with a few huge files, large enough to keep the claim cheap.
inline constexpr std::size_t kFilesPerClaim = 4;

// RIPWIRE_QD_SERIAL=1: the kill switch (read once per process).
inline bool serialAsked() noexcept
{
    static const bool asked = std::getenv( "RIPWIRE_QD_SERIAL" ) != nullptr;
    return asked;
}

// The worker count for a walk over `files` files: RIPWIRE_QD_WORKERS when set (the determinism arm may ask for more than
// the ceiling), else one per core up to kMaxWorkers; never more than the work splits into, never fewer than one.
inline std::size_t workersFor( std::size_t files )
{
    static const bool        pinned  = std::getenv( "RIPWIRE_QD_WORKERS" ) != nullptr;
    static const std::size_t request = poolWorkersFromEnv( "RIPWIRE_QD_WORKERS", 64 );
    const std::size_t byRequest = pinned ? request : std::min( request, kMaxWorkers );
    const std::size_t byWork    = pinned ? std::max<std::size_t>( 1, files ) : std::max<std::size_t>( 1, files / kMinFilesPerWorker );
    return std::max<std::size_t>( 1, std::min( byRequest, byWork ) );
}

// What the walks of this process did (RIPWIRE_STATS: the quality-file-walk line): walks run, files read, the last worker count.
struct WalkCounts
{
    std::atomic<std::uint32_t> walks{ 0 }, filesRead{ 0 }, workers{ 0 };
};
inline WalkCounts& walkCounts() noexcept
{
    static WalkCounts counts;
    return counts;
}

// perFile( f ) for every f in [0, files), on `workers` workers (this thread is one of them; one worker creates no thread).
// perFile must write only file f's slots and shared atomics. A thread this platform refuses leaves its share to the others.
template <class Fn>
inline void forEachFile( std::size_t files, std::size_t workers, Fn&& perFile )
{
    std::atomic<std::size_t> next{ 0 };
    std::mutex               failGuard;
    std::exception_ptr       failed;
    std::size_t              failedAt = files;   // the lowest file whose pass threw
    const auto body = [ & ]() noexcept
    {
        for( std::size_t at = next.fetch_add( kFilesPerClaim, std::memory_order_relaxed ); at < files;
             at = next.fetch_add( kFilesPerClaim, std::memory_order_relaxed ) )
        {
            for( std::size_t f = at; f < std::min( files, at + kFilesPerClaim ); ++f )
            {
                try
                {
                    perFile( f );
                }
                catch( ... )
                {
                    const std::lock_guard<std::mutex> hold( failGuard );
                    if( f < failedAt )
                    {
                        failedAt = f;
                        failed   = std::current_exception();
                    }
                }
            }
        }
    };
    std::vector<std::thread> pool;
    if( workers > 1 )
    {
        pool.reserve( workers - 1 );
        try
        {
            for( std::size_t w = 1; w < workers; ++w )
            {
                pool.emplace_back( body );
            }
        }
        catch( ... )
        {
            // only slower: the files no thread claims are claimed by the threads that started and by this one
        }
    }
    body();
    for( std::thread& th : pool )
    {
        th.join();
    }
    walkCounts().walks.fetch_add( 1, std::memory_order_relaxed );
    walkCounts().workers.store( std::uint32_t( pool.size() + 1 ), std::memory_order_relaxed );
    if( failed )
    {
        std::rethrow_exception( failed );
    }
}

}   // namespace rw::quality::filewalk
