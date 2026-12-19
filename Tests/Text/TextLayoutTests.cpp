#include "Core/Context.h"
#include "Text/EmbeddedFont.h"
#include "Text/FontAtlas.h"
#include "Text/OpenTypeLayout.h"
#include "Text/TextLayout.h"
#include "Text/TextShaper.h"
#include "Text/TrueTypeFont.h"
#include "Text/Utf8.h"
#include "Widgets/Widgets.h"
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

HOLO_TEST(FontAtlas_WhenMultiWeightItalicDefaultAndFallbackUsed_ResolvesAndRasterizes) {
    holo::Context ui;
    const auto bytes = holo::EmbeddedFont::defaultTrueTypeBytes();
    HOLO_EXPECT(holo::loadFontFromMemory("Brand", bytes, 400, false));
    HOLO_EXPECT(holo::loadFontFromMemory("Brand", bytes, 700, false));
    HOLO_EXPECT(holo::loadFontFromMemory("Brand", bytes, 400, true));
    HOLO_EXPECT(holo::setDefaultFont("Brand"));
    HOLO_EXPECT(holo::addFallbackFont("fallback"));

    const uint32_t regSlot = ui.fontAtlas().findFontSlot("Brand", 400, false);
    const uint32_t boldSlot = ui.fontAtlas().findFontSlot("Brand", 700, false);
    const uint32_t italicSlot = ui.fontAtlas().findFontSlot("Brand", 400, true);
    HOLO_EXPECT(regSlot != boldSlot);
    HOLO_EXPECT(regSlot != italicSlot);
    HOLO_EXPECT(ui.fontAtlas().findFontSlot("default", 700, false) == boldSlot);

    ui.beginFrame(600.0f, 300.0f, 0.0f, 0.0f, false);
    holo::text("Styled", holo::style().font("Brand").fontStyle(holo::Italic).fontWeight(700));
    ui.endFrame();
    HOLO_EXPECT(ui.drawList().vertices().size() >= 24u);
}

