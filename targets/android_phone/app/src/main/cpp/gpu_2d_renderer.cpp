#include "gpu_2d_renderer.hpp"
#include "bitmap_font_data.hpp"

#include <cmath>
#include <cstddef>
#include <vector>

namespace inotia3::android {

namespace {

const char* kVert2d =
    "attribute vec2 aPos;\n"
    "attribute vec2 aUv;\n"
    "attribute vec4 aCol;\n"
    "uniform vec2 uScreen;\n"
    "varying vec2 vUv;\n"
    "varying vec4 vCol;\n"
    "void main() {\n"
    "    vec2 ndc = (aPos / uScreen) * 2.0 - 1.0;\n"
    "    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);\n"
    "    vUv = aUv;\n"
    "    vCol = aCol;\n"
    "}\n";

const char* kFrag2d =
    "precision mediump float;\n"
    "uniform sampler2D uTex;\n"
    "uniform int uUseTex;\n"
    "varying vec2 vUv;\n"
    "varying vec4 vCol;\n"
    "void main() {\n"
    "    if (uUseTex != 0) {\n"
    "        gl_FragColor = texture2D(uTex, vUv) * vCol;\n"
    "    } else {\n"
    "        gl_FragColor = vCol;\n"
    "    }\n"
    "}\n";

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    if (!s) return 0;
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glDeleteShader(s);
        return 0;
    }
    return s;
}

inline void fillColor(float& r, float& g, float& b, float& a, Color4 c) {
    r = c.r / 255.0f;
    g = c.g / 255.0f;
    b = c.b / 255.0f;
    a = c.a / 255.0f;
}

} // namespace

bool Gpu2dRenderer::createProgram() {
    GLuint vs = compile(GL_VERTEX_SHADER, kVert2d);
    GLuint fs = compile(GL_FRAGMENT_SHADER, kFrag2d);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glBindAttribLocation(prog, 0, "aPos");
    glBindAttribLocation(prog, 1, "aUv");
    glBindAttribLocation(prog, 2, "aCol");
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        glDeleteProgram(prog);
        return false;
    }
    program_ = prog;
    locPos_ = glGetAttribLocation(prog, "aPos");
    locUv_ = glGetAttribLocation(prog, "aUv");
    locCol_ = glGetAttribLocation(prog, "aCol");
    locScreenSize_ = glGetUniformLocation(prog, "uScreen");
    locTex_ = glGetUniformLocation(prog, "uTex");
    locUseTex_ = glGetUniformLocation(prog, "uUseTex");
    return true;
}

