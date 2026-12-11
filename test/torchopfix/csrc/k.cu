// torchopfix: the kernels and their C++ launchers.
__global__ void my_norm_kernel( int x )
{
}

void my_norm( int x )
{
    my_norm_kernel<<<1, 1>>>( x );
}

__global__ void my_add_kernel( int x )
{
}

void my_add( int x )
{
    my_add_kernel<<<1, 1>>>( x );
}
