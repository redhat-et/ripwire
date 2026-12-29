#include <metal_stdlib>
using namespace metal;

float helperTone(float x);

kernel void blurKernel(device float *buf [[buffer(0)]], uint id [[thread_position_in_grid]]) {
    buf[id] = helperTone(buf[id]);
}

kernel void unusedKernel(device float *buf [[buffer(0)]], uint id [[thread_position_in_grid]]) {
    buf[id] = 0.0;
}
