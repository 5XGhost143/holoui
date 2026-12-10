#include "Text/TrueTypeFont.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace holo {

namespace {

constexpr int kSubpixelRows = 8;
constexpr int kCurveSteps = 6;
constexpr int kMaxCompositeDepth = 8;

uint16_t readU16(const std::vector<uint8_t>& buf, size_t offset) {
    if (offset + 2 > buf.size()) {
        return 0;
    }
    return static_cast<uint16_t>((static_cast<uint16_t>(buf[offset]) << 8u) | buf[offset + 1]);
}

int16_t readS16(const std::vector<uint8_t>& buf, size_t offset) {
    return static_cast<int16_t>(readU16(buf, offset));
}

uint32_t readU32(const std::vector<uint8_t>& buf, size_t offset) {
    if (offset + 4 > buf.size()) {
        return 0;
    }
    return (static_cast<uint32_t>(buf[offset]) << 24u) |
        (static_cast<uint32_t>(buf[offset + 1]) << 16u) |
        (static_cast<uint32_t>(buf[offset + 2]) << 8u) |
        static_cast<uint32_t>(buf[offset + 3]);
}

constexpr uint32_t makeTag(char a, char b, char c, char d) {
    return (static_cast<uint32_t>(static_cast<uint8_t>(a)) << 24u) |
        (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 16u) |
        (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 8u) |
        static_cast<uint32_t>(static_cast<uint8_t>(d));
}

void flattenQuadBezier(
    const Vec2& p0,
    const Vec2& p1,
    const Vec2& p2,
    std::vector<Vec2>& outPoints) {
    for (int step = 1; step <= kCurveSteps; step++) {
        const float t = static_cast<float>(step) / static_cast<float>(kCurveSteps);
        const float inv = 1.0f - t;
        const float x = inv * inv * p0.x + 2.0f * inv * t * p1.x + t * t * p2.x;
        const float y = inv * inv * p0.y + 2.0f * inv * t * p1.y + t * t * p2.y;
        outPoints.push_back(Vec2(x, y));
    }
}

Vec2 transformFontPoint(
    float x,
    float y,
    float m00,
    float m01,
    float m10,
    float m11,
    float dx,
    float dy) {
    return Vec2(m00 * x + m01 * y + dx, m10 * x + m11 * y + dy);
}

}

