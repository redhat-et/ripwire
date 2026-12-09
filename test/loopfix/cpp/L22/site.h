#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L22 a stack popped by an inner loop and pushed by the outer one: pops never exceed pushes.
struct Span
{
    unsigned begin = 0, end = 0;
};
std::vector<Span> spans();
unsigned nestedCount()
{
    const std::vector<Span> ss = spans();
    std::vector<Span>       open;
    unsigned                nested = 0;
    for( const Span& s : ss )
    {
        while( !open.empty() && open.back().end <= s.begin )
        {
            open.pop_back();
        }
        nested += open.empty() ? 0 : 1;
        open.push_back( s );
    }
    return nested;
}
