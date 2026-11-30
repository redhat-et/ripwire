#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P19 a search in a callback's predicate: the lambda's return leaves the lambda, once per trip of the any_of.
class Matcher
{
public:
    bool anyShared();

private:
    std::vector<int> xs_, ys_;
};
bool Matcher::anyShared()
{
    return std::any_of( xs_.begin(), xs_.end(), [ & ]( int x ) { return std::find( ys_.begin(), ys_.end(), x ) != ys_.end(); } );   // SITE
}
