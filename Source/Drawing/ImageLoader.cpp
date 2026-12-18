#include "Drawing/ImageLoader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>

namespace holo {
namespace {
constexpr uint32_t kMaxImageDimension = 16384u;

uint16_t readLe16(std::span<const uint8_t> d, size_t off) {
    return static_cast<uint16_t>(d[off]) | (static_cast<uint16_t>(d[off + 1]) << 8u);
}

uint32_t readLe32(std::span<const uint8_t> d, size_t off) {
    return static_cast<uint32_t>(d[off]) |
        (static_cast<uint32_t>(d[off + 1]) << 8u) |
        (static_cast<uint32_t>(d[off + 2]) << 16u) |
        (static_cast<uint32_t>(d[off + 3]) << 24u);
}

int32_t readLeS32(std::span<const uint8_t> d, size_t off) {
    return static_cast<int32_t>(readLe32(d, off));
}

uint16_t readBe16(std::span<const uint8_t> d, size_t off) {
    return (static_cast<uint16_t>(d[off]) << 8u) | static_cast<uint16_t>(d[off + 1]);
}

uint32_t readBe32(std::span<const uint8_t> d, size_t off) {
    return (static_cast<uint32_t>(d[off]) << 24u) |
        (static_cast<uint32_t>(d[off + 1]) << 16u) |
        (static_cast<uint32_t>(d[off + 2]) << 8u) |
        static_cast<uint32_t>(d[off + 3]);
}

uint8_t clampByte(int value) {
    if (value < 0) {
        return 0u;
    }
    if (value > 255) {
        return 255u;
    }
    return static_cast<uint8_t>(value);
}

struct InflateHuffman {
    static constexpr int kMaxBits = 15;
    std::array<int, kMaxBits + 1> counts{};
    std::array<int, kMaxBits + 1> offsets{};
    std::vector<uint16_t> symbols;

    bool build(std::span<const uint8_t> codeLengths) {
        counts.fill(0);
        for (uint8_t len : codeLengths) {
            if (len > kMaxBits) {
                return false;
            }
            if (len > 0) {
                counts[len] += 1;
            }
        }
        int total = 0;
        for (int bits = 1; bits <= kMaxBits; bits++) {
            offsets[bits] = total;
            total += counts[bits];
        }
        symbols.assign(static_cast<size_t>(total), 0u);
        std::array<int, kMaxBits + 1> nextOffset = offsets;
        for (size_t sym = 0; sym < codeLengths.size(); sym++) {
            const uint8_t len = codeLengths[sym];
            if (len > 0) {
                symbols[static_cast<size_t>(nextOffset[len]++)] = static_cast<uint16_t>(sym);
            }
        }
        return true;
    }
};

struct DeflateBitReader {
    std::span<const uint8_t> data;
    size_t bytePos = 0;
    uint32_t bitBuffer = 0;
    int bitCount = 0;

    bool ensureBits(int n) {
        while (bitCount < n) {
            if (bytePos >= data.size()) {
                return false;
            }
            bitBuffer |= static_cast<uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
        return true;
    }

    bool readBits(int n, uint32_t& out) {
        if (n == 0) {
            out = 0u;
            return true;
        }
        if (!ensureBits(n)) {
            return false;
        }
        out = bitBuffer & ((1u << n) - 1u);
        bitBuffer >>= n;
        bitCount -= n;
        return true;
    }

    void alignByte() {
        const int discard = bitCount & 7;
        bitBuffer >>= discard;
        bitCount -= discard;
    }

    bool decodeSymbol(const InflateHuffman& tree, uint16_t& outSym) {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= InflateHuffman::kMaxBits; len++) {
            uint32_t bit = 0;
            if (!readBits(1, bit)) {
                return false;
            }
            code |= static_cast<int>(bit);
            const int count = tree.counts[len];
            if (code - count < first) {
                const size_t symIdx = static_cast<size_t>(index + (code - first));
                if (symIdx >= tree.symbols.size()) {
                    return false;
                }
                outSym = tree.symbols[symIdx];
                return true;
            }
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return false;
    }
};

bool inflateZlibInternal(std::span<const uint8_t> zlibBytes, std::vector<uint8_t>& outRaw) {
    if (zlibBytes.size() < 6) {
        return false;
    }
    const uint8_t cmf = zlibBytes[0];
    const uint8_t flg = zlibBytes[1];
    if ((cmf & 0x0Fu) != 8u || (((static_cast<uint16_t>(cmf) << 8u) | flg) % 31u) != 0u) {
        return false;
    }
    size_t startOffset = 2;
    if ((flg & 0x20u) != 0u) {
        if (zlibBytes.size() < 10) {
            return false;
        }
        startOffset += 4;
    }

    DeflateBitReader reader{zlibBytes.subspan(startOffset)};
    outRaw.clear();

    static constexpr std::array<uint16_t, 29> kLenBase = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr std::array<uint8_t, 29> kLenExtra = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr std::array<uint16_t, 30> kDistBase = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr std::array<uint8_t, 30> kDistExtra = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static constexpr std::array<uint8_t, 19> kCodeOrder = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    uint32_t isFinal = 0;
    do {
        uint32_t blockType = 0;
        if (!reader.readBits(1, isFinal) || !reader.readBits(2, blockType)) {
            return false;
        }
        if (blockType == 0u) {
            reader.alignByte();
            if (reader.bytePos + 4 > reader.data.size()) {
                return false;
            }
            const uint16_t len = readLe16(reader.data, reader.bytePos);
            const uint16_t nlen = readLe16(reader.data, reader.bytePos + 2);
            reader.bytePos += 4;
            if (static_cast<uint16_t>(len ^ 0xFFFFu) != nlen ||
                reader.bytePos + len > reader.data.size()) {
                return false;
            }
            outRaw.insert(
                outRaw.end(),
                reader.data.data() + reader.bytePos,
                reader.data.data() + reader.bytePos + len);
            reader.bytePos += len;
        } else if (blockType == 1u || blockType == 2u) {
            InflateHuffman litTree;
            InflateHuffman distTree;
            if (blockType == 1u) {
                std::array<uint8_t, 288> litLens{};
                for (size_t i = 0; i <= 143; i++) {
                    litLens[i] = 8;
                }
                for (size_t i = 144; i <= 255; i++) {
                    litLens[i] = 9;
                }
                for (size_t i = 256; i <= 279; i++) {
                    litLens[i] = 7;
                }
                for (size_t i = 280; i <= 287; i++) {
                    litLens[i] = 8;
                }
                std::array<uint8_t, 32> distLens{};
                distLens.fill(5);
                if (!litTree.build(litLens) || !distTree.build(distLens)) {
                    return false;
                }
            } else {
                uint32_t hlit = 0;
                uint32_t hdist = 0;
                uint32_t hclen = 0;
                if (!reader.readBits(5, hlit) ||
                    !reader.readBits(5, hdist) ||
                    !reader.readBits(4, hclen)) {
                    return false;
                }
                const size_t numLit = hlit + 257u;
                const size_t numDist = hdist + 1u;
                const size_t numCode = hclen + 4u;
                if (numLit > 286u || numDist > 30u || numCode > 19u) {
                    return false;
                }
                std::array<uint8_t, 19> codeLenLengths{};
                for (size_t i = 0; i < numCode; i++) {
                    uint32_t v = 0;
                    if (!reader.readBits(3, v)) {
                        return false;
                    }
                    codeLenLengths[kCodeOrder[i]] = static_cast<uint8_t>(v);
                }
                InflateHuffman codeTree;
                if (!codeTree.build(codeLenLengths)) {
                    return false;
                }
                std::vector<uint8_t> combined(numLit + numDist, 0u);
                size_t idx = 0;
                while (idx < combined.size()) {
                    uint16_t sym = 0;
                    if (!reader.decodeSymbol(codeTree, sym)) {
                        return false;
                    }
                    if (sym < 16u) {
                        combined[idx++] = static_cast<uint8_t>(sym);
                    } else {
                        uint32_t extra = 0;
                        uint8_t repeatVal = 0;
                        size_t repeatCount = 0;
                        if (sym == 16u) {
                            if (idx == 0 || !reader.readBits(2, extra)) {
                                return false;
                            }
                            repeatVal = combined[idx - 1];
                            repeatCount = 3u + extra;
                        } else if (sym == 17u) {
                            if (!reader.readBits(3, extra)) {
                                return false;
                            }
                            repeatCount = 3u + extra;
                        } else if (sym == 18u) {
                            if (!reader.readBits(7, extra)) {
                                return false;
                            }
                            repeatCount = 11u + extra;
                        } else {
                            return false;
                        }
                        if (idx + repeatCount > combined.size()) {
                            return false;
                        }
                        for (size_t r = 0; r < repeatCount; r++) {
                            combined[idx++] = repeatVal;
                        }
                    }
                }
                if (!litTree.build(std::span<const uint8_t>(combined.data(), numLit)) ||
                    !distTree.build(std::span<const uint8_t>(combined.data() + numLit, numDist))) {
                    return false;
                }
            }

            while (true) {
                uint16_t sym = 0;
                if (!reader.decodeSymbol(litTree, sym)) {
                    return false;
                }
                if (sym < 256u) {
                    outRaw.push_back(static_cast<uint8_t>(sym));
                } else if (sym == 256u) {
                    break;
                } else {
                    const size_t lenIdx = static_cast<size_t>(sym - 257u);
                    if (lenIdx >= kLenBase.size()) {
                        return false;
                    }
                    uint32_t extraLen = 0;
                    if (!reader.readBits(kLenExtra[lenIdx], extraLen)) {
                        return false;
                    }
                    const size_t matchLen = kLenBase[lenIdx] + extraLen;

                    uint16_t distSym = 0;
                    if (!reader.decodeSymbol(distTree, distSym) || distSym >= kDistBase.size()) {
                        return false;
                    }
                    uint32_t extraDist = 0;
                    if (!reader.readBits(kDistExtra[distSym], extraDist)) {
                        return false;
                    }
                    const size_t dist = kDistBase[distSym] + extraDist;
                    if (dist == 0 || dist > outRaw.size()) {
                        return false;
                    }
                    for (size_t m = 0; m < matchLen; m++) {
                        const uint8_t copyByte = outRaw[outRaw.size() - dist];
                        outRaw.push_back(copyByte);
                    }
                }
            }
        } else {
            return false;
        }
    } while (isFinal == 0u);
    return true;
}

uint8_t paethPredictor(uint8_t a, uint8_t b, uint8_t c) {
    const int p = static_cast<int>(a) + static_cast<int>(b) - static_cast<int>(c);
    const int pa = std::abs(p - static_cast<int>(a));
    const int pb = std::abs(p - static_cast<int>(b));
    const int pc = std::abs(p - static_cast<int>(c));
    if (pa <= pb && pa <= pc) {
        return a;
    }
    if (pb <= pc) {
        return b;
    }
    return c;
}

DecodedImage decodePng(std::span<const uint8_t> bytes) {
    DecodedImage out;
    if (bytes.size() < 33) {
        return out;
    }
    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t bitDepth = 0;
    uint8_t colorType = 0;
    uint8_t interlace = 0;
    bool hasIhdr = false;
    std::vector<uint8_t> plte;
    std::vector<uint8_t> trns;
    std::vector<uint8_t> idat;

    size_t pos = 8;
    while (pos + 12 <= bytes.size()) {
        const uint32_t chunkLen = readBe32(bytes, pos);
        if (pos + 12 + chunkLen > bytes.size()) {
            return out;
        }
        const uint8_t* tag = bytes.data() + pos + 4;
        const std::span<const uint8_t> payload = bytes.subspan(pos + 8, chunkLen);
        pos += 12 + chunkLen;

        if (std::memcmp(tag, "IHDR", 4) == 0) {
            if (chunkLen < 13) {
                return out;
            }
            width = readBe32(payload, 0);
            height = readBe32(payload, 4);
            bitDepth = payload[8];
            colorType = payload[9];
            interlace = payload[12];
            hasIhdr = true;
        } else if (std::memcmp(tag, "PLTE", 4) == 0) {
            plte.assign(payload.begin(), payload.end());
        } else if (std::memcmp(tag, "tRNS", 4) == 0) {
            trns.assign(payload.begin(), payload.end());
        } else if (std::memcmp(tag, "IDAT", 4) == 0) {
            idat.insert(idat.end(), payload.begin(), payload.end());
        } else if (std::memcmp(tag, "IEND", 4) == 0) {
            break;
        }
    }

    if (!hasIhdr || width == 0 || height == 0 ||
        width > kMaxImageDimension || height > kMaxImageDimension ||
        interlace != 0 || idat.empty()) {
        return out;
    }

    int channels = 0;
    switch (colorType) {
    case 0:
        channels = 1;
        break;
    case 2:
        channels = 3;
        break;
    case 3:
        channels = 1;
        break;
    case 4:
        channels = 2;
        break;
    case 6:
        channels = 4;
        break;
    default:
        return out;
    }
    if (bitDepth != 1 && bitDepth != 2 && bitDepth != 4 && bitDepth != 8 && bitDepth != 16) {
        return out;
    }

    std::vector<uint8_t> raw;
    if (!inflateZlibInternal(idat, raw)) {
        return out;
    }

    const size_t bitsPerPixel = static_cast<size_t>(channels) * bitDepth;
    const size_t strideBytes = (static_cast<size_t>(width) * bitsPerPixel + 7u) / 8u;
    const size_t bpp = std::max<size_t>(1u, bitsPerPixel / 8u);
    if (raw.size() < static_cast<size_t>(height) * (1u + strideBytes)) {
        return out;
    }

    std::vector<uint8_t> prevRow(strideBytes, 0u);
    std::vector<uint8_t> currRow(strideBytes, 0u);
    out.width = static_cast<int>(width);
    out.height = static_cast<int>(height);
    out.pixelsRgba8.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);