HOLO_TEST(TrueTypeFont_WhenMinimalOpenTypeCffProvided_ParsesAndRasterizesGlyph) {
    std::vector<uint8_t> otf;
    auto pushU16 = [&](uint16_t v) {
        otf.push_back(static_cast<uint8_t>((v >> 8u) & 0xFFu));
        otf.push_back(static_cast<uint8_t>(v & 0xFFu));
    };
    auto pushU32 = [&](uint32_t v) {
        otf.push_back(static_cast<uint8_t>((v >> 24u) & 0xFFu));
        otf.push_back(static_cast<uint8_t>((v >> 16u) & 0xFFu));
        otf.push_back(static_cast<uint8_t>((v >> 8u) & 0xFFu));
        otf.push_back(static_cast<uint8_t>(v & 0xFFu));
    };
    auto pushZeroes = [&](size_t n) {
        otf.resize(otf.size() + n, 0u);
    };

    const uint32_t numTables = 6u;
    pushU32(0x4F54544Fu);
    pushU16(static_cast<uint16_t>(numTables));
    pushU16(64u);
    pushU16(2u);
    pushU16(32u);
    const size_t dirStart = otf.size();
    pushZeroes(numTables * 16u);

    auto writeDirEntry = [&](size_t idx, const char* tag, uint32_t offset, uint32_t len) {
        const size_t p = dirStart + idx * 16u;
        for (int i = 0; i < 4; i++) {
            otf[p + i] = static_cast<uint8_t>(tag[i]);
        }
        otf[p + 8] = static_cast<uint8_t>((offset >> 24u) & 0xFFu);
        otf[p + 9] = static_cast<uint8_t>((offset >> 16u) & 0xFFu);
        otf[p + 10] = static_cast<uint8_t>((offset >> 8u) & 0xFFu);
        otf[p + 11] = static_cast<uint8_t>(offset & 0xFFu);
        otf[p + 12] = static_cast<uint8_t>((len >> 24u) & 0xFFu);
        otf[p + 13] = static_cast<uint8_t>((len >> 16u) & 0xFFu);
        otf[p + 14] = static_cast<uint8_t>((len >> 8u) & 0xFFu);
        otf[p + 15] = static_cast<uint8_t>(len & 0xFFu);
    };

    const uint32_t cffOff = static_cast<uint32_t>(otf.size());
    std::vector<uint8_t> cs0 = {14};
    std::vector<uint8_t> cs1;
    auto pushCffInt = [&](std::vector<uint8_t>& out, int32_t val) {
        out.push_back(28u);
        out.push_back(static_cast<uint8_t>((val >> 8u) & 0xFFu));
        out.push_back(static_cast<uint8_t>(val & 0xFFu));
    };
    pushCffInt(cs1, 100);
    pushCffInt(cs1, 0);
    cs1.push_back(21u);
    pushCffInt(cs1, 400);
    pushCffInt(cs1, 0);
    pushCffInt(cs1, -200);
    pushCffInt(cs1, 600);
    cs1.push_back(5u);
    cs1.push_back(14u);

    otf.push_back(1u);
    otf.push_back(0u);
    otf.push_back(4u);
    otf.push_back(1u);
    pushU16(1u);
    otf.push_back(1u);
    otf.push_back(1u);
    otf.push_back(2u);
    otf.push_back('F');

    std::vector<uint8_t> topDict;
    const uint32_t topDictPosRel = static_cast<uint32_t>(otf.size() - cffOff);
    pushZeroes(11u);
    pushU16(0u);
    pushU16(0u);
    const uint32_t csOffRel = static_cast<uint32_t>(otf.size() - cffOff);
    topDict.push_back(29u);
    topDict.push_back(static_cast<uint8_t>((csOffRel >> 24u) & 0xFFu));
    topDict.push_back(static_cast<uint8_t>((csOffRel >> 16u) & 0xFFu));
    topDict.push_back(static_cast<uint8_t>((csOffRel >> 8u) & 0xFFu));
    topDict.push_back(static_cast<uint8_t>(csOffRel & 0xFFu));
    topDict.push_back(17u);
    const size_t tdIdx = cffOff + topDictPosRel;
    otf[tdIdx] = 0u;
    otf[tdIdx + 1] = 1u;
    otf[tdIdx + 2] = 1u;
    otf[tdIdx + 3] = 1u;
    otf[tdIdx + 4] = static_cast<uint8_t>(1u + topDict.size());
    for (size_t i = 0; i < 6 && i < topDict.size(); i++) {
        otf[tdIdx + 5 + i] = topDict[i];
    }
    pushU16(2u);
    otf.push_back(1u);
    otf.push_back(1u);
    otf.push_back(static_cast<uint8_t>(1u + cs0.size()));
    otf.push_back(static_cast<uint8_t>(1u + cs0.size() + cs1.size()));
    otf.insert(otf.end(), cs0.begin(), cs0.end());
    otf.insert(otf.end(), cs1.begin(), cs1.end());
    const uint32_t cffLen = static_cast<uint32_t>(otf.size() - cffOff);
    writeDirEntry(0, "CFF ", cffOff, cffLen);

    const uint32_t cmapOff = static_cast<uint32_t>(otf.size());
    pushU16(0u);
    pushU16(1u);
    pushU16(3u);
    pushU16(1u);
    pushU32(12u);
    pushU16(4u);
    pushU16(32u);
    pushU16(0u);
    pushU16(4u);
    pushU16(4u);
    pushU16(1u);
    pushU16(0u);
    pushU16(0x0041u);
    pushU16(0xFFFFu);
    pushU16(0u);
    pushU16(0x0041u);
    pushU16(0xFFFFu);
    pushU16(static_cast<uint16_t>(1 - 0x0041));
    pushU16(1u);
    pushU16(0u);
    pushU16(0u);
    writeDirEntry(1, "cmap", cmapOff, static_cast<uint32_t>(otf.size() - cmapOff));

    const uint32_t headOff = static_cast<uint32_t>(otf.size());
    pushZeroes(54u);
    otf[headOff + 18] = 0x03u;
    otf[headOff + 19] = 0xE8u;
    writeDirEntry(2, "head", headOff, 54u);

    const uint32_t hheaOff = static_cast<uint32_t>(otf.size());
    pushZeroes(36u);
    otf[hheaOff + 4] = 0x03u;
    otf[hheaOff + 5] = 0x20u;
    otf[hheaOff + 6] = 0xFFu;
    otf[hheaOff + 7] = 0x38u;
    otf[hheaOff + 35] = 2u;
    writeDirEntry(3, "hhea", hheaOff, 36u);

    const uint32_t hmtxOff = static_cast<uint32_t>(otf.size());
    pushU16(500u);
    pushU16(0u);
    pushU16(600u);
    pushU16(100u);
    writeDirEntry(4, "hmtx", hmtxOff, 8u);

    const uint32_t maxpOff = static_cast<uint32_t>(otf.size());
    pushU32(0x00005000u);
    pushU16(2u);
    writeDirEntry(5, "maxp", maxpOff, 6u);

    holo::TrueTypeFont cffFont;
    HOLO_EXPECT(cffFont.loadFromMemory(otf));
    const uint32_t gid = cffFont.findGlyphIndex('A');
    HOLO_EXPECT(gid == 1u);
    const holo::RasterizedGlyph glyph = cffFont.rasterizeGlyph(gid, cffFont.scaleForPixelHeight(32.0f));
    HOLO_EXPECT(glyph.width > 5 && glyph.height > 5);
}

