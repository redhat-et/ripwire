#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// FP shape 5 (src/serialize.h:10964 packLego, reduced): keep = min( topN, ifaces.size() ) and every caller passes 1 or 12, so
// the outer loop is a constant. Only the callers say so: stage 2. Reported, not scored.
struct S
{
    int v = 0;
};
struct I
{
    int v = 0;
};
void touch( const S& m );
void pack( int topN, const std::vector<S>& syms, const std::vector<I>& ifaces )
{
    const std::size_t keep = std::min<std::size_t>( std::size_t( topN ), ifaces.size() );
    for( std::size_t k = 0; k < keep; ++k )
    {
        for( const S& m : syms )   // SITE
        {
            touch( m );
        }
    }
}
void packOne( const std::vector<S>& syms, const std::vector<I>& ifaces )
{
    pack( 1, syms, ifaces );
}
void packTwelve( const std::vector<S>& syms, const std::vector<I>& ifaces )
{
    pack( 12, syms, ifaces );
}
