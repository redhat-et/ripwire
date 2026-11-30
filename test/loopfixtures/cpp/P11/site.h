#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// P11 every heading walked for each anchor (src/ingest_docs.h:513 at 9c53d4283, row 7, reduced).
struct Heading
{
    std::size_t at = 0;
};
std::vector<Heading>     headingsOf( const std::string& doc );
std::vector<std::size_t> anchorsOf( const std::string& doc );
std::vector<int> owners( const std::string& doc )
{
    const std::vector<Heading>     headings = headingsOf( doc );
    const std::vector<std::size_t> anchors  = anchorsOf( doc );
    std::vector<int>               out;
    for( const std::size_t a : anchors )
    {
        int owner = -1;
        for( std::size_t h = 0; h < headings.size(); ++h )   // SITE
        {
            if( headings[h].at <= a )
            {
                owner = int( h );
            }
        }
        out.push_back( owner );
    }
    return out;
}
