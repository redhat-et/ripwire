// CONSTRUCT: an explicit instantiation carrying attributes between `template` and the declaration —
// both spellings in the wild: `[[host_name("…")]] kernel <typedef> name<T>;` and
// `[[host_name("…")]] [[kernel]] decltype(name<T>) name<T>;`.
#include "common.h"

template<typename T>
kernel void mm_inst_typed(
        device const T * src,
        device       T * dst,
        uint gid [[thread_position_in_grid]]) {
    dst[gid] = T(mm_scale(float(src[gid]), 2.0f));
}

typedef decltype(mm_inst_typed<float>) mm_inst_typed_t;

template [[host_name("mm_inst_typed_f32")]] kernel mm_inst_typed_t mm_inst_typed<float>;
template [[host_name("mm_inst_typed_f16")]] kernel mm_inst_typed_t mm_inst_typed<half>;

template <typename T>
[[kernel]] void mm_inst_attr(
        device T * out [[buffer(0)]],
        uint index [[thread_position_in_grid]]) {
    out[index] = T(mm_bias(float(index)));
}

template [[host_name("mm_inst_attr_f32")]] [[kernel]] decltype(mm_inst_attr<float>) mm_inst_attr<float>;
template [[host_name("mm_inst_attr_i32")]] [[kernel]] decltype(mm_inst_attr<int>) mm_inst_attr<int>;
