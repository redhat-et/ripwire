// strict stage-0 site src/skilleval.h:789 (confirmed): lexicalScores per prompt row, in a conditional.
#include "common.h"

struct Row
{
    std::string prompt;
    bool        semantic = false;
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
        scores[f] = text && text->find( q ) != std::string::npos ? 1.f : 0.f;
    }
    return scores;
}

std::vector<float> lexicalScores( const Ingest& ing, const std::vector<unsigned>& off, const std::vector<unsigned>& tgt, std::string_view q )
{
    return off.size() == tgt.size() ? lexicalScanText( ing, q ) : std::vector<float>{};
}

std::size_t rankRows( const Ingest& ing, const Graph& g, const std::vector<Row>& rows )
{
    std::size_t hits = 0;
    for( const Row& row : rows )
    {
        const std::vector<float> s = row.semantic ? std::vector<float>{}
                                                  : lexicalScores( ing, g.outOff, g.outTargets, row.prompt );
        hits += s.empty() ? 0u : 1u;
    }
    return hits;
}
