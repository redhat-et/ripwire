#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L2 a scan inside a loop capped by a named constant (src/serialize.h:5784 headRoundRobinOrder at 9c53d4283, reduced).
inline constexpr std::size_t kHeadRoundRobinRows = 8;
std::vector<int> candidates();
std::vector<int> roundRobin()
{
    const std::vector<int> cs = candidates();
    std::vector<int>       picked;
    for( std::size_t i = 0; i < cs.size() && i < kHeadRoundRobinRows; ++i )
    {
        if( std::find( picked.begin(), picked.end(), cs[i] ) == picked.end() )
        {
            picked.push_back( cs[i] );
        }
    }
    return picked;
}
