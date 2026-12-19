#include "Text/TextShaper.h"

#include "Text/FontAtlas.h"

#include <algorithm>
#include <array>

namespace holo {
namespace {
struct ArabicPresForm {
    uint16_t codepoint = 0;
    uint16_t isolated = 0;
    uint16_t finalForm = 0;
    uint16_t initialForm = 0;
    uint16_t medialForm = 0;
};

constexpr std::array<ArabicPresForm, 36> kArabicPresForms = {{
    {0x0621u, 0xFE80u, 0u, 0u, 0u},
    {0x0622u, 0xFE81u, 0xFE82u, 0u, 0u},
    {0x0623u, 0xFE83u, 0xFE84u, 0u, 0u},
    {0x0624u, 0xFE85u, 0xFE86u, 0u, 0u},
    {0x0625u, 0xFE87u, 0xFE88u, 0u, 0u},
    {0x0626u, 0xFE89u, 0xFE8Au, 0xFE8Bu, 0xFE8Cu},
    {0x0627u, 0xFE8Du, 0xFE8Eu, 0u, 0u},
    {0x0628u, 0xFE8Fu, 0xFE90u, 0xFE91u, 0xFE92u},
    {0x0629u, 0xFE93u, 0xFE94u, 0u, 0u},
    {0x062Au, 0xFE95u, 0xFE96u, 0xFE97u, 0xFE98u},
    {0x062Bu, 0xFE99u, 0xFE9Au, 0xFE9Bu, 0xFE9Cu},
    {0x062Cu, 0xFE9Du, 0xFE9Eu, 0xFE9Fu, 0xFEA0u},
    {0x062Du, 0xFEA1u, 0xFEA2u, 0xFEA3u, 0xFEA4u},
    {0x062Eu, 0xFEA5u, 0xFEA6u, 0xFEA7u, 0xFEA8u},
    {0x062Fu, 0xFEA9u, 0xFEAAu, 0u, 0u},
    {0x0630u, 0xFEABu, 0xFEACu, 0u, 0u},
    {0x0631u, 0xFEADu, 0xFEAEu, 0u, 0u},
    {0x0632u, 0xFEAFu, 0xFEB0u, 0u, 0u},
    {0x0633u, 0xFEB1u, 0xFEB2u, 0xFEB3u, 0xFEB4u},
    {0x0634u, 0xFEB5u, 0xFEB6u, 0xFEB7u, 0xFEB8u},
    {0x0635u, 0xFEB9u, 0xFEBAu, 0xFEBBu, 0xFEBCu},
    {0x0636u, 0xFEBDu, 0xFEBEu, 0xFEBFu, 0xFEC0u},
    {0x0637u, 0xFEC1u, 0xFEC2u, 0xFEC3u, 0xFEC4u},
    {0x0638u, 0xFEC5u, 0xFEC6u, 0xFEC7u, 0xFEC8u},
    {0x0639u, 0xFEC9u, 0xFECAu, 0xFECBu, 0xFECCu},
    {0x063Au, 0xFECDu, 0xFECEu, 0xFECFu, 0xFED0u},
    {0x0641u, 0xFED1u, 0xFED2u, 0xFED3u, 0xFED4u},
    {0x0642u, 0xFED5u, 0xFED6u, 0xFED7u, 0xFED8u},
    {0x0643u, 0xFED9u, 0xFEDAu, 0xFEDBu, 0xFEDCu},
    {0x0644u, 0xFEDDu, 0xFEDEu, 0xFEDFu, 0xFEE0u},
    {0x0645u, 0xFEE1u, 0xFEE2u, 0xFEE3u, 0xFEE4u},
    {0x0646u, 0xFEE5u, 0xFEE6u, 0xFEE7u, 0xFEE8u},
    {0x0647u, 0xFEE9u, 0xFEEAu, 0xFEEBu, 0xFEECu},
    {0x0648u, 0xFEEDu, 0xFEEEu, 0u, 0u},
    {0x0649u, 0xFEEFu, 0xFEF0u, 0u, 0u},
    {0x064Au, 0xFEF1u, 0xFEF2u, 0xFEF3u, 0xFEF4u}
}};

uint32_t lookupArabicPresForm(uint32_t cp, uint8_t featureMask) {
    for (const ArabicPresForm& f : kArabicPresForms) {
        if (f.codepoint == cp) {
            if (featureMask == kFeatureInit && f.initialForm != 0u) {
                return f.initialForm;
            }
            if (featureMask == kFeatureMedi && f.medialForm != 0u) {
                return f.medialForm;
            }
            if (featureMask == kFeatureFina && f.finalForm != 0u) {
                return f.finalForm;
            }
            if (f.isolated != 0u) {
                return f.isolated;
            }
            return cp;
        }
    }
    return cp;
}

bool isArabicTransparent(uint32_t cp) {
    return (cp >= 0x0610u && cp <= 0x061Au) ||
        (cp >= 0x064Bu && cp <= 0x065Fu) ||
        cp == 0x0670u ||
        (cp >= 0x06D6u && cp <= 0x06EDu) ||
        cp == 0x200Du;
}

bool isIndicPreBaseMatra(uint32_t cp) {
    return cp == 0x093Fu || cp == 0x09BFu || cp == 0x09C7u || cp == 0x09C8u ||
        cp == 0x0A3Fu || cp == 0x0ABFu || cp == 0x0B47u || cp == 0x0BC6u ||
        cp == 0x0BC7u || cp == 0x0BC8u || cp == 0x0D46u || cp == 0x0D47u || cp == 0x0D48u;
}

bool isIndicVirama(uint32_t cp) {
    return cp == 0x094Du || cp == 0x09CDu || cp == 0x0A4Du || cp == 0x0ACDu ||
        cp == 0x0B4Du || cp == 0x0BCDu || cp == 0x0C4Du || cp == 0x0CCDu || cp == 0x0D4Du;
}

bool isIndicConsonant(uint32_t cp) {
    return (cp >= 0x0915u && cp <= 0x0939u) || (cp >= 0x0958u && cp <= 0x0961u);
}

void computeArabicMasks(
    std::span<const uint32_t> codepoints,
    std::vector<uint8_t>& outMasks) {
    outMasks.assign(codepoints.size(), 0u);
    auto joinsLeft = [](ArabicJoiningType t) {
        return t == ArabicJoiningType::DualJoining || t == ArabicJoiningType::JoinCausing;
    };
    auto joinsRight = [](ArabicJoiningType t) {
        return t == ArabicJoiningType::DualJoining || t == ArabicJoiningType::RightJoining;
    };
    auto prevJoining = [&](size_t idx) -> ArabicJoiningType {
        for (int i = static_cast<int>(idx) - 1; i >= 0; i--) {
            const ArabicJoiningType t = TextShaper::classifyArabicJoining(codepoints[static_cast<size_t>(i)]);
            if (t != ArabicJoiningType::Transparent) {
                return t;
            }
        }
        return ArabicJoiningType::NonJoining;
    };
    auto nextJoining = [&](size_t idx) -> ArabicJoiningType {
        for (size_t i = idx + 1u; i < codepoints.size(); i++) {
            const ArabicJoiningType t = TextShaper::classifyArabicJoining(codepoints[i]);
            if (t != ArabicJoiningType::Transparent) {
                return t;
            }
        }
        return ArabicJoiningType::NonJoining;
    };

    for (size_t i = 0; i < codepoints.size(); i++) {
        if (TextShaper::classifyScript(codepoints[i]) != ScriptKind::Arabic) {
            continue;
        }
        const ArabicJoiningType cur = TextShaper::classifyArabicJoining(codepoints[i]);
        if (cur == ArabicJoiningType::NonJoining || cur == ArabicJoiningType::Transparent) {
            continue;
        }
        const bool linkPrev = joinsRight(cur) && joinsLeft(prevJoining(i));
        const bool linkNext = joinsLeft(cur) && joinsRight(nextJoining(i));
        if (linkPrev && linkNext) {
            outMasks[i] = kFeatureMedi;
        } else if (linkPrev) {
            outMasks[i] = kFeatureFina;
        } else if (linkNext) {
            outMasks[i] = kFeatureInit;
        } else {
            outMasks[i] = kFeatureIsol;
        }
    }
}

bool isCombiningMarkCodepoint(uint32_t cp) {
    return (cp >= 0x0300u && cp <= 0x036Fu) ||
        (cp >= 0x0591u && cp <= 0x05C7u) ||
        (cp >= 0x064Bu && cp <= 0x065Fu) ||
        cp == 0x0670u ||
        (cp >= 0x0900u && cp <= 0x0903u) ||
        (cp >= 0x093Au && cp <= 0x094Fu);
}
}

ScriptKind TextShaper::classifyScript(uint32_t cp) {
    if ((cp >= 0x0600u && cp <= 0x06FFu) ||
        (cp >= 0x0750u && cp <= 0x077Fu) ||
        (cp >= 0x08A0u && cp <= 0x08FFu) ||
        (cp >= 0xFB50u && cp <= 0xFDFFu) ||
        (cp >= 0xFE70u && cp <= 0xFEFFu)) {
        return ScriptKind::Arabic;
    }
    if (cp >= 0x0590u && cp <= 0x05FFu) {
        return ScriptKind::Hebrew;
    }
    if (cp >= 0x0900u && cp <= 0x097Fu) {
        return ScriptKind::Devanagari;
    }
    if (cp >= 0x0E00u && cp <= 0x0E7Fu) {
        return ScriptKind::Thai;
    }
    if ((cp >= 0x4E00u && cp <= 0x9FFFu) ||
        (cp >= 0x3040u && cp <= 0x30FFu) ||
        (cp >= 0xAC00u && cp <= 0xD7AFu)) {
        return ScriptKind::CJK;
    }
    if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= 0x00C0u && cp <= 0x024Fu)) {
        return ScriptKind::Latin;
    }
    return ScriptKind::Common;
}

