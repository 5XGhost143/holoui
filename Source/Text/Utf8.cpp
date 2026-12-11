#include "Text/Utf8.h"

namespace holo {
namespace {
constexpr uint32_t kReplacementCodepoint = 0xFFFDu;
constexpr uint32_t kSurrogateStart = 0xD800u;
constexpr uint32_t kSurrogateEnd = 0xDFFFu;
constexpr uint32_t kMaxUnicodeCodepoint = 0x10FFFFu;
}

uint32_t Utf8::decodeNext(std::string_view text, size_t& cursor) {
    if (cursor >= text.size()) {
        return 0;
    }

    const uint8_t b0 = static_cast<uint8_t>(text[cursor]);
    if ((b0 & 0x80u) == 0u) {
        cursor += 1;
        return b0;
    }

    if ((b0 & 0xE0u) == 0xC0u) {
        if (cursor + 1 >= text.size()) {
            cursor = text.size();
            return kReplacementCodepoint;
        }
        const uint8_t b1 = static_cast<uint8_t>(text[cursor + 1]);
        if ((b1 & 0xC0u) != 0x80u) {
            cursor += 1;
            return kReplacementCodepoint;
        }
        cursor += 2;
        const uint32_t codepoint = ((static_cast<uint32_t>(b0 & 0x1Fu) << 6u) |
            static_cast<uint32_t>(b1 & 0x3Fu));
        return codepoint >= 0x80u ? codepoint : kReplacementCodepoint;
    }

    if ((b0 & 0xF0u) == 0xE0u) {
        if (cursor + 2 >= text.size()) {
            cursor = text.size();
            return kReplacementCodepoint;
        }
        const uint8_t b1 = static_cast<uint8_t>(text[cursor + 1]);
        const uint8_t b2 = static_cast<uint8_t>(text[cursor + 2]);
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) {
            cursor += 1;
            return kReplacementCodepoint;
        }
        cursor += 3;
        const uint32_t codepoint = ((static_cast<uint32_t>(b0 & 0x0Fu) << 12u) |
            (static_cast<uint32_t>(b1 & 0x3Fu) << 6u) |
            static_cast<uint32_t>(b2 & 0x3Fu));
        if (codepoint < 0x800u || (codepoint >= kSurrogateStart && codepoint <= kSurrogateEnd)) {
            return kReplacementCodepoint;
        }
        return codepoint;
    }

    if ((b0 & 0xF8u) == 0xF0u) {
        if (cursor + 3 >= text.size()) {
            cursor = text.size();
            return kReplacementCodepoint;
        }
        const uint8_t b1 = static_cast<uint8_t>(text[cursor + 1]);
        const uint8_t b2 = static_cast<uint8_t>(text[cursor + 2]);
        const uint8_t b3 = static_cast<uint8_t>(text[cursor + 3]);
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) {
            cursor += 1;
            return kReplacementCodepoint;
        }
        cursor += 4;
        const uint32_t codepoint = ((static_cast<uint32_t>(b0 & 0x07u) << 18u) |
            (static_cast<uint32_t>(b1 & 0x3Fu) << 12u) |
            (static_cast<uint32_t>(b2 & 0x3Fu) << 6u) |
            static_cast<uint32_t>(b3 & 0x3Fu));
        return (codepoint >= 0x10000u && codepoint <= kMaxUnicodeCodepoint)
            ? codepoint
            : kReplacementCodepoint;
    }

    cursor += 1;
    return kReplacementCodepoint;
}
}
