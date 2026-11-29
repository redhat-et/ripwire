// C7: guarded callees — a function-local static (read once), a preloaded value returned early, a read only when nothing
// was handed in.
#include "common.h"

std::string loadFile( const std::string& path )
{
    return readWholeFile( path ).value_or( std::string{} );
}

const std::string& configText( const std::string& path )
{
    static const std::string text = loadFile( path );
    return text;
}

std::string textOf( const std::string& path, const std::string* preloaded )
{
    if( preloaded != nullptr )
    {
        return *preloaded;
    }
    return loadFile( path );
}

std::string textOrLoad( const std::string& path, const std::string* preloaded )
{
    std::string text;
    if( !preloaded )
    {
        text = loadFile( path );
    }
    return preloaded ? *preloaded : text;
}

std::size_t sizes( const std::vector<std::string>& keys, const std::string& path, const std::string* pre )
{
    std::size_t total = 0;
    for( const std::string& k : keys )
    {
        total += k.size() + configText( path ).size() + textOf( path, pre ).size() + textOrLoad( path, pre ).size();
    }
    return total;
}
