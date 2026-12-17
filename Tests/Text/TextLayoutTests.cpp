#include "Text/EmbeddedFont.h"
#include "Text/FontAtlas.h"
#include "Text/TextLayout.h"
#include "Text/TrueTypeFont.h"
#include "Text/Utf8.h"
#include "TestRegistry.h"

#include <cmath>
#include <vector>

HOLO_TEST(DecodeNext_WhenMultibyteUtf8Provided_DecodesGermanUmlautsAndEllipsis) {
    const std::string_view sample = "A\xC3\xA4\xE2\x80\xA6";
    size_t cursor = 0;

    HOLO_EXPECT(holo::Utf8::decodeNext(sample, cursor) == 'A');
    HOLO_EXPECT(holo::Utf8::decodeNext(sample, cursor) == 0x00E4u);
    HOLO_EXPECT(holo::Utf8::decodeNext(sample, cursor) == 0x2026u);
    HOLO_EXPECT(cursor == sample.size());
}

HOLO_TEST(RasterizeGlyph_WhenEmbeddedTrueTypeLoaded_ProducesNonEmptyGlyphCoverage) {
    holo::TrueTypeFont font;
    HOLO_EXPECT(font.loadFromMemory(holo::EmbeddedFont::defaultTrueTypeBytes()));
    HOLO_EXPECT(font.isValid());

    const uint32_t glyphA = font.findGlyphIndex('A');
    HOLO_EXPECT(glyphA != 0);

    const float scale = font.scaleForPixelHeight(24.0f);
    const holo::RasterizedGlyph raster = font.rasterizeGlyph(glyphA, scale);

    HOLO_EXPECT(raster.width > 0 && raster.height > 0);
    HOLO_EXPECT(raster.advanceX > 0.0f);

    int coveredPixels = 0;
    for (uint8_t alpha : raster.coverage) {
        if (alpha > 0) {
            coveredPixels += 1;
        }
    }
    HOLO_EXPECT(coveredPixels > 10);
}

HOLO_TEST(Build_WhenWordWrapEnabled_SplitsTextAcrossMultipleLinesWithinMaxWidth) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontFamily = "fallback";
    style.fontSize = 18.0f;
    style.wrap = true;

    const holo::TextLayoutResult result = holo::TextLayout::build(
        atlas,
        "Hallo moderne Benutzeroberflaeche mit Umbruch",
        style,
        160.0f);

    HOLO_EXPECT(result.lineCount >= 3);
    HOLO_EXPECT(result.measuredSize.x <= 160.5f);
    HOLO_EXPECT(!result.wasTruncated);
}

HOLO_TEST(Build_WhenSingleLineEllipsisEnabled_TruncatesAndAppendsEllipsis) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontFamily = "fallback";
    style.fontSize = 18.0f;
    style.wrap = false;
    style.ellipsis = true;

    const holo::TextLayoutResult result = holo::TextLayout::build(
        atlas,
        "Dieser sehr lange Titel passt nicht in eine einzelne schmale Spalte",
        style,
        150.0f);

    HOLO_EXPECT(result.lineCount == 1);
    HOLO_EXPECT(result.wasTruncated);
    HOLO_EXPECT(result.measuredSize.x <= 150.5f);
    HOLO_EXPECT(!result.glyphs.empty());
    HOLO_EXPECT(
        result.glyphs.back().codepoint == 0x2026u ||
        result.glyphs.back().codepoint == '.');
}

HOLO_TEST(Build_WhenLineClampSet_LimitsLineCountAndMarksTruncated) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontFamily = "fallback";
    style.fontSize = 16.0f;
    style.wrap = true;
    style.lineClamp = 2;

    const holo::TextLayoutResult result = holo::TextLayout::build(
        atlas,
        "Zeile eins mit viel Text und Zeile zwei mit noch mehr Text sowie Zeile drei und vier",
        style,
        150.0f);

    HOLO_EXPECT(result.lineCount == 2);
    HOLO_EXPECT(result.wasTruncated);
    HOLO_EXPECT(result.measuredSize.x <= 150.5f);
}

