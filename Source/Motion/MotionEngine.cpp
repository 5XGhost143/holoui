#include "Motion/MotionEngine.h"

#include "Layout/LayoutEngine.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace holo {
namespace {
void populateNodeResolveFlags(StyleResolveContext& eval, const LayoutNode& node) {
    eval.containerWidth = node.borderBox.width;
    eval.containerHeight = node.borderBox.height;
    eval.hovered = node.flags.hovered;
    eval.active = node.flags.active;
    eval.focused = node.flags.focused;
    eval.focusVisible = node.flags.focusVisible;
    eval.disabled = node.flags.disabled;
    eval.checked = node.flags.checked;
    eval.hasFocusedChild = node.flags.hasFocusedChild;
    eval.hasHoveredChild = node.flags.hasHoveredChild;
    eval.hasActiveChild = node.flags.hasActiveChild;
}

uint64_t hashViewTransitionName(std::string_view name) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char ch : name) {
        h ^= static_cast<uint64_t>(ch);
        h *= 1099511628211ULL;
    }
    return h != 0 ? h : 1ULL;
}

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
    Brush effectiveA = a;
    if (a.kind == BrushKind::None) {
        effectiveA = b;
        effectiveA.startColor = Color(b.startColor.r, b.startColor.g, b.startColor.b, 0.0f);
        effectiveA.midColor = Color(b.midColor.r, b.midColor.g, b.midColor.b, 0.0f);
        effectiveA.stop3Color = Color(b.stop3Color.r, b.stop3Color.g, b.stop3Color.b, 0.0f);
        effectiveA.stop4Color = Color(b.stop4Color.r, b.stop4Color.g, b.stop4Color.b, 0.0f);
        effectiveA.endColor = Color(b.endColor.r, b.endColor.g, b.endColor.b, 0.0f);
    }
    Brush effectiveB = b;
    if (b.kind == BrushKind::None) {
        effectiveB = a;
        effectiveB.startColor = Color(a.startColor.r, a.startColor.g, a.startColor.b, 0.0f);
        effectiveB.midColor = Color(a.midColor.r, a.midColor.g, a.midColor.b, 0.0f);
        effectiveB.stop3Color = Color(a.stop3Color.r, a.stop3Color.g, a.stop3Color.b, 0.0f);
        effectiveB.stop4Color = Color(a.stop4Color.r, a.stop4Color.g, a.stop4Color.b, 0.0f);
        effectiveB.endColor = Color(a.endColor.r, a.endColor.g, a.endColor.b, 0.0f);
    }

    Brush out;
    out.kind = t < 0.5f ? effectiveA.kind : effectiveB.kind;
    if (effectiveA.kind != effectiveB.kind &&
        effectiveB.kind != BrushKind::Solid) {
        out.kind = effectiveB.kind;
    }
    out.startColor = lerpColor(effectiveA.startColor, effectiveB.startColor, t);
    out.midColor = lerpColor(effectiveA.midColor, effectiveB.midColor, t);
    out.stop3Color = lerpColor(effectiveA.stop3Color, effectiveB.stop3Color, t);
    out.stop4Color = lerpColor(effectiveA.stop4Color, effectiveB.stop4Color, t);
    out.endColor = lerpColor(effectiveA.endColor, effectiveB.endColor, t);
    out.midStop = lerpScalar(effectiveA.midStop, effectiveB.midStop, t);
    out.stop3 = effectiveA.stop3 >= 0.0f && effectiveB.stop3 >= 0.0f
        ? lerpScalar(effectiveA.stop3, effectiveB.stop3, t)
        : (t < 0.5f ? effectiveA.stop3 : effectiveB.stop3);
    out.stop4 = effectiveA.stop4 >= 0.0f && effectiveB.stop4 >= 0.0f
        ? lerpScalar(effectiveA.stop4, effectiveB.stop4, t)
        : (t < 0.5f ? effectiveA.stop4 : effectiveB.stop4);
    out.hasMidStop = effectiveA.hasMidStop || effectiveB.hasMidStop;
    out.repeating = effectiveA.repeating || effectiveB.repeating;
    out.repeatPeriod = lerpScalar(effectiveA.repeatPeriod, effectiveB.repeatPeriod, t);
    out.angleDegrees = lerpScalar(effectiveA.angleDegrees, effectiveB.angleDegrees, t);
    return out;
}

