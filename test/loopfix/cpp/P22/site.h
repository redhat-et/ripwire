#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P22 the cursor starts over on every trip: the inner while rescans the spans for each start.
struct Span
{
    unsigned begin = 0, end = 0;
};
std::vector<unsigned> starts();
std::vector<Span>     spans();
int outsideAgain()
{
    const std::vector<unsigned> at = starts();
    const std::vector<Span>     sp = spans();
    std::size_t                 b  = 0;
    int                         n  = 0;
    for( const unsigned a : at )
    {
        b = 0;
        while( b < sp.size() && sp[b].end <= a )   // SITE
        {
            ++b;
        }
        n += b < sp.size() && sp[b].begin <= a ? 0 : 1;
    }
    return n;
}
