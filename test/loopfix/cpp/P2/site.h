#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P2 prefix count from 0: each trip counts newlines from the start of the text (src/handlerrule.h:622 at 9c53d4283, reduced).
std::string              readText();
std::vector<std::size_t> offsetsIn( const std::string& t );
std::vector<int> linesOfOffsets()
{
    const std::string              t    = readText();
    const std::vector<std::size_t> offs = offsetsIn( t );
    std::vector<int>               out;
    for( const std::size_t at : offs )
    {
        out.push_back( int( std::count( t.begin(), t.begin() + at, '\n' ) ) );   // SITE
    }
    return out;
}
