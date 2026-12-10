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
    HOLO_EXPECT(lineSpanDiff(balanced) <= lineSpanDiff(greedy));
}
