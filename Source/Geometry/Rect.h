#pragma once

#include "Geometry/Vec2.h"

namespace holo {

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    constexpr Rect() = default;

    constexpr Rect(float posX, float posY, float rectWidth, float rectHeight)
        : x(posX), y(posY), width(rectWidth), height(rectHeight) {
    }

    constexpr float right() const {
        return x + width;
    }

    constexpr float bottom() const {
        return y + height;
    }

    constexpr bool isEmpty() const {
        return width <= 0.0f || height <= 0.0f;
    }

    constexpr bool contains(const Vec2& point) const {
        return point.x >= x && point.x < right() && point.y >= y && point.y < bottom();
    }

    constexpr Rect intersect(const Rect& other) const {
        const float leftEdge = x > other.x ? x : other.x;
        const float topEdge = y > other.y ? y : other.y;
        const float rightEdge = right() < other.right() ? right() : other.right();
        const float bottomEdge = bottom() < other.bottom() ? bottom() : other.bottom();
        const float newWidth = rightEdge > leftEdge ? rightEdge - leftEdge : 0.0f;
        const float newHeight = bottomEdge > topEdge ? bottomEdge - topEdge : 0.0f;
        return Rect(leftEdge, topEdge, newWidth, newHeight);
    }

    constexpr bool operator==(const Rect& other) const {
        return x == other.x && y == other.y && width == other.width && height == other.height;
    }

    constexpr bool operator!=(const Rect& other) const {
        return !(*this == other);
    }
};

}
