#include "mfb.hpp"

#include <stdexcept>

namespace bbmission::assets
{

namespace
{
constexpr size_t kHeaderSize = 18; // 'MFB' + 3 version digits + 6 x int16
}

bool Mfb::isTileFile(const std::string &lowerName)
{
    return lowerName == "maptile.mfb" || lowerName == "winter.mfb" || lowerName == "hills.mfb";
}

Mfb::Mfb(std::string name, const uint8_t *data, size_t len) : name_(std::move(name))
{
    if (len < kHeaderSize || data[0] != 'M' || data[1] != 'F' || data[2] != 'B')
    {
        throw std::runtime_error("unsupported MFB: " + name_);
    }
    // The version is three ASCII digits, e.g. "101".
    int version = 0;
    for (size_t i = 3; i < 6; ++i)
    {
        if (data[i] < '0' || data[i] > '9')
        {
            throw std::runtime_error("unsupported MFB: " + name_);
        }
        version = version * 10 + (data[i] - '0');
    }
    if (version < 101)
    {
        throw std::runtime_error("unsupported MFB: " + name_);
    }

    const int16_t w = rd16s(data + 6), h = rd16s(data + 8);
    int16_t hx = rd16s(data + 10), hy = rd16s(data + 12);
    const int16_t flags = rd16s(data + 14), n = rd16s(data + 16);
    if (w <= 0 || h <= 0)
    {
        throw std::runtime_error("bad MFB geometry: " + name_);
    }
    // Tile sheets carry zeros in the header: their anchor is the bottom centre.
    if (isTileFile(toLower(name_)))
    {
        hx = int16_t(w / 2);
        hy = h;
    }
    w_ = w;
    h_ = h;
    hx_ = hx;
    hy_ = hy;
    transparent_ = (flags & 1) != 0;
    compressed_ = (flags & 2) != 0;
    night_ = (flags & 4) != 0;

    const size_t frameSize = size_t(w_) * size_t(h_);
    size_t p = kHeaderSize;
    const int count = n > 0 ? n : 0;
    frames_.reserve(size_t(count));
    for (int i = 0; i < count; ++i)
    {
        if (compressed_)
        {
            if (p + 4 > len)
            {
                break;
            }
            const int32_t size = rd32s(data + p);
            p += 4;
            if (size < 0 || p + size_t(size) > len)
            {
                break;
            }
            frames_.push_back(unrleMarker(data + p, size_t(size), frameSize));
            p += size_t(size);
        }
        else
        {
            if (p + frameSize > len)
            {
                break;
            }
            frames_.emplace_back(data + p, data + p + frameSize);
            p += frameSize;
        }
    }
    if (frames_.empty())
    {
        throw std::runtime_error("MFB has no frames: " + name_);
    }
}

std::optional<int> Mfb::key(int i) const
{
    if (!transparent_ || frames_.empty())
    {
        return std::nullopt;
    }
    return int(frame(i).front());
}

} // namespace bbmission::assets
