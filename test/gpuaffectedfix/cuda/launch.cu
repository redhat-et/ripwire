// CUDA launches inside `\`-continued macro bodies (llama.cpp ggml-cuda allreduce.cu LAUNCH_AR_KERNEL shape).
__global__ void scale_kernel( float* x, float a )
{
    x[threadIdx.x] *= a;
}

template <typename T>
__global__ void tscale_kernel( T* x )
{
    x[threadIdx.x] += 1;
}

// launched nowhere: a caller-less entry point, so --affected on this file discloses it
__global__ void orphan_kernel( float* x )
{
    x[0] = 0;
}

void launch_all( float* d, cudaStream_t s )
{
#define LAUNCH_SCALE( A ) \
    scale_kernel<<<dim3( 1 ), dim3( 32 ), 0, s>>>( \
        d, A )
#define LAUNCH_T( T ) \
    tscale_kernel<T><<<1, 32>>>( reinterpret_cast<T*>( d ) )
    LAUNCH_SCALE( 2.0f );
    LAUNCH_T( float );
}
