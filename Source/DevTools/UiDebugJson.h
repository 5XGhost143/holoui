#pragma once

#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Style/ComputedStyle.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace holo {
class Context;

inline constexpr uint64_t kDevToolsInternalRootKey = 0xD3B670015011A7E1ULL;

struct UiDebugOptions {
    bool includeTree = true;
    bool includeStyles = true;
    bool includeTheme = true;
    bool includeAnomalies = true;
    bool includeDrawSummary = true;
    uint64_t selectedNodeKey = 0;
    int maxTreeDepth = 32;
};

struct UiLayoutAnomaly {
    std::string code;
    uint64_t stableKey = 0;
    uint32_t nodeIndex = 0;
    std::string widgetType;
    std::string label;
    Rect bounds;
    std::string detail;
};

struct UiDebugNodeSummary {
    uint64_t stableKey = 0;
    uint32_t nodeIndex = 0;
    std::string widgetType;
    std::string label;
    Rect borderBox;
    bool visible = true;
    bool hovered = false;
    bool focused = false;
    bool active = false;
    bool clipped = false;
};

struct UiDebugNodeCache {
    uint64_t stableKey = 0;
    int32_t parentIndex = -1;
    uint32_t nodeIndex = 0;
    int depth = 0;
    std::string widgetType;
    std::string label;
    Rect borderBox;
    Rect contentBox;
    Rect clipBox;
    bool hasClip = false;
    EdgeValues margin;
    EdgeValues padding;
    std::string layoutTag;
    bool visible = true;
    bool hovered = false;
    bool focused = false;
    bool active = false;
    bool clipped = false;
    bool pointerEvents = true;
    float fontSize = 14.0f;
    float opacity = 1.0f;
    Vec2 contentExtent;
    Vec2 maxScroll;
    std::string bgHex;
    std::string colorHex;
};

class UiDebugSession {
public:
    void reset();

    uint64_t lastFrameIndex = 0;
    std::unordered_map<uint64_t, UiDebugNodeSummary> previousNodes;
    std::vector<UiLayoutAnomaly> previousAnomalies;
    float previousViewportW = 0.0f;
    float previousViewportH = 0.0f;
    float previousScale = 0.0f;
};

class UiDebugJson {
public:
    static std::vector<UiLayoutAnomaly> detectAnomalies(const Context& ctx);
    static void captureNodeCache(const Context& ctx, std::vector<UiDebugNodeCache>& outNodes);
    static std::string exportSnapshot(
        const Context& ctx,
        const UiDebugOptions& options = UiDebugOptions());
    static std::string exportAnomaliesOnly(const Context& ctx);
    static std::string exportDiff(const Context& ctx, UiDebugSession& session);
    static const char* widgetTypeName(int widgetTypeValue);
};
}
