#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace inotia3 {

/// Resolves a filename inside `dir` with case-insensitive fallback for Android/Linux filesystems.
std::string resolveCaseInsensitivePath(const std::string& dir, const char* filename);

/// Decodes an 8-bit RGB or RGBA PNG from memory into tightly packed RGBA8 pixels.
bool decodePngRgbaFromMemory(const uint8_t* data, size_t len,
                             int& outW, int& outH, std::vector<uint8_t>& outRgba);

/// Decodes an 8-bit RGB or RGBA PNG file from disk into tightly packed RGBA8 pixels.
bool decodePngRgba(const std::string& path,
                   int& outW, int& outH, std::vector<uint8_t>& outRgba);

} // namespace inotia3
