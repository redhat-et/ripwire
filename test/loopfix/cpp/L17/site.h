#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// L17 a cursor carried between two loops: the inner walk starts at the outer counter and the outer counter jumps to its end.
std::vector<std::string> words( const std::string& text )
{
    std::vector<std::string> out;
    for( std::size_t i = 0; i < text.size(); )
    {
        std::size_t end = i;
        while( end < text.size() && text[end] != ' ' )
        {
            ++end;
        }
        out.push_back( text.substr( i, end - i ) );
        i = end + 1;
    }
    return out;
}
