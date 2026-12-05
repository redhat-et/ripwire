// CUDA rope: a kernel whose NAME matches no other backend's, but whose file STEM (rope) does.
__global__ void rope_neox_f32( const float* x, float* y, int n )
{
    int i = threadIdx.x;
    if( i < n )
    {
        y[i] = x[i] * 2.0f;
    }
}
