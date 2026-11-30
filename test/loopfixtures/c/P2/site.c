/* P2 C: strlen( s ) in the loop condition is re-run on every trip. */
#include <string.h>
int upperCount( void )
{
    char s[256] = "a fixed buffer the loop reads";
    int  n      = 0;
    for( size_t i = 0; i < strlen( s ); ++i )   /* SITE */
    {
        n += s[i] >= 'A' && s[i] <= 'Z';
    }
    return n;
}
