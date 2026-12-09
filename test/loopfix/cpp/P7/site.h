#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P7 a credited list searched with find_if on each new site, then appended (src/quality.h:11589 at 9c53d4283, row 8, reduced).
struct Key
{
    unsigned long long anchor = 0, site = 0;
};
std::vector<Key> newSites();
std::vector<Key> creditOnce()
{
    std::vector<Key>       credited;
    const std::vector<Key> fresh = newSites();
    for( const Key& k : fresh )
    {
        const auto it = std::find_if( credited.begin(), credited.end(), [ & ]( const Key& c ) { return c.site == k.site; } );   // SITE
        if( it == credited.end() )
        {
            credited.push_back( k );
        }
    }
    return credited;
}
