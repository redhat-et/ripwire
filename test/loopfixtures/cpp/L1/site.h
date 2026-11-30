#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L1 a count whose start is carried from the last trip: linear in total (src/crossref.h:2722 at 9c53d4283, reduced).
std::string              loadText();
std::vector<std::size_t> positionsIn( const std::string& text );
std::vector<int> lineNumbers()
{
    const std::string              text = loadText();
    const std::vector<std::size_t> ps   = positionsIn( text );
    std::vector<int>               out;
    std::size_t                    counted = 0;
    int                            line    = 1;
    for( const std::size_t pos : ps )
    {
        line += int( std::count( text.begin() + counted, text.begin() + pos, '\n' ) );
        counted = pos;
        out.push_back( line );
    }
    return out;
}