HOLO_TEST(Build_WhenTextBalanceEnabled_ReducesLineWidthDifference) {
    holo::FontAtlas atlas;
    holo::TextStyle greedyStyle;
    greedyStyle.fontFamily = "fallback";
    greedyStyle.fontSize = 16.0f;
    greedyStyle.wrap = true;
    greedyStyle.balance = false;

    holo::TextStyle balancedStyle = greedyStyle;
    balancedStyle.balance = true;

    const std::string_view text = "Eins Zwei Drei Vier Fuenf Sechs";
    const holo::TextLayoutResult greedy = holo::TextLayout::build(atlas, text, greedyStyle, 220.0f);
    const holo::TextLayoutResult balanced = holo::TextLayout::build(atlas, text, balancedStyle, 220.0f);

    auto lineSpanDiff = [](const holo::TextLayoutResult& layout) {
        std::vector<float> rightEdges(static_cast<size_t>(layout.lineCount), 0.0f);
        for (const holo::PositionedGlyph& glyph : layout.glyphs) {
            const size_t idx = static_cast<size_t>(glyph.lineIndex);
            rightEdges[idx] = std::max(rightEdges[idx], glyph.quad.right());
        }
        if (rightEdges.size() < 2) {
            return 0.0f;
        }
        return std::fabs(rightEdges[0] - rightEdges[1]);
    };

    HOLO_EXPECT(greedy.lineCount == 2);
    HOLO_EXPECT(balanced.lineCount == 2);
    HOLO_EXPECT(lineSpanDiff(balanced) < lineSpanDiff(greedy));
}

HOLO_TEST(DecodeNext_WhenUtf16SurrogateEncodedInUtf8_ReturnsReplacementCharacter) {
    const std::string_view invalidSurrogate = "\xED\xA0\x80Z";
    size_t cursor = 0;

    HOLO_EXPECT(holo::Utf8::decodeNext(invalidSurrogate, cursor) == 0xFFFDu);
    while (cursor < invalidSurrogate.size() && invalidSurrogate[cursor] != 'Z') {
        holo::Utf8::decodeNext(invalidSurrogate, cursor);
    }
    HOLO_EXPECT(holo::Utf8::decodeNext(invalidSurrogate, cursor) == 'Z');
}

HOLO_TEST(LoadFromMemory_WhenCorruptedTtcOffsetOrGlyphContoursProvided_RejectsWithoutOutOfBounds) {
    const std::vector<uint8_t> corruptTtc = {
        't', 't', 'c', 'f',
        0x00, 0x01, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x01,
        0xFF, 0xFF, 0xFF, 0xFC
    };
    holo::TrueTypeFont ttcFont;
    HOLO_EXPECT(!ttcFont.loadFromMemory(corruptTtc));

    const auto validSpan = holo::EmbeddedFont::defaultTrueTypeBytes();
    std::vector<uint8_t> truncated(validSpan.begin(), validSpan.begin() + 10);
    holo::TrueTypeFont shortFont;
    HOLO_EXPECT(!shortFont.loadFromMemory(truncated));

    std::vector<uint8_t> mutated(validSpan.begin(), validSpan.end());
    auto readBe16 = [&](size_t off) -> uint16_t {
        return static_cast<uint16_t>((static_cast<uint16_t>(mutated[off]) << 8u) | mutated[off + 1]);
    };
    auto readBe32 = [&](size_t off) -> uint32_t {
        return (static_cast<uint32_t>(mutated[off]) << 24u) |
            (static_cast<uint32_t>(mutated[off + 1]) << 16u) |
            (static_cast<uint32_t>(mutated[off + 2]) << 8u) |
            static_cast<uint32_t>(mutated[off + 3]);
    };

    const uint16_t numTables = readBe16(4);
    uint32_t glyfOffset = 0;
    uint32_t glyfLength = 0;
    for (uint16_t i = 0; i < numTables; i++) {
        const size_t rec = 12 + static_cast<size_t>(i) * 16;
        if (mutated[rec] == 'g' && mutated[rec + 1] == 'l' &&
            mutated[rec + 2] == 'y' && mutated[rec + 3] == 'f') {
            glyfOffset = readBe32(rec + 8);
            glyfLength = readBe32(rec + 12);
            break;
        }
    }
    HOLO_EXPECT(glyfOffset > 0 && glyfLength > 12);
    for (size_t pos = glyfOffset; pos + 12 <= glyfOffset + glyfLength; pos++) {
        if (mutated[pos] == 0x00 && mutated[pos + 1] == 0x02) {
            mutated[pos + 10] = 0xFF;
            mutated[pos + 11] = 0xFF;
        }
    }
    holo::TrueTypeFont corruptContourFont;
    if (corruptContourFont.loadFromMemory(mutated)) {
        const uint32_t glyphA = corruptContourFont.findGlyphIndex('A');
        const float scale = corruptContourFont.scaleForPixelHeight(24.0f);
        const holo::RasterizedGlyph raster = corruptContourFont.rasterizeGlyph(glyphA, scale);
        HOLO_EXPECT(raster.width >= 0 && raster.height >= 0);
    }
}

