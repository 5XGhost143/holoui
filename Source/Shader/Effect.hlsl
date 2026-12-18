#if defined(HOLO_TARGET_VULKAN)
#define HOLO_LOC(n) [[vk::location(n)]]
struct EffectConstantsData {
    float4 viewportAndPad;
    float4 effectModeAndStep;
    float4 colorAdjust;
    float4 maskBox;
    float4 maskRadii;
    float4 filterAdjust;
    float4 effectExtra;
};
[[vk::push_constant]] EffectConstantsData uEffectConstants;
#define uViewportAndPad uEffectConstants.viewportAndPad
#define uEffectModeAndStep uEffectConstants.effectModeAndStep
#define uColorAdjust uEffectConstants.colorAdjust
#define uMaskBox uEffectConstants.maskBox
#define uMaskRadii uEffectConstants.maskRadii
#define uFilterAdjust uEffectConstants.filterAdjust
#define uEffectExtra uEffectConstants.effectExtra
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] Texture2D uTexture : register(t0);
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] SamplerState uSampler : register(s0);
[[vk::binding(0, 1)]] [[vk::combinedImageSampler]] Texture2D uBackdropTexture : register(t1);
[[vk::binding(0, 1)]] [[vk::combinedImageSampler]] SamplerState uBackdropSampler : register(s1);
#elif defined(HOLO_TARGET_OPENGL)
#define HOLO_LOC(n) [[vk::location(n)]]
cbuffer EffectRootConstants : register(b0) {
    float4 uViewportAndPad;
    float4 uEffectModeAndStep;
    float4 uColorAdjust;
    float4 uMaskBox;
    float4 uMaskRadii;
    float4 uFilterAdjust;
    float4 uEffectExtra;
};
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] Texture2D uTexture : register(t0);
[[vk::binding(0, 0)]] [[vk::combinedImageSampler]] SamplerState uSampler : register(s0);
[[vk::binding(1, 0)]] [[vk::combinedImageSampler]] Texture2D uBackdropTexture : register(t1);
[[vk::binding(1, 0)]] [[vk::combinedImageSampler]] SamplerState uBackdropSampler : register(s1);
#else
#define HOLO_LOC(n)
cbuffer EffectRootConstants : register(b0) {
    float4 uViewportAndPad;
    float4 uEffectModeAndStep;
    float4 uColorAdjust;
    float4 uMaskBox;
    float4 uMaskRadii;
    float4 uFilterAdjust;
    float4 uEffectExtra;
};
Texture2D uTexture : register(t0);
SamplerState uSampler : register(s0);
Texture2D uBackdropTexture : register(t1);
SamplerState uBackdropSampler : register(s1);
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

