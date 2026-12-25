#pragma once

#include <array>
#include <cstdint>

namespace inotia3::native {

struct ShortcutEntry {
    uint8_t kind = 0; // 0=empty, 1=skill, 2=item
    uint16_t id = 0;
    float cooldownSec = 0.0f;
    float maxCooldownSec = 0.0f;
};

using ShortcutBar = std::array<ShortcutEntry, 12>;

} // namespace inotia3::native
