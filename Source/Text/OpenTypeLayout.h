#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace holo {
struct OpenTypeGlyphRunItem {
    uint32_t glyphIndex = 0;
    uint32_t clusterByte = 0;
    uint8_t featureMask = 0;
    float xPlacementUnits = 0.0f;
    float yPlacementUnits = 0.0f;
    float xAdvanceDeltaUnits = 0.0f;
    float yAdvanceDeltaUnits = 0.0f;
    bool isMark = false;
};

constexpr uint8_t kFeatureIsol = 1u << 0;
constexpr uint8_t kFeatureInit = 1u << 1;
constexpr uint8_t kFeatureMedi = 1u << 2;
constexpr uint8_t kFeatureFina = 1u << 3;
constexpr uint8_t kFeatureAllPositionalMask = kFeatureIsol | kFeatureInit | kFeatureMedi | kFeatureFina;

constexpr uint32_t makeOpenTypeTag(char a, char b, char c, char d) {
    return (static_cast<uint32_t>(static_cast<uint8_t>(a)) << 24u) |
        (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 16u) |
        (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 8u) |
        static_cast<uint32_t>(static_cast<uint8_t>(d));
}

struct OpenTypeFeatureRequest {
    uint32_t tag = 0;
    uint8_t requiredMask = 0;
};

class OpenTypeLayout {
public:
    void clear();
    void load(
        std::span<const uint8_t> fontData,
        uint32_t gsubOffset,
        uint32_t gsubLength,
        uint32_t gposOffset,
        uint32_t gposLength,
        uint32_t gdefOffset,
        uint32_t gdefLength);

    bool hasGsub() const;
    bool hasGsubScript(uint32_t scriptTag) const;
    bool hasGpos() const;
    uint16_t glyphClass(uint32_t glyphIndex) const;
    bool isMarkGlyph(uint32_t glyphIndex) const;

    void applyGsub(
        uint32_t scriptTag,
        std::span<const OpenTypeFeatureRequest> features,
        std::vector<OpenTypeGlyphRunItem>& items) const;

    void applyGpos(
        uint32_t scriptTag,
        std::span<const OpenTypeFeatureRequest> features,
        std::vector<OpenTypeGlyphRunItem>& items) const;

private:
    struct FeatureLookupRef {
        uint32_t tag = 0;
        uint16_t lookupIndex = 0;
    };

    struct TableView {
        std::span<const uint8_t> bytes;
        uint16_t scriptListOffset = 0;
        uint16_t featureListOffset = 0;
        uint16_t lookupListOffset = 0;
        bool valid = false;
    };

    void parseHeader(std::span<const uint8_t> bytes, TableView& outView);
    void collectLookups(
        const TableView& view,
        uint32_t scriptTag,
        std::span<const OpenTypeFeatureRequest> features,
        std::vector<std::pair<uint16_t, uint8_t>>& outLookups) const;

    bool applyGsubLookup(
        uint16_t lookupIndex,
        uint8_t requiredMask,
        std::vector<OpenTypeGlyphRunItem>& items,
        int recursionDepth) const;
    bool applyGsubSubtable(
        size_t subtablePos,
        uint16_t lookupType,
        uint16_t lookupFlag,
        uint8_t requiredMask,
        size_t& cursor,
        std::vector<OpenTypeGlyphRunItem>& items,
        int recursionDepth) const;

    bool applyGposLookup(
        uint16_t lookupIndex,
        uint8_t requiredMask,
        std::vector<OpenTypeGlyphRunItem>& items,
        int recursionDepth) const;
    bool applyGposSubtable(
        size_t subtablePos,
        uint16_t lookupType,
        uint16_t lookupFlag,
        uint8_t requiredMask,
        size_t& cursor,
        std::vector<OpenTypeGlyphRunItem>& items,
        int recursionDepth) const;

    bool shouldSkipGlyph(uint16_t lookupFlag, const OpenTypeGlyphRunItem& item) const;
    int findPreviousNonSkipped(
        uint16_t lookupFlag,
        const std::vector<OpenTypeGlyphRunItem>& items,
        int startIdx) const;
    int findNextNonSkipped(
        uint16_t lookupFlag,
        const std::vector<OpenTypeGlyphRunItem>& items,
        size_t startIdx) const;

    std::span<const uint8_t> _fontData;
    TableView _gsub;
    TableView _gpos;
    std::span<const uint8_t> _gdef;
    uint16_t _gdefClassDefOffset = 0;
};
}
