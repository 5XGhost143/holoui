#pragma once

#include <cstdint>

namespace holo {

enum class Theme : uint8_t {
    Dark = 0,
    Light = 1
};

inline constexpr Theme Dark = Theme::Dark;
inline constexpr Theme Light = Theme::Light;

}
