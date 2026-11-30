#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P9 the order of first appearance kept by a linear find per node (src/serialize.h:9551 at 9c53d4283, row 17, reduced).
struct Node
{
    unsigned file = 0;
};
class WholeFiles
{
public:
    std::vector<unsigned> order();

private:
    std::vector<Node> nodes_;
};
std::vector<unsigned> WholeFiles::order()
{
    std::vector<unsigned> fileOrder;
    for( const Node& n : nodes_ )
    {
        if( std::find( fileOrder.begin(), fileOrder.end(), n.file ) == fileOrder.end() )   // SITE
        {
            fileOrder.push_back( n.file );
        }
    }
    return fileOrder;
}
