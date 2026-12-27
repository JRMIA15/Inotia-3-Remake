#include "gpu_2d_renderer.hpp"
#include "bitmap_font_data.hpp"

#include <algorithm>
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
    "varying UV_PRECISION vec2 vUv;\n"
    "varying mediump vec4 vCol;\n"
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
    "varying UV_PRECISION vec2 vUv;\n"
    "varying mediump vec4 vCol;\n"
    "void main() {\n"
    "    if (uUseTex != 0) {\n"
    "        gl_FragColor = texture2D(uTex, vUv) * vCol;\n"
    "    } else {\n"
    "        gl_FragColor = vCol;\n"
    "    }\n"
    "}\n";

GLuint compile(GLenum type, const char* prefix, const char* src) {
    GLuint s = glCreateShader(type);
    if (!s) return 0;
    const char* parts[] = {prefix, src};
    glShaderSource(s, 2, parts, nullptr);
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
    // Large map UVs need sub-texel precision in both shader stages.
    GLint range[2]{}, precision = 0;
    glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, range, &precision);
    const char* prefix = precision > 0 ? "#define UV_PRECISION highp\n" : "#define UV_PRECISION mediump\n";
    GLuint vs = compile(GL_VERTEX_SHADER, prefix, kVert2d);
    GLuint fs = compile(GL_FRAGMENT_SHADER, prefix, kFrag2d);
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
    vertices_.reserve(8192);
    draws_.reserve(256);
    ready_ = true;
    return true;
}

void Gpu2dRenderer::shutdown() {
    vertices_.clear();
    draws_.clear();
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (fontTex_) glDeleteTextures(1, &fontTex_);
    if (program_) glDeleteProgram(program_);
    vbo_ = 0;
    fontTex_ = 0;
    program_ = 0;
    ready_ = false;
}

void Gpu2dRenderer::onContextLost() {
    vertices_.clear();
    draws_.clear();
    vbo_ = 0;
    fontTex_ = 0;
    program_ = 0;
    ready_ = false;
}

void Gpu2dRenderer::beginFrame(int screenW, int screenH) {
    screenW_ = screenW > 0 ? screenW : 1;
    screenH_ = screenH > 0 ? screenH : 1;
    additive_ = false;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, screenW_, screenH_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0.078f, 0.067f, 0.059f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (ready_) {
        glUseProgram(program_);
        glUniform2f(locScreenSize_, static_cast<float>(screenW_), static_cast<float>(screenH_));
        glUniform1i(locTex_, 0);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glEnableVertexAttribArray(static_cast<GLuint>(locPos_));
        glVertexAttribPointer(static_cast<GLuint>(locPos_), 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D),
                              reinterpret_cast<const void*>(offsetof(Vertex2D, x)));
        glEnableVertexAttribArray(static_cast<GLuint>(locUv_));
        glVertexAttribPointer(static_cast<GLuint>(locUv_), 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D),
                              reinterpret_cast<const void*>(offsetof(Vertex2D, u)));
        glEnableVertexAttribArray(static_cast<GLuint>(locCol_));
        glVertexAttribPointer(static_cast<GLuint>(locCol_), 4, GL_FLOAT, GL_FALSE, sizeof(Vertex2D),
                              reinterpret_cast<const void*>(offsetof(Vertex2D, r)));
    }
}

void Gpu2dRenderer::endFrame() {
    flush();
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
}

void Gpu2dRenderer::setScissor(int x, int y, int w, int h) {
    flush();
    glEnable(GL_SCISSOR_TEST);
    if (w <= 0 || h <= 0) {
        glScissor(0, 0, 0, 0);
        return;
    }
    glScissor(x, screenH_ - (y + h), w, h);
}

void Gpu2dRenderer::clearScissor() {
    flush();
    glDisable(GL_SCISSOR_TEST);
}

void Gpu2dRenderer::drawPrimitives(GLenum mode, const Vertex2D* verts, int count, GLuint tex, bool useTex) {
    if (!ready_ || !verts || count <= 0) return;
    // Limit staging memory even on large menus. Never split a strip or fan.
    if (vertices_.size() + count > 16384) flush();
    const GLint first = static_cast<GLint>(vertices_.size());
    vertices_.insert(vertices_.end(), verts, verts + count);
    const GLuint texture = useTex ? tex : 0;
    if (mode == GL_TRIANGLES && !draws_.empty()) {
        auto& tail = draws_.back();
        if (tail.mode == mode && tail.texture == texture && tail.additive == additive_) {
            tail.count += count;
            return;
        }
    }
    draws_.push_back({mode, texture, first, count, additive_});
}

