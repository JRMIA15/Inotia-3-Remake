#pragma once

#include "asset_formats.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace inotia3::native {

/// Loads multi-language text tables (EN/FR/JP/ZH + optional external UTF-8 Indonesian file)
/// and the original 8x12 bitmap font (`font.fnt.jpg`).
class FontLoader {
public:
    bool loadLanguage(const std::string& resDir, int langId);
    const std::string& text(size_t index) const;
    size_t stringCount() const { return activeText_.strings.size(); }
    bool hasBitmapFont() const { return fontBytes_.size() >= 3960u; }

private:
    MemoryText activeText_;
    std::vector<uint8_t> fontBytes_;
};

} // namespace inotia3::native
