#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// FP shape 4: count whose value distinguishes 0, 1 and more is a multiplicity, not membership. The scan is still per item.
struct Pending
{
    int id = 0;
};
void emitOne( const Pending& p );
void bindOne( const Pending& p );
void ambiguous( const Pending& p );
class Finisher
{
public:
    void finish();

private:
    std::vector<Pending> pending_;
    std::vector<int>     bound_;
};
void Finisher::finish()
{
    for( const Pending& p : pending_ )
    {
        const auto n = std::ranges::count( bound_, p.id );   // SITE
        if( n == 0 )
        {
            emitOne( p );
        }
        else if( n == 1 )
        {
            bindOne( p );
        }
        else
        {
            ambiguous( p );
        }
    }
}