bool TrueTypeFont::loadFromMemory(std::span<const uint8_t> data) {
    _isValid = false;
    _data.assign(data.begin(), data.end());
    if (_data.size() < 12) {
        return false;
    }

    uint32_t directoryOffset = 0;
    if (readU32(_data, 0) == makeTag('t', 't', 'c', 'f')) {
        if (_data.size() < 16 || readU32(_data, 8) == 0) {
            return false;
        }
        directoryOffset = readU32(_data, 12);
    }

    if (directoryOffset + 12 > _data.size()) {
        return false;
    }

    const uint16_t numTables = readU16(_data, directoryOffset + 4);
    if (directoryOffset + 12 + static_cast<size_t>(numTables) * 16 > _data.size()) {
        return false;
    }

    uint32_t cmapOffset = 0;
    uint32_t kernOffset = 0;
    _headOffset = 0;
    _hheaOffset = 0;
    _hmtxOffset = 0;
    _maxpOffset = 0;
    _locaOffset = 0;
    _glyfOffset = 0;
    _glyfLength = 0;

    for (uint16_t i = 0; i < numTables; i++) {
        const size_t entry = directoryOffset + 12 + static_cast<size_t>(i) * 16;
        const uint32_t tag = readU32(_data, entry);
        const uint32_t offset = readU32(_data, entry + 8);
        const uint32_t length = readU32(_data, entry + 12);
        if (static_cast<size_t>(offset) + static_cast<size_t>(length) > _data.size()) {
            return false;
        }

        if (tag == makeTag('h', 'e', 'a', 'd')) {
            _headOffset = offset;
        } else if (tag == makeTag('h', 'h', 'e', 'a')) {
            _hheaOffset = offset;
        } else if (tag == makeTag('h', 'm', 't', 'x')) {
            _hmtxOffset = offset;
        } else if (tag == makeTag('m', 'a', 'x', 'p')) {
            _maxpOffset = offset;
        } else if (tag == makeTag('l', 'o', 'c', 'a')) {
            _locaOffset = offset;
        } else if (tag == makeTag('g', 'l', 'y', 'f')) {
            _glyfOffset = offset;
            _glyfLength = length;
        } else if (tag == makeTag('c', 'm', 'a', 'p')) {
            cmapOffset = offset;
        } else if (tag == makeTag('k', 'e', 'r', 'n')) {
            kernOffset = offset;
        }
    }

    if (_headOffset == 0 || _hheaOffset == 0 || _hmtxOffset == 0 ||
        _maxpOffset == 0 || _locaOffset == 0 || _glyfOffset == 0 || cmapOffset == 0) {
        return false;
    }

    _unitsPerEm = readU16(_data, _headOffset + 18);
    _indexToLocFormat = readS16(_data, _headOffset + 50);
    _ascent = readS16(_data, _hheaOffset + 4);
    _descent = readS16(_data, _hheaOffset + 6);
    _lineGap = readS16(_data, _hheaOffset + 8);
    _numHMetrics = readU16(_data, _hheaOffset + 34);
    _numGlyphs = readU16(_data, _maxpOffset + 4);

    if (_unitsPerEm == 0 || _numGlyphs == 0 || _numHMetrics == 0) {
        return false;
    }

    _cmapSubtableOffset = 0;
    _cmapFormat = 0;
    const uint16_t cmapTableCount = readU16(_data, cmapOffset + 2);
    for (uint16_t i = 0; i < cmapTableCount; i++) {
        const size_t record = cmapOffset + 4 + static_cast<size_t>(i) * 8;
        if (record + 8 > _data.size()) {
            break;
        }
        const uint16_t platformId = readU16(_data, record);
        const uint16_t encodingId = readU16(_data, record + 2);
        const uint32_t subOffset = cmapOffset + readU32(_data, record + 4);
        if (subOffset + 6 > _data.size()) {
            continue;
        }

        const bool isUnicode = (platformId == 0) ||
            (platformId == 3 && (encodingId == 1 || encodingId == 10));
        if (!isUnicode) {
            continue;
        }

        const uint16_t format = readU16(_data, subOffset);
        if (format == 12) {
            _cmapSubtableOffset = subOffset;
            _cmapFormat = 12;
            break;
        }
        if (format == 4 && _cmapFormat != 12) {
            _cmapSubtableOffset = subOffset;
            _cmapFormat = 4;
        }
    }

    if (_cmapSubtableOffset == 0) {
        return false;
    }

    _kernSubtableOffset = 0;
    if (kernOffset != 0 && kernOffset + 4 <= _data.size()) {
        const uint16_t kernVersion = readU16(_data, kernOffset);
        if (kernVersion == 0) {
            const uint16_t nTables = readU16(_data, kernOffset + 2);
            size_t cursor = kernOffset + 4;
            for (uint16_t i = 0; i < nTables && cursor + 6 <= _data.size(); i++) {
                const uint16_t length = readU16(_data, cursor + 2);
                const uint16_t coverage = readU16(_data, cursor + 4);
                const uint8_t format = static_cast<uint8_t>(coverage >> 8u);
                const bool horizontal = (coverage & 0x0001u) != 0u;
                const bool crossStream = (coverage & 0x0004u) != 0u;
                if (format == 0 && horizontal && !crossStream && cursor + 14 <= _data.size()) {
                    _kernSubtableOffset = static_cast<uint32_t>(cursor + 6);
                    break;
                }
                if (length < 6) {
                    break;
                }
                cursor += length;
            }
        }
    }

    _isValid = true;
    return true;
}

bool TrueTypeFont::loadFromFile(std::string_view filePath) {
    std::ifstream stream(std::string(filePath), std::ios::binary | std::ios::ate);
    if (!stream.is_open()) {
        return false;
    }

    const std::streamsize size = stream.tellg();
    if (size <= 0) {
        return false;
    }

    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    stream.seekg(0, std::ios::beg);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return false;
    }

    return loadFromMemory(bytes);
}

