#pragma once

#include <algorithm>

namespace holo {

struct CornerRadii {
    float topLeft = 0.0f;
    float topRight = 0.0f;
    float bottomRight = 0.0f;
    float bottomLeft = 0.0f;

    constexpr CornerRadii() = default;

    constexpr explicit CornerRadii(float uniformRadius)
        : topLeft(uniformRadius),
          topRight(uniformRadius),
          bottomRight(uniformRadius),
          bottomLeft(uniformRadius) {
    }

    constexpr CornerRadii(
        float topLeftRadius,
        float topRightRadius,
        float bottomRightRadius,
        float bottomLeftRadius)
        : topLeft(topLeftRadius),
          topRight(topRightRadius),
          bottomRight(bottomRightRadius),
          bottomLeft(bottomLeftRadius) {
    }

    constexpr bool isZero() const {
        return topLeft <= 0.0f && topRight <= 0.0f && bottomRight <= 0.0f && bottomLeft <= 0.0f;
    }

    CornerRadii clamped(float width, float height) const {
        const float maxWidth = std::max(0.0f, width);
        const float maxHeight = std::max(0.0f, height);

        CornerRadii result(
            std::max(0.0f, topLeft),
            std::max(0.0f, topRight),
            std::max(0.0f, bottomRight),
            std::max(0.0f, bottomLeft));

        float scale = 1.0f;
        const float topSum = result.topLeft + result.topRight;
        if (topSum > maxWidth && topSum > 0.0f) {
            scale = std::min(scale, maxWidth / topSum);
        }

        const float bottomSum = result.bottomLeft + result.bottomRight;
        if (bottomSum > maxWidth && bottomSum > 0.0f) {
            scale = std::min(scale, maxWidth / bottomSum);
        }

        const float leftSum = result.topLeft + result.bottomLeft;
        if (leftSum > maxHeight && leftSum > 0.0f) {
            scale = std::min(scale, maxHeight / leftSum);
        }

        const float rightSum = result.topRight + result.bottomRight;
        if (rightSum > maxHeight && rightSum > 0.0f) {
            scale = std::min(scale, maxHeight / rightSum);
        }

        result.topLeft *= scale;
        result.topRight *= scale;
        result.bottomRight *= scale;
        result.bottomLeft *= scale;
        return result;
    }

    constexpr bool operator==(const CornerRadii& other) const {
        return topLeft == other.topLeft && topRight == other.topRight &&
            bottomRight == other.bottomRight && bottomLeft == other.bottomLeft;
    }

    constexpr bool operator!=(const CornerRadii& other) const {
        return !(*this == other);
    }
};

}
