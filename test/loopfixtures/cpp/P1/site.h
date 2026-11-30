#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P1 growing membership: a list the loop appends to is searched on every trip (src/handlerrule.h:618 at 9c53d4283, reduced).
struct Rule
{
    std::vector<std::string> readers;
};
std::vector<std::string> callsOf();
Rule buildRule()
{
    Rule                     rule;
    std::vector<std::string> calls = callsOf();
    for( const std::string& fn : calls )
    {
        if( std::find( rule.readers.begin(), rule.readers.end(), fn ) == rule.readers.end() )   // SITE
        {
            rule.readers.push_back( fn );
        }
    }
    return rule;
}
