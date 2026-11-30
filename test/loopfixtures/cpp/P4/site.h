#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P4 loops as operations: for each candidate, an inner loop walks every symbol of the index (src/fordispatchhop.h:227 at
// 9c53d4283, reduced). The inner loop's container is a member, so it does not shrink with the candidate.
struct Sym
{
    std::string name;
    int         kind = 0;
};
class Hopper
{
public:
    std::vector<int> hop();

private:
    std::vector<Sym>         symbols_;
    std::vector<std::string> candidates_;
};
std::vector<int> Hopper::hop()
{
    std::vector<int> hits;
    for( const std::string& c : candidates_ )
    {
        for( std::size_t s = 0; s < symbols_.size(); ++s )   // SITE
        {
            if( symbols_[s].name == c )
            {
                hits.push_back( int( s ) );
            }
        }
    }
    return hits;
}
