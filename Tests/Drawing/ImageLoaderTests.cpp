#include "Core/Context.h"
#include "Drawing/ImageLoader.h"
#include "Widgets/Widgets.h"
#include "TestRegistry.h"

#include <cstdio>
#include <fstream>
#include <vector>

HOLO_TEST(ImageLoader_WhenValidPngBmpTgaJpegProvided_DecodesRgba8Accurately) {
    const std::vector<uint8_t> bmp2x1 = {
        'B', 'M',
        62, 0, 0, 0,
        0, 0, 0, 0,
        54, 0, 0, 0,
        40, 0, 0, 0,
        2, 0, 0, 0,
        1, 0, 0, 0,
        1, 0,
        24, 0,
        0, 0, 0, 0,
        8, 0, 0, 0,
        0, 0, 0, 0,
        0, 0, 0, 0,
        0, 0, 0, 0,
        0, 0, 0, 0,
        10, 20, 200,
        50, 180, 30,
        0, 0
    };
    const holo::DecodedImage bmp = holo::ImageLoader::loadFromMemory(bmp2x1);
    HOLO_EXPECT(bmp.isValid());
    HOLO_EXPECT(bmp.width == 2 && bmp.height == 1);
    HOLO_EXPECT(bmp.pixelsRgba8[0] == 200 && bmp.pixelsRgba8[1] == 20 && bmp.pixelsRgba8[2] == 10);
    HOLO_EXPECT(bmp.pixelsRgba8[4] == 30 && bmp.pixelsRgba8[5] == 180 && bmp.pixelsRgba8[6] == 50);

    const std::vector<uint8_t> tga1x1 = {
        0, 0, 2,
        0, 0, 0, 0, 0,
        0, 0, 0, 0,
        1, 0,
        1, 0,
        32, 0x20,
        90, 140, 210, 180
    };
    const holo::DecodedImage tga = holo::ImageLoader::loadFromMemory(tga1x1);
    HOLO_EXPECT(tga.isValid());
    HOLO_EXPECT(tga.width == 1 && tga.height == 1);
    HOLO_EXPECT(tga.pixelsRgba8[0] == 210 && tga.pixelsRgba8[1] == 140);
    HOLO_EXPECT(tga.pixelsRgba8[2] == 90 && tga.pixelsRgba8[3] == 180);

    const std::vector<uint8_t> png1x1 = {
        0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au,
        0, 0, 0, 13, 'I', 'H', 'D', 'R',
        0, 0, 0, 1, 0, 0, 0, 1, 8, 6, 0, 0, 0,
        0, 0, 0, 0,
        0, 0, 0, 16, 'I', 'D', 'A', 'T',
        0x78u, 0x01u,
        0x01u, 0x05u, 0x00u, 0xFAu, 0xFFu,
        0x00u, 0x28u, 0x80u, 0xC8u, 0xFFu,
        0x00u, 0x00u, 0x00u, 0x00u,
        0, 0, 0, 0,
        0, 0, 0, 0, 'I', 'E', 'N', 'D',
        0, 0, 0, 0
    };
    const holo::DecodedImage png = holo::ImageLoader::loadFromMemory(png1x1);
    HOLO_EXPECT(png.isValid());
    HOLO_EXPECT(png.width == 1 && png.height == 1);
    HOLO_EXPECT(png.pixelsRgba8[0] == 40 && png.pixelsRgba8[1] == 128);
    HOLO_EXPECT(png.pixelsRgba8[2] == 200 && png.pixelsRgba8[3] == 255);

    std::vector<uint8_t> jpeg8x8 = {
        0xFFu, 0xD8u,
        0xFFu, 0xDBu, 0x00u, 0x43u, 0x00u
    };
    jpeg8x8.insert(jpeg8x8.end(), 64u, 1u);
    jpeg8x8.insert(jpeg8x8.end(), {
        0xFFu, 0xC0u, 0x00u, 0x0Bu, 8u, 0u, 8u, 0u, 8u, 1u, 1u, 0x11u, 0u,
        0xFFu, 0xC4u, 0x00u, 0x14u, 0x00u,
        1u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
        0x00u,
        0xFFu, 0xC4u, 0x00u, 0x14u, 0x10u,
        1u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
        0x00u,
        0xFFu, 0xDAu, 0x00u, 0x08u, 1u, 1u, 0x00u, 0u, 63u, 0u,
        0x00u,
        0xFFu, 0xD9u
    });
    const holo::DecodedImage jpg = holo::ImageLoader::loadFromMemory(jpeg8x8);
    HOLO_EXPECT(jpg.isValid());
    HOLO_EXPECT(jpg.width == 8 && jpg.height == 8);
    HOLO_EXPECT(jpg.pixelsRgba8[0] == 128 && jpg.pixelsRgba8[3] == 255);
}

