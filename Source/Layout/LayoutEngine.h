#pragma once

#include "Geometry/Vec2.h"
#include "Layout/LayoutNode.h"
#include "Memory/FrameArena.h"
#include "Style/StyleStore.h"
#include "Text/FontAtlas.h"

#include <span>
#include <vector>

namespace holo {
class TextLayoutCache;

class LayoutEngine {
public:
    void clear();

    NodeId addNode(
        NodeId parent,
        WidgetType widgetType,
        const Style& declaredStyle,
        uint64_t stableKey = 0);
    NodeId addNode(
        NodeId parent,
        WidgetType widgetType,
        const Style& declaredStyle,
        uint64_t stableKey,
        const Style& defaultStyle);
    NodeId addNodeWithDefault(
        NodeId parent,
        WidgetType widgetType,
        const Style& declaredStyle,
        uint64_t stableKey,
        const Style& persistentDefaultStyle);

    LayoutNode& node(NodeId id);
    const LayoutNode& node(NodeId id) const;
    std::span<const LayoutNode> nodes() const;
    std::span<LayoutNode> nodesMutable();
    const Style& effectiveStyle(NodeId id);
    bool nodeAffectedByHover(NodeId id) const;
    bool hasScrollNodes() const;

    void compute(
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store,
        FontAtlas& fontAtlas,
        TextLayoutCache* textCache = nullptr,
        uint64_t frameIndex = 0);

private:
    struct SolveEnv {
        Vec2 viewportSize;
        float rootFontSize = 16.0f;
        const StyleStore* store = nullptr;
        FontAtlas* fontAtlas = nullptr;
        TextLayoutCache* textCache = nullptr;
        uint64_t frameIndex = 0;
    };

    struct TextMeasureEntry {
        bool isValid = false;
        float maxWidth = 0.0f;
        TextStyle style;
        Vec2 size;
    };

    struct ResolveState {
        bool isValid = false;
        bool dependsOnContainerSize = false;
        bool dependsOnParentWidth = false;
        bool dependsOnParentHeight = false;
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

    struct FlexItemScratch {
        NodeId id = kInvalidNode;
        float baseMain = 0.0f;
        float baseCross = 0.0f;
        float baseline = 0.0f;
        float resolvedMain = 0.0f;
        float resolvedCross = 0.0f;
        float marginMainStart = 0.0f;
        float marginMainEnd = 0.0f;
        float marginCrossStart = 0.0f;
        float marginCrossEnd = 0.0f;
        bool autoMainStart = false;
        bool autoMainEnd = false;
        bool autoCrossStart = false;
        bool autoCrossEnd = false;
        float grow = 0.0f;
        float shrink = 1.0f;
    };

    struct FlexLineScratch {
        size_t first = 0;
        size_t count = 0;
        float lineCrossSize = 0.0f;
        float lineMaxBaseline = 0.0f;
    };

    struct GridPlacementScratch {
        NodeId id = kInvalidNode;
        int colStart = 0;
        int colSpan = 1;
        int rowStart = 0;
        int rowSpan = 1;
        float cellWidth = 0.0f;
        Vec2 measured;
    };

    struct CachedStyleRef {
        enum Source : uint8_t {
            Uncached = 0,
            Declared,
            OwnedDefault,
            SharedDefault,
            Effective
        };
        Source source = Uncached;
    };

    const Style* resolveDefaultStylePtr(const LayoutNode& node) const;
    const Style& resolveCachedStyle(const CachedStyleRef& ref, size_t index) const;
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
    void layoutFlexChildren(NodeId parentId, size_t flowFirst, size_t flowCount, const SolveEnv& env);
    void layoutGridChildren(NodeId parentId, size_t flowFirst, size_t flowCount, const SolveEnv& env);
    void layoutAbsoluteChild(NodeId parentId, NodeId childId, const SolveEnv& env);
    void applyScrollAndPropagateOffset(NodeId id, const Vec2& delta, const Rect& activeClip, bool parentClipped);
    void shiftSubtree(NodeId id, const Vec2& delta, bool shiftOwnClip = false);
    void applyAnchorPositioning(const Vec2& viewportSize);

    std::vector<LayoutNode> _nodes;
    size_t _nodeCount = 0;
    std::vector<Style> _ownedDefaultStyles;
    std::vector<Style> _effectiveStyles;
    std::vector<CachedStyleRef> _effectiveStylePtrs;
    std::vector<TextMeasureEntry> _textMeasures;
    std::vector<ResolveState> _resolveStates;
    std::vector<MeasureEntry> _measureEntries;

    std::vector<NodeId> _scratchAncestors;
    std::vector<Vec2> _scratchChildOuters;
    std::vector<int> _scratchChildColSpans;
    std::vector<NodeId> _scratchFlowChildren;
    std::vector<NodeId> _scratchAbsoluteChildren;
    std::vector<FlexItemScratch> _scratchFlexItems;
    std::vector<FlexLineScratch> _scratchFlexLines;
    std::vector<uint8_t> _scratchFlexFrozen;
    std::vector<GridTrack> _scratchGridTracks;
    std::vector<float> _scratchGridOffsets;
    std::vector<float> _scratchGridWidths;
    std::vector<uint8_t> _scratchGridOccupied;
    std::vector<GridPlacementScratch> _scratchGridPlacements;
    std::vector<float> _scratchGridRowHeights;
    std::vector<float> _scratchGridRowOffsets;
    std::vector<std::pair<std::string_view, Rect>> _scratchAnchors;
    FrameArena _rareArena{16384};
    std::vector<GridTemplate> _gridTemplates;
    size_t _gridTemplateCount = 0;
    bool _hasAnchorCandidates = false;
    bool _hasScrollNodes = false;
};
}
