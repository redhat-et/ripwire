#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P12 synthetic: the work list is re-sorted on every trip of the loop that drains it (a priority queue spelled as a sort).
std::vector<int> seeds();
int drain()
{
    std::vector<int> todo = seeds();
    int              sum  = 0;
    while( !todo.empty() )
    {
        std::sort( todo.begin(), todo.end() );   // SITE
        sum += todo.back();
        todo.pop_back();
    }
    return sum;
}
