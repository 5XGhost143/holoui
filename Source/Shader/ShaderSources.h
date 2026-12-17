#pragma once

#include "Shader/EffectHlsl.h"
#include "Shader/UIHlsl.h"

#include <string_view>

namespace holo::shader {
inline constexpr std::string_view uiHlslSource() {
    return kUIHlslSource;
}

inline constexpr std::string_view effectHlslSource() {
    return kEffectHlslSource;
}
}
