/* L2 C: the strlen is hoisted out of the loop. */
#include <string.h>
int lowerCount( void )
{
    char         s[256] = "a fixed buffer the loop reads";
    const size_t len    = strlen( s );
    int          n      = 0;
    for( size_t i = 0; i < len; ++i )
    {
        n += s[i] >= 'a' && s[i] <= 'z';
    }
    return n;
}
