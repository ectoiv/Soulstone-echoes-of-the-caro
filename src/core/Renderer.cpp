#include "Renderer.h"

#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace gfx {

namespace {

inline uint32_t blendPixel(uint32_t dst, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa) {
    if (sa == 0) return dst;
    if (sa == 255) {
        return 0xFF000000u | (uint32_t(sr) << 16) | (uint32_t(sg) << 8) | uint32_t(sb);
    }
    uint32_t dr = (dst >> 16) & 0xFF;
    uint32_t dg = (dst >> 8) & 0xFF;
    uint32_t db = dst & 0xFF;
    uint32_t inv = 255u - sa;
    uint32_t r = (sr * sa + dr * inv + 127u) / 255u;
    uint32_t g = (sg * sa + dg * inv + 127u) / 255u;
    uint32_t b = (sb * sa + db * inv + 127u) / 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

bool getEncoderClsid(const wchar_t* format, CLSID* outClsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return false;
    std::vector<uint8_t> buf(size);
    auto* info = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    Gdiplus::GetImageEncoders(num, size, info);
    for (UINT i = 0; i < num; ++i) {
        if (wcscmp(info[i].MimeType, format) == 0) {
            *outClsid = info[i].Clsid;
            return true;
        }
    }
    return false;
}

} // namespace

GdiPlusSession::GdiPlusSession() {
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token_, &input, nullptr) == Gdiplus::Ok) {
        started_ = true;
    }
}

GdiPlusSession::~GdiPlusSession() {
    if (started_) {
        Gdiplus::GdiplusShutdown(token_);
        started_ = false;
    }
}

Image LoadImageFile(const std::wstring& path) {
    Image out;
    Gdiplus::Bitmap bmp(path.c_str());
    if (bmp.GetLastStatus() != Gdiplus::Ok) {
        return out;
    }
    int w = static_cast<int>(bmp.GetWidth());
    int h = static_cast<int>(bmp.GetHeight());
    if (w <= 0 || h <= 0) return out;

    Gdiplus::Rect rect(0, 0, w, h);
    Gdiplus::BitmapData data{};
    if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) {
        return out;
    }

    out.width = w;
    out.height = h;
    out.pixels.resize(static_cast<size_t>(w) * h);
    const auto* srcBytes = static_cast<const uint8_t*>(data.Scan0);
    for (int y = 0; y < h; ++y) {
        const uint32_t* row = reinterpret_cast<const uint32_t*>(srcBytes + y * data.Stride);
        std::memcpy(&out.pixels[static_cast<size_t>(y) * w], row, static_cast<size_t>(w) * 4);
    }
    bmp.UnlockBits(&data);
    return out;
}

Image ResizeImageCover(const Image& src, int targetW, int targetH) {
    Image out;
    if (!src.valid() || targetW <= 0 || targetH <= 0) return out;

    // Create a GDI+ Bitmap wrapping a copy of src pixels and use HighQualityBicubic for smooth cover-scaling.
    Gdiplus::Bitmap srcBmp(src.width, src.height, src.width * 4, PixelFormat32bppARGB,
                           const_cast<BYTE*>(reinterpret_cast<const BYTE*>(src.pixels.data())));
    Gdiplus::Bitmap dstBmp(targetW, targetH, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics g(&dstBmp);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        double scaleX = static_cast<double>(targetW) / src.width;
        double scaleY = static_cast<double>(targetH) / src.height;
        double scale = std::max(scaleX, scaleY);

        double drawW = src.width * scale;
        double drawH = src.height * scale;
        double offsetX = (targetW - drawW) * 0.5;
        double offsetY = (targetH - drawH) * 0.5;

        g.DrawImage(&srcBmp,
                    static_cast<Gdiplus::REAL>(offsetX),
                    static_cast<Gdiplus::REAL>(offsetY),
                    static_cast<Gdiplus::REAL>(drawW),
                    static_cast<Gdiplus::REAL>(drawH));
    }

    Gdiplus::Rect rect(0, 0, targetW, targetH);
    Gdiplus::BitmapData data{};
    if (dstBmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) {
        return out;
    }
    out.width = targetW;
    out.height = targetH;
    out.pixels.resize(static_cast<size_t>(targetW) * targetH);
    const auto* srcBytes = static_cast<const uint8_t*>(data.Scan0);
    for (int y = 0; y < targetH; ++y) {
        const uint32_t* row = reinterpret_cast<const uint32_t*>(srcBytes + y * data.Stride);
        std::memcpy(&out.pixels[static_cast<size_t>(y) * targetW], row, static_cast<size_t>(targetW) * 4);
    }
    dstBmp.UnlockBits(&data);
    return out;
}

