// strict stage-0 site src/resolve.h:3413 (false): readConfigBytes( d + "/package.json" ) while d walks up the tree.
#include "common.h"

std::string readConfigBytes( const std::string& path )
{
    std::FILE* fp = std::fopen( path.c_str(), "rb" );
    if( fp == nullptr )
    {
        return {};
    }
    std::string out;
    char        buf[1024];
    std::size_t n = 0;
    while( ( n = std::fread( buf, 1, sizeof buf, fp ) ) > 0 )
    {
        out.append( buf, n );
    }
    return std::fclose( fp ) == 0 ? out : std::string{};
}

std::string workspaceRoot( const std::string& start )
{
    for( std::string d = start; !d.empty(); d = d.substr( 0, d.rfind( '/' ) ) )
    {
        if( readConfigBytes( d + "/package.json" ).find( "workspaces" ) != std::string::npos )
        {
            return d;
        }
        if( d.rfind( '/' ) == std::string::npos )
        {
            break;
        }
    }
    return {};
}
