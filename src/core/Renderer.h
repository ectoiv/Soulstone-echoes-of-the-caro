#pragma once

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace gfx {

struct Color {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
    uint8_t a = 255;

    constexpr uint32_t toARGB() const {
        return (uint32_t(a) << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
    }

    static constexpr Color fromHex(uint32_t rgb, uint8_t alpha = 255) {
        return Color{
            static_cast<uint8_t>((rgb >> 16) & 0xFF),
            static_cast<uint8_t>((rgb >> 8) & 0xFF),
            static_cast<uint8_t>(rgb & 0xFF),
            alpha
        };
    }

    constexpr Color withAlpha(uint8_t alpha) const {
        return Color{r, g, b, alpha};
    }

    constexpr Color darkened(float factor) const {
        return Color{
            static_cast<uint8_t>(r * factor),
            static_cast<uint8_t>(g * factor),
            static_cast<uint8_t>(b * factor),
            a
        };
    }
};

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

struct Image {
    int width = 0;
    int height = 0;
    // Pixels stored in 0xAARRGGBB (little-endian BGRA memory order matching Win32 DIB)
    std::vector<uint32_t> pixels;

    bool valid() const { return width > 0 && height > 0 && !pixels.empty(); }
};

class GdiPlusSession {
public:
    GdiPlusSession();
    ~GdiPlusSession();
    bool ok() const { return started_; }
private:
    ULONG_PTR token_ = 0;
    bool started_ = false;
};

// Loads a PNG/JPG/BMP image into a 32-bit ARGB pixel buffer via GDI+.
Image LoadImageFile(const std::wstring& path);

// Resizes an image using high-quality bicubic filtering with "cover" aspect crop.
Image ResizeImageCover(const Image& src, int targetW, int targetH);

// Saves a 32-bit ARGB buffer to a PNG file (useful for screenshots and visual tests).
bool SaveBufferToPNG(const uint32_t* pixels, int width, int height, const std::wstring& path);

class Canvas {
public:
    Canvas() = default;
    ~Canvas();

    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    void resize(int width, int height);
    int width() const { return width_; }
    int height() const { return height_; }
    uint32_t* data() { return pixels_; }
    const uint32_t* data() const { return pixels_; }

    // Presents the DIB framebuffer to the target window DC (1:1 BitBlt or scaled StretchBlt).
    void present(HDC hdc) const;
    void presentScaled(HDC hdc, int destW, int destH) const;

    void clear(Color color);
    void setPixelAlpha(int x, int y, Color color);
    void fillRect(int x, int y, int w, int h, Color color);
    void drawRectOutline(int x, int y, int w, int h, int thickness, Color color);
    void drawLine(int x0, int y0, int x1, int y1, int thickness, Color color);

    // Draws a classic Minecraft-style beveled stone/dark UI panel.
    void drawMinecraftPanel(int x, int y, int w, int h, bool darkTheme = true);

    // Draws an authentic Minecraft item hover tooltip box (dark purple-framed box).
    void drawTooltipBox(int x, int y, int w, int h);

    // Fast opaque copy (ideal for pre-scaled background).
    void blitOpaque(const Image& img, int dx, int dy);

    // Pixel-perfect nearest-neighbor sprite blitting with alpha blending and optional opacity.
    void blitNearest(const Image& img,
                     int sx, int sy, int sw, int sh,
                     int dx, int dy, int dw, int dh,
                     uint8_t opacity = 255);

    void blitNearestFull(const Image& img, int dx, int dy, int dw, int dh, uint8_t opacity = 255);

    // Pixel-exact tinted nearest-neighbor blit (used for white Mojangles ascii.png glyphs).
    void blitTintedNearest(const Image& img,
                           int sx, int sy, int sw, int sh,
                           int dx, int dy, int scale,
                           Color tint);

    // Draws button.png / button_highlighted.png using horizontal 3-slice so borders stay crisp.
    void drawButtonTexture(const Image& btnTex, int dx, int dy, int dw, int dh, int borderScale = 2);

private:
    void release();

    HDC memDC_ = nullptr;
    HBITMAP dib_ = nullptr;
    HBITMAP oldBmp_ = nullptr;
    uint32_t* pixels_ = nullptr;
    int width_ = 0;
    int height_ = 0;
};

} // namespace gfx
