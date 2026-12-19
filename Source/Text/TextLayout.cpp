#include "Text/TextLayout.h"

#include "Text/TextShaper.h"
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
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float advanceDeltaX = 0.0f;
    uint32_t clusterByte = 0;
    uint8_t bidiLevel = 0;
    bool isMark = false;
    bool glyphPreShaped = false;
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

uint64_t hashTextLayoutKey(
    std::string_view text,
    const TextStyle& style,
    float maxWidth,
    float rasterScale) {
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
    h = hashMixU64(h, style.italic ? 1ULL : 0ULL);
    h = hashMixFloat(h, style.lineHeightMultiplier);
    h = hashMixFloat(h, style.letterSpacing);
    h = hashMixU64(h, static_cast<uint64_t>(style.align));
    h = hashMixU64(h, style.wrap ? 1ULL : 0ULL);
    h = hashMixU64(h, style.ellipsis ? 1ULL : 0ULL);
    h = hashMixU64(h, static_cast<uint64_t>(style.lineClamp));
    h = hashMixU64(h, style.balance ? 1ULL : 0ULL);
    h = hashMixU64(h, static_cast<uint64_t>(style.decoration));
    h = hashMixU64(h, static_cast<uint64_t>(style.decorationStyle));
    h = hashMixFloat(h, style.underlineOffset);
    h = hashMixFloat(h, style.decorationThickness);
    h = hashMixFloat(h, style.textIndent);
    h = hashMixFloat(h, style.wordSpacing);
    h = hashMixU64(h, style.textBoxTrim ? 1ULL : 0ULL);
    h = hashMixU64(h, static_cast<uint64_t>(style.transform));
    h = hashMixU64(h, static_cast<uint64_t>(style.whiteSpace));
    h = hashMixU64(h, style.tabularNums ? 1ULL : 0ULL);
    h = hashMixU64(h, style.ligatures ? 1ULL : 0ULL);
    h = hashMixU64(h, style.kerning ? 1ULL : 0ULL);
    h = hashMixFloat(h, maxWidth);
    h = hashMixFloat(h, rasterScale);
    return h == 0 ? 1 : h;
}

bool textLayoutMatches(const TextStyle& cached, const TextStyle& query) {
    return cached.fontFamily == query.fontFamily &&
        cached.fontSize == query.fontSize &&
        cached.fontWeight == query.fontWeight &&
        cached.italic == query.italic &&
        cached.lineHeightMultiplier == query.lineHeightMultiplier &&
        cached.letterSpacing == query.letterSpacing &&
        cached.align == query.align &&
        cached.wrap == query.wrap &&
        cached.ellipsis == query.ellipsis &&
        cached.lineClamp == query.lineClamp &&
        cached.balance == query.balance &&
        cached.decoration == query.decoration &&
        cached.decorationStyle == query.decorationStyle &&
        cached.underlineOffset == query.underlineOffset &&
        cached.decorationThickness == query.decorationThickness &&
        cached.textIndent == query.textIndent &&
        cached.wordSpacing == query.wordSpacing &&
        cached.textBoxTrim == query.textBoxTrim &&
        cached.transform == query.transform &&
        cached.whiteSpace == query.whiteSpace &&
        cached.tabularNums == query.tabularNums &&
        cached.ligatures == query.ligatures &&
        cached.kerning == query.kerning;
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
            style.fontWeight,
            style.italic);
        maxAdvance = std::max(maxAdvance, glyph.advanceX);
    }
    return maxAdvance;
}

float pairKerning(
    const FontAtlas& atlas,
    const ShapedChar& left,
    const ShapedChar& right,
    float fontSize,
    bool kerningEnabled) {
    if (!kerningEnabled || left.isMark || right.isMark || left.advanceDeltaX != 0.0f) {
        return 0.0f;
    }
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
    size_t count,
    float wordSpacing = 0.0f,
    bool kerningEnabled = true) {
    if (count == 0) {
        return 0.0f;
    }

    float width = 0.0f;
    size_t prevBase = 0;
    bool hasPrevBase = false;
    for (size_t i = 0; i < count; i++) {
        if (chars[i].isMark) {
            continue;
        }
        if (hasPrevBase) {
            width += pairKerning(atlas, chars[prevBase], chars[i], fontSize, kerningEnabled);
            width += letterSpacing;
        }
        width += chars[i].glyph.advanceX + chars[i].advanceDeltaX;
        if (isWhitespace(chars[i].codepoint)) {
            width += wordSpacing;
        }
        prevBase = i;
        hasPrevBase = true;
    }
    return width;
}

