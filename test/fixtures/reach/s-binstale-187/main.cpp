// strict stage-0 site src/binstale.h:187 (plausible by the stage-0 label): lastTouchingCommit( root, bin ) per binary.
// Source reading 11-29: `bin` IS the loop variable, so S = { root, bin } and one S input varies.
#include "common.h"

std::string lastTouchingCommit( const std::string& root, const std::string& path )
{
    const std::vector<std::string> lines = gitCommandLines( "git -C " + root + " log -1 --format=%H -- " + path );
    return lines.empty() ? std::string{} : lines[0];
}

std::size_t staleBinaries( const std::string& root, const std::vector<std::string>& binaries )
{
    std::size_t stale = 0;
    for( const std::string& bin : binaries )
    {
        const std::string binCommit = lastTouchingCommit( root, bin );
        stale += binCommit.empty() ? 1u : 0u;
    }
    return stale;
}
