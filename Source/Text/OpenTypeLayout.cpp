#include "Text/OpenTypeLayout.h"

#include <algorithm>
#include <array>

namespace holo {
namespace {
constexpr int kMaxShapingRecursion = 8;
constexpr size_t kMaxShapedRunGlyphs = 32768u;
constexpr uint16_t kLookupFlagIgnoreBase = 0x0002u;
constexpr uint16_t kLookupFlagIgnoreLigature = 0x0004u;
constexpr uint16_t kLookupFlagIgnoreMarks = 0x0008u;

uint16_t readBeU16(std::span<const uint8_t> buf, size_t offset) {
    if (offset > buf.size() || buf.size() - offset < 2u) {
        return 0;
    }
    return static_cast<uint16_t>((static_cast<uint16_t>(buf[offset]) << 8u) | buf[offset + 1u]);
}

int16_t readBeS16(std::span<const uint8_t> buf, size_t offset) {
    return static_cast<int16_t>(readBeU16(buf, offset));
}

uint32_t readBeU32(std::span<const uint8_t> buf, size_t offset) {
    if (offset > buf.size() || buf.size() - offset < 4u) {
        return 0;
    }
    return (static_cast<uint32_t>(buf[offset]) << 24u) |
        (static_cast<uint32_t>(buf[offset + 1u]) << 16u) |
        (static_cast<uint32_t>(buf[offset + 2u]) << 8u) |
        static_cast<uint32_t>(buf[offset + 3u]);
}

int32_t lookupCoverage(std::span<const uint8_t> buf, size_t covOffset, uint32_t glyphId) {
    if (covOffset == 0 || covOffset + 4u > buf.size()) {
        return -1;
    }
    const uint16_t format = readBeU16(buf, covOffset);
    const uint16_t count = readBeU16(buf, covOffset + 2u);
    if (format == 1u) {
        if (covOffset + 4u + static_cast<size_t>(count) * 2u > buf.size()) {
            return -1;
        }
        size_t lo = 0;
        size_t hi = count;
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2u;
            const uint16_t g = readBeU16(buf, covOffset + 4u + mid * 2u);
            if (g < glyphId) {
                lo = mid + 1u;
            } else if (g > glyphId) {
                hi = mid;
            } else {
                return static_cast<int32_t>(mid);
            }
        }
        return -1;
    }
    if (format == 2u) {
        if (covOffset + 4u + static_cast<size_t>(count) * 6u > buf.size()) {
            return -1;
        }
        size_t lo = 0;
        size_t hi = count;
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2u;
            const size_t rec = covOffset + 4u + mid * 6u;
            const uint16_t startG = readBeU16(buf, rec);
            const uint16_t endG = readBeU16(buf, rec + 2u);
            if (glyphId < startG) {
                hi = mid;
            } else if (glyphId > endG) {
                lo = mid + 1u;
            } else {
                const uint16_t startCov = readBeU16(buf, rec + 4u);
                return static_cast<int32_t>(startCov) + static_cast<int32_t>(glyphId - startG);
            }
        }
    }
    return -1;
}

uint16_t lookupClassDef(std::span<const uint8_t> buf, size_t classOffset, uint32_t glyphId) {
    if (classOffset == 0 || classOffset + 4u > buf.size()) {
        return 0;
    }
    const uint16_t format = readBeU16(buf, classOffset);
    if (format == 1u) {
        if (classOffset + 6u > buf.size()) {
            return 0;
        }
        const uint16_t startG = readBeU16(buf, classOffset + 2u);
        const uint16_t count = readBeU16(buf, classOffset + 4u);
        if (glyphId < startG || glyphId - startG >= count) {
            return 0;
        }
        const size_t entryOff = classOffset + 6u + static_cast<size_t>(glyphId - startG) * 2u;
        return readBeU16(buf, entryOff);
    }
    if (format == 2u) {
        const uint16_t rangeCount = readBeU16(buf, classOffset + 2u);
        if (classOffset + 4u + static_cast<size_t>(rangeCount) * 6u > buf.size()) {
            return 0;
        }
        size_t lo = 0;
        size_t hi = rangeCount;
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2u;
            const size_t rec = classOffset + 4u + mid * 6u;
            const uint16_t startG = readBeU16(buf, rec);
            const uint16_t endG = readBeU16(buf, rec + 2u);
            if (glyphId < startG) {
                hi = mid;
            } else if (glyphId > endG) {
                lo = mid + 1u;
            } else {
                return readBeU16(buf, rec + 4u);
            }
        }
    }
    return 0;
}

size_t valueRecordByteSize(uint16_t valueFormat) {
    size_t fields = 0;
    for (uint16_t bit = 0; bit < 8u; bit++) {
        if ((valueFormat & (1u << bit)) != 0u) {
            fields += 1u;
        }
    }
    return fields * 2u;
}

struct ValueRecordAdjustment {
    int16_t xPlacement = 0;
    int16_t yPlacement = 0;
    int16_t xAdvance = 0;
    int16_t yAdvance = 0;
};

ValueRecordAdjustment readValueRecord(
    std::span<const uint8_t> buf,
    size_t offset,
    uint16_t valueFormat) {
    ValueRecordAdjustment out;
    size_t cursor = offset;
    if ((valueFormat & 0x0001u) != 0u) {
        out.xPlacement = readBeS16(buf, cursor);
        cursor += 2u;
    }
    if ((valueFormat & 0x0002u) != 0u) {
        out.yPlacement = readBeS16(buf, cursor);
        cursor += 2u;
    }
    if ((valueFormat & 0x0004u) != 0u) {
        out.xAdvance = readBeS16(buf, cursor);
        cursor += 2u;
    }
    if ((valueFormat & 0x0008u) != 0u) {
        out.yAdvance = readBeS16(buf, cursor);
    }
    return out;
}

