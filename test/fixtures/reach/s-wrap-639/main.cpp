// strict stage-0 site src/wrap.h:639 (false): scanSkillFileChecked( p ) — one read per skill file, p is the loop item.
#include "common.h"

struct SkillFileReadResult
{
    std::size_t bytes = 0;
    bool        ok    = false;
};

SkillFileReadResult scanSkillFileChecked( const std::string& path )
{
    SkillFileReadResult r;
    std::ifstream       f( path );
    std::string         line;
    while( std::getline( f, line ) )
    {
        r.bytes += line.size();
    }
    r.ok = r.bytes > 0;
    return r;
}

std::size_t scanSkills( const std::vector<std::string>& paths )
{
    std::size_t total = 0;
    for( const std::string& p : paths )
    {
        const SkillFileReadResult res = scanSkillFileChecked( p );
        total += res.ok ? res.bytes : 0u;
    }
    return total;
}