    for (uint32_t y = 0; y < height; y++) {
        const size_t rowOffset = static_cast<size_t>(y) * (1u + strideBytes);
        const uint8_t filterType = raw[rowOffset];
        const uint8_t* srcRow = raw.data() + rowOffset + 1u;
        for (size_t x = 0; x < strideBytes; x++) {
            const uint8_t a = x >= bpp ? currRow[x - bpp] : 0u;
            const uint8_t b = prevRow[x];
            const uint8_t c = x >= bpp ? prevRow[x - bpp] : 0u;
            uint8_t val = srcRow[x];
            if (filterType == 1u) {
                val = static_cast<uint8_t>(val + a);
            } else if (filterType == 2u) {
                val = static_cast<uint8_t>(val + b);
            } else if (filterType == 3u) {
                val = static_cast<uint8_t>(val + ((static_cast<uint16_t>(a) + b) >> 1u));
            } else if (filterType == 4u) {
                val = static_cast<uint8_t>(val + paethPredictor(a, b, c));
            } else if (filterType != 0u) {
                out.pixelsRgba8.clear();
                return out;
            }
            currRow[x] = val;
        }

        uint8_t* dst = out.pixelsRgba8.data() + static_cast<size_t>(y) * width * 4u;
        for (uint32_t x = 0; x < width; x++) {
            auto readSample = [&](size_t ch) -> uint8_t {
                if (bitDepth == 16u) {
                    return currRow[(static_cast<size_t>(x) * channels + ch) * 2u];
                }
                if (bitDepth == 8u) {
                    return currRow[static_cast<size_t>(x) * channels + ch];
                }
                const size_t bitIndex = (static_cast<size_t>(x) * channels + ch) * bitDepth;
                const uint8_t byteVal = currRow[bitIndex >> 3u];
                const size_t shift = 8u - bitDepth - (bitIndex & 7u);
                const uint8_t mask = static_cast<uint8_t>((1u << bitDepth) - 1u);
                const uint8_t sample = (byteVal >> shift) & mask;
                if (colorType == 3u) {
                    return sample;
                }
                return static_cast<uint8_t>((sample * 255u) / mask);
            };

            uint8_t r = 0;
            uint8_t g = 0;
            uint8_t b = 0;
            uint8_t a = 255u;
            if (colorType == 0u) {
                r = g = b = readSample(0);
            } else if (colorType == 2u) {
                r = readSample(0);
                g = readSample(1);
                b = readSample(2);
            } else if (colorType == 3u) {
                const size_t palIdx = readSample(0);
                if (palIdx * 3u + 2u < plte.size()) {
                    r = plte[palIdx * 3u];
                    g = plte[palIdx * 3u + 1u];
                    b = plte[palIdx * 3u + 2u];
                }
                if (palIdx < trns.size()) {
                    a = trns[palIdx];
                }
            } else if (colorType == 4u) {
                r = g = b = readSample(0);
                a = readSample(1);
            } else if (colorType == 6u) {
                r = readSample(0);
                g = readSample(1);
                b = readSample(2);
                a = readSample(3);
            }
            dst[x * 4u + 0u] = r;
            dst[x * 4u + 1u] = g;
            dst[x * 4u + 2u] = b;
            dst[x * 4u + 3u] = a;
        }
        prevRow.swap(currRow);
    }
    return out;
}

DecodedImage decodeBmp(std::span<const uint8_t> bytes) {
    DecodedImage out;
    if (bytes.size() < 54 || bytes[0] != 'B' || bytes[1] != 'M') {
        return out;
    }
    const uint32_t dataOffset = static_cast<uint32_t>(readLeS32(bytes, 10));
    const uint32_t infoSize = static_cast<uint32_t>(readLeS32(bytes, 14));
    if (infoSize < 40u || 14u + infoSize > bytes.size()) {
        return out;
    }
    const int32_t w = readLeS32(bytes, 18);
    const int32_t rawH = readLeS32(bytes, 22);
    const uint16_t bpp = readLe16(bytes, 28);
    const uint32_t compression = static_cast<uint32_t>(readLeS32(bytes, 30));
    const int32_t h = rawH < 0 ? -rawH : rawH;
    const bool topDown = rawH < 0;
    if (w <= 0 || h <= 0 ||
        static_cast<uint32_t>(w) > kMaxImageDimension ||
        static_cast<uint32_t>(h) > kMaxImageDimension ||
        (compression != 0u && compression != 3u) ||
        (bpp != 24u && bpp != 32u && bpp != 8u)) {
        return out;
    }

    const size_t rowStride = ((static_cast<size_t>(w) * bpp + 31u) / 32u) * 4u;
    if (dataOffset + rowStride * static_cast<size_t>(h) > bytes.size()) {
        return out;
    }

    out.width = w;
    out.height = h;
    out.pixelsRgba8.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    for (int32_t y = 0; y < h; y++) {
        const int32_t srcRowIdx = topDown ? y : (h - 1 - y);
        const uint8_t* src = bytes.data() + dataOffset + static_cast<size_t>(srcRowIdx) * rowStride;
        uint8_t* dst = out.pixelsRgba8.data() + static_cast<size_t>(y) * w * 4u;
        for (int32_t x = 0; x < w; x++) {
            if (bpp == 8u) {
                const uint8_t g = src[x];
                dst[x * 4 + 0] = g;
                dst[x * 4 + 1] = g;
                dst[x * 4 + 2] = g;
                dst[x * 4 + 3] = 255u;
            } else if (bpp == 24u) {
                dst[x * 4 + 0] = src[x * 3 + 2];
                dst[x * 4 + 1] = src[x * 3 + 1];
                dst[x * 4 + 2] = src[x * 3 + 0];
                dst[x * 4 + 3] = 255u;
            } else {
                dst[x * 4 + 0] = src[x * 4 + 2];
                dst[x * 4 + 1] = src[x * 4 + 1];
                dst[x * 4 + 2] = src[x * 4 + 0];
                dst[x * 4 + 3] = src[x * 4 + 3];
            }
        }
    }
    return out;
}

DecodedImage decodeTga(std::span<const uint8_t> bytes) {
    DecodedImage out;
    if (bytes.size() < 18) {
        return out;
    }
    const uint8_t idLen = bytes[0];
    const uint8_t colorMapType = bytes[1];
    const uint8_t imageType = bytes[2];
    const uint16_t w = readLe16(bytes, 12);
    const uint16_t h = readLe16(bytes, 14);
    const uint8_t bpp = bytes[16];
    const uint8_t desc = bytes[17];
    const bool rle = (imageType == 10u || imageType == 11u);
    if (colorMapType != 0u ||
        (imageType != 2u && imageType != 3u && imageType != 10u && imageType != 11u) ||
        w == 0 || h == 0 || w > kMaxImageDimension || h > kMaxImageDimension ||
        (bpp != 8u && bpp != 24u && bpp != 32u)) {
        return out;
    }

    size_t pos = 18u + idLen;
    if (pos >= bytes.size()) {
        return out;
    }

    const size_t pixelCount = static_cast<size_t>(w) * static_cast<size_t>(h);
    const size_t bytesPerPix = bpp / 8u;
    out.width = w;
    out.height = h;
    out.pixelsRgba8.resize(pixelCount * 4u);

    auto writePix = [&](size_t pixIdx, const uint8_t* src) {
        const size_t row = pixIdx / w;
        const size_t col = pixIdx % w;
        const bool topDown = (desc & 0x20u) != 0u;
        const size_t dstRow = topDown ? row : (static_cast<size_t>(h) - 1u - row);
        uint8_t* dst = out.pixelsRgba8.data() + (dstRow * w + col) * 4u;
        if (bytesPerPix == 1u) {
            dst[0] = src[0];
            dst[1] = src[0];
            dst[2] = src[0];
            dst[3] = 255u;
        } else {
            dst[0] = src[2];
            dst[1] = src[1];
            dst[2] = src[0];
            dst[3] = bytesPerPix == 4u ? src[3] : 255u;
        }
    };

    if (!rle) {
        if (pos + pixelCount * bytesPerPix > bytes.size()) {
            out.pixelsRgba8.clear();
            return out;
        }
        for (size_t i = 0; i < pixelCount; i++) {
            writePix(i, bytes.data() + pos + i * bytesPerPix);
        }
    } else {
        size_t i = 0;
        while (i < pixelCount && pos < bytes.size()) {
            const uint8_t pkt = bytes[pos++];
            const size_t runLen = static_cast<size_t>(pkt & 0x7Fu) + 1u;
            if ((pkt & 0x80u) != 0u) {
                if (pos + bytesPerPix > bytes.size()) {
                    out.pixelsRgba8.clear();
                    return out;
                }
                for (size_t r = 0; r < runLen && i < pixelCount; r++) {
                    writePix(i++, bytes.data() + pos);
                }
                pos += bytesPerPix;
            } else {
                if (pos + runLen * bytesPerPix > bytes.size()) {
                    out.pixelsRgba8.clear();
                    return out;
                }
                for (size_t r = 0; r < runLen && i < pixelCount; r++) {
                    writePix(i++, bytes.data() + pos);
                    pos += bytesPerPix;
                }
            }
        }
        if (i != pixelCount) {
            out.pixelsRgba8.clear();
            return out;
        }
    }
    return out;
}

struct JpegHuffmanTable {
    std::array<uint8_t, 17> counts{};
    std::array<int, 17> minCode{};
    std::array<int, 17> maxCode{};
    std::array<int, 17> valPtr{};
    std::vector<uint8_t> values;
    bool valid = false;

