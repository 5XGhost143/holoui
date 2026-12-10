#pragma once

#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"

#include <cmath>

namespace holo {

struct Transform2D {
    float m00 = 1.0f;
    float m01 = 0.0f;
    float m10 = 0.0f;
    float m11 = 1.0f;
    float tx = 0.0f;
    float ty = 0.0f;

    static constexpr Transform2D identity() {
        return Transform2D{};
    }

    constexpr bool isIdentity() const {
        return m00 == 1.0f && m01 == 0.0f && m10 == 0.0f && m11 == 1.0f &&
            tx == 0.0f && ty == 0.0f;
    }

    constexpr Vec2 apply(const Vec2& point) const {
        return Vec2(
            m00 * point.x + m01 * point.y + tx,
            m10 * point.x + m11 * point.y + ty);
    }

    constexpr Transform2D then(const Transform2D& child) const {
        Transform2D out;
        out.m00 = m00 * child.m00 + m01 * child.m10;
        out.m01 = m00 * child.m01 + m01 * child.m11;
        out.m10 = m10 * child.m00 + m11 * child.m10;
        out.m11 = m10 * child.m01 + m11 * child.m11;
        out.tx = m00 * child.tx + m01 * child.ty + tx;
        out.ty = m10 * child.tx + m11 * child.ty + ty;
        return out;
    }

    static Transform2D fromTRS(
        const Vec2& pivot,
        const Vec2& translation,
        const Vec2& scaleFactors,
        float rotateDegrees) {
        if (translation.x == 0.0f && translation.y == 0.0f &&
            scaleFactors.x == 1.0f && scaleFactors.y == 1.0f &&
            rotateDegrees == 0.0f) {
            return identity();
        }

        constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
        const float radians = rotateDegrees * kDegToRad;
        const float cosA = std::cos(radians);
        const float sinA = std::sin(radians);

        Transform2D out;
        out.m00 = cosA * scaleFactors.x;
        out.m01 = -sinA * scaleFactors.y;
        out.m10 = sinA * scaleFactors.x;
        out.m11 = cosA * scaleFactors.y;
        out.tx = pivot.x + translation.x - (out.m00 * pivot.x + out.m01 * pivot.y);
        out.ty = pivot.y + translation.y - (out.m10 * pivot.x + out.m11 * pivot.y);
        return out;
    }

    Rect transformBoundingBox(const Rect& rect) const {
        if (isIdentity()) {
            return rect;
        }
        const Vec2 p0 = apply(Vec2(rect.x, rect.y));
        const Vec2 p1 = apply(Vec2(rect.right(), rect.y));
        const Vec2 p2 = apply(Vec2(rect.right(), rect.bottom()));
        const Vec2 p3 = apply(Vec2(rect.x, rect.bottom()));

        const float minX = std::fmin(std::fmin(p0.x, p1.x), std::fmin(p2.x, p3.x));
        const float maxX = std::fmax(std::fmax(p0.x, p1.x), std::fmax(p2.x, p3.x));
        const float minY = std::fmin(std::fmin(p0.y, p1.y), std::fmin(p2.y, p3.y));
        const float maxY = std::fmax(std::fmax(p0.y, p1.y), std::fmax(p2.y, p3.y));
        return Rect(minX, minY, maxX - minX, maxY - minY);
    }
};

}
