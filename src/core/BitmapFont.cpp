#include "BitmapFont.h"

#include <algorithm>
#include <sstream>

namespace gfx {

bool BitmapFont::load(const std::wstring& asciiPngPath) {
    sheet_ = LoadImageFile(asciiPngPath);
    if (!sheet_.valid()) return false;

    cellW_ = sheet_.width / 16;
    cellH_ = sheet_.height / 16;
    if (cellW_ <= 0 || cellH_ <= 0) return false;

    for (int code = 0; code < 256; ++code) {
        if (code == ' ') {
            advance_[code] = std::max(3, cellW_ / 2);
            continue;
        }
        int gx = (code % 16) * cellW_;
        int gy = (code / 16) * cellH_;
        int maxCol = -1;
        for (int dy = 0; dy < cellH_; ++dy) {
            for (int dx = 0; dx < cellW_; ++dx) {
                uint32_t px = sheet_.pixels[static_cast<size_t>(gy + dy) * sheet_.width + (gx + dx)];
                uint8_t a = static_cast<uint8_t>((px >> 24) & 0xFF);
                if (a > 16) {
                    maxCol = std::max(maxCol, dx);
                }
            }
        }
        if (maxCol < 0) {
            advance_[code] = std::max(3, cellW_ / 2);
        } else {
            // Rightmost opaque pixel + 1 pixel of width + 1 pixel inter-glyph spacing (Minecraft Mojangles rule)
            advance_[code] = maxCol + 2;
        }
    }
    return true;
}

int BitmapFont::glyphAdvance(unsigned char ch) const {
    return advance_[ch];
}

int BitmapFont::measureWidth(const std::string& text, int scale) const {
    if (!valid() || text.empty() || scale <= 0) return 0;
    int total = 0;
    for (unsigned char ch : text) {
        total += advance_[ch] * scale;
    }
    // Trim trailing 1px inter-glyph gap so centering is pixel-exact
    return std::max(0, total - scale);
}

void BitmapFont::drawText(Canvas& canvas, const std::string& text, int x, int y,
                          int scale, Color color, bool shadow) const {
    if (!valid() || text.empty() || scale <= 0) return;

    Color shadowColor = color.darkened(0.25f);
    int curX = x;
    for (unsigned char ch : text) {
        if (ch != ' ') {
            int gx = (ch % 16) * cellW_;
            int gy = (ch / 16) * cellH_;
            if (shadow) {
                canvas.blitTintedNearest(sheet_, gx, gy, cellW_, cellH_,
                                         curX + scale, y + scale, scale, shadowColor);
            }
            canvas.blitTintedNearest(sheet_, gx, gy, cellW_, cellH_,
                                     curX, y, scale, color);
        }
        curX += advance_[ch] * scale;
    }
}

void BitmapFont::drawTextCentered(Canvas& canvas, const std::string& text, int centerX, int y,
                                  int scale, Color color, bool shadow) const {
    int w = measureWidth(text, scale);
    drawText(canvas, text, centerX - w / 2, y, scale, color, shadow);
}

void BitmapFont::drawTextRight(Canvas& canvas, const std::string& text, int rightX, int y,
                               int scale, Color color, bool shadow) const {
    int w = measureWidth(text, scale);
    drawText(canvas, text, rightX - w, y, scale, color, shadow);
}

std::vector<std::string> BitmapFont::wrapText(const std::string& text, int maxPixelWidth, int scale) const {
    std::vector<std::string> lines;
    if (text.empty()) {
        lines.emplace_back("");
        return lines;
    }

    std::istringstream paraStream(text);
    std::string paragraph;
    while (std::getline(paraStream, paragraph)) {
        if (paragraph.empty()) {
            lines.emplace_back("");
            continue;
        }
        std::istringstream wordStream(paragraph);
        std::string word;
        std::string currentLine;
        while (wordStream >> word) {
            std::string candidate = currentLine.empty() ? word : (currentLine + " " + word);
            if (!currentLine.empty() && measureWidth(candidate, scale) > maxPixelWidth) {
                lines.push_back(currentLine);
                currentLine = word;
            } else {
                currentLine = candidate;
            }
        }
        if (!currentLine.empty()) {
            lines.push_back(currentLine);
        }
    }
    return lines;
}

} // namespace gfx
//commit test number dsadsadsadsadas
