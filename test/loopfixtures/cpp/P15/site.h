#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// FP shape 1: a linear find whose RESULT is read is a lookup, not a membership test. The loop is still N x structs, so a
// row is allowed; S1 never prints fix=, so no set idiom can be claimed.
struct StructFields
{
    std::string      key;
    std::vector<int> fields;
};
struct Node
{
    std::string key;
    int         idx = 0;
};
void use( int f );
class Walker
{
public:
    void walk();

private:
    std::vector<StructFields> structs_;
    std::vector<Node>         nodes_;
};
void Walker::walk()
{
    for( const Node& n : nodes_ )
    {
        const auto it = std::find_if( structs_.begin(), structs_.end(), [ & ]( const StructFields& s ) { return s.key == n.key; } );   // SITE
        if( it != structs_.end() )
        {
            use( it->fields[n.idx] );
        }
    }
}
