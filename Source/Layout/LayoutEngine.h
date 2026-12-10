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
};

}