void Gpu2dRenderer::flush() {
    if (draws_.empty()) return;
    // Replacing the storage once avoids rewriting vertices still in use by the GPU.
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(Vertex2D)),
                 vertices_.data(), GL_STREAM_DRAW);
    glActiveTexture(GL_TEXTURE0);
    GLuint bound = 0;
    int textured = -1;
    bool additive = false;
    for (const auto& draw : draws_) {
        if (draw.additive != additive) {
            additive = draw.additive;
            glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        }
        const int needsTexture = draw.texture != 0;
        if (needsTexture != textured) {
            glUniform1i(locUseTex_, needsTexture);
            textured = needsTexture;
        }
        if (draw.texture && draw.texture != bound) {
            glBindTexture(GL_TEXTURE_2D, draw.texture);
            bound = draw.texture;
        }
        glDrawArrays(draw.mode, draw.first, draw.count);
    }
    if (additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    vertices_.clear();
    draws_.clear();
}

bool Gpu2dRenderer::drawGradientRectV(float x, float y, float w, float h, Color4 top, Color4 bot) {
    if (w <= 0.0f || h <= 0.0f) return false;
    float tr, tg, tb, ta, br, bg, bb, ba;
    fillColor(tr, tg, tb, ta, top);
    fillColor(br, bg, bb, ba, bot);
    Vertex2D q[6] = {
        {x,     y,     0, 0, tr, tg, tb, ta},
        {x + w, y,     0, 0, tr, tg, tb, ta},
        {x,     y + h, 0, 0, br, bg, bb, ba},
        {x + w, y,     0, 0, tr, tg, tb, ta},
        {x + w, y + h, 0, 0, br, bg, bb, ba},
        {x,     y + h, 0, 0, br, bg, bb, ba},
    };
    drawPrimitives(GL_TRIANGLES, q, 6, 0, false);
    return true;
}

void Gpu2dRenderer::drawRadialCircle(float cx, float cy, float radius, Color4 inner, Color4 outer, int segments) {
    if (radius <= 0.0f || segments < 6) return;
    segments = std::min(segments, 64);
    float ir, ig, ib, ia, or_, og, ob, oa;
    fillColor(ir, ig, ib, ia, inner);
    fillColor(or_, og, ob, oa, outer);
    Vertex2D v[66];
    int count = 0;
    v[count++] = {cx, cy, 0, 0, ir, ig, ib, ia};
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i <= segments; ++i) {
        const float ang = kTwoPi * (static_cast<float>(i) / static_cast<float>(segments));
        v[count++] = {cx + std::cos(ang) * radius, cy + std::sin(ang) * radius, 0, 0, or_, og, ob, oa};
    }
    drawPrimitives(GL_TRIANGLE_FAN, v, count, 0, false);
}

void Gpu2dRenderer::drawDashedRing(float cx, float cy, float innerR, float outerR, Color4 c, int dashes) {
    if (outerR <= innerR || dashes < 4) return;
    dashes = std::clamp(dashes, 4, 48);
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    constexpr float kTwoPi = 6.28318530718f;
    const float step = kTwoPi / static_cast<float>(dashes);
    Vertex2D v[6 * 48];
    int n = 0;
    for (int i = 0; i < dashes; ++i) {
        const float a0 = step * static_cast<float>(i);
        const float a1 = a0 + step * 0.52f;
        const float c0 = std::cos(a0), s0 = std::sin(a0);
        const float c1 = std::cos(a1), s1 = std::sin(a1);
        v[n++] = {cx + c0 * outerR, cy + s0 * outerR, 0, 0, r, g, b, a};
        v[n++] = {cx + c1 * outerR, cy + s1 * outerR, 0, 0, r, g, b, a};
        v[n++] = {cx + c0 * innerR, cy + s0 * innerR, 0, 0, r, g, b, a};
        v[n++] = {cx + c1 * outerR, cy + s1 * outerR, 0, 0, r, g, b, a};
        v[n++] = {cx + c1 * innerR, cy + s1 * innerR, 0, 0, r, g, b, a};
        v[n++] = {cx + c0 * innerR, cy + s0 * innerR, 0, 0, r, g, b, a};
    }
    drawPrimitives(GL_TRIANGLES, v, n, 0, false);
}

