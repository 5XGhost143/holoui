#include "Motion/MotionEngine.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace holo {
namespace {
float lerpScalar(float a, float b, float t) {
    return a + (b - a) * t;
}

Vec2 lerpVec2(const Vec2& a, const Vec2& b, float t) {
    return Vec2(lerpScalar(a.x, b.x, t), lerpScalar(a.y, b.y, t));
}

Color lerpColor(const Color& a, const Color& b, float t) {
    return Color(
        lerpScalar(a.r, b.r, t),
        lerpScalar(a.g, b.g, t),
        lerpScalar(a.b, b.b, t),
        lerpScalar(a.a, b.a, t));
}

CornerRadii lerpRadii(const CornerRadii& a, const CornerRadii& b, float t) {
    return CornerRadii(
        lerpScalar(a.topLeft, b.topLeft, t),
        lerpScalar(a.topRight, b.topRight, t),
        lerpScalar(a.bottomRight, b.bottomRight, t),
        lerpScalar(a.bottomLeft, b.bottomLeft, t));
}

Shadow lerpShadow(const Shadow& a, const Shadow& b, float t) {
    return Shadow(
        lerpScalar(a.offset.x, b.offset.x, t),
        lerpScalar(a.offset.y, b.offset.y, t),
        lerpScalar(a.blur, b.blur, t),
        lerpColor(a.color, b.color, t),
        lerpScalar(a.spread, b.spread, t),
        t < 0.5f ? a.inset : b.inset);
}

Brush lerpBrush(const Brush& a, const Brush& b, float t) {
    if (a.kind == BrushKind::None && b.kind == BrushKind::None) {
        return Brush::none();
    }
    const Brush effectiveA = a.kind == BrushKind::None
        ? Brush{b.kind, Color(b.startColor.r, b.startColor.g, b.startColor.b, 0.0f),
            Color(b.endColor.r, b.endColor.g, b.endColor.b, 0.0f), b.angleDegrees}
        : a;
    const Brush effectiveB = b.kind == BrushKind::None
        ? Brush{a.kind, Color(a.startColor.r, a.startColor.g, a.startColor.b, 0.0f),
            Color(a.endColor.r, a.endColor.g, a.endColor.b, 0.0f), a.angleDegrees}
        : b;

    Brush out;
    out.kind = t < 0.5f ? effectiveA.kind : effectiveB.kind;
    if (effectiveA.kind != effectiveB.kind &&
        effectiveB.kind != BrushKind::Solid) {
        out.kind = effectiveB.kind;
    }
    out.startColor = lerpColor(effectiveA.startColor, effectiveB.startColor, t);
    out.endColor = lerpColor(effectiveA.endColor, effectiveB.endColor, t);
    out.angleDegrees = lerpScalar(effectiveA.angleDegrees, effectiveB.angleDegrees, t);
    return out;
}

bool brushesDiffer(const Brush& a, const Brush& b) {
    return a.kind != b.kind || a.startColor != b.startColor ||
        a.endColor != b.endColor || std::fabs(a.angleDegrees - b.angleDegrees) > 0.01f;
}

bool colorsDiffer(const Color& a, const Color& b) {
    return std::fabs(a.r - b.r) > 0.001f || std::fabs(a.g - b.g) > 0.001f ||
        std::fabs(a.b - b.b) > 0.001f || std::fabs(a.a - b.a) > 0.001f;
}

bool transformsDiffer(
    const Vec2& tA,
    const Vec2& sA,
    float rA,
    const CornerRadii& radA,
    const Vec2& tB,
    const Vec2& sB,
    float rB,
    const CornerRadii& radB) {
    return std::fabs(tA.x - tB.x) > 0.01f || std::fabs(tA.y - tB.y) > 0.01f ||
        std::fabs(sA.x - sB.x) > 0.0005f || std::fabs(sA.y - sB.y) > 0.0005f ||
        std::fabs(rA - rB) > 0.01f || radA != radB;
}

bool findTransitionRule(
    const Style& style,
    TransitionProperty targetProp,
    float& outDuration,
    EasingCurve& outCurve) {
    bool found = false;
    for (const Style::TransitionSpec& spec : style.transitions()) {
        if (spec.property == TransitionProperty::All || spec.property == targetProp) {
            outDuration = spec.durationSeconds;
            outCurve = spec.curve;
            found = spec.durationSeconds > 0.0f;
        }
    }
    return found;
}

Style buildCombinedNodeStyle(std::span<const LayoutNode> nodes, size_t idx) {
    const LayoutNode& current = nodes[idx];
    Style combined = current.defaultStyle;
    if (current.parent != kInvalidNode) {
        std::vector<NodeId> ancestors;
        NodeId cursor = current.parent;
        while (cursor != kInvalidNode) {
            ancestors.push_back(cursor);
            cursor = nodes[static_cast<size_t>(cursor)].parent;
        }
        for (auto it = ancestors.rbegin(); it != ancestors.rend(); ++it) {
            const LayoutNode& anc = nodes[static_cast<size_t>(*it)];
            if (anc.defaultStyle.hasChildRules()) {
                combined = combined.mergedWith(anc.defaultStyle.childStyleFor(current.widgetType));
            }
            if (anc.declaredStyle.hasChildRules()) {
                combined = combined.mergedWith(anc.declaredStyle.childStyleFor(current.widgetType));
            }
        }
    }
    return combined.mergedWith(current.declaredStyle);
}
}

