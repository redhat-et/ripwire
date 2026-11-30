// C8: an exit path — the loop leaves on the first readable file.
#include "common.h"

std::optional<std::string> readText( const std::string& p )
{
    return readWholeFile( p );
}

std::optional<std::string> firstReadable( const std::vector<std::string>& paths )
{
    for( const std::string& p : paths )
    {
        if( auto t = readText( p ) )
        {
            return t;
        }
    }
    return std::nullopt;
}
