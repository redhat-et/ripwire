// CONSTRUCT: a Metal helper header that carries Metal-only evidence (`using namespace metal`): masked like a .metal file.
#pragma once
using namespace metal;

float mm_marked_fold(thread const float * values, device const int & count) {
    float total = 0.0f;
    for (int i = 0; i < count; ++i) {
        total = mm_bias(total + values[i]);
    }
    return total;
}
