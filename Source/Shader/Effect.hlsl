#if defined(HOLO_TARGET_VULKAN)
#define HOLO_LOC(n) [[vk::location(n)]]
struct EffectConstantsData {
    float4 viewportAndPad;
    float4 effectModeAndStep;
    float4 colorAdjust;
    float4 maskBox;
    float4 maskRadii;
};
[[vk::push_constant]] EffectConstantsData uEffectConstants;
#define uViewportAndPad uEffectConstants.viewportAndPad
#define uEffectModeAndStep uEffectConstants.effectModeAndStep
#define uColorAdjust uEffectConstants.colorAdjust
#define uMaskBox uEffectConstants.maskBox
#define uMaskRadii uEffectConstants.maskRadii
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] Texture2D uTexture : register(t0);
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] SamplerState uSampler : register(s0);
#elif defined(HOLO_TARGET_OPENGL)
#define HOLO_LOC(n) [[vk::location(n)]]
cbuffer EffectRootConstants : register(b0) {
    float4 uViewportAndPad;
    float4 uEffectModeAndStep;
    float4 uColorAdjust;
    float4 uMaskBox;
    float4 uMaskRadii;
};
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] Texture2D uTexture : register(t0);
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] SamplerState uSampler : register(s0);
#else
#define HOLO_LOC(n)
cbuffer EffectRootConstants : register(b0) {
    float4 uViewportAndPad;
    float4 uEffectModeAndStep;
    float4 uColorAdjust;
    float4 uMaskBox;
    float4 uMaskRadii;
};
Texture2D uTexture : register(t0);
SamplerState uSampler : register(s0);
#endif

struct VsInput {
    HOLO_LOC(0) float2 position : POSITION;
    HOLO_LOC(1) float2 uv : TEXCOORD0;
};

struct PsInput {
    float4 position : SV_POSITION;
    HOLO_LOC(0) float2 screenPos : TEXCOORD0;
    HOLO_LOC(1) float2 uv : TEXCOORD1;
};

PsInput vsMain(VsInput input) {
    PsInput output;
    float2 normalized = (input.position / uViewportAndPad.xy) * 2.0 - 1.0;
#if defined(HOLO_TARGET_VULKAN)
    output.position = float4(normalized.x, normalized.y, 0.0, 1.0);
#else
    output.position = float4(normalized.x, -normalized.y, 0.0, 1.0);
#endif
    output.screenPos = input.position;
    output.uv = input.uv;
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

float4 sampleGaussian1D(float2 uv, float2 texelStep, float blurRadius) {
    int tapRadius = clamp(int(ceil(blurRadius * 1.5)), 1, 24);
    float sigma = max(blurRadius * 0.5, 0.5);
    float twoSigmaSq = 2.0 * sigma * sigma;

    float4 accum = uTexture.Sample(uSampler, uv);
    float weightSum = 1.0;

    [loop]
    for (int i = 1; i <= 24; i++) {
        if (i > tapRadius) {
            break;
        }
        float offset = float(i);
        float weight = exp(-(offset * offset) / twoSigmaSq);
        float2 delta = texelStep * offset;
        accum += (uTexture.Sample(uSampler, uv + delta) +
            uTexture.Sample(uSampler, uv - delta)) * weight;
        weightSum += 2.0 * weight;
    }

    return accum / weightSum;
}

float4 psMain(PsInput input) : SV_TARGET {
    int mode = int(uEffectModeAndStep.x + 0.5);
    if (mode == 0) {
        return sampleGaussian1D(input.uv, uEffectModeAndStep.yz, uEffectModeAndStep.w);
    }

    float4 samplePremul = uTexture.Sample(uSampler, input.uv);
    float brightness = uColorAdjust.x;
    float grayscale = uColorAdjust.y;
    float opacity = uColorAdjust.z;
    float applyMask = uColorAdjust.w;

    float3 rgb = samplePremul.rgb * brightness;
    if (grayscale > 0.0) {
        float luma = dot(rgb, float3(0.2126, 0.7152, 0.0722));
        rgb = lerp(rgb, float3(luma, luma, luma), grayscale);
    }

    float coverage = 1.0;
    if (applyMask > 0.5) {
        float2 localPoint = input.screenPos - uMaskBox.xy;
        float dist = roundedBoxSdf(localPoint, uMaskBox.zw, uMaskRadii);
        float aa = max(fwidth(dist), 0.65);
        coverage = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, dist);
    }

    float weight = opacity * coverage;
    return float4(rgb * weight, samplePremul.a * weight);
}
