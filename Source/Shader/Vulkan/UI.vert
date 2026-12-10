#version 450

layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aPrimaryColor;
layout(location = 3) in vec4 aSecondaryColor;
layout(location = 4) in vec4 aBorderColor;
layout(location = 5) in vec4 aRectGeometry;
layout(location = 6) in vec4 aCornerRadii;
layout(location = 7) in vec4 aParams;

layout(push_constant) uniform PushConstants {
    vec2 viewportSize;
} pc;

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vPrimaryColor;
layout(location = 2) out vec4 vSecondaryColor;
layout(location = 3) out vec4 vBorderColor;
layout(location = 4) out vec4 vRectGeometry;
layout(location = 5) flat out vec4 vCornerRadii;
layout(location = 6) flat out vec4 vParams;

void main() {
    vec2 normalized = (aPosition / pc.viewportSize) * 2.0 - 1.0;
    gl_Position = vec4(normalized.x, normalized.y, 0.0, 1.0);
    vUv = aUv;
    vPrimaryColor = aPrimaryColor;
    vSecondaryColor = aSecondaryColor;
    vBorderColor = aBorderColor;
    vRectGeometry = aRectGeometry;
    vCornerRadii = aCornerRadii;
    vParams = aParams;
}