void reorderLineCharsVisual(
    FontAtlas& atlas,
    uint32_t primarySlot,
    const TextStyle& style,
    ShapedChar* chars,
    size_t count) {
    if (chars == nullptr || count <= 1) {
        return;
    }
    bool hasRtl = false;
    for (size_t i = 0; i < count; i++) {
        if ((chars[i].bidiLevel % 2u) == 1u) {
            hasRtl = true;
            break;
        }
    }
    if (!hasRtl) {
        return;
    }

    std::vector<ShapedGlyphEntry> entries(count);
    std::vector<size_t> origIndex(count);
    for (size_t i = 0; i < count; i++) {
        entries[i].codepoint = chars[i].codepoint;
        entries[i].glyphIndex = chars[i].glyph.glyphIndex;
        entries[i].fontSlot = chars[i].glyph.fontSlot;
        entries[i].clusterByte = static_cast<uint32_t>(i);
        entries[i].offsetX = chars[i].offsetX;
        entries[i].offsetY = chars[i].offsetY;
        entries[i].advanceDeltaX = chars[i].advanceDeltaX;
        entries[i].bidiLevel = chars[i].bidiLevel;
        entries[i].isMark = chars[i].isMark;
        entries[i].glyphPreShaped = chars[i].glyphPreShaped;
        origIndex[i] = i;
    }

    TextShaper::reorderVisualLine(entries.data(), entries.size());

    std::vector<ShapedChar> reordered(count);
    for (size_t i = 0; i < count; i++) {
        ShapedChar c = chars[entries[i].clusterByte];
        if (entries[i].codepoint != c.codepoint) {
            c.codepoint = entries[i].codepoint;
            c.glyphPreShaped = false;
            c.glyph = atlas.queryGlyphForSlot(
                primarySlot,
                c.codepoint,
                style.fontSize,
                style.fontWeight,
                style.italic);
        }
        reordered[i] = c;
    }
    for (size_t i = 0; i < count; i++) {
        chars[i] = reordered[i];
    }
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
        style.fontWeight,
        style.italic);
    if (single.glyphIndex != 0) {
        outTokens.push_back(ShapedChar{kEllipsisCodepoint, single});
        return;
    }

    const AtlasGlyph& dot = atlas.queryGlyphForSlot(
        primarySlot,
        '.',
        style.fontSize,
        style.fontWeight,
        style.italic);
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
    float currentWidth = initialLineCount == 0 ? style.textIndent : 0.0f;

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
            spanCount,
            style.wordSpacing,
            style.kerning);
        const float joinWidth = lineCount == 0
            ? 0.0f
            : (pairKerning(atlas, outChars.back(), paragraph[spanStart], style.fontSize, style.kerning) +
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
            const float charAdvance = paragraph[c].isMark
                ? 0.0f
                : (paragraph[c].glyph.advanceX + paragraph[c].advanceDeltaX);
            const float charJoin = (lineCount == 0 || paragraph[c].isMark)
                ? 0.0f
                : (pairKerning(atlas, outChars.back(), paragraph[c], style.fontSize, style.kerning) +
                    style.letterSpacing);
            const float extraWord = (!paragraph[c].isMark && isWhitespace(paragraph[c].codepoint))
                ? style.wordSpacing
                : 0.0f;
            const float nextWidth = currentWidth + charJoin + charAdvance + extraWord;

            if (lineCount > 0 && !paragraph[c].isMark && nextWidth > targetWidth) {
                outLines.push_back(SpanRange{lineStart, lineCount});
                lineStart = outChars.size();
                outChars.push_back(paragraph[c]);
                lineCount = 1;
                currentWidth = charAdvance + extraWord;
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

    const float safeMaxWidth = maxWidth + 0.05f;
    const size_t greedyCharStart = scratch.lineChars.size();
    const size_t greedyLineStart = scratch.lines.size();
    wrapParagraphGreedy(
        atlas,
        style,
        paragraph,
        paragraphCount,
        safeMaxWidth,
        scratch.lineChars,
        scratch.lines);
    const size_t greedyLineCount = scratch.lines.size() - greedyLineStart;

    if (!style.balance || greedyLineCount <= 1 ||
        static_cast<int>(greedyLineCount) > kMaxBalancedLines) {
        return;
    }

    float low = safeMaxWidth / static_cast<float>(greedyLineCount);
    float high = safeMaxWidth;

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
        ellipsisTokens.size(),
        0.0f,
        style.kerning);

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
        working.size(),
        0.0f,
        style.kerning);

    bool appended = false;
    while (!working.empty()) {
        if (!isWhitespace(working.back().codepoint)) {
            const float joinWidth = pairKerning(
                atlas,
                working.back(),
                ellipsisTokens.front(),
                style.fontSize,
                style.kerning) + style.letterSpacing;
            if (baseWidth + joinWidth + ellipsisWidth <= maxWidth) {
                working.insert(working.end(), ellipsisTokens.begin(), ellipsisTokens.end());
                appended = true;
                break;
            }
        }

        const ShapedChar removed = working.back();
        working.pop_back();
        if (!removed.isMark) {
            baseWidth -= (removed.glyph.advanceX + removed.advanceDeltaX);
        }
        if (!working.empty()) {
            baseWidth -= pairKerning(atlas, working.back(), removed, style.fontSize, style.kerning);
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

    const uint32_t primarySlot = atlas.findFontSlot(style.fontFamily, style.fontWeight, style.italic);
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

    std::vector<uint32_t> paraCodepoints;
    std::vector<uint32_t> paraClusters;
    std::vector<ShapedGlyphEntry> shapedEntries;
    auto flushParagraph = [&]() {
        const size_t paraOffset = scratch.paragraphChars.size();
        if (!paraCodepoints.empty()) {
            uint8_t baseLevel = 0u;
            TextShaper::shapeParagraph(
                atlas,
                primarySlot,
                effectiveStyle,
                paraCodepoints,
                paraClusters,
                shapedEntries,
                baseLevel);
            for (const ShapedGlyphEntry& entry : shapedEntries) {
                AtlasGlyph glyph = entry.glyphPreShaped
                    ? atlas.queryGlyphByIndex(
                        entry.fontSlot,
                        entry.glyphIndex,
                        effectiveStyle.fontSize,
                        effectiveStyle.fontWeight,
                        effectiveStyle.italic)
                    : atlas.queryGlyphForSlot(
                        primarySlot,
                        entry.codepoint,
                        effectiveStyle.fontSize,
                        effectiveStyle.fontWeight,
                        effectiveStyle.italic);
                if (effectiveStyle.tabularNums && isDigitCodepoint(entry.codepoint) && tabularAdvance > 0.0f) {
                    glyph.advanceX = tabularAdvance;
                }
                if (entry.isMark) {
                    glyph.advanceX = 0.0f;
                }
                ShapedChar sc;
                sc.codepoint = entry.codepoint;
                sc.glyph = glyph;
                sc.offsetX = entry.offsetX;
                sc.offsetY = entry.offsetY;
                sc.advanceDeltaX = entry.advanceDeltaX;
                sc.clusterByte = entry.clusterByte;
                sc.bidiLevel = entry.bidiLevel;
                sc.isMark = entry.isMark;
                sc.glyphPreShaped = entry.glyphPreShaped;
                scratch.paragraphChars.push_back(sc);
            }
        }
        scratch.paragraphs.push_back(
            SpanRange{paraOffset, scratch.paragraphChars.size() - paraOffset});
        paraCodepoints.clear();
        paraClusters.clear();
    };

    size_t cursor = 0;
    bool atWordStart = true;
    while (cursor < utf8Text.size()) {
        const uint32_t clusterByte = static_cast<uint32_t>(cursor);
        uint32_t cp = Utf8::decodeNext(utf8Text, cursor);
        if (cp == '\r') {
            continue;
        }
        if (cp == '\n') {
            flushParagraph();
            atWordStart = true;
            continue;
        }
        if (cp == '\t') {
            for (int s = 0; s < kTabSpaces; s++) {
                paraCodepoints.push_back(' ');
                paraClusters.push_back(clusterByte);
            }
            atWordStart = true;
            continue;
        }
        if (!preserveWhitespace && cp == ' ') {
            if (!paraCodepoints.empty() && paraCodepoints.back() == ' ') {
                atWordStart = true;
                continue;
            }
        }

        const bool spaceNow = isWhitespace(cp);
        cp = applyTextTransform(cp, effectiveStyle.transform, atWordStart);
        atWordStart = spaceNow;

        paraCodepoints.push_back(cp);
        paraClusters.push_back(clusterByte);
    }
    flushParagraph();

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
                line.count,
                0.0f,
                effectiveStyle.kerning);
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
    const float rawGlyphHeight = std::max(1.0f, fontMetrics.ascent - fontMetrics.descent);
    const float lineAdvance = std::max(
        effectiveStyle.fontSize * std::max(kMinLineHeightMultiplier, effectiveStyle.lineHeightMultiplier),
        rawGlyphHeight);
    const float leadingOffset = effectiveStyle.textBoxTrim
        ? 0.0f
        : (lineAdvance - rawGlyphHeight) * 0.5f;

    scratch.lineWidths.assign(scratch.lines.size(), 0.0f);
    float maxLineWidth = 0.0f;
    size_t totalGlyphEstimate = 0;
    for (size_t i = 0; i < scratch.lines.size(); i++) {
        const SpanRange& line = scratch.lines[i];
        totalGlyphEstimate += line.count;
        if (line.count > 1) {
            reorderLineCharsVisual(
                atlas,
                primarySlot,
                effectiveStyle,
                scratch.lineChars.data() + line.offset,
                line.count);
        }
        const ShapedChar* linePtr = line.count > 0
            ? scratch.lineChars.data() + line.offset
            : nullptr;
        const float indent = (i == 0) ? effectiveStyle.textIndent : 0.0f;
        scratch.lineWidths[i] = indent + measureSequenceWidth(
            atlas,
            effectiveStyle.fontSize,
            effectiveStyle.letterSpacing,
            linePtr,
            line.count,
            effectiveStyle.wordSpacing,
            effectiveStyle.kerning);
        maxLineWidth = std::max(maxLineWidth, scratch.lineWidths[i]);
    }

    result.lines.reserve(scratch.lines.size());
    result.glyphs.reserve(totalGlyphEstimate);
    const float alignmentWidth = maxWidth > 0.0f ? maxWidth : maxLineWidth;

    for (size_t lineIdx = 0; lineIdx < scratch.lines.size(); lineIdx++) {
        const SpanRange& line = scratch.lines[lineIdx];
        const float indent = (lineIdx == 0) ? effectiveStyle.textIndent : 0.0f;
        float startX = indent;
        if (effectiveStyle.align == TextAlign::Center) {
            startX = (alignmentWidth - scratch.lineWidths[lineIdx]) * 0.5f + indent;
        } else if (effectiveStyle.align == TextAlign::Right) {
            startX = alignmentWidth - scratch.lineWidths[lineIdx] + indent;
        }

        const float baselineY = std::round(
            static_cast<float>(lineIdx) * lineAdvance + leadingOffset + fontMetrics.ascent);
        result.lines.push_back(
            TextLineSpan{
                startX,
                baselineY,
                std::max(0.0f, scratch.lineWidths[lineIdx] - indent),
                fontMetrics.ascent});
        float penX = startX;

        const ShapedChar* linePtr = line.count > 0
            ? scratch.lineChars.data() + line.offset
            : nullptr;
        std::vector<ColorLayerGlyph> colorLayers;
        int trackedAtlasW = atlas.atlasWidth();
        int trackedAtlasH = atlas.atlasHeight();
        auto syncRescaledUvsIfGrown = [&]() {
            const int curW = atlas.atlasWidth();
            const int curH = atlas.atlasHeight();
            if (curW != trackedAtlasW || curH != trackedAtlasH) {
                if (curW > 0 && curH > 0) {
                    const float sx = static_cast<float>(trackedAtlasW) / static_cast<float>(curW);
                    const float sy = static_cast<float>(trackedAtlasH) / static_cast<float>(curH);
                    for (PositionedGlyph& pg : result.glyphs) {
                        pg.uvMin.x *= sx;
                        pg.uvMin.y *= sy;
                        pg.uvMax.x *= sx;
                        pg.uvMax.y *= sy;
                    }
                }
                trackedAtlasW = curW;
                trackedAtlasH = curH;
            }
        };
        float lastBaseOriginX = penX;
        size_t prevBaseIdx = 0;
        bool hasPrevBase = false;
        for (size_t i = 0; i < line.count; i++) {
            const ShapedChar& ch = linePtr[i];
            if (!ch.isMark && hasPrevBase) {
                penX += pairKerning(
                    atlas,
                    linePtr[prevBaseIdx],
                    ch,
                    effectiveStyle.fontSize,
                    effectiveStyle.kerning);
                penX += effectiveStyle.letterSpacing;
            }

            const AtlasGlyph& queriedGlyph = ch.glyphPreShaped
                ? atlas.queryGlyphByIndex(
                    ch.glyph.fontSlot,
                    ch.glyph.glyphIndex,
                    effectiveStyle.fontSize,
                    effectiveStyle.fontWeight,
                    effectiveStyle.italic)
                : atlas.queryGlyphForSlot(
                    primarySlot,
                    ch.codepoint,
                    effectiveStyle.fontSize,
                    effectiveStyle.fontWeight,
                    effectiveStyle.italic);
            syncRescaledUvsIfGrown();

            const bool hasColorLayers = atlas.queryColorLayers(
                queriedGlyph.fontSlot,
                queriedGlyph.glyphIndex,
                effectiveStyle.fontSize,
                effectiveStyle.fontWeight,
                effectiveStyle.italic,
                colorLayers);
            syncRescaledUvsIfGrown();

            const AtlasGlyph& latestGlyph = ch.glyphPreShaped
                ? atlas.queryGlyphByIndex(
                    ch.glyph.fontSlot,
                    ch.glyph.glyphIndex,
                    effectiveStyle.fontSize,
                    effectiveStyle.fontWeight,
                    effectiveStyle.italic)
                : atlas.queryGlyphForSlot(
                    primarySlot,
                    ch.codepoint,
                    effectiveStyle.fontSize,
                    effectiveStyle.fontWeight,
                    effectiveStyle.italic);
            const float rawAdvance = ch.isMark ? 0.0f : (latestGlyph.advanceX + ch.advanceDeltaX);
            const float cellAdvance = (!ch.isMark && effectiveStyle.tabularNums &&
                isDigitCodepoint(ch.codepoint) && tabularAdvance > 0.0f)
                ? tabularAdvance
                : rawAdvance;
            const float glyphCenterOffset = ch.isMark ? 0.0f : (cellAdvance - rawAdvance) * 0.5f;
            const float originX = (ch.isMark && (ch.offsetX != 0.0f || ch.offsetY != 0.0f))
                ? (lastBaseOriginX + ch.offsetX)
                : (penX + glyphCenterOffset + ch.offsetX);

            if (hasColorLayers) {
                for (const ColorLayerGlyph& layer : colorLayers) {
                    PositionedGlyph placed;
                    placed.codepoint = ch.codepoint;
                    placed.clusterByte = ch.clusterByte;
                    placed.uvMin = layer.glyph.uvMin;
                    placed.uvMax = layer.glyph.uvMax;
                    placed.originX = originX;
                    placed.advanceX = cellAdvance;
                    placed.lineIndex = static_cast<int>(lineIdx);
                    placed.bidiLevel = ch.bidiLevel;
                    placed.isMark = ch.isMark;
                    placed.hasGeometry = layer.glyph.hasGeometry;
                    placed.hasOverrideColor = true;
                    placed.overrideRgba8 = layer.rgba8;
                    placed.quad = Rect(
                        originX + layer.glyph.bearing.x,
                        baselineY + layer.glyph.bearing.y + ch.offsetY,
                        layer.glyph.size.x,
                        layer.glyph.size.y);
                    result.glyphs.push_back(placed);
                }
            } else {
                PositionedGlyph placed;
                placed.codepoint = ch.codepoint;
                placed.clusterByte = ch.clusterByte;
                placed.uvMin = latestGlyph.uvMin;
                placed.uvMax = latestGlyph.uvMax;
                placed.originX = originX;
                placed.advanceX = cellAdvance;
                placed.lineIndex = static_cast<int>(lineIdx);
                placed.bidiLevel = ch.bidiLevel;
                placed.isMark = ch.isMark;
                placed.hasGeometry = latestGlyph.hasGeometry;
                placed.quad = Rect(
                    originX + latestGlyph.bearing.x,
                    baselineY + latestGlyph.bearing.y + ch.offsetY,
                    latestGlyph.size.x,
                    latestGlyph.size.y);
                result.glyphs.push_back(placed);
            }

            if (!ch.isMark) {
                lastBaseOriginX = originX;
                prevBaseIdx = i;
                hasPrevBase = true;
                penX += cellAdvance;
                if (isWhitespace(ch.codepoint)) {
                    penX += effectiveStyle.wordSpacing;
                }
            }
        }
    }

    result.lineCount = static_cast<int>(scratch.lines.size());
    const float measuredHeight = scratch.lines.empty()
        ? 0.0f
        : (effectiveStyle.textBoxTrim
            ? (static_cast<float>(scratch.lines.size() - 1) * lineAdvance + rawGlyphHeight)
            : (static_cast<float>(scratch.lines.size()) * lineAdvance));
    result.measuredSize = Vec2(maxLineWidth, measuredHeight);
    return result;
}

