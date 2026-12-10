#version 330 core

layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aPrimaryColor;
layout(location = 3) in vec4 aSecondaryColor;
layout(location = 4) in vec4 aBorderColor;
layout(location = 5) in vec4 aRectGeometry;
layout(location = 6) in vec4 aCornerRadii;
layout(location = 7) in vec4 aParams;

uniform vec2 uViewportSize;

out vec2 vUv;
out vec4 vPrimaryColor;
out vec4 vSecondaryColor;
out vec4 vBorderColor;
out vec4 vRectGeometry;
flat out vec4 vCornerRadii;
flat out vec4 vParams;

void main() {
    vec2 normalized = (aPosition / uViewportSize) * 2.0 - 1.0;
    gl_Position = vec4(normalized.x, -normalized.y, 0.0, 1.0);
    vUv = aUv;
    vPrimaryColor = aPrimaryColor;
    vSecondaryColor = aSecondaryColor;
    vBorderColor = aBorderColor;
    vRectGeometry = aRectGeometry;
    vCornerRadii = aCornerRadii;
    vParams = aParams;
}
