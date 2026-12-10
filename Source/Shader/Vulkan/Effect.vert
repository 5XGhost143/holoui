#version 450

layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aUv;

layout(push_constant) uniform EffectPushConstants {
    vec4 viewportAndPad;
    vec4 modeAndStep;
    vec4 colorAdjust;
    vec4 maskBox;
    vec4 maskRadii;
} pc;

layout(location = 0) out vec2 vScreenPos;
layout(location = 1) out vec2 vUv;

void main() {
    vec2 normalized = (aPosition / pc.viewportAndPad.xy) * 2.0 - 1.0;
    gl_Position = vec4(normalized.x, normalized.y, 0.0, 1.0);
    vScreenPos = aPosition;
    vUv = aUv;
}
