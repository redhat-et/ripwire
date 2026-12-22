// CONSTRUCT: the stage qualifiers `kernel` / `vertex` / `fragment` in front of a return type.
#include "common.h"

struct StageOut {
    float4 position [[position]];
    float  shade;
};

kernel void mm_stage_kernel(uint gid [[thread_position_in_grid]]) {
    float kernel_value = mm_scale(float(gid), 2.0f);
    kernel_value = mm_bias(kernel_value);
}

vertex StageOut mm_stage_vertex(uint vid [[vertex_id]]) {
    StageOut vertex_out;
    vertex_out.position = float4(mm_scale(float(vid), 0.5f));
    vertex_out.shade    = mm_bias(0.0f);
    return vertex_out;
}

fragment float4 mm_stage_fragment(StageOut in [[stage_in]]) {
    float fragment = mm_scale(in.shade, 0.25f);
    return float4(fragment);
}
