// strict stage-0 site src/mcpserver.h:662 (false: the server's request loop): dispatchMcpLine( req.body, ..., policy ).
#include "common.h"
#include <iostream>

struct Policy
{
    std::string root;
};
struct Request
{
    std::string body;
};
struct Config
{
    int  topK = 0;
    bool stable = false, noRedact = false;
};

std::string fetchBody( const std::string& body, const Policy& policy )
{
    return body + readWholeFile( policy.root + "/index" ).value_or( std::string{} );
}

std::string dispatchMcpLine( const std::string& body, int topK, bool stable, bool noRedact, const Policy& policy )
{
    return topK > 0 && stable != noRedact ? fetchBody( body, policy ) : std::string{};
}

bool readRequest( Request& req )
{
    return static_cast<bool>( std::getline( std::cin, req.body ) );
}

void serveLoop( const Config& cfg, const Policy& policy )
{
    Request req;
    while( readRequest( req ) )
    {
        const std::string r = dispatchMcpLine( req.body, cfg.topK, cfg.stable, cfg.noRedact, policy );
        std::puts( r.c_str() );
    }
}