bool SaveBufferToPNG(const uint32_t* pixels, int width, int height, const std::wstring& path) {
    if (!pixels || width <= 0 || height <= 0) return false;
    CLSID pngClsid{};
    if (!getEncoderClsid(L"image/png", &pngClsid)) return false;

    std::vector<uint32_t> opaqueCopy(static_cast<size_t>(width) * height);
    for (size_t i = 0; i < opaqueCopy.size(); ++i) {
        opaqueCopy[i] = pixels[i] | 0xFF000000u;
    }

    Gdiplus::Bitmap bmp(width, height, width * 4, PixelFormat32bppARGB,
                        reinterpret_cast<BYTE*>(opaqueCopy.data()));
    return bmp.Save(path.c_str(), &pngClsid, nullptr) == Gdiplus::Ok;
}

Canvas::~Canvas() {
    release();
}

void Canvas::release() {
    if (memDC_) {
        if (oldBmp_) {
            SelectObject(memDC_, oldBmp_);
            oldBmp_ = nullptr;
        }
        DeleteDC(memDC_);
        memDC_ = nullptr;
    }
    if (dib_) {
        DeleteObject(dib_);
        dib_ = nullptr;
    }
    pixels_ = nullptr;
    width_ = 0;
    height_ = 0;
}

void Canvas::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == width_ && height == height_ && pixels_ != nullptr) return;

    release();

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height; // Top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC screenDC = GetDC(nullptr);
    memDC_ = CreateCompatibleDC(screenDC);
    void* bits = nullptr;
    dib_ = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDC);

    if (dib_ && memDC_ && bits) {
        oldBmp_ = static_cast<HBITMAP>(SelectObject(memDC_, dib_));
        pixels_ = static_cast<uint32_t*>(bits);
        width_ = width;
        height_ = height;
    }
}

void Canvas::present(HDC hdc) const {
    if (!memDC_ || !hdc || width_ <= 0 || height_ <= 0) return;
    BitBlt(hdc, 0, 0, width_, height_, memDC_, 0, 0, SRCCOPY);
}

void Canvas::presentScaled(HDC hdc, int destW, int destH) const {
    if (!memDC_ || !hdc || width_ <= 0 || height_ <= 0 || destW <= 0 || destH <= 0) return;
    if (destW == width_ && destH == height_) {
        BitBlt(hdc, 0, 0, width_, height_, memDC_, 0, 0, SRCCOPY);
        return;
    }
    // Use crisp nearest-neighbor scaling for exact integer ratios (e.g. 200% on 2K/4K),
    // and smooth HALFTONE filtering for fractional scales (125%, 150%, 175%) so thin glyphs stay even.
    bool exactInteger = (destW % width_ == 0) && (destH % height_ == 0);
    if (exactInteger) {
        SetStretchBltMode(hdc, COLORONCOLOR);
    } else {
        SetStretchBltMode(hdc, HALFTONE);
        SetBrushOrgEx(hdc, 0, 0, nullptr);
    }
    StretchBlt(hdc, 0, 0, destW, destH, memDC_, 0, 0, width_, height_, SRCCOPY);
}