void Gpu2dRenderer::drawCooldownSweep(float cx, float cy, float radius, float ratio01, Color4 c, int segments) {
    if (radius <= 0.0f || ratio01 <= 0.01f) return;
    const float frac = std::clamp(ratio01, 0.0f, 1.0f);
    segments = std::clamp(segments, 8, 64);
    const int activeSegs = std::max(1, static_cast<int>(std::ceil(frac * static_cast<float>(segments))));
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    Vertex2D v[66];
    int count = 0;
    v[count++] = {cx, cy, 0, 0, r, g, b, a};
    constexpr float kTwoPi = 6.28318530718f;
    const float startAng = -1.57079632679f; // 12 o'clock
    for (int i = 0; i <= activeSegs; ++i) {
        const float t = (i == activeSegs) ? frac : (static_cast<float>(i) / static_cast<float>(segments));
        const float ang = startAng + kTwoPi * t;
        v[count++] = {cx + std::cos(ang) * radius, cy + std::sin(ang) * radius, 0, 0, r, g, b, a};
    }
    drawPrimitives(GL_TRIANGLE_FAN, v, count, 0, false);
}

void Gpu2dRenderer::drawBrassDivider(float x, float y, float w, uint8_t alpha) {
    if (w < 12.0f) return;
    const float mid = x + w * 0.5f;
    drawRect(x, y, w * 0.5f - 4.0f, 1.0f, {148, 125, 91, alpha});
    drawRect(mid + 4.0f, y, w * 0.5f - 4.0f, 1.0f, {148, 125, 91, alpha});
    drawDiamond(mid, y + 0.5f, 3.5f, {242, 194, 88, alpha});
}

void Gpu2dRenderer::drawRivets(float x, float y, float w, float h, float inset, uint8_t alpha) {
    const Color4 outer{94, 67, 30, alpha};
    const Color4 inner{242, 194, 88, alpha};
    const float xs[2] = {x + inset, x + w - inset};
    const float ys[2] = {y + inset, y + h - inset};
    for (float ry : ys) {
        for (float rx : xs) {
            drawCircle(rx, ry, 2.6f, outer, 8);
            drawCircle(rx, ry, 1.5f, inner, 8);
        }
    }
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
    if (w <= 0.0f || h <= 0.0f || t <= 0.0f) return;
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    Vertex2D v[24];
    int n = 0;
    auto pushRect = [&](float rx, float ry, float rw, float rh) {
        v[n++] = {rx,      ry,      0, 0, r, g, b, a};
        v[n++] = {rx + rw, ry,      0, 0, r, g, b, a};
        v[n++] = {rx,      ry + rh, 0, 0, r, g, b, a};
        v[n++] = {rx + rw, ry,      0, 0, r, g, b, a};
        v[n++] = {rx + rw, ry + rh, 0, 0, r, g, b, a};
        v[n++] = {rx,      ry + rh, 0, 0, r, g, b, a};
    };
    pushRect(x, y, w, t);
    pushRect(x, y + h - t, w, t);
    pushRect(x, y, t, h);
    pushRect(x + w - t, y, t, h);
    drawPrimitives(GL_TRIANGLES, v, n, 0, false);
}

void Gpu2dRenderer::drawBevelPanel(float x, float y, float w, float h, Color4 fill, Color4 border, float borderPx) {
    drawRect(x, y, w, h, fill);
    drawBorder(x, y, w, h, borderPx, border);
}

void Gpu2dRenderer::drawDiamond(float x,float y,float s,Color4 c) {
    float a,b,g,r;
    fillColor(r,g,b,a,c);
    Vertex2D v[]={{x,y-s,0,0,r,g,b,a},{x+s,y,0,0,r,g,b,a},
                  {x,y+s,0,0,r,g,b,a},{x-s,y,0,0,r,g,b,a}};
    drawPrimitives(GL_TRIANGLE_FAN,v,4,0,false);
}

void Gpu2dRenderer::drawCircle(float cx, float cy, float radius, Color4 c, int segments) {
    if (radius <= 0.0f || segments < 6) return;
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    segments=std::min(segments,64);
    Vertex2D v[66];
    int count=0;
    v[count++]={cx, cy, 0, 0, r, g, b, a};
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i <= segments; ++i) {
        float ang = kTwoPi * (static_cast<float>(i) / static_cast<float>(segments));
        v[count++]={cx + std::cos(ang) * radius, cy + std::sin(ang) * radius, 0, 0, r, g, b, a};
    }
    drawPrimitives(GL_TRIANGLE_FAN, v,count, 0, false);
}