bool brushesDiffer(const Brush& a, const Brush& b) {
    return a.kind != b.kind || a.startColor != b.startColor ||
        a.midColor != b.midColor || a.stop3Color != b.stop3Color ||
        a.stop4Color != b.stop4Color || a.endColor != b.endColor ||
        a.hasMidStop != b.hasMidStop ||
        std::fabs(a.midStop - b.midStop) > 0.005f ||
        std::fabs(a.stop3 - b.stop3) > 0.005f ||
        std::fabs(a.stop4 - b.stop4) > 0.005f ||
        std::fabs(a.angleDegrees - b.angleDegrees) > 0.01f;
}

bool colorsDiffer(const Color& a, const Color& b) {
    return std::fabs(a.r - b.r) > 0.001f || std::fabs(a.g - b.g) > 0.001f ||
        std::fabs(a.b - b.b) > 0.001f || std::fabs(a.a - b.a) > 0.001f;
}

bool transformsDiffer(
    const Vec2& tA,
    const Vec2& sA,
    float rA,
    const Vec2& tB,
    const Vec2& sB,
    float rB) {
    return std::fabs(tA.x - tB.x) > 0.01f || std::fabs(tA.y - tB.y) > 0.01f ||
        std::fabs(sA.x - sB.x) > 0.0005f || std::fabs(sA.y - sB.y) > 0.0005f ||
        std::fabs(rA - rB) > 0.01f;
}

bool findTransitionRule(
    const Style& style,
    TransitionProperty targetProp,
    float& outDuration,
    EasingCurve& outCurve,
    float& outDelay) {
    bool found = false;
    for (const Style::TransitionSpec& spec : style.transitions()) {
        const bool matchesLayoutSize = spec.property == TransitionProperty::LayoutSize &&
            (targetProp == TransitionProperty::Width || targetProp == TransitionProperty::Height);
        if (spec.property == TransitionProperty::All || spec.property == targetProp || matchesLayoutSize) {
            outDuration = spec.durationSeconds;
            outCurve = spec.curve;
            outDelay = spec.delaySeconds;
            found = spec.durationSeconds > 0.0f;
        }
    }
    return found;
}

float computeSiblingDelay(std::span<const LayoutNode> nodes, size_t idx, float staggerSeconds) {
    if (staggerSeconds <= 0.0f) {
        return 0.0f;
    }
    const NodeId parentId = nodes[idx].parent;
    if (parentId == kInvalidNode) {
        return 0.0f;
    }
    const LayoutNode& parent = nodes[static_cast<size_t>(parentId)];
    size_t siblingIndex = 0;
    for (size_t c = 0; c < parent.children.size(); c++) {
        if (static_cast<size_t>(parent.children[c]) == idx) {
            siblingIndex = c;
            break;
        }
    }
    return static_cast<float>(siblingIndex) * staggerSeconds;
}

float computeScrollDrivenProgress(
    std::span<const LayoutNode> nodes,
    size_t idx,
    float overrideRange) {
    NodeId cursor = static_cast<NodeId>(idx);
    while (cursor != kInvalidNode) {
        const LayoutNode& current = nodes[static_cast<size_t>(cursor)];
        if (current.computed.rare->overflow == OverflowMode::Scroll) {
            const float range = overrideRange > 0.0f
                ? overrideRange
                : current.maxScroll.y;
            if (range > 0.001f) {
                return std::clamp(current.scrollOffset.y / range, 0.0f, 1.0f);
            }
            return 0.0f;
        }
        cursor = current.parent;
    }
    return 0.0f;
}

