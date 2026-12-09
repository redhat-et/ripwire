#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L5 a loop over a constant-size list (src/ingest_rest.h:471 at 9c53d4283, reduced).
inline constexpr std::array<const char*, 3> kTitleStyles = { "=", "-", "~" };
std::vector<std::string> linesOf();
int titleLines()
{
    const std::vector<std::string> lines = linesOf();
    int                            n     = 0;
    for( const char* style : kTitleStyles )
    {
        n += int( std::count( lines.begin(), lines.end(), std::string( style ) ) );
    }
    return n;
}
