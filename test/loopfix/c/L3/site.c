/* L3 C: strlen( s ) re-run each trip, but s is a fixed 256-byte array: bounded by a constant. */
#include <string.h>
int upperCountFixed( void )
{
    char s[256] = "a fixed buffer the loop reads";
    int  n      = 0;
    for( size_t i = 0; i < strlen( s ); ++i )
    {
        n += s[i] >= 'A' && s[i] <= 'Z';
    }
    return n;
}
