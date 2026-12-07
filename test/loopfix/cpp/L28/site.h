#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L28 one key's run: the walk starts at a binary search held in a local and stops when the key changes.
struct Key
{
    unsigned anchor = 0, site = 0;
    bool operator<( const Key& o ) const { return anchor != o.anchor ? anchor < o.anchor : site < o.site; }
};
std::vector<unsigned> anchors();
std::vector<Key>      keys();
int runs()
{
    const std::vector<unsigned> as = anchors();
    const std::vector<Key>      ks = keys();
    int                         n  = 0;
    for( const unsigned a : as )
    {
        const auto lo = std::lower_bound( ks.begin(), ks.end(), Key{ a, 0 } );
        for( auto it = lo; it != ks.end() && it->anchor == a; ++it )
        {
            ++n;
        }
    }
    return n;
}
