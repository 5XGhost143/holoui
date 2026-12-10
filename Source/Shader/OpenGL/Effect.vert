#version 330 core

layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aUv;

uniform vec2 uViewportSize;

out vec2 vScreenPos;
out vec2 vUv;

void main() {
    vec2 normalized = (aPosition / uViewportSize) * 2.0 - 1.0;
    gl_Position = vec4(normalized.x, -normalized.y, 0.0, 1.0);
    vScreenPos = aPosition;
    vUv = aUv;
}
