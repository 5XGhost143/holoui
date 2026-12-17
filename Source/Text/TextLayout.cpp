#include "Text/TextLayout.h"

#include "Text/Utf8.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace holo {
namespace {
constexpr uint32_t kEllipsisCodepoint = 0x2026u;
constexpr int kMaxBalancedLines = 6;
constexpr int kBalanceSearchSteps = 8;
constexpr int kTabSpaces = 4;
constexpr int kFallbackEllipsisDots = 3;
constexpr float kMinLineHeightMultiplier = 0.5f;
constexpr size_t kMaxTextLayoutCacheEntries = 512;
constexpr uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;

struct ShapedChar {
    uint32_t codepoint = 0;
    AtlasGlyph glyph;
};

struct SpanRange {
    size_t offset = 0;
    size_t count = 0;
};

struct TextLayoutScratch {
    std::vector<ShapedChar> paragraphChars;
    std::vector<SpanRange> paragraphs;
    std::vector<ShapedChar> lineChars;
    std::vector<SpanRange> lines;
    std::vector<ShapedChar> tempChars;
    std::vector<SpanRange> tempLines;
    std::vector<float> lineWidths;
    std::vector<ShapedChar> ellipsisTokens;
};

thread_local TextLayoutScratch gTextScratch;

uint64_t hashMixU64(uint64_t h, uint64_t value) {
    h ^= value;
    h *= kFnvPrime;
    return h;
}

uint64_t hashMixFloat(uint64_t h, float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return hashMixU64(h, static_cast<uint64_t>(bits));
}

uint64_t hashTextLayoutKey(std::string_view text, const TextStyle& style, float maxWidth) {
    uint64_t h = kFnvOffset;
    for (char ch : text) {
        h ^= static_cast<uint8_t>(ch);
        h *= kFnvPrime;
    }
    h = hashMixU64(h, 0xffULL);
    for (char ch : style.fontFamily) {
        h ^= static_cast<uint8_t>(ch);
        h *= kFnvPrime;
    }
    h = hashMixFloat(h, style.fontSize);
    h = hashMixU64(h, static_cast<uint64_t>(style.fontWeight));
    h = hashMixFloat(h, style.lineHeightMultiplier);
    h = hashMixFloat(h, style.letterSpacing);
    h = hashMixU64(h, static_cast<uint64_t>(style.align));
    h = hashMixU64(h, style.wrap ? 1ULL : 0ULL);
    h = hashMixU64(h, style.ellipsis ? 1ULL : 0ULL);
    h = hashMixU64(h, static_cast<uint64_t>(style.lineClamp));
    h = hashMixU64(h, style.balance ? 1ULL : 0ULL);
    h = hashMixU64(h, static_cast<uint64_t>(style.decoration));
    h = hashMixFloat(h, style.underlineOffset);
    h = hashMixFloat(h, style.decorationThickness);
    h = hashMixU64(h, static_cast<uint64_t>(style.transform));
    h = hashMixU64(h, static_cast<uint64_t>(style.whiteSpace));
    h = hashMixU64(h, style.tabularNums ? 1ULL : 0ULL);
    h = hashMixFloat(h, maxWidth);
    return h == 0 ? 1 : h;
}

bool textLayoutMatches(const TextStyle& cached, const TextStyle& query) {
    return cached.fontFamily == query.fontFamily &&
        cached.fontSize == query.fontSize &&
        cached.fontWeight == query.fontWeight &&
        cached.lineHeightMultiplier == query.lineHeightMultiplier &&
        cached.letterSpacing == query.letterSpacing &&
        cached.align == query.align &&
        cached.wrap == query.wrap &&
        cached.ellipsis == query.ellipsis &&
        cached.lineClamp == query.lineClamp &&
        cached.balance == query.balance &&
        cached.decoration == query.decoration &&
        cached.underlineOffset == query.underlineOffset &&
        cached.decorationThickness == query.decorationThickness &&
        cached.transform == query.transform &&
        cached.whiteSpace == query.whiteSpace &&
        cached.tabularNums == query.tabularNums;
}

bool isWhitespace(uint32_t cp) {
    return cp == ' ' || cp == '\t';
}

bool isDigitCodepoint(uint32_t cp) {
    return cp >= '0' && cp <= '9';
}

uint32_t toUpperCodepoint(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') {
        return cp - ('a' - 'A');
    }
    if ((cp >= 0xE0u && cp <= 0xF6u) || (cp >= 0xF8u && cp <= 0xFEu)) {
        return cp - 0x20u;
    }
    return cp;
}

