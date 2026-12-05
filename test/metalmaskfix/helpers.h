// CONSTRUCT: a header of Metal helper functions with NO Metal include and NO attribute — only the address-space
// qualifiers say what it is (the shape of a kernels/dequantize.h).
#pragma once


void mm_helper_unpack(device const char * packed, thread float * out, const constant int & count) {
    device const float * values = (device const float *) packed;
    for (int i = 0; i < count; ++i) {
        out[i] = mm_scale(values[i], 0.5f);
    }
}

float mm_helper_fold(thread const float * values, int count) {
    float total = 0.0f;
    for (int i = 0; i < count; ++i) {
        total = mm_bias(total + values[i]);
    }
    return total;
}