    void build() {
        int code = 0;
        int ptr = 0;
        for (int len = 1; len <= 16; len++) {
            if (counts[len] > 0) {
                valPtr[len] = ptr;
                minCode[len] = code;
                ptr += counts[len];
                code += counts[len];
                maxCode[len] = code - 1;
            } else {
                maxCode[len] = -1;
                valPtr[len] = 0;
            }
            code <<= 1;
        }
        valid = true;
    }
};

struct JpegScanReader {
    std::span<const uint8_t> data;
    size_t pos = 0;
    uint32_t bitBuf = 0;
    int bitCount = 0;
    bool hitEof = false;

    int nextByte() {
        if (pos >= data.size()) {
            hitEof = true;
            return 0;
        }
        uint8_t b = data[pos++];
        if (b == 0xFFu) {
            while (pos < data.size() && data[pos] == 0xFFu) {
                pos += 1;
            }
            if (pos >= data.size()) {
                hitEof = true;
                return 0;
            }
            const uint8_t marker = data[pos++];
            if (marker == 0x00u) {
                return 0xFF;
            }
            pos -= 2;
            hitEof = true;
            return 0;
        }
        return b;
    }

    bool ensure(int n) {
        while (bitCount < n) {
            if (hitEof) {
                bitBuf = (bitBuf << 8u);
                bitCount += 8;
            } else {
                const int b = nextByte();
                bitBuf = (bitBuf << 8u) | static_cast<uint32_t>(b & 0xFF);
                bitCount += 8;
            }
        }
        return true;
    }

    int readBits(int n) {
        if (n == 0) {
            return 0;
        }
        ensure(n);
        bitCount -= n;
        const uint32_t v = (bitBuf >> bitCount) & ((1u << n) - 1u);
        return static_cast<int>(v);
    }

    int receiveExtend(int len) {
        if (len == 0) {
            return 0;
        }
        const int v = readBits(len);
        const int half = 1 << (len - 1);
        if (v < half) {
            return v - ((1 << len) - 1);
        }
        return v;
    }

    int decodeHuff(const JpegHuffmanTable& table) {
        if (!table.valid) {
            return -1;
        }
        int code = 0;
        for (int len = 1; len <= 16; len++) {
            code = (code << 1) | readBits(1);
            if (code <= table.maxCode[len]) {
                const size_t idx = static_cast<size_t>(table.valPtr[len] + (code - table.minCode[len]));
                if (idx >= table.values.size()) {
                    return -1;
                }
                return table.values[idx];
            }
        }
        return -1;
    }

    void resetForRestart() {
        bitBuf = 0;
        bitCount = 0;
        hitEof = false;
        if (pos + 1 < data.size() && data[pos] == 0xFFu &&
            data[pos + 1] >= 0xD0u && data[pos + 1] <= 0xD7u) {
            pos += 2;
        }
    }
};

void idctBlock8x8(const std::array<int, 64>& block, const std::array<uint16_t, 64>& qt, std::array<uint8_t, 64>& out) {
    static constexpr float kPiOver16 = 3.14159265358979323846f / 16.0f;
    static constexpr float kInvSqrt2 = 0.7071067811865475f;
    std::array<float, 64> tmp{};

    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            float sum = 0.0f;
            for (int u = 0; u < 8; u++) {
                const float cu = (u == 0) ? kInvSqrt2 : 1.0f;
                const float deq = static_cast<float>(block[static_cast<size_t>(y * 8 + u)] *
                    qt[static_cast<size_t>(y * 8 + u)]);
                sum += cu * deq * std::cos(static_cast<float>((2 * x + 1) * u) * kPiOver16);
            }
            tmp[static_cast<size_t>(y * 8 + x)] = sum * 0.5f;
        }
    }

    for (int x = 0; x < 8; x++) {
        for (int y = 0; y < 8; y++) {
            float sum = 0.0f;
            for (int v = 0; v < 8; v++) {
                const float cv = (v == 0) ? kInvSqrt2 : 1.0f;
                sum += cv * tmp[static_cast<size_t>(v * 8 + x)] *
                    std::cos(static_cast<float>((2 * y + 1) * v) * kPiOver16);
            }
            const int sample = static_cast<int>(std::lround(sum * 0.5f)) + 128;
            out[static_cast<size_t>(y * 8 + x)] = clampByte(sample);
        }
    }
}

