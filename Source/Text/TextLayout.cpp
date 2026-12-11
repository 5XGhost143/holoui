#include "Text/TextLayout.h"

#include "Text/Utf8.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace holo {
namespace {
constexpr uint32_t kEllipsisCodepoint = 0x2026u;
constexpr int kMaxBalancedLines = 6;
constexpr int kBalanceSearchSteps = 8;
constexpr int kTabSpaces = 4;
constexpr int kFallbackEllipsisDots = 3;
constexpr float kMinLineHeightMultiplier = 0.5f;

struct ShapedChar {
    uint32_t codepoint = 0;
    AtlasGlyph glyph;
};

struct RawLine {
    std::vector<ShapedChar> chars;
};

bool isWhitespace(uint32_t cp) {
    return cp == ' ' || cp == '\t';
}

float pairKerning(
    const FontAtlas& atlas,
    const ShapedChar& left,
    const ShapedChar& right,
    float fontSize) {
    if (left.glyph.fontSlot != right.glyph.fontSlot) {
        return 0.0f;
    }
    return atlas.kerningForSlot(
        left.glyph.fontSlot,
        left.glyph.glyphIndex,
        right.glyph.glyphIndex,
        fontSize);
}

float measureSequenceWidth(
    const FontAtlas& atlas,
    float fontSize,
    float letterSpacing,
    const ShapedChar* chars,
    size_t count) {
    if (count == 0) {
        return 0.0f;
    }

    float width = 0.0f;
    for (size_t i = 0; i < count; i++) {
        if (i > 0) {
            width += pairKerning(atlas, chars[i - 1], chars[i], fontSize);
            width += letterSpacing;
        }
        width += chars[i].glyph.advanceX;
    }
    return width;
}

void trimTrailingSpaces(std::vector<ShapedChar>& chars) {
    while (!chars.empty() && isWhitespace(chars.back().codepoint)) {
        chars.pop_back();
    }
}

std::vector<ShapedChar> buildEllipsisTokens(
    FontAtlas& atlas,
    uint32_t primarySlot,
    const TextStyle& style) {
    std::vector<ShapedChar> tokens;
    const AtlasGlyph& single = atlas.queryGlyphForSlot(
        primarySlot,
        kEllipsisCodepoint,
        style.fontSize,
        style.fontWeight);
    if (single.glyphIndex != 0) {
        tokens.push_back(ShapedChar{kEllipsisCodepoint, single});
        return tokens;
    }

    const AtlasGlyph& dot = atlas.queryGlyphForSlot(
        primarySlot,
        '.',
        style.fontSize,
        style.fontWeight);
    for (int i = 0; i < kFallbackEllipsisDots; i++) {
        tokens.push_back(ShapedChar{'.', dot});
    }
    return tokens;
}

void wrapParagraphGreedy(
    const FontAtlas& atlas,
    const TextStyle& style,
    const std::vector<ShapedChar>& paragraph,
    float targetWidth,
    std::vector<RawLine>& outLines) {
    if (paragraph.empty()) {
        outLines.push_back(RawLine{});
        return;
    }

    const size_t initialLineCount = outLines.size();
    size_t idx = 0;
    RawLine currentLine;
    float currentWidth = 0.0f;

    while (idx < paragraph.size()) {
        if (currentLine.chars.empty()) {
            while (idx < paragraph.size() && isWhitespace(paragraph[idx].codepoint)) {
                idx += 1;
            }
            if (idx >= paragraph.size()) {
                break;
            }
        }

        const size_t spanStart = idx;
        if (isWhitespace(paragraph[idx].codepoint)) {
            while (idx < paragraph.size() && isWhitespace(paragraph[idx].codepoint)) {
                idx += 1;
            }
        } else {
            while (idx < paragraph.size() && !isWhitespace(paragraph[idx].codepoint)) {
                idx += 1;
            }
        }
        const size_t spanEnd = idx;
        const size_t spanCount = spanEnd - spanStart;

        const float spanWidth = measureSequenceWidth(
            atlas,
            style.fontSize,
            style.letterSpacing,
            paragraph.data() + spanStart,
            spanCount);
        const float joinWidth = currentLine.chars.empty()
            ? 0.0f
            : (pairKerning(atlas, currentLine.chars.back(), paragraph[spanStart], style.fontSize) +
                style.letterSpacing);
        const float candidateWidth = currentWidth + joinWidth + spanWidth;

        if (candidateWidth <= targetWidth) {
            currentLine.chars.insert(
                currentLine.chars.end(),
                paragraph.begin() + static_cast<std::ptrdiff_t>(spanStart),
                paragraph.begin() + static_cast<std::ptrdiff_t>(spanEnd));
            currentWidth = candidateWidth;
            continue;
        }

        if (!currentLine.chars.empty()) {
            trimTrailingSpaces(currentLine.chars);
            outLines.push_back(std::move(currentLine));
            currentLine = RawLine{};
            currentWidth = 0.0f;
            idx = spanStart;
            continue;
        }

        for (size_t c = spanStart; c < spanEnd; c++) {
            const float charJoin = currentLine.chars.empty()
                ? 0.0f
                : (pairKerning(atlas, currentLine.chars.back(), paragraph[c], style.fontSize) +
                    style.letterSpacing);
            const float nextWidth = currentWidth + charJoin + paragraph[c].glyph.advanceX;

            if (!currentLine.chars.empty() && nextWidth > targetWidth) {
                outLines.push_back(std::move(currentLine));
                currentLine = RawLine{};
                currentLine.chars.push_back(paragraph[c]);
                currentWidth = paragraph[c].glyph.advanceX;
            } else {
                currentLine.chars.push_back(paragraph[c]);
                currentWidth = nextWidth;
            }
        }
    }

    trimTrailingSpaces(currentLine.chars);
    if (!currentLine.chars.empty() || outLines.size() == initialLineCount) {
        outLines.push_back(std::move(currentLine));
    }
}

void wrapParagraph(
    const FontAtlas& atlas,
    const TextStyle& style,
    const std::vector<ShapedChar>& paragraph,
    float maxWidth,
    std::vector<RawLine>& outLines) {
    if (!style.wrap || maxWidth <= 0.0f) {
        outLines.push_back(RawLine{paragraph});
        return;
    }

    std::vector<RawLine> greedy;
    wrapParagraphGreedy(atlas, style, paragraph, maxWidth, greedy);

    if (!style.balance || greedy.size() <= 1 ||
        static_cast<int>(greedy.size()) > kMaxBalancedLines) {
        for (RawLine& line : greedy) {
            outLines.push_back(std::move(line));
        }
        return;
    }

    const size_t targetLines = greedy.size();
    float low = maxWidth / static_cast<float>(targetLines);
    float high = maxWidth;

    for (int step = 0; step < kBalanceSearchSteps; step++) {
        const float mid = (low + high) * 0.5f;
        std::vector<RawLine> attempt;
        wrapParagraphGreedy(atlas, style, paragraph, mid, attempt);
        if (attempt.size() <= targetLines) {
            high = mid;
        } else {
            low = mid;
        }
    }

    std::vector<RawLine> balanced;
    wrapParagraphGreedy(atlas, style, paragraph, high, balanced);
    const std::vector<RawLine>& chosen = balanced.size() <= targetLines ? balanced : greedy;
    for (const RawLine& line : chosen) {
        outLines.push_back(line);
    }
}

void truncateLineWithEllipsis(
    const FontAtlas& atlas,
    const TextStyle& style,
    RawLine& line,
    float maxWidth,
    const std::vector<ShapedChar>& ellipsisTokens) {
    trimTrailingSpaces(line.chars);
    const float ellipsisWidth = measureSequenceWidth(
        atlas,
        style.fontSize,
        style.letterSpacing,
        ellipsisTokens.data(),
        ellipsisTokens.size());

    if (maxWidth <= ellipsisWidth || ellipsisTokens.empty()) {
        line.chars = ellipsisTokens;
        return;
    }

    float baseWidth = measureSequenceWidth(
        atlas,
        style.fontSize,
        style.letterSpacing,
        line.chars.data(),
        line.chars.size());

    while (!line.chars.empty()) {
        if (!isWhitespace(line.chars.back().codepoint)) {
            const float joinWidth = pairKerning(
                atlas,
                line.chars.back(),
                ellipsisTokens.front(),
                style.fontSize) + style.letterSpacing;
            if (baseWidth + joinWidth + ellipsisWidth <= maxWidth) {
                line.chars.insert(line.chars.end(), ellipsisTokens.begin(), ellipsisTokens.end());
                return;
            }
        }

        const ShapedChar removed = line.chars.back();
        line.chars.pop_back();
        baseWidth -= removed.glyph.advanceX;
        if (!line.chars.empty()) {
            baseWidth -= pairKerning(atlas, line.chars.back(), removed, style.fontSize);
            baseWidth -= style.letterSpacing;
        } else {
            baseWidth = 0.0f;
        }
    }

    line.chars = ellipsisTokens;
}
}