bool Gpu2dRenderer::createFontAtlas() {
    constexpr int kW = 128;
    constexpr int kH = 64;
    std::vector<uint8_t> rgba(static_cast<size_t>(kW) * kH * 4u, 0);
    for (int ch = 0; ch < 128; ++ch) {
        const uint8_t* cols = glyphColumns5x8(static_cast<char>(ch));
        int cellX = (ch % 16) * 8;
        int cellY = (ch / 16) * 8;
        for (int col = 0; col < 5; ++col) {
            uint8_t bits = cols[col];
            for (int row = 0; row < 8; ++row) {
                if ((bits >> row) & 1u) {
                    size_t off = static_cast<size_t>((cellY + row) * kW + (cellX + col)) * 4u;
                    rgba[off + 0] = 255;
                    rgba[off + 1] = 255;
                    rgba[off + 2] = 255;
                    rgba[off + 3] = 255;
                }
            }
        }
    }
    glGenTextures(1, &fontTex_);
    glBindTexture(GL_TEXTURE_2D, fontTex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kW, kH, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    return fontTex_ != 0;
}

bool Gpu2dRenderer::init() {
    shutdown();
    if (!createProgram() || !createFontAtlas()) {
        shutdown();
        return false;
    }
    glGenBuffers(1, &vbo_);
    ready_ = true;
    return true;
}

void Gpu2dRenderer::shutdown() {
    if (ready_) {
        if (vbo_) glDeleteBuffers(1, &vbo_);
        if (fontTex_) glDeleteTextures(1, &fontTex_);
        if (program_) glDeleteProgram(program_);
    }
    vbo_ = 0;
    fontTex_ = 0;
    program_ = 0;
    ready_ = false;
}

void Gpu2dRenderer::onContextLost() {
    vbo_ = 0;
    fontTex_ = 0;
    program_ = 0;
    ready_ = false;
}

void Gpu2dRenderer::beginFrame(int screenW, int screenH) {
    screenW_ = screenW > 0 ? screenW : 1;
    screenH_ = screenH > 0 ? screenH : 1;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, screenW_, screenH_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0.078f, 0.067f, 0.059f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Gpu2dRenderer::endFrame() {
    glDisable(GL_SCISSOR_TEST);
}

void Gpu2dRenderer::setScissor(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, screenH_ - (y + h), w, h);
}

void Gpu2dRenderer::clearScissor() {
    glDisable(GL_SCISSOR_TEST);
}

void Gpu2dRenderer::drawPrimitives(GLenum mode, const Vertex2D* verts, int count, GLuint tex, bool useTex) {
    if (!ready_ || !verts || count <= 0) return;
    glUseProgram(program_);
    glUniform2f(locScreenSize_, static_cast<float>(screenW_), static_cast<float>(screenH_));
    glUniform1i(locUseTex_, useTex ? 1 : 0);
    glUniform1i(locTex_, 0);
    if (useTex && tex) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(count * sizeof(Vertex2D)), verts, GL_STREAM_DRAW);
    glEnableVertexAttribArray(static_cast<GLuint>(locPos_));
    glVertexAttribPointer(static_cast<GLuint>(locPos_), 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D),
                          reinterpret_cast<const void*>(offsetof(Vertex2D, x)));
    glEnableVertexAttribArray(static_cast<GLuint>(locUv_));
    glVertexAttribPointer(static_cast<GLuint>(locUv_), 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D),
                          reinterpret_cast<const void*>(offsetof(Vertex2D, u)));
    glEnableVertexAttribArray(static_cast<GLuint>(locCol_));
    glVertexAttribPointer(static_cast<GLuint>(locCol_), 4, GL_FLOAT, GL_FALSE, sizeof(Vertex2D),
                          reinterpret_cast<const void*>(offsetof(Vertex2D, r)));
    glDrawArrays(mode, 0, count);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Gpu2dRenderer::drawGameTexture(GLuint tex, int vx, int vy, int vw, int vh, bool linearFilter) {
    if (!ready_ || !tex || vw <= 0 || vh <= 0) return;
    glBindTexture(GL_TEXTURE_2D, tex);
    GLenum f = linearFilter ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);

    float x0 = static_cast<float>(vx), y0 = static_cast<float>(vy);
    float x1 = x0 + static_cast<float>(vw), y1 = y0 + static_cast<float>(vh);
    Vertex2D q[6] = {
        {x0, y0, 0.0f, 1.0f, 1, 1, 1, 1},
        {x1, y0, 1.0f, 1.0f, 1, 1, 1, 1},
        {x0, y1, 0.0f, 0.0f, 1, 1, 1, 1},
        {x1, y0, 1.0f, 1.0f, 1, 1, 1, 1},
        {x1, y1, 1.0f, 0.0f, 1, 1, 1, 1},
        {x0, y1, 0.0f, 0.0f, 1, 1, 1, 1},
    };
    glDisable(GL_BLEND);
    drawPrimitives(GL_TRIANGLES, q, 6, tex, true);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Gpu2dRenderer::drawRect(float x, float y, float w, float h, Color4 c) {
    if (w <= 0.0f || h <= 0.0f) return;
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    Vertex2D q[6] = {
        {x,     y,     0, 0, r, g, b, a},
        {x + w, y,     0, 0, r, g, b, a},
        {x,     y + h, 0, 0, r, g, b, a},
        {x + w, y,     0, 0, r, g, b, a},
        {x + w, y + h, 0, 0, r, g, b, a},
        {x,     y + h, 0, 0, r, g, b, a},
    };
    drawPrimitives(GL_TRIANGLES, q, 6, 0, false);
}