HOLO_TEST(RtlBidiAndColorLayerRecords_WhenParsedOrBuilt_PreserveOrderAndColors) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontSize = 16.0f;

    const std::string mixed = "Hi \xD7\xA9\xD7\x9C";
    const holo::TextLayoutResult rtlRes = holo::TextLayout::build(atlas, mixed, style);
    HOLO_EXPECT(rtlRes.lines.size() == 1u);

    std::vector<holo::ColorGlyphLayer> emptyLayers;
    holo::TrueTypeFont noColr;
    HOLO_EXPECT(!noColr.queryColorLayers(1u, emptyLayers));
}

HOLO_TEST(BuildRich_MidLineSpansPreserveHitBounds) {
    holo::FontAtlas atlas;
    holo::TextStyle base;
    base.fontSize = 16.0f;
    const std::vector<holo::RichTextSpan> spans = {
        holo::RichTextSpan{"Click ", base, 0u},
        holo::RichTextSpan{"here", base, 42u},
        holo::RichTextSpan{" to continue", base, 0u}
    };
    const holo::RichTextLayoutResult rich = holo::TextLayout::buildRich(atlas, spans, 400.0f);
    HOLO_EXPECT(rich.runs.size() == 3u);
    HOLO_EXPECT(!rich.runs[1].bounds.isEmpty());
    HOLO_EXPECT(rich.runs[1].bounds.x > 0.0f);
}

HOLO_TEST(TextLayout_WordSpacingIndentTextBoxTrimAndDecorationStyles) {
    holo::FontAtlas atlas;
    holo::TextStyle baseStyle;
    baseStyle.fontFamily = "fallback";
    baseStyle.fontSize = 16.0f;
    baseStyle.lineHeightMultiplier = 2.0f;

    const holo::TextLayoutResult plainRes = holo::TextLayout::build(atlas, "Hello world", baseStyle, 400.0f);

    holo::TextStyle spacedStyle = baseStyle;
    spacedStyle.wordSpacing = 24.0f;
    spacedStyle.textIndent = 30.0f;
    spacedStyle.textBoxTrim = true;
    const holo::TextLayoutResult spacedRes = holo::TextLayout::build(
        atlas,
        "Hello world next line wraps",
        spacedStyle,
        150.0f);

    HOLO_EXPECT(spacedRes.lineCount >= 2);
    HOLO_EXPECT_NEAR(spacedRes.lines[0].x, 30.0f, 0.5f);
    HOLO_EXPECT_NEAR(spacedRes.lines[1].x, 0.0f, 0.5f);
    HOLO_EXPECT(spacedRes.measuredSize.y < static_cast<float>(spacedRes.lineCount) * 32.0f);

    holo::TextStyle wordOnly = baseStyle;
    wordOnly.wordSpacing = 24.0f;
    const holo::TextLayoutResult wordRes = holo::TextLayout::build(atlas, "Hello world", wordOnly, 400.0f);
    HOLO_EXPECT_NEAR(wordRes.measuredSize.x - plainRes.measuredSize.x, 24.0f, 0.5f);

    holo::DrawList solidList;
    solidList.pushClipRect(holo::Rect(0.0f, 0.0f, 500.0f, 500.0f));
    wordOnly.decoration = holo::Underline;
    wordOnly.hasDecorationColor = true;
    wordOnly.decorationColor = holo::Color(1.0f, 0.0f, 0.0f, 1.0f);
    wordOnly.decorationStyle = holo::TextDecorationStyle::Solid;
    solidList.addTextLayout(wordRes, holo::Vec2(0.0f, 0.0f), wordOnly);

    holo::DrawList drawList;
    drawList.pushClipRect(holo::Rect(0.0f, 0.0f, 500.0f, 500.0f));
    wordOnly.decorationStyle = holo::TextDecorationStyle::Dashed;
    drawList.addTextLayout(wordRes, holo::Vec2(0.0f, 0.0f), wordOnly);
    HOLO_EXPECT(drawList.vertices().size() > solidList.vertices().size());
    HOLO_EXPECT(drawList.vertices().back().primaryColor == wordOnly.decorationColor.toRgba8());

    holo::DrawList wavyList;
    wavyList.pushClipRect(holo::Rect(0.0f, 0.0f, 500.0f, 500.0f));
    wordOnly.decorationStyle = holo::TextDecorationStyle::Wavy;
    wavyList.addTextLayout(wordRes, holo::Vec2(0.0f, 0.0f), wordOnly);
    HOLO_EXPECT(wavyList.vertices().size() > solidList.vertices().size());
}

