// strict stage-0 site src/gitmine.h:1016 (now :2050; plausible by the stage-0 label): gitRepoToplevel( resolvedDir ) per
// probe file. Source reading 11-29: resolvedDir is computed per trip, and the loop leaves on the first success.
#include "common.h"

std::string gitRepoToplevel( const std::string& dir )
{
    const std::vector<std::string> lines = gitCommandLines( "git -C '" + dir + "' rev-parse --show-toplevel" );
    return lines.empty() ? std::string{} : lines[0];
}

std::string firstRepoTop( const std::vector<std::string>& disks )
{
    for( const std::string& disk : disks )
    {
        const std::size_t slash       = disk.rfind( '/' );
        const std::string resolvedDir = slash == std::string::npos ? std::string( "." ) : disk.substr( 0, slash );
        const std::string top         = gitRepoToplevel( resolvedDir );
        if( !top.empty() )
        {
            return top;
        }
    }
    return {};
}