HOLO_TEST(Context_WhenImageFileOrMemoryLoaded_CachesTextureViaCallbacksAndDestroysOnClear) {
    holo::Context ui;
    int creates = 0;
    int destroys = 0;
    holo::TextureId nextId = 100u;

    ui.setTextureCallbacks({
        [&](int w, int h, const uint8_t*) -> holo::TextureId {
            creates += (w > 0 && h > 0) ? 1 : 0;
            return nextId++;
        },
        [&](holo::TextureId) {
            destroys += 1;
        }
    });

    const std::string tempPath = "test_holo_img.bmp";
    {
        const std::vector<uint8_t> bmp1x1 = {
            'B', 'M', 58, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,
            40, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 32, 0,
            0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            55, 110, 220, 255
        };
        std::ofstream out(tempPath, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bmp1x1.data()), static_cast<std::streamsize>(bmp1x1.size()));
    }

    const holo::CachedImageTexture first = ui.loadImageTexture(tempPath);
    const holo::CachedImageTexture second = ui.loadImageTexture(tempPath);
    HOLO_EXPECT(first.textureId == 100u && second.textureId == 100u);
    HOLO_EXPECT(creates == 1);

    ui.beginFrame(400.0f, 300.0f, 0.0f, 0.0f, false);
    holo::image(tempPath, holo::Vec2(), holo::style().radius(8));
    holo::box(holo::style().width(80).height(40).backgroundImage(tempPath));
    holo::end();
    ui.endFrame();
    HOLO_EXPECT(creates == 1);

    ui.clearImageTextureCache();
    HOLO_EXPECT(destroys == 1);
    std::remove(tempPath.c_str());
}

HOLO_TEST(JpegAndSvgPath_WhenInvalidTableIndexOrUnterminatedSliceGiven_HandleSafely) {
    const std::vector<uint8_t> badJpeg = {
        0xFFu, 0xD8u,
        0xFFu, 0xC0u, 0x00u, 0x0Bu, 0x08u, 0x00u, 0x08u, 0x00u, 0x08u, 0x01u, 0x01u, 0x11u, 0x00u,
        0xFFu, 0xDAu, 0x00u, 0x08u, 0x01u, 0x01u, 0x44u, 0x00u, 0x3Fu, 0x00u,
        0x00u, 0xFFu, 0xD9u
    };
    const holo::DecodedImage bad = holo::ImageLoader::loadFromMemory(badJpeg);
    HOLO_EXPECT(!bad.isValid());

    const char rawSvg[] = {'M', '0', ' ', '0', 'L', '1', '0', ' ', '2', '0', '9', '9'};
    const auto subpaths = holo::SvgPath::parse(std::string_view(rawSvg, 10));
    HOLO_EXPECT(subpaths.size() == 1u);
    HOLO_EXPECT(subpaths[0].points.size() == 2u);
    HOLO_EXPECT_NEAR(subpaths[0].points[1].x, 10.0f, 0.01f);
    HOLO_EXPECT_NEAR(subpaths[0].points[1].y, 20.0f, 0.01f);
}