TextLayoutResult TextLayout::build(
    FontAtlas& atlas,
    std::string_view utf8Text,
    const TextStyle& style,
    float maxWidth) {
    TextLayoutResult result;
    if (utf8Text.empty() || style.fontSize <= 0.0f) {
        return result;
    }

    const uint32_t primarySlot = atlas.findFontSlot(style.fontFamily);
    std::vector<std::vector<ShapedChar>> paragraphs(1);
    size_t cursor = 0;
    while (cursor < utf8Text.size()) {
        const uint32_t cp = Utf8::decodeNext(utf8Text, cursor);
        if (cp == '\r') {
            continue;
        }
        if (cp == '\n') {
            paragraphs.emplace_back();
            continue;
        }
        if (cp == '\t') {
            const AtlasGlyph& space = atlas.queryGlyphForSlot(
                primarySlot,
                ' ',
                style.fontSize,
                style.fontWeight);
            for (int s = 0; s < kTabSpaces; s++) {
                paragraphs.back().push_back(ShapedChar{' ', space});
            }
            continue;
        }

        const AtlasGlyph& glyph = atlas.queryGlyphForSlot(
            primarySlot,
            cp,
            style.fontSize,
            style.fontWeight);
        paragraphs.back().push_back(ShapedChar{cp, glyph});
    }

    std::vector<RawLine> lines;
    for (const auto& paragraph : paragraphs) {
        wrapParagraph(atlas, style, paragraph, maxWidth, lines);
    }

    if (style.lineClamp > 0 && static_cast<int>(lines.size()) > style.lineClamp) {
        lines.resize(static_cast<size_t>(style.lineClamp));
        result.wasTruncated = true;
        const std::vector<ShapedChar> ellipsisTokens = buildEllipsisTokens(atlas, primarySlot, style);
        if (maxWidth > 0.0f) {
            truncateLineWithEllipsis(atlas, style, lines.back(), maxWidth, ellipsisTokens);
        } else {
            trimTrailingSpaces(lines.back().chars);
            lines.back().chars.insert(
                lines.back().chars.end(),
                ellipsisTokens.begin(),
                ellipsisTokens.end());
        }
    }

    if (style.ellipsis && maxWidth > 0.0f) {
        const std::vector<ShapedChar> ellipsisTokens = buildEllipsisTokens(atlas, primarySlot, style);
        for (RawLine& line : lines) {
            const float width = measureSequenceWidth(
                atlas,
                style.fontSize,
                style.letterSpacing,
                line.chars.data(),
                line.chars.size());
            if (width > maxWidth) {
                truncateLineWithEllipsis(atlas, style, line, maxWidth, ellipsisTokens);
                result.wasTruncated = true;
            }
        }
    }

    const FontMetrics fontMetrics = atlas.metrics(style.fontFamily, style.fontSize);
    const float lineAdvance = std::max(
        style.fontSize * std::max(kMinLineHeightMultiplier, style.lineHeightMultiplier),
        fontMetrics.ascent - fontMetrics.descent);
    const float leadingOffset = (lineAdvance - (fontMetrics.ascent - fontMetrics.descent)) * 0.5f;

    std::vector<float> lineWidths(lines.size(), 0.0f);
    float maxLineWidth = 0.0f;
    for (size_t i = 0; i < lines.size(); i++) {
        lineWidths[i] = measureSequenceWidth(
            atlas,
            style.fontSize,
            style.letterSpacing,
            lines[i].chars.data(),
            lines[i].chars.size());
        maxLineWidth = std::max(maxLineWidth, lineWidths[i]);
    }

    const float alignmentWidth = maxWidth > 0.0f ? maxWidth : maxLineWidth;

    for (size_t lineIdx = 0; lineIdx < lines.size(); lineIdx++) {
        const RawLine& line = lines[lineIdx];
        float startX = 0.0f;
        if (style.align == TextAlign::Center) {
            startX = (alignmentWidth - lineWidths[lineIdx]) * 0.5f;
        } else if (style.align == TextAlign::Right) {
            startX = alignmentWidth - lineWidths[lineIdx];
        }

        const float baselineY = std::round(
            static_cast<float>(lineIdx) * lineAdvance + leadingOffset + fontMetrics.ascent);
        float penX = startX;

        for (size_t i = 0; i < line.chars.size(); i++) {
            const ShapedChar& ch = line.chars[i];
            if (i > 0) {
                penX += pairKerning(atlas, line.chars[i - 1], ch, style.fontSize);
                penX += style.letterSpacing;
            }

            const AtlasGlyph& latestGlyph = atlas.queryGlyphForSlot(
                primarySlot,
                ch.codepoint,
                style.fontSize,
                style.fontWeight);

            PositionedGlyph placed;
            placed.codepoint = ch.codepoint;
            placed.uvMin = latestGlyph.uvMin;
            placed.uvMax = latestGlyph.uvMax;
            placed.lineIndex = static_cast<int>(lineIdx);
            placed.hasGeometry = latestGlyph.hasGeometry;
            placed.quad = Rect(
                std::round(penX + latestGlyph.bearing.x),
                baselineY + latestGlyph.bearing.y,
                latestGlyph.size.x,
                latestGlyph.size.y);
            result.glyphs.push_back(placed);

            penX += latestGlyph.advanceX;
        }
    }

    result.lineCount = static_cast<int>(lines.size());
    result.measuredSize = Vec2(
        maxLineWidth,
        static_cast<float>(lines.size()) * lineAdvance);
    return result;
}
}