MotionEngine::AnimatableValues MotionEngine::extractValues(const ComputedStyle& style) {
    AnimatableValues v;
    v.background = style.background;
    v.textColor = style.textColor;
    v.borderColor = style.borderColor;
    v.radii = style.radii;
    v.outerShadow = style.outerShadow;
    v.opacity = style.opacity;
    v.translate = style.translate;
    v.scale = style.scale;
    v.rotateDegrees = style.rotateDegrees;
    return v;
}

void MotionEngine::writeValues(const AnimatableValues& values, ComputedStyle& outStyle) {
    outStyle.background = values.background;
    outStyle.textColor = values.textColor;
    outStyle.borderColor = values.borderColor;
    outStyle.radii = values.radii;
    outStyle.outerShadow = values.outerShadow;
    outStyle.opacity = values.opacity;
    outStyle.translate = values.translate;
    outStyle.scale = values.scale;
    outStyle.rotateDegrees = values.rotateDegrees;
}

void MotionEngine::step(
    std::span<LayoutNode> nodes,
    float deltaSeconds,
    uint64_t frameIndex,
    const Vec2& viewportSize,
    float rootFontSize,
    const StyleStore& store) {
    for (size_t i = 0; i < nodes.size(); i++) {
        LayoutNode& node = nodes[i];
        if (node.stableKey == 0) {
            continue;
        }

        const Style effectiveStyle = buildCombinedNodeStyle(nodes, i);
        const bool hasTransitions = !effectiveStyle._transitions.empty();
        const bool hasAnimation = effectiveStyle._animation.has_value() &&
            effectiveStyle._animation->frames != nullptr &&
            !effectiveStyle._animation->frames->stops().empty() &&
            effectiveStyle._animation->durationSeconds > 0.0f;

        if (!hasTransitions && !hasAnimation) {
            auto existing = _states.find(node.stableKey);
            if (existing != _states.end()) {
                existing->second.current = extractValues(node.computed);
                existing->second.target = existing->second.current;
                existing->second.lastSeenFrame = frameIndex;
            }
            continue;
        }

        NodeMotionState& state = _states[node.stableKey];
        const AnimatableValues desired = extractValues(node.computed);

        if (!state.initialized) {
            state.current = desired;
            state.start = desired;
            state.target = desired;
            state.initialized = true;
            state.lastSeenFrame = frameIndex;
        } else {
            state.lastSeenFrame = frameIndex;
            if (hasTransitions) {
                applyTransitions(effectiveStyle, state, desired, deltaSeconds);
                writeValues(state.current, node.computed);
            } else {
                state.current = desired;
                state.target = desired;
            }
        }

        if (hasAnimation) {
            const ComputedStyle* parentComputed = node.parent != kInvalidNode
                ? &nodes[static_cast<size_t>(node.parent)].computed
                : nullptr;
            const Vec2 parentSize = node.parent != kInvalidNode
                ? Vec2(
                    nodes[static_cast<size_t>(node.parent)].contentBox.width,
                    nodes[static_cast<size_t>(node.parent)].contentBox.height)
                : viewportSize;

            applyKeyframeAnimation(
                effectiveStyle,
                parentComputed,
                parentSize,
                viewportSize,
                rootFontSize,
                store,
                state,
                node.computed,
                deltaSeconds);
        }
    }

    for (auto it = _states.begin(); it != _states.end();) {
        if (frameIndex > it->second.lastSeenFrame + 2) {
            it = _states.erase(it);
        } else {
            ++it;
        }
    }
}

