// G2 fixture: a non-template kernel and its launcher in a `.h` (cutlass examples/common/dist_gemm_helpers.h's
// device_copy_kernel shape) — the 2-argument launch form, here with dim3 operands and a grid-stride loop.
__global__ void hk_deviceCopy( float* dst, const float* src, long long count )
{
    for( long long k = blockIdx.x * (long long) blockDim.x + threadIdx.x; k < count; k += (long long) gridDim.x * blockDim.x )
    {
        dst[ k ] = src[ k ];
    }
}

inline void hk_copyAll( float* dst, const float* src, long long count )
{
    const dim3 grid( 64 ), block( 256 );
    hk_deviceCopy<<<grid, block>>>( dst, src, count );
}