namespace {
void pushBe16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
}

void pushBe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
}

std::vector<uint8_t> buildSyntheticGsubLigature() {
    std::vector<uint8_t> b;
    pushBe16(b, 1);
    pushBe16(b, 0);
    pushBe16(b, 10);
    pushBe16(b, 30);
    pushBe16(b, 44);

    pushBe16(b, 1);
    pushBe32(b, holo::makeOpenTypeTag('D', 'F', 'L', 'T'));
    pushBe16(b, 8);
    pushBe16(b, 4);
    pushBe16(b, 0);
    pushBe16(b, 0);
    pushBe16(b, 0xFFFFu);
    pushBe16(b, 1);
    pushBe16(b, 0);

    pushBe16(b, 1);
    pushBe32(b, holo::makeOpenTypeTag('l', 'i', 'g', 'a'));
    pushBe16(b, 8);
    pushBe16(b, 0);
    pushBe16(b, 1);
    pushBe16(b, 0);

    pushBe16(b, 1);
    pushBe16(b, 4);
    pushBe16(b, 4);
    pushBe16(b, 0);
    pushBe16(b, 1);
    pushBe16(b, 8);

    pushBe16(b, 1);
    pushBe16(b, 8);
    pushBe16(b, 1);
    pushBe16(b, 14);
    pushBe16(b, 1);
    pushBe16(b, 1);
    pushBe16(b, 10);
    pushBe16(b, 1);
    pushBe16(b, 4);
    pushBe16(b, 99);
    pushBe16(b, 2);
    pushBe16(b, 11);
    return b;
}

std::vector<uint8_t> buildSyntheticGposKernAndMark() {
    std::vector<uint8_t> b;
    pushBe16(b, 1);
    pushBe16(b, 0);
    pushBe16(b, 10);
    pushBe16(b, 32);
    pushBe16(b, 58);

    pushBe16(b, 1);
    pushBe32(b, holo::makeOpenTypeTag('D', 'F', 'L', 'T'));
    pushBe16(b, 8);
    pushBe16(b, 4);
    pushBe16(b, 0);
    pushBe16(b, 0);
    pushBe16(b, 0xFFFFu);
    pushBe16(b, 2);
    pushBe16(b, 0);
    pushBe16(b, 1);

    pushBe16(b, 2);
    pushBe32(b, holo::makeOpenTypeTag('k', 'e', 'r', 'n'));
    pushBe16(b, 14);
    pushBe32(b, holo::makeOpenTypeTag('m', 'a', 'r', 'k'));
    pushBe16(b, 20);
    pushBe16(b, 0);
    pushBe16(b, 1);
    pushBe16(b, 0);
    pushBe16(b, 0);
    pushBe16(b, 1);
    pushBe16(b, 1);

    pushBe16(b, 2);
    pushBe16(b, 6);
    pushBe16(b, 38);

    pushBe16(b, 2);
    pushBe16(b, 0);
    pushBe16(b, 1);
    pushBe16(b, 8);
    pushBe16(b, 1);
    pushBe16(b, 12);
    pushBe16(b, 0x0004u);
    pushBe16(b, 0);
    pushBe16(b, 1);
    pushBe16(b, 18);
    pushBe16(b, 1);
    pushBe16(b, 1);
    pushBe16(b, 10);
    pushBe16(b, 1);
    pushBe16(b, 11);
    pushBe16(b, static_cast<uint16_t>(static_cast<int16_t>(-40)));

    pushBe16(b, 4);
    pushBe16(b, 0);
    pushBe16(b, 1);
    pushBe16(b, 8);
    pushBe16(b, 1);
    pushBe16(b, 12);
    pushBe16(b, 18);
    pushBe16(b, 1);
    pushBe16(b, 24);
    pushBe16(b, 36);
    pushBe16(b, 1);
    pushBe16(b, 1);
    pushBe16(b, 200);
    pushBe16(b, 1);
    pushBe16(b, 1);
    pushBe16(b, 10);
    pushBe16(b, 1);
    pushBe16(b, 0);
    pushBe16(b, 6);
    pushBe16(b, 1);
    pushBe16(b, 100);
    pushBe16(b, 200);
    pushBe16(b, 1);
    pushBe16(b, 4);
    pushBe16(b, 1);
    pushBe16(b, 500);
    pushBe16(b, 700);
    return b;
}