uint32_t TextShaper::scriptTagFor(ScriptKind script) {
    switch (script) {
    case ScriptKind::Arabic:
        return makeOpenTypeTag('a', 'r', 'a', 'b');
    case ScriptKind::Hebrew:
        return makeOpenTypeTag('h', 'e', 'b', 'r');
    case ScriptKind::Devanagari:
        return makeOpenTypeTag('d', 'e', 'v', 'a');
    case ScriptKind::Thai:
        return makeOpenTypeTag('t', 'h', 'a', 'i');
    case ScriptKind::CJK:
        return makeOpenTypeTag('h', 'a', 'n', 'i');
    case ScriptKind::Latin:
    case ScriptKind::Common:
    default:
        return makeOpenTypeTag('l', 'a', 't', 'n');
    }
}

BiDiClass TextShaper::classifyBiDi(uint32_t cp) {
    if (cp == ' ' || cp == '\t') {
        return BiDiClass::WS;
    }
    if ((cp >= '0' && cp <= '9')) {
        return BiDiClass::EN;
    }
    if ((cp >= 0x0660u && cp <= 0x0669u) || (cp >= 0x06F0u && cp <= 0x06F9u)) {
        return BiDiClass::AN;
    }
    if (isCombiningMarkCodepoint(cp)) {
        return BiDiClass::NSM;
    }
    const ScriptKind s = classifyScript(cp);
    if (s == ScriptKind::Arabic) {
        return BiDiClass::AL;
    }
    if (s == ScriptKind::Hebrew) {
        return BiDiClass::R;
    }
    if (s == ScriptKind::Latin || s == ScriptKind::Devanagari || s == ScriptKind::Thai || s == ScriptKind::CJK) {
        return BiDiClass::L;
    }
    return BiDiClass::ON;
}

