#include "image.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <png.h>

namespace bbmission::assets
{

bool writePng(const std::string &path, const Image &img)
{
    if (img.empty())
    {
        return false;
    }
#ifdef _WIN32
    FILE *fp = ::_wfopen(std::filesystem::u8path(path).c_str(), L"wb");
#else
    FILE *fp = std::fopen(path.c_str(), "wb");
#endif
    if (!fp)
    {
        return false;
    }

    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png)
    {
        std::fclose(fp);
        return false;
    }
    png_infop info = png_create_info_struct(png);
    if (!info)
    {
        png_destroy_write_struct(&png, nullptr);
        std::fclose(fp);
        return false;
    }

    if (setjmp(png_jmpbuf(png)))
    {
        png_destroy_write_struct(&png, &info);
        std::fclose(fp);
        return false;
    }

    png_init_io(png, fp);
    png_set_IHDR(png, info, png_uint_32(img.w), png_uint_32(img.h), 8, PNG_COLOR_TYPE_RGBA,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);

    std::vector<png_bytep> rows(size_t(img.h));
    for (int y = 0; y < img.h; ++y)
    {
        rows[size_t(y)] = const_cast<png_bytep>(img.px(0, y));
    }
    png_write_image(png, rows.data());
    png_write_end(png, nullptr);

    png_destroy_write_struct(&png, &info);
    std::fclose(fp);
    return true;
}

SheetLayout sheetLayout(int count, int fw, int fh)
{
    SheetLayout l;
    if (count <= 0)
    {
        return l;
    }
    l.columns = int(std::ceil(std::sqrt(double(count))));
    if (l.columns < 1)
    {
        l.columns = 1;
    }
    l.rows = (count + l.columns - 1) / l.columns;
    l.cellW = fw;
    l.cellH = fh;
    return l;
}

Image composeSheet(const std::vector<Image> &frames, const SheetLayout &layout)
{
    Image out(layout.cellW * layout.columns, layout.cellH * layout.rows);
    for (size_t i = 0; i < frames.size(); ++i)
    {
        const Image &f = frames[i];
        const int cx = layout.cellW * int(i % size_t(layout.columns));
        const int cy = layout.cellH * int(i / size_t(layout.columns));
        for (int y = 0; y < f.h && cy + y < out.h; ++y)
        {
            for (int x = 0; x < f.w && cx + x < out.w; ++x)
            {
                const uint8_t *s = f.px(x, y);
                uint8_t *d = out.px(cx + x, cy + y);
                d[0] = s[0];
                d[1] = s[1];
                d[2] = s[2];
                d[3] = s[3];
            }
        }
    }
    return out;
}

} // namespace bbmission::assets
