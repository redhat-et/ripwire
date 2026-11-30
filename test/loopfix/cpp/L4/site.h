#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L4 a chain walk bounded by a named constant (src/quality.h:2906 at 9c53d4283, reduced): one scaling search, not two.
inline constexpr int kRenameMaxChain = 16;
struct Rename
{
    std::string from, to;
};
std::vector<Rename> renames();
std::string resolveRename( std::string name )
{
    const std::vector<Rename> rs = renames();
    for( int hop = 0; hop < kRenameMaxChain; ++hop )
    {
        const auto it = std::find_if( rs.begin(), rs.end(), [ & ]( const Rename& r ) { return r.from == name; } );
        if( it == rs.end() )
        {
            break;
        }
        name = it->to;
    }
    return name;
}