ArabicJoiningType TextShaper::classifyArabicJoining(uint32_t cp) {
    if (isArabicTransparent(cp)) {
        return ArabicJoiningType::Transparent;
    }
    if (cp == 0x0640u) {
        return ArabicJoiningType::JoinCausing;
    }
    for (const ArabicPresForm& f : kArabicPresForms) {
        if (f.codepoint == cp) {
            if (f.initialForm != 0u || f.medialForm != 0u) {
                return ArabicJoiningType::DualJoining;
            }
            if (f.finalForm != 0u) {
                return ArabicJoiningType::RightJoining;
            }
            return ArabicJoiningType::NonJoining;
        }
    }
    if (cp >= 0x0671u && cp <= 0x06D5u) {
        return ArabicJoiningType::DualJoining;
    }
    return ArabicJoiningType::NonJoining;
}

uint32_t TextShaper::mirrorPairedCodepoint(uint32_t cp) {
    switch (cp) {
    case '(':
        return ')';
    case ')':
        return '(';
    case '[':
        return ']';
    case ']':
        return '[';
    case '{':
        return '}';
    case '}':
        return '{';
    case '<':
        return '>';
    case '>':
        return '<';
    default:
        return cp;
    }
}

void TextShaper::computeBiDiLevels(
    std::span<const uint32_t> codepoints,
    std::vector<uint8_t>& outLevels,
    uint8_t& outBaseLevel) {
    const size_t n = codepoints.size();
    outLevels.assign(n, 0u);
    outBaseLevel = 0u;
    if (n == 0u) {
        return;
    }

    std::vector<BiDiClass> classes(n);
    bool baseSet = false;
    for (size_t i = 0; i < n; i++) {
        classes[i] = classifyBiDi(codepoints[i]);
        if (!baseSet) {
            if (classes[i] == BiDiClass::L) {
                outBaseLevel = 0u;
                baseSet = true;
            } else if (classes[i] == BiDiClass::R || classes[i] == BiDiClass::AL) {
                outBaseLevel = 1u;
                baseSet = true;
            }
        }
    }

    const BiDiClass sos = outBaseLevel == 1u ? BiDiClass::R : BiDiClass::L;
    BiDiClass prevStrong = sos;
    for (size_t i = 0; i < n; i++) {
        if (classes[i] == BiDiClass::NSM) {
            classes[i] = i > 0u ? classes[i - 1u] : sos;
        }
        if (classes[i] == BiDiClass::EN && prevStrong == BiDiClass::AL) {
            classes[i] = BiDiClass::AN;
        }
        if (classes[i] == BiDiClass::AL) {
            prevStrong = BiDiClass::AL;
            classes[i] = BiDiClass::R;
        } else if (classes[i] == BiDiClass::L || classes[i] == BiDiClass::R) {
            prevStrong = classes[i];
        }
    }

    auto resolveStrongDir = [&](size_t pos, bool forward) -> BiDiClass {
        if (forward) {
            for (size_t j = pos + 1u; j < n; j++) {
                if (classes[j] == BiDiClass::L) {
                    return BiDiClass::L;
                }
                if (classes[j] == BiDiClass::R) {
                    return BiDiClass::R;
                }
                if (classes[j] == BiDiClass::EN || classes[j] == BiDiClass::AN) {
                    return outBaseLevel == 1u ? BiDiClass::R : BiDiClass::L;
                }
            }
            return sos;
        }
        for (int j = static_cast<int>(pos) - 1; j >= 0; j--) {
            const BiDiClass c = classes[static_cast<size_t>(j)];
            if (c == BiDiClass::L) {
                return BiDiClass::L;
            }
            if (c == BiDiClass::R) {
                return BiDiClass::R;
            }
            if (c == BiDiClass::EN || c == BiDiClass::AN) {
                return outBaseLevel == 1u ? BiDiClass::R : BiDiClass::L;
            }
        }
        return sos;
    };

    for (size_t i = 0; i < n; i++) {
        if (classes[i] == BiDiClass::WS || classes[i] == BiDiClass::ON) {
            const BiDiClass left = resolveStrongDir(i, false);
            const BiDiClass right = resolveStrongDir(i, true);
            classes[i] = (left == right) ? left : sos;
        }
    }

    for (size_t i = 0; i < n; i++) {
        if ((outBaseLevel % 2u) == 0u) {
            if (classes[i] == BiDiClass::R) {
                outLevels[i] = outBaseLevel + 1u;
            } else if (classes[i] == BiDiClass::AN || classes[i] == BiDiClass::EN) {
                outLevels[i] = outBaseLevel + 2u;
            } else {
                outLevels[i] = outBaseLevel;
            }
        } else {
            if (classes[i] == BiDiClass::L || classes[i] == BiDiClass::EN || classes[i] == BiDiClass::AN) {
                outLevels[i] = outBaseLevel + 1u;
            } else {
                outLevels[i] = outBaseLevel;
            }
        }
    }
}