void Gpu2dRenderer::drawBorder(float x, float y, float w, float h, float t, Color4 c) {
    drawRect(x, y, w, t, c);
    drawRect(x, y + h - t, w, t, c);
    drawRect(x, y, t, h, c);
    drawRect(x + w - t, y, t, h, c);
}

void Gpu2dRenderer::drawBevelPanel(float x, float y, float w, float h, Color4 fill, Color4 border, float borderPx) {
    drawRect(x, y, w, h, fill);
    drawBorder(x, y, w, h, borderPx, border);
}

void Gpu2dRenderer::drawCircle(float cx, float cy, float radius, Color4 c, int segments) {
    if (radius <= 0.0f || segments < 6) return;
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    std::vector<Vertex2D> v;
    v.reserve(static_cast<size_t>(segments) + 2u);
    v.push_back({cx, cy, 0, 0, r, g, b, a});
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i <= segments; ++i) {
        float ang = kTwoPi * (static_cast<float>(i) / static_cast<float>(segments));
        v.push_back({cx + std::cos(ang) * radius, cy + std::sin(ang) * radius, 0, 0, r, g, b, a});
    }
    drawPrimitives(GL_TRIANGLE_FAN, v.data(), static_cast<int>(v.size()), 0, false);
}

void Gpu2dRenderer::drawRing(float cx, float cy, float innerR, float outerR, Color4 c, int segments) {
    if (outerR <= innerR || segments < 6) return;
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    std::vector<Vertex2D> v;
    v.reserve(static_cast<size_t>(segments + 1) * 2u);
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i <= segments; ++i) {
        float ang = kTwoPi * (static_cast<float>(i) / static_cast<float>(segments));
        float cs = std::cos(ang), sn = std::sin(ang);
        v.push_back({cx + cs * outerR, cy + sn * outerR, 0, 0, r, g, b, a});
        v.push_back({cx + cs * innerR, cy + sn * innerR, 0, 0, r, g, b, a});
    }
    drawPrimitives(GL_TRIANGLE_STRIP, v.data(), static_cast<int>(v.size()), 0, false);
}

void Gpu2dRenderer::drawTextureRegion(GLuint tex, int texW, int texH,
                                      int sx, int sy, int sw, int sh,
                                      float dx, float dy, float dw, float dh,
                                      Color4 tint) {
    if (!tex || texW <= 0 || texH <= 0 || dw <= 0.0f || dh <= 0.0f) return;
    float u0 = static_cast<float>(sx) / static_cast<float>(texW);
    float v0 = static_cast<float>(sy) / static_cast<float>(texH);
    float u1 = static_cast<float>(sx + sw) / static_cast<float>(texW);
    float v1 = static_cast<float>(sy + sh) / static_cast<float>(texH);
    float r, g, b, a;
    fillColor(r, g, b, a, tint);
    Vertex2D q[6] = {
        {dx,      dy,      u0, v0, r, g, b, a},
        {dx + dw, dy,      u1, v0, r, g, b, a},
        {dx,      dy + dh, u0, v1, r, g, b, a},
        {dx + dw, dy,      u1, v0, r, g, b, a},
        {dx + dw, dy + dh, u1, v1, r, g, b, a},
        {dx,      dy + dh, u0, v1, r, g, b, a},
    };
    drawPrimitives(GL_TRIANGLES, q, 6, tex, true);
}

