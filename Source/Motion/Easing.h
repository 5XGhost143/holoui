#pragma once

#include "Style/LayoutTypes.h"

namespace holo {

struct EasingCurve {
    EasingKind kind = EasingKind::Ease;
    float p1 = 0.25f;
    float p2 = 0.1f;
    float p3 = 0.25f;
    float p4 = 1.0f;

    constexpr EasingCurve() = default;

    constexpr EasingCurve(EasingKind preset)
        : kind(preset) {
    }

    constexpr EasingCurve(EasingKind customKind, float a, float b, float c, float d)
        : kind(customKind), p1(a), p2(b), p3(c), p4(d) {
    }

    float evaluate(float t) const;
};

EasingCurve cubicBezier(float x1, float y1, float x2, float y2);
EasingCurve spring(float stiffness = 180.0f, float damping = 18.0f);

}