RichTextLayoutResult TextLayout::buildRich(
    FontAtlas& atlas,
    std::span<const RichTextSpan> spans,
    float maxWidth) {
    RichTextLayoutResult out;
    if (spans.empty()) {
        return out;
    }

    struct RichChar {
        uint32_t codepoint = 0;
        AtlasGlyph glyph;
        size_t spanIndex = 0;
        float ascent = 0.0f;
        float lineHeight = 0.0f;
        float letterSpacing = 0.0f;
        float fontSize = 16.0f;
        bool newline = false;
    };

    std::vector<RichChar> chars;
    for (size_t si = 0; si < spans.size(); si++) {
        const RichTextSpan& sp = spans[si];
        if (sp.text.empty() || sp.style.fontSize <= 0.0f) {
            continue;
        }
        const uint32_t slot = atlas.findFontSlot(
            sp.style.fontFamily,
            sp.style.fontWeight,
            sp.style.italic);
        const FontMetrics fm = atlas.metrics(
            sp.style.fontFamily,
            sp.style.fontSize,
            sp.style.fontWeight,
            sp.style.italic);
        const float ascent = fm.ascent > 0.0f ? fm.ascent : sp.style.fontSize * 0.8f;
        const float rawLh = fm.lineHeight > 0.0f ? fm.lineHeight : sp.style.fontSize * 1.2f;
        const float lh = rawLh * std::max(kMinLineHeightMultiplier, sp.style.lineHeightMultiplier);

        size_t cursor = 0;
        bool atWordStart = true;
        while (cursor < sp.text.size()) {
            uint32_t cp = Utf8::decodeNext(sp.text, cursor);
            if (cp == '\r') {
                continue;
            }
            if (cp == '\n') {
                RichChar nl;
                nl.codepoint = '\n';
                nl.spanIndex = si;
                nl.ascent = ascent;
                nl.lineHeight = lh;
                nl.newline = true;
                chars.push_back(nl);
                atWordStart = true;
                continue;
            }
            if (cp == '\t') {
                cp = ' ';
            }
            const bool spaceNow = isWhitespace(cp);
            cp = applyTextTransform(cp, sp.style.transform, atWordStart);
            atWordStart = spaceNow;

            const AtlasGlyph glyph = atlas.queryGlyphForSlot(
                slot,
                cp,
                sp.style.fontSize,
                sp.style.fontWeight,
                sp.style.italic);
            chars.push_back(RichChar{
                cp,
                glyph,
                si,
                ascent,
                lh,
                sp.style.letterSpacing,
                sp.style.fontSize,
                false
            });
        }
    }

    if (chars.empty()) {
        return out;
    }

    struct LineSlice {
        size_t start = 0;
        size_t end = 0;
    };
    std::vector<LineSlice> lines;

    size_t lineStart = 0;
    float lineWidth = 0.0f;
    size_t lastBreakPos = 0;
    bool hasBreak = false;

    for (size_t i = 0; i < chars.size(); i++) {
        const RichChar& ch = chars[i];
        if (ch.newline) {
            lines.push_back(LineSlice{lineStart, i});
            lineStart = i + 1;
            lineWidth = 0.0f;
            hasBreak = false;
            continue;
        }
        const float adv = ch.glyph.advanceX + ch.letterSpacing;
        if (maxWidth > 0.0f &&
            i > lineStart &&
            !isWhitespace(ch.codepoint) &&
            lineWidth + adv > maxWidth) {
            if (hasBreak && lastBreakPos > lineStart) {
                lines.push_back(LineSlice{lineStart, lastBreakPos});
                lineStart = lastBreakPos + 1;
                while (lineStart <= i && isWhitespace(chars[lineStart].codepoint)) {
                    lineStart += 1;
                }
                lineWidth = 0.0f;
                for (size_t r = lineStart; r <= i; r++) {
                    lineWidth += chars[r].glyph.advanceX + chars[r].letterSpacing;
                }
                hasBreak = false;
            } else {
                lines.push_back(LineSlice{lineStart, i});
                lineStart = i;
                lineWidth = adv;
                hasBreak = false;
            }
        } else {
            lineWidth += adv;
        }
        if (isWhitespace(ch.codepoint)) {
            lastBreakPos = i;
            hasBreak = true;
        }
    }
    if (lineStart < chars.size() || lines.empty()) {
        lines.push_back(LineSlice{lineStart, chars.size()});
    }

    out.runs.resize(spans.size());
    for (size_t s = 0; s < spans.size(); s++) {
        out.runs[s].style = spans[s].style;
        out.runs[s].spanId = spans[s].spanId;
    }

    float yCursor = 0.0f;
    float maxLineW = 0.0f;
    for (size_t lineIdx = 0; lineIdx < lines.size(); lineIdx++) {
        const LineSlice& ls = lines[lineIdx];
        float lineAscent = 12.0f;
        float lineHeight = 18.0f;
        for (size_t i = ls.start; i < ls.end; i++) {
            lineAscent = std::max(lineAscent, chars[i].ascent);
            lineHeight = std::max(lineHeight, chars[i].lineHeight);
        }

        const float baselineY = yCursor + lineAscent;
        float xCursor = 0.0f;
        size_t segSpan = ls.start < ls.end ? chars[ls.start].spanIndex : 0u;
        float segStartX = 0.0f;
        float segAscent = ls.start < ls.end ? chars[ls.start].ascent : lineAscent;

        auto appendSegment = [&](size_t targetSpan, float startX, float width, float ascentVal) {
            if (width <= 0.0f) {
                return;
            }
            RichTextRun& run = out.runs[targetSpan];
            run.layout.lines.push_back(TextLineSpan{startX, baselineY, width, ascentVal});
            const Rect segRect(startX, yCursor, width, lineHeight);
            if (run.bounds.isEmpty()) {
                run.bounds = segRect;
            } else {
                const float minX = std::min(run.bounds.x, segRect.x);
                const float minY = std::min(run.bounds.y, segRect.y);
                const float maxX = std::max(run.bounds.right(), segRect.right());
                const float maxY = std::max(run.bounds.bottom(), segRect.bottom());
                run.bounds = Rect(minX, minY, maxX - minX, maxY - minY);
            }
        };

        for (size_t i = ls.start; i < ls.end; i++) {
            const RichChar& ch = chars[i];
            if (ch.spanIndex != segSpan) {
                appendSegment(segSpan, segStartX, xCursor - segStartX, segAscent);
                segSpan = ch.spanIndex;
                segStartX = xCursor;
                segAscent = ch.ascent;
            }
            if (i > ls.start &&
                chars[i - 1].spanIndex == ch.spanIndex &&
                chars[i - 1].glyph.fontSlot == ch.glyph.fontSlot) {
                xCursor += atlas.kerningForSlot(
                    ch.glyph.fontSlot,
                    chars[i - 1].glyph.glyphIndex,
                    ch.glyph.glyphIndex,
                    ch.fontSize);
            }
            if (ch.glyph.hasGeometry) {
                const TextStyle& spanStyle = spans[ch.spanIndex].style;
                const AtlasGlyph& freshGlyph = atlas.queryGlyphByIndex(
                    ch.glyph.fontSlot,
                    ch.glyph.glyphIndex,
                    ch.fontSize,
                    spanStyle.fontWeight,
                    spanStyle.italic);
                PositionedGlyph pg;
                pg.codepoint = ch.codepoint;
                pg.quad = Rect(
                    xCursor + freshGlyph.bearing.x,
                    baselineY + freshGlyph.bearing.y,
                    freshGlyph.size.x,
                    freshGlyph.size.y);
                pg.uvMin = freshGlyph.uvMin;
                pg.uvMax = freshGlyph.uvMax;
                pg.lineIndex = static_cast<int>(lineIdx);
                pg.hasGeometry = true;
                out.runs[ch.spanIndex].layout.glyphs.push_back(pg);
            }
            xCursor += ch.glyph.advanceX + ch.letterSpacing;
        }

        if (ls.start < ls.end) {
            appendSegment(segSpan, segStartX, xCursor - segStartX, segAscent);
        }
        maxLineW = std::max(maxLineW, xCursor);
        yCursor += lineHeight;
    }

    out.measuredSize = Vec2(maxLineW, yCursor);
    for (RichTextRun& run : out.runs) {
        run.layout.measuredSize = out.measuredSize;
        run.layout.lineCount = static_cast<int>(lines.size());
    }
    return out;
}

