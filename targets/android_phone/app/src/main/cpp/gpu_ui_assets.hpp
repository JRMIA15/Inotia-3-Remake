#pragma once

#include "asset_formats.hpp"
#include "sprite_pack.hpp"
#include <array>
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

    bool init(const std::string& resDir,const native::SpritePack& pack);
    void uploadToGpu();
    void shutdown();
    void onContextLost();

    bool drawSocket(Gpu2dRenderer&,bool light,float x,float y,float size,uint8_t alpha) const;
    void drawStick(Gpu2dRenderer&,float cx,float cy,float radius,float dx,float dy,bool down,uint8_t alpha) const;
    bool drawGear(Gpu2dRenderer&,float x,float y,float size,uint8_t alpha) const;
    bool drawAttackButton(Gpu2dRenderer& r, float x, float y, float size, bool pressed, uint8_t alpha) const;
    bool drawSkillIcon(Gpu2dRenderer& r, int iconIdx, float x, float y, float w, float h, bool dimmed = false, uint8_t opacity = 255) const;
    bool drawItemIcon(Gpu2dRenderer& r, int itemIconId, float x, float y, float w, float h, bool dimmed = false, uint8_t opacity = 255) const;
    bool drawMiniPortrait(Gpu2dRenderer& r, int portraitIdx, bool activeColor,
                          float x, float y, float w, float h, uint8_t opacity = 255) const;
    void prepareMinimap(const MapData& map,int mapId);
    void computeMinimapFitRect(float x, float y, float w, float h,
                               float& outX, float& outY, float& outW, float& outH) const;
    void drawMinimapTerrain(Gpu2dRenderer& r,float x,float y,float w,float h,uint8_t opacity=255) const;

private:
    struct Sheet {
        int w = 0;
        int h = 0;
        std::vector<uint8_t> rgba;
        GLuint tex = 0;
    };

    const native::SpritePack* pack_ = nullptr;
    Sheet ornaments_;
    std::array<native::PngiRecord,32> cuts_{};
    Sheet skill_;
    Sheet item1_;
    Sheet item2_;

    GLuint minimapTex_ = 0;
    int minimapId_=-1;
    int minimapW_ = 0;
    int minimapH_ = 0;
    const uint16_t* cachedTilesPtr_ = nullptr;

    static GLuint createTex(const std::vector<uint8_t>& rgba, int w, int h, bool linear = false);
};

} // namespace inotia3::android
