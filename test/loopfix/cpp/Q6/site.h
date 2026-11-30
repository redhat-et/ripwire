#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// FP shape 6 (src/serialize.h:9531 renderWholeFiles, reduced): the one caller sits behind a budget guard, so the site is
// COLD at the default budget. Reach is stage 2's. Reported, not scored.
struct Node
{
    unsigned file = 0;
};
std::vector<Node> selected();
std::vector<unsigned> renderOrder()
{
    std::vector<unsigned>   order;
    const std::vector<Node> nodes = selected();
    for( const Node& n : nodes )
    {
        if( std::find( order.begin(), order.end(), n.file ) == order.end() )   // SITE
        {
            order.push_back( n.file );
        }
    }
    return order;
}
int render( long packBudget )
{
    return packBudget > 2000000 ? int( renderOrder().size() ) : 0;
}
