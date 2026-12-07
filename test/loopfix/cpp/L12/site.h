#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L12 a tree lookup per key: N log N, never a row.
std::vector<std::string> keys();
std::map<std::string, int> table();
int lookups()
{
    const std::vector<std::string>   ks = keys();
    const std::map<std::string, int> m  = table();
    int                              n  = 0;
    for( const std::string& k : ks )
    {
        n += m.find( k ) != m.end() ? 1 : 0;
    }
    return n;
}
