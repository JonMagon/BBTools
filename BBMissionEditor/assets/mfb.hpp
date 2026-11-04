#pragma once
// MFB spritesheets: 'MFB' + version (3 ASCII digits), then w, h, hotspot x, y, flags, frame count
// as 6 little-endian int16 at offset 6; frames start at offset 18.
//   flags & 1  the frame's first pixel is the transparent colour
//   flags & 2  frames are marker-RLE compressed
//   flags & 4  the sprite is darkened at night
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "util.hpp"

namespace bbmission::assets
{

class Mfb
{
public:
    // Throws std::runtime_error when the header is missing or the version is unsupported.
    Mfb(std::string name, const uint8_t *data, size_t len);

    const std::string &name() const
    {
        return name_;
    }

    int w() const
    {
        return w_;
    }

    int h() const
    {
        return h_;
    }

    int hx() const
    {
        return hx_;
    }

    int hy() const
    {
        return hy_;
    }

    bool transparent() const
    {
        return transparent_;
    }

    bool compressed() const
    {
        return compressed_;
    }

    bool night() const
    {
        return night_;
    }

    int frameCount() const
    {
        return int(frames_.size());
    }

    const Bytes &frame(int i) const
    {
        return frames_[size_t(i % int(frames_.size()))];
    }

    // Transparent palette index of a frame (its first pixel), or nullopt when the sheet is opaque.
    std::optional<int> key(int i) const;

    static bool isTileFile(const std::string &lowerName);

private:
    std::string name_;
    int w_ = 0, h_ = 0, hx_ = 0, hy_ = 0;
    bool transparent_ = false, compressed_ = false, night_ = false;
    std::vector<Bytes> frames_;
};

} // namespace bbmission::assets