DecodedImage decodeJpeg(std::span<const uint8_t> bytes) {
    DecodedImage out;
    if (bytes.size() < 4 || bytes[0] != 0xFFu || bytes[1] != 0xD8u) {
        return out;
    }

    static constexpr std::array<uint8_t, 64> kZigZag = {
        0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
        12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
        35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
        58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63
    };

    std::array<std::array<uint16_t, 64>, 4> qTables{};
    std::array<JpegHuffmanTable, 4> dcTables;
    std::array<JpegHuffmanTable, 4> acTables;

    struct CompInfo {
        uint8_t id = 0;
        uint8_t hSamp = 1;
        uint8_t vSamp = 1;
        uint8_t qtIdx = 0;
        uint8_t dcIdx = 0;
        uint8_t acIdx = 0;
        int dcPred = 0;
    };

    int width = 0;
    int height = 0;
    int numComp = 0;
    std::array<CompInfo, 4> comps{};
    int maxH = 1;
    int maxV = 1;
    int restartInterval = 0;

    size_t pos = 2;
    size_t scanStart = 0;
    while (pos + 1 < bytes.size()) {
        if (bytes[pos] != 0xFFu) {
            pos += 1;
            continue;
        }
        while (pos < bytes.size() && bytes[pos] == 0xFFu) {
            pos += 1;
        }
        if (pos >= bytes.size()) {
            break;
        }
        const uint8_t marker = bytes[pos++];
        if (marker == 0xD8u || marker == 0xD9u) {
            break;
        }
        if (marker == 0x00u || (marker >= 0xD0u && marker <= 0xD7u)) {
            continue;
        }
        if (pos + 2 > bytes.size()) {
            return out;
        }
        const uint16_t segLen = readBe16(bytes, pos);
        if (segLen < 2 || pos + segLen > bytes.size()) {
            return out;
        }
        const std::span<const uint8_t> seg = bytes.subspan(pos + 2, segLen - 2);
        pos += segLen;

        if (marker == 0xDBu) {
            size_t q = 0;
            while (q < seg.size()) {
                const uint8_t hdr = seg[q++];
                const uint8_t prec = hdr >> 4u;
                const uint8_t idx = hdr & 0x0Fu;
                if (idx >= 4u) {
                    return out;
                }
                const size_t entryBytes = prec != 0 ? 128u : 64u;
                if (q + entryBytes > seg.size()) {
                    return out;
                }
                for (size_t k = 0; k < 64u; k++) {
                    qTables[idx][kZigZag[k]] = prec != 0
                        ? readBe16(seg, q + k * 2u)
                        : static_cast<uint16_t>(seg[q + k]);
                }
                q += entryBytes;
            }
        } else if (marker == 0xC4u) {
            size_t h = 0;
            while (h + 17 <= seg.size()) {
                const uint8_t hdr = seg[h++];
                const uint8_t cls = hdr >> 4u;
                const uint8_t idx = hdr & 0x0Fu;
                if (idx >= 4u) {
                    return out;
                }
                JpegHuffmanTable& tbl = cls == 0u ? dcTables[idx] : acTables[idx];
                int totalSyms = 0;
                for (int len = 1; len <= 16; len++) {
                    tbl.counts[len] = seg[h++];
                    totalSyms += tbl.counts[len];
                }
                if (h + static_cast<size_t>(totalSyms) > seg.size()) {
                    return out;
                }
                tbl.values.assign(
                    seg.begin() + static_cast<ptrdiff_t>(h),
                    seg.begin() + static_cast<ptrdiff_t>(h + totalSyms));
                h += static_cast<size_t>(totalSyms);
                tbl.build();
            }
        } else if (marker == 0xDDu && seg.size() >= 2) {
            restartInterval = readBe16(seg, 0);
        } else if (marker == 0xC0u || marker == 0xC1u) {
            if (seg.size() < 6 || seg[0] != 8u) {
                return out;
            }
            height = readBe16(seg, 1);
            width = readBe16(seg, 3);
            numComp = seg[5];
            if ((numComp != 1 && numComp != 3) || seg.size() < 6u + static_cast<size_t>(numComp) * 3u) {
                return out;
            }
            maxH = 1;
            maxV = 1;
            for (int c = 0; c < numComp; c++) {
                comps[c].id = seg[6 + c * 3];
                comps[c].hSamp = seg[7 + c * 3] >> 4u;
                comps[c].vSamp = seg[7 + c * 3] & 0x0Fu;
                comps[c].qtIdx = seg[8 + c * 3];
                if (comps[c].hSamp == 0 || comps[c].vSamp == 0 || comps[c].qtIdx >= 4u) {
                    return out;
                }
                maxH = std::max<int>(maxH, comps[c].hSamp);
                maxV = std::max<int>(maxV, comps[c].vSamp);
            }
        } else if (marker == 0xDAu) {
            if (seg.empty() || width <= 0 || height <= 0) {
                return out;
            }
            const uint8_t scanCompCount = seg[0];
            if (scanCompCount != numComp || seg.size() < 1u + scanCompCount * 2u) {
                return out;
            }
            for (int sc = 0; sc < scanCompCount; sc++) {
                const uint8_t cid = seg[1 + sc * 2];
                const uint8_t tbl = seg[2 + sc * 2];
                const int dcIdx = static_cast<int>(tbl >> 4u);
                const int acIdx = static_cast<int>(tbl & 0x0Fu);
                if (dcIdx >= 4 || acIdx >= 4) {
                    return out;
                }
                for (int c = 0; c < numComp; c++) {
                    if (comps[c].id == cid) {
                        comps[c].dcIdx = static_cast<uint8_t>(dcIdx);
                        comps[c].acIdx = static_cast<uint8_t>(acIdx);
                    }
                }
            }
            scanStart = pos;
            break;
        }
    }

    if (scanStart == 0 || width <= 0 || height <= 0 ||
        static_cast<uint32_t>(width) > kMaxImageDimension ||
        static_cast<uint32_t>(height) > kMaxImageDimension) {
        return out;
    }

    const int mcuW = maxH * 8;
    const int mcuH = maxV * 8;
    const int mcuCols = (width + mcuW - 1) / mcuW;
    const int mcuRows = (height + mcuH - 1) / mcuH;

    out.width = width;
    out.height = height;
    out.pixelsRgba8.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u, 255u);

    JpegScanReader reader{bytes.subspan(scanStart)};
    std::array<std::array<std::array<uint8_t, 64>, 4>, 3> mcuBlocks{};
    int mcuCount = 0;

    for (int my = 0; my < mcuRows; my++) {
        for (int mx = 0; mx < mcuCols; mx++) {
            if (restartInterval > 0 && mcuCount > 0 && (mcuCount % restartInterval) == 0) {
                reader.resetForRestart();
                for (int c = 0; c < numComp; c++) {
                    comps[c].dcPred = 0;
                }
            }
            mcuCount += 1;

            for (int c = 0; c < numComp; c++) {
                const int blocks = comps[c].hSamp * comps[c].vSamp;
                if (blocks > 4 ||
                    comps[c].dcIdx < 0 || comps[c].dcIdx >= 4 ||
                    comps[c].acIdx < 0 || comps[c].acIdx >= 4) {
                    out.pixelsRgba8.clear();
                    return out;
                }
                for (int b = 0; b < blocks; b++) {
                    std::array<int, 64> coef{};
                    const int dcSym = reader.decodeHuff(dcTables[comps[c].dcIdx]);
                    if (dcSym < 0 || dcSym > 15) {
                        out.pixelsRgba8.clear();
                        return out;
                    }
                    comps[c].dcPred += reader.receiveExtend(dcSym);
                    coef[0] = comps[c].dcPred;

                    int k = 1;
                    while (k < 64) {
                        const int rs = reader.decodeHuff(acTables[comps[c].acIdx]);
                        if (rs < 0) {
                            out.pixelsRgba8.clear();
                            return out;
                        }
                        if (rs == 0) {
                            break;
                        }
                        const int run = rs >> 4;
                        const int sz = rs & 0x0F;
                        if (rs == 0xF0) {
                            k += 16;
                            continue;
                        }
                        k += run;
                        if (k >= 64) {
                            break;
                        }
                        coef[kZigZag[static_cast<size_t>(k)]] = reader.receiveExtend(sz);
                        k += 1;
                    }
                    idctBlock8x8(coef, qTables[comps[c].qtIdx], mcuBlocks[c][b]);
                }
            }

            for (int py = 0; py < mcuH; py++) {
                const int dstY = my * mcuH + py;
                if (dstY >= height) {
                    continue;
                }
                for (int px = 0; px < mcuW; px++) {
                    const int dstX = mx * mcuW + px;
                    if (dstX >= width) {
                        continue;
                    }
                    auto sampleComp = [&](int c) -> uint8_t {
                        const int cx = (px * comps[c].hSamp) / maxH;
                        const int cy = (py * comps[c].vSamp) / maxV;
                        const int bIdx = (cy / 8) * comps[c].hSamp + (cx / 8);
                        return mcuBlocks[c][bIdx][static_cast<size_t>((cy % 8) * 8 + (cx % 8))];
                    };
                    uint8_t* dst = out.pixelsRgba8.data() +
                        (static_cast<size_t>(dstY) * width + dstX) * 4u;
                    if (numComp == 1) {
                        const uint8_t g = sampleComp(0);
                        dst[0] = g;
                        dst[1] = g;
                        dst[2] = g;
                    } else {
                        const float yVal = static_cast<float>(sampleComp(0));
                        const float cb = static_cast<float>(sampleComp(1)) - 128.0f;
                        const float cr = static_cast<float>(sampleComp(2)) - 128.0f;
                        dst[0] = clampByte(static_cast<int>(std::lround(yVal + 1.402f * cr)));
                        dst[1] = clampByte(static_cast<int>(std::lround(
                            yVal - 0.344136f * cb - 0.714136f * cr)));
                        dst[2] = clampByte(static_cast<int>(std::lround(yVal + 1.772f * cb)));
                    }
                    dst[3] = 255u;
                }
            }
        }
    }
    return out;
}
bool readGifSubBlocks(std::span<const uint8_t> bytes, size_t& pos, std::vector<uint8_t>& outData) {
    outData.clear();
    while (pos < bytes.size()) {
        const uint8_t blockSize = bytes[pos++];
        if (blockSize == 0u) {
            return true;
        }
        if (pos + blockSize > bytes.size()) {
            return false;
        }
        outData.insert(
            outData.end(),
            bytes.begin() + static_cast<std::ptrdiff_t>(pos),
            bytes.begin() + static_cast<std::ptrdiff_t>(pos + blockSize));
        pos += blockSize;
    }
    return false;
}

