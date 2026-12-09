#pragma once

// qdfilewalk.h — how many workers --quality-delta's one-read file walk runs on (quality.h QdPassMemo::walkFiles).
//
// THE WORK. A visit (quality.h FileWalk::visit) reads one file and runs every wanted per-file pass on its bytes, writing
// only that file's slots; the merges after the walk go in file-id order. So the answer is the one-worker answer for any
// count (test/qdfilewalkcheck.sh, arm D), and only the reads and the per-file passes run beside each other.
//
// THE COUNT. One per core up to kMaxWorkers, at least kMinFilesPerWorker files each, and fewer when memory is short:
//   * one worker when this run was given a memory limit (--max-memory / RIPWIRE_MAX_MEMORY) below the default one, or
//     when the OS reports memory pressure (warning or critical);
//   * else no more workers than kWorkerBytes each fit in the room left under the hard limit (memguard.h).
// RIPWIRE_QD_WORKERS=N (1..64) pins the count for the determinism gate.

#include "memguard.h"      // rw::memguard::limits / defaultLimitBytes / measuredFootprint — the one memory limit
#include "poolworkers.h"   // rw::poolWorkersFromEnv — the one worker-knob rule

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <thread>

namespace rw::quality::filewalk
{
// The resolve pool's diminishing-returns ceiling (resolveworker.h kResolveWorkerDiminishing): the marginal worker past 8
// buys little wall, and every worker holds a file's bytes and its scanners' scratch at once.
inline constexpr std::size_t kMaxWorkers = 8;
// Below this many files per worker a thread costs more than it saves: a small tree walks on this thread, creating none.
inline constexpr std::size_t kMinFilesPerWorker = 64;
// Files a worker claims at a time: small enough to balance a tree with a few huge files, large enough to keep the claim cheap.
inline constexpr std::size_t kFilesPerClaim = 4;
// What one worker may hold at once, generously: one file's bytes and its scanners' scratch (measured: 8 workers add
// under 3 MB of peak footprint on cpython, zulip and ccxt).
inline constexpr std::uint64_t kWorkerBytes = 64ull * memguard::kMiB;

inline std::size_t workersFor( std::size_t files )
{
    if( std::getenv( "RIPWIRE_QD_WORKERS" ) != nullptr )
    {
        return poolWorkersFromEnv( "RIPWIRE_QD_WORKERS", 64 );
    }
    const memguard::Limits& limit = memguard::limits();
    if( ( limit.source != memguard::Source::Default && limit.hardBytes < memguard::defaultLimitBytes() ) || os::mem_pressure() >= 2 )
    {
        return 1;
    }
    std::size_t workers = std::min( { std::size_t( std::max( std::thread::hardware_concurrency(), 1u ) ), kMaxWorkers, files / kMinFilesPerWorker } );
    if( limit.hardBytes != 0 )
    {
        const std::uint64_t spent = memguard::measuredFootprint();
        const std::uint64_t room  = limit.hardBytes > spent ? limit.hardBytes - spent : 0;
        workers                   = std::size_t( std::min<std::uint64_t>( workers, room / kWorkerBytes ) );
    }
    return std::max<std::size_t>( workers, 1 );
}
}   // namespace rw::quality::filewalk
