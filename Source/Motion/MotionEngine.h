#pragma once

#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Layout/LayoutNode.h"
#include "Memory/FlatMap.h"
#include "Memory/FrameArena.h"
#include "Motion/Easing.h"
#include "Style/StyleStore.h"

#include <cstdint>
#include <span>

namespace holo {
class LayoutEngine;

class MotionEngine {
public:
    void step(
        std::span<LayoutNode> nodes,
        float deltaSeconds,
        uint64_t frameIndex,
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store,
        bool reducedMotion = false);
    void step(
        LayoutEngine& layout,
        float deltaSeconds,
        uint64_t frameIndex,
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store,
        bool reducedMotion = false);
    bool applyActiveSizeOverrides(std::span<LayoutNode> nodes) const;
    void reapplyVisualValues(std::span<LayoutNode> nodes);
    bool hasActiveAnimations() const;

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
        float delayRemaining = 0.0f;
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
        ChannelTrack radiusTrack;

        Vec2 currentSize;
        Vec2 startSize;
        Vec2 targetSize;
        ChannelTrack widthTrack;
        ChannelTrack heightTrack;
        bool hasSizeBox = false;

        AnimatableValues postStepVisuals;
        bool hasPostStepVisuals = false;

        Rect previousLayoutBox;
        Vec2 layoutOffsetStart;
        ChannelTrack layoutTrack;
        bool hasLayoutBox = false;

        float keyframeElapsed = 0.0f;
        uint64_t lastSeenFrame = 0;
        bool initialized = false;
    };

    struct ViewTransitionSnapshot {
        Rect borderBox;
        uint64_t stableKey = 0;
        uint64_t lastSeenFrame = 0;
    };

    static AnimatableValues extractValues(const ComputedStyle& style);
    static void clearTransitionTracks(NodeMotionState& state);
    static void writeValues(
        const AnimatableValues& values,
        ComputedStyle& outStyle,
        FrameArena& arena);

    template <typename ResolveStyleFn>
    void stepImpl(
        std::span<LayoutNode> nodes,
        ResolveStyleFn&& resolveStyleFn,
        float deltaSeconds,
        uint64_t frameIndex,
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store,
        bool reducedMotion);

    void applyTransitions(
        const Style& effectiveStyle,
        NodeMotionState& state,
        const AnimatableValues& desired,
        const Vec2& desiredSize,
        float deltaSeconds,
        float extraDelaySeconds);
    void applyLayoutTransition(
        const Style& effectiveStyle,
        NodeMotionState& state,
        LayoutNode& node,
        float deltaSeconds,
        bool reducedMotion);
    void applyKeyframeAnimation(
        std::span<const LayoutNode> nodes,
        size_t nodeIndex,
        const Style& effectiveStyle,
        const ComputedStyle* parentComputed,
        const Vec2& parentSize,
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store,
        NodeMotionState& state,
        ComputedStyle& ioComputed,
        float deltaSeconds);

    FlatMap<uint64_t, NodeMotionState> _states;
    FlatMap<uint64_t, ViewTransitionSnapshot> _viewTransitions;
    FrameArena _motionArena{8192};
    bool _hasActiveAnimations = false;
};
}
