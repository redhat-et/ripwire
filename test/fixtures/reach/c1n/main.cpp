// C1n: the 409087a9 head form — the corpus is read once above the loop and the text is passed in.
#include "common.h"

struct Query
{
    std::string name;
};

std::vector<std::string> readCorpus( const Ingest& ing )
{
    std::vector<std::string> texts;
    for( unsigned f = 0; f < ing.files.size(); ++f )
    {
        texts.push_back( readWholeFile( diskPath( ing, f ) ).value_or( std::string{} ) );
    }
    return texts;
}

std::vector<float> lexicalScanTexts( const std::vector<std::string>& texts, std::string_view q )
{
    std::vector<float> scores;
    for( const std::string& t : texts )
    {
        scores.push_back( t.find( q ) != std::string::npos ? 1.f : 0.f );
    }
    return scores;
}

std::vector<float> lexicalScores( const std::vector<std::string>& texts, std::string_view q )
{
    return lexicalScanTexts( texts, q );
}

float runEval( const Ingest& ing, const std::vector<Query>& qs )
{
    const std::vector<std::string> texts = readCorpus( ing );
    float                          total = 0.f;
    for( const Query& sm : qs )
    {
        const std::vector<float> sub = lexicalScores( texts, sm.name );
        total += sub.empty() ? 0.f : sub[0];
    }
    return total;
}
