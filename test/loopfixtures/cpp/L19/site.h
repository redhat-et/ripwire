#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L19 a CSR walk whose offsets are subscripted by a local derived from the outer item.
struct Declined
{
    std::vector<unsigned> siteList, listOff, listCand;
};
Declined declined();
unsigned candidatePairs()
{
    const Declined g   = declined();
    unsigned       sum = 0;
    for( std::size_t site = 0; site < g.siteList.size(); ++site )
    {
        const unsigned list = g.siteList[site];
        for( unsigned k = g.listOff[list]; k < g.listOff[list + 1] && k < g.listCand.size(); ++k )
        {
            sum += g.listCand[k];
        }
    }
    return sum;
}
