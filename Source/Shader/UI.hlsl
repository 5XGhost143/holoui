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
    HOLO_LOC(8) float4 extraParams : TEXCOORD4;
    HOLO_LOC(9) float4 midColor : COLOR3;
    HOLO_LOC(10) float4 gradientStops : TEXCOORD5;
    HOLO_LOC(11) float4 borderSides : TEXCOORD6;
    HOLO_LOC(12) float4 stop3Color : COLOR4;
    HOLO_LOC(13) float4 stop4Color : COLOR5;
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
    HOLO_LOC(7) nointerpolation float4 extraParams : TEXCOORD4;
    HOLO_LOC(8) float4 midColor : COLOR3;
    HOLO_LOC(9) nointerpolation float4 gradientStops : TEXCOORD5;
    HOLO_LOC(10) nointerpolation float4 borderSides : TEXCOORD6;
    HOLO_LOC(11) float4 stop3Color : COLOR4;
    HOLO_LOC(12) float4 stop4Color : COLOR5;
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
    output.extraParams = input.extraParams;
    output.midColor = input.midColor;
    output.gradientStops = input.gradientStops;
    output.borderSides = input.borderSides;
    output.stop3Color = input.stop3Color;
    output.stop4Color = input.stop4Color;
    return output;
}

float selectCornerRadius(float2 localPoint, float4 radii) {
    if (localPoint.x < 0.0) {
        return localPoint.y < 0.0 ? radii.x : radii.w;
    }
    return localPoint.y < 0.0 ? radii.y : radii.z;
}

