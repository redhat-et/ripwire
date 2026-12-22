// CONSTRUCT (review e1 G1): a specifier-shaped macro before a cv-qualifier. Masking `MM_ACC_TYPE` on line 5 as a specifier
// would leave `inline const scale = …`, an ERROR the first parse never had, and the call inside it would be lost.
#define MM_ACC_TYPE float
inline float mm_region_helper(float x) { return x; }
kernel void mm_region_kernel(device float* out [[buffer(0)]], uint gid [[thread_position_in_grid]]) {
    MM_ACC_TYPE acc = mm_region_helper(1.0f);
    MM_ACC_TYPE const scale = mm_region_helper(2.0f);
    out[gid] = acc * scale;
}