void TextShaper::reorderVisualLine(ShapedGlyphEntry* lineGlyphs, size_t count) {
    if (lineGlyphs == nullptr || count <= 1u) {
        return;
    }
    uint8_t maxLevel = 0u;
    uint8_t minOddLevel = 255u;
    for (size_t i = 0; i < count; i++) {
        maxLevel = std::max(maxLevel, lineGlyphs[i].bidiLevel);
        if ((lineGlyphs[i].bidiLevel % 2u) == 1u) {
            minOddLevel = std::min(minOddLevel, lineGlyphs[i].bidiLevel);
        }
    }
    if (minOddLevel == 255u || maxLevel == 0u) {
        return;
    }

    for (size_t i = 0; i < count; i++) {
        if ((lineGlyphs[i].bidiLevel % 2u) == 1u) {
            const uint32_t mirrored = mirrorPairedCodepoint(lineGlyphs[i].codepoint);
            if (mirrored != lineGlyphs[i].codepoint) {
                lineGlyphs[i].codepoint = mirrored;
                lineGlyphs[i].glyphPreShaped = false;
                lineGlyphs[i].glyphIndex = 0u;
            }
        }
    }

    for (int level = static_cast<int>(maxLevel); level >= static_cast<int>(minOddLevel); level--) {
        size_t i = 0;
        while (i < count) {
            if (lineGlyphs[i].bidiLevel < static_cast<uint8_t>(level)) {
                i += 1u;
                continue;
            }
            size_t end = i + 1u;
            while (end < count && lineGlyphs[end].bidiLevel >= static_cast<uint8_t>(level)) {
                end += 1u;
            }
            if (end - i > 1u) {
                std::reverse(lineGlyphs + i, lineGlyphs + end);
                if (level == static_cast<int>(minOddLevel)) {
                    size_t scan = i;
                    while (scan < end) {
                        size_t markEnd = scan;
                        while (markEnd < end && lineGlyphs[markEnd].isMark) {
                            markEnd += 1u;
                        }
                        if (markEnd > scan && markEnd < end) {
                            std::rotate(
                                lineGlyphs + scan,
                                lineGlyphs + markEnd,
                                lineGlyphs + markEnd + 1u);
                            scan = markEnd + 1u;
                        } else {
                            scan += 1u;
                        }
                    }
                }
            }
            i = end;
        }
    }
}

