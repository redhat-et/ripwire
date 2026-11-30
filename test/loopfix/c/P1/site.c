/* P1 C: strcat appends to a buffer whose length is re-measured on every trip (the classic Schlemiel). */
#include <string.h>
void joinAll( char* buf, const char* const* parts, size_t n )
{
    char local[4096];
    local[0] = 0;
    for( size_t i = 0; i < n; ++i )
    {
        strcat( local, parts[i] );   /* SITE */
    }
    strcpy( buf, local );
}
