/* Q2 C: strlen( s ) in the loop condition is re-run on every trip; s is a whole file's text. */
#include <string.h>
char* loadText( const char* path );
int upperCount( const char* path )
{
    char* s = loadText( path );
    int   n = 0;
    for( size_t i = 0; i < strlen( s ); ++i )   /* SITE */
    {
        n += s[i] >= 'A' && s[i] <= 'Z';
    }
    return n;
}
