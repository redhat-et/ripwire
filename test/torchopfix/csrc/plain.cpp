// torchopfix CONTROLS: an ordinary C++ chain with no registration, and a function handed to a non-torch .impl() outside any
// TORCH_LIBRARY block. plain_kernel keeps its covered: stop; lone_kernel is a value cut at lone_fn, never covered:.
int plain_kernel( int x )
{
    return x + 1;
}

int plain_caller( int x )
{
    return plain_kernel( x ) * 2;
}

int plain_top( int x )
{
    return plain_caller( x ) - 3;
}

struct Registry
{
    void impl( const char* name, int ( *fn )( int ) );
};

int lone_kernel( int x )
{
    return x * 5;
}

int lone_fn( int x )
{
    return lone_kernel( x ) + 7;
}

void wire( Registry& r )
{
    r.impl( "lone", &lone_fn );
}
