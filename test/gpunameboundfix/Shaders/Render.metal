#include <metal_stdlib>
using namespace metal;

struct VertexOut {
    float4 position [[position]];
};

vertex VertexOut sceneVertex(uint vid [[vertex_id]]) {
    VertexOut out;
    out.position = float4(0.0, 0.0, 0.0, 1.0);
    return out;
}

fragment float4 sceneFragment(VertexOut in [[stage_in]]) {
    return float4(1.0);
}