bool TrueTypeFont::isValid() const {
    return _isValid;
}

float TrueTypeFont::scaleForPixelHeight(float pixelHeight) const {
    const float fullHeight = static_cast<float>(_ascent - _descent);
    if (!_isValid || fullHeight <= 0.0f || pixelHeight <= 0.0f) {
        return 0.0f;
    }
    return pixelHeight / fullHeight;
}

float TrueTypeFont::ascent(float scale) const {
    return static_cast<float>(_ascent) * scale;
}

float TrueTypeFont::descent(float scale) const {
    return static_cast<float>(_descent) * scale;
}

float TrueTypeFont::lineGap(float scale) const {
    return static_cast<float>(_lineGap) * scale;
}

uint32_t TrueTypeFont::findGlyphIndex(uint32_t codepoint) const {
    if (!_isValid) {
        return 0;
    }

    if (_cmapFormat == 12) {
        const uint32_t numGroups = readU32(_data, _cmapSubtableOffset + 12);
        uint32_t low = 0;
        uint32_t high = numGroups;
        while (low < high) {
            const uint32_t mid = low + (high - low) / 2;
            const size_t group = _cmapSubtableOffset + 16 + static_cast<size_t>(mid) * 12;
            if (group + 12 > _data.size()) {
                return 0;
            }
            const uint32_t startChar = readU32(_data, group);
            const uint32_t endChar = readU32(_data, group + 4);
            if (codepoint < startChar) {
                high = mid;
            } else if (codepoint > endChar) {
                low = mid + 1;
            } else {
                const uint32_t startGlyph = readU32(_data, group + 8);
                const uint32_t glyph = startGlyph + (codepoint - startChar);
                return glyph < _numGlyphs ? glyph : 0;
            }
        }
        return 0;
    }

    if (_cmapFormat == 4 && codepoint <= 0xFFFFu) {
        const uint16_t segCountX2 = readU16(_data, _cmapSubtableOffset + 6);
        const uint16_t segCount = segCountX2 / 2;
        const size_t endCodes = _cmapSubtableOffset + 14;
        const size_t startCodes = endCodes + segCountX2 + 2;
        const size_t idDeltas = startCodes + segCountX2;
        const size_t idRangeOffsets = idDeltas + segCountX2;
        if (idRangeOffsets + segCountX2 > _data.size()) {
            return 0;
        }

        uint16_t low = 0;
        uint16_t high = segCount;
        while (low < high) {
            const uint16_t mid = static_cast<uint16_t>(low + (high - low) / 2);
            const uint16_t endCode = readU16(_data, endCodes + static_cast<size_t>(mid) * 2);
            if (codepoint > endCode) {
                low = static_cast<uint16_t>(mid + 1);
            } else {
                high = mid;
            }
        }

        if (low >= segCount) {
            return 0;
        }

        const uint16_t startCode = readU16(_data, startCodes + static_cast<size_t>(low) * 2);
        const uint16_t endCode = readU16(_data, endCodes + static_cast<size_t>(low) * 2);
        if (codepoint < startCode || codepoint > endCode) {
            return 0;
        }

        const int16_t idDelta = readS16(_data, idDeltas + static_cast<size_t>(low) * 2);
        const size_t rangeOffsetPos = idRangeOffsets + static_cast<size_t>(low) * 2;
        const uint16_t rangeOffset = readU16(_data, rangeOffsetPos);

        uint16_t glyphId = 0;
        if (rangeOffset == 0) {
            glyphId = static_cast<uint16_t>((static_cast<int32_t>(codepoint) + idDelta) & 0xFFFF);
        } else {
            const size_t glyphIdOffset = rangeOffsetPos + rangeOffset +
                static_cast<size_t>(codepoint - startCode) * 2;
            glyphId = readU16(_data, glyphIdOffset);
            if (glyphId != 0) {
                glyphId = static_cast<uint16_t>((static_cast<int32_t>(glyphId) + idDelta) & 0xFFFF);
            }
        }
        return glyphId < _numGlyphs ? glyphId : 0;
    }

    return 0;
}