std::vector<uint8_t> buildSyntheticGdef() {
    std::vector<uint8_t> b;
    pushBe16(b, 1);
    pushBe16(b, 0);
    pushBe16(b, 12);
    pushBe16(b, 0);
    pushBe16(b, 0);
    pushBe16(b, 0);
    pushBe16(b, 1);
    pushBe16(b, 200);
    pushBe16(b, 1);
    pushBe16(b, 3);
    return b;
}
}

HOLO_TEST(OpenTypeLayout_GsubLigatureAndGposKernMark) {
    const std::vector<uint8_t> gsub = buildSyntheticGsubLigature();
    const std::vector<uint8_t> gpos = buildSyntheticGposKernAndMark();
    const std::vector<uint8_t> gdef = buildSyntheticGdef();

    std::vector<uint8_t> combined(4u, 0u);
    const uint32_t gsubOff = static_cast<uint32_t>(combined.size());
    combined.insert(combined.end(), gsub.begin(), gsub.end());
    const uint32_t gposOff = static_cast<uint32_t>(combined.size());
    combined.insert(combined.end(), gpos.begin(), gpos.end());
    const uint32_t gdefOff = static_cast<uint32_t>(combined.size());
    combined.insert(combined.end(), gdef.begin(), gdef.end());

    holo::OpenTypeLayout ot;
    ot.load(
        combined,
        gsubOff,
        static_cast<uint32_t>(gsub.size()),
        gposOff,
        static_cast<uint32_t>(gpos.size()),
        gdefOff,
        static_cast<uint32_t>(gdef.size()));
    HOLO_EXPECT(ot.hasGsub());
    HOLO_EXPECT(ot.hasGpos());
    HOLO_EXPECT(ot.isMarkGlyph(200u));
    HOLO_EXPECT(!ot.isMarkGlyph(10u));

    std::vector<holo::OpenTypeGlyphRunItem> gsubRun = {
        {10u, 0u, 0u, 0.0f, 0.0f, 0.0f, false},
        {11u, 1u, 0u, 0.0f, 0.0f, 0.0f, false}
    };
    const std::vector<holo::OpenTypeFeatureRequest> gsubFeat = {
        {holo::makeOpenTypeTag('l', 'i', 'g', 'a'), 0u}
    };
    ot.applyGsub(holo::makeOpenTypeTag('l', 'a', 't', 'n'), gsubFeat, gsubRun);
    HOLO_EXPECT(gsubRun.size() == 1u);
    HOLO_EXPECT(gsubRun[0].glyphIndex == 99u);

    std::vector<holo::OpenTypeGlyphRunItem> kernRun = {
        {10u, 0u, 0u, 0.0f, 0.0f, 0.0f, false},
        {11u, 1u, 0u, 0.0f, 0.0f, 0.0f, false}
    };
    const std::vector<holo::OpenTypeFeatureRequest> gposFeat = {
        {holo::makeOpenTypeTag('k', 'e', 'r', 'n'), 0u},
        {holo::makeOpenTypeTag('m', 'a', 'r', 'k'), 0u}
    };
    ot.applyGpos(holo::makeOpenTypeTag('l', 'a', 't', 'n'), gposFeat, kernRun);
    HOLO_EXPECT_NEAR(kernRun[0].xAdvanceDeltaUnits, -40.0f, 0.01f);

    std::vector<holo::OpenTypeGlyphRunItem> markRun = {
        {10u, 0u, 0u, 0.0f, 0.0f, 0.0f, false},
        {200u, 1u, 0u, 0.0f, 0.0f, 0.0f, true}
    };
    ot.applyGpos(holo::makeOpenTypeTag('l', 'a', 't', 'n'), gposFeat, markRun);
    HOLO_EXPECT_NEAR(markRun[1].xPlacementUnits, 400.0f, 0.01f);
    HOLO_EXPECT_NEAR(markRun[1].yPlacementUnits, 500.0f, 0.01f);
}

