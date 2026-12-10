#pragma once

#include "Drawing/DrawCommand.h"
#include "Geometry/Vec2.h"
#include "Style/Style.h"

#include <string>
#include <string_view>

namespace holo {

void window(std::string_view title, const Style& customStyle = Style());
void box(const Style& customStyle = Style());
void scrollArea(const Style& customStyle = Style());
void end();

void text(std::string_view content, const Style& customStyle = Style());
bool button(
    std::string_view label,
    const Style& customStyle = Style(),
    bool enabled = true);
bool checkbox(
    std::string_view label,
    bool& checked,
    const Style& customStyle = Style(),
    bool enabled = true);
bool toggle(
    std::string_view label,
    bool& value,
    const Style& customStyle = Style(),
    bool enabled = true);
bool slider(
    std::string_view label,
    float& value,
    float minValue = 0.0f,
    float maxValue = 1.0f,
    const Style& customStyle = Style(),
    bool enabled = true);
bool textInput(
    std::string_view placeholder,
    std::string& value,
    const Style& customStyle = Style(),
    bool enabled = true);
void image(
    TextureId textureId,
    const Vec2& size,
    const Style& customStyle = Style());
void separator(const Style& customStyle = Style());

}
