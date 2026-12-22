// A Metal shader entry point: the host looks it up by name (pick_blur in host/dispatch.cpp), never calls it.
#include <metal_stdlib>
using namespace metal;

kernel void blur_main( device float* x [[buffer(0)]], uint i [[thread_position_in_grid]] )
{
    x[i] = x[i] * 0.5f;
}
