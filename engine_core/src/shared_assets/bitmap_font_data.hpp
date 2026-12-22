#pragma once

#include <cstdint>
#include <string>

namespace inotia3 {

/// Returns the 5 column bitmasks (bit 0 = top .. bit 7 = descender) for an ASCII character.
const uint8_t* glyphColumns5x8(char c);

/// Measures the rendered pixel width of `text` using the 5x8 font at integer `scale`.
int measureTextWidth5x8(const std::string& text, int scale);

} // namespace inotia3
