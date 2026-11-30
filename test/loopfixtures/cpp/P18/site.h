#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// FP shape 7 (src/serialize.h:6581 sameAsSourceOf, reduced): a second scan reads the first match's field.
struct Printed
{
    std::string text;
    int         n = 0;
};
class Renderer
{
public:
    int ambiguousRows();

private:
    std::vector<Printed>     printed_;
    std::vector<std::string> wanted_;
};
int Renderer::ambiguousRows()
{
    int amb = 0;
    for( const std::string& t : wanted_ )
    {
        const auto first = std::ranges::find_if( printed_, [ & ]( const Printed& r ) { return r.text == t; } );   // SITE
        if( first == printed_.end() )
        {
            continue;
        }
        amb += std::ranges::any_of( printed_, [ & ]( const Printed& r ) { return r.n == first->n && r.text != t; } ) ? 1 : 0;
    }
    return amb;
}
