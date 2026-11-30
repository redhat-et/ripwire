#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L24 an inner loop followed by break: it runs on one trip of the outer loop only, O(N + M).
class Once
{
public:
    int sumFor( int id );

private:
    std::vector<int> xs_, ys_;
};
int Once::sumFor( int id )
{
    int s = 0;
    for( const int x : xs_ )
    {
        if( x == id )
        {
            for( const int y : ys_ )
            {
                s += y;
            }
            break;
        }
    }
    return s;
}