bool decodeGifLzw(
    std::span<const uint8_t> lzwData,
    uint8_t minCodeSize,
    size_t expectedPixels,
    std::vector<uint8_t>& outIndices) {
    if (minCodeSize < 2u || minCodeSize > 8u) {
        return false;
    }
    const uint32_t clearCode = 1u << minCodeSize;
    const uint32_t eoiCode = clearCode + 1u;
    uint32_t codeSize = static_cast<uint32_t>(minCodeSize) + 1u;
    uint32_t nextCode = eoiCode + 1u;

    std::array<uint16_t, 4096> prefix{};
    std::array<uint8_t, 4096> suffix{};
    std::vector<uint8_t> stack;
    stack.reserve(4096);
    outIndices.clear();
    outIndices.reserve(expectedPixels);

    uint64_t bitBuf = 0;
    int bitCount = 0;
    size_t bytePos = 0;
    auto readCode = [&](uint32_t& outCode) -> bool {
        while (bitCount < static_cast<int>(codeSize) && bytePos < lzwData.size()) {
            bitBuf |= static_cast<uint64_t>(lzwData[bytePos++]) << bitCount;
            bitCount += 8;
        }
        if (bitCount < static_cast<int>(codeSize)) {
            return false;
        }
        const uint32_t mask = (1u << codeSize) - 1u;
        outCode = static_cast<uint32_t>(bitBuf & mask);
        bitBuf >>= codeSize;
        bitCount -= static_cast<int>(codeSize);
        return true;
    };

    uint32_t prevCode = 0xFFFFFFFFu;
    uint8_t firstByte = 0u;
    uint32_t code = 0u;
    while (readCode(code)) {
        if (code == clearCode) {
            codeSize = static_cast<uint32_t>(minCodeSize) + 1u;
            nextCode = eoiCode + 1u;
            prevCode = 0xFFFFFFFFu;
            continue;
        }
        if (code == eoiCode) {
            break;
        }

        if (prevCode == 0xFFFFFFFFu) {
            if (code >= clearCode) {
                return false;
            }
            firstByte = static_cast<uint8_t>(code);
            if (outIndices.size() < expectedPixels) {
                outIndices.push_back(firstByte);
            }
            prevCode = code;
            continue;
        }

        uint32_t cur = code;
        stack.clear();
        if (cur == nextCode) {
            stack.push_back(firstByte);
            cur = prevCode;
        } else if (cur > nextCode) {
            return false;
        }
        while (cur >= clearCode) {
            if (cur >= 4096u || stack.size() >= 4096u) {
                return false;
            }
            stack.push_back(suffix[cur]);
            cur = prefix[cur];
        }
        firstByte = static_cast<uint8_t>(cur);
        stack.push_back(firstByte);
        for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
            if (outIndices.size() < expectedPixels) {
                outIndices.push_back(*it);
            }
        }
        if (nextCode < 4096u) {
            prefix[nextCode] = static_cast<uint16_t>(prevCode);
            suffix[nextCode] = firstByte;
            nextCode += 1u;
            if (nextCode == (1u << codeSize) && codeSize < 12u) {
                codeSize += 1u;
            }
        }
        prevCode = code;
    }
    return !outIndices.empty();
}

AnimatedImage decodeAnimatedGif(std::span<const uint8_t> bytes) {
    AnimatedImage anim;
    if (bytes.size() < 13u) {
        return anim;
    }
    const bool is87a = std::memcmp(bytes.data(), "GIF87a", 6) == 0;
    const bool is89a = std::memcmp(bytes.data(), "GIF89a", 6) == 0;
    if (!is87a && !is89a) {
        return anim;
    }
    const int canvasW = static_cast<int>(readLe16(bytes, 6));
    const int canvasH = static_cast<int>(readLe16(bytes, 8));
    if (canvasW <= 0 || canvasH <= 0 ||
        static_cast<uint32_t>(canvasW) > kMaxImageDimension ||
        static_cast<uint32_t>(canvasH) > kMaxImageDimension) {
        return anim;
    }
    const uint8_t gctPacked = bytes[10];
    size_t pos = 13u;
    std::vector<uint8_t> globalPalette;
    if ((gctPacked & 0x80u) != 0u) {
        const size_t entryCount = size_t{1} << ((gctPacked & 0x07u) + 1u);
        if (pos + entryCount * 3u > bytes.size()) {
            return anim;
        }
        globalPalette.assign(
            bytes.begin() + static_cast<std::ptrdiff_t>(pos),
            bytes.begin() + static_cast<std::ptrdiff_t>(pos + entryCount * 3u));
        pos += entryCount * 3u;
    }

    anim.width = canvasW;
    anim.height = canvasH;
    std::vector<uint8_t> canvas(static_cast<size_t>(canvasW) * static_cast<size_t>(canvasH) * 4u, 0u);
    std::vector<uint8_t> prevCanvas = canvas;
    std::vector<uint8_t> subData;
    std::vector<uint8_t> indices;

    bool hasTransparency = false;
    uint8_t transIndex = 0u;
    int delayMs = 100;
    uint8_t disposal = 0u;

    while (pos < bytes.size()) {
        const uint8_t introducer = bytes[pos++];
        if (introducer == 0x3Bu) {
            break;
        }
        if (introducer == 0x21u) {
            if (pos >= bytes.size()) {
                break;
            }
            const uint8_t label = bytes[pos++];
            if (label == 0xF9u) {
                if (pos + 6u > bytes.size()) {
                    break;
                }
                const uint8_t sz = bytes[pos++];
                if (sz == 4u) {
                    const uint8_t gcePacked = bytes[pos];
                    disposal = static_cast<uint8_t>((gcePacked >> 2u) & 0x07u);
                    hasTransparency = (gcePacked & 0x01u) != 0u;
                    const int centiSec = static_cast<int>(readLe16(bytes, pos + 1u));
                    delayMs = centiSec > 0 ? centiSec * 10 : 100;
                    transIndex = bytes[pos + 3u];
                }
                pos += sz;
                if (pos < bytes.size() && bytes[pos] == 0u) {
                    pos += 1u;
                }
            } else if (label == 0xFFu) {
                if (pos >= bytes.size()) {
                    break;
                }
                const uint8_t appSize = bytes[pos++];
                const bool isNetscape = appSize == 11u && pos + 11u <= bytes.size() &&
                    (std::memcmp(bytes.data() + pos, "NETSCAPE2.0", 11) == 0 ||
                        std::memcmp(bytes.data() + pos, "ANIMEXTS1.0", 11) == 0);
                pos += appSize;
                if (pos > bytes.size()) {
                    break;
                }
                if (readGifSubBlocks(bytes, pos, subData) && isNetscape && subData.size() >= 3u) {
                    anim.loopCount = static_cast<int>(readLe16(subData, 1u));
                }
            } else {
                if (!readGifSubBlocks(bytes, pos, subData)) {
                    break;
                }
            }
            continue;
        }
        if (introducer != 0x2Cu) {
            break;
        }
        if (pos + 9u > bytes.size()) {
            break;
        }
        const int left = static_cast<int>(readLe16(bytes, pos));
        const int top = static_cast<int>(readLe16(bytes, pos + 2u));
        const int frameW = static_cast<int>(readLe16(bytes, pos + 4u));
        const int frameH = static_cast<int>(readLe16(bytes, pos + 6u));
        const uint8_t imgPacked = bytes[pos + 8u];
        pos += 9u;

        std::vector<uint8_t> localPalette;
        const std::vector<uint8_t>* activePalette = &globalPalette;
        if ((imgPacked & 0x80u) != 0u) {
            const size_t entryCount = size_t{1} << ((imgPacked & 0x07u) + 1u);
            if (pos + entryCount * 3u > bytes.size()) {
                break;
            }
            localPalette.assign(
                bytes.begin() + static_cast<std::ptrdiff_t>(pos),
                bytes.begin() + static_cast<std::ptrdiff_t>(pos + entryCount * 3u));
            activePalette = &localPalette;
            pos += entryCount * 3u;
        }
        if (pos >= bytes.size()) {
            break;
        }
        const uint8_t minCodeSize = bytes[pos++];
        if (!readGifSubBlocks(bytes, pos, subData)) {
            break;
        }
        const size_t framePixels = static_cast<size_t>(frameW) * static_cast<size_t>(frameH);
        if (frameW <= 0 || frameH <= 0 || !decodeGifLzw(subData, minCodeSize, framePixels, indices)) {
            break;
        }

        if (disposal == 3u) {
            prevCanvas = canvas;
        }
        const bool interlaced = (imgPacked & 0x40u) != 0u;
        const size_t palEntries = activePalette->size() / 3u;
        auto writeRow = [&](int srcRow, int dstLocalY) {
            const int dstY = top + dstLocalY;
            if (dstY < 0 || dstY >= canvasH) {
                return;
            }
            for (int x = 0; x < frameW; x++) {
                const int dstX = left + x;
                if (dstX < 0 || dstX >= canvasW) {
                    continue;
                }
                const size_t idxPos = static_cast<size_t>(srcRow) * static_cast<size_t>(frameW) +
                    static_cast<size_t>(x);
                if (idxPos >= indices.size()) {
                    continue;
                }
                const uint8_t colorIdx = indices[idxPos];
                if (hasTransparency && colorIdx == transIndex) {
                    continue;
                }
                if (colorIdx >= palEntries) {
                    continue;
                }
                const size_t outOff = (static_cast<size_t>(dstY) * static_cast<size_t>(canvasW) +
                    static_cast<size_t>(dstX)) * 4u;
                canvas[outOff] = (*activePalette)[static_cast<size_t>(colorIdx) * 3u];
                canvas[outOff + 1u] = (*activePalette)[static_cast<size_t>(colorIdx) * 3u + 1u];
                canvas[outOff + 2u] = (*activePalette)[static_cast<size_t>(colorIdx) * 3u + 2u];
                canvas[outOff + 3u] = 255u;
            }
        };

        if (interlaced) {
            constexpr std::array<int, 4> kPassStart = {0, 4, 2, 1};
            constexpr std::array<int, 4> kPassStep = {8, 8, 4, 2};
            int srcRow = 0;
            for (int p = 0; p < 4; p++) {
                for (int y = kPassStart[p]; y < frameH && srcRow < frameH; y += kPassStep[p]) {
                    writeRow(srcRow++, y);
                }
            }
        } else {
            for (int y = 0; y < frameH; y++) {
                writeRow(y, y);
            }
        }

        AnimatedImageFrame frame;
        frame.image.width = canvasW;
        frame.image.height = canvasH;
        frame.image.pixelsRgba8 = canvas;
        frame.delayMs = delayMs;
        anim.frames.push_back(std::move(frame));

        if (disposal == 2u) {
            for (int y = 0; y < frameH; y++) {
                const int dstY = top + y;
                if (dstY < 0 || dstY >= canvasH) {
                    continue;
                }
                for (int x = 0; x < frameW; x++) {
                    const int dstX = left + x;
                    if (dstX < 0 || dstX >= canvasW) {
                        continue;
                    }
                    const size_t outOff = (static_cast<size_t>(dstY) * static_cast<size_t>(canvasW) +
                        static_cast<size_t>(dstX)) * 4u;
                    canvas[outOff] = 0u;
                    canvas[outOff + 1u] = 0u;
                    canvas[outOff + 2u] = 0u;
                    canvas[outOff + 3u] = 0u;
                }
            }
        } else if (disposal == 3u) {
            canvas = prevCanvas;
        }
        hasTransparency = false;
        transIndex = 0u;
        delayMs = 100;
        disposal = 0u;
    }
    return anim;
}