HOLO_TEST(Build_WhenBlankLineBetweenParagraphs_PreservesEmptyMiddleLine) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontFamily = "fallback";
    style.fontSize = 16.0f;
    style.wrap = true;

    const holo::TextLayoutResult result = holo::TextLayout::build(
        atlas,
        "Alpha\n   \nBeta",
        style,
        300.0f);

    HOLO_EXPECT(result.lineCount == 3);
}

HOLO_TEST(Build_WhenLineClampAndEllipsisCombined_ClampsLinesAndAppendsEllipsis) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontFamily = "fallback";
    style.fontSize = 16.0f;
    style.wrap = true;
    style.lineClamp = 2;
    style.ellipsis = true;

    const holo::TextLayoutResult result = holo::TextLayout::build(
        atlas,
        "Erste Zeile mit langem Inhalt und zweite Zeile mit noch viel mehr Inhalt die abgeschnitten wird",
        style,
        140.0f);

    HOLO_EXPECT(result.lineCount == 2);
    HOLO_EXPECT(result.wasTruncated);
    HOLO_EXPECT(!result.glyphs.empty());
    HOLO_EXPECT(
        result.glyphs.back().codepoint == 0x2026u ||
        result.glyphs.back().codepoint == '.');
}

HOLO_TEST(Build_WhenAtlasGrowsMidLayout_UpdatesEarlierGlyphUvsConsistently) {
    holo::FontAtlas atlas;
    const int initialWidth = atlas.atlasWidth();

    std::string alphabet;
    for (char c = 33; c <= 126; c++) {
        alphabet.push_back(c);
    }

    holo::TextStyle largeStyle;
    largeStyle.fontFamily = "fallback";
    largeStyle.fontSize = 84.0f;
    largeStyle.wrap = true;

    const holo::TextLayoutResult result = holo::TextLayout::build(
        atlas,
        alphabet,
        largeStyle,
        2000.0f);

    HOLO_EXPECT(atlas.atlasWidth() > initialWidth);
    HOLO_EXPECT(!result.glyphs.empty());

    const holo::AtlasGlyph latestFirst = atlas.queryGlyph(
        largeStyle.fontFamily,
        result.glyphs.front().codepoint,
        largeStyle.fontSize,
        largeStyle.fontWeight);
    HOLO_EXPECT_NEAR(result.glyphs.front().uvMax.x, latestFirst.uvMax.x, 0.0001f);
    HOLO_EXPECT_NEAR(result.glyphs.front().uvMax.y, latestFirst.uvMax.y, 0.0001f);
}

HOLO_TEST(Build_WhenTransformWhiteSpaceTabularAndUnderlineConfigured_FormatsLinesAccurately) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontFamily = "fallback";
    style.fontSize = 18.0f;
    style.wrap = true;
    style.whiteSpace = holo::WhiteSpace::Nowrap;
    style.transform = holo::Uppercase;
    style.tabularNums = true;
    style.decoration = holo::Underline;

    const holo::TextLayoutResult result = holo::TextLayout::build(
        atlas,
        "item 123 456",
        style,
        40.0f);

    HOLO_EXPECT(result.lineCount == 1);
    HOLO_EXPECT(!result.lines.empty());
    HOLO_EXPECT(result.glyphs.front().codepoint == 'I');
}
