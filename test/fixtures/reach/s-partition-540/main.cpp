// strict stage-0 site src/partition.h:540 (plausible): renderMaskedBundle per partition reaches findClones, which reads
// every file of the context.
#include "common.h"

struct RenderCtx
{
    Ingest ing;
};
struct Group
{
    std::vector<unsigned> files;
};
struct BundleOut
{
    std::size_t bytes = 0;
};

std::size_t findClones( const Ingest& ing )
{
    std::size_t n = 0;
    for( unsigned f = 0; f < ing.files.size(); ++f )
    {
        std::FILE* fp = std::fopen( diskPath( ing, f ).c_str(), "rb" );
        if( fp != nullptr )
        {
            n += std::fclose( fp ) == 0 ? 1u : 0u;
        }
    }
    return n;
}

BundleOut renderMaskedBundle( const RenderCtx& ctx, const Group& group, std::size_t tokens )
{
    BundleOut b;
    b.bytes = findClones( ctx.ing ) + group.files.size() + tokens;
    return b;
}

std::size_t renderAll( const RenderCtx& renderCtx, const std::vector<Group>& groups, std::size_t partitionTokens )
{
    std::size_t total = 0;
    for( std::size_t p = 0; p < groups.size(); ++p )
    {
        BundleOut b = renderMaskedBundle( renderCtx, groups[p], partitionTokens );
        total += b.bytes;
    }
    return total;
}
