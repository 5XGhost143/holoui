#if defined(HOLO_TARGET_VULKAN)
#define HOLO_LOC(n) [[vk::location(n)]]
struct UiConstantsData {
    float2 viewportSize;
};
[[vk::push_constant]] UiConstantsData uConstants;
#define uViewportSize uConstants.viewportSize
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] Texture2D uTexture : register(t0);
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] SamplerState uSampler : register(s0);
#elif defined(HOLO_TARGET_OPENGL)
#define HOLO_LOC(n) [[vk::location(n)]]
cbuffer UiRootConstants : register(b0) {
    float2 uViewportSize;
};
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] Texture2D uTexture : register(t0);
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] SamplerState uSampler : register(s0);
#else
#define HOLO_LOC(n)
cbuffer UiRootConstants : register(b0) {
    float2 uViewportSize;
};
Texture2D uTexture : register(t0);
SamplerState uSampler : register(s0);
#endif

struct VsInput {
    HOLO_LOC(0) float2 position : POSITION;
    HOLO_LOC(1) float2 uv : TEXCOORD0;
    HOLO_LOC(2) float4 primaryColor : COLOR0;
    HOLO_LOC(3) float4 secondaryColor : COLOR1;
    HOLO_LOC(4) float4 borderColor : COLOR2;
    HOLO_LOC(5) float4 rectGeometry : TEXCOORD1;
    HOLO_LOC(6) float4 cornerRadii : TEXCOORD2;
    HOLO_LOC(7) float4 params : TEXCOORD3;
};

struct PsInput {
    float4 position : SV_POSITION;
    HOLO_LOC(0) float2 uv : TEXCOORD0;
    HOLO_LOC(1) float4 primaryColor : COLOR0;
    HOLO_LOC(2) float4 secondaryColor : COLOR1;
    HOLO_LOC(3) float4 borderColor : COLOR2;
    HOLO_LOC(4) float4 rectGeometry : TEXCOORD1;
    HOLO_LOC(5) nointerpolation float4 cornerRadii : TEXCOORD2;
    HOLO_LOC(6) nointerpolation float4 params : TEXCOORD3;
};

PsInput vsMain(VsInput input) {
    PsInput output;
    float2 normalized = (input.position / uViewportSize) * 2.0 - 1.0;
#if defined(HOLO_TARGET_VULKAN)
    output.position = float4(normalized.x, normalized.y, 0.0, 1.0);
#else
    output.position = float4(normalized.x, -normalized.y, 0.0, 1.0);
#endif
    output.uv = input.uv;
    output.primaryColor = input.primaryColor;
    output.secondaryColor = input.secondaryColor;
    output.borderColor = input.borderColor;
    output.rectGeometry = input.rectGeometry;
    output.cornerRadii = input.cornerRadii;
    output.params = input.params;
    return output;
}

float selectCornerRadius(float2 localPoint, float4 radii) {
    if (localPoint.x < 0.0) {
        return localPoint.y < 0.0 ? radii.x : radii.w;
    }
    return localPoint.y < 0.0 ? radii.y : radii.z;
}

float roundedBoxSdf(float2 localPoint, float2 halfSize, float4 radii) {
    float radius = min(selectCornerRadius(localPoint, radii), min(halfSize.x, halfSize.y));
    float2 q = abs(localPoint) - halfSize + radius;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
}

float4 evaluateFillColor(
    int mode,
    float2 localPoint,
    float2 halfSize,
    float angleRadians,
    float4 primaryColor,
    float4 secondaryColor) {
    if (mode == 2) {
        float2 dir = float2(sin(angleRadians), -cos(angleRadians));
        float span = max(dot(abs(dir), halfSize), 0.0001);
        float factor = saturate(dot(localPoint, dir) / (2.0 * span) + 0.5);
        return lerp(primaryColor, secondaryColor, factor);
    }
    if (mode == 3) {
        float2 safeHalf = max(halfSize, float2(0.0001, 0.0001));
        float dist = length(localPoint / safeHalf);
        return lerp(primaryColor, secondaryColor, saturate(dist));
    }
    return primaryColor;
}

float shadowFalloff(float signedDistance, float blurRadius) {
    float extent = max(blurRadius * 1.5, 1.0);
    float normalized = saturate(0.5 - signedDistance / (extent * 2.0));
    return normalized * normalized * (3.0 - 2.0 * normalized);
}

float4 psMain(PsInput input) : SV_TARGET {
    int mode = int(input.params.z + 0.5);
    if (mode == 0) {
        return input.primaryColor * uTexture.Sample(uSampler, input.uv);
    }

    float2 localPoint = input.rectGeometry.xy;
    float2 halfSize = input.rectGeometry.zw;
    float outerDistance = roundedBoxSdf(localPoint, halfSize, input.cornerRadii);
    float aaWidth = max(fwidth(outerDistance), 0.65);

    if (mode == 4) {
        float alpha = shadowFalloff(outerDistance, input.params.y);
        return float4(input.primaryColor.rgb, input.primaryColor.a * alpha);
    }

    if (mode == 5) {
        float outerMask = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, outerDistance);
        float2 shadowOffset = input.secondaryColor.xy;
        float spread = input.secondaryColor.z;
        float2 cavityHalfSize = max(halfSize - spread, 0.0);
        float4 cavityRadii = max(input.cornerRadii - spread, 0.0);
        float cavityDistance = roundedBoxSdf(
            localPoint - shadowOffset,
            cavityHalfSize,
            cavityRadii);
        float cavityOpen = 1.0 - shadowFalloff(cavityDistance, input.params.y);
        return float4(
            input.primaryColor.rgb,
            input.primaryColor.a * outerMask * cavityOpen);
    }

    float outerCoverage = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, outerDistance);
    float4 fillColor = evaluateFillColor(
        mode,
        localPoint,
        halfSize,
        input.params.w,
        input.primaryColor,
        input.secondaryColor);
    float borderWidth = input.params.x;

    if (borderWidth <= 0.0 || input.borderColor.a <= 0.0) {
        return float4(fillColor.rgb, fillColor.a * outerCoverage);
    }

    float2 innerHalfSize = max(halfSize - borderWidth, 0.0);
    float4 innerRadii = max(input.cornerRadii - borderWidth, 0.0);
    float innerCoverage = 0.0;
    if (innerHalfSize.x > 0.0 && innerHalfSize.y > 0.0) {
        float innerDistance = roundedBoxSdf(localPoint, innerHalfSize, innerRadii);
        innerCoverage = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, innerDistance);
    }

    float borderWeight = saturate(outerCoverage - innerCoverage);
    float3 fillPremul = fillColor.rgb * (fillColor.a * innerCoverage);
    float3 borderPremul = input.borderColor.rgb * (input.borderColor.a * borderWeight);
    float combinedAlpha = fillColor.a * innerCoverage + input.borderColor.a * borderWeight;

    if (combinedAlpha <= 0.0001) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }

    return float4((fillPremul + borderPremul) / combinedAlpha, combinedAlpha);
}
