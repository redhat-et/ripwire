#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P20 a callback loop as the multiplying loop: the count runs on every element the for_each visits.
class Tally
{
public:
    long total();

private:
    std::vector<int> xs_, ys_;
};
long Tally::total()
{
    long n = 0;
    std::for_each( xs_.begin(), xs_.end(), [ & ]( int x ) { n += std::count( ys_.begin(), ys_.end(), x ); } );   // SITE
    return n;
}
