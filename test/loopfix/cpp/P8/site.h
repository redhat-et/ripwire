#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P8 a filled-to list searched per alias and appended (src/quality.h:10128 at 9c53d4283, row 10, reduced).
std::vector<int> aliasTargets();
std::vector<int> fillAliases()
{
    std::vector<int>       filledTo;
    const std::vector<int> targets = aliasTargets();
    for( const int to : targets )
    {
        if( std::find( filledTo.begin(), filledTo.end(), to ) != filledTo.end() )   // SITE
        {
            continue;
        }
        filledTo.push_back( to );
    }
    return filledTo;
}