Style buildCombinedNodeStyle(std::span<const LayoutNode> nodes, size_t idx) {
    const LayoutNode& current = nodes[idx];
    const Style* defPtr = current.sharedDefaultStyle;
    if (!current.hasAncestorChildRules) {
        return defPtr != nullptr ? defPtr->mergedWith(current.declaredStyle) : current.declaredStyle;
    }
    Style combined = defPtr != nullptr ? *defPtr : Style();
    std::vector<NodeId> ancestors;
    NodeId cursor = current.parent;
    while (cursor != kInvalidNode) {
        ancestors.push_back(cursor);
        cursor = nodes[static_cast<size_t>(cursor)].parent;
    }
    for (auto it = ancestors.rbegin(); it != ancestors.rend(); ++it) {
        const LayoutNode& anc = nodes[static_cast<size_t>(*it)];
        if (anc.sharedDefaultStyle != nullptr && anc.sharedDefaultStyle->hasChildRules()) {
            combined = combined.mergedWith(anc.sharedDefaultStyle->childStyleFor(current.widgetType));
        }
        if (anc.declaredStyle.hasChildRules()) {
            combined = combined.mergedWith(anc.declaredStyle.childStyleFor(current.widgetType));
        }
    }
    return combined.mergedWith(current.declaredStyle);
}
}

void MotionEngine::clearTransitionTracks(NodeMotionState& state) {
    state.backgroundTrack.active = false;
    state.textColorTrack.active = false;
    state.borderColorTrack.active = false;
    state.opacityTrack.active = false;
    state.transformTrack.active = false;
    state.radiusTrack.active = false;
    state.widthTrack.active = false;
    state.heightTrack.active = false;
    state.layoutTrack.active = false;
}

MotionEngine::AnimatableValues MotionEngine::extractValues(const ComputedStyle& style) {
    AnimatableValues v;
    v.background = style.background;
    v.textColor = style.textColor;
    v.borderColor = style.borderColor;
    v.radii = style.radii;
    v.outerShadow = style.rare->outerShadow;
    v.opacity = style.opacity;
    v.translate = style.translate;
    v.scale = style.scale;
    v.rotateDegrees = style.rotateDegrees;
    return v;
}

void MotionEngine::writeValues(
    const AnimatableValues& values,
    ComputedStyle& outStyle,
    FrameArena& arena) {
    outStyle.background = values.background;
    outStyle.textColor = values.textColor;
    outStyle.borderColor = values.borderColor;
    outStyle.radii = values.radii;
    outStyle.applyAnimatedOuterShadow(values.outerShadow, &arena);
    outStyle.opacity = values.opacity;
    outStyle.translate = values.translate;
    outStyle.scale = values.scale;
    outStyle.rotateDegrees = values.rotateDegrees;
}

