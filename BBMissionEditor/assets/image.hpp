#pragma once
// RGBA8 images and PNG output through libpng.
#include <cstdint>
#include <string>
#include <vector>

namespace bbmission::assets
{

struct Image
{
    int w = 0, h = 0;
    std::vector<uint8_t> rgba; // 4 bytes per pixel, row-major, top-down

    Image() = default;

    Image(int width, int height) : w(width), h(height), rgba(size_t(width) * size_t(height) * 4, 0)
    {
    }

    uint8_t *px(int x, int y)
    {
        return rgba.data() + (size_t(y) * size_t(w) + size_t(x)) * 4;
    }

    const uint8_t *px(int x, int y) const
    {
        return rgba.data() + (size_t(y) * size_t(w) + size_t(x)) * 4;
    }

    void set(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
    {
        uint8_t *p = px(x, y);
        p[0] = r;
        p[1] = g;
        p[2] = b;
        p[3] = a;
    }

    bool empty() const
    {
        return w <= 0 || h <= 0;
    }
};

bool writePng(const std::string &path, const Image &img);

// Lay `count` frames of (fw x fh) out in a grid of `columns`, each cell padded to (cw x ch) and
// offset by (ox, oy) inside its cell. Used for spritesheet atlases.
struct SheetLayout
{
    int columns = 1, rows = 1, cellW = 0, cellH = 0;
};

SheetLayout sheetLayout(int count, int fw, int fh);
Image composeSheet(const std::vector<Image> &frames, const SheetLayout &layout);

} // namespace bbmission::assets
