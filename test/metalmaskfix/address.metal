// CONSTRUCT: the address-space qualifiers `device` / `constant` / `threadgroup` / `thread` on parameters, on
// locals, inside casts, and trailing a member function's parameter list.
#include "common.h"

struct AddressPair {
    float lo;
    float hi;

    float mm_address_span(float extra) thread {
        return mm_scale(hi - lo, extra);
    }
};

float mm_address_sum(thread float * values, const constant int & count) {
    float total = 0.0f;
    for (int i = 0; i < count; ++i) {
        total += mm_bias(values[i]);
    }
    return total;
}

kernel void mm_address_kernel(
        constant mm_args     & args,
        device const  char   * src,
        device        char   * dst,
        threadgroup  float   * shared [[threadgroup(0)]],
        uint3 gid [[thread_position_in_grid]]) {
    device const float * psrc = (device const float *) (src + gid.x);
    device       float * pdst = (device       float *) (dst + gid.x);
    thread AddressPair pair;
    pair.lo = psrc[0];
    pair.hi = mm_scale(psrc[1], args.scale);
    shared[0] = pair.mm_address_span(args.scale);
    pdst[0] = mm_bias(shared[0]);
}
