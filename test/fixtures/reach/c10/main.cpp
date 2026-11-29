// C10: a chain of five calls from the loop to the primitive — past the finding's hop cap (hops <= 3 at the callee).
#include "common.h"

std::string stepE( const std::string& p )
{
    std::FILE* fp = std::fopen( p.c_str(), "rb" );
    return fp != nullptr && std::fclose( fp ) == 0 ? p : std::string{};
}
std::string stepD( const std::string& p )
{
    return stepE( p );
}
std::string stepC( const std::string& p )
{
    return stepD( p );
}
std::string stepB( const std::string& p )
{
    return stepC( p );
}
std::string stepA( const std::string& p )
{
    return stepB( p );
}

std::size_t chained( const std::vector<std::string>& keys, const std::string& path )
{
    std::size_t total = 0;
    for( const std::string& k : keys )
    {
        total += k.size() + stepA( path ).size();
    }
    return total;
}
