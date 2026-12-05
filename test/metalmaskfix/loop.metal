// CONSTRUCT: a macro that IS a `for` — `MM_FOR_UNROLL (init; cond; step) { … }`.
#include "common.h"

int mm_loop_bound(int count) {
    return count < 8 ? count : 8;
}

kernel void mm_loop_kernel(
        device float * data,
        constant mm_args & args,
        uint gid [[thread_position_in_grid]]) {
    float total = 0.0f;
    MM_FOR_UNROLL (short i = 0; i < mm_loop_bound(args.count); ++i) {
        MM_FOR_UNROLL (short j = 0; j < 2; ++j) {
            total += mm_scale(data[gid + i + j], args.scale);
        }
    }
    data[gid] = mm_bias(total);
}
