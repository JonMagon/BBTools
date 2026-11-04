#pragma once
// Sprite access on top of video.box: season palette, player colour, night translation.
// Mirrors bbremake/gfx.py (Sprites.frame_indices / Sprites.get) without pygame.
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "box.hpp"
#include "image.hpp"
#include "mfb.hpp"
#include "palette.hpp"

namespace bbmission::assets
{

class Sprites
{
public:
    // Throws std::runtime_error when video.box or beasts.exe cannot be read.
    explicit Sprites(const std::string &gameDir);

    void setTime(int season, bool night);

    int season() const
    {
        return season_;
    }

    bool night() const
    {
        return nightMode_;
    }

    const Palette &palette() const;

    // Season-substituted sheet, or nullptr when absent/malformed.
    const Mfb *mfb(const std::string &name);

    // Decoded palette indices for a frame (night LUT or team remap applied as the native code
    // does).
    bool frameIndices(const std::string &name, int frame, int color, Bytes &out);

    // Frame as RGBA. `keyOut`, when given, receives the transparent index or -1.
    bool rgba(const std::string &name, int frame, int color, Image &out, int *keyOut = nullptr);

    const Box &box() const
    {
        return box_;
    }

    const std::map<std::string, Palette> &palettes() const
    {
        return palettes_;
    }

    static bool isNightFile(const std::string &lowerName);
    // The winter substitution table (fence -> snwfence, gfence -> wgfence, special -> wspecial).
    static std::string winterSubstitute(const std::string &lowerName);

private:
    const Lut &nightTable();

    Box box_;
    std::map<std::string, Palette> palettes_;
    std::unordered_map<std::string, std::unique_ptr<Mfb>> cache_;
    std::optional<Lut> night_;
    int season_ = 0;
    bool nightMode_ = false;
    std::string gameDir_;
};

} // namespace bbmission::assets
