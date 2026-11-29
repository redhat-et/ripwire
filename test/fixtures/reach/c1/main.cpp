// C1: 409087a9^ reduced — a loop over queries re-reads the corpus through two calls.
#include "common.h"

struct Query
{
    std::string name;
};
struct Graph
{
    std::vector<unsigned> outOff, outTargets;
};

std::vector<float> lexicalScanText( const Ingest& ing, std::string_view q )
{
    std::vector<float> scores( ing.files.size(), 0.f );
    for( unsigned f = 0; f < ing.files.size(); ++f )
    {
        const std::optional<std::string> text = readWholeFile( diskPath( ing, f ) );
        if( text && text->find( q ) != std::string::npos )
        {
            scores[f] = 1.f;
        }
    }
    return scores;
}

std::vector<float> lexicalScores( const Ingest& ing, const std::vector<unsigned>& off, const std::vector<unsigned>& tgt, std::string_view q )
{
    return off.size() == tgt.size() ? lexicalScanText( ing, q ) : std::vector<float>{};
}

float runEval( const Ingest& ing, const Graph& g, const std::vector<Query>& qs )
{
    float total = 0.f;
    for( const Query& sm : qs )
    {
        const std::vector<float> sub = lexicalScores( ing, g.outOff, g.outTargets, sm.name );
        total += sub.empty() ? 0.f : sub[0];
    }
    return total;
}
