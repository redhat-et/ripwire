// C5: a request loop — every line read from stdin is dispatched once; the work is per request, not hoistable.
#include "common.h"
#include <iostream>

struct Policy
{
    std::string configPath;
};

bool readLine( std::string& line )
{
    return static_cast<bool>( std::getline( std::cin, line ) );
}

std::string loadConfig( const std::string& path )
{
    std::ifstream in( path );
    std::string   first;
    std::getline( in, first );
    return first;
}

std::string dispatch( const std::string& line, const Policy& policy )
{
    return line.empty() ? std::string{} : loadConfig( policy.configPath );
}

void serve( const Policy& policy )
{
    std::string line;
    while( readLine( line ) )
    {
        std::puts( dispatch( line, policy ).c_str() );
    }
}
