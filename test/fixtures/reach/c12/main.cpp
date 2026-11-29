// C12: recursion — a walker that reads a file per node, called in a loop over roots.
#include "common.h"

struct Node
{
    std::string       path;
    std::vector<Node> kids;
};

std::size_t walkNode( const Node& n )
{
    std::size_t total = readWholeFile( n.path ).value_or( std::string{} ).size();
    for( const Node& k : n.kids )
    {
        total += walkNode( k );
    }
    return total;
}

std::size_t walkAll( const std::vector<Node>& roots )
{
    std::size_t total = 0;
    for( const Node& r : roots )
    {
        total += walkNode( r );
    }
    return total;
}