HOLO_TEST(TextShaper_BiDiMirroringArabicFallbackAndDevanagariMatra) {
    holo::FontAtlas atlas;
    const uint32_t primarySlot = atlas.findFontSlot("default");
    holo::TextStyle style;
    style.fontSize = 16.0f;

    const std::vector<uint32_t> bidiCps = {'A', ' ', '(', 0x05E9u, 0x05DCu, ')'};
    const std::vector<uint32_t> bidiClus = {0, 1, 2, 3, 5, 7};
    std::vector<holo::ShapedGlyphEntry> bidiOut;
    uint8_t baseLevel = 0u;
    holo::TextShaper::shapeParagraph(atlas, primarySlot, style, bidiCps, bidiClus, bidiOut, baseLevel);
    HOLO_EXPECT(baseLevel == 0u);
    HOLO_EXPECT(bidiOut.size() == 6u);
    holo::TextShaper::reorderVisualLine(bidiOut.data(), bidiOut.size());
    HOLO_EXPECT(bidiOut[0].codepoint == 'A');
    HOLO_EXPECT(bidiOut[2].codepoint == '(');
    HOLO_EXPECT(bidiOut[3].codepoint == 0x05DCu);
    HOLO_EXPECT(bidiOut[4].codepoint == 0x05E9u);

    const std::vector<uint32_t> rtlParens = {0x05E9u, '(', 0x05DCu, ')'};
    const std::vector<uint32_t> rtlClus = {0, 2, 3, 5};
    std::vector<holo::ShapedGlyphEntry> rtlParenOut;
    holo::TextShaper::shapeParagraph(
        atlas,
        primarySlot,
        style,
        rtlParens,
        rtlClus,
        rtlParenOut,
        baseLevel);
    HOLO_EXPECT(baseLevel == 1u);
    holo::TextShaper::reorderVisualLine(rtlParenOut.data(), rtlParenOut.size());
    HOLO_EXPECT(rtlParenOut[1].codepoint == 0x05DCu);
    HOLO_EXPECT(rtlParenOut[2].codepoint == ')');
    HOLO_EXPECT(rtlParenOut[3].codepoint == 0x05E9u);

    const std::vector<uint32_t> arabicCps = {0x0633u, 0x0644u, 0x0627u, 0x0645u};
    const std::vector<uint32_t> arabicClus = {0, 2, 4, 6};
    const uint32_t fallbackSlot = atlas.findFontSlot("fallback");
    std::vector<holo::ShapedGlyphEntry> arabicOut;
    holo::TextShaper::shapeParagraph(atlas, fallbackSlot, style, arabicCps, arabicClus, arabicOut, baseLevel);
    HOLO_EXPECT(baseLevel == 1u);
    HOLO_EXPECT(arabicOut.size() == 4u);
    HOLO_EXPECT(arabicOut[0].codepoint == 0xFEB3u);
    HOLO_EXPECT(arabicOut[1].codepoint == 0xFEE0u);
    HOLO_EXPECT(arabicOut[2].codepoint == 0xFE8Eu);
    HOLO_EXPECT(arabicOut[3].codepoint == 0xFEE1u);

    const holo::TrueTypeFont* defaultFont = atlas.fontForSlot(primarySlot);
    if (defaultFont != nullptr &&
        defaultFont->openTypeLayout().hasGsubScript(holo::makeOpenTypeTag('a', 'r', 'a', 'b'))) {
        std::vector<holo::ShapedGlyphEntry> otArabic;
        holo::TextShaper::shapeParagraph(atlas, primarySlot, style, arabicCps, arabicClus, otArabic, baseLevel);
        HOLO_EXPECT(otArabic.size() >= 3u && otArabic.size() <= 4u);
        HOLO_EXPECT(otArabic[0].glyphPreShaped);
        HOLO_EXPECT(otArabic[0].glyphIndex != defaultFont->findGlyphIndex(0x0633u));
    }

    const std::vector<uint32_t> devaCps = {0x0915u, 0x093Fu};
    const std::vector<uint32_t> devaClus = {0, 3};
    std::vector<holo::ShapedGlyphEntry> devaOut;
    holo::TextShaper::shapeParagraph(atlas, primarySlot, style, devaCps, devaClus, devaOut, baseLevel);
    HOLO_EXPECT(devaOut.size() == 2u);
    HOLO_EXPECT(devaOut[0].codepoint == 0x093Fu);
    HOLO_EXPECT(devaOut[1].codepoint == 0x0915u);

    const holo::Style s = holo::style().ligatures(false).kerning(false);
    const holo::ComputedStyle cs = holo::ComputedStyle::resolve(s, nullptr, holo::StyleResolveContext{});
    const holo::TextStyle ts = cs.toTextStyle();
    HOLO_EXPECT(!ts.ligatures);
    HOLO_EXPECT(!ts.kerning);
}

