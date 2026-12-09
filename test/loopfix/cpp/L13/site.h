#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L13 the fixed twin of P5 (#868): one line-start table per file, a binary search per site: N log N, not a row.
struct Site
{
    std::size_t startByte = 0;
    unsigned    line      = 0;
};
std::string       loadFileBytes( const char* path );
std::vector<Site> scanSites( const std::string& src );
std::vector<Site> defectSitesOf( const char* path )
{
    const std::string        src   = loadFileBytes( path );
    std::vector<Site>        sites = scanSites( src );
    std::vector<std::size_t> starts{ 0 };
    for( std::size_t i = 0; i < src.size(); ++i )
    {
        if( src[i] == '\n' )
        {
            starts.push_back( i + 1 );
        }
    }
    for( Site& st : sites )
    {
        st.line = static_cast<unsigned>( std::upper_bound( starts.begin(), starts.end(), st.startByte ) - starts.begin() );
    }
    return sites;
}