float TrueTypeFont::glyphAdvance(uint32_t glyphIndex, float scale) const {
    if (!_isValid || _numHMetrics == 0) {
        return 0.0f;
    }
    const uint32_t metricIndex = glyphIndex < _numHMetrics
        ? glyphIndex
        : static_cast<uint32_t>(_numHMetrics - 1);
    const size_t offset = _hmtxOffset + static_cast<size_t>(metricIndex) * 4;
    return static_cast<float>(readU16(_data, offset)) * scale;
}

float TrueTypeFont::kerningAdvance(uint32_t leftGlyph, uint32_t rightGlyph, float scale) const {
    if (!_isValid || _kernSubtableOffset == 0) {
        return 0.0f;
    }

    const uint16_t pairCount = readU16(_data, _kernSubtableOffset);
    const uint32_t targetKey = (leftGlyph << 16u) | (rightGlyph & 0xFFFFu);
    const size_t pairsBase = _kernSubtableOffset + 8;

    uint16_t low = 0;
    uint16_t high = pairCount;
    while (low < high) {
        const uint16_t mid = static_cast<uint16_t>(low + (high - low) / 2);
        const size_t entry = pairsBase + static_cast<size_t>(mid) * 6;
        if (entry + 6 > _data.size()) {
            return 0.0f;
        }
        const uint32_t key = readU32(_data, entry);
        if (targetKey < key) {
            high = mid;
        } else if (targetKey > key) {
            low = static_cast<uint16_t>(mid + 1);
        } else {
            return static_cast<float>(readS16(_data, entry + 4)) * scale;
        }
    }

    return 0.0f;
}

uint32_t TrueTypeFont::glyphByteOffset(uint32_t glyphIndex) const {
    if (glyphIndex > _numGlyphs) {
        return 0;
    }
    if (_indexToLocFormat == 0) {
        return static_cast<uint32_t>(readU16(_data, _locaOffset + glyphIndex * 2)) * 2u;
    }
    return readU32(_data, _locaOffset + glyphIndex * 4);
}

uint32_t TrueTypeFont::glyphByteLength(uint32_t glyphIndex) const {
    if (glyphIndex >= _numGlyphs) {
        return 0;
    }
    const uint32_t start = glyphByteOffset(glyphIndex);
    const uint32_t end = glyphByteOffset(glyphIndex + 1);
    if (end <= start || end > _glyfLength) {
        return 0;
    }
    return end - start;
}

