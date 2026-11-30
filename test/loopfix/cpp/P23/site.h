#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P23 the table is rebuilt for every site: the inner loop walks the whole text each trip.
std::vector<unsigned> sites();
std::string           text();
unsigned linesAgain()
{
    const std::vector<unsigned> ss = sites();
    const std::string           src = text();
    unsigned                    n = 0;
    for( const unsigned s : ss )
    {
        std::vector<unsigned> starts;
        for( unsigned b = 0; b < src.size(); ++b )   // SITE
        {
            if( src[b] == '\n' )
            {
                starts.push_back( b + 1 );
            }
        }
        n += s < starts.size() ? starts[s] : 0;
    }
    return n;
}
