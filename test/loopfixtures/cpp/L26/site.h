#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L26 an inner loop capped at a named constant around a per-item search: the outer loop's own rows are unaffected.
inline constexpr std::size_t kPeek = 4;
std::vector<std::string> lines();
int peeks()
{
    const std::vector<std::string> ls = lines();
    int                            n  = 0;
    for( const std::string& l : ls )
    {
        for( std::size_t i = 0; i < l.size(); ++i )
        {
            if( i >= kPeek )
            {
                break;
            }
            n += l[i] == ' ' ? 1 : 0;
        }
    }
    return n;
}
