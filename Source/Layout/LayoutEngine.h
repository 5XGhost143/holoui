#pragma once

#include "Geometry/Vec2.h"
#include "Layout/LayoutNode.h"
#include "Style/StyleStore.h"
#include "Text/FontAtlas.h"

#include <span>
#include <vector>

namespace holo {

class LayoutEngine {
public:
    void clear();

    NodeId addNode(
        NodeId parent,
        WidgetType widgetType,
        const Style& declaredStyle,
        uint64_t stableKey = 0,
        const Style& defaultStyle = Style());

    LayoutNode& node(NodeId id);
    const LayoutNode& node(NodeId id) const;
    std::span<const LayoutNode> nodes() const;
    std::span<LayoutNode> nodesMutable();

    void compute(
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store,
        FontAtlas& fontAtlas);

private:
    struct SolveEnv {
        Vec2 viewportSize;
        float rootFontSize = 16.0f;
        const StyleStore* store = nullptr;
        FontAtlas* fontAtlas = nullptr;
    };

    struct TextMeasureEntry {
        bool isValid = false;
        float maxWidth = 0.0f;
        TextStyle style;
        Vec2 size;
    };

    struct ResolveState {
        bool isValid = false;
        Vec2 parentSize;
        float containerWidth = 0.0f;
        float containerHeight = 0.0f;
        uint32_t parentEpoch = 0;
        uint32_t epoch = 0;
    };

    struct MeasureEntry {
        bool isValid = false;
        float availableWidth = 0.0f;
        float availableHeight = 0.0f;
        uint32_t epoch = 0;
        Vec2 size;
    };

    const Style& effectiveDeclaration(NodeId id);
    Vec2 measureText(NodeId id, float maxWidth, const SolveEnv& env);
    Vec2 computeIntrinsicBorderSize(
        NodeId id,
        float availableWidth,
        float availableHeight,
        const SolveEnv& env);

    void resolveNodeStyle(
        NodeId id,
        const Vec2& parentContentSize,
        float containerWidth,
        float containerHeight,
        const SolveEnv& env);
    Vec2 measureIntrinsicBorderSize(
        NodeId id,
        float availableWidth,
        float availableHeight,
        const SolveEnv& env);

    void layoutSubtree(NodeId id, const Rect& assignedBorderBox, const SolveEnv& env);
    void layoutFlexChildren(NodeId parentId, const std::vector<NodeId>& flowChildren, const SolveEnv& env);
    void layoutGridChildren(NodeId parentId, const std::vector<NodeId>& flowChildren, const SolveEnv& env);
    void layoutAbsoluteChild(NodeId parentId, NodeId childId, const SolveEnv& env);
    void applyScrollAndPropagateOffset(NodeId id, const Vec2& delta, const Rect& activeClip, bool parentClipped);

    std::vector<LayoutNode> _nodes;
    std::vector<Style> _effectiveStyles;
    std::vector<uint8_t> _hasEffectiveStyle;
    std::vector<TextMeasureEntry> _textMeasures;
    std::vector<ResolveState> _resolveStates;
    std::vector<MeasureEntry> _measureEntries;
};

}
