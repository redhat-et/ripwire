#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L15 a search inside each item: every trip scans a different piece, so the total is the sum of the pieces.
std::vector<std::string> words();
int dotted()
{
    const std::vector<std::string> ws = words();
    int                            n  = 0;
    for( const std::string& w : ws )
    {
        n += w.find( '.' ) != std::string::npos ? 1 : 0;
    }
    return n;
}
