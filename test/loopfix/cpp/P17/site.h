#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// FP shape 3 (src/ingest_binds.h:8071 bindsFinalize, reduced): the nested loop's order is real, but no realistic driver is
// known; why= may state the order and the containers, never a size or a corpus.
struct Clobber
{
    int var = 0;
};
std::vector<Clobber> unknowns();
std::vector<Clobber> positions();
int finalizeBinds()
{
    const std::vector<Clobber> fnUnk = unknowns();
    const std::vector<Clobber> fnPos = positions();
    int                        hits  = 0;
    for( const Clobber& u : fnUnk )
    {
        for( std::size_t p = 0; p < fnPos.size(); ++p )   // SITE
        {
            if( fnPos[p].var == u.var )
            {
                ++hits;
                break;
            }
        }
    }
    return hits;
}
