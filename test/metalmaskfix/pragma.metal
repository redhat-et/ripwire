// CONSTRUCT: `#pragma METAL …` and a pragma macro standing directly in front of a `for`.
#include "common.h"

#pragma METAL internals : enable
#pragma METAL fp contract(off)

kernel void mm_pragma_kernel(
        device float * data,
        constant mm_args & args,
        uint gid [[thread_position_in_grid]]) {
    float total = 0.0f;
    MM_UNROLL
    for (short i = 0; i < 4; i++) {
        total += mm_scale(data[gid + i], args.scale);
    }
    MM_UNROLL for (short j = 0; j < 4; j++) {
        total = mm_bias(total);
    }
    data[gid] = total;
}