const TextLayoutResult& TextLayoutCache::resolve(
    FontAtlas& atlas,
    std::string_view utf8Text,
    const TextStyle& style,
    float maxWidth,
    uint64_t currentFrame,
    int& outOldAtlasW,
    int& outOldAtlasH) {
    const float activeScale = atlas.rasterScale();
    const uint64_t key = hashTextLayoutKey(utf8Text, style, maxWidth, activeScale);
    const int oldW = atlas.atlasWidth();
    const int oldH = atlas.atlasHeight();
    outOldAtlasW = oldW;
    outOldAtlasH = oldH;

    if (const CachedEntry* hit = _cache.find(key, currentFrame)) {
        if (hit->atlasWidth == oldW &&
            hit->atlasHeight == oldH &&
            hit->maxWidth == maxWidth &&
            hit->rasterScale == activeScale &&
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
    entry.rasterScale = activeScale;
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

void TextLayoutCache::clear() {
    _cache.clear();
}

namespace {
size_t nextUtf8ClusterByte(std::string_view text, size_t startByte) {
    if (startByte >= text.size()) {
        return text.size();
    }
    size_t cursor = startByte;
    (void)Utf8::decodeNext(text, cursor);
    return cursor;
}

TextStyle makeEditableLineStyle(const TextStyle& base) {
    TextStyle lineStyle = base;
    lineStyle.wrap = false;
    lineStyle.ellipsis = false;
    lineStyle.lineClamp = 0;
    lineStyle.balance = false;
    lineStyle.align = TextAlign::Left;
    lineStyle.whiteSpace = WhiteSpace::Pre;
    return lineStyle;
}

std::vector<const PositionedGlyph*> collectVisualGlyphsForLine(
    const TextLayoutResult& layout,
    int lineIndex) {
    std::vector<const PositionedGlyph*> out;
    out.reserve(layout.glyphs.size());
    for (const PositionedGlyph& g : layout.glyphs) {
        if (g.isMark || g.lineIndex != lineIndex) {
            continue;
        }
        if (!out.empty() && out.back()->clusterByte == g.clusterByte &&
            std::fabs(out.back()->originX - g.originX) < 0.01f) {
            continue;
        }
        out.push_back(&g);
    }
    std::sort(out.begin(), out.end(), [](const PositionedGlyph* a, const PositionedGlyph* b) {
        return a->originX < b->originX;
    });
    return out;
}

std::vector<const PositionedGlyph*> collectVisualLineGlyphs(const TextLayoutResult& layout) {
    return collectVisualGlyphsForLine(layout, 0);
}
}

float TextLayout::caretOffsetForByte(
    FontAtlas& atlas,
    std::string_view utf8Line,
    const TextStyle& style,
    size_t byteIndex) {
    if (utf8Line.empty() || style.fontSize <= 0.0f) {
        return 0.0f;
    }
    const TextStyle lineStyle = makeEditableLineStyle(style);
    const TextLayoutResult layout = build(atlas, utf8Line, lineStyle, 0.0f);
    const std::vector<const PositionedGlyph*> glyphs = collectVisualLineGlyphs(layout);
    if (glyphs.empty()) {
        return 0.0f;
    }

    const size_t clampedByte = std::min(byteIndex, utf8Line.size());
    for (const PositionedGlyph* g : glyphs) {
        if (g->clusterByte == clampedByte) {
            const bool isRtl = (g->bidiLevel % 2u) == 1u;
            return isRtl ? (g->originX + g->advanceX) : g->originX;
        }
    }

    const PositionedGlyph* maxClusterGlyph = glyphs.front();
    for (const PositionedGlyph* g : glyphs) {
        if (g->clusterByte > maxClusterGlyph->clusterByte) {
            maxClusterGlyph = g;
        }
    }
    if (clampedByte >= utf8Line.size()) {
        const bool isRtl = (maxClusterGlyph->bidiLevel % 2u) == 1u;
        return isRtl ? maxClusterGlyph->originX : (maxClusterGlyph->originX + maxClusterGlyph->advanceX);
    }

    const PositionedGlyph* owner = nullptr;
    for (const PositionedGlyph* g : glyphs) {
        if (g->clusterByte <= clampedByte &&
            (owner == nullptr || g->clusterByte > owner->clusterByte)) {
            owner = g;
        }
    }
    if (owner != nullptr) {
        const bool isRtl = (owner->bidiLevel % 2u) == 1u;
        return isRtl ? owner->originX : (owner->originX + owner->advanceX);
    }
    return layout.measuredSize.x;
}

size_t TextLayout::hitTestByteIndex(
    FontAtlas& atlas,
    std::string_view utf8Line,
    const TextStyle& style,
    float localX) {
    if (utf8Line.empty() || style.fontSize <= 0.0f) {
        return 0u;
    }
    const TextStyle lineStyle = makeEditableLineStyle(style);
    const TextLayoutResult layout = build(atlas, utf8Line, lineStyle, 0.0f);
    const std::vector<const PositionedGlyph*> glyphs = collectVisualLineGlyphs(layout);
    if (glyphs.empty()) {
        return 0u;
    }

    const PositionedGlyph* first = glyphs.front();
    if (localX <= first->originX) {
        const bool isRtl = (first->bidiLevel % 2u) == 1u;
        return isRtl ? nextUtf8ClusterByte(utf8Line, first->clusterByte) : first->clusterByte;
    }
    const PositionedGlyph* last = glyphs.back();
    if (localX >= last->originX + last->advanceX) {
        const bool isRtl = (last->bidiLevel % 2u) == 1u;
        return isRtl ? last->clusterByte : nextUtf8ClusterByte(utf8Line, last->clusterByte);
    }

    for (const PositionedGlyph* g : glyphs) {
        const float right = g->originX + g->advanceX;
        if (localX <= right) {
            const float mid = g->originX + g->advanceX * 0.5f;
            const bool isRtl = (g->bidiLevel % 2u) == 1u;
            if (isRtl) {
                return localX >= mid ? g->clusterByte : nextUtf8ClusterByte(utf8Line, g->clusterByte);
            }
            return localX < mid ? g->clusterByte : nextUtf8ClusterByte(utf8Line, g->clusterByte);
        }
    }
    return utf8Line.size();
}

std::vector<std::pair<float, float>> TextLayout::selectionRangesForBytes(
    FontAtlas& atlas,
    std::string_view utf8Line,
    const TextStyle& style,
    size_t startByte,
    size_t endByte) {
    std::vector<std::pair<float, float>> ranges;
    const size_t lo = std::min(startByte, endByte);
    const size_t hi = std::max(startByte, endByte);
    if (utf8Line.empty() || lo >= hi || style.fontSize <= 0.0f) {
        return ranges;
    }

    const TextStyle lineStyle = makeEditableLineStyle(style);
    const TextLayoutResult layout = build(atlas, utf8Line, lineStyle, 0.0f);
    const std::vector<const PositionedGlyph*> glyphs = collectVisualLineGlyphs(layout);
    for (const PositionedGlyph* g : glyphs) {
        if (g->clusterByte >= lo && g->clusterByte < hi && g->advanceX > 0.0f) {
            ranges.emplace_back(g->originX, g->originX + g->advanceX);
        }
    }
    if (ranges.size() <= 1u) {
        return ranges;
    }

    std::vector<std::pair<float, float>> merged;
    merged.reserve(ranges.size());
    merged.push_back(ranges.front());
    for (size_t i = 1u; i < ranges.size(); i++) {
        if (ranges[i].first <= merged.back().second + 0.5f) {
            merged.back().second = std::max(merged.back().second, ranges[i].second);
        } else {
            merged.push_back(ranges[i]);
        }
    }
    return merged;
}

size_t TextLayout::hitTestByteIndexInLayout(
    const TextLayoutResult& layout,
    std::string_view utf8Text,
    const TextStyle& style,
    float localX,
    float localY) {
    if (utf8Text.empty() || layout.lines.empty() || style.fontSize <= 0.0f) {
        return 0u;
    }

    const float fallbackStep = std::max(1.0f, style.fontSize * std::max(0.5f, style.lineHeightMultiplier));
    const float lineStep = layout.lines.size() >= 2u
        ? std::max(1.0f, layout.lines[1].baselineY - layout.lines[0].baselineY)
        : fallbackStep;

    int targetLine = 0;
    if (localY > 0.0f) {
        targetLine = static_cast<int>(layout.lines.size()) - 1;
        for (size_t i = 0; i < layout.lines.size(); i++) {
            const float slotBottom = (i + 1u < layout.lines.size())
                ? (layout.lines[i + 1u].baselineY - layout.lines[i + 1u].ascent)
                : (layout.lines[i].baselineY - layout.lines[i].ascent + lineStep);
            if (localY < slotBottom) {
                targetLine = static_cast<int>(i);
                break;
            }
        }
    }

    const std::vector<const PositionedGlyph*> glyphs = collectVisualGlyphsForLine(layout, targetLine);
    if (glyphs.empty()) {
        return targetLine > 0 ? utf8Text.size() : 0u;
    }

    const PositionedGlyph* first = glyphs.front();
    if (localX <= first->originX) {
        const bool isRtl = (first->bidiLevel % 2u) == 1u;
        return isRtl ? nextUtf8ClusterByte(utf8Text, first->clusterByte) : first->clusterByte;
    }
    const PositionedGlyph* last = glyphs.back();
    if (localX >= last->originX + last->advanceX) {
        const bool isRtl = (last->bidiLevel % 2u) == 1u;
        return isRtl ? last->clusterByte : nextUtf8ClusterByte(utf8Text, last->clusterByte);
    }

    for (const PositionedGlyph* g : glyphs) {
        const float right = g->originX + g->advanceX;
        if (localX <= right) {
            const float mid = g->originX + g->advanceX * 0.5f;
            const bool isRtl = (g->bidiLevel % 2u) == 1u;
            if (isRtl) {
                return localX >= mid ? g->clusterByte : nextUtf8ClusterByte(utf8Text, g->clusterByte);
            }
            return localX < mid ? g->clusterByte : nextUtf8ClusterByte(utf8Text, g->clusterByte);
        }
    }
    return nextUtf8ClusterByte(utf8Text, last->clusterByte);
}

std::vector<Rect> TextLayout::selectionRectsInLayout(
    const TextLayoutResult& layout,
    const TextStyle& style,
    size_t startByte,
    size_t endByte) {
    std::vector<Rect> rects;
    const size_t lo = std::min(startByte, endByte);
    const size_t hi = std::max(startByte, endByte);
    if (layout.lines.empty() || lo >= hi || style.fontSize <= 0.0f) {
        return rects;
    }

    for (size_t lineIdx = 0; lineIdx < layout.lines.size(); lineIdx++) {
        const TextLineSpan& line = layout.lines[lineIdx];
        const std::vector<const PositionedGlyph*> glyphs =
            collectVisualGlyphsForLine(layout, static_cast<int>(lineIdx));
        std::vector<std::pair<float, float>> spans;
        for (const PositionedGlyph* g : glyphs) {
            if (g->clusterByte >= lo && g->clusterByte < hi && g->advanceX > 0.0f) {
                spans.emplace_back(g->originX, g->originX + g->advanceX);
            }
        }
        if (spans.empty()) {
            continue;
        }

        std::vector<std::pair<float, float>> merged;
        merged.reserve(spans.size());
        merged.push_back(spans.front());
        for (size_t i = 1u; i < spans.size(); i++) {
            if (spans[i].first <= merged.back().second + 0.5f) {
                merged.back().second = std::max(merged.back().second, spans[i].second);
            } else {
                merged.push_back(spans[i]);
            }
        }

        const float rectY = line.baselineY - line.ascent;
        const float rectH = std::max(style.fontSize * 1.15f, line.ascent * 1.25f);
        for (const auto& [minX, maxX] : merged) {
            if (maxX > minX) {
                rects.emplace_back(minX, rectY, maxX - minX, rectH);
            }
        }
    }
    return rects;
}
}
