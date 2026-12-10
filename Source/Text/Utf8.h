#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace holo {

struct Utf8 {
    static uint32_t decodeNext(std::string_view text, size_t& cursor);
};

}
