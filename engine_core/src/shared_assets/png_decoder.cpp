#include "png_decoder.hpp"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace inotia3 {

namespace {

uint32_t readU32BE(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

uint8_t paethPredictor(int a, int b, int c) {
    int p = a + b - c;
    int pa = std::abs(p - a);
    int pb = std::abs(p - b);
    int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
    if (pb <= pc) return static_cast<uint8_t>(b);
    return static_cast<uint8_t>(c);
}

} // namespace

std::string resolveCaseInsensitivePath(const std::string& dir, const char* filename) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path exact = fs::path(dir) / filename;
    if (fs::exists(exact, ec)) return exact.string();

    std::string target = filename;
    std::transform(target.begin(), target.end(), target.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const auto& entry : fs::directory_iterator(fs::path(dir), ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string name = entry.path().filename().string();
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (name == target) return entry.path().string();
    }
    return exact.string();
}

bool decodePngRgbaFromMemory(const uint8_t* data, size_t len,
                             int& outW, int& outH, std::vector<uint8_t>& outRgba) {
    if (!data || len < 32) return false;
    static constexpr uint8_t kSig[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    if (std::memcmp(data, kSig, 8) != 0) return false;

    uint32_t w = 0, h = 0;
    uint8_t bitDepth = 0, colorType = 0;
    bool gotIhdr = false;
    std::vector<uint8_t> compressed;

    size_t off = 8;
    while (off + 12 <= len) {
        uint32_t chunkLen = readU32BE(&data[off]);
        const uint8_t* tag = &data[off + 4];
        size_t dataOff = off + 8;
        if (chunkLen > len - dataOff || len - dataOff - chunkLen < 4u) break;

        if (std::memcmp(tag, "IHDR", 4) == 0 && chunkLen >= 13) {
            w = readU32BE(&data[dataOff]);
            h = readU32BE(&data[dataOff + 4]);
            bitDepth = data[dataOff + 8];
            colorType = data[dataOff + 9];
            gotIhdr = true;
        } else if (std::memcmp(tag, "IDAT", 4) == 0 && chunkLen > 0) {
            compressed.insert(compressed.end(), data + dataOff, data + dataOff + chunkLen);
        } else if (std::memcmp(tag, "IEND", 4) == 0) {
            break;
        }
        off = dataOff + chunkLen + 4;
    }

    if (!gotIhdr || w == 0 || h == 0 || w > 4096 || h > 4096 || bitDepth != 8) return false;
    if (colorType != 6 && colorType != 2) return false;
    if (compressed.empty()) return false;

    const size_t bpp = (colorType == 6) ? 4u : 3u;
    const size_t stride = static_cast<size_t>(w) * bpp;
    const size_t rawExpected = static_cast<size_t>(h) * (stride + 1u);
    std::vector<uint8_t> raw(rawExpected);

    z_stream zs{};
    zs.next_in = compressed.data();
    zs.avail_in = static_cast<uInt>(compressed.size());
    zs.next_out = raw.data();
    zs.avail_out = static_cast<uInt>(raw.size());

    if (inflateInit(&zs) != Z_OK) return false;
    int zrc = inflate(&zs, Z_FINISH);
    size_t decodedBytes = zs.total_out;
    inflateEnd(&zs);
    if ((zrc != Z_STREAM_END && zrc != Z_OK) || decodedBytes < rawExpected) {
        return false;
    }

    std::vector<uint8_t> recon(static_cast<size_t>(h) * stride, 0);
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t filter = raw[static_cast<size_t>(y) * (stride + 1u)];
        const uint8_t* srcRow = &raw[static_cast<size_t>(y) * (stride + 1u) + 1u];
        uint8_t* dstRow = &recon[static_cast<size_t>(y) * stride];
        const uint8_t* prevRow = (y > 0) ? &recon[static_cast<size_t>(y - 1u) * stride] : nullptr;

        for (size_t x = 0; x < stride; ++x) {
            uint8_t val = srcRow[x];
            uint8_t a = (x >= bpp) ? dstRow[x - bpp] : 0u;
            uint8_t b = prevRow ? prevRow[x] : 0u;
            uint8_t c = (prevRow && x >= bpp) ? prevRow[x - bpp] : 0u;
            switch (filter) {
                case 0: break;
                case 1: val = static_cast<uint8_t>(val + a); break;
                case 2: val = static_cast<uint8_t>(val + b); break;
                case 3: val = static_cast<uint8_t>(val + ((static_cast<int>(a) + static_cast<int>(b)) >> 1)); break;
                case 4: val = static_cast<uint8_t>(val + paethPredictor(a, b, c)); break;
                default: return false;
            }
            dstRow[x] = val;
        }
    }

    outW = static_cast<int>(w);
    outH = static_cast<int>(h);
    if (colorType == 6) {
        outRgba = std::move(recon);
    } else {
        outRgba.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
        for (size_t i = 0, n = static_cast<size_t>(w) * static_cast<size_t>(h); i < n; ++i) {
            outRgba[i * 4u + 0u] = recon[i * 3u + 0u];
            outRgba[i * 4u + 1u] = recon[i * 3u + 1u];
            outRgba[i * 4u + 2u] = recon[i * 3u + 2u];
            outRgba[i * 4u + 3u] = 255u;
        }
    }
    return true;
}

bool decodePngRgba(const std::string& path,
                   int& outW, int& outH, std::vector<uint8_t>& outRgba) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    std::streamsize sz = ifs.tellg();
    if (sz < 32) return false;
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> file(static_cast<size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(file.data()), sz)) return false;
    return decodePngRgbaFromMemory(file.data(), file.size(), outW, outH, outRgba);
}

} // namespace inotia3