template <typename ResolveStyleFn>
void MotionEngine::stepImpl(
    std::span<LayoutNode> nodes,
    ResolveStyleFn&& resolveStyleFn,
    float deltaSeconds,
    uint64_t frameIndex,
    const Vec2& viewportSize,
    float rootFontSize,
    const StyleStore& store,
    bool isReducedMotion) {
    if (_motionArena.bytesUsed() > 0) {
        _motionArena.reset();
    }
    _hasActiveAnimations = false;
    for (size_t i = 0; i < nodes.size(); i++) {
        LayoutNode& node = nodes[i];
        if (node.stableKey == 0) {
            continue;
        }

        const Style& baseStyle = resolveStyleFn(i);
        Style flattenedStyle;
        StyleResolveContext stateEval;
        stateEval.parentSize = node.parent != kInvalidNode
            ? Vec2(
                nodes[static_cast<size_t>(node.parent)].contentBox.width,
                nodes[static_cast<size_t>(node.parent)].contentBox.height)
            : viewportSize;
        stateEval.viewportSize = viewportSize;
        stateEval.rootFontSize = rootFontSize;
        stateEval.store = &store;
        stateEval.containerWidth = stateEval.parentSize.x;
        stateEval.containerHeight = stateEval.parentSize.y;
        populateNodeResolveFlags(stateEval, node);
        const bool hasActiveConditional = ComputedStyle::hasActiveOverrides(baseStyle, stateEval);
        if (hasActiveConditional) {
            ComputedStyle::flattenActiveStates(baseStyle, stateEval, flattenedStyle);
        }
        const Style& effectiveStyle = hasActiveConditional ? flattenedStyle : baseStyle;
        const Style::RareData* rare = effectiveStyle.rareData();
        const bool hasTransitions = !isReducedMotion && rare != nullptr && !rare->transitions.empty();
        const bool hasStarting = !isReducedMotion && rare != nullptr && rare->startingStyle != nullptr;
        const bool hasLayoutTrans = !isReducedMotion && rare != nullptr && rare->layoutTransition.has_value() &&
            rare->layoutTransition->durationSeconds > 0.0f;
        const bool hasViewTrans = !isReducedMotion && rare != nullptr &&
            rare->viewTransitionName.has_value() && !rare->viewTransitionName->empty();
        const bool hasAnimation = rare != nullptr && rare->animation.has_value() &&
            rare->animation->frames != nullptr &&
            !rare->animation->frames->stops().empty() &&
            (rare->animation->scrollDriven ||
                (!isReducedMotion && rare->animation->durationSeconds > 0.0f));

        if (!hasTransitions && !hasAnimation && !hasStarting && !hasLayoutTrans && !hasViewTrans) {
            if (!_states.empty()) {
                if (NodeMotionState* existing = _states.find(node.stableKey)) {
                    existing->current = extractValues(node.computed);
                    existing->target = existing->current;
                    existing->currentSize = Vec2(node.borderBox.width, node.borderBox.height);
                    existing->targetSize = existing->currentSize;
                    existing->hasSizeBox = true;
                    clearTransitionTracks(*existing);
                    existing->keyframeElapsed = 0.0f;
                    existing->hasPostStepVisuals = false;
                    existing->previousLayoutBox = node.borderBox;
                    existing->hasLayoutBox = true;
                    existing->lastSeenFrame = frameIndex;
                }
            }
            continue;
        }

        NodeMotionState& state = _states[node.stableKey];
        const AnimatableValues desired = extractValues(node.computed);
        const Vec2 desiredSize(node.borderBox.width, node.borderBox.height);
        const float siblingDelay = computeSiblingDelay(
            nodes,
            i,
            rare->staggerSeconds.value_or(0.0f));

        const uint64_t viewTransHash = hasViewTrans
            ? hashViewTransitionName(*rare->viewTransitionName)
            : 0;
        const ViewTransitionSnapshot* handoffSnap = nullptr;
        if (hasViewTrans) {
            handoffSnap = _viewTransitions.find(viewTransHash);
        }

        if (!state.initialized) {
            state.initialized = true;
            state.lastSeenFrame = frameIndex;
            state.hasSizeBox = true;
            if (handoffSnap != nullptr &&
                handoffSnap->stableKey != node.stableKey &&
                frameIndex <= handoffSnap->lastSeenFrame + 2) {
                state.previousLayoutBox = handoffSnap->borderBox;
                state.hasLayoutBox = true;
            } else {
                state.previousLayoutBox = node.borderBox;
                state.hasLayoutBox = true;
            }

            if (hasStarting && (hasTransitions || !rare->transitions.empty())) {
                const ComputedStyle* parentComputed = node.parent != kInvalidNode
                    ? &nodes[static_cast<size_t>(node.parent)].computed
                    : nullptr;
                StyleResolveContext startEval;
                startEval.parentSize = node.parent != kInvalidNode
                    ? Vec2(
                        nodes[static_cast<size_t>(node.parent)].contentBox.width,
                        nodes[static_cast<size_t>(node.parent)].contentBox.height)
                    : viewportSize;
                startEval.viewportSize = viewportSize;
                startEval.rootFontSize = rootFontSize;
                startEval.store = &store;
                startEval.arena = &_motionArena;
                startEval.reducedMotion = isReducedMotion;
                populateNodeResolveFlags(startEval, node);

                const ComputedStyle startComputed = ComputedStyle::resolve(
                    effectiveStyle.mergedWith(*rare->startingStyle),
                    parentComputed,
                    startEval);
                const AnimatableValues startValues = extractValues(startComputed);
                const Vec2 startSize(
                    startComputed.width.value_or(desiredSize.x),
                    startComputed.height.value_or(desiredSize.y));
                state.current = startValues;
                state.start = startValues;
                state.target = startValues;
                state.currentSize = startSize;
                state.startSize = startSize;
                state.targetSize = startSize;
                applyTransitions(effectiveStyle, state, desired, desiredSize, deltaSeconds, siblingDelay);
                writeValues(state.current, node.computed, _motionArena);
            } else {
                state.current = desired;
                state.start = desired;
                state.target = desired;
                state.currentSize = desiredSize;
                state.startSize = desiredSize;
                state.targetSize = desiredSize;
            }
        } else {
            state.lastSeenFrame = frameIndex;
            if (!state.hasSizeBox) {
                state.currentSize = desiredSize;
                state.startSize = desiredSize;
                state.targetSize = desiredSize;
                state.hasSizeBox = true;
            }
            if (hasTransitions) {
                applyTransitions(effectiveStyle, state, desired, desiredSize, deltaSeconds, siblingDelay);
                writeValues(state.current, node.computed, _motionArena);
            } else {
                state.current = desired;
                state.target = desired;
                state.currentSize = desiredSize;
                state.targetSize = desiredSize;
                clearTransitionTracks(state);
            }
        }

        if (hasLayoutTrans || hasViewTrans) {
            applyLayoutTransition(effectiveStyle, state, node, deltaSeconds, isReducedMotion);
        } else {
            state.layoutTrack.active = false;
            state.previousLayoutBox = node.borderBox;
            state.hasLayoutBox = true;
        }
        if (hasViewTrans) {
            _viewTransitions[viewTransHash] = ViewTransitionSnapshot{node.borderBox, node.stableKey, frameIndex};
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
                nodes,
                i,
                effectiveStyle,
                parentComputed,
                parentSize,
                viewportSize,
                rootFontSize,
                store,
                state,
                node.computed,
                deltaSeconds);
        } else {
            state.keyframeElapsed = 0.0f;
        }

        state.postStepVisuals = extractValues(node.computed);
        state.hasPostStepVisuals = true;
        if (state.backgroundTrack.active ||
            state.textColorTrack.active ||
            state.borderColorTrack.active ||
            state.opacityTrack.active ||
            state.transformTrack.active ||
            state.radiusTrack.active ||
            state.widthTrack.active ||
            state.heightTrack.active ||
            state.layoutTrack.active) {
            _hasActiveAnimations = true;
        }
    }

    if (!_states.empty()) {
        _states.eraseIf([frameIndex](uint64_t, const NodeMotionState& st) {
            return frameIndex > st.lastSeenFrame + 2;
        });
    }
    if (!_viewTransitions.empty()) {
        _viewTransitions.eraseIf([frameIndex](uint64_t, const ViewTransitionSnapshot& snap) {
            return frameIndex > snap.lastSeenFrame + 2;
        });
    }
}

