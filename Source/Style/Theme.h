#pragma once

#include <cstdint>

namespace holo {
enum class Theme : uint8_t {
    Dark = 0,
    Light = 1,
    HighContrast = 2,
    Midnight = 3,
    Nord = 4
};

inline constexpr Theme Dark = Theme::Dark;
inline constexpr Theme Light = Theme::Light;
inline constexpr Theme HighContrast = Theme::HighContrast;
inline constexpr Theme Midnight = Theme::Midnight;
inline constexpr Theme Nord = Theme::Nord;
}