void Canvas::clear(Color color) {
    if (!pixels_) return;
    uint32_t val = color.toARGB() | 0xFF000000u;
    std::fill_n(pixels_, static_cast<size_t>(width_) * height_, val);
}

void Canvas::setPixelAlpha(int x, int y, Color color) {
    if (!pixels_ || x < 0 || y < 0 || x >= width_ || y >= height_) return;
    uint32_t& dst = pixels_[static_cast<size_t>(y) * width_ + x];
    dst = blendPixel(dst, color.r, color.g, color.b, color.a);
}

void Canvas::fillRect(int x, int y, int w, int h, Color color) {
    if (!pixels_ || color.a == 0 || w <= 0 || h <= 0) return;
    int x0 = std::max(0, x);
    int y0 = std::max(0, y);
    int x1 = std::min(width_, x + w);
    int y1 = std::min(height_, y + h);
    if (x0 >= x1 || y0 >= y1) return;

    if (color.a == 255) {
        uint32_t val = color.toARGB();
        for (int py = y0; py < y1; ++py) {
            std::fill_n(pixels_ + static_cast<size_t>(py) * width_ + x0, x1 - x0, val);
        }
    } else {
        for (int py = y0; py < y1; ++py) {
            uint32_t* row = pixels_ + static_cast<size_t>(py) * width_;
            for (int px = x0; px < x1; ++px) {
                row[px] = blendPixel(row[px], color.r, color.g, color.b, color.a);
            }
        }
    }
}

void Canvas::drawRectOutline(int x, int y, int w, int h, int thickness, Color color) {
    if (thickness <= 0 || w <= 0 || h <= 0) return;
    fillRect(x, y, w, thickness, color);
    fillRect(x, y + h - thickness, w, thickness, color);
    fillRect(x, y + thickness, thickness, std::max(0, h - 2 * thickness), color);
    fillRect(x + w - thickness, y + thickness, thickness, std::max(0, h - 2 * thickness), color);
}

void Canvas::drawLine(int x0, int y0, int x1, int y1, int thickness, Color color) {
    int dx = std::abs(x1 - x0);
    int dy = std::abs(y1 - y0);
    int steps = std::max(dx, dy);
    if (steps == 0) {
        fillRect(x0 - thickness / 2, y0 - thickness / 2, thickness, thickness, color);
        return;
    }
    float sx = static_cast<float>(x1 - x0) / steps;
    float sy = static_cast<float>(y1 - y0) / steps;
    float fx = static_cast<float>(x0);
    float fy = static_cast<float>(y0);
    int half = thickness / 2;
    for (int i = 0; i <= steps; ++i) {
        fillRect(static_cast<int>(std::round(fx)) - half,
                 static_cast<int>(std::round(fy)) - half,
                 thickness, thickness, color);
        fx += sx;
        fy += sy;
    }
}

void Canvas::drawMinecraftPanel(int x, int y, int w, int h, bool darkTheme) {
    if (darkTheme) {
        // Semi-transparent obsidian/slate Minecraft UI panel with crisp pixel bevel
        fillRect(x, y, w, h, Color{16, 16, 22, 224});
        // Outer black frame
        drawRectOutline(x, y, w, h, 2, Color{0, 0, 0, 240});
        // Inner top/left highlight
        fillRect(x + 2, y + 2, w - 4, 2, Color{120, 120, 138, 170});
        fillRect(x + 2, y + 2, 2, h - 4, Color{120, 120, 138, 170});
        // Inner bottom/right shadow
        fillRect(x + 2, y + h - 4, w - 4, 2, Color{42, 42, 54, 200});
        fillRect(x + w - 4, y + 2, 2, h - 4, Color{42, 42, 54, 200});
    } else {
        // Classic light gray Minecraft inventory stone panel (#C6C6C6)
        fillRect(x, y, w, h, Color{198, 198, 198, 250});
        drawRectOutline(x, y, w, h, 2, Color{0, 0, 0, 255});
        fillRect(x + 2, y + 2, w - 6, 3, Color{255, 255, 255, 255});
        fillRect(x + 2, y + 2, 3, h - 6, Color{255, 255, 255, 255});
        fillRect(x + 4, y + h - 5, w - 6, 3, Color{85, 85, 85, 255});
        fillRect(x + w - 5, y + 4, 3, h - 6, Color{85, 85, 85, 255});
    }
}

