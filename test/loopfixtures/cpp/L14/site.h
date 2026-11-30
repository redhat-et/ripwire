#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L14 hash membership per item: O(1) each, linear in total.
#include <unordered_set>
std::vector<int> items();
std::vector<int> distinct()
{
    const std::vector<int>  xs = items();
    std::unordered_set<int> seen;
    std::vector<int>        out;
    for( const int x : xs )
    {
        if( !seen.contains( x ) )
        {
            seen.insert( x );
            out.push_back( x );
        }
    }
    return out;
}
