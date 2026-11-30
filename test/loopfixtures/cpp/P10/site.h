#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P10 distinct handles kept in a vector searched per handle (src/mcpverbs.h:6020 at 9c53d4283, row 16, reduced).
std::vector<std::string> allHandles();
std::vector<std::string> distinctHandles()
{
    std::vector<std::string>       out;
    const std::vector<std::string> hs = allHandles();
    for( const std::string& h : hs )
    {
        if( std::ranges::find( out, h ) == out.end() )   // SITE
        {
            out.push_back( h );
        }
    }
    return out;
}
