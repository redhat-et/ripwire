// C2: a costly primitive written directly in the loop, its input invariant.
#include "common.h"
#include <regex>

int countMatches( const std::vector<std::string>& lines, const std::string& pattern )
{
    int n = 0;
    for( const std::string& l : lines )
    {
        std::regex re( pattern );
        if( std::regex_search( l, re ) )
        {
            ++n;
        }
    }
    return n;
}
