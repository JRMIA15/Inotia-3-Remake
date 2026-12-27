#pragma once

#include <GLES2/gl2.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace inotia3::android {

struct Color4 {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
    uint8_t a = 255;
};

/// Minimal zero-SDL OpenGL ES 2.0 renderer for the game FBO quad and Carnia Forged-Iron UI.
class Gpu2dRenderer {
public:
    ~Gpu2dRenderer() { shutdown(); }

    bool init();
    void shutdown();
    void onContextLost();

    void beginFrame(int screenW, int screenH);
    void endFrame();
    void flush();
    void setAdditive(bool additive) { additive_ = additive; }

    void setScissor(int x, int y, int w, int h);
    void clearScissor();

    bool drawGradientRectV(float x, float y, float w, float h, Color4 top, Color4 bot);
    void drawRadialCircle(float cx, float cy, float radius, Color4 inner, Color4 outer, int segments = 32);
    void drawDashedRing(float cx, float cy, float innerR, float outerR, Color4 c, int dashes = 24);
    void drawCooldownSweep(float cx, float cy, float radius, float ratio01, Color4 c, int segments = 32);
    void drawBrassDivider(float x, float y, float w, uint8_t alpha = 255);
    void drawRivets(float x, float y, float w, float h, float inset, uint8_t alpha = 255);
    void drawRect(float x, float y, float w, float h, Color4 c);
    void drawBorder(float x, float y, float w, float h, float thickness, Color4 c);
    void drawBevelPanel(float x, float y, float w, float h, Color4 fill, Color4 border, float borderPx = 2.0f);
    void drawDiamond(float cx,float cy,float radius,Color4 c);
    void drawCircle(float cx, float cy, float radius, Color4 c, int segments = 28);
    void drawRing(float cx, float cy, float innerR, float outerR, Color4 c, int segments = 28);

    void drawTextureRegion(GLuint tex, int texW, int texH,
                           float sx, float sy, float sw, float sh,
                           float dx, float dy, float dw, float dh,
                           Color4 tint = {255, 255, 255, 255});
    void drawTextureRegionRotated(GLuint tex, int texW, int texH,
                                  float sx, float sy, float sw, float sh,
                                  float cx, float cy, float dw, float dh,
                                  float angleRad, Color4 tint = {255, 255, 255, 255});

    void drawText(float x, float y, int scale, std::string_view text, Color4 c);
    void drawTextScaled(float x, float y, float scaleX, float scaleY, std::string_view text, Color4 c);
    void drawTextCentered(float cx, float y, int scale, std::string_view text, Color4 c);
    void drawTextShadowed(float x, float y, int scale, std::string_view text, Color4 c);
    void drawTextCenteredShadowed(float cx, float y, int scale, std::string_view text, Color4 c);
    int measureText(std::string_view text, int scale) const;

    int screenWidth() const { return screenW_; }
    int screenHeight() const { return screenH_; }

private:
    struct Vertex2D {
        float x, y, u, v;
        float r, g, b, a;
    };

    // Only adjacent, compatible triangles may be joined (preserve alpha and depth order).
    struct Draw {
        GLenum mode;
        GLuint texture;
        GLint first;
        GLsizei count;
        bool additive;
    };
    std::vector<Vertex2D> vertices_;
    std::vector<Draw> draws_;
    bool additive_ = false;
    bool ready_ = false;
    int screenW_ = 1280;
    int screenH_ = 720;

    GLuint program_ = 0;
    GLuint fontTex_ = 0;
    GLuint vbo_ = 0;

    GLint locPos_ = -1;
    GLint locUv_ = -1;
    GLint locCol_ = -1;
    GLint locScreenSize_ = -1;
    GLint locTex_ = -1;
    GLint locUseTex_ = -1;

    bool createProgram();
    bool createFontAtlas();
    void drawPrimitives(GLenum mode, const Vertex2D* verts, int count, GLuint tex, bool useTex);
};

} // namespace inotia3::android