void Canvas::drawTooltipBox(int x, int y, int w, int h) {
    // Classic Minecraft tooltip: deep dark purple background + vibrant purple inner bevel
    fillRect(x + 2, y, w - 4, h, Color{16, 0, 16, 242});
    fillRect(x, y + 2, w, h - 4, Color{16, 0, 16, 242});
    // Purple inner frame
    fillRect(x + 2, y + 2, w - 4, 2, Color{80, 0, 255, 200});
    fillRect(x + 2, y + h - 4, w - 4, 2, Color{40, 0, 127, 200});
    fillRect(x + 2, y + 2, 2, h - 4, Color{64, 0, 200, 200});
    fillRect(x + w - 4, y + 2, 2, h - 4, Color{64, 0, 200, 200});
}

void Canvas::blitOpaque(const Image& img, int dx, int dy) {
    if (!pixels_ || !img.valid()) return;
    int x0 = std::max(0, dx);
    int y0 = std::max(0, dy);
    int x1 = std::min(width_, dx + img.width);
    int y1 = std::min(height_, dy + img.height);
    if (x0 >= x1 || y0 >= y1) return;

    int copyW = x1 - x0;
    int sx0 = x0 - dx;
    for (int py = y0; py < y1; ++py) {
        int sy = py - dy;
        std::memcpy(pixels_ + static_cast<size_t>(py) * width_ + x0,
                    img.pixels.data() + static_cast<size_t>(sy) * img.width + sx0,
                    static_cast<size_t>(copyW) * 4);
    }
}

void Canvas::blitNearest(const Image& img,
                         int sx, int sy, int sw, int sh,
                         int dx, int dy, int dw, int dh,
                         uint8_t opacity) {
    if (!pixels_ || !img.valid() || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || opacity == 0) return;

    int x0 = std::max(0, dx);
    int y0 = std::max(0, dy);
    int x1 = std::min(width_, dx + dw);
    int y1 = std::min(height_, dy + dh);
    if (x0 >= x1 || y0 >= y1) return;

    for (int py = y0; py < y1; ++py) {
        int srcY = sy + ((py - dy) * sh) / dh;
        if (srcY < 0 || srcY >= img.height) continue;
        const uint32_t* srcRow = img.pixels.data() + static_cast<size_t>(srcY) * img.width;
        uint32_t* dstRow = pixels_ + static_cast<size_t>(py) * width_;
        for (int px = x0; px < x1; ++px) {
            int srcX = sx + ((px - dx) * sw) / dw;
            if (srcX < 0 || srcX >= img.width) continue;
            uint32_t sp = srcRow[srcX];
            uint8_t sa = static_cast<uint8_t>((sp >> 24) & 0xFF);
            if (sa == 0) continue;
            if (opacity < 255) {
                sa = static_cast<uint8_t>((sa * opacity + 127) / 255);
                if (sa == 0) continue;
            }
            uint8_t sr = static_cast<uint8_t>((sp >> 16) & 0xFF);
            uint8_t sg = static_cast<uint8_t>((sp >> 8) & 0xFF);
            uint8_t sb = static_cast<uint8_t>(sp & 0xFF);
            dstRow[px] = blendPixel(dstRow[px], sr, sg, sb, sa);
        }
    }
}

void Canvas::blitNearestFull(const Image& img, int dx, int dy, int dw, int dh, uint8_t opacity) {
    blitNearest(img, 0, 0, img.width, img.height, dx, dy, dw, dh, opacity);
}

