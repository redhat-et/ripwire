#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P6 loops as operations over a whole-index member (src/quality.h:2496 at 9c53d4283, audit-2 row 5, reduced).
struct Method
{
    std::string owner;
};
class DropPass
{
public:
    int run();

private:
    std::vector<Method>      symbols_;
    std::vector<std::string> dropped_;
};
int DropPass::run()
{
    int hits = 0;
    for( const std::string& d : dropped_ )
    {
        for( const Method& m : symbols_ )   // SITE
        {
            hits += m.owner == d ? 1 : 0;
        }
    }
    return hits;
}
