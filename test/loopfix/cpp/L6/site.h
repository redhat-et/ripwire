#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L6 a constexpr keyword list per line: the search is over the line (the item), not the whole text (src/layout.h:3327).
inline constexpr std::array<std::string_view, 4> kKeywords = { "if", "for", "while", "return" };
std::vector<std::string> sourceLines();
int keywordHits()
{
    const std::vector<std::string> lines = sourceLines();
    int                            n     = 0;
    for( const std::string& line : lines )
    {
        for( const std::string_view kw : kKeywords )
        {
            n += line.find( kw ) != std::string::npos ? 1 : 0;
        }
    }
    return n;
}
