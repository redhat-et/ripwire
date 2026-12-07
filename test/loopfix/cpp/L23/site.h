#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L23 a scratch key assigned from the item on every trip: the copy is the item's size.
struct KeyBind
{
    std::string var, typeName;
};
class Keys
{
public:
    unsigned build();

private:
    std::vector<KeyBind> bindings_;
    std::string          key_;
};
unsigned Keys::build()
{
    unsigned n = 0;
    for( const KeyBind& b : bindings_ )
    {
        key_.assign( b.var ).push_back( '|' );
        key_.append( b.typeName );
        n += unsigned( key_.size() );
    }
    return n;
}
