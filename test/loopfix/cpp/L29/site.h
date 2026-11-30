#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L29 a lazy fill: the table is built on the first trip only, under its own emptiness guard.
std::vector<unsigned> sites();
std::string           text();
unsigned lines()
{
    const std::vector<unsigned> ss = sites();
    const std::string           src = text();
    std::vector<unsigned>       starts;
    unsigned                    n = 0;
    for( const unsigned s : ss )
    {
        if( starts.empty() )
        {
            for( unsigned b = 0; b < src.size(); ++b )
            {
                if( src[b] == '\n' )
                {
                    starts.push_back( b + 1 );
                }
            }
        }
        n += s < starts.size() ? starts[s] : 0;
    }
    return n;
}
