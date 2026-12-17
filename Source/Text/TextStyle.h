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
    float underlineOffset = 2.0f;
    float decorationThickness = 1.5f;
    TextTransform transform = TextTransform::None;
    WhiteSpace whiteSpace = WhiteSpace::Normal;
    bool tabularNums = false;
    Brush gradientFill = Brush::none();
};
}