void MotionEngine::step(
    std::span<LayoutNode> nodes,
    float deltaSeconds,
    uint64_t frameIndex,
    const Vec2& viewportSize,
    float rootFontSize,
    const StyleStore& store,
    bool isReducedMotion) {
    Style scratchStyle;
    stepImpl(
        nodes,
        [&nodes, &scratchStyle](size_t idx) -> const Style& {
            scratchStyle = buildCombinedNodeStyle(nodes, idx);
            return scratchStyle;
        },
        deltaSeconds,
        frameIndex,
        viewportSize,
        rootFontSize,
        store,
        isReducedMotion);
}

void MotionEngine::step(
    LayoutEngine& layout,
    float deltaSeconds,
    uint64_t frameIndex,
    const Vec2& viewportSize,
    float rootFontSize,
    const StyleStore& store,
    bool isReducedMotion) {
    stepImpl(
        layout.nodesMutable(),
        [&layout](size_t idx) -> const Style& {
            return layout.effectiveStyle(static_cast<NodeId>(idx));
        },
        deltaSeconds,
        frameIndex,
        viewportSize,
        rootFontSize,
        store,
        isReducedMotion);
}

void MotionEngine::applyLayoutTransition(
    const Style& effectiveStyle,
    NodeMotionState& state,
    LayoutNode& node,
    float deltaSeconds,
    bool isReducedMotion) {
    const Style::RareData* rare = effectiveStyle.rareData();
    const bool hasLayout = rare != nullptr && rare->layoutTransition.has_value();
    const bool hasView = rare != nullptr && rare->viewTransitionName.has_value() && !rare->viewTransitionName->empty();
    if (isReducedMotion || (!hasLayout && !hasView)) {
        state.previousLayoutBox = node.borderBox;
        state.hasLayoutBox = true;
        return;
    }

    const float transitionDuration = hasLayout
        ? rare->layoutTransition->durationSeconds
        : 0.28f;
    const EasingCurve transitionCurve = hasLayout
        ? rare->layoutTransition->curve
        : EasingCurve(EasingKind::EaseOut);

    if (!state.hasLayoutBox) {
        state.previousLayoutBox = node.borderBox;
        state.hasLayoutBox = true;
        return;
    }

    const float dx = state.previousLayoutBox.x - node.borderBox.x;
    const float dy = state.previousLayoutBox.y - node.borderBox.y;
    if (std::fabs(dx) > 0.5f || std::fabs(dy) > 0.5f) {
        Vec2 currentOffset;
        if (state.layoutTrack.active) {
            const float eased = state.layoutTrack.curve.evaluate(
                state.layoutTrack.elapsed / state.layoutTrack.duration);
            currentOffset = lerpVec2(state.layoutOffsetStart, Vec2(0.0f, 0.0f), eased);
        }
        state.layoutOffsetStart = Vec2(dx + currentOffset.x, dy + currentOffset.y);
        state.layoutTrack.duration = transitionDuration;
        state.layoutTrack.curve = transitionCurve;
        state.layoutTrack.elapsed = 0.0f;
        state.layoutTrack.delayRemaining = 0.0f;
        state.layoutTrack.active = state.layoutTrack.duration > 0.0f;
    }
    state.previousLayoutBox = node.borderBox;

    if (state.layoutTrack.active) {
        state.layoutTrack.elapsed += deltaSeconds;
        if (state.layoutTrack.elapsed >= state.layoutTrack.duration) {
            state.layoutTrack.active = false;
        } else {
            const float eased = state.layoutTrack.curve.evaluate(
                state.layoutTrack.elapsed / state.layoutTrack.duration);
            const Vec2 deltaOffset = lerpVec2(state.layoutOffsetStart, Vec2(0.0f, 0.0f), eased);
            node.computed.translate.x += deltaOffset.x;
            node.computed.translate.y += deltaOffset.y;
        }
    }
}

