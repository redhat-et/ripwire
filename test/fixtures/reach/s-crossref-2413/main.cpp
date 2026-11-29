// strict stage-0 site src/crossref.h:2413 (now :4450; false): gitResolveCommitSha( root, c.ref ) — the ref varies per case.
#include "common.h"

struct LabelCase
{
    std::string ref;
};

std::string popenTrimmed( const std::string& cmd )
{
    const std::vector<std::string> lines = gitCommandLines( cmd );
    return lines.empty() ? std::string{} : lines[0];
}

std::string gitResolveCommitSha( const std::string& root, const std::string& ref )
{
    return popenTrimmed( "git -C " + root + " rev-parse --verify " + ref );
}

std::vector<std::string> badRefs( const std::string& root, const std::vector<LabelCase>& cases )
{
    std::vector<std::string> bad;
    for( const LabelCase& c : cases )
    {
        if( gitResolveCommitSha( root, c.ref ).empty() )
        {
            bad.push_back( c.ref );
        }
    }
    return bad;
}
