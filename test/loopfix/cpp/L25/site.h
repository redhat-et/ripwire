#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L25 a count_if in a return: it runs once, O(N + M).
class First
{
public:
    long countFor( int id );

private:
    std::vector<int> xs_, ys_;
};
long First::countFor( int id )
{
    for( const int x : xs_ )
    {
        if( x == id )
        {
            return std::count_if( ys_.begin(), ys_.end(), [ & ]( int y ) { return y > x; } );
        }
    }
    return 0;
}