uint32_t toLowerCodepoint(uint32_t cp) {
    if (cp >= 'A' && cp <= 'Z') {
        return cp + ('a' - 'A');
    }
    if ((cp >= 0xC0u && cp <= 0xD6u) || (cp >= 0xD8u && cp <= 0xDEu)) {
        return cp + 0x20u;
    }
    return cp;
}

uint32_t applyTextTransform(uint32_t cp, TextTransform transform, bool atWordStart) {
    if (transform == TextTransform::Uppercase) {
        return toUpperCodepoint(cp);
    }
    if (transform == TextTransform::Lowercase) {
        return toLowerCodepoint(cp);
    }
    if (transform == TextTransform::Capitalize) {
        return atWordStart ? toUpperCodepoint(cp) : toLowerCodepoint(cp);
    }
    return cp;
}

float computeTabularDigitAdvance(
    FontAtlas& atlas,
    uint32_t primarySlot,
    const TextStyle& style) {
    float maxAdvance = 0.0f;
    for (uint32_t digit = '0'; digit <= '9'; digit++) {
        const AtlasGlyph& glyph = atlas.queryGlyphForSlot(
            primarySlot,
            digit,
            style.fontSize,
            style.fontWeight);
        maxAdvance = std::max(maxAdvance, glyph.advanceX);
    }
    return maxAdvance;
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

void trimTrailingSpaces(std::vector<ShapedChar>& chars, size_t lineOffset, size_t& count) {
    while (count > 0 && isWhitespace(chars[lineOffset + count - 1].codepoint)) {
        chars.pop_back();
        count -= 1;
    }
}

void buildEllipsisTokens(
    FontAtlas& atlas,
    uint32_t primarySlot,
    const TextStyle& style,
    std::vector<ShapedChar>& outTokens) {
    outTokens.clear();
    const AtlasGlyph& single = atlas.queryGlyphForSlot(
        primarySlot,
        kEllipsisCodepoint,
        style.fontSize,
        style.fontWeight);
    if (single.glyphIndex != 0) {
        outTokens.push_back(ShapedChar{kEllipsisCodepoint, single});
        return;
    }

    const AtlasGlyph& dot = atlas.queryGlyphForSlot(
        primarySlot,
        '.',
        style.fontSize,
        style.fontWeight);
    for (int i = 0; i < kFallbackEllipsisDots; i++) {
        outTokens.push_back(ShapedChar{'.', dot});
    }
}

void wrapParagraphGreedy(
    const FontAtlas& atlas,
    const TextStyle& style,
    const ShapedChar* paragraph,
    size_t paragraphCount,
    float targetWidth,
    std::vector<ShapedChar>& outChars,
    std::vector<SpanRange>& outLines) {
    if (paragraphCount == 0) {
        outLines.push_back(SpanRange{outChars.size(), 0});
        return;
    }

    const size_t initialLineCount = outLines.size();
    size_t idx = 0;
    size_t lineStart = outChars.size();
    size_t lineCount = 0;
    float currentWidth = 0.0f;

    while (idx < paragraphCount) {
        if (lineCount == 0) {
            while (idx < paragraphCount && isWhitespace(paragraph[idx].codepoint)) {
                idx += 1;
            }
            if (idx >= paragraphCount) {
                break;
            }
        }

        const size_t spanStart = idx;
        if (isWhitespace(paragraph[idx].codepoint)) {
            while (idx < paragraphCount && isWhitespace(paragraph[idx].codepoint)) {
                idx += 1;
            }
        } else {
            while (idx < paragraphCount && !isWhitespace(paragraph[idx].codepoint)) {
                idx += 1;
            }
        }
        const size_t spanEnd = idx;
        const size_t spanCount = spanEnd - spanStart;

        const float spanWidth = measureSequenceWidth(
            atlas,
            style.fontSize,
            style.letterSpacing,
            paragraph + spanStart,
            spanCount);
        const float joinWidth = lineCount == 0
            ? 0.0f
            : (pairKerning(atlas, outChars.back(), paragraph[spanStart], style.fontSize) +
                style.letterSpacing);
        const float candidateWidth = currentWidth + joinWidth + spanWidth;

        if (candidateWidth <= targetWidth) {
            outChars.insert(outChars.end(), paragraph + spanStart, paragraph + spanEnd);
            lineCount += spanCount;
            currentWidth = candidateWidth;
            continue;
        }

        if (lineCount > 0) {
            trimTrailingSpaces(outChars, lineStart, lineCount);
            outLines.push_back(SpanRange{lineStart, lineCount});
            lineStart = outChars.size();
            lineCount = 0;
            currentWidth = 0.0f;
            idx = spanStart;
            continue;
        }

        for (size_t c = spanStart; c < spanEnd; c++) {
            const float charJoin = lineCount == 0
                ? 0.0f
                : (pairKerning(atlas, outChars.back(), paragraph[c], style.fontSize) +
                    style.letterSpacing);
            const float nextWidth = currentWidth + charJoin + paragraph[c].glyph.advanceX;

            if (lineCount > 0 && nextWidth > targetWidth) {
                outLines.push_back(SpanRange{lineStart, lineCount});
                lineStart = outChars.size();
                outChars.push_back(paragraph[c]);
                lineCount = 1;
                currentWidth = paragraph[c].glyph.advanceX;
            } else {
                outChars.push_back(paragraph[c]);
                lineCount += 1;
                currentWidth = nextWidth;
            }
        }
    }

    trimTrailingSpaces(outChars, lineStart, lineCount);
    if (lineCount > 0 || outLines.size() == initialLineCount) {
        outLines.push_back(SpanRange{lineStart, lineCount});
    }
}

void wrapParagraph(
    const FontAtlas& atlas,
    const TextStyle& style,
    const ShapedChar* paragraph,
    size_t paragraphCount,
    float maxWidth,
    TextLayoutScratch& scratch) {
    if (!style.wrap || maxWidth <= 0.0f) {
        const size_t offset = scratch.lineChars.size();
        scratch.lineChars.insert(scratch.lineChars.end(), paragraph, paragraph + paragraphCount);
        scratch.lines.push_back(SpanRange{offset, paragraphCount});
        return;
    }

    const size_t greedyCharStart = scratch.lineChars.size();
    const size_t greedyLineStart = scratch.lines.size();
    wrapParagraphGreedy(
        atlas,
        style,
        paragraph,
        paragraphCount,
        maxWidth,
        scratch.lineChars,
        scratch.lines);
    const size_t greedyLineCount = scratch.lines.size() - greedyLineStart;

    if (!style.balance || greedyLineCount <= 1 ||
        static_cast<int>(greedyLineCount) > kMaxBalancedLines) {
        return;
    }

    float low = maxWidth / static_cast<float>(greedyLineCount);
    float high = maxWidth;

    for (int step = 0; step < kBalanceSearchSteps; step++) {
        const float mid = (low + high) * 0.5f;
        scratch.tempChars.clear();
        scratch.tempLines.clear();
        wrapParagraphGreedy(
            atlas,
            style,
            paragraph,
            paragraphCount,
            mid,
            scratch.tempChars,
            scratch.tempLines);
        if (scratch.tempLines.size() <= greedyLineCount) {
            high = mid;
        } else {
            low = mid;
        }
    }

    scratch.tempChars.clear();
    scratch.tempLines.clear();
    wrapParagraphGreedy(
        atlas,
        style,
        paragraph,
        paragraphCount,
        high,
        scratch.tempChars,
        scratch.tempLines);

    if (scratch.tempLines.size() <= greedyLineCount) {
        scratch.lineChars.resize(greedyCharStart);
        scratch.lines.resize(greedyLineStart);
        const size_t baseOffset = scratch.lineChars.size();
        scratch.lineChars.insert(
            scratch.lineChars.end(),
            scratch.tempChars.begin(),
            scratch.tempChars.end());
        for (const SpanRange& l : scratch.tempLines) {
            scratch.lines.push_back(SpanRange{baseOffset + l.offset, l.count});
        }
    }
}

void truncateLineWithEllipsis(
    const FontAtlas& atlas,
    const TextStyle& style,
    SpanRange& line,
    float maxWidth,
    const std::vector<ShapedChar>& ellipsisTokens,
    std::vector<ShapedChar>& allLineChars) {
    std::vector<ShapedChar>& working = gTextScratch.tempChars;
    working.assign(
        allLineChars.begin() + static_cast<std::ptrdiff_t>(line.offset),
        allLineChars.begin() + static_cast<std::ptrdiff_t>(line.offset + line.count));

    while (!working.empty() && isWhitespace(working.back().codepoint)) {
        working.pop_back();
    }

    const float ellipsisWidth = measureSequenceWidth(
        atlas,
        style.fontSize,
        style.letterSpacing,
        ellipsisTokens.data(),
        ellipsisTokens.size());

    if (maxWidth <= ellipsisWidth || ellipsisTokens.empty()) {
        const size_t newOffset = allLineChars.size();
        allLineChars.insert(allLineChars.end(), ellipsisTokens.begin(), ellipsisTokens.end());
        line.offset = newOffset;
        line.count = ellipsisTokens.size();
        return;
    }

    float baseWidth = measureSequenceWidth(
        atlas,
        style.fontSize,
        style.letterSpacing,
        working.data(),
        working.size());

    bool appended = false;
    while (!working.empty()) {
        if (!isWhitespace(working.back().codepoint)) {
            const float joinWidth = pairKerning(
                atlas,
                working.back(),
                ellipsisTokens.front(),
                style.fontSize) + style.letterSpacing;
            if (baseWidth + joinWidth + ellipsisWidth <= maxWidth) {
                working.insert(working.end(), ellipsisTokens.begin(), ellipsisTokens.end());
                appended = true;
                break;
            }
        }

        const ShapedChar removed = working.back();
        working.pop_back();
        baseWidth -= removed.glyph.advanceX;
        if (!working.empty()) {
            baseWidth -= pairKerning(atlas, working.back(), removed, style.fontSize);
            baseWidth -= style.letterSpacing;
        } else {
            baseWidth = 0.0f;
        }
    }

    if (!appended) {
        working.assign(ellipsisTokens.begin(), ellipsisTokens.end());
    }
    const size_t newOffset = allLineChars.size();
    allLineChars.insert(allLineChars.end(), working.begin(), working.end());
    line.offset = newOffset;
    line.count = working.size();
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
    const float tabularAdvance = style.tabularNums
        ? computeTabularDigitAdvance(atlas, primarySlot, style)
        : 0.0f;
    const bool preserveWhitespace =
        style.whiteSpace == WhiteSpace::Pre || style.whiteSpace == WhiteSpace::PreWrap;

    TextStyle effectiveStyle = style;
    if (style.whiteSpace == WhiteSpace::Nowrap || style.whiteSpace == WhiteSpace::Pre) {
        effectiveStyle.wrap = false;
    } else if (style.whiteSpace == WhiteSpace::PreWrap) {
        effectiveStyle.wrap = true;
    }

    TextLayoutScratch& scratch = gTextScratch;
    scratch.paragraphChars.clear();
    scratch.paragraphs.clear();
    scratch.lineChars.clear();
    scratch.lines.clear();

    size_t currentParaOffset = 0;
    size_t cursor = 0;
    bool atWordStart = true;
    while (cursor < utf8Text.size()) {
        uint32_t cp = Utf8::decodeNext(utf8Text, cursor);
        if (cp == '\r') {
            continue;
        }
        if (cp == '\n') {
            scratch.paragraphs.push_back(
                SpanRange{currentParaOffset, scratch.paragraphChars.size() - currentParaOffset});
            currentParaOffset = scratch.paragraphChars.size();
            atWordStart = true;
            continue;
        }
        if (cp == '\t') {
            const AtlasGlyph& space = atlas.queryGlyphForSlot(
                primarySlot,
                ' ',
                effectiveStyle.fontSize,
                effectiveStyle.fontWeight);
            for (int s = 0; s < kTabSpaces; s++) {
                scratch.paragraphChars.push_back(ShapedChar{' ', space});
            }
            atWordStart = true;
            continue;
        }
        if (!preserveWhitespace && cp == ' ') {
            if (scratch.paragraphChars.size() > currentParaOffset &&
                scratch.paragraphChars.back().codepoint == ' ') {
                atWordStart = true;
                continue;
            }
        }

        const bool spaceNow = isWhitespace(cp);
        cp = applyTextTransform(cp, effectiveStyle.transform, atWordStart);
        atWordStart = spaceNow;

        AtlasGlyph glyph = atlas.queryGlyphForSlot(
            primarySlot,
            cp,
            effectiveStyle.fontSize,
            effectiveStyle.fontWeight);
        if (effectiveStyle.tabularNums && isDigitCodepoint(cp) && tabularAdvance > 0.0f) {
            glyph.advanceX = tabularAdvance;
        }
        scratch.paragraphChars.push_back(ShapedChar{cp, glyph});
    }
    scratch.paragraphs.push_back(
        SpanRange{currentParaOffset, scratch.paragraphChars.size() - currentParaOffset});

    for (const SpanRange& para : scratch.paragraphs) {
        const ShapedChar* ptr = para.count > 0
            ? scratch.paragraphChars.data() + para.offset
            : nullptr;
        wrapParagraph(atlas, effectiveStyle, ptr, para.count, maxWidth, scratch);
    }

    if (effectiveStyle.lineClamp > 0 &&
        static_cast<int>(scratch.lines.size()) > effectiveStyle.lineClamp) {
        scratch.lines.resize(static_cast<size_t>(effectiveStyle.lineClamp));
        result.wasTruncated = true;
        buildEllipsisTokens(atlas, primarySlot, effectiveStyle, scratch.ellipsisTokens);
        if (maxWidth > 0.0f) {
            truncateLineWithEllipsis(
                atlas,
                effectiveStyle,
                scratch.lines.back(),
                maxWidth,
                scratch.ellipsisTokens,
                scratch.lineChars);
        } else {
            SpanRange& back = scratch.lines.back();
            while (back.count > 0 &&
                isWhitespace(scratch.lineChars[back.offset + back.count - 1].codepoint)) {
                back.count -= 1;
            }
            const size_t newOffset = scratch.lineChars.size();
            scratch.lineChars.insert(
                scratch.lineChars.end(),
                scratch.lineChars.begin() + static_cast<std::ptrdiff_t>(back.offset),
                scratch.lineChars.begin() + static_cast<std::ptrdiff_t>(back.offset + back.count));
            scratch.lineChars.insert(
                scratch.lineChars.end(),
                scratch.ellipsisTokens.begin(),
                scratch.ellipsisTokens.end());
            back.offset = newOffset;
            back.count += scratch.ellipsisTokens.size();
        }
    }

    if (effectiveStyle.ellipsis && maxWidth > 0.0f) {
        buildEllipsisTokens(atlas, primarySlot, effectiveStyle, scratch.ellipsisTokens);
        for (SpanRange& line : scratch.lines) {
            const ShapedChar* linePtr = line.count > 0
                ? scratch.lineChars.data() + line.offset
                : nullptr;
            const float width = measureSequenceWidth(
                atlas,
                effectiveStyle.fontSize,
                effectiveStyle.letterSpacing,
                linePtr,
                line.count);
            if (width > maxWidth) {
                truncateLineWithEllipsis(
                    atlas,
                    effectiveStyle,
                    line,
                    maxWidth,
                    scratch.ellipsisTokens,
                    scratch.lineChars);
                result.wasTruncated = true;
            }
        }
    }

    const FontMetrics fontMetrics = atlas.metrics(effectiveStyle.fontFamily, effectiveStyle.fontSize);
    const float lineAdvance = std::max(
        effectiveStyle.fontSize * std::max(kMinLineHeightMultiplier, effectiveStyle.lineHeightMultiplier),
        fontMetrics.ascent - fontMetrics.descent);
    const float leadingOffset = (lineAdvance - (fontMetrics.ascent - fontMetrics.descent)) * 0.5f;

    scratch.lineWidths.assign(scratch.lines.size(), 0.0f);
    float maxLineWidth = 0.0f;
    size_t totalGlyphEstimate = 0;
    for (size_t i = 0; i < scratch.lines.size(); i++) {
        const SpanRange& line = scratch.lines[i];
        totalGlyphEstimate += line.count;
        const ShapedChar* linePtr = line.count > 0
            ? scratch.lineChars.data() + line.offset
            : nullptr;
        scratch.lineWidths[i] = measureSequenceWidth(
            atlas,
            effectiveStyle.fontSize,
            effectiveStyle.letterSpacing,
            linePtr,
            line.count);
        maxLineWidth = std::max(maxLineWidth, scratch.lineWidths[i]);
    }

    result.lines.reserve(scratch.lines.size());
    result.glyphs.reserve(totalGlyphEstimate);
    const float alignmentWidth = maxWidth > 0.0f ? maxWidth : maxLineWidth;

    for (size_t lineIdx = 0; lineIdx < scratch.lines.size(); lineIdx++) {
        const SpanRange& line = scratch.lines[lineIdx];
        float startX = 0.0f;
        if (effectiveStyle.align == TextAlign::Center) {
            startX = (alignmentWidth - scratch.lineWidths[lineIdx]) * 0.5f;
        } else if (effectiveStyle.align == TextAlign::Right) {
            startX = alignmentWidth - scratch.lineWidths[lineIdx];
        }

        const float baselineY = std::round(
            static_cast<float>(lineIdx) * lineAdvance + leadingOffset + fontMetrics.ascent);
        result.lines.push_back(
            TextLineSpan{startX, baselineY, scratch.lineWidths[lineIdx], fontMetrics.ascent});
        float penX = startX;

        const ShapedChar* linePtr = line.count > 0
            ? scratch.lineChars.data() + line.offset
            : nullptr;
        for (size_t i = 0; i < line.count; i++) {
            const ShapedChar& ch = linePtr[i];
            if (i > 0) {
                penX += pairKerning(atlas, linePtr[i - 1], ch, effectiveStyle.fontSize);
                penX += effectiveStyle.letterSpacing;
            }

            const AtlasGlyph& latestGlyph = atlas.queryGlyphForSlot(
                primarySlot,
                ch.codepoint,
                effectiveStyle.fontSize,
                effectiveStyle.fontWeight);
            const float cellAdvance = (effectiveStyle.tabularNums &&
                isDigitCodepoint(ch.codepoint) && tabularAdvance > 0.0f)
                ? tabularAdvance
                : latestGlyph.advanceX;
            const float glyphCenterOffset = (cellAdvance - latestGlyph.advanceX) * 0.5f;

            PositionedGlyph placed;
            placed.codepoint = ch.codepoint;
            placed.uvMin = latestGlyph.uvMin;
            placed.uvMax = latestGlyph.uvMax;
            placed.lineIndex = static_cast<int>(lineIdx);
            placed.hasGeometry = latestGlyph.hasGeometry;
            placed.quad = Rect(
                std::round(penX + glyphCenterOffset + latestGlyph.bearing.x),
                baselineY + latestGlyph.bearing.y,
                latestGlyph.size.x,
                latestGlyph.size.y);
            result.glyphs.push_back(placed);

            penX += cellAdvance;
        }
    }

    result.lineCount = static_cast<int>(scratch.lines.size());
    result.measuredSize = Vec2(
        maxLineWidth,
        static_cast<float>(scratch.lines.size()) * lineAdvance);
    return result;
}

const TextLayoutResult& TextLayoutCache::resolve(
    FontAtlas& atlas,
    std::string_view utf8Text,
    const TextStyle& style,
    float maxWidth,
    uint64_t currentFrame,
    int& outOldAtlasW,
    int& outOldAtlasH) {
    const uint64_t key = hashTextLayoutKey(utf8Text, style, maxWidth);
    const int oldW = atlas.atlasWidth();
    const int oldH = atlas.atlasHeight();
    outOldAtlasW = oldW;
    outOldAtlasH = oldH;

    if (const CachedEntry* hit = _cache.find(key, currentFrame)) {
        if (hit->atlasWidth == oldW &&
            hit->atlasHeight == oldH &&
            hit->maxWidth == maxWidth &&
            hit->text == utf8Text &&
            textLayoutMatches(hit->style, style)) {
            return hit->result;
        }
    }

    TextLayoutResult built = TextLayout::build(atlas, utf8Text, style, maxWidth);
    const int newW = atlas.atlasWidth();
    const int newH = atlas.atlasHeight();

    CachedEntry entry;
    entry.text.assign(utf8Text);
    entry.style = style;
    entry.maxWidth = maxWidth;
    entry.atlasWidth = newW;
    entry.atlasHeight = newH;
    entry.result = std::move(built);
    const CachedEntry& stored = _cache.insert(
        key,
        std::move(entry),
        currentFrame,
        kMaxTextLayoutCacheEntries);
    return stored.result;
}

void TextLayoutCache::sweep(uint64_t currentFrame, uint64_t ttlFrames) {
    _cache.sweep(currentFrame, ttlFrames);
}
}
