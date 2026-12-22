#include "bitmap_text.hpp"
#include "bitmap_font_data.hpp"

namespace inotia3 {

int BitmapText::measureWidth(const std::string& text, int scale) {
    return measureTextWidth5x8(text, scale);
}

const uint8_t* BitmapText::glyphColumns(char c) {
    return glyphColumns5x8(c);
}

void BitmapText::draw(SDL_Renderer* ren, int x, int y, int scale, const std::string& text,
                      uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!ren || text.empty() || scale <= 0) return;
    SDL_SetRenderDrawColor(ren, r, g, b, a);
    SDL_Rect rects[256];
    int rectCount = 0;
    int cx = x;
    for (char ch : text) {
        const uint8_t* cols = glyphColumns5x8(ch);
        for (int col = 0; col < 5; ++col) {
            uint8_t bits = cols[col];
            if (bits == 0) continue;
            int px = cx + col * scale;
            for (int row = 0; row < 8; ++row) {
                if ((bits >> row) & 1u) {
                    rects[rectCount++] = SDL_Rect{px, y + row * scale, scale, scale};
                    if (rectCount == 256) {
                        SDL_RenderFillRects(ren, rects, rectCount);
                        rectCount = 0;
                    }
                }
            }
        }
        cx += 6 * scale;
    }
    if (rectCount > 0) {
        SDL_RenderFillRects(ren, rects, rectCount);
    }
}

void BitmapText::drawCentered(SDL_Renderer* ren, int cx, int y, int scale, const std::string& text,
                              uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int w = measureWidth(text, scale);
    draw(ren, cx - w / 2, y, scale, text, r, g, b, a);
}

void BitmapText::drawShadowed(SDL_Renderer* ren, int x, int y, int scale, const std::string& text,
                              uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!ren || text.empty() || scale <= 0) return;
    int off = (scale >= 3) ? 2 : 1;
    draw(ren, x + off, y + off, scale, text, 10, 7, 5, a);
    draw(ren, x, y, scale, text, r, g, b, a);
}

void BitmapText::drawCenteredShadowed(SDL_Renderer* ren, int cx, int y, int scale, const std::string& text,
                                      uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int w = measureWidth(text, scale);
    drawShadowed(ren, cx - w / 2, y, scale, text, r, g, b, a);
}

} // namespace inotia3
