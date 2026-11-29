// C9: the callee writes the parameter its reads derive from: the argument is not invariant across calls.
#include "common.h"

std::size_t drainQueue( std::vector<std::string>& queue )
{
    std::size_t n = 0;
    while( !queue.empty() )
    {
        n += readWholeFile( queue.back() ).value_or( std::string{} ).size();
        queue.pop_back();
    }
    return n;
}

std::size_t rounds( std::vector<std::string>& pending, unsigned times )
{
    std::size_t total = 0;
    for( unsigned r = 0; r < times; ++r )
    {
        total += drainQueue( pending );
    }
    return total;
}
