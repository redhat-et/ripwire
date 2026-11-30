#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L3 a dedup whose loop stops at a limit (src/mcpverbs.h:7026 at 9c53d4283, reduced).
std::vector<std::string> requests();
std::vector<std::string> batchDedup( std::size_t cap )
{
    const std::vector<std::string> rs = requests();
    std::vector<std::string>       out;
    for( const std::string& r : rs )
    {
        if( out.size() >= cap )
        {
            break;
        }
        if( std::ranges::find( out, r ) == out.end() )
        {
            out.push_back( r );
        }
    }
    return out;
}