HOLO_TEST(AnimatedGif_WhenTwoFramesProvided_DecodesCanvasDelayAndLoopCount) {
    const std::vector<uint8_t> gif = {
        'G', 'I', 'F', '8', '9', 'a',
        0x01u, 0x00u, 0x01u, 0x00u,
        0x80u, 0x00u, 0x00u,
        0xFFu, 0x00u, 0x00u,
        0x00u, 0x00u, 0xFFu,
        0x21u, 0xFFu, 0x0Bu,
        'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0',
        0x03u, 0x01u, 0x03u, 0x00u, 0x00u,
        0x21u, 0xF9u, 0x04u, 0x00u, 0x05u, 0x00u, 0x00u, 0x00u,
        0x2Cu, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x01u, 0x00u, 0x00u,
        0x02u, 0x02u, 0x44u, 0x01u, 0x00u,
        0x21u, 0xF9u, 0x04u, 0x00u, 0x0Cu, 0x00u, 0x00u, 0x00u,
        0x2Cu, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x01u, 0x00u, 0x00u,
        0x02u, 0x02u, 0x4Cu, 0x01u, 0x00u,
        0x3Bu
    };
    const holo::AnimatedImage anim = holo::ImageLoader::loadAnimatedFromMemory(gif);
    HOLO_EXPECT(anim.isValid());
    HOLO_EXPECT(anim.width == 1 && anim.height == 1);
    HOLO_EXPECT(anim.loopCount == 3);
    HOLO_EXPECT(anim.frames.size() == 2u);
    HOLO_EXPECT(anim.frames[0].delayMs == 50);
    HOLO_EXPECT(anim.frames[1].delayMs == 120);
    HOLO_EXPECT(anim.frames[0].image.pixelsRgba8[0] == 255u);
    HOLO_EXPECT(anim.frames[0].image.pixelsRgba8[2] == 0u);
    HOLO_EXPECT(anim.frames[1].image.pixelsRgba8[0] == 0u);
    HOLO_EXPECT(anim.frames[1].image.pixelsRgba8[2] == 255u);

    const holo::DecodedImage still = holo::ImageLoader::loadFromMemory(gif);
    HOLO_EXPECT(still.isValid());
    HOLO_EXPECT(still.pixelsRgba8[0] == 255u);
}

HOLO_TEST(WebpLossless_WhenValidVp8lProvided_DecodesPixels) {
    std::vector<uint8_t> vp8l = {0x2Fu, 0x00u, 0x00u, 0x00u, 0x00u};
    uint64_t bitBuf = 0;
    int bitCount = 0;
    auto pushBits = [&](uint32_t val, int n) {
        bitBuf |= static_cast<uint64_t>(val) << bitCount;
        bitCount += n;
        while (bitCount >= 8) {
            vp8l.push_back(static_cast<uint8_t>(bitBuf & 0xFFu));
            bitBuf >>= 8;
            bitCount -= 8;
        }
    };
    auto pushSimpleSym = [&](uint32_t sym) {
        pushBits(1u, 1);
        pushBits(0u, 1);
        pushBits(1u, 1);
        pushBits(sym, 8);
    };
    pushBits(0u, 1);
    pushBits(0u, 1);
    pushBits(0u, 1);
    pushSimpleSym(128u);
    pushSimpleSym(255u);
    pushSimpleSym(64u);
    pushSimpleSym(255u);
    pushSimpleSym(0u);
    if (bitCount > 0) {
        vp8l.push_back(static_cast<uint8_t>(bitBuf & 0xFFu));
    }

    const uint32_t chunkSize = static_cast<uint32_t>(vp8l.size());
    const uint32_t riffSize = 12u + chunkSize + (chunkSize & 1u);
    std::vector<uint8_t> webp = {'R', 'I', 'F', 'F'};
    for (int i = 0; i < 4; i++) {
        webp.push_back(static_cast<uint8_t>((riffSize >> (i * 8)) & 0xFFu));
    }
    webp.insert(webp.end(), {'W', 'E', 'B', 'P', 'V', 'P', '8', 'L'});
    for (int i = 0; i < 4; i++) {
        webp.push_back(static_cast<uint8_t>((chunkSize >> (i * 8)) & 0xFFu));
    }
    webp.insert(webp.end(), vp8l.begin(), vp8l.end());
    if ((chunkSize & 1u) != 0u) {
        webp.push_back(0u);
    }

    const holo::DecodedImage img = holo::ImageLoader::loadFromMemory(webp);
    HOLO_EXPECT(img.isValid());
    HOLO_EXPECT(img.width == 1 && img.height == 1);
    HOLO_EXPECT(img.pixelsRgba8[0] == 255u);
    HOLO_EXPECT(img.pixelsRgba8[1] == 128u);
    HOLO_EXPECT(img.pixelsRgba8[2] == 64u);
    HOLO_EXPECT(img.pixelsRgba8[3] == 255u);
}
