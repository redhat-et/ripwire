#include <metal_stdlib>
using namespace metal;

kernel void tintKernel(device float *buf [[buffer(0)]], uint id [[thread_position_in_grid]]) {
    buf[id] *= 0.5;
}

kernel void shadeKernel(device float *buf [[buffer(0)]], uint id [[thread_position_in_grid]]) {
    buf[id] += 0.25;
}

kernel void swiftDictKernel(device float *buf [[buffer(0)]], uint id [[thread_position_in_grid]]) {
    buf[id] = buf[id] * buf[id];
}

kernel void swiftDefaultKernel(device float *buf [[buffer(0)]], uint id [[thread_position_in_grid]]) {
    buf[id] = -buf[id];
}
