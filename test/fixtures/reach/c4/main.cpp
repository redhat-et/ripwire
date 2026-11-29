// C4: the command is built from two parameters; one of them varies in the caller's loop.
#include "common.h"

struct Case
{
    std::string ref;
};

std::string gitResolveCommitSha( const std::string& root, const std::string& ref )
{
    const std::string              cmd   = "git -C " + root + " rev-parse --verify " + ref;
    const std::vector<std::string> lines = gitCommandLines( cmd );
    return lines.empty() ? std::string{} : lines[0];
}

std::vector<std::string> badRefs( const std::string& root, const std::vector<Case>& cases )
{
    std::vector<std::string> bad;
    for( const Case& c : cases )
    {
        if( gitResolveCommitSha( root, c.ref ).empty() )
        {
            bad.push_back( c.ref );
        }
    }
    return bad;
}
