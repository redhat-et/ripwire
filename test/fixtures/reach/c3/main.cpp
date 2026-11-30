// C3: a spawn whose every input is invariant in the caller's loop (the gitRepoToplevel( dir ) shape).
#include "common.h"

std::string gitRepoToplevel( const std::string& dir )
{
    const std::string              cmd   = "git -C '" + dir + "' rev-parse --show-toplevel";
    const std::vector<std::string> lines = gitCommandLines( cmd );
    return lines.empty() ? std::string{} : lines[0];
}

std::size_t probeAll( const std::vector<std::string>& files, const std::string& dir )
{
    std::size_t hits = 0;
    for( const std::string& f : files )
    {
        const std::string top = gitRepoToplevel( dir );
        hits += f.starts_with( top ) ? 1u : 0u;
    }
    return hits;
}
