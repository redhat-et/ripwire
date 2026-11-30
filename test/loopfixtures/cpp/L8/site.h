#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L8 a pair loop stopped at a named cap (src/quality.h:6726 at 9c53d4283, reduced).
inline constexpr std::size_t kClonePairExpandCap = 64;
std::vector<int> members();
std::vector<int> everyIndexPair()
{
    const std::vector<int> ms = members();
    std::vector<int>       pairs;
    for( std::size_t i = 0; i < ms.size(); ++i )
    {
        if( pairs.size() > kClonePairExpandCap )
        {
            break;
        }
        for( std::size_t j = i + 1; j < ms.size(); ++j )
        {
            pairs.push_back( ms[i] ^ ms[j] );
        }
    }
    return pairs;
}
