#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L27 a merge walk: the span cursor is declared before the token loop and only moves forward, so its trips total the spans.
struct Span
{
    unsigned begin = 0, end = 0;
};
std::vector<unsigned> starts();
std::vector<Span>     spans();
int outside()
{
    const std::vector<unsigned> at = starts();
    const std::vector<Span>     sp = spans();
    std::size_t                 b  = 0;
    int                         n  = 0;
    for( const unsigned a : at )
    {
        while( b < sp.size() && sp[b].end <= a )
        {
            ++b;
        }
        n += b < sp.size() && sp[b].begin <= a ? 0 : 1;
    }
    return n;
}
