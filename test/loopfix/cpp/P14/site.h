#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// FP shape 2 (sl-seeds/FP_SHAPES.md): sites is a CONCATENATION, so it is not sorted; the quadratic is real and the row is
// right, but a running-counter fix would be wrong. S1 prints no fix= text at all.
struct Site
{
    std::size_t start = 0;
    unsigned    line  = 0;
};
std::vector<Site> scanA( const std::string& src );
std::vector<Site> driftPass( const std::string& src );
std::string       loadSource();
std::vector<Site> numbered()
{
    const std::string src   = loadSource();
    std::vector<Site> sites = scanA( src );
    std::vector<Site> more  = driftPass( src );
    sites.insert( sites.end(), more.begin(), more.end() );
    for( Site& s : sites )
    {
        s.line = unsigned( 1 + std::count( src.begin(), src.begin() + s.start, '\n' ) );   // SITE
    }
    return sites;
}
