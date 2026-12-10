#version 450

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vPrimaryColor;
layout(location = 2) in vec4 vSecondaryColor;
layout(location = 3) in vec4 vBorderColor;
layout(location = 4) in vec4 vRectGeometry;
layout(location = 5) flat in vec4 vCornerRadii;
layout(location = 6) flat in vec4 vParams;

layout(set = 0, binding = 0) uniform sampler2D uTexture;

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

vec4 evaluateFillColor(int mode, vec2 localPoint, vec2 halfSize, float angleRadians) {
    if (mode == 2) {
        vec2 dir = vec2(sin(angleRadians), -cos(angleRadians));
        float span = max(dot(abs(dir), halfSize), 0.0001);
        float factor = clamp(dot(localPoint, dir) / (2.0 * span) + 0.5, 0.0, 1.0);
        return mix(vPrimaryColor, vSecondaryColor, factor);
    }
    if (mode == 3) {
        vec2 safeHalf = max(halfSize, vec2(0.0001));
        float dist = length(localPoint / safeHalf);
        return mix(vPrimaryColor, vSecondaryColor, clamp(dist, 0.0, 1.0));
    }
    return vPrimaryColor;
}

float shadowFalloff(float signedDistance, float blurRadius) {
    float extent = max(blurRadius * 1.5, 1.0);
    float normalized = clamp(0.5 - signedDistance / (extent * 2.0), 0.0, 1.0);
    return normalized * normalized * (3.0 - 2.0 * normalized);
}

void main() {
    int mode = int(vParams.z + 0.5);
    if (mode == 0) {
        fragColor = vPrimaryColor * texture(uTexture, vUv);
        return;
    }

    vec2 localPoint = vRectGeometry.xy;
    vec2 halfSize = vRectGeometry.zw;
    float outerDistance = roundedBoxSdf(localPoint, halfSize, vCornerRadii);
    float aaWidth = max(fwidth(outerDistance), 0.65);

    if (mode == 4) {
        float alpha = shadowFalloff(outerDistance, vParams.y);
        fragColor = vec4(vPrimaryColor.rgb, vPrimaryColor.a * alpha);
        return;
    }

    if (mode == 5) {
        float outerMask = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, outerDistance);
        vec2 shadowOffset = vSecondaryColor.xy;
        float spread = vSecondaryColor.z;
        vec2 cavityHalfSize = max(halfSize - vec2(spread), vec2(0.0));
        vec4 cavityRadii = max(vCornerRadii - vec4(spread), vec4(0.0));
        float cavityDistance = roundedBoxSdf(localPoint - shadowOffset, cavityHalfSize, cavityRadii);
        float cavityOpen = 1.0 - shadowFalloff(cavityDistance, vParams.y);
        fragColor = vec4(vPrimaryColor.rgb, vPrimaryColor.a * outerMask * cavityOpen);
        return;
    }

    float outerCoverage = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, outerDistance);
    vec4 fillColor = evaluateFillColor(mode, localPoint, halfSize, vParams.w);
    float borderWidth = vParams.x;

    if (borderWidth <= 0.0 || vBorderColor.a <= 0.0) {
        fragColor = vec4(fillColor.rgb, fillColor.a * outerCoverage);
        return;
    }

    vec2 innerHalfSize = max(halfSize - vec2(borderWidth), vec2(0.0));
    vec4 innerRadii = max(vCornerRadii - vec4(borderWidth), vec4(0.0));
    float innerCoverage = 0.0;
    if (innerHalfSize.x > 0.0 && innerHalfSize.y > 0.0) {
        float innerDistance = roundedBoxSdf(localPoint, innerHalfSize, innerRadii);
        innerCoverage = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, innerDistance);
    }

    float borderWeight = clamp(outerCoverage - innerCoverage, 0.0, 1.0);
    vec3 fillPremul = fillColor.rgb * (fillColor.a * innerCoverage);
    vec3 borderPremul = vBorderColor.rgb * (vBorderColor.a * borderWeight);
    float combinedAlpha = fillColor.a * innerCoverage + vBorderColor.a * borderWeight;

    if (combinedAlpha <= 0.0001) {
        fragColor = vec4(0.0);
        return;
    }

    fragColor = vec4((fillPremul + borderPremul) / combinedAlpha, combinedAlpha);
}
