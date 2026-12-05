// CONSTRUCT: a macro standing where a declaration's specifiers start (`MM_FUNC float f(`), and an address space
// trailing a constructor's parameter list (`) threadgroup : held(x)`).
#include "common.h"

#define MM_FUNC  inline __attribute__((__always_inline__))
#define MM_CONST static constant constexpr const

MM_CONST int mm_spec_width = 4;

MM_FUNC float mm_spec_apply(float value) {
    return mm_scale(value, float(mm_spec_width));
}

struct SpecBox {
    float held;

    constexpr SpecBox(float x) threadgroup : held(x) {}

    MM_FUNC float mm_spec_get() const thread {
        return mm_bias(held);
    }
};

MM_FUNC float mm_spec_fold(thread SpecBox & box, device const float * values) {
    return mm_spec_apply(values[0]) + box.mm_spec_get();
}