void applyValueAdjustment(OpenTypeGlyphRunItem& item, const ValueRecordAdjustment& adj) {
    item.xPlacementUnits += static_cast<float>(adj.xPlacement);
    item.yPlacementUnits += static_cast<float>(adj.yPlacement);
    item.xAdvanceDeltaUnits += static_cast<float>(adj.xAdvance);
    item.yAdvanceDeltaUnits += static_cast<float>(adj.yAdvance);
}

bool readAnchorPoint(std::span<const uint8_t> buf, size_t anchorOffset, int16_t& outX, int16_t& outY) {
    if (anchorOffset == 0 || anchorOffset + 6u > buf.size()) {
        return false;
    }
    outX = readBeS16(buf, anchorOffset + 2u);
    outY = readBeS16(buf, anchorOffset + 4u);
    return true;
}

bool lookupFeatureIndexEnabled(
    std::span<const OpenTypeFeatureRequest> requests,
    uint32_t tag,
    uint8_t& outMask) {
    for (const OpenTypeFeatureRequest& req : requests) {
        if (req.tag == tag) {
            outMask = req.requiredMask;
            return true;
        }
    }
    return false;
}
}

void OpenTypeLayout::clear() {
    _fontData = {};
    _gsub = TableView{};
    _gpos = TableView{};
    _gdef = {};
    _gdefClassDefOffset = 0;
}

void OpenTypeLayout::load(
    std::span<const uint8_t> fontData,
    uint32_t gsubOffset,
    uint32_t gsubLength,
    uint32_t gposOffset,
    uint32_t gposLength,
    uint32_t gdefOffset,
    uint32_t gdefLength) {
    clear();
    _fontData = fontData;

    if (gsubOffset > 0u && gsubLength >= 10u &&
        static_cast<size_t>(gsubOffset) + gsubLength <= fontData.size()) {
        parseHeader(fontData.subspan(gsubOffset, gsubLength), _gsub);
    }
    if (gposOffset > 0u && gposLength >= 10u &&
        static_cast<size_t>(gposOffset) + gposLength <= fontData.size()) {
        parseHeader(fontData.subspan(gposOffset, gposLength), _gpos);
    }
    if (gdefOffset > 0u && gdefLength >= 12u &&
        static_cast<size_t>(gdefOffset) + gdefLength <= fontData.size()) {
        _gdef = fontData.subspan(gdefOffset, gdefLength);
        _gdefClassDefOffset = readBeU16(_gdef, 4u);
    }
}

bool OpenTypeLayout::hasGsub() const {
    return _gsub.valid;
}

bool OpenTypeLayout::hasGsubScript(uint32_t scriptTag) const {
    if (!_gsub.valid) {
        return false;
    }
    const auto buf = _gsub.bytes;
    const size_t slOff = _gsub.scriptListOffset;
    if (slOff + 2u > buf.size()) {
        return false;
    }
    const uint16_t scriptCount = readBeU16(buf, slOff);
    if (slOff + 2u + static_cast<size_t>(scriptCount) * 6u > buf.size()) {
        return false;
    }
    for (uint16_t i = 0; i < scriptCount; i++) {
        const size_t rec = slOff + 2u + static_cast<size_t>(i) * 6u;
        if (readBeU32(buf, rec) == scriptTag) {
            return true;
        }
    }
    return false;
}

bool OpenTypeLayout::hasGpos() const {
    return _gpos.valid;
}

uint16_t OpenTypeLayout::glyphClass(uint32_t glyphIndex) const {
    if (_gdef.empty() || _gdefClassDefOffset == 0u) {
        return 0;
    }
    return lookupClassDef(_gdef, _gdefClassDefOffset, glyphIndex);
}

bool OpenTypeLayout::isMarkGlyph(uint32_t glyphIndex) const {
    return glyphClass(glyphIndex) == 3u;
}

void OpenTypeLayout::parseHeader(std::span<const uint8_t> bytes, TableView& outView) {
    outView.bytes = bytes;
    if (bytes.size() < 10u) {
        return;
    }
    const uint16_t major = readBeU16(bytes, 0u);
    if (major != 1u) {
        return;
    }
    outView.scriptListOffset = readBeU16(bytes, 4u);
    outView.featureListOffset = readBeU16(bytes, 6u);
    outView.lookupListOffset = readBeU16(bytes, 8u);
    outView.valid = outView.scriptListOffset < bytes.size() &&
        outView.featureListOffset < bytes.size() &&
        outView.lookupListOffset < bytes.size();
}

