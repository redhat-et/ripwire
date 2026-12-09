#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L18 the inner loop walks the outer element's own members: defs_[d].all is the item of the d loop.
struct EnumDef
{
    std::vector<std::string> all;
};
class Enums
{
public:
    void seal();

private:
    std::vector<EnumDef>                          defs_;
    std::vector<std::pair<unsigned, unsigned>>    byMember_;
};
void Enums::seal()
{
    byMember_.clear();
    for( unsigned d = 0; d < defs_.size(); ++d )
    {
        for( unsigned m = 0; m < defs_[d].all.size(); ++m )
        {
            byMember_.push_back( { d, m } );
        }
    }
}
