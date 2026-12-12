// exportmacrofix/pos/Http.cpp — out-of-line definitions of the members Http.hpp declares under export-macro heads.
#include "Http.hpp"

namespace net
{
static int encodeRequest( const std::string& body )
{
    return int( body.size() );
}

Http::Http()
{
}

void Http::setHost( const std::string& host )
{
    m_host = host;
}

int Http::sendRequest( const Request& request )
{
    return encodeRequest( m_host ) + request.fieldCount();
}

void Http::Request::setField( const std::string& field )
{
    m_body = field;
}

int Http::Request::fieldCount() const
{
    return encodeRequest( m_body );
}

int Endpoint::port()
{
    return 80;
}

bool Socket::connectTo( int port )
{
    return port == this->port();
}

bool TcpSocket::listenOn( int port )
{
    return connectTo( port );
}
}   // namespace net

int runClient()
{
    net::Http http;
    http.setHost( "example.invalid" );
    net::Http::Request request;
    return http.sendRequest( request );
}
