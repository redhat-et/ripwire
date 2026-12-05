#pragma once
// G2 fixture: a CUDA kernel AND its host launcher in a C++-spelled header — the shape of cutlass's
// tools/util/include/cutlass/util/mixed_dtype_utils.hpp (dequantize_kernel<<<blocks, tpb, 0, stream>>>).

template <typename T>
__global__ void hk_dequantize( T* out, const T* in, int n )
{
    const int i = blockIdx.x * blockDim.x + threadIdx.x;
    if( i < n )
    {
        out[ i ] = in[ i ] * T( 2 );
    }
}

template <typename T>
void hk_launchDequantize( T* out, const T* in, int n, cudaStream_t stream )
{
    const int tpb    = 128;
    const int blocks = ( n + tpb - 1 ) / tpb;
    hk_dequantize<<<blocks, tpb, 0, stream>>>( out, in, n );
}
