#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L9 a CSR walk: the inner range is the outer item's own slice, so the pair is linear in the edges (src/ingest_cache.h:3874).
std::vector<unsigned> offsets();
std::vector<unsigned> targets();
unsigned edgeSum()
{
    const std::vector<unsigned> off = offsets();
    const std::vector<unsigned> tgt = targets();
    unsigned                    sum = 0;
    for( std::size_t u = 0; u + 1 < off.size(); ++u )
    {
        for( unsigned e = off[u]; e < off[u + 1]; ++e )
        {
            sum += tgt[e];
        }
    }
    return sum;
}
