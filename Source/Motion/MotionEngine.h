#pragma once

#include "Geometry/Vec2.h"
#include "Layout/LayoutNode.h"
#include "Motion/Easing.h"
#include "Style/StyleStore.h"

#include <cstdint>
#include <span>
#include <unordered_map>

namespace holo {

class MotionEngine {
public:
    void step(
        std::span<LayoutNode> nodes,
        float deltaSeconds,
        uint64_t frameIndex,
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store);

private:
    struct AnimatableValues {
        Brush background = Brush::none();
        Color textColor;
        Color borderColor;
        CornerRadii radii;
        Shadow outerShadow;
        float opacity = 1.0f;
        Vec2 translate;
        Vec2 scale = Vec2(1.0f, 1.0f);
        float rotateDegrees = 0.0f;
    };

    struct ChannelTrack {
        float elapsed = 0.0f;
        float duration = 0.0f;
        EasingCurve curve;
        bool active = false;
    };

    struct NodeMotionState {
        AnimatableValues current;
        AnimatableValues start;
        AnimatableValues target;

        ChannelTrack backgroundTrack;
        ChannelTrack textColorTrack;
        ChannelTrack borderColorTrack;
        ChannelTrack opacityTrack;
        ChannelTrack transformTrack;

        float keyframeElapsed = 0.0f;
        uint64_t lastSeenFrame = 0;
        bool initialized = false;
    };

    static AnimatableValues extractValues(const ComputedStyle& style);
    static void writeValues(const AnimatableValues& values, ComputedStyle& outStyle);

    void applyTransitions(
        const Style& effectiveStyle,
        NodeMotionState& state,
        const AnimatableValues& desired,
        float deltaSeconds);
    void applyKeyframeAnimation(
        const Style& effectiveStyle,
        const ComputedStyle* parentComputed,
        const Vec2& parentSize,
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store,
        NodeMotionState& state,
        ComputedStyle& ioComputed,
        float deltaSeconds);

    std::unordered_map<uint64_t, NodeMotionState> _states;
};

}
