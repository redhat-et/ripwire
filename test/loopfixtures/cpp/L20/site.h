#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L20 a walk from a binary search over one key's run.
struct SendSite
{
    unsigned callStart = 0;
    unsigned hits      = 0;
};
class Walk
{
public:
    void count();

private:
    std::vector<SendSite> sites_;
    std::vector<unsigned> refs_;
};
void Walk::count()
{
    const auto byStart = []( const SendSite& s, unsigned at ) { return s.callStart < at; };
    for( const unsigned r : refs_ )
    {
        for( auto it = std::lower_bound( sites_.begin(), sites_.end(), r, byStart ); it != sites_.end() && it->callStart == r; ++it )
        {
            ++it->hits;
        }
    }
}
