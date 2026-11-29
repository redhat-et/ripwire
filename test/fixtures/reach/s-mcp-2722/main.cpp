// strict stage-0 site src/mcp.h:2722 (false: a request batch): runBatchSub( path, objs[i], ... ) per sub-request.
#include "common.h"

struct Index
{
    Ingest      ing;
    std::size_t bytes = 0;
};

Index getIndex( const std::string& root )
{
    Index ix;
    ix.ing.root = root;
    for( unsigned i = 0; i < ix.ing.files.size(); ++i )
    {
        ix.bytes += readWholeFile( diskPath( ix.ing, i ) ).value_or( std::string{} ).size();
    }
    return ix;
}

std::string runBatchSub( const std::string& path, const std::string& obj, int topK, bool stable, const void* redact, int posture )
{
    const Index ix = getIndex( path );
    return obj + std::to_string( ix.bytes + std::size_t( topK + posture ) ) + ( stable && redact != nullptr ? "s" : "" );
}

std::vector<std::string> runBatch( const std::string& path, const std::vector<std::string>& objs, int topK )
{
    std::vector<std::string> subs;
    for( std::size_t i = 0; i < objs.size(); ++i )
    {
        subs.push_back( runBatchSub( path, objs[i], topK, true, nullptr, 0 ) );
    }
    return subs;
}
