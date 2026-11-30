#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P3 a worklist searched for membership on each push (src/foronesidereach.h:394 at 9c53d4283, reduced). The inner loop walks
// the item's own edges (an item-of pair), so it does not multiply: N^2, not N^3.
struct Graph
{
    std::vector<std::vector<int>> out;
};
std::vector<int> reachFrom( const Graph& g, int root )
{
    std::vector<int> next{ root };
    for( std::size_t i = 0; i < next.size(); ++i )
    {
        for( const int v : g.out[next[i]] )
        {
            if( !std::ranges::contains( next, v ) )   // SITE
            {
                next.push_back( v );
            }
        }
    }
    return next;
}
