// C6: the costly call sits in a lambda handed to a thread pool, not in the loop's own body.
#include "common.h"
#include <thread>

struct Shared
{
    std::vector<std::string> paths;
    std::vector<std::size_t> sizes;
};

void runWorker( Shared& shared, unsigned t )
{
    shared.sizes[t] = readWholeFile( shared.paths[t] ).value_or( std::string{} ).size();
}

void startPool( Shared& shared, unsigned n )
{
    std::vector<std::thread> pool;
    for( unsigned t = 0; t < n; ++t )
    {
        pool.emplace_back( [ &shared, t ]() noexcept { runWorker( shared, t ); } );
    }
    for( std::thread& th : pool )
    {
        th.join();
    }
}
