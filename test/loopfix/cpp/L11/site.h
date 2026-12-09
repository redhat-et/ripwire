#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L11 a layer loop bounded by a named constant around one scan (src/pathgaps.h:1382 at 9c53d4283, reduced).
inline constexpr int kBridgeSlotCrossings = 3;
std::vector<int> slots();
int crossings( int target )
{
    const std::vector<int> ss = slots();
    int                    n  = 0;
    for( int layer = 0; layer < kBridgeSlotCrossings; ++layer )
    {
        n += int( std::count( ss.begin(), ss.end(), target + layer ) );
    }
    return n;
}