float roundedBoxSdf(
    float2 localPoint,
    float2 halfSize,
    float4 radii,
    float squircleFactor,
    float clipShapeMode) {
    if (clipShapeMode > 0.5 && clipShapeMode < 1.5) {
        float r = min(halfSize.x, halfSize.y);
        return length(localPoint) - r;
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
    if (squircleFactor > 0.5 && radius > 0.5) {
        float2 cornerQ = max(q, 0.0);
        float p4 = pow(cornerQ.x, 4.0) + pow(cornerQ.y, 4.0);
        float superDist = p4 > 0.0 ? pow(p4, 0.25) : 0.0;
        return min(max(q.x, q.y), 0.0) + superDist - radius;
    }
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
}

float applyGradientRepeat(float factor, float repeatPeriod) {
    if (repeatPeriod > 0.01 && repeatPeriod < 0.995) {
        return frac(factor / repeatPeriod);
    }
    return saturate(factor);
}

float4 sampleGradientColor(
    float factor,
    float4 c0,
    float4 c1,
    float4 c2,
    float4 c3,
    float4 c4,
    float4 stops) {
    float4 result = lerp(c0, c4, factor);
    if (stops.x >= 0.0) {
        float s1 = clamp(stops.x, 0.01, 0.98);
        if (stops.y < 0.0) {
            result = (factor <= s1)
                ? lerp(c0, c1, factor / s1)
                : lerp(c1, c4, (factor - s1) / (1.0 - s1));
        } else {
            float s2 = clamp(stops.y, s1 + 0.002, 0.985);
            if (stops.z < 0.0) {
                if (factor <= s1) {
                    result = lerp(c0, c1, factor / s1);
                } else if (factor <= s2) {
                    result = lerp(c1, c2, (factor - s1) / (s2 - s1));
                } else {
                    result = lerp(c2, c4, (factor - s2) / (1.0 - s2));
                }
            } else {
                float s3 = clamp(stops.z, s2 + 0.002, 0.99);
                if (factor <= s1) {
                    result = lerp(c0, c1, factor / s1);
                } else if (factor <= s2) {
                    result = lerp(c1, c2, (factor - s1) / (s2 - s1));
                } else if (factor <= s3) {
                    result = lerp(c2, c3, (factor - s2) / (s3 - s2));
                } else {
                    result = lerp(c3, c4, (factor - s3) / (1.0 - s3));
                }
            }
        }
    }
    return result;
}

float4 evaluateFillColor(
    int mode,
    float2 localPoint,
    float2 halfSize,
    float angleRadians,
    float repeatPeriod,
    float4 c0,
    float4 c1,
    float4 c2,
    float4 c3,
    float4 c4,
    float4 stops) {
    float4 outColor = c0;
    if (mode == 2) {
        float2 dir = float2(sin(angleRadians), -cos(angleRadians));
        float span = max(dot(abs(dir), halfSize), 0.0001);
        float factor = applyGradientRepeat(dot(localPoint, dir) / (2.0 * span) + 0.5, repeatPeriod);
        outColor = sampleGradientColor(factor, c0, c1, c2, c3, c4, stops);
    } else if (mode == 3) {
        float2 safeHalf = max(halfSize, float2(0.0001, 0.0001));
        float dist = applyGradientRepeat(length(localPoint / safeHalf), repeatPeriod);
        outColor = sampleGradientColor(dist, c0, c1, c2, c3, c4, stops);
    } else if (mode == 6) {
        float rawAngle = atan2(localPoint.x, -localPoint.y) - angleRadians;
        float normalizedAngle = frac(rawAngle / 6.28318530718);
        float factor = applyGradientRepeat(normalizedAngle, repeatPeriod);
        outColor = sampleGradientColor(factor, c0, c1, c2, c3, c4, stops);
    }
    return outColor;
}

float evaluateBorderPattern(float2 localPoint, float2 halfSize, float borderWidth, float styleVal) {
    int style = int(styleVal + 0.5);
    if (style == 0) {
        return 1.0;
    }
    float perimeterCoord = (abs(localPoint.x) * halfSize.y > abs(localPoint.y) * halfSize.x)
        ? (localPoint.y + halfSize.y)
        : (localPoint.x + halfSize.x);
    if (style == 1) {
        float dashPeriod = max(borderWidth * 6.0, 8.0);
        return frac(perimeterCoord / dashPeriod) < 0.6 ? 1.0 : 0.0;
    }
    if (style == 2) {
        float dotPeriod = max(borderWidth * 3.0, 4.0);
        return frac(perimeterCoord / dotPeriod) < 0.45 ? 1.0 : 0.0;
    }
    return 1.0;
}

float shadowFalloff(float signedDistance, float blurRadius) {
    float extent = max(blurRadius * 1.5, 1.0);
    float normalized = saturate(0.5 - signedDistance / (extent * 2.0));
    return normalized * normalized * (3.0 - 2.0 * normalized);
}

float4 psMain(PsInput input) : SV_TARGET {
    float2 localPoint = input.rectGeometry.xy;
    float2 halfSize = input.rectGeometry.zw;
    float squircleFactor = input.extraParams.y;
    float clipShapeMode = input.extraParams.w;
    float outerDistance = roundedBoxSdf(
        localPoint,
        halfSize,
        input.cornerRadii,
        squircleFactor,
        clipShapeMode);
    float aaWidth = max(fwidth(outerDistance), 0.25);

    int mode = int(input.params.z + 0.5);
    if (mode == 0) {
        float4 texCol = input.extraParams.x > 0.5
            ? float4(input.primaryColor.rgb, input.primaryColor.a * uTexture.Sample(uSampler, input.uv).r)
            : input.primaryColor * uTexture.Sample(uSampler, input.uv);
        if (halfSize.x > 0.5 && halfSize.y > 0.5) {
            float texMask = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, outerDistance);
            texCol.a *= texMask;
        }
        return texCol;
    }

    if (mode == 4) {
        float alpha = shadowFalloff(outerDistance, input.params.y);
        return float4(input.primaryColor.rgb, input.primaryColor.a * alpha);
    }

    if (mode == 5) {
        float outerMask = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, outerDistance);
        float2 shadowOffset = float2(input.params.x, input.params.w);
        float spread = input.extraParams.z;
        float2 cavityHalfSize = max(halfSize - spread, 0.0);
        float4 cavityRadii = max(input.cornerRadii - spread, 0.0);
        float cavityDistance = roundedBoxSdf(
            localPoint - shadowOffset,
            cavityHalfSize,
            cavityRadii,
            squircleFactor,
            0.0);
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
        input.extraParams.z,
        input.primaryColor,
        input.midColor,
        input.stop3Color,
        input.stop4Color,
        input.secondaryColor,
        input.gradientStops);
    float4 bs = input.borderSides;
    float maxSide = max(max(bs.x, bs.y), max(bs.z, bs.w));
    if (maxSide <= 0.0 && input.params.x > 0.0) {
        bs = float4(input.params.x, input.params.x, input.params.x, input.params.x);
        maxSide = input.params.x;
    }

    if (maxSide <= 0.0 || input.borderColor.a <= 0.0) {
        return float4(fillColor.rgb, fillColor.a * outerCoverage);
    }

    float2 innerHalfSize = max(halfSize - 0.5 * float2(bs.w + bs.y, bs.x + bs.z), 0.0);
    float2 innerCenter = 0.5 * float2(bs.w - bs.y, bs.x - bs.z);
    float4 innerRadii = max(
        input.cornerRadii - float4(min(bs.x, bs.w), min(bs.x, bs.y), min(bs.z, bs.y), min(bs.z, bs.w)),
        0.0);
    float innerCoverage = 0.0;
    if (innerHalfSize.x > 0.0 && innerHalfSize.y > 0.0) {
        float innerDistance = roundedBoxSdf(
            localPoint - innerCenter,
            innerHalfSize,
            innerRadii,
            squircleFactor,
            clipShapeMode);
        innerCoverage = 1.0 - smoothstep(-aaWidth * 0.5, aaWidth * 0.5, innerDistance);
    }

    float patternMask = evaluateBorderPattern(localPoint, halfSize, maxSide, input.extraParams.x);
    if (int(input.extraParams.x + 0.5) == 3 && maxSide >= 2.0) {
        float midDist = abs(outerDistance + maxSide * 0.5);
        if (midDist < maxSide * 0.16) {
            patternMask = 0.0;
        }
    }

    float borderWeight = saturate(outerCoverage - innerCoverage) * patternMask;
    float3 fillPremul = fillColor.rgb * (fillColor.a * innerCoverage);
    float3 borderPremul = input.borderColor.rgb * (input.borderColor.a * borderWeight);
    float combinedAlpha = fillColor.a * innerCoverage + input.borderColor.a * borderWeight;

    if (combinedAlpha <= 0.0001) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }

    return float4((fillPremul + borderPremul) / combinedAlpha, combinedAlpha);
}
