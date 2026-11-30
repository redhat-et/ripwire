/* L1 C: strchr over each item string: linear in total. */
#include <string.h>
int slashed( const char* const* names, size_t n )
{
    int hits = 0;
    for( size_t i = 0; i < n; ++i )
    {
        hits += strchr( names[i], '/' ) != 0;
    }
    return hits;
}
