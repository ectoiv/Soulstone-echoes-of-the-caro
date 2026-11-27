#pragma once

#include "Renderer.h"
#include <array>
#include <string>
#include <vector>

namespace gfx {

// Renders text using the Minecraft Mojangles bitmap font sheet (ascii.png: 16x16 grid of 8x8 glyphs).
class BitmapFont {
public:
    bool load(const std::wstring& asciiPngPath);
    bool valid() const { return sheet_.valid(); }

    int glyphAdvance(unsigned char ch) const;
    int measureWidth(const std::string& text, int scale) const;
    int lineHeight(int scale) const { return 8 * scale; }

    void drawText(Canvas& canvas, const std::string& text, int x, int y,
                  int scale, Color color, bool shadow = true) const;

    void drawTextCentered(Canvas& canvas, const std::string& text, int centerX, int y,
                          int scale, Color color, bool shadow = true) const;

    void drawTextRight(Canvas& canvas, const std::string& text, int rightX, int y,
                       int scale, Color color, bool shadow = true) const;

    // Word-wraps text into lines that fit within maxPixelWidth at the given integer scale.
    std::vector<std::string> wrapText(const std::string& text, int maxPixelWidth, int scale) const;

private:
    Image sheet_;
    int cellW_ = 8;
    int cellH_ = 8;
    std::array<int, 256> advance_{};
};

} // namespace gfx
