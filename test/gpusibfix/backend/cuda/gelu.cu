// CUDA gelu: a kernel with NO sibling in any other backend (no name, no stem) — its answers stay byte-identical.
__global__ void gelu_f32( const float* x, float* y, int n )
{
    int i = threadIdx.x;
    if( i < n )
    {
        y[i] = x[i] * 0.5f;
    }
}