void MotionEngine::applyTransitions(
    const Style& effectiveStyle,
    NodeMotionState& state,
    const AnimatableValues& desired,
    float deltaSeconds) {
    auto updateChannel = [&](
        TransitionProperty prop,
        ChannelTrack& track,
        bool targetChanged,
        auto captureStart,
        auto interpolate,
        auto snap) {
        float duration = 0.0f;
        EasingCurve curve;
        const bool configured = findTransitionRule(effectiveStyle, prop, duration, curve);
        if (!configured) {
            track.active = false;
            snap();
            return;
        }

        if (targetChanged) {
            captureStart();
            track.duration = duration;
            track.curve = curve;
            track.elapsed = 0.0f;
            track.active = true;
        }

        if (track.active) {
            track.elapsed += deltaSeconds;
            if (track.elapsed >= track.duration) {
                track.active = false;
                snap();
            } else {
                const float eased = track.curve.evaluate(track.elapsed / track.duration);
                interpolate(eased);
            }
        } else {
            snap();
        }
    };

    const bool bgChanged = brushesDiffer(state.target.background, desired.background) ||
        colorsDiffer(state.target.outerShadow.color, desired.outerShadow.color) ||
        std::fabs(state.target.outerShadow.blur - desired.outerShadow.blur) > 0.05f;
    updateChannel(
        TransitionProperty::Background,
        state.backgroundTrack,
        bgChanged,
        [&]() {
            state.start.background = state.current.background;
            state.start.outerShadow = state.current.outerShadow;
            state.target.background = desired.background;
            state.target.outerShadow = desired.outerShadow;
        },
        [&](float t) {
            state.current.background = lerpBrush(state.start.background, state.target.background, t);
            state.current.outerShadow = lerpShadow(state.start.outerShadow, state.target.outerShadow, t);
        },
        [&]() {
            state.current.background = desired.background;
            state.current.outerShadow = desired.outerShadow;
            state.target.background = desired.background;
            state.target.outerShadow = desired.outerShadow;
        });

    const bool textChanged = colorsDiffer(state.target.textColor, desired.textColor);
    updateChannel(
        TransitionProperty::ColorProp,
        state.textColorTrack,
        textChanged,
        [&]() {
            state.start.textColor = state.current.textColor;
            state.target.textColor = desired.textColor;
        },
        [&](float t) {
            state.current.textColor = lerpColor(state.start.textColor, state.target.textColor, t);
        },
        [&]() {
            state.current.textColor = desired.textColor;
            state.target.textColor = desired.textColor;
        });

    const bool borderChanged = colorsDiffer(state.target.borderColor, desired.borderColor);
    updateChannel(
        TransitionProperty::BorderColor,
        state.borderColorTrack,
        borderChanged,
        [&]() {
            state.start.borderColor = state.current.borderColor;
            state.target.borderColor = desired.borderColor;
        },
        [&](float t) {
            state.current.borderColor = lerpColor(state.start.borderColor, state.target.borderColor, t);
        },
        [&]() {
            state.current.borderColor = desired.borderColor;
            state.target.borderColor = desired.borderColor;
        });

    const bool opacityChanged = std::fabs(state.target.opacity - desired.opacity) > 0.001f;
    updateChannel(
        TransitionProperty::Opacity,
        state.opacityTrack,
        opacityChanged,
        [&]() {
            state.start.opacity = state.current.opacity;
            state.target.opacity = desired.opacity;
        },
        [&](float t) {
            state.current.opacity = lerpScalar(state.start.opacity, state.target.opacity, t);
        },
        [&]() {
            state.current.opacity = desired.opacity;
            state.target.opacity = desired.opacity;
        });

    const bool transformChanged = transformsDiffer(
        state.target.translate,
        state.target.scale,
        state.target.rotateDegrees,
        state.target.radii,
        desired.translate,
        desired.scale,
        desired.rotateDegrees,
        desired.radii);
    updateChannel(
        TransitionProperty::Transform,
        state.transformTrack,
        transformChanged,
        [&]() {
            state.start.translate = state.current.translate;
            state.start.scale = state.current.scale;
            state.start.rotateDegrees = state.current.rotateDegrees;
            state.start.radii = state.current.radii;
            state.target.translate = desired.translate;
            state.target.scale = desired.scale;
            state.target.rotateDegrees = desired.rotateDegrees;
            state.target.radii = desired.radii;
        },
        [&](float t) {
            state.current.translate = lerpVec2(state.start.translate, state.target.translate, t);
            state.current.scale = lerpVec2(state.start.scale, state.target.scale, t);
            state.current.rotateDegrees = lerpScalar(
                state.start.rotateDegrees,
                state.target.rotateDegrees,
                t);
            state.current.radii = lerpRadii(state.start.radii, state.target.radii, t);
        },
        [&]() {
            state.current.translate = desired.translate;
            state.current.scale = desired.scale;
            state.current.rotateDegrees = desired.rotateDegrees;
            state.current.radii = desired.radii;
            state.target.translate = desired.translate;
            state.target.scale = desired.scale;
            state.target.rotateDegrees = desired.rotateDegrees;
            state.target.radii = desired.radii;
        });
}