void TextShaper::shapeParagraph(
    FontAtlas& atlas,
    uint32_t primarySlot,
    const TextStyle& style,
    std::span<const uint32_t> codepoints,
    std::span<const uint32_t> clusterBytes,
    std::vector<ShapedGlyphEntry>& outGlyphs,
    uint8_t& outBaseLevel) {
    outGlyphs.clear();
    outBaseLevel = 0u;
    if (codepoints.empty()) {
        return;
    }

    std::vector<uint32_t> workingCp(codepoints.begin(), codepoints.end());
    std::vector<uint32_t> workingClusters(clusterBytes.begin(), clusterBytes.end());

    for (size_t i = 1u; i < workingCp.size(); i++) {
        if (isIndicPreBaseMatra(workingCp[i]) && classifyScript(workingCp[i]) == ScriptKind::Devanagari) {
            size_t base = i - 1u;
            while (base >= 2u && isIndicVirama(workingCp[base]) && isIndicConsonant(workingCp[base - 1u])) {
                base -= 2u;
            }
            if (isIndicConsonant(workingCp[base]) || base < i) {
                const uint32_t matraCp = workingCp[i];
                const uint32_t matraClus = workingClusters[i];
                for (size_t k = i; k > base; k--) {
                    workingCp[k] = workingCp[k - 1u];
                    workingClusters[k] = workingClusters[k - 1u];
                }
                workingCp[base] = matraCp;
                workingClusters[base] = matraClus;
            }
        }
    }

    std::vector<uint8_t> bidiLevels;
    computeBiDiLevels(workingCp, bidiLevels, outBaseLevel);

    std::vector<uint8_t> arabicMasks;
    computeArabicMasks(workingCp, arabicMasks);

    const TrueTypeFont* primaryFont = atlas.fontForSlot(primarySlot);
    const OpenTypeLayout* ot = (primaryFont != nullptr && primaryFont->isValid())
        ? &primaryFont->openTypeLayout()
        : nullptr;
    const bool fontHasArabicGsub = ot != nullptr &&
        ot->hasGsubScript(makeOpenTypeTag('a', 'r', 'a', 'b'));

    struct InitialChar {
        uint32_t cp = 0;
        uint32_t glyphIndex = 0;
        uint32_t slot = 0;
        uint32_t cluster = 0;
        ScriptKind script = ScriptKind::Common;
        uint8_t bidiLevel = 0;
        uint8_t arabicMask = 0;
    };
    std::vector<InitialChar> chars;
    chars.reserve(workingCp.size());

    for (size_t i = 0; i < workingCp.size(); i++) {
        uint32_t cp = workingCp[i];
        const ScriptKind scr = classifyScript(cp);
        const uint8_t arMask = arabicMasks[i];

        if (scr == ScriptKind::Arabic && arMask != 0u && !fontHasArabicGsub) {
            cp = lookupArabicPresForm(cp, arMask);
        }

        const AtlasGlyph& g = atlas.queryGlyphForSlot(
            primarySlot,
            cp,
            style.fontSize,
            style.fontWeight,
            style.italic);
        chars.push_back(InitialChar{
            cp,
            g.glyphIndex,
            g.fontSlot,
            workingClusters[i],
            scr,
            bidiLevels[i],
            arMask
        });
    }

    static constexpr std::array<OpenTypeFeatureRequest, 10> kDefaultGsubFeatures = {{
        {makeOpenTypeTag('c', 'c', 'm', 'p'), 0u},
        {makeOpenTypeTag('l', 'o', 'c', 'l'), 0u},
        {makeOpenTypeTag('i', 's', 'o', 'l'), kFeatureIsol},
        {makeOpenTypeTag('i', 'n', 'i', 't'), kFeatureInit},
        {makeOpenTypeTag('m', 'e', 'd', 'i'), kFeatureMedi},
        {makeOpenTypeTag('f', 'i', 'n', 'a'), kFeatureFina},
        {makeOpenTypeTag('r', 'l', 'i', 'g'), 0u},
        {makeOpenTypeTag('c', 'a', 'l', 't'), 0u},
        {makeOpenTypeTag('l', 'i', 'g', 'a'), 0u},
        {makeOpenTypeTag('c', 'l', 'i', 'g'), 0u}
    }};
    static constexpr std::array<OpenTypeFeatureRequest, 3> kDefaultGposFeatures = {{
        {makeOpenTypeTag('k', 'e', 'r', 'n'), 0u},
        {makeOpenTypeTag('m', 'a', 'r', 'k'), 0u},
        {makeOpenTypeTag('m', 'k', 'm', 'k'), 0u}
    }};

    size_t runStart = 0;
    while (runStart < chars.size()) {
        const uint32_t slot = chars[runStart].slot;
        const ScriptKind scr = chars[runStart].script;
        const uint8_t lvl = chars[runStart].bidiLevel;
        size_t runEnd = runStart + 1u;
        while (runEnd < chars.size() &&
            chars[runEnd].slot == slot &&
            chars[runEnd].bidiLevel == lvl &&
            (chars[runEnd].script == scr || chars[runEnd].script == ScriptKind::Common)) {
            runEnd += 1u;
        }

        const TrueTypeFont* runFont = atlas.fontForSlot(slot);
        const OpenTypeLayout* runOt = (runFont != nullptr && runFont->isValid())
            ? &runFont->openTypeLayout()
            : nullptr;

        if (runOt != nullptr && (runOt->hasGsub() || runOt->hasGpos())) {
            std::vector<OpenTypeGlyphRunItem> items;
            items.reserve(runEnd - runStart);
            for (size_t i = runStart; i < runEnd; i++) {
                OpenTypeGlyphRunItem it;
                it.glyphIndex = chars[i].glyphIndex;
                it.clusterByte = chars[i].cluster;
                it.featureMask = chars[i].arabicMask;
                it.isMark = isCombiningMarkCodepoint(chars[i].cp) || runOt->isMarkGlyph(chars[i].glyphIndex);
                items.push_back(it);
            }
            const uint32_t tag = scriptTagFor(scr);
            if (runOt->hasGsub()) {
                std::vector<OpenTypeFeatureRequest> gsubFeatures;
                gsubFeatures.reserve(kDefaultGsubFeatures.size());
                for (const OpenTypeFeatureRequest& f : kDefaultGsubFeatures) {
                    if (!style.ligatures &&
                        (f.tag == makeOpenTypeTag('l', 'i', 'g', 'a') ||
                            f.tag == makeOpenTypeTag('c', 'l', 'i', 'g'))) {
                        continue;
                    }
                    gsubFeatures.push_back(f);
                }
                runOt->applyGsub(tag, gsubFeatures, items);
            }
            if (runOt->hasGpos()) {
                std::vector<OpenTypeFeatureRequest> gposFeatures;
                gposFeatures.reserve(kDefaultGposFeatures.size());
                for (const OpenTypeFeatureRequest& f : kDefaultGposFeatures) {
                    if (!style.kerning && f.tag == makeOpenTypeTag('k', 'e', 'r', 'n')) {
                        continue;
                    }
                    gposFeatures.push_back(f);
                }
                runOt->applyGpos(tag, gposFeatures, items);
            }
            const float pxScale = runFont->scaleForPixelHeight(style.fontSize);
            for (size_t ii = 0; ii < items.size(); ii++) {
                const OpenTypeGlyphRunItem& it = items[ii];
                uint32_t cp = 0;
                for (size_t k = runStart; k < runEnd; k++) {
                    if (chars[k].cluster == it.clusterByte) {
                        cp = chars[k].cp;
                        break;
                    }
                }
                ShapedGlyphEntry entry;
                entry.codepoint = cp;
                entry.glyphIndex = it.glyphIndex;
                entry.fontSlot = slot;
                entry.clusterByte = it.clusterByte;
                entry.offsetX = it.xPlacementUnits * pxScale;
                entry.offsetY = -it.yPlacementUnits * pxScale;
                entry.advanceDeltaX = it.xAdvanceDeltaUnits * pxScale;
                entry.bidiLevel = lvl;
                entry.isMark = it.isMark;
                entry.isSpace = (cp == ' ' || cp == '\t');
                entry.glyphPreShaped = true;
                outGlyphs.push_back(entry);
            }
        } else {
            for (size_t i = runStart; i < runEnd; i++) {
                ShapedGlyphEntry entry;
                entry.codepoint = chars[i].cp;
                entry.glyphIndex = chars[i].glyphIndex;
                entry.fontSlot = chars[i].slot;
                entry.clusterByte = chars[i].cluster;
                entry.bidiLevel = lvl;
                entry.isMark = isCombiningMarkCodepoint(chars[i].cp);
                entry.isSpace = (chars[i].cp == ' ' || chars[i].cp == '\t');
                entry.glyphPreShaped = false;
                outGlyphs.push_back(entry);
            }
        }

        runStart = runEnd;
    }
}
}