void Canvas::blitTintedNearest(const Image& img,
                               int sx, int sy, int sw, int sh,
                               int dx, int dy, int scale,
                               Color tint) {
    if (!pixels_ || !img.valid() || scale <= 0 || tint.a == 0) return;

    int dw = sw * scale;
    int dh = sh * scale;
    int x0 = std::max(0, dx);
    int y0 = std::max(0, dy);
    int x1 = std::min(width_, dx + dw);
    int y1 = std::min(height_, dy + dh);
    if (x0 >= x1 || y0 >= y1) return;

    for (int py = y0; py < y1; ++py) {
        int srcY = sy + (py - dy) / scale;
        if (srcY < 0 || srcY >= img.height) continue;
        const uint32_t* srcRow = img.pixels.data() + static_cast<size_t>(srcY) * img.width;
        uint32_t* dstRow = pixels_ + static_cast<size_t>(py) * width_;
        for (int px = x0; px < x1; ++px) {
            int srcX = sx + (px - dx) / scale;
            if (srcX < 0 || srcX >= img.width) continue;
            uint32_t sp = srcRow[srcX];
            uint8_t sa = static_cast<uint8_t>((sp >> 24) & 0xFF);
            if (sa == 0) continue;

            uint8_t sr = static_cast<uint8_t>((((sp >> 16) & 0xFF) * tint.r + 127) / 255);
            uint8_t sg = static_cast<uint8_t>((((sp >> 8) & 0xFF) * tint.g + 127) / 255);
            uint8_t sb = static_cast<uint8_t>(((sp & 0xFF) * tint.b + 127) / 255);
            uint8_t finalA = static_cast<uint8_t>((sa * tint.a + 127) / 255);
            dstRow[px] = blendPixel(dstRow[px], sr, sg, sb, finalA);
        }
    }
}

void Canvas::drawButtonTexture(const Image& btnTex, int dx, int dy, int dw, int dh, int borderScale) {
    if (!btnTex.valid() || dw <= 0 || dh <= 0) return;
    // Minecraft button texture is 200x20 with crisp 3px left/right/top/bottom bevel borders.
    const int bSrc = 3;
    int bDst = std::min(bSrc * borderScale, std::min(dw / 3, dh / 3));
    if (bDst < 1) bDst = 1;

    int sw = btnTex.width;
    int sh = btnTex.height;
    int midSrcW = sw - 2 * bSrc;
    int midSrcH = sh - 2 * bSrc;
    int midDstW = dw - 2 * bDst;
    int midDstH = dh - 2 * bDst;

    // 4 corners
    blitNearest(btnTex, 0, 0, bSrc, bSrc, dx, dy, bDst, bDst);
    blitNearest(btnTex, sw - bSrc, 0, bSrc, bSrc, dx + dw - bDst, dy, bDst, bDst);
    blitNearest(btnTex, 0, sh - bSrc, bSrc, bSrc, dx, dy + dh - bDst, bDst, bDst);
    blitNearest(btnTex, sw - bSrc, sh - bSrc, bSrc, bSrc, dx + dw - bDst, dy + dh - bDst, bDst, bDst);

    // 4 edges
    blitNearest(btnTex, bSrc, 0, midSrcW, bSrc, dx + bDst, dy, midDstW, bDst);
    blitNearest(btnTex, bSrc, sh - bSrc, midSrcW, bSrc, dx + bDst, dy + dh - bDst, midDstW, bDst);
    blitNearest(btnTex, 0, bSrc, bSrc, midSrcH, dx, dy + bDst, bDst, midDstH);
    blitNearest(btnTex, sw - bSrc, bSrc, bSrc, midSrcH, dx + dw - bDst, dy + bDst, bDst, midDstH);

    // Center fill
    blitNearest(btnTex, bSrc, bSrc, midSrcW, midSrcH, dx + bDst, dy + bDst, midDstW, midDstH);
}

} // namespace gfx
