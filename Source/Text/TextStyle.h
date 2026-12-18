#pragma once

#include "Drawing/Brush.h"
#include "Drawing/Color.h"
#include "Drawing/Shadow.h"
#include "Style/LayoutTypes.h"

#include <cstdint>
#include <string>

namespace holo {
enum class TextAlign : uint8_t {
    Left = 0,
    Center = 1,
    Right = 2
};

struct TextStyle {
    std::string fontFamily = "default";
    float fontSize = 16.0f;
    int fontWeight = 400;
    bool italic = false;
    float lineHeightMultiplier = 1.4f;
    float letterSpacing = 0.0f;
    TextAlign align = TextAlign::Left;
    Color color = Color(1.0f, 1.0f, 1.0f, 1.0f);
    Shadow textShadow;
    bool wrap = true;
    bool ellipsis = false;
    int lineClamp = 0;
    bool balance = false;
    TextDecoration decoration = TextDecoration::None;
    TextDecorationStyle decorationStyle = TextDecorationStyle::Solid;
    Color decorationColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    bool hasDecorationColor = false;
    float underlineOffset = 2.0f;
    float decorationThickness = 1.5f;
    float textIndent = 0.0f;
    float wordSpacing = 0.0f;
    bool textBoxTrim = false;
    TextTransform transform = TextTransform::None;
    WhiteSpace whiteSpace = WhiteSpace::Normal;
    bool tabularNums = false;
    bool ligatures = true;
    bool kerning = true;
    Brush gradientFill = Brush::none();
};
}
