#version 450

layout(location = 0) in vec2 vScreenPos;
layout(location = 1) in vec2 vUv;

layout(set = 0, binding = 0) uniform sampler2D uTexture;

layout(push_constant) uniform EffectPushConstants {
    vec4 viewportAndPad;
    vec4 modeAndStep;
    vec4 colorAdjust;
    vec4 maskBox;
    vec4 maskRadii;
} pc;

layout(location = 0) out vec4 fragColor;

float selectCornerRadius(vec2 localPoint, vec4 radii) {
    if (localPoint.x < 0.0) {
        return localPoint.y < 0.0 ? radii.x : radii.w;
    }
    return localPoint.y < 0.0 ? radii.y : radii.z;
}

float roundedBoxSdf(vec2 localPoint, vec2 halfSize, vec4 radii) {
    float radius = min(selectCornerRadius(localPoint, radii), min(halfSize.x, halfSize.y));
    vec2 q = abs(localPoint) - halfSize + vec2(radius);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
}

vec4 sampleGaussian1D(vec2 uv, vec2 texelStep, float blurRadius) {
    int tapRadius = clamp(int(ceil(blurRadius * 1.5)), 1, 24);
    float sigma = max(blurRadius * 0.5, 0.5);
    float twoSigmaSq = 2.0 * sigma * sigma;

    vec4 accum = texture(uTexture, uv);
    float weightSum = 1.0;

    for (int i = 1; i <= 24; i++) {
        if (i > tapRadius) {
            break;
        }
        float offset = float(i);
        float weight = exp(-(offset * offset) / twoSigmaSq);
        vec2 delta = texelStep * offset;
        accum += (texture(uTexture, uv + delta) + texture(uTexture, uv - delta)) * weight;
        weightSum += 2.0 * weight;
    }

    return accum / weightSum;
}

void main() {
    int mode = int(pc.modeAndStep.x + 0.5);
    if (mode == 0) {
        fragColor = sampleGaussian1D(vUv, pc.modeAndStep.yz, pc.modeAndStep.w);
        return;
    }

    vec4 samplePremul = texture(uTexture, vUv);
    float brightness = pc.colorAdjust.x;
    float grayscale = pc.colorAdjust.y;
    float opacity = pc.colorAdjust.z;
    float applyMask = pc.colorAdjust.w;

    vec3 rgb = samplePremul.rgb * brightness;
    if (grayscale > 0.0) {
        float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
        rgb = mix(rgb, vec3(luma), grayscale);
    }

    float coverage = 1.0;
    if (applyMask > 0.5) {
        vec2 localPoint = vScreenPos - pc.maskBox.xy;
        float dist = roundedBoxSdf(localPoint, pc.maskBox.zw, pc.maskRadii);
        float aa = max(fwidth(dist), 0.65);
        coverage = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, dist);
    }

    float weight = opacity * coverage;
    fragColor = vec4(rgb * weight, samplePremul.a * weight);
}
