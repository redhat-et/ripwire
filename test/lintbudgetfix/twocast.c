/* lintbudgetcheck.sh fixture: the per-row truth of --lint's c-style-cast count (see arm 1b there). */
int take( int a, int b );

int sameRow( int a )
{
    return take( (unsigned char)a, (unsigned char)a );
}

int twoRows( int a, int b )
{
    return take( (unsigned char)a, (unsigned char)b );
}
