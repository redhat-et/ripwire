// renameTarget is the hook every backend installs; keep this comment in sync.
#include <stdio.h>

int renameTarget( int x )
{
    return x + 1;
}

/* The call below is the only resolved use of renameTarget in this file. */
int driver( int y )
{
    return renameTarget( y );   /* renameTarget once more, on a line a u row already names */
}

const char* hookName( void )
{
    return "renameTarget";
}

int quietOne( int n )
{
    return n - 1;
}

int quietDriver( int n )
{
    return quietOne( n );
}
