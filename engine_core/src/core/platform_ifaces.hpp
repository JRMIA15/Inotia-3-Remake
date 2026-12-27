#pragma once

#include "engine_types.hpp"

#include <cmath>
#include <cstdint>
#include <string>

namespace inotia3::native {

using TextureHandle = uint32_t;

/// Pure C++ platform rendering interface implemented by RG DS Plus (DRM/SDL) and Android (GLES2).
class IRender2D {
public:
    virtual ~IRender2D() = default;

    virtual TextureHandle createTexture(int w, int h, const uint8_t* rgba, bool linearFilter = false) = 0;
    virtual void destroyTexture(TextureHandle tex) = 0;

    virtual void drawTexture(TextureHandle tex, const Rect& src, const Rect& dst,
                             bool flipH = false, Color tint = {255, 255, 255, 255},
                             bool additive = false) = 0;
    virtual void drawTextureRotated(TextureHandle tex, const Rect& src,
                                    float cx, float cy, float dstW, float dstH,
                                    float angleRad, Color tint = {255, 255, 255, 255},
                                    bool additive = false) {
        drawTexture(tex, src, {cx - dstW * 0.5f, cy - dstH * 0.5f, dstW, dstH},
                    std::cos(angleRad) < 0.0f, tint, additive);
    }
    virtual void drawRect(const Rect& dst, Color c) = 0;
    virtual void drawBorder(const Rect& dst, float thickness, Color c) = 0;
    virtual void drawText(float x, float y, int scale, const std::string& text, Color c) = 0;
    // An optional centered menu transform. World and HUD use the normal viewport.
    virtual void setUniformWorldScale(bool) {}
    virtual void setMenuScale(float scale, float cx, float cy) {}
    virtual void setClip(const Rect& clip) = 0;
    virtual void clearClip() = 0;
};

/// Pure C++ platform audio interface implemented by RG DS Plus (SDL2_mixer) and Android (MediaPlayer/SoundPool).
class IAudioSink {
public:
    virtual ~IAudioSink() = default;

    virtual void playBgm(const std::string& filename, bool loop = true) = 0;
    virtual void stopBgm() = 0;
    virtual void playAmbient(const std::string& filename, bool loop = true) {
        (void)filename;
        (void)loop;
    }
    virtual void stopAmbient() {}
    virtual void playSfx(const std::string& filename) = 0;
    virtual void setVolume(int bgmVol0to100, int sfxVol0to100) = 0;
};

} // namespace inotia3::native
