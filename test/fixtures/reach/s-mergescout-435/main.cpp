// strict stage-0 site src/mergescout.h:435 (false): gitResolveCommitSha( root, std::string( refs[i] ) ) per ref.
#include "common.h"

std::string popenTrimmed( const std::string& cmd )
{
    const std::vector<std::string> lines = gitCommandLines( cmd );
    return lines.empty() ? std::string{} : lines[0];
}

std::string gitResolveCommitSha( const std::string& root, const std::string& ref )
{
    return popenTrimmed( "git -C " + root + " rev-parse --verify " + ref );
}

std::vector<std::string> resolveAll( const std::string& root, const std::vector<std::string_view>& refs )
{
    std::vector<std::string> shas( refs.size() );
    for( std::size_t i = 0; i < refs.size(); ++i )
    {
        shas[i] = gitResolveCommitSha( root, std::string( refs[i] ) );
    }
    return shas;
}
