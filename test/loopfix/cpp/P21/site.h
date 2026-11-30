#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P21 the inner loop stops at a constant; the outer loop still scans a list it grows on every trip.
inline constexpr std::size_t kPeek = 4;
std::vector<std::string> names();
std::vector<std::string> firstSeen()
{
    const std::vector<std::string> ns = names();
    std::vector<std::string>       seen;
    for( const std::string& n : ns )
    {
        int spaces = 0;
        for( std::size_t i = 0; i < n.size(); ++i )
        {
            if( i >= kPeek )
            {
                break;
            }
            spaces += n[i] == ' ' ? 1 : 0;
        }
        if( spaces == 0 && std::find( seen.begin(), seen.end(), n ) == seen.end() )   // SITE
        {
            seen.push_back( n );
        }
    }
    return seen;
}
