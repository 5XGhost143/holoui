#pragma once

#include <cstdint>
#include <vector>

namespace holo {

struct EmbeddedFont {
    static const std::vector<uint8_t>& defaultTrueTypeBytes();
};

}