void MotionEngine::applyKeyframeAnimation(
    const Style& effectiveStyle,
    const ComputedStyle* parentComputed,
    const Vec2& parentSize,
    const Vec2& viewportSize,
    float rootFontSize,
    const StyleStore& store,
    NodeMotionState& state,
    ComputedStyle& ioComputed,
    float deltaSeconds) {
    const Style::AnimationSpec& anim = *effectiveStyle._animation;
    const auto& stops = anim.frames->stops();
    if (stops.empty() || anim.durationSeconds <= 0.0f) {
        return;
    }

    float progress = 0.0f;
    if (anim.iterations == Infinite) {
        progress = std::fmod(state.keyframeElapsed, anim.durationSeconds) / anim.durationSeconds;
    } else {
        const float maxTime = anim.durationSeconds * static_cast<float>(std::max(1, anim.iterations));
        const float clampedTime = std::min(state.keyframeElapsed, maxTime);
        progress = (clampedTime >= maxTime)
            ? 1.0f
            : std::fmod(clampedTime, anim.durationSeconds) / anim.durationSeconds;
    }
    state.keyframeElapsed += deltaSeconds;

    size_t upperIdx = 0;
    while (upperIdx < stops.size() && stops[upperIdx].progress < progress) {
        upperIdx += 1;
    }

    const Keyframes::Stop& firstStop = upperIdx == 0
        ? stops.front()
        : stops[upperIdx - 1];
    const Keyframes::Stop& secondStop = upperIdx >= stops.size()
        ? stops.back()
        : stops[upperIdx];

    float localT = 0.0f;
    const float span = secondStop.progress - firstStop.progress;
    if (span > 0.0001f) {
        localT = anim.curve.evaluate((progress - firstStop.progress) / span);
    }

    StyleResolveContext eval;
    eval.parentSize = parentSize;
    eval.viewportSize = viewportSize;
    eval.rootFontSize = rootFontSize;
    eval.store = &store;

    const ComputedStyle compA = ComputedStyle::resolve(
        effectiveStyle.mergedWith(firstStop.frameStyle),
        parentComputed,
        eval);
    const ComputedStyle compB = ComputedStyle::resolve(
        effectiveStyle.mergedWith(secondStop.frameStyle),
        parentComputed,
        eval);

    if (firstStop.frameStyle._opacity.has_value() || secondStop.frameStyle._opacity.has_value()) {
        ioComputed.opacity = lerpScalar(compA.opacity, compB.opacity, localT);
    }
    if (firstStop.frameStyle._background.isSet() || secondStop.frameStyle._background.isSet()) {
        ioComputed.background = lerpBrush(compA.background, compB.background, localT);
    }
    if (firstStop.frameStyle._textColor.isSet() || secondStop.frameStyle._textColor.isSet()) {
        ioComputed.textColor = lerpColor(compA.textColor, compB.textColor, localT);
    }
    if (firstStop.frameStyle._borderColor.isSet() || secondStop.frameStyle._borderColor.isSet()) {
        ioComputed.borderColor = lerpColor(compA.borderColor, compB.borderColor, localT);
    }
    if (firstStop.frameStyle._translateX.isSet() || secondStop.frameStyle._translateX.isSet() ||
        firstStop.frameStyle._translateY.isSet() || secondStop.frameStyle._translateY.isSet()) {
        ioComputed.translate = lerpVec2(compA.translate, compB.translate, localT);
    }
    if (firstStop.frameStyle._scale.has_value() || secondStop.frameStyle._scale.has_value()) {
        ioComputed.scale = lerpVec2(compA.scale, compB.scale, localT);
    }
    if (firstStop.frameStyle._rotateDegrees.has_value() || secondStop.frameStyle._rotateDegrees.has_value()) {
        ioComputed.rotateDegrees = lerpScalar(compA.rotateDegrees, compB.rotateDegrees, localT);
    }
}
}
