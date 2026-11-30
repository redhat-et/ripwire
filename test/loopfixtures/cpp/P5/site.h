#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P5 the pre-fix text of a site this tree fixed (src/quality.h:7076 defectSitesOf at 9c53d4283, before #868): every site
// counts newlines from byte 0 of its file. RED ON BASE: the fixed form is L13 (a line-start table).
struct Site
{
    std::size_t startByte = 0;
    unsigned    line      = 0;
};
std::string       readWholeFile( const char* path );
std::vector<Site> scanSites( const std::string& src );
std::vector<Site> defectSitesOf( const char* path )
{
    const std::string src   = readWholeFile( path );
    std::vector<Site> sites = scanSites( src );
    for( Site& st : sites )
    {
        st.line = static_cast<unsigned>( 1 + std::count( src.begin(), src.begin() + st.startByte, '\n' ) );   // SITE
    }
    return sites;
}
