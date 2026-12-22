#pragma once
// Bracket depth, spelled once: the step one token or byte takes, and the walk to the element that closes a group. The clone pass's
// block splitter (cloneblock.h), crossref's generic-argument skip and the assertion ladder's argument split (qdassertladder.h) read it.
#include <cstddef>
#include <string_view>

namespace rw::bracketdepth
{

// The depth step of one token: +1 when it is one of `opens`, -1 when one of `closes`, 0 otherwise (and for any token longer than a byte).
// The default pair counts parentheses and brackets, not braces: a C-family body is one brace block, and its statements sit inside it.
inline int bracketStep( std::string_view t, std::string_view opens = "([", std::string_view closes = ")]" ) noexcept
{
    if( t.size() != 1 )
    {
        return 0;
    }
    return opens.find( t[0] ) != std::string_view::npos ? 1 : closes.find( t[0] ) != std::string_view::npos ? -1 : 0;
}

// The index of the element of `seq` at which the running depth (the sum of `step` over the elements from `open`) is back to zero —
// the close of the group `open` opens — or npos when `seq` ends first.
template<class Seq, class Step>
inline std::size_t depthCloseOf( const Seq& seq, std::size_t open, Step&& step ) noexcept
{
    int depth = 0;
    for( std::size_t i = open; i < seq.size(); ++i )
    {
        depth += step( seq[i] );
        if( depth == 0 )
        {
            return i;
        }
    }
    return std::string_view::npos;
}

}   // namespace rw::bracketdepth
