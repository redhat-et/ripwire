// G2 DECOY: a plain C++ header that only TALKS about CUDA — kernel<<<grid, block>>>( args ) and a
// __global__ / __device__ / __shared__ qualifier appear here in a comment, so the sniff must NOT reroute it.
#include <ostream>

namespace hd
{
template <typename T> struct Box;
template <typename T> std::ostream& operator<<( std::ostream& os, const Box<T>& b );

template <typename T> struct Box
{
    T v;
    friend std::ostream& operator<<<T>( std::ostream& os, const Box<T>& b );   // operator<< specialization, not a launch
};

inline const char* hd_usage()
{
    return "launch with k<<<g, b>>>( x ) and mark it __global__";
}

inline const char* hd_rawUsage()
{
    return R"doc(k<<<g, b>>>( x ) __device__)doc";
}

// The grammar probe: `__host__` is an IDENTIFIER to tree_sitter_cpp and a KEYWORD to tree_sitter_cuda, so this
// definition is extracted only while the header stays on the C++ grammar.
inline int __host__( int v )
{
    return v + 1;
}

inline int hd_callProbe()
{
    return __host__( 41 );
}

/* <<<<<<< HEAD — a merge-conflict marker inside a comment */
int hd_include__device__guard = 0;   // the marker spelled INSIDE an identifier is not a token
}
