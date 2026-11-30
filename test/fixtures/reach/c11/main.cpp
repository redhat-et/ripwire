// C11: a call bound by name alone to two same-named callees, one of them costly: the binder takes no uncertain edge.
#include "common.h"

struct DiskSource
{
    std::string root;
    std::string load( const std::string& key ) const
    {
        return readWholeFile( root + "/" + key ).value_or( std::string{} );
    }
};

struct MemSource
{
    std::string blob;
    std::string load( const std::string& key ) const
    {
        return blob.substr( 0, key.size() );
    }
};

template <class Src>
std::size_t totalOf( const Src& src, const std::vector<std::string>& keys )
{
    std::size_t total = 0;
    for( const std::string& k : keys )
    {
        total += src.load( k ).size();
    }
    return total;
}