struct Vp8lBitReader {
    std::span<const uint8_t> data;
    size_t bytePos = 0;
    uint64_t buf = 0;
    int bits = 0;

    void fill() {
        while (bits <= 56 && bytePos < data.size()) {
            buf |= static_cast<uint64_t>(data[bytePos++]) << bits;
            bits += 8;
        }
    }

    uint32_t readBits(int count) {
        fill();
        if (count <= 0) {
            return 0u;
        }
        if (bits < count) {
            return 0u;
        }
        const uint32_t val = static_cast<uint32_t>(buf & ((uint64_t{1} << count) - 1u));
        buf >>= count;
        bits -= count;
        return val;
    }

    bool ok() const {
        return bytePos <= data.size();
    }
};

struct Vp8lHuffman {
    static constexpr int kMaxBits = 15;
    std::vector<int32_t> table;
    int maxBits = 0;
    uint32_t singleSym = 0;
    bool isSingle = false;

    bool build(std::span<const int> codeLengths) {
        std::array<int, kMaxBits + 1> count{};
        int nonZero = 0;
        int lastSym = 0;
        maxBits = 0;
        for (size_t i = 0; i < codeLengths.size(); i++) {
            const int len = codeLengths[i];
            if (len < 0 || len > kMaxBits) {
                return false;
            }
            if (len > 0) {
                count[len] += 1;
                nonZero += 1;
                lastSym = static_cast<int>(i);
                maxBits = std::max(maxBits, len);
            }
        }
        if (nonZero == 0) {
            return false;
        }
        if (nonZero == 1) {
            isSingle = true;
            singleSym = static_cast<uint32_t>(lastSym);
            maxBits = 0;
            return true;
        }
        isSingle = false;
        std::array<int, kMaxBits + 1> nextCode{};
        int code = 0;
        for (int b = 1; b <= kMaxBits; b++) {
            code = (code + count[b - 1]) << 1;
            nextCode[b] = code;
        }
        const size_t tableSize = size_t{1} << maxBits;
        table.assign(tableSize, -1);
        for (size_t sym = 0; sym < codeLengths.size(); sym++) {
            const int len = codeLengths[sym];
            if (len == 0) {
                continue;
            }
            const int rawCode = nextCode[len]++;
            int rev = 0;
            for (int b = 0; b < len; b++) {
                rev = (rev << 1) | ((rawCode >> (len - 1 - b)) & 1);
            }
            const int step = 1 << len;
            for (size_t idx = static_cast<size_t>(rev); idx < tableSize; idx += static_cast<size_t>(step)) {
                table[idx] = static_cast<int32_t>((sym << 8u) | static_cast<uint32_t>(len));
            }
        }
        return true;
    }

    bool readSymbol(Vp8lBitReader& br, uint32_t& outSym) const {
        if (isSingle) {
            outSym = singleSym;
            return true;
        }
        br.fill();
        const uint32_t mask = (1u << maxBits) - 1u;
        const uint32_t key = static_cast<uint32_t>(br.buf & mask);
        const int32_t entry = table[key];
        if (entry < 0) {
            return false;
        }
        const int len = entry & 0xFF;
        if (br.bits < len) {
            return false;
        }
        br.buf >>= len;
        br.bits -= len;
        outSym = static_cast<uint32_t>(entry >> 8);
        return true;
    }
};

struct Vp8lTransform {
    int type = 0;
    int bits = 0;
    int xSize = 0;
    int ySize = 0;
    std::vector<uint32_t> data;
};

int vp8lSubSampleSize(int size, int bits) {
    return (size + (1 << bits) - 1) >> bits;
}

uint32_t vp8lAddPixels(uint32_t a, uint32_t b) {
    const uint32_t ca = ((a >> 24u) + (b >> 24u)) & 0xFFu;
    const uint32_t cr = (((a >> 16u) & 0xFFu) + ((b >> 16u) & 0xFFu)) & 0xFFu;
    const uint32_t cg = (((a >> 8u) & 0xFFu) + ((b >> 8u) & 0xFFu)) & 0xFFu;
    const uint32_t cb = ((a & 0xFFu) + (b & 0xFFu)) & 0xFFu;
    return (ca << 24u) | (cr << 16u) | (cg << 8u) | cb;
}

uint32_t vp8lAverage2(uint32_t a, uint32_t b) {
    return (((a ^ b) & 0xFEFEFEFEu) >> 1u) + (a & b);
}

int vp8lClamp255(int v) {
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

uint32_t vp8lClampedAddSubFull(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) {
        const int va = static_cast<int>((a >> s) & 0xFFu);
        const int vb = static_cast<int>((b >> s) & 0xFFu);
        const int vc = static_cast<int>((c >> s) & 0xFFu);
        out |= static_cast<uint32_t>(vp8lClamp255(va + vb - vc)) << s;
    }
    return out;
}

uint32_t vp8lClampedAddSubHalf(uint32_t a, uint32_t b) {
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) {
        const int va = static_cast<int>((a >> s) & 0xFFu);
        const int vb = static_cast<int>((b >> s) & 0xFFu);
        out |= static_cast<uint32_t>(vp8lClamp255(va + (va - vb) / 2)) << s;
    }
    return out;
}

uint32_t vp8lSelectPredictor(uint32_t a, uint32_t b, uint32_t c) {
    int pa = 0;
    int pb = 0;
    for (int s = 0; s < 32; s += 8) {
        const int va = static_cast<int>((a >> s) & 0xFFu);
        const int vb = static_cast<int>((b >> s) & 0xFFu);
        const int vc = static_cast<int>((c >> s) & 0xFFu);
        const int pred = va + vb - vc;
        pa += std::abs(pred - va);
        pb += std::abs(pred - vb);
    }
    return pa <= pb ? a : b;
}

uint32_t vp8lPredict(int mode, uint32_t left, uint32_t top, uint32_t topRight, uint32_t topLeft) {
    switch (mode) {
    case 0:
        return 0xFF000000u;
    case 1:
        return left;
    case 2:
        return top;
    case 3:
        return topRight;
    case 4:
        return topLeft;
    case 5:
        return vp8lAverage2(vp8lAverage2(left, topRight), top);
    case 6:
        return vp8lAverage2(left, topLeft);
    case 7:
        return vp8lAverage2(left, top);
    case 8:
        return vp8lAverage2(topLeft, top);
    case 9:
        return vp8lAverage2(top, topRight);
    case 10:
        return vp8lAverage2(vp8lAverage2(left, topLeft), vp8lAverage2(top, topRight));
    case 11:
        return vp8lSelectPredictor(left, top, topLeft);
    case 12:
        return vp8lClampedAddSubFull(left, top, topLeft);
    case 13:
        return vp8lClampedAddSubHalf(vp8lAverage2(left, top), topLeft);
    default:
        return left;
    }
}

bool vp8lReadHuffmanCode(Vp8lBitReader& br, int alphabetSize, Vp8lHuffman& outTree) {
    const uint32_t simple = br.readBits(1);
    std::vector<int> lengths(static_cast<size_t>(alphabetSize), 0);
    if (simple == 1u) {
        const uint32_t numSymbols = br.readBits(1) + 1u;
        const uint32_t isFirst8 = br.readBits(1);
        const uint32_t sym0 = br.readBits(isFirst8 ? 8 : 1);
        if (sym0 >= static_cast<uint32_t>(alphabetSize)) {
            return false;
        }
        lengths[sym0] = 1;
        if (numSymbols == 2u) {
            const uint32_t sym1 = br.readBits(8);
            if (sym1 >= static_cast<uint32_t>(alphabetSize)) {
                return false;
            }
            lengths[sym1] = 1;
        }
        return outTree.build(lengths);
    }

    constexpr std::array<int, 19> kCodeLenOrder = {
        17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
    };
    const int numCodeLenCodes = static_cast<int>(br.readBits(4)) + 4;
    std::array<int, 19> codeLenCodeLengths{};
    for (int i = 0; i < numCodeLenCodes; i++) {
        codeLenCodeLengths[kCodeLenOrder[i]] = static_cast<int>(br.readBits(3));
    }
    Vp8lHuffman codeLenTree;
    if (!codeLenTree.build(codeLenCodeLengths)) {
        return false;
    }
    int maxSymbol = alphabetSize;
    if (br.readBits(1) == 1u) {
        const int lengthNBits = 2 + 2 * static_cast<int>(br.readBits(3));
        maxSymbol = 2 + static_cast<int>(br.readBits(lengthNBits));
        if (maxSymbol > alphabetSize) {
            return false;
        }
    }
    int prevNonZero = 8;
    int sym = 0;
    while (sym < maxSymbol) {
        uint32_t code = 0;
        if (!codeLenTree.readSymbol(br, code)) {
            return false;
        }
        if (code < 16u) {
            lengths[sym++] = static_cast<int>(code);
            if (code != 0u) {
                prevNonZero = static_cast<int>(code);
            }
        } else {
            int repeat = 0;
            int fillVal = 0;
            if (code == 16u) {
                repeat = 3 + static_cast<int>(br.readBits(2));
                fillVal = prevNonZero;
            } else if (code == 17u) {
                repeat = 3 + static_cast<int>(br.readBits(3));
            } else if (code == 18u) {
                repeat = 11 + static_cast<int>(br.readBits(7));
            }
            if (sym + repeat > alphabetSize) {
                return false;
            }
            for (int r = 0; r < repeat; r++) {
                lengths[sym++] = fillVal;
            }
        }
    }
    return outTree.build(lengths);
}