void Gpu2dRenderer::drawRing(float cx, float cy, float innerR, float outerR, Color4 c, int segments) {
    if (outerR <= innerR || segments < 6) return;
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    segments=std::min(segments,64);
    Vertex2D v[130];
    int count=0;
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i <= segments; ++i) {
        float ang = kTwoPi * (static_cast<float>(i) / static_cast<float>(segments));
        float cs = std::cos(ang), sn = std::sin(ang);
        v[count++]={cx + cs * outerR, cy + sn * outerR, 0, 0, r, g, b, a};
        v[count++]={cx + cs * innerR, cy + sn * innerR, 0, 0, r, g, b, a};
    }
    drawPrimitives(GL_TRIANGLE_STRIP, v,count, 0, false);
}

void Gpu2dRenderer::drawTextureRegion(GLuint tex, int texW, int texH,
                                      float sx, float sy, float sw, float sh,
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
                                             float sx, float sy, float sw, float sh,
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

int Gpu2dRenderer::measureText(std::string_view text, int scale) const {
    return static_cast<int>(text.size())*6*scale;
}

void Gpu2dRenderer::drawText(float x, float y, int scale, std::string_view text, Color4 c) {
    if (scale <= 0) return;
    const float sf = static_cast<float>(scale);
    drawTextScaled(x, y, sf, sf, text, c);
}

void Gpu2dRenderer::drawTextScaled(float x, float y, float scaleX, float scaleY, std::string_view text, Color4 c) {
    if (!ready_ || !fontTex_ || text.empty() || scaleX <= 0.0f || scaleY <= 0.0f) return;
    Vertex2D verts[6*48];
    int count=0;
    float r, g, b, a;
    fillColor(r, g, b, a, c);
    float cx = x;
    const float cw = 5.0f * scaleX;
    const float ch = 8.0f * scaleY;
    constexpr float kInvW = 1.0f / 128.0f;
    constexpr float kInvH = 1.0f / 64.0f;
    for (char chRaw : text) {
        if(count==6*48) {
            drawPrimitives(GL_TRIANGLES,verts,count,fontTex_,true);
            count=0;
        }
        const unsigned char uc = static_cast<unsigned char>(chRaw);
        const int code = (uc < 128u) ? static_cast<int>(uc) : 0x20;
        float sx = static_cast<float>((code % 16) * 8);
        float sy = static_cast<float>((code / 16) * 8);
        float u0 = sx * kInvW;
        float v0 = sy * kInvH;
        float u1 = (sx + 5.0f) * kInvW;
        float v1 = (sy + 8.0f) * kInvH;
        verts[count++]={cx,      y,      u0, v0, r, g, b, a};
        verts[count++]={cx + cw, y,      u1, v0, r, g, b, a};
        verts[count++]={cx,      y + ch, u0, v1, r, g, b, a};
        verts[count++]={cx + cw, y,      u1, v0, r, g, b, a};
        verts[count++]={cx + cw, y + ch, u1, v1, r, g, b, a};
        verts[count++]={cx,      y + ch, u0, v1, r, g, b, a};
        cx += 6.0f * scaleX;
    }
    drawPrimitives(GL_TRIANGLES, verts,count, fontTex_, true);
}

void Gpu2dRenderer::drawTextCentered(float cx, float y, int scale, std::string_view text, Color4 c) {
    float w = static_cast<float>(measureText(text, scale));
    drawText(cx - w * 0.5f, y, scale, text, c);
}

void Gpu2dRenderer::drawTextShadowed(float x, float y, int scale, std::string_view text, Color4 c) {
    float off = (scale >= 3) ? 2.0f : 1.0f;
    drawText(x + off, y + off, scale, text, {10, 7, 5, c.a});
    drawText(x, y, scale, text, c);
}

void Gpu2dRenderer::drawTextCenteredShadowed(float cx, float y, int scale, std::string_view text, Color4 c) {
    float w = static_cast<float>(measureText(text, scale));
    drawTextShadowed(cx - w * 0.5f, y, scale, text, c);
}

} // namespace inotia3::android
