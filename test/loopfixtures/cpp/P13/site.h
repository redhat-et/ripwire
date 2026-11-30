#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P13 synthetic: a pair loop over a member list with a membership search of a list it grows: N^3.
class Pairs
{
public:
    std::vector<int> joined();

private:
    std::vector<int> xs_;
};
std::vector<int> Pairs::joined()
{
    std::vector<int> seen;
    for( const int a : xs_ )
    {
        for( const int b : xs_ )
        {
            if( std::find( seen.begin(), seen.end(), a + b ) == seen.end() )   // SITE
            {
                seen.push_back( a + b );
            }
        }
    }
    return seen;
}