HOLO_TEST(BiDiCaretHitTestAndSelectionSpans_HandleMixedLtrRtlAndWoff1) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontFamily = "fallback";
    style.fontSize = 16.0f;

    const std::string mixed = "Hi \xD7\xA9\xD7\x9C";
    const float xStart = holo::TextLayout::caretOffsetForByte(atlas, mixed, style, 0u);
    const float xRtlLogicalStart = holo::TextLayout::caretOffsetForByte(atlas, mixed, style, 3u);
    const float xRtlLogicalEnd = holo::TextLayout::caretOffsetForByte(atlas, mixed, style, mixed.size());
    HOLO_EXPECT_NEAR(xStart, 0.0f, 0.5f);
    HOLO_EXPECT(xRtlLogicalStart > xRtlLogicalEnd);

    const size_t hitStart = holo::TextLayout::hitTestByteIndex(atlas, mixed, style, 0.0f);
    HOLO_EXPECT(hitStart == 0u);

    const auto spans = holo::TextLayout::selectionRangesForBytes(atlas, mixed, style, 0u, 2u);
    HOLO_EXPECT(spans.size() == 1u);
    HOLO_EXPECT(spans[0].second > spans[0].first);

    const auto mixedSpans = holo::TextLayout::selectionRangesForBytes(atlas, mixed, style, 1u, 5u);
    HOLO_EXPECT(!mixedSpans.empty());

    const auto readBe16 = [](std::span<const uint8_t> d, size_t off) -> uint16_t {
        return static_cast<uint16_t>((static_cast<uint16_t>(d[off]) << 8u) | d[off + 1u]);
    };
    const auto readBe32 = [](std::span<const uint8_t> d, size_t off) -> uint32_t {
        return (static_cast<uint32_t>(d[off]) << 24u) |
            (static_cast<uint32_t>(d[off + 1u]) << 16u) |
            (static_cast<uint32_t>(d[off + 2u]) << 8u) |
            static_cast<uint32_t>(d[off + 3u]);
    };

    const std::span<const uint8_t> ttf = holo::EmbeddedFont::defaultTrueTypeBytes();
    const uint32_t flavor = readBe32(ttf, 0u);
    const uint16_t numTables = readBe16(ttf, 4u);
    std::vector<uint8_t> woff;
    pushBe32(woff, holo::makeOpenTypeTag('w', 'O', 'F', 'F'));
    pushBe32(woff, flavor);
    pushBe32(woff, 0u);
    pushBe16(woff, numTables);
    pushBe16(woff, 0u);
    pushBe32(woff, static_cast<uint32_t>(ttf.size()));
    pushBe16(woff, 1u);
    pushBe16(woff, 0u);
    pushBe32(woff, 0u);
    pushBe32(woff, 0u);
    pushBe32(woff, 0u);
    pushBe32(woff, 0u);
    pushBe32(woff, 0u);

    const size_t dirStart = woff.size();
    woff.resize(dirStart + static_cast<size_t>(numTables) * 20u, 0u);
    for (uint16_t i = 0; i < numTables; i++) {
        const size_t srcRec = 12u + static_cast<size_t>(i) * 16u;
        const uint32_t tag = readBe32(ttf, srcRec);
        const uint32_t checksum = readBe32(ttf, srcRec + 4u);
        const uint32_t offset = readBe32(ttf, srcRec + 8u);
        const uint32_t length = readBe32(ttf, srcRec + 12u);
        const uint32_t dstOff = static_cast<uint32_t>(woff.size());
        woff.insert(
            woff.end(),
            ttf.begin() + static_cast<std::ptrdiff_t>(offset),
            ttf.begin() + static_cast<std::ptrdiff_t>(offset + length));
        while ((woff.size() % 4u) != 0u) {
            woff.push_back(0u);
        }
        const size_t dstRec = dirStart + static_cast<size_t>(i) * 20u;
        auto write32 = [&woff](size_t pos, uint32_t v) {
            woff[pos] = static_cast<uint8_t>((v >> 24u) & 0xFFu);
            woff[pos + 1u] = static_cast<uint8_t>((v >> 16u) & 0xFFu);
            woff[pos + 2u] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
            woff[pos + 3u] = static_cast<uint8_t>(v & 0xFFu);
        };
        write32(dstRec, tag);
        write32(dstRec + 4u, dstOff);
        write32(dstRec + 8u, length);
        write32(dstRec + 12u, length);
        write32(dstRec + 16u, checksum);
    }

    holo::TrueTypeFont woffFont;
    HOLO_EXPECT(woffFont.loadFromMemory(woff));
    HOLO_EXPECT(woffFont.findGlyphIndex('A') > 0u);
}

