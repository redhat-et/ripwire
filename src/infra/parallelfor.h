#pragma once

// parallelfor.h — fn( i ) for every i in [0, n) on a given number of workers: the slot-disjoint loop two callers share.
//
//   * warmsnap.h parallelFor — the warm snapshot's stat sweeps and digests (one worker per core, 256 items a claim);
//   * quality.h Facts::gather — --quality-delta's one-read file walk (its worker count from qdfilewalk.h).
//
// THE RULE for fn: it writes only slot i (and shared atomics) and does not throw — a throw escaping a worker would end
// the process, so a caller whose work can throw catches it inside fn, into slot i. Indices are claimed `chunk` at a time
// from one counter, so the visit order is unspecified and only a slot-disjoint fn gives the same answer for any count.

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <thread>
#include <vector>

namespace rw
{
// Does parallelFor start threads: more than one worker, and more than one claim of work.
constexpr bool parallelForStartsThreads( std::size_t n, std::size_t workers, std::size_t chunk ) noexcept { return workers > 1 && n > chunk; }

// `workers` counts this thread: where parallelForStartsThreads says no, it runs the plain loop and creates no thread. A thread the
// platform refuses leaves its share to the workers that started.
template <class Fn>
inline void parallelFor( std::size_t n, std::size_t workers, std::size_t chunk, Fn&& fn )
{
    std::atomic<std::size_t> next{ 0 };
    const auto body = [ & ]() noexcept
    {
        for( std::size_t at = next.fetch_add( chunk, std::memory_order_relaxed ); at < n; at = next.fetch_add( chunk, std::memory_order_relaxed ) )
        {
            for( std::size_t i = at; i < std::min( n, at + chunk ); ++i ) { fn( i ); }
        }
    };
    std::vector<std::thread> pool;
    if( parallelForStartsThreads( n, workers, chunk ) )
    {
        try
        {
            pool.reserve( workers - 1 );
            for( std::size_t t = 1; t < workers; ++t ) { pool.emplace_back( body ); }
        }
        catch( ... )
        {
            // only slower: the indices no refused thread claims are claimed by the threads that started and by this one
        }
    }
    body();
    for( std::thread& th : pool ) { th.join(); }
}
}   // namespace rw
