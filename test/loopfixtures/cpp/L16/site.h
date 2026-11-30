#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L16 the reuse case of FP shape 8 (src/clones.h:1014, reduced): the scratch row is a by-reference parameter.
std::vector<int> lengths();
int editRows( std::vector<int>& prevRow )
{
    const std::vector<int> ls  = lengths();
    int                    sum = 0;
    for( const int nb : ls )
    {
        prevRow.assign( std::size_t( nb ) + 1, 0 );
        sum += int( prevRow.size() );
    }
    return sum;
}
