#include "Motion/Easing.h"

#include <algorithm>
#include <cmath>

namespace holo {

namespace {

float sampleCubic(float a, float b, float m) {
    return (((1.0f - 3.0f * b + 3.0f * a) * m + (3.0f * b - 6.0f * a)) * m + 3.0f * a) * m;
}

float sampleCubicDerivative(float a, float b, float m) {
    return (3.0f * (1.0f - 3.0f * b + 3.0f * a) * m + 2.0f * (3.0f * b - 6.0f * a)) * m + 3.0f * a;
}

float evalCubicBezier(float x1, float y1, float x2, float y2, float t) {
    if (t <= 0.0f) {
        return 0.0f;
    }
    if (t >= 1.0f) {
        return 1.0f;
    }

    const float cx1 = std::clamp(x1, 0.0f, 1.0f);
    const float cx2 = std::clamp(x2, 0.0f, 1.0f);

    float guess = t;
    for (int i = 0; i < 6; i++) {
        const float currentX = sampleCubic(cx1, cx2, guess) - t;
        const float slope = sampleCubicDerivative(cx1, cx2, guess);
        if (std::fabs(currentX) < 1e-5f) {
            return sampleCubic(y1, y2, guess);
        }
        if (std::fabs(slope) < 1e-5f) {
            break;
        }
        guess -= currentX / slope;
    }

    float low = 0.0f;
    float high = 1.0f;
    guess = std::clamp(guess, 0.0f, 1.0f);
    for (int i = 0; i < 10; i++) {
        const float currentX = sampleCubic(cx1, cx2, guess);
        if (std::fabs(currentX - t) < 1e-5f) {
            break;
        }
        if (currentX < t) {
            low = guess;
        } else {
            high = guess;
        }
        guess = (low + high) * 0.5f;
    }

    return sampleCubic(y1, y2, guess);
}

float evalDampedSpring(float stiffness, float damping, float t) {
    if (t <= 0.0f) {
        return 0.0f;
    }
    if (t >= 1.0f) {
        return 1.0f;
    }

    const float omega0 = std::sqrt(std::max(1.0f, stiffness));
    const float zeta = std::max(0.05f, damping / (2.0f * omega0));
    const float scaledTime = t * 1.0f;

    if (zeta < 1.0f) {
        const float omegaD = omega0 * std::sqrt(1.0f - zeta * zeta);
        const float envelope = std::exp(-zeta * omega0 * scaledTime);
        const float oscillation = std::cos(omegaD * scaledTime) +
            (zeta * omega0 / omegaD) * std::sin(omegaD * scaledTime);
        const float endEnvelope = std::exp(-zeta * omega0);
        const float endOsc = std::cos(omegaD) + (zeta * omega0 / omegaD) * std::sin(omegaD);
        const float raw = 1.0f - envelope * oscillation;
        const float rawEnd = 1.0f - endEnvelope * endOsc;
        return std::fabs(rawEnd) > 1e-4f ? raw / rawEnd : raw;
    }

    const float envelope = std::exp(-omega0 * scaledTime) * (1.0f + omega0 * scaledTime);
    const float endEnvelope = std::exp(-omega0) * (1.0f + omega0);
    const float raw = 1.0f - envelope;
    const float rawEnd = 1.0f - endEnvelope;
    return std::fabs(rawEnd) > 1e-4f ? raw / rawEnd : raw;
}

}

float EasingCurve::evaluate(float t) const {
    const float clamped = std::clamp(t, 0.0f, 1.0f);
    switch (kind) {
    case EasingKind::Linear:
        return clamped;
    case EasingKind::Ease:
        return evalCubicBezier(0.25f, 0.1f, 0.25f, 1.0f, clamped);
    case EasingKind::EaseIn:
        return evalCubicBezier(0.42f, 0.0f, 1.0f, 1.0f, clamped);
    case EasingKind::EaseOut:
        return evalCubicBezier(0.0f, 0.0f, 0.58f, 1.0f, clamped);
    case EasingKind::EaseInOut:
        return evalCubicBezier(0.42f, 0.0f, 0.58f, 1.0f, clamped);
    case EasingKind::CubicBezier:
        return evalCubicBezier(p1, p2, p3, p4, clamped);
    case EasingKind::Spring:
        return evalDampedSpring(p1 > 1.0f ? p1 : 180.0f, p2 > 0.1f ? p2 : 18.0f, clamped);
    }
    return clamped;
}

EasingCurve cubicBezier(float x1, float y1, float x2, float y2) {
    return EasingCurve(EasingKind::CubicBezier, x1, y1, x2, y2);
}

EasingCurve spring(float stiffness, float damping) {
    return EasingCurve(EasingKind::Spring, stiffness, damping, 0.0f, 0.0f);
}

}
