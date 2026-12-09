#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L7 a count in a return statement runs once per call, not once per trip (src/fielduses.h:352 at 9c53d4283, reduced).
std::vector<int> uses();
std::vector<int> fields();
long firstUseCount()
{
    const std::vector<int> us = uses();
    const std::vector<int> fs = fields();
    for( const int f : fs )
    {
        if( f > 0 )
        {
            return std::count( us.begin(), us.end(), f );
        }
    }
    return 0;
}
