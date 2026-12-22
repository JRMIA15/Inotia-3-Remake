#pragma once

#include "asset_formats.hpp"
#include "gpu_2d_renderer.hpp"

#include <GLES2/gl2.h>
#include <cstdint>
#include <string>
#include <vector>

namespace inotia3::android {

/// Loads original Inotia 3 skill/item/portrait PNG sheets and caches a GPU minimap terrain texture.
class GpuUiAssets {
public:
    ~GpuUiAssets() { shutdown(); }

    bool init(const std::string& resDir);
    void uploadToGpu();
    void shutdown();
    void onContextLost();

    bool drawSkillIcon(Gpu2dRenderer& r, int iconIdx, float x, float y, float w, float h, bool dimmed = false) const;
    bool drawItemIcon(Gpu2dRenderer& r, int itemIconId, float x, float y, float w, float h, bool dimmed = false) const;
    bool drawMiniPortrait(Gpu2dRenderer& r, int portraitIdx, bool activeColor,
                          float x, float y, float w, float h) const;
    void drawMinimapTerrain(Gpu2dRenderer& r, const MapData& map, float x, float y, float w, float h);

private:
    struct Sheet {
        int w = 0;
        int h = 0;
        std::vector<uint8_t> rgba;
        GLuint tex = 0;
    };

    Sheet skill_;
    Sheet item1_;
    Sheet item2_;

    GLuint minimapTex_ = 0;
    int minimapW_ = 0;
    int minimapH_ = 0;
    const uint16_t* cachedTilesPtr_ = nullptr;

    static GLuint createTex(const std::vector<uint8_t>& rgba, int w, int h, bool linear = false);
};

} // namespace inotia3::android