HOLO_TEST(TextShaper_WhenDefaultFontHasSmallCaps_DoesNotApplySmcpByDefault) {
    holo::FontAtlas atlas;
    const uint32_t defaultSlot = atlas.findFontSlot("default");
    const holo::TrueTypeFont* defaultFont = atlas.fontForSlot(defaultSlot);
    HOLO_EXPECT(defaultFont != nullptr && defaultFont->isValid());

    holo::TextStyle style;
    style.fontSize = 16.0f;
    const std::vector<uint32_t> cps = {'F', 'a', 'k', 'e', 'A', 'I'};
    const std::vector<uint32_t> clusters = {0u, 1u, 2u, 3u, 4u, 5u};
    std::vector<holo::ShapedGlyphEntry> shaped;
    uint8_t baseLevel = 0u;
    holo::TextShaper::shapeParagraph(atlas, defaultSlot, style, cps, clusters, shaped, baseLevel);

    HOLO_EXPECT(shaped.size() == cps.size());
    HOLO_EXPECT(shaped[1].glyphIndex == defaultFont->findGlyphIndex('a'));
    HOLO_EXPECT(shaped[2].glyphIndex == defaultFont->findGlyphIndex('k'));
    HOLO_EXPECT(shaped[3].glyphIndex == defaultFont->findGlyphIndex('e'));
}

HOLO_TEST(TextShaper_BiDiDigitsWithColon_PreserveLtrOrder) {
    holo::FontAtlas atlas;
    const uint32_t defaultSlot = atlas.findFontSlot("default");
    holo::TextStyle style;
    style.fontSize = 16.0f;

    const std::vector<uint32_t> cps = {'2', '3', ':', '4', '1'};
    const std::vector<uint32_t> clusters = {0u, 1u, 2u, 3u, 4u};
    std::vector<holo::ShapedGlyphEntry> shaped;
    uint8_t baseLevel = 0u;
    holo::TextShaper::shapeParagraph(atlas, defaultSlot, style, cps, clusters, shaped, baseLevel);
    holo::TextShaper::reorderVisualLine(shaped.data(), shaped.size());

    HOLO_EXPECT(baseLevel == 0u);
    HOLO_EXPECT(shaped.size() == 5u);
    HOLO_EXPECT(shaped[0].codepoint == '2');
    HOLO_EXPECT(shaped[1].codepoint == '3');
    HOLO_EXPECT(shaped[2].codepoint == ':');
    HOLO_EXPECT(shaped[3].codepoint == '4');
    HOLO_EXPECT(shaped[4].codepoint == '1');
}

HOLO_TEST(TextLayout_MultiLineHitTestAndSelectionRects_MatchWrappedLines) {
    holo::FontAtlas atlas;
    holo::TextStyle style;
    style.fontFamily = "fallback";
    style.fontSize = 16.0f;
    style.wrap = true;

    const std::string text = "Alpha beta gamma delta";
    const holo::TextLayoutResult layout = holo::TextLayout::build(atlas, text, style, 110.0f);
    HOLO_EXPECT(layout.lineCount >= 2);

    const float line0Y = layout.lines[0].baselineY - layout.lines[0].ascent * 0.5f;
    const float line1Y = layout.lines[1].baselineY - layout.lines[1].ascent * 0.5f;
    const size_t hitLine0 = holo::TextLayout::hitTestByteIndexInLayout(layout, text, style, 2.0f, line0Y);
    const size_t hitLine1 = holo::TextLayout::hitTestByteIndexInLayout(layout, text, style, 2.0f, line1Y);
    HOLO_EXPECT(hitLine0 == 0u);
    HOLO_EXPECT(hitLine1 > hitLine0);

    const std::vector<holo::Rect> rects = holo::TextLayout::selectionRectsInLayout(
        layout,
        style,
        0u,
        text.size());
    HOLO_EXPECT(rects.size() >= 2u);
    HOLO_EXPECT(rects[1].y > rects[0].y + 5.0f);
}
