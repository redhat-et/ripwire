#include <metal_stdlib>
using namespace metal;

// Metal rope: a different variant name than CUDA's (norm vs neox); only the file stem ties them.
kernel void kernel_rope_norm(
        device const float * x [[buffer(0)]],
        device       float * y [[buffer(1)]],
        uint tid [[thread_position_in_grid]])
{
    y[tid] = x[tid] * 2.0f;
}
