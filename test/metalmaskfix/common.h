// Shared by every construct file: the helpers each kernel calls. A reference to one of these from inside a
// kernel is what the mask recovers — it sat inside an ERROR region before.
#pragma once
#include <metal_stdlib>
using namespace metal;

#define MM_UNROLL _Pragma("clang loop unroll(full)")
#define MM_FOR_UNROLL(x) _Pragma("clang loop unroll(full)") for (x)

struct mm_args {
    int   count;
    float scale;
};

static inline float mm_scale(float value, float scale) {
    return value * scale;
}

static inline float mm_bias(float value) {
    return value + 1.0f;
}