void OpenTypeLayout::collectLookups(
    const TableView& view,
    uint32_t scriptTag,
    std::span<const OpenTypeFeatureRequest> features,
    std::vector<std::pair<uint16_t, uint8_t>>& outLookups) const {
    outLookups.clear();
    if (!view.valid || features.empty()) {
        return;
    }

    const auto buf = view.bytes;
    const size_t slOff = view.scriptListOffset;
    const uint16_t scriptCount = readBeU16(buf, slOff);
    if (slOff + 2u + static_cast<size_t>(scriptCount) * 6u > buf.size()) {
        return;
    }

    size_t chosenScriptOff = 0;
    size_t dfltScriptOff = 0;
    size_t latnScriptOff = 0;
    constexpr uint32_t kDfltTag = makeOpenTypeTag('D', 'F', 'L', 'T');
    constexpr uint32_t kLatnTag = makeOpenTypeTag('l', 'a', 't', 'n');

    for (uint16_t i = 0; i < scriptCount; i++) {
        const size_t rec = slOff + 2u + static_cast<size_t>(i) * 6u;
        const uint32_t tag = readBeU32(buf, rec);
        const uint16_t rel = readBeU16(buf, rec + 4u);
        const size_t absOff = slOff + rel;
        if (absOff >= buf.size()) {
            continue;
        }
        if (tag == scriptTag) {
            chosenScriptOff = absOff;
            break;
        }
        if (tag == kDfltTag) {
            dfltScriptOff = absOff;
        } else if (tag == kLatnTag) {
            latnScriptOff = absOff;
        }
    }
    if (chosenScriptOff == 0) {
        chosenScriptOff = dfltScriptOff != 0 ? dfltScriptOff : latnScriptOff;
    }

    const size_t flOff = view.featureListOffset;
    const uint16_t featureCount = readBeU16(buf, flOff);
    if (flOff + 2u + static_cast<size_t>(featureCount) * 6u > buf.size()) {
        return;
    }

    std::vector<uint16_t> scriptFeatureIndices;
    if (chosenScriptOff != 0 && chosenScriptOff + 4u <= buf.size()) {
        const uint16_t defLangRel = readBeU16(buf, chosenScriptOff);
        if (defLangRel != 0u && chosenScriptOff + defLangRel + 6u <= buf.size()) {
            const size_t langOff = chosenScriptOff + defLangRel;
            const uint16_t reqIdx = readBeU16(buf, langOff + 2u);
            if (reqIdx != 0xFFFFu) {
                scriptFeatureIndices.push_back(reqIdx);
            }
            const uint16_t fCount = readBeU16(buf, langOff + 4u);
            for (uint16_t fi = 0; fi < fCount; fi++) {
                if (langOff + 6u + static_cast<size_t>(fi) * 2u + 2u <= buf.size()) {
                    scriptFeatureIndices.push_back(readBeU16(buf, langOff + 6u + static_cast<size_t>(fi) * 2u));
                }
            }
        }
    }

    auto appendFeatureLookups = [&](uint16_t featIndex, uint8_t reqMask) {
        if (featIndex >= featureCount) {
            return;
        }
        const size_t fRec = flOff + 2u + static_cast<size_t>(featIndex) * 6u;
        const size_t featTable = flOff + readBeU16(buf, fRec + 4u);
        if (featTable + 4u > buf.size()) {
            return;
        }
        const uint16_t lookupCount = readBeU16(buf, featTable + 2u);
        if (featTable + 4u + static_cast<size_t>(lookupCount) * 2u > buf.size()) {
            return;
        }
        for (uint16_t li = 0; li < lookupCount; li++) {
            const uint16_t lookupIdx = readBeU16(buf, featTable + 4u + static_cast<size_t>(li) * 2u);
            outLookups.emplace_back(lookupIdx, reqMask);
        }
    };

    if (!scriptFeatureIndices.empty()) {
        for (const OpenTypeFeatureRequest& req : features) {
            for (uint16_t fIdx : scriptFeatureIndices) {
                if (fIdx < featureCount) {
                    const uint32_t tag = readBeU32(buf, flOff + 2u + static_cast<size_t>(fIdx) * 6u);
                    if (tag == req.tag) {
                        appendFeatureLookups(fIdx, req.requiredMask);
                    }
                }
            }
        }
    } else {
        for (uint16_t fIdx = 0; fIdx < featureCount; fIdx++) {
            const uint32_t tag = readBeU32(buf, flOff + 2u + static_cast<size_t>(fIdx) * 6u);
            uint8_t reqMask = 0;
            if (lookupFeatureIndexEnabled(features, tag, reqMask)) {
                appendFeatureLookups(fIdx, reqMask);
            }
        }
    }
}

bool OpenTypeLayout::shouldSkipGlyph(uint16_t lookupFlag, const OpenTypeGlyphRunItem& item) const {
    if (lookupFlag == 0u) {
        return false;
    }
    const uint16_t cls = glyphClass(item.glyphIndex);
    if ((lookupFlag & kLookupFlagIgnoreBase) != 0u && cls == 1u) {
        return true;
    }
    if ((lookupFlag & kLookupFlagIgnoreLigature) != 0u && cls == 2u) {
        return true;
    }
    if ((lookupFlag & kLookupFlagIgnoreMarks) != 0u && (cls == 3u || item.isMark)) {
        return true;
    }
    return false;
}

int OpenTypeLayout::findPreviousNonSkipped(
    uint16_t lookupFlag,
    const std::vector<OpenTypeGlyphRunItem>& items,
    int startIdx) const {
    for (int i = startIdx; i >= 0; i--) {
        if (!shouldSkipGlyph(lookupFlag, items[static_cast<size_t>(i)])) {
            return i;
        }
    }
    return -1;
}

