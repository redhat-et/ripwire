#pragma once

#include <iterator>
#include <vector>

namespace rw
{

// `from`'s elements moved onto the end of `to`, in order: the merge step of a per-file, per-worker or per-pass list
// folded into one. `from` is left holding moved-from elements; the caller drops or clears it.
template <class T>
inline void appendMoved( std::vector<T>& to, std::vector<T>& from )
{
    to.insert( to.end(), std::make_move_iterator( from.begin() ), std::make_move_iterator( from.end() ) );
}

}   // namespace rw