int vp8lReadLengthOrDistance(Vp8lBitReader& br, uint32_t prefixCode) {
    if (prefixCode < 4u) {
        return static_cast<int>(prefixCode) + 1;
    }
    const int extraBits = static_cast<int>((prefixCode - 2u) >> 1u);
    const int offset = static_cast<int>((2u + (prefixCode & 1u)) << extraBits);
    return offset + static_cast<int>(br.readBits(extraBits)) + 1;
}

int vp8lMapDistance(int xSize, int distCode) {
    static constexpr std::array<int8_t, 120> kDistDx = {
        0, 1, 1, -1, 0, 2, 1, -1, 2, -2, 2, -2, 0, 3, 1, -1, 3, -3, 2, -2,
        1, -1, 3, -3, 0, 4, 2, -2, 4, -4, 3, -3, 1, -1, 4, -4, 2, -2, 3, -3,
        0, 5, 4, -4, 1, -1, 5, -5, 2, -2, 5, -5, 3, -3, 0, 6, 4, -4, 1, -1,
        6, -6, 5, -5, 2, -2, 6, -6, 3, -3, 0, 7, 4, -4, 5, -5, 1, -1, 7, -7,
        6, -6, 2, -2, 7, -7, 3, -3, 0, 8, 5, -5, 4, -4, 7, -7, 6, -6, 1, -1,
        8, -8, 2, -2, 8, -8, 3, -3, 7, -7, 5, -5, 6, -6, 4, -4, 8, -8, 0, 1
    };
    static constexpr std::array<int8_t, 120> kDistDy = {
        1, 0, 1, 1, 2, 0, 2, 2, 1, 1, 2, 2, 3, 0, 3, 3, 1, 1, 3, 3,
        4, 4, 2, 2, 4, 0, 4, 4, 1, 1, 3, 3, 5, 5, 2, 2, 5, 5, 4, 4,
        5, 0, 3, 3, 6, 6, 1, 1, 6, 6, 2, 2, 5, 5, 6, 0, 4, 4, 7, 7,
        1, 1, 3, 3, 7, 7, 2, 2, 6, 6, 7, 0, 5, 5, 4, 4, 8, 8, 1, 1,
        3, 3, 8, 8, 2, 2, 7, 7, 8, 0, 5, 5, 6, 6, 3, 3, 4, 4, 9, 9,
        1, 1, 9, 9, 2, 2, 8, 8, 4, 4, 6, 6, 5, 5, 7, 7, 3, 3, 9, 9
    };
    if (distCode > 120) {
        return distCode - 120;
    }
    const int idx = distCode - 1;
    const int dist = static_cast<int>(kDistDx[idx]) + static_cast<int>(kDistDy[idx]) * xSize;
    return dist < 1 ? 1 : dist;
}

bool vp8lDecodeImage(
    Vp8lBitReader& br,
    int xSize,
    int ySize,
    bool isTopLevel,
    std::vector<uint32_t>& outPixels) {
    if (xSize <= 0 || ySize <= 0) {
        return false;
    }
    const size_t totalPixels = static_cast<size_t>(xSize) * static_cast<size_t>(ySize);
    int colorCacheBits = 0;
    std::vector<uint32_t> colorCache;
    if (br.readBits(1) == 1u) {
        colorCacheBits = static_cast<int>(br.readBits(4));
        if (colorCacheBits < 1 || colorCacheBits > 11) {
            return false;
        }
        colorCache.assign(size_t{1} << colorCacheBits, 0u);
    }

    int huffBits = 0;
    int huffXSize = 1;
    std::vector<uint32_t> huffImage;
    int numHuffGroups = 1;
    if (isTopLevel && br.readBits(1) == 1u) {
        huffBits = static_cast<int>(br.readBits(3)) + 2;
        huffXSize = vp8lSubSampleSize(xSize, huffBits);
        const int huffYSize = vp8lSubSampleSize(ySize, huffBits);
        if (!vp8lDecodeImage(br, huffXSize, huffYSize, false, huffImage)) {
            return false;
        }
        int maxGroup = 0;
        for (uint32_t p : huffImage) {
            const int g = static_cast<int>((p >> 8u) & 0xFFFFu);
            maxGroup = std::max(maxGroup, g);
        }
        numHuffGroups = maxGroup + 1;
    }

    const int greenAlphabet = 256 + 24 + (colorCacheBits > 0 ? (1 << colorCacheBits) : 0);
    struct HuffGroup {
        std::array<Vp8lHuffman, 5> trees;
    };
    std::vector<HuffGroup> groups(static_cast<size_t>(numHuffGroups));
    const std::array<int, 5> alphabetSizes = {greenAlphabet, 256, 256, 256, 40};
    for (int g = 0; g < numHuffGroups; g++) {
        for (int t = 0; t < 5; t++) {
            if (!vp8lReadHuffmanCode(br, alphabetSizes[t], groups[g].trees[t])) {
                return false;
            }
        }
    }

    outPixels.assign(totalPixels, 0u);
    auto insertCache = [&](uint32_t argb) {
        if (colorCacheBits > 0) {
            const uint32_t key = (0x1e35a7bdu * argb) >> (32 - colorCacheBits);
            colorCache[key] = argb;
        }
    };

    size_t idx = 0;
    while (idx < totalPixels) {
        int groupIdx = 0;
        if (!huffImage.empty()) {
            const int px = static_cast<int>(idx % static_cast<size_t>(xSize));
            const int py = static_cast<int>(idx / static_cast<size_t>(xSize));
            const size_t hIdx = static_cast<size_t>(py >> huffBits) * static_cast<size_t>(huffXSize) +
                static_cast<size_t>(px >> huffBits);
            groupIdx = static_cast<int>((huffImage[hIdx] >> 8u) & 0xFFFFu);
        }
        const HuffGroup& grp = groups[groupIdx];
        uint32_t greenSym = 0;
        if (!grp.trees[0].readSymbol(br, greenSym)) {
            return false;
        }
        if (greenSym < 256u) {
            uint32_t r = 0;
            uint32_t b = 0;
            uint32_t a = 0;
            if (!grp.trees[1].readSymbol(br, r) ||
                !grp.trees[2].readSymbol(br, b) ||
                !grp.trees[3].readSymbol(br, a)) {
                return false;
            }
            const uint32_t argb = (a << 24u) | (r << 16u) | (greenSym << 8u) | b;
            outPixels[idx++] = argb;
            insertCache(argb);
        } else if (greenSym < 280u) {
            const int len = vp8lReadLengthOrDistance(br, greenSym - 256u);
            uint32_t distSym = 0;
            if (!grp.trees[4].readSymbol(br, distSym)) {
                return false;
            }
            const int rawDist = vp8lReadLengthOrDistance(br, distSym);
            const int dist = vp8lMapDistance(xSize, rawDist);
            if (dist <= 0 || static_cast<size_t>(dist) > idx || idx + static_cast<size_t>(len) > totalPixels) {
                return false;
            }
            for (int k = 0; k < len; k++) {
                const uint32_t argb = outPixels[idx - static_cast<size_t>(dist)];
                outPixels[idx++] = argb;
                insertCache(argb);
            }
        } else {
            const uint32_t cacheIdx = greenSym - 280u;
            if (cacheIdx >= colorCache.size()) {
                return false;
            }
            const uint32_t argb = colorCache[cacheIdx];
            outPixels[idx++] = argb;
        }
    }
    return true;
}

