#include "sprites.hpp"

#include <algorithm>
#include <stdexcept>

namespace bbmission::assets
{

namespace
{
const char *const kNightFiles[] = {"maptile.mfb", "winter.mfb", "roads.mfb"};
} // namespace

bool Sprites::isNightFile(const std::string &lowerName)
{
    for (const char *n : kNightFiles)
    {
        if (lowerName == n)
        {
            return true;
        }
    }
    return false;
}

std::string Sprites::winterSubstitute(const std::string &lowerName)
{
    if (lowerName == "fence.mfb")
    {
        return "snwfence.mfb";
    }
    if (lowerName == "gfence.mfb")
    {
        return "wgfence.mfb";
    }
    if (lowerName == "special.mfb")
    {
        return "wspecial.mfb";
    }
    return lowerName;
}

Sprites::Sprites(const std::string &gameDir)
    : box_(gameDir + "/video.box"), palettes_(loadPalettes(gameDir + "/beasts.exe")),
      gameDir_(gameDir)
{
    if (palettes_.empty())
    {
        throw std::runtime_error("no palettes found in " + gameDir + "/beasts.exe");
    }
}

void Sprites::setTime(int season, bool night)
{
    season_ = std::clamp(season, 0, 3);
    nightMode_ = night;
}

const Palette &Sprites::palette() const
{
    auto it = palettes_.find(kSeasons[season_]);
    if (it == palettes_.end())
    {
        throw std::runtime_error(std::string("palette not found: ") + kSeasons[season_]);
    }
    return it->second;
}

const Lut &Sprites::nightTable()
{
    // LoadPalette builds this once from the base PALETTE resource; seasonal changes do not rebuild
    // it.
    if (!night_)
    {
        auto it = palettes_.find("PALETTE");
        if (it == palettes_.end())
        {
            throw std::runtime_error("base PALETTE resource not found");
        }
        night_ = nightLut(it->second);
    }
    return *night_;
}

const Mfb *Sprites::mfb(const std::string &name)
{
    std::string key = toLower(name);
    if (season_ == 3)
    {
        key = winterSubstitute(key);
    }
    auto it = cache_.find(key);
    if (it != cache_.end())
    {
        return it->second.get();
    }
    std::unique_ptr<Mfb> loaded;
    try
    {
        auto bytes = box_.read(key);
        loaded = std::make_unique<Mfb>(key, bytes.data(), bytes.size());
    }
    catch (const std::exception &)
    {
        loaded.reset(); // absent or malformed: cached as null, as the reference loader does
    }
    const Mfb *raw = loaded.get();
    cache_.emplace(key, std::move(loaded));
    return raw;
}

bool Sprites::frameIndices(const std::string &name, int frame, int color, Bytes &out)
{
    const Mfb *m = mfb(name);
    if (!m || m->frameCount() == 0)
    {
        return false;
    }
    out = m->frame(frame);
    const auto marker = m->key(frame);

    if (m->compressed())
    {
        // DecodeFrame chooses night OR team translation, and only preserves the key.
        Lut table = (nightMode_ && m->night()) ? nightTable() : teamRemap(color);
        if (marker)
        {
            table[size_t(*marker)] = uint8_t(*marker);
        }
        for (uint8_t &v : out)
        {
            v = table[v];
        }
    }
    else if (nightMode_ && (m->night() || isNightFile(toLower(name))))
    {
        const Lut table = lightingLut(nightTable(), marker);
        for (uint8_t &v : out)
        {
            v = table[v];
        }
    }
    return true;
}

bool Sprites::rgba(const std::string &name, int frame, int color, Image &out, int *keyOut)
{
    const Mfb *m = mfb(name);
    if (!m)
    {
        return false;
    }
    Bytes idx;
    if (!frameIndices(name, frame, color, idx))
    {
        return false;
    }

    const auto marker = m->key(frame);
    if (keyOut)
    {
        *keyOut = marker.value_or(-1);
    }

    const Palette &pal = palette();
    out = Image(m->w(), m->h());
    for (int i = 0; i < m->w() * m->h(); ++i)
    {
        const int v = idx[size_t(i)];
        const bool opaque = !m->transparent() || (marker && v != *marker);
        const Rgb &c = pal[size_t(v)];
        uint8_t *p = out.rgba.data() + size_t(i) * 4;
        p[0] = c[0];
        p[1] = c[1];
        p[2] = c[2];
        p[3] = opaque ? 255 : 0;
    }
    return true;
}

} // namespace bbmission::assets