void Gpu2dRenderer::drawTextureRegionRotated(GLuint tex, int texW, int texH,
                                             int sx, int sy, int sw, int sh,
                                             float cx, float cy, float dw, float dh,
                                             float angleRad, Color4 tint) {
    if (!tex || texW <= 0 || texH <= 0 || dw <= 0.0f || dh <= 0.0f) return;
    const float u0 = static_cast<float>(sx) / static_cast<float>(texW);
    const float v0 = static_cast<float>(sy) / static_cast<float>(texH);
    const float u1 = static_cast<float>(sx + sw) / static_cast<float>(texW);
    const float v1 = static_cast<float>(sy + sh) / static_cast<float>(texH);
    const float ca = std::cos(angleRad);
    const float sa = std::sin(angleRad);
    const float hw = dw * 0.5f;
    const float hh = dh * 0.5f;
    auto rx = [&](float px, float py) { return px * ca - py * sa + cx; };
    auto ry = [&](float px, float py) { return px * sa + py * ca + cy; };
    float r, g, b, a;
    fillColor(r, g, b, a, tint);
    Vertex2D q[6] = {
        {rx(-hw, -hh), ry(-hw, -hh), u0, v0, r, g, b, a},
        {rx( hw, -hh), ry( hw, -hh), u1, v0, r, g, b, a},
        {rx(-hw,  hh), ry(-hw,  hh), u0, v1, r, g, b, a},
        {rx( hw, -hh), ry( hw, -hh), u1, v0, r, g, b, a},
        {rx( hw,  hh), ry( hw,  hh), u1, v1, r, g, b, a},
        {rx(-hw,  hh), ry(-hw,  hh), u0, v1, r, g, b, a},
    };
    drawPrimitives(GL_TRIANGLES, q, 6, tex, true);
}

int Gpu2dRenderer::measureText(const std::string& text, int scale) const {
    return measureTextWidth5x8(text, scale);
}

void Gpu2dRenderer::drawText(float x, float y, int scale, const std::string& text, Color4 c) {
    if (!ready_ || !fontTex_ || text.empty() || scale <= 0) return;
    std::vector<Vertex2D> verts;
    verts.reserve(text.size() * 6u);
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    float cx = x;
    const float cw = 5.0f * static_cast<float>(scale);
    const float ch = 8.0f * static_cast<float>(scale);
    constexpr float kInvW = 1.0f / 128.0f;
    constexpr float kInvH = 1.0f / 64.0f;
    for (char chRaw : text) {
        int code = static_cast<unsigned char>(chRaw) & 0x7f;
        float sx = static_cast<float>((code % 16) * 8);
        float sy = static_cast<float>((code / 16) * 8);
        float u0 = sx * kInvW;
        float v0 = sy * kInvH;
        float u1 = (sx + 5.0f) * kInvW;
        float v1 = (sy + 8.0f) * kInvH;
        verts.push_back({cx,      y,      u0, v0, r, g, b, a});
        verts.push_back({cx + cw, y,      u1, v0, r, g, b, a});
        verts.push_back({cx,      y + ch, u0, v1, r, g, b, a});
        verts.push_back({cx + cw, y,      u1, v0, r, g, b, a});
        verts.push_back({cx + cw, y + ch, u1, v1, r, g, b, a});
        verts.push_back({cx,      y + ch, u0, v1, r, g, b, a});
        cx += 6.0f * static_cast<float>(scale);
    }
    drawPrimitives(GL_TRIANGLES, verts.data(), static_cast<int>(verts.size()), fontTex_, true);
}

void Gpu2dRenderer::drawTextCentered(float cx, float y, int scale, const std::string& text, Color4 c) {
    float w = static_cast<float>(measureText(text, scale));
    drawText(cx - w * 0.5f, y, scale, text, c);
}

void Gpu2dRenderer::drawTextShadowed(float x, float y, int scale, const std::string& text, Color4 c) {
    float off = (scale >= 3) ? 2.0f : 1.0f;
    drawText(x + off, y + off, scale, text, {10, 7, 5, c.a});
    drawText(x, y, scale, text, c);
}

void Gpu2dRenderer::drawTextCenteredShadowed(float cx, float y, int scale, const std::string& text, Color4 c) {
    float w = static_cast<float>(measureText(text, scale));
    drawTextShadowed(cx - w * 0.5f, y, scale, text, c);
}

} // namespace inotia3::android