DecodedImage decodeWebpLossless(std::span<const uint8_t> vp8lData) {
    DecodedImage out;
    if (vp8lData.size() < 5u || vp8lData[0] != 0x2Fu) {
        return out;
    }
    const uint32_t header = readLe32(vp8lData, 1u);
    int curW = static_cast<int>(header & 0x3FFFu) + 1;
    const int origW = curW;
    const int height = static_cast<int>((header >> 14u) & 0x3FFFu) + 1;
    const int version = static_cast<int>((header >> 29u) & 0x7u);
    if (version != 0 || origW <= 0 || height <= 0 ||
        static_cast<uint32_t>(origW) > kMaxImageDimension ||
        static_cast<uint32_t>(height) > kMaxImageDimension) {
        return out;
    }

    Vp8lBitReader br{vp8lData.subspan(5u)};
    std::vector<Vp8lTransform> transforms;
    while (br.readBits(1) == 1u) {
        if (transforms.size() >= 4u) {
            return out;
        }
        Vp8lTransform tr;
        tr.type = static_cast<int>(br.readBits(2));
        if (tr.type == 0 || tr.type == 1) {
            tr.bits = static_cast<int>(br.readBits(3)) + 2;
            tr.xSize = vp8lSubSampleSize(curW, tr.bits);
            tr.ySize = vp8lSubSampleSize(height, tr.bits);
            if (!vp8lDecodeImage(br, tr.xSize, tr.ySize, false, tr.data)) {
                return out;
            }
        } else if (tr.type == 3) {
            const int numColors = static_cast<int>(br.readBits(8)) + 1;
            if (!vp8lDecodeImage(br, numColors, 1, false, tr.data)) {
                return out;
            }
            for (size_t i = 1u; i < tr.data.size(); i++) {
                tr.data[i] = vp8lAddPixels(tr.data[i], tr.data[i - 1u]);
            }
            int widthBits = 0;
            if (numColors <= 2) {
                widthBits = 3;
            } else if (numColors <= 4) {
                widthBits = 2;
            } else if (numColors <= 16) {
                widthBits = 1;
            }
            tr.bits = widthBits;
            tr.xSize = curW;
            curW = vp8lSubSampleSize(curW, widthBits);
        }
        transforms.push_back(std::move(tr));
    }

    std::vector<uint32_t> pixels;
    if (!vp8lDecodeImage(br, curW, height, true, pixels)) {
        return out;
    }

    for (auto it = transforms.rbegin(); it != transforms.rend(); ++it) {
        const Vp8lTransform& tr = *it;
        if (tr.type == 2) {
            for (uint32_t& p : pixels) {
                const uint32_t g = (p >> 8u) & 0xFFu;
                const uint32_t r = (((p >> 16u) & 0xFFu) + g) & 0xFFu;
                const uint32_t b = ((p & 0xFFu) + g) & 0xFFu;
                p = (p & 0xFF00FF00u) | (r << 16u) | b;
            }
        } else if (tr.type == 0) {
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < curW; x++) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(curW) + static_cast<size_t>(x);
                    if (y == 0) {
                        if (x > 0) {
                            pixels[i] = vp8lAddPixels(pixels[i], pixels[i - 1u]);
                        } else {
                            pixels[i] = vp8lAddPixels(pixels[i], 0xFF000000u);
                        }
                    } else if (x == 0) {
                        pixels[i] = vp8lAddPixels(pixels[i], pixels[i - static_cast<size_t>(curW)]);
                    } else {
                        const size_t tIdx = static_cast<size_t>(y >> tr.bits) * static_cast<size_t>(tr.xSize) +
                            static_cast<size_t>(x >> tr.bits);
                        const int mode = static_cast<int>((tr.data[tIdx] >> 8u) & 0xFFu);
                        const uint32_t left = pixels[i - 1u];
                        const uint32_t top = pixels[i - static_cast<size_t>(curW)];
                        const uint32_t topLeft = pixels[i - static_cast<size_t>(curW) - 1u];
                        const uint32_t topRight = x + 1 < curW
                            ? pixels[i - static_cast<size_t>(curW) + 1u]
                            : pixels[i - static_cast<size_t>(curW)];
                        pixels[i] = vp8lAddPixels(pixels[i], vp8lPredict(mode, left, top, topRight, topLeft));
                    }
                }
            }
        } else if (tr.type == 1) {
            auto mulDelta = [](int8_t a, uint8_t b) -> int {
                return (static_cast<int>(a) * static_cast<int>(static_cast<int8_t>(b))) >> 5;
            };
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < curW; x++) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(curW) + static_cast<size_t>(x);
                    const size_t tIdx = static_cast<size_t>(y >> tr.bits) * static_cast<size_t>(tr.xSize) +
                        static_cast<size_t>(x >> tr.bits);
                    const uint32_t m = tr.data[tIdx];
                    const int8_t gToR = static_cast<int8_t>(m & 0xFFu);
                    const int8_t gToB = static_cast<int8_t>((m >> 8u) & 0xFFu);
                    const int8_t rToB = static_cast<int8_t>((m >> 16u) & 0xFFu);
                    const uint32_t p = pixels[i];
                    const uint8_t g = static_cast<uint8_t>((p >> 8u) & 0xFFu);
                    const uint8_t r = static_cast<uint8_t>(
                        (static_cast<int>((p >> 16u) & 0xFFu) + mulDelta(gToR, g)) & 0xFF);
                    const uint8_t b = static_cast<uint8_t>(
                        (static_cast<int>(p & 0xFFu) + mulDelta(gToB, g) + mulDelta(rToB, r)) & 0xFF);
                    pixels[i] = (p & 0xFF00FF00u) | (static_cast<uint32_t>(r) << 16u) | b;
                }
            }
        } else if (tr.type == 3) {
            std::vector<uint32_t> expanded(
                static_cast<size_t>(tr.xSize) * static_cast<size_t>(height),
                0u);
            const int bitsPerPx = 8 >> tr.bits;
            const uint32_t mask = (1u << bitsPerPx) - 1u;
            const int pxPerPacked = 1 << tr.bits;
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < tr.xSize; x++) {
                    const int packedX = x >> tr.bits;
                    const int sub = x & (pxPerPacked - 1);
                    const size_t srcIdx = static_cast<size_t>(y) * static_cast<size_t>(curW) +
                        static_cast<size_t>(packedX);
                    const uint32_t gVal = (pixels[srcIdx] >> 8u) & 0xFFu;
                    const uint32_t palIdx = (gVal >> (sub * bitsPerPx)) & mask;
                    expanded[static_cast<size_t>(y) * static_cast<size_t>(tr.xSize) + static_cast<size_t>(x)] =
                        palIdx < tr.data.size() ? tr.data[palIdx] : 0u;
                }
            }
            pixels.swap(expanded);
            curW = tr.xSize;
        }
    }

    out.width = curW;
    out.height = height;
    out.pixelsRgba8.resize(static_cast<size_t>(curW) * static_cast<size_t>(height) * 4u);
    for (size_t i = 0; i < pixels.size(); i++) {
        const uint32_t argb = pixels[i];
        out.pixelsRgba8[i * 4u] = static_cast<uint8_t>((argb >> 16u) & 0xFFu);
        out.pixelsRgba8[i * 4u + 1u] = static_cast<uint8_t>((argb >> 8u) & 0xFFu);
        out.pixelsRgba8[i * 4u + 2u] = static_cast<uint8_t>(argb & 0xFFu);
        out.pixelsRgba8[i * 4u + 3u] = static_cast<uint8_t>((argb >> 24u) & 0xFFu);
    }
    return out;
}

DecodedImage decodeWebp(std::span<const uint8_t> bytes) {
    if (bytes.size() < 12u ||
        std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8u, "WEBP", 4) != 0) {
        return {};
    }
    size_t pos = 12u;
    while (pos + 8u <= bytes.size()) {
        const uint32_t chunkSize = readLe32(bytes, pos + 4u);
        const size_t dataStart = pos + 8u;
        if (dataStart + chunkSize > bytes.size()) {
            break;
        }
        if (std::memcmp(bytes.data() + pos, "VP8L", 4) == 0) {
            return decodeWebpLossless(bytes.subspan(dataStart, chunkSize));
        }
        pos = dataStart + chunkSize + (chunkSize & 1u);
    }
    return {};
}
}

bool ImageLoader::inflateZlib(std::span<const uint8_t> zlibBytes, std::vector<uint8_t>& outRaw) {
    return inflateZlibInternal(zlibBytes, outRaw);
}

DecodedImage ImageLoader::loadFromFile(std::string_view filePath) {
    if (filePath.empty()) {
        return {};
    }
    std::ifstream file(std::string(filePath), std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return {};
    }
    const std::streamsize size = file.tellg();
    if (size <= 0) {
        return {};
    }
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return {};
    }
    return loadFromMemory(bytes);
}

DecodedImage ImageLoader::loadFromMemory(std::span<const uint8_t> encodedBytes) {
    if (encodedBytes.size() < 4) {
        return {};
    }
    static constexpr std::array<uint8_t, 8> kPngSig = {
        0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au
    };
    if (encodedBytes.size() >= 8 && std::memcmp(encodedBytes.data(), kPngSig.data(), 8) == 0) {
        return decodePng(encodedBytes);
    }
    if (encodedBytes.size() >= 6 &&
        (std::memcmp(encodedBytes.data(), "GIF87a", 6) == 0 ||
            std::memcmp(encodedBytes.data(), "GIF89a", 6) == 0)) {
        AnimatedImage anim = decodeAnimatedGif(encodedBytes);
        return anim.isValid() ? std::move(anim.frames.front().image) : DecodedImage{};
    }
    if (encodedBytes.size() >= 12 &&
        std::memcmp(encodedBytes.data(), "RIFF", 4) == 0 &&
        std::memcmp(encodedBytes.data() + 8, "WEBP", 4) == 0) {
        return decodeWebp(encodedBytes);
    }
    if (encodedBytes[0] == 0xFFu && encodedBytes[1] == 0xD8u) {
        return decodeJpeg(encodedBytes);
    }
    if (encodedBytes[0] == 'B' && encodedBytes[1] == 'M') {
        return decodeBmp(encodedBytes);
    }
    return decodeTga(encodedBytes);
}

AnimatedImage ImageLoader::loadAnimatedFromFile(std::string_view filePath) {
    if (filePath.empty()) {
        return {};
    }
    std::ifstream file(std::string(filePath), std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return {};
    }
    const std::streamsize size = file.tellg();
    if (size <= 0) {
        return {};
    }
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return {};
    }
    return loadAnimatedFromMemory(bytes);
}

AnimatedImage ImageLoader::loadAnimatedFromMemory(std::span<const uint8_t> encodedBytes) {
    if (encodedBytes.size() >= 6 &&
        (std::memcmp(encodedBytes.data(), "GIF87a", 6) == 0 ||
            std::memcmp(encodedBytes.data(), "GIF89a", 6) == 0)) {
        return decodeAnimatedGif(encodedBytes);
    }
    DecodedImage still = loadFromMemory(encodedBytes);
    if (!still.isValid()) {
        return {};
    }
    AnimatedImage out;
    out.width = still.width;
    out.height = still.height;
    out.frames.push_back(AnimatedImageFrame{std::move(still), 0});
    return out;
}
}