float roundedBoxSdf(float2 localPoint, float2 halfSize, float4 radii, float clipShapeMode) {
    if (clipShapeMode > 0.5 && clipShapeMode < 1.5) {
        return length(localPoint) - min(halfSize.x, halfSize.y);
    }
    if (clipShapeMode >= 1.5 && clipShapeMode < 2.5) {
        float2 safeH = max(halfSize, float2(0.0001, 0.0001));
        return (length(localPoint / safeH) - 1.0) * min(safeH.x, safeH.y);
    }
    float2 activeHalf = halfSize;
    float4 activeRadii = radii;
    if (clipShapeMode >= 2.5) {
        float2 insetMargin = clamp(halfSize * 0.12, float2(2.0, 2.0), float2(12.0, 12.0));
        activeHalf = max(halfSize - insetMargin, float2(0.0001, 0.0001));
        activeRadii = max(radii - min(insetMargin.x, insetMargin.y) * 0.5, 0.0);
    }
    float radius = min(selectCornerRadius(localPoint, activeRadii), min(activeHalf.x, activeHalf.y));
    float2 q = abs(localPoint) - activeHalf + radius;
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

float3 applyHueRotate(float3 color, float radiansAngle) {
    float c = cos(radiansAngle);
    float s = sin(radiansAngle);
    float3 weights = float3(0.213, 0.715, 0.072);
    float3 row0 = float3(
        weights.x + c * (1.0 - weights.x) - s * weights.x,
        weights.y - c * weights.y - s * weights.y,
        weights.z - c * weights.z + s * (1.0 - weights.z));
    float3 row1 = float3(
        weights.x - c * weights.x + s * 0.143,
        weights.y + c * (1.0 - weights.y) + s * 0.140,
        weights.z - c * weights.z - s * 0.283);
    float3 row2 = float3(
        weights.x - c * weights.x - s * (1.0 - weights.x),
        weights.y - c * weights.y + s * weights.y,
        weights.z + c * (1.0 - weights.z) + s * weights.z);
    return float3(dot(color, row0), dot(color, row1), dot(color, row2));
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

    float saturateFactor = uFilterAdjust.x;
    float contrastFactor = uFilterAdjust.y;
    float hueRadians = uFilterAdjust.z;
    float sepiaAmount = uFilterAdjust.w;

    float invertAmount = uEffectExtra.x;
    float maskFadeTop = uEffectExtra.y;
    float maskFadeBottom = uEffectExtra.z;
    float clipShapeMode = uEffectExtra.w;

    float alphaSafe = max(samplePremul.a, 0.0001);
    float3 rgb = (samplePremul.rgb / alphaSafe) * brightness;

    if (abs(contrastFactor - 1.0) > 0.001) {
        rgb = (rgb - 0.5) * contrastFactor + 0.5;
    }
    if (abs(saturateFactor - 1.0) > 0.001) {
        float lumaSat = dot(rgb, float3(0.2126, 0.7152, 0.0722));
        rgb = lerp(float3(lumaSat, lumaSat, lumaSat), rgb, saturateFactor);
    }
    if (abs(hueRadians) > 0.001) {
        rgb = applyHueRotate(rgb, hueRadians);
    }
    if (sepiaAmount > 0.001) {
        float3 sepiaRgb = float3(
            dot(rgb, float3(0.393, 0.769, 0.189)),
            dot(rgb, float3(0.349, 0.686, 0.168)),
            dot(rgb, float3(0.272, 0.534, 0.131)));
        rgb = lerp(rgb, sepiaRgb, sepiaAmount);
    }
    if (grayscale > 0.0) {
        float luma = dot(rgb, float3(0.2126, 0.7152, 0.0722));
        rgb = lerp(rgb, float3(luma, luma, luma), grayscale);
    }
    if (invertAmount > 0.001) {
        rgb = lerp(rgb, 1.0 - saturate(rgb), invertAmount);
    }

    float3 srcUnpremul = saturate(rgb);
    rgb = srcUnpremul * samplePremul.a;

    float coverage = 1.0;
    if (applyMask > 0.5 || clipShapeMode > 0.5) {
        float2 localPoint = input.screenPos - uMaskBox.xy;
        float dist = roundedBoxSdf(localPoint, uMaskBox.zw, uMaskRadii, clipShapeMode);
        float aa = max(fwidth(dist), 0.65);
        coverage = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, dist);
    }

    if (maskFadeTop > 0.5) {
        float topY = uMaskBox.y - uMaskBox.w;
        coverage *= saturate((input.screenPos.y - topY) / maskFadeTop);
    }
    if (maskFadeBottom > 0.5) {
        float bottomY = uMaskBox.y + uMaskBox.w;
        coverage *= saturate((bottomY - input.screenPos.y) / maskFadeBottom);
    }

    float weight = opacity * coverage;
    int blendModeVal = int(uViewportAndPad.z + 0.5);
    if (blendModeVal > 0) {
        float2 invVp = 1.0 / max(uViewportAndPad.xy, float2(1.0, 1.0));
        float uvY = input.screenPos.y * invVp.y;
        if (uViewportAndPad.w > 0.5) {
            uvY = 1.0 - uvY;
        }
        float2 backdropUv = float2(input.screenPos.x * invVp.x, uvY);
        float4 dstPremul = uBackdropTexture.Sample(uBackdropSampler, backdropUv);
        float dstAlpha = dstPremul.a;
        float3 dstUnpremul = dstAlpha > 0.0001 ? saturate(dstPremul.rgb / dstAlpha) : float3(0.0, 0.0, 0.0);
        float3 blended = srcUnpremul;
        if (blendModeVal == 1) {
            blended = srcUnpremul * dstUnpremul;
        } else if (blendModeVal == 2) {
            blended = srcUnpremul + dstUnpremul - srcUnpremul * dstUnpremul;
        } else if (blendModeVal == 3) {
            blended = float3(
                dstUnpremul.r <= 0.5
                    ? (2.0 * srcUnpremul.r * dstUnpremul.r)
                    : (1.0 - 2.0 * (1.0 - srcUnpremul.r) * (1.0 - dstUnpremul.r)),
                dstUnpremul.g <= 0.5
                    ? (2.0 * srcUnpremul.g * dstUnpremul.g)
                    : (1.0 - 2.0 * (1.0 - srcUnpremul.g) * (1.0 - dstUnpremul.g)),
                dstUnpremul.b <= 0.5
                    ? (2.0 * srcUnpremul.b * dstUnpremul.b)
                    : (1.0 - 2.0 * (1.0 - srcUnpremul.b) * (1.0 - dstUnpremul.b)));
        }
        float srcAlpha = samplePremul.a * weight;
        float3 outPremul = dstPremul.rgb * (1.0 - srcAlpha) +
            srcUnpremul * (srcAlpha * (1.0 - dstAlpha)) +
            blended * (srcAlpha * dstAlpha);
        float outAlpha = srcAlpha + dstAlpha * (1.0 - srcAlpha);
        return float4(outPremul, outAlpha);
    }

    return float4(rgb * weight, samplePremul.a * weight);
}