void TrueTypeFont::appendGlyphSegments(
    uint32_t glyphIndex,
    float m00,
    float m01,
    float m10,
    float m11,
    float dx,
    float dy,
    int recursionDepth,
    std::vector<LineSegment>& outSegments) const {
    if (recursionDepth > kMaxCompositeDepth || glyphIndex >= _numGlyphs) {
        return;
    }

    const uint32_t length = glyphByteLength(glyphIndex);
    if (length == 0) {
        return;
    }

    const size_t glyphStart = _glyfOffset + glyphByteOffset(glyphIndex);
    if (glyphStart + 10 > _data.size()) {
        return;
    }

    const int16_t contourCount = readS16(_data, glyphStart);
    if (contourCount == 0) {
        return;
    }

    if (contourCount < 0) {
        size_t cursor = glyphStart + 10;
        uint16_t flags = 0x0020u;
        while ((flags & 0x0020u) != 0u && cursor + 4 <= _data.size()) {
            flags = readU16(_data, cursor);
            const uint16_t subGlyph = readU16(_data, cursor + 2);
            cursor += 4;

            float subDx = 0.0f;
            float subDy = 0.0f;
            if ((flags & 0x0002u) != 0u) {
                if ((flags & 0x0001u) != 0u) {
                    subDx = static_cast<float>(readS16(_data, cursor));
                    subDy = static_cast<float>(readS16(_data, cursor + 2));
                    cursor += 4;
                } else if (cursor + 2 <= _data.size()) {
                    subDx = static_cast<float>(static_cast<int8_t>(_data[cursor]));
                    subDy = static_cast<float>(static_cast<int8_t>(_data[cursor + 1]));
                    cursor += 2;
                }
            } else {
                cursor += ((flags & 0x0001u) != 0u) ? 4 : 2;
            }

            float c00 = 1.0f;
            float c01 = 0.0f;
            float c10 = 0.0f;
            float c11 = 1.0f;
            if ((flags & 0x0008u) != 0u) {
                const float s = static_cast<float>(readS16(_data, cursor)) / 16384.0f;
                c00 = s;
                c11 = s;
                cursor += 2;
            } else if ((flags & 0x0040u) != 0u) {
                c00 = static_cast<float>(readS16(_data, cursor)) / 16384.0f;
                c11 = static_cast<float>(readS16(_data, cursor + 2)) / 16384.0f;
                cursor += 4;
            } else if ((flags & 0x0080u) != 0u) {
                c00 = static_cast<float>(readS16(_data, cursor)) / 16384.0f;
                c10 = static_cast<float>(readS16(_data, cursor + 2)) / 16384.0f;
                c01 = static_cast<float>(readS16(_data, cursor + 4)) / 16384.0f;
                c11 = static_cast<float>(readS16(_data, cursor + 6)) / 16384.0f;
                cursor += 8;
            }

            const float nextM00 = m00 * c00 + m01 * c10;
            const float nextM01 = m00 * c01 + m01 * c11;
            const float nextM10 = m10 * c00 + m11 * c10;
            const float nextM11 = m10 * c01 + m11 * c11;
            const float nextDx = m00 * subDx + m01 * subDy + dx;
            const float nextDy = m10 * subDx + m11 * subDy + dy;

            appendGlyphSegments(
                subGlyph,
                nextM00,
                nextM01,
                nextM10,
                nextM11,
                nextDx,
                nextDy,
                recursionDepth + 1,
                outSegments);
        }
        return;
    }

    const size_t endPtsBase = glyphStart + 10;
    if (endPtsBase + static_cast<size_t>(contourCount) * 2 + 2 > _data.size()) {
        return;
    }

    std::vector<uint16_t> endPts(static_cast<size_t>(contourCount));
    for (int16_t i = 0; i < contourCount; i++) {
        endPts[static_cast<size_t>(i)] = readU16(_data, endPtsBase + static_cast<size_t>(i) * 2);
    }

    const uint16_t totalPoints = static_cast<uint16_t>(endPts.back() + 1);
    const size_t instructionLengthPos = endPtsBase + static_cast<size_t>(contourCount) * 2;
    const uint16_t instructionLength = readU16(_data, instructionLengthPos);
    size_t cursor = instructionLengthPos + 2 + instructionLength;
    if (cursor >= _data.size()) {
        return;
    }

    std::vector<uint8_t> pointFlags;
    pointFlags.reserve(totalPoints);
    while (pointFlags.size() < totalPoints && cursor < _data.size()) {
        const uint8_t flag = _data[cursor++];
        pointFlags.push_back(flag);
        if ((flag & 0x08u) != 0u && cursor < _data.size()) {
            const uint8_t repeatCount = _data[cursor++];
            for (uint8_t r = 0; r < repeatCount && pointFlags.size() < totalPoints; r++) {
                pointFlags.push_back(flag);
            }
        }
    }

    if (pointFlags.size() != totalPoints) {
        return;
    }

    std::vector<int32_t> rawX(totalPoints, 0);
    int32_t currentX = 0;
    for (uint16_t i = 0; i < totalPoints; i++) {
        const uint8_t flag = pointFlags[i];
        if ((flag & 0x02u) != 0u) {
            if (cursor >= _data.size()) {
                return;
            }
            const int32_t delta = _data[cursor++];
            currentX += ((flag & 0x10u) != 0u) ? delta : -delta;
        } else if ((flag & 0x10u) == 0u) {
            currentX += readS16(_data, cursor);
            cursor += 2;
        }
        rawX[i] = currentX;
    }

    std::vector<int32_t> rawY(totalPoints, 0);
    int32_t currentY = 0;
    for (uint16_t i = 0; i < totalPoints; i++) {
        const uint8_t flag = pointFlags[i];
        if ((flag & 0x04u) != 0u) {
            if (cursor >= _data.size()) {
                return;
            }
            const int32_t delta = _data[cursor++];
            currentY += ((flag & 0x20u) != 0u) ? delta : -delta;
        } else if ((flag & 0x20u) == 0u) {
            currentY += readS16(_data, cursor);
            cursor += 2;
        }
        rawY[i] = currentY;
    }

    std::vector<ContourPoint> points(totalPoints);
    for (uint16_t i = 0; i < totalPoints; i++) {
        const Vec2 transformed = transformFontPoint(
            static_cast<float>(rawX[i]),
            static_cast<float>(rawY[i]),
            m00,
            m01,
            m10,
            m11,
            dx,
            dy);
        points[i].position = Vec2(transformed.x, -transformed.y);
        points[i].onCurve = (pointFlags[i] & 0x01u) != 0u;
    }

    uint16_t contourStart = 0;
    std::vector<Vec2> polyline;
    for (int16_t c = 0; c < contourCount; c++) {
        const uint16_t contourEnd = endPts[static_cast<size_t>(c)];
        const uint16_t count = static_cast<uint16_t>(contourEnd - contourStart + 1);
        if (count < 2) {
            contourStart = static_cast<uint16_t>(contourEnd + 1);
            continue;
        }

        polyline.clear();
        const auto getPoint = [&](uint16_t idx) -> const ContourPoint& {
            return points[contourStart + (idx % count)];
        };

        Vec2 startPos;
        uint16_t startIndex = 0;
        if (getPoint(0).onCurve) {
            startPos = getPoint(0).position;
            startIndex = 1;
        } else if (getPoint(count - 1).onCurve) {
            startPos = getPoint(count - 1).position;
            startIndex = 0;
        } else {
            startPos = (getPoint(count - 1).position + getPoint(0).position) * 0.5f;
            startIndex = 0;
        }

        polyline.push_back(startPos);
        Vec2 currentPos = startPos;

        uint16_t idx = startIndex;
        while (idx < count) {
            const ContourPoint& pt = getPoint(idx);
            if (pt.onCurve) {
                polyline.push_back(pt.position);
                currentPos = pt.position;
                idx += 1;
            } else {
                const ContourPoint& nextPt = getPoint(static_cast<uint16_t>(idx + 1));
                if (idx + 1 < count && nextPt.onCurve) {
                    flattenQuadBezier(currentPos, pt.position, nextPt.position, polyline);
                    currentPos = nextPt.position;
                    idx += 2;
                } else if (idx + 1 < count) {
                    const Vec2 mid = (pt.position + nextPt.position) * 0.5f;
                    flattenQuadBezier(currentPos, pt.position, mid, polyline);
                    currentPos = mid;
                    idx += 1;
                } else {
                    flattenQuadBezier(currentPos, pt.position, startPos, polyline);
                    currentPos = startPos;
                    idx += 1;
                }
            }
        }

        if (currentPos != startPos) {
            polyline.push_back(startPos);
        }

        for (size_t i = 0; i + 1 < polyline.size(); i++) {
            if (polyline[i].y != polyline[i + 1].y) {
                outSegments.push_back(LineSegment{polyline[i], polyline[i + 1]});
            }
        }

        contourStart = static_cast<uint16_t>(contourEnd + 1);
    }
}

