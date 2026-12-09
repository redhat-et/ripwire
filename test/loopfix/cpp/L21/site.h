#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L21 the partner list is cleared on every trip: each trip sorts its own piece.
std::vector<std::vector<unsigned>> buckets();
unsigned partnerSum()
{
    const std::vector<std::vector<unsigned>> bs = buckets();
    std::vector<unsigned>                    partners;
    unsigned                                 sum = 0;
    for( const std::vector<unsigned>& b : bs )
    {
        partners.clear();
        for( const unsigned x : b )
        {
            partners.push_back( x );
        }
        std::sort( partners.begin(), partners.end() );
        sum += partners.empty() ? 0 : partners.front();
    }
    return sum;
}