void MotionEngine::applyTransitions(
    const Style& effectiveStyle,
    NodeMotionState& state,
    const AnimatableValues& desired,
    const Vec2& desiredSize,
    float deltaSeconds,
    float extraDelaySeconds) {
    auto updateChannel = [&](
        TransitionProperty prop,
        ChannelTrack& track,
        bool targetChanged,
        auto captureStart,
        auto interpolate,
        auto snap) {
        float duration = 0.0f;
        float specDelay = 0.0f;
        EasingCurve curve;
        const bool configured = findTransitionRule(effectiveStyle, prop, duration, curve, specDelay);
        if (!configured) {
            track.active = false;
            snap();
            return;
        }

        if (targetChanged) {
            captureStart();
            track.duration = duration;
            track.curve = curve;
            track.delayRemaining = specDelay + extraDelaySeconds;
            track.elapsed = 0.0f;
            track.active = true;
        }

        if (track.active) {
            float dtRemaining = deltaSeconds;
            if (track.delayRemaining > 0.0f) {
                if (dtRemaining <= track.delayRemaining) {
                    track.delayRemaining -= dtRemaining;
                    interpolate(0.0f);
                    return;
                }
                dtRemaining -= track.delayRemaining;
                track.delayRemaining = 0.0f;
            }
            track.elapsed += dtRemaining;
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
        desired.translate,
        desired.scale,
        desired.rotateDegrees);
    updateChannel(
        TransitionProperty::Transform,
        state.transformTrack,
        transformChanged,
        [&]() {
            state.start.translate = state.current.translate;
            state.start.scale = state.current.scale;
            state.start.rotateDegrees = state.current.rotateDegrees;
            state.target.translate = desired.translate;
            state.target.scale = desired.scale;
            state.target.rotateDegrees = desired.rotateDegrees;
        },
        [&](float t) {
            state.current.translate = lerpVec2(state.start.translate, state.target.translate, t);
            state.current.scale = lerpVec2(state.start.scale, state.target.scale, t);
            state.current.rotateDegrees = lerpScalar(
                state.start.rotateDegrees,
                state.target.rotateDegrees,
                t);
        },
        [&]() {
            state.current.translate = desired.translate;
            state.current.scale = desired.scale;
            state.current.rotateDegrees = desired.rotateDegrees;
            state.target.translate = desired.translate;
            state.target.scale = desired.scale;
            state.target.rotateDegrees = desired.rotateDegrees;
        });

    const bool radiusChanged = state.target.radii != desired.radii;
    updateChannel(
        TransitionProperty::Radius,
        state.radiusTrack,
        radiusChanged,
        [&]() {
            state.start.radii = state.current.radii;
            state.target.radii = desired.radii;
        },
        [&](float t) {
            state.current.radii = lerpRadii(state.start.radii, state.target.radii, t);
        },
        [&]() {
            state.current.radii = desired.radii;
            state.target.radii = desired.radii;
        });

    const bool widthChanged = std::fabs(state.targetSize.x - desiredSize.x) > 0.25f;
    updateChannel(
        TransitionProperty::Width,
        state.widthTrack,
        widthChanged,
        [&]() {
            state.startSize.x = state.currentSize.x;
            state.targetSize.x = desiredSize.x;
        },
        [&](float t) {
            state.currentSize.x = lerpScalar(state.startSize.x, state.targetSize.x, t);
        },
        [&]() {
            state.currentSize.x = desiredSize.x;
            state.targetSize.x = desiredSize.x;
        });

    const bool heightChanged = std::fabs(state.targetSize.y - desiredSize.y) > 0.25f;
    updateChannel(
        TransitionProperty::Height,
        state.heightTrack,
        heightChanged,
        [&]() {
            state.startSize.y = state.currentSize.y;
            state.targetSize.y = desiredSize.y;
        },
        [&](float t) {
            state.currentSize.y = lerpScalar(state.startSize.y, state.targetSize.y, t);
        },
        [&]() {
            state.currentSize.y = desiredSize.y;
            state.targetSize.y = desiredSize.y;
        });
}

bool MotionEngine::applyActiveSizeOverrides(std::span<LayoutNode> nodes) const {
    if (_states.empty()) {
        return false;
    }
    bool anyActive = false;
    for (LayoutNode& node : nodes) {
        if (node.stableKey == 0) {
            continue;
        }
        const NodeMotionState* st = _states.find(node.stableKey);
        if (st == nullptr || !st->hasSizeBox) {
            continue;
        }
        if (st->widthTrack.active && std::fabs(st->currentSize.x - node.borderBox.width) > 0.1f) {
            node.animatedWidth = std::max(0.0f, st->currentSize.x);
            anyActive = true;
        }
        if (st->heightTrack.active && std::fabs(st->currentSize.y - node.borderBox.height) > 0.1f) {
            node.animatedHeight = std::max(0.0f, st->currentSize.y);
            anyActive = true;
        }
    }
    return anyActive;
}

void MotionEngine::reapplyVisualValues(std::span<LayoutNode> nodes) {
    if (_states.empty()) {
        return;
    }
    for (LayoutNode& node : nodes) {
        if (node.stableKey == 0) {
            continue;
        }
        const NodeMotionState* st = _states.find(node.stableKey);
        if (st != nullptr && st->hasPostStepVisuals) {
            writeValues(st->postStepVisuals, node.computed, _motionArena);
        }
    }
}

void MotionEngine::applyKeyframeAnimation(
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
    float deltaSeconds) {
    const Style::RareData* rare = effectiveStyle.rareData();
    if (rare == nullptr || !rare->animation.has_value()) {
        return;
    }
    const Style::AnimationSpec& anim = *rare->animation;
    const auto& stops = anim.frames->stops();
    if (stops.empty() || (!anim.scrollDriven && anim.durationSeconds <= 0.0f)) {
        return;
    }

    float progress = 0.0f;
    if (anim.scrollDriven) {
        progress = computeScrollDrivenProgress(nodes, nodeIndex, anim.scrollRange);
    } else {
        const float delay = rare->animationDelaySeconds.value_or(0.0f);
        const AnimationDirection dir = rare->animationDirection.value_or(AnimationDirection::Normal);
        const AnimationFillMode fill = rare->animationFillMode.value_or(AnimationFillMode::Forwards);
        const float elapsedBefore = state.keyframeElapsed;
        state.keyframeElapsed += deltaSeconds;

        auto mapDirection = [dir](float rawU, int iterIndex) -> float {
            const bool isOdd = (iterIndex % 2) != 0;
            bool reversed = false;
            if (dir == AnimationDirection::Reverse) {
                reversed = true;
            } else if (dir == AnimationDirection::Alternate) {
                reversed = isOdd;
            } else if (dir == AnimationDirection::AlternateReverse) {
                reversed = !isOdd;
            }
            return reversed ? (1.0f - rawU) : rawU;
        };

        if (elapsedBefore < delay) {
            _hasActiveAnimations = true;
            if (fill != AnimationFillMode::Backwards && fill != AnimationFillMode::Both) {
                return;
            }
            progress = mapDirection(0.0f, 0);
        } else {
            const float activeElapsed = elapsedBefore - delay;
            if (anim.iterations == Infinite) {
                _hasActiveAnimations = true;
                const int iterIdx = static_cast<int>(std::floor(activeElapsed / anim.durationSeconds));
                const float rawU = std::fmod(activeElapsed, anim.durationSeconds) / anim.durationSeconds;
                progress = mapDirection(rawU, iterIdx);
            } else {
                const int iters = std::max(1, anim.iterations);
                const float maxTime = anim.durationSeconds * static_cast<float>(iters);
                if (activeElapsed >= maxTime) {
                    if (fill != AnimationFillMode::Forwards && fill != AnimationFillMode::Both) {
                        return;
                    }
                    progress = mapDirection(1.0f, iters - 1);
                } else {
                    _hasActiveAnimations = true;
                    const int iterIdx = static_cast<int>(std::floor(activeElapsed / anim.durationSeconds));
                    const float rawU = std::fmod(activeElapsed, anim.durationSeconds) / anim.durationSeconds;
                    progress = mapDirection(rawU, iterIdx);
                }
            }
        }
    }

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
    eval.arena = &_motionArena;
    populateNodeResolveFlags(eval, nodes[nodeIndex]);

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
    const Style::RareData* r1 = firstStop.frameStyle.rareData();
    const Style::RareData* r2 = secondStop.frameStyle.rareData();
    if ((r1 != nullptr && (r1->translateX.isSet() || r1->translateY.isSet())) ||
        (r2 != nullptr && (r2->translateX.isSet() || r2->translateY.isSet()))) {
        ioComputed.translate = lerpVec2(compA.translate, compB.translate, localT);
    }
    if ((r1 != nullptr && r1->scale.has_value()) || (r2 != nullptr && r2->scale.has_value())) {
        ioComputed.scale = lerpVec2(compA.scale, compB.scale, localT);
    }
    if ((r1 != nullptr && r1->rotateDegrees.has_value()) || (r2 != nullptr && r2->rotateDegrees.has_value())) {
        ioComputed.rotateDegrees = lerpScalar(compA.rotateDegrees, compB.rotateDegrees, localT);
    }
}

bool MotionEngine::hasActiveAnimations() const {
    return _hasActiveAnimations;
}
}
