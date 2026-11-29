// strict stage-0 site src/verbs_change.h:1307 (plausible): computeLensRanking( d, laneTask ) per lane reads files and
// spawns git, both from d alone.
#include "common.h"

struct LensCtx
{
    Ingest      ing;
    std::string root;
};
struct Task
{
    std::string text;
};
struct Ranking
{
    std::vector<float> rank;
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

std::vector<std::string> gitLogFileSets( const std::string& root )
{
    return gitCommandLines( "git -C " + root + " log --name-only" );
}

Ranking computeLensRanking( const LensCtx& d, const Task& task )
{
    Ranking r;
    r.rank = lexicalScanText( d.ing, task.text );
    r.rank.push_back( float( gitLogFileSets( d.root ).size() ) );
    return r;
}

std::vector<std::vector<float>> laneRanking( const LensCtx& d, const std::vector<std::string>& lanes )
{
    std::vector<std::vector<float>> laneRanks;
    for( const std::string& lane : lanes )
    {
        const Task laneTask{ lane };
        laneRanks.push_back( computeLensRanking( d, laneTask ).rank );
    }
    return laneRanks;
}
