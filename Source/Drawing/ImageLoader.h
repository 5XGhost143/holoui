#pragma once

#include "Drawing/DrawCommand.h"
#include "Geometry/Vec2.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace holo {
struct CachedImageTexture {
    TextureId textureId = kNoTexture;
    Vec2 size;
};

struct DecodedImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixelsRgba8;

    bool isValid() const {
        return width > 0 && height > 0 &&
            pixelsRgba8.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    }
};

struct AnimatedImageFrame {
    DecodedImage image;
    int delayMs = 100;
};

struct AnimatedImage {
    int width = 0;
    int height = 0;
    int loopCount = 0;
    std::vector<AnimatedImageFrame> frames;

    bool isValid() const {
        return width > 0 && height > 0 && !frames.empty() && frames.front().image.isValid();
    }
};

class ImageLoader {
public:
    static DecodedImage loadFromFile(std::string_view filePath);
    static DecodedImage loadFromMemory(std::span<const uint8_t> encodedBytes);
    static AnimatedImage loadAnimatedFromFile(std::string_view filePath);
    static AnimatedImage loadAnimatedFromMemory(std::span<const uint8_t> encodedBytes);
    static bool inflateZlib(std::span<const uint8_t> zlibBytes, std::vector<uint8_t>& outRaw);
};
}