int OpenTypeLayout::findNextNonSkipped(
    uint16_t lookupFlag,
    const std::vector<OpenTypeGlyphRunItem>& items,
    size_t startIdx) const {
    for (size_t i = startIdx; i < items.size(); i++) {
        if (!shouldSkipGlyph(lookupFlag, items[i])) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void OpenTypeLayout::applyGsub(
    uint32_t scriptTag,
    std::span<const OpenTypeFeatureRequest> features,
    std::vector<OpenTypeGlyphRunItem>& items) const {
    if (!_gsub.valid || items.empty()) {
        return;
    }
    std::vector<std::pair<uint16_t, uint8_t>> lookups;
    collectLookups(_gsub, scriptTag, features, lookups);
    for (const auto& [lookupIdx, reqMask] : lookups) {
        applyGsubLookup(lookupIdx, reqMask, items, 0);
    }
    for (OpenTypeGlyphRunItem& item : items) {
        if (isMarkGlyph(item.glyphIndex)) {
            item.isMark = true;
        }
    }
}

void OpenTypeLayout::applyGpos(
    uint32_t scriptTag,
    std::span<const OpenTypeFeatureRequest> features,
    std::vector<OpenTypeGlyphRunItem>& items) const {
    if (!_gpos.valid || items.empty()) {
        return;
    }
    std::vector<std::pair<uint16_t, uint8_t>> lookups;
    collectLookups(_gpos, scriptTag, features, lookups);
    for (const auto& [lookupIdx, reqMask] : lookups) {
        applyGposLookup(lookupIdx, reqMask, items, 0);
    }
}

bool OpenTypeLayout::applyGsubLookup(
    uint16_t lookupIndex,
    uint8_t requiredMask,
    std::vector<OpenTypeGlyphRunItem>& items,
    int recursionDepth) const {
    if (recursionDepth >= kMaxShapingRecursion || !_gsub.valid) {
        return false;
    }
    const auto buf = _gsub.bytes;
    const size_t llOff = _gsub.lookupListOffset;
    const uint16_t lookupCount = readBeU16(buf, llOff);
    if (lookupIndex >= lookupCount) {
        return false;
    }
    const uint16_t rel = readBeU16(buf, llOff + 2u + static_cast<size_t>(lookupIndex) * 2u);
    const size_t lookupOff = llOff + rel;
    if (lookupOff + 6u > buf.size()) {
        return false;
    }
    const uint16_t lookupType = readBeU16(buf, lookupOff);
    const uint16_t lookupFlag = readBeU16(buf, lookupOff + 2u);
    const uint16_t subtableCount = readBeU16(buf, lookupOff + 4u);
    if (lookupOff + 6u + static_cast<size_t>(subtableCount) * 2u > buf.size()) {
        return false;
    }

    bool anyApplied = false;
    for (size_t i = 0; i < items.size();) {
        if (items.size() > kMaxShapedRunGlyphs) {
            break;
        }
        if (requiredMask != 0u && (items[i].featureMask & requiredMask) == 0u) {
            i += 1u;
            continue;
        }
        if (shouldSkipGlyph(lookupFlag, items[i])) {
            i += 1u;
            continue;
        }
        bool matched = false;
        for (uint16_t si = 0; si < subtableCount; si++) {
            const uint16_t subRel = readBeU16(buf, lookupOff + 6u + static_cast<size_t>(si) * 2u);
            const size_t subOff = lookupOff + subRel;
            if (applyGsubSubtable(subOff, lookupType, lookupFlag, requiredMask, i, items, recursionDepth)) {
                matched = true;
                anyApplied = true;
                break;
            }
        }
        if (!matched) {
            i += 1u;
        }
    }
    return anyApplied;
}

bool OpenTypeLayout::applyGsubSubtable(
    size_t subtablePos,
    uint16_t lookupType,
    uint16_t lookupFlag,
    uint8_t requiredMask,
    size_t& cursor,
    std::vector<OpenTypeGlyphRunItem>& items,
    int recursionDepth) const {
    const auto buf = _gsub.bytes;
    if (subtablePos + 4u > buf.size() || cursor >= items.size()) {
        return false;
    }

    if (lookupType == 7u) {
        if (subtablePos + 8u > buf.size()) {
            return false;
        }
        const uint16_t extType = readBeU16(buf, subtablePos + 2u);
        const uint32_t extOff = readBeU32(buf, subtablePos + 4u);
        return extType != 7u && applyGsubSubtable(
            subtablePos + extOff,
            extType,
            lookupFlag,
            requiredMask,
            cursor,
            items,
            recursionDepth);
    }

    const uint16_t format = readBeU16(buf, subtablePos);
    const uint16_t covRel = readBeU16(buf, subtablePos + 2u);
    const int32_t covIdx = lookupCoverage(buf, subtablePos + covRel, items[cursor].glyphIndex);

    if (lookupType == 1u) {
        if (covIdx < 0) {
            return false;
        }
        if (format == 1u && subtablePos + 6u <= buf.size()) {
            const int16_t delta = readBeS16(buf, subtablePos + 4u);
            items[cursor].glyphIndex = static_cast<uint32_t>(
                static_cast<int32_t>(items[cursor].glyphIndex) + delta) & 0xFFFFu;
            cursor += 1u;
            return true;
        }
        if (format == 2u && subtablePos + 6u <= buf.size()) {
            const uint16_t gCount = readBeU16(buf, subtablePos + 4u);
            if (covIdx < gCount && subtablePos + 6u + static_cast<size_t>(covIdx) * 2u + 2u <= buf.size()) {
                items[cursor].glyphIndex = readBeU16(buf, subtablePos + 6u + static_cast<size_t>(covIdx) * 2u);
                cursor += 1u;
                return true;
            }
        }
        return false;
    }

    if (lookupType == 2u && format == 1u) {
        if (covIdx < 0 || subtablePos + 6u > buf.size()) {
            return false;
        }
        const uint16_t seqCount = readBeU16(buf, subtablePos + 4u);
        if (covIdx >= seqCount) {
            return false;
        }
        const uint16_t seqRel = readBeU16(buf, subtablePos + 6u + static_cast<size_t>(covIdx) * 2u);
        const size_t seqOff = subtablePos + seqRel;
        if (seqOff + 2u > buf.size()) {
            return false;
        }
        const uint16_t gCount = readBeU16(buf, seqOff);
        if (gCount == 0u || seqOff + 2u + static_cast<size_t>(gCount) * 2u > buf.size()) {
            return false;
        }
        const OpenTypeGlyphRunItem proto = items[cursor];
        items[cursor].glyphIndex = readBeU16(buf, seqOff + 2u);
        std::vector<OpenTypeGlyphRunItem> extra;
        extra.reserve(gCount - 1u);
        for (uint16_t gi = 1u; gi < gCount; gi++) {
            OpenTypeGlyphRunItem next = proto;
            next.glyphIndex = readBeU16(buf, seqOff + 2u + static_cast<size_t>(gi) * 2u);
            extra.push_back(next);
        }
        if (!extra.empty()) {
            items.insert(items.begin() + static_cast<ptrdiff_t>(cursor + 1u), extra.begin(), extra.end());
        }
        cursor += gCount;
        return true;
    }

    if (lookupType == 3u && format == 1u) {
        if (covIdx < 0 || subtablePos + 6u > buf.size()) {
            return false;
        }
        const uint16_t altSetCount = readBeU16(buf, subtablePos + 4u);
        if (covIdx >= altSetCount) {
            return false;
        }
        const size_t altSetOff = subtablePos + readBeU16(buf, subtablePos + 6u + static_cast<size_t>(covIdx) * 2u);
        if (altSetOff + 4u > buf.size() || readBeU16(buf, altSetOff) == 0u) {
            return false;
        }
        items[cursor].glyphIndex = readBeU16(buf, altSetOff + 2u);
        cursor += 1u;
        return true;
    }

    if (lookupType == 4u && format == 1u) {
        if (covIdx < 0 || subtablePos + 6u > buf.size()) {
            return false;
        }
        const uint16_t setCount = readBeU16(buf, subtablePos + 4u);
        if (covIdx >= setCount) {
            return false;
        }
        const size_t setOff = subtablePos + readBeU16(buf, subtablePos + 6u + static_cast<size_t>(covIdx) * 2u);
        if (setOff + 2u > buf.size()) {
            return false;
        }
        const uint16_t ligCount = readBeU16(buf, setOff);
        std::array<size_t, 16> matchedIndices{};
        for (uint16_t li = 0; li < ligCount; li++) {
            const uint16_t ligRel = readBeU16(buf, setOff + 2u + static_cast<size_t>(li) * 2u);
            const size_t ligOff = setOff + ligRel;
            if (ligOff + 4u > buf.size()) {
                continue;
            }
            const uint16_t ligGlyph = readBeU16(buf, ligOff);
            const uint16_t compCount = readBeU16(buf, ligOff + 2u);
            if (compCount == 0u || compCount > 16u ||
                ligOff + 4u + static_cast<size_t>(compCount - 1u) * 2u > buf.size()) {
                continue;
            }
            size_t scan = cursor;
            bool match = true;
            for (uint16_t ci = 1u; ci < compCount; ci++) {
                const int nextIdx = findNextNonSkipped(lookupFlag, items, scan + 1u);
                if (nextIdx < 0) {
                    match = false;
                    break;
                }
                const uint16_t expectedComp = readBeU16(buf, ligOff + 4u + static_cast<size_t>(ci - 1u) * 2u);
                if (items[static_cast<size_t>(nextIdx)].glyphIndex != expectedComp) {
                    match = false;
                    break;
                }
                matchedIndices[ci - 1u] = static_cast<size_t>(nextIdx);
                scan = static_cast<size_t>(nextIdx);
            }
            if (match) {
                items[cursor].glyphIndex = ligGlyph;
                for (int ri = static_cast<int>(compCount) - 2; ri >= 0; ri--) {
                    items.erase(items.begin() + static_cast<ptrdiff_t>(matchedIndices[static_cast<size_t>(ri)]));
                }
                cursor += 1u;
                return true;
            }
        }
        return false;
    }

    if (lookupType == 6u && format == 3u) {
        if (subtablePos + 4u > buf.size()) {
            return false;
        }
        const uint16_t backtrackCount = readBeU16(buf, subtablePos + 2u);
        size_t pos = subtablePos + 4u + static_cast<size_t>(backtrackCount) * 2u;
        if (pos + 2u > buf.size()) {
            return false;
        }
        const uint16_t inputCount = readBeU16(buf, pos);
        pos += 2u;
        if (inputCount == 0u || pos + static_cast<size_t>(inputCount) * 2u + 2u > buf.size()) {
            return false;
        }
        const size_t inputCovListPos = pos;
        pos += static_cast<size_t>(inputCount) * 2u;
        const uint16_t lookaheadCount = readBeU16(buf, pos);
        pos += 2u;
        const size_t lookaheadCovListPos = pos;
        pos += static_cast<size_t>(lookaheadCount) * 2u;
        if (pos + 2u > buf.size()) {
            return false;
        }
        const uint16_t substCount = readBeU16(buf, pos);
        pos += 2u;
        if (pos + static_cast<size_t>(substCount) * 4u > buf.size()) {
            return false;
        }

        std::array<size_t, 16> matchedInput{};
        if (inputCount > 16u) {
            return false;
        }
        size_t inCursor = cursor;
        for (uint16_t ii = 0; ii < inputCount; ii++) {
            if (ii > 0u) {
                const int nextIdx = findNextNonSkipped(lookupFlag, items, inCursor + 1u);
                if (nextIdx < 0) {
                    return false;
                }
                inCursor = static_cast<size_t>(nextIdx);
            }
            const uint16_t covOff = readBeU16(buf, inputCovListPos + static_cast<size_t>(ii) * 2u);
            if (lookupCoverage(buf, subtablePos + covOff, items[inCursor].glyphIndex) < 0) {
                return false;
            }
            matchedInput[ii] = inCursor;
        }

        int backCursor = static_cast<int>(cursor) - 1;
        for (uint16_t bi = 0; bi < backtrackCount; bi++) {
            backCursor = findPreviousNonSkipped(lookupFlag, items, backCursor);
            if (backCursor < 0) {
                return false;
            }
            const uint16_t covOff = readBeU16(buf, subtablePos + 4u + static_cast<size_t>(bi) * 2u);
            if (lookupCoverage(buf, subtablePos + covOff, items[static_cast<size_t>(backCursor)].glyphIndex) < 0) {
                return false;
            }
            backCursor -= 1;
        }

        size_t aheadCursor = inCursor + 1u;
        for (uint16_t li = 0; li < lookaheadCount; li++) {
            const int nextIdx = findNextNonSkipped(lookupFlag, items, aheadCursor);
            if (nextIdx < 0) {
                return false;
            }
            const uint16_t covOff = readBeU16(buf, lookaheadCovListPos + static_cast<size_t>(li) * 2u);
            if (lookupCoverage(buf, subtablePos + covOff, items[static_cast<size_t>(nextIdx)].glyphIndex) < 0) {
                return false;
            }
            aheadCursor = static_cast<size_t>(nextIdx) + 1u;
        }

        bool modified = false;
        for (uint16_t si = 0; si < substCount; si++) {
            const uint16_t seqIdx = readBeU16(buf, pos + static_cast<size_t>(si) * 4u);
            const uint16_t nestedLookupIdx = readBeU16(buf, pos + static_cast<size_t>(si) * 4u + 2u);
            if (seqIdx < inputCount) {
                size_t nestedCursor = matchedInput[seqIdx];
                if (nestedCursor < items.size()) {
                    const size_t llOff = _gsub.lookupListOffset;
                    const uint16_t llCount = readBeU16(buf, llOff);
                    if (nestedLookupIdx < llCount && recursionDepth + 1 < kMaxShapingRecursion) {
                        const uint16_t nlRel = readBeU16(
                            buf,
                            llOff + 2u + static_cast<size_t>(nestedLookupIdx) * 2u);
                        const size_t nlOff = llOff + nlRel;
                        if (nlOff + 6u <= buf.size()) {
                            const uint16_t nType = readBeU16(buf, nlOff);
                            const uint16_t nFlag = readBeU16(buf, nlOff + 2u);
                            const uint16_t nSubCount = readBeU16(buf, nlOff + 4u);
                            for (uint16_t nsi = 0; nsi < nSubCount; nsi++) {
                                const uint16_t nSubRel = readBeU16(
                                    buf,
                                    nlOff + 6u + static_cast<size_t>(nsi) * 2u);
                                const size_t nSubOff = nlOff + nSubRel;
                                size_t nc = nestedCursor;
                                if (applyGsubSubtable(
                                        nSubOff,
                                        nType,
                                        nFlag,
                                        0u,
                                        nc,
                                        items,
                                        recursionDepth + 1)) {
                                    modified = true;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
        if (modified) {
            cursor += 1u;
        }
        return modified;
    }

    return false;
}

bool OpenTypeLayout::applyGposLookup(
    uint16_t lookupIndex,
    uint8_t requiredMask,
    std::vector<OpenTypeGlyphRunItem>& items,
    int recursionDepth) const {
    if (recursionDepth >= kMaxShapingRecursion || !_gpos.valid) {
        return false;
    }
    const auto buf = _gpos.bytes;
    const size_t llOff = _gpos.lookupListOffset;
    const uint16_t lookupCount = readBeU16(buf, llOff);
    if (lookupIndex >= lookupCount) {
        return false;
    }
    const uint16_t rel = readBeU16(buf, llOff + 2u + static_cast<size_t>(lookupIndex) * 2u);
    const size_t lookupOff = llOff + rel;
    if (lookupOff + 6u > buf.size()) {
        return false;
    }
    const uint16_t lookupType = readBeU16(buf, lookupOff);
    const uint16_t lookupFlag = readBeU16(buf, lookupOff + 2u);
    const uint16_t subtableCount = readBeU16(buf, lookupOff + 4u);
    if (lookupOff + 6u + static_cast<size_t>(subtableCount) * 2u > buf.size()) {
        return false;
    }

    bool anyApplied = false;
    for (size_t i = 0; i < items.size();) {
        if (requiredMask != 0u && (items[i].featureMask & requiredMask) == 0u) {
            i += 1u;
            continue;
        }
        if (shouldSkipGlyph(lookupFlag, items[i])) {
            i += 1u;
            continue;
        }
        bool matched = false;
        for (uint16_t si = 0; si < subtableCount; si++) {
            const uint16_t subRel = readBeU16(buf, lookupOff + 6u + static_cast<size_t>(si) * 2u);
            const size_t subOff = lookupOff + subRel;
            if (applyGposSubtable(subOff, lookupType, lookupFlag, requiredMask, i, items, recursionDepth)) {
                matched = true;
                anyApplied = true;
                break;
            }
        }
        if (!matched) {
            i += 1u;
        }
    }
    return anyApplied;
}

bool OpenTypeLayout::applyGposSubtable(
    size_t subtablePos,
    uint16_t lookupType,
    uint16_t lookupFlag,
    uint8_t requiredMask,
    size_t& cursor,
    std::vector<OpenTypeGlyphRunItem>& items,
    int recursionDepth) const {
    const auto buf = _gpos.bytes;
    if (subtablePos + 4u > buf.size() || cursor >= items.size()) {
        return false;
    }

    if (lookupType == 9u) {
        if (subtablePos + 8u > buf.size()) {
            return false;
        }
        const uint16_t extType = readBeU16(buf, subtablePos + 2u);
        const uint32_t extOff = readBeU32(buf, subtablePos + 4u);
        return extType != 9u && applyGposSubtable(
            subtablePos + extOff,
            extType,
            lookupFlag,
            requiredMask,
            cursor,
            items,
            recursionDepth);
    }

    const uint16_t format = readBeU16(buf, subtablePos);
    const uint16_t covRel = readBeU16(buf, subtablePos + 2u);
    const int32_t covIdx = lookupCoverage(buf, subtablePos + covRel, items[cursor].glyphIndex);

    if (lookupType == 1u) {
        if (covIdx < 0 || subtablePos + 6u > buf.size()) {
            return false;
        }
        const uint16_t valFmt = readBeU16(buf, subtablePos + 4u);
        const size_t valSize = valueRecordByteSize(valFmt);
        if (format == 1u && subtablePos + 6u + valSize <= buf.size()) {
            applyValueAdjustment(items[cursor], readValueRecord(buf, subtablePos + 6u, valFmt));
            cursor += 1u;
            return true;
        }
        if (format == 2u && subtablePos + 8u <= buf.size()) {
            const uint16_t count = readBeU16(buf, subtablePos + 6u);
            if (covIdx < count && subtablePos + 8u + (static_cast<size_t>(covIdx) + 1u) * valSize <= buf.size()) {
                applyValueAdjustment(
                    items[cursor],
                    readValueRecord(buf, subtablePos + 8u + static_cast<size_t>(covIdx) * valSize, valFmt));
                cursor += 1u;
                return true;
            }
        }
        return false;
    }

    if (lookupType == 2u) {
        if (covIdx < 0 || subtablePos + 10u > buf.size()) {
            return false;
        }
        const int nextIdx = findNextNonSkipped(lookupFlag, items, cursor + 1u);
        if (nextIdx < 0) {
            return false;
        }
        const uint16_t valFmt1 = readBeU16(buf, subtablePos + 4u);
        const uint16_t valFmt2 = readBeU16(buf, subtablePos + 6u);
        const size_t vs1 = valueRecordByteSize(valFmt1);
        const size_t vs2 = valueRecordByteSize(valFmt2);

        if (format == 1u) {
            const uint16_t pairSetCount = readBeU16(buf, subtablePos + 8u);
            if (covIdx >= pairSetCount) {
                return false;
            }
            const uint16_t pairSetRel = readBeU16(
                buf,
                subtablePos + 10u + static_cast<size_t>(covIdx) * 2u);
            const size_t pairSetOff = subtablePos + pairSetRel;
            if (pairSetOff + 2u > buf.size()) {
                return false;
            }
            const uint16_t pairValCount = readBeU16(buf, pairSetOff);
            const size_t recSize = 2u + vs1 + vs2;
            if (pairSetOff + 2u + static_cast<size_t>(pairValCount) * recSize > buf.size()) {
                return false;
            }
            const uint32_t secondGlyph = items[static_cast<size_t>(nextIdx)].glyphIndex;
            size_t lo = 0;
            size_t hi = pairValCount;
            while (lo < hi) {
                const size_t mid = lo + (hi - lo) / 2u;
                const size_t rec = pairSetOff + 2u + mid * recSize;
                const uint16_t sg = readBeU16(buf, rec);
                if (sg < secondGlyph) {
                    lo = mid + 1u;
                } else if (sg > secondGlyph) {
                    hi = mid;
                } else {
                    applyValueAdjustment(items[cursor], readValueRecord(buf, rec + 2u, valFmt1));
                    applyValueAdjustment(
                        items[static_cast<size_t>(nextIdx)],
                        readValueRecord(buf, rec + 2u + vs1, valFmt2));
                    cursor += 1u;
                    return true;
                }
            }
            return false;
        }
        if (format == 2u && subtablePos + 16u <= buf.size()) {
            const uint16_t clsDef1Off = readBeU16(buf, subtablePos + 8u);
            const uint16_t clsDef2Off = readBeU16(buf, subtablePos + 10u);
            const uint16_t cls1Count = readBeU16(buf, subtablePos + 12u);
            const uint16_t cls2Count = readBeU16(buf, subtablePos + 14u);
            const uint16_t c1 = lookupClassDef(buf, subtablePos + clsDef1Off, items[cursor].glyphIndex);
            const uint16_t c2 = lookupClassDef(
                buf,
                subtablePos + clsDef2Off,
                items[static_cast<size_t>(nextIdx)].glyphIndex);
            if (c1 >= cls1Count || c2 >= cls2Count) {
                return false;
            }
            const size_t recSize = vs1 + vs2;
            const size_t entryOff = subtablePos + 16u + (static_cast<size_t>(c1) * cls2Count + c2) * recSize;
            if (entryOff + recSize > buf.size()) {
                return false;
            }
            applyValueAdjustment(items[cursor], readValueRecord(buf, entryOff, valFmt1));
            applyValueAdjustment(items[static_cast<size_t>(nextIdx)], readValueRecord(buf, entryOff + vs1, valFmt2));
            cursor += 1u;
            return true;
        }
        return false;
    }

    if (lookupType == 4u && format == 1u) {
        if (covIdx < 0 || subtablePos + 12u > buf.size()) {
            return false;
        }
        const int baseIdx = findPreviousNonSkipped(kLookupFlagIgnoreMarks, items, static_cast<int>(cursor) - 1);
        if (baseIdx < 0) {
            return false;
        }
        const uint16_t baseCovRel = readBeU16(buf, subtablePos + 4u);
        const int32_t baseCovIdx = lookupCoverage(
            buf,
            subtablePos + baseCovRel,
            items[static_cast<size_t>(baseIdx)].glyphIndex);
        if (baseCovIdx < 0) {
            return false;
        }
        const uint16_t classCount = readBeU16(buf, subtablePos + 6u);
        const size_t markArrayOff = subtablePos + readBeU16(buf, subtablePos + 8u);
        const size_t baseArrayOff = subtablePos + readBeU16(buf, subtablePos + 10u);
        if (markArrayOff + 2u > buf.size() || baseArrayOff + 2u > buf.size()) {
            return false;
        }
        const uint16_t markCount = readBeU16(buf, markArrayOff);
        const uint16_t baseCount = readBeU16(buf, baseArrayOff);
        if (covIdx >= markCount || baseCovIdx >= baseCount) {
            return false;
        }
        const size_t markRecOff = markArrayOff + 2u + static_cast<size_t>(covIdx) * 4u;
        if (markRecOff + 4u > buf.size()) {
            return false;
        }
        const uint16_t markClass = readBeU16(buf, markRecOff);
        const uint16_t markAnchorRel = readBeU16(buf, markRecOff + 2u);
        if (markClass >= classCount) {
            return false;
        }
        const size_t baseAnchorEntry = baseArrayOff + 2u +
            (static_cast<size_t>(baseCovIdx) * classCount + markClass) * 2u;
        if (baseAnchorEntry + 2u > buf.size()) {
            return false;
        }
        const uint16_t baseAnchorRel = readBeU16(buf, baseAnchorEntry);
        int16_t markAx = 0;
        int16_t markAy = 0;
        int16_t baseAx = 0;
        int16_t baseAy = 0;
        if (!readAnchorPoint(buf, markArrayOff + markAnchorRel, markAx, markAy) ||
            !readAnchorPoint(buf, baseArrayOff + baseAnchorRel, baseAx, baseAy)) {
            return false;
        }
        const OpenTypeGlyphRunItem& baseItem = items[static_cast<size_t>(baseIdx)];
        items[cursor].isMark = true;
        items[cursor].xPlacementUnits = baseItem.xPlacementUnits + static_cast<float>(baseAx - markAx);
        items[cursor].yPlacementUnits = baseItem.yPlacementUnits + static_cast<float>(baseAy - markAy);
        cursor += 1u;
        return true;
    }

    if (lookupType == 6u && format == 1u) {
        if (covIdx < 0 || subtablePos + 12u > buf.size() || cursor == 0u) {
            return false;
        }
        int prevMarkIdx = -1;
        for (int p = static_cast<int>(cursor) - 1; p >= 0; p--) {
            if (items[static_cast<size_t>(p)].isMark || isMarkGlyph(items[static_cast<size_t>(p)].glyphIndex)) {
                prevMarkIdx = p;
                break;
            }
            if (!shouldSkipGlyph(lookupFlag, items[static_cast<size_t>(p)])) {
                break;
            }
        }
        if (prevMarkIdx < 0) {
            return false;
        }
        const uint16_t mark2CovRel = readBeU16(buf, subtablePos + 4u);
        const int32_t mark2CovIdx = lookupCoverage(
            buf,
            subtablePos + mark2CovRel,
            items[static_cast<size_t>(prevMarkIdx)].glyphIndex);
        if (mark2CovIdx < 0) {
            return false;
        }
        const uint16_t classCount = readBeU16(buf, subtablePos + 6u);
        const size_t mark1Arr = subtablePos + readBeU16(buf, subtablePos + 8u);
        const size_t mark2Arr = subtablePos + readBeU16(buf, subtablePos + 10u);
        if (mark1Arr + 2u > buf.size() || mark2Arr + 2u > buf.size()) {
            return false;
        }
        const uint16_t m1Count = readBeU16(buf, mark1Arr);
        const uint16_t m2Count = readBeU16(buf, mark2Arr);
        if (covIdx >= m1Count || mark2CovIdx >= m2Count) {
            return false;
        }
        const size_t m1Rec = mark1Arr + 2u + static_cast<size_t>(covIdx) * 4u;
        const uint16_t m1Class = readBeU16(buf, m1Rec);
        const uint16_t m1Rel = readBeU16(buf, m1Rec + 2u);
        if (m1Class >= classCount) {
            return false;
        }
        const size_t m2Entry = mark2Arr + 2u + (static_cast<size_t>(mark2CovIdx) * classCount + m1Class) * 2u;
        if (m2Entry + 2u > buf.size()) {
            return false;
        }
        const uint16_t m2Rel = readBeU16(buf, m2Entry);
        int16_t ax1 = 0;
        int16_t ay1 = 0;
        int16_t ax2 = 0;
        int16_t ay2 = 0;
        if (!readAnchorPoint(buf, mark1Arr + m1Rel, ax1, ay1) ||
            !readAnchorPoint(buf, mark2Arr + m2Rel, ax2, ay2)) {
            return false;
        }
        const OpenTypeGlyphRunItem& prevMark = items[static_cast<size_t>(prevMarkIdx)];
        items[cursor].isMark = true;
        items[cursor].xPlacementUnits = prevMark.xPlacementUnits + static_cast<float>(ax2 - ax1);
        items[cursor].yPlacementUnits = prevMark.yPlacementUnits + static_cast<float>(ay2 - ay1);
        cursor += 1u;
        return true;
    }

    return false;
}
}
