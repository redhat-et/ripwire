#include <metal_stdlib>
using namespace metal;

float helperTone(float x) {
    return x / (1.0 + x);
}
