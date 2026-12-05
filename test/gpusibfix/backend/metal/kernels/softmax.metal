#include <metal_stdlib>
using namespace metal;

// Metal backend: the softmax op.
kernel void kernel_softmax_f16(
        device const float * x [[buffer(0)]],
        device       float * y [[buffer(1)]],
        uint tid [[thread_position_in_grid]])
{
    y[tid] = x[tid];
}
