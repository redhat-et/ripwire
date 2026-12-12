// exportmacrofix/pos/Http.hpp — classes whose head carries an export/visibility macro between the class key and the name.
// The macros are never defined in this tree, exactly as a library header sees them when its config header is elsewhere.
#pragma once
#include <string>

namespace net
{
class NET_API Http
{
public:
    class NET_API Request
    {
    public:
        void setField( const std::string& field );
        int  fieldCount() const;

    private:
        std::string m_body;
    };

    Http();
    void setHost( const std::string& host );
    int  sendRequest( const Request& request );

private:
    std::string m_host;
};

struct NET_EXPORT Endpoint
{
    int port();
};

class NET_API Socket : public Endpoint
{
public:
    bool connectTo( int port );
};

class NET_API TcpSocket final : public Socket
{
public:
    bool listenOn( int port );
};

template <typename T>
class NET_API Buffer
{
public:
    T takeFront();
};

class NET_API NET_DEPRECATED( "use Http" ) LegacyHttp
{
public:
    void legacySend();
};

class [[nodiscard]] NET_API AttrFirst
{
public:
    void attrFirstRun();
};

class NET_API [[deprecated]] AttrAfter
{
public:
    void attrAfterRun();
};

class NET_API URL
{
public:
    std::string toText() const;
};
}   // namespace net