RasterizedGlyph TrueTypeFont::rasterizeGlyph(
    uint32_t glyphIndex,
    float scale,
    float emboldenPixels) const {
    RasterizedGlyph result;
    if (!_isValid || scale <= 0.0f) {
        return result;
    }

    const float extraAdvance = std::max(0.0f, emboldenPixels);
    result.advanceX = glyphAdvance(glyphIndex, scale) + extraAdvance;

    std::vector<LineSegment> segments;
    appendGlyphSegments(glyphIndex, scale, 0.0f, 0.0f, scale, 0.0f, 0.0f, 0, segments);
    if (segments.empty()) {
        return result;
    }

    float minX = segments[0].start.x;
    float maxX = segments[0].start.x;
    float minY = segments[0].start.y;
    float maxY = segments[0].start.y;
    for (const LineSegment& seg : segments) {
        minX = std::min({minX, seg.start.x, seg.end.x});
        maxX = std::max({maxX, seg.start.x, seg.end.x});
        minY = std::min({minY, seg.start.y, seg.end.y});
        maxY = std::max({maxY, seg.start.y, seg.end.y});
    }

    const int x0 = static_cast<int>(std::floor(minX));
    const int y0 = static_cast<int>(std::floor(minY));
    const int x1 = static_cast<int>(std::ceil(maxX + extraAdvance));
    const int y1 = static_cast<int>(std::ceil(maxY));

    const int width = x1 - x0;
    const int height = y1 - y0;
    if (width <= 0 || height <= 0) {
        return result;
    }

    result.width = width;
    result.height = height;
    result.offsetX = static_cast<float>(x0);
    result.offsetY = static_cast<float>(y0);
    result.coverage.assign(static_cast<size_t>(width * height), 0u);

    struct Crossing {
        float x;
        int direction;
    };

    std::vector<Crossing> crossings;
    std::vector<float> rowAccum(static_cast<size_t>(width), 0.0f);

    for (int py = 0; py < height; py++) {
        std::fill(rowAccum.begin(), rowAccum.end(), 0.0f);

        for (int sub = 0; sub < kSubpixelRows; sub++) {
            const float sampleY = static_cast<float>(y0 + py) +
                (static_cast<float>(sub) + 0.5f) / static_cast<float>(kSubpixelRows);
            crossings.clear();

            for (const LineSegment& seg : segments) {
                const float yA = seg.start.y;
                const float yB = seg.end.y;
                if ((yA <= sampleY && yB > sampleY) || (yB <= sampleY && yA > sampleY)) {
                    const float t = (sampleY - yA) / (yB - yA);
                    const float intersectX = seg.start.x + t * (seg.end.x - seg.start.x) -
                        static_cast<float>(x0);
                    const int dir = yB > yA ? 1 : -1;
                    crossings.push_back(Crossing{intersectX, dir});
                }
            }

            if (crossings.size() < 2) {
                continue;
            }

            std::sort(
                crossings.begin(),
                crossings.end(),
                [](const Crossing& a, const Crossing& b) {
                    return a.x < b.x;
                });

            int winding = 0;
            float spanStart = 0.0f;
            for (const Crossing& crossing : crossings) {
                const int prevWinding = winding;
                winding += crossing.direction;
                if (prevWinding == 0 && winding != 0) {
                    spanStart = crossing.x;
                } else if (prevWinding != 0 && winding == 0) {
                    const float left = std::max(0.0f, spanStart);
                    const float right = std::min(
                        static_cast<float>(width),
                        crossing.x + extraAdvance);
                    if (right <= left) {
                        continue;
                    }

                    const int firstPixel = std::max(0, static_cast<int>(std::floor(left)));
                    const int lastPixel = std::min(width - 1, static_cast<int>(std::floor(right)));
                    for (int px = firstPixel; px <= lastPixel; px++) {
                        const float pixLeft = static_cast<float>(px);
                        const float pixRight = pixLeft + 1.0f;
                        const float overlap = std::min(right, pixRight) - std::max(left, pixLeft);
                        if (overlap > 0.0f) {
                            rowAccum[static_cast<size_t>(px)] += overlap;
                        }
                    }
                }
            }
        }

        const float scaleByte = 255.0f / static_cast<float>(kSubpixelRows);
        for (int px = 0; px < width; px++) {
            const float value = std::clamp(rowAccum[static_cast<size_t>(px)] * scaleByte, 0.0f, 255.0f);
            result.coverage[static_cast<size_t>(py * width + px)] =
                static_cast<uint8_t>(std::lround(value));
        }
    }

    return result;
}

}
