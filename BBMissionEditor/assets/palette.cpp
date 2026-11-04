#include "palette.hpp"

#include <algorithm>
#include <cmath>

#include "pe.hpp"
#include "util.hpp"

namespace bbmission::assets
{

const char *const kSeasons[4] = {"SPRING", "SUMMER", "AUTUMN", "WINTER"};
const int kTeamBase[5] = {121, 1, 36, 8, 177};

namespace
{
bool isAnimated(int i)
{
    return i >= kAnimFirst && i < kAnimFirst + kAnimCount;
}
} // namespace

std::map<std::string, Palette> loadPalettes(const std::string &exePath)
{
    PE pe(exePath);
    std::map<std::string, Palette> pals;
    for (const auto &res : pe.resources())
    {
        if (res.path.size() < 2)
        {
            continue;
        }
        if (res.path[0].named || res.path[0].num != 2)
        {
            continue; // RT_BITMAP only
        }
        if (!res.path[1].named)
        {
            continue; // named palettes only
        }
        const auto blob = res.blob;
        if (blob.size() < 40u + 1024u)
        {
            continue;
        }
        const uint32_t hdr = rd32(blob.data());
        if (uint64_t(hdr) + 1024u > blob.size())
        {
            continue;
        }
        Palette pal{};
        for (int i = 0; i < 256; ++i)
        {
            const uint8_t *c = blob.data() + hdr + size_t(i) * 4;
            pal[size_t(i)] = {c[2], c[1], c[0]}; // BGRA -> RGB
        }
        pals[res.path[1].name] = pal;
    }
    return pals;
}

Lut nightLut(const Palette &rgb)
{
    std::vector<int> cand;
    cand.reserve(256 - kAnimCount);
    for (int i = 0; i < 256; ++i)
    {
        if (!isAnimated(i))
        {
            cand.push_back(i);
        }
    }

    Lut lut{};
    for (int i = 0; i < 256; ++i)
    {
        const int sum = int(rgb[size_t(i)][0]) + int(rgb[size_t(i)][1]) + int(rgb[size_t(i)][2]);
        int v = 10 * (sum / 4) / 8;
        v = std::clamp(v, 0, 255);
        long best = -1;
        int bestIdx = cand.front();
        for (int c : cand)
        {
            const auto &p = rgb[size_t(c)];
            const long db = long(p[2]) - v;
            const long dist = long(p[0]) * p[0] + long(p[1]) * p[1] + db * db;
            if (best < 0 || dist < best)
            { // first minimum wins, as numpy.argmin does
                best = dist;
                bestIdx = c;
            }
        }
        lut[size_t(i)] = uint8_t(bestIdx);
    }
    for (int i = 0; i < kAnimCount; ++i)
    {
        lut[size_t(kAnimFirst + i)] = uint8_t(kAnimFirst + i);
    }
    lut[0] = 0;
    return lut;
}

Lut teamRemap(int playerColor)
{
    Lut r{};
    for (int i = 0; i < 256; ++i)
    {
        r[size_t(i)] = uint8_t(i);
    }
    const int base = kTeamBase[((playerColor % 5) + 5) % 5];
    for (int k = 0; k < 7; ++k)
    {
        r[size_t(kTeamBase[0] + k)] = uint8_t(base + k);
    }
    return r;
}

Lut lightingLut(const Lut &table, std::optional<int> transparentKey)
{
    Lut result = table;
    if (transparentKey)
    {
        const int key = *transparentKey;
        if (key >= 0 && key < 256)
        {
            result[size_t(key)] = uint8_t(key);
            for (int i = 0; i < 256; ++i)
            {
                if (result[size_t(i)] == key)
                {
                    result[size_t(i)] = uint8_t(i);
                }
            }
        }
    }
    else
    {
        result[0] = 0;
    }
    return result;
}

Lut shadeLut(const Palette &rgb)
{
    std::vector<int> cand;
    cand.reserve(256 - kAnimCount);
    for (int i = 0; i < 256; ++i)
    {
        if (!isAnimated(i))
        {
            cand.push_back(i);
        }
    }

    Lut out{};
    for (int i = 0; i < 256; ++i)
    {
        const int tr = std::max(int(rgb[size_t(i)][0]) - 32, 0);
        const int tg = std::max(int(rgb[size_t(i)][1]) - 32, 0);
        const int tb = std::max(int(rgb[size_t(i)][2]) - 32, 0);
        long best = -1;
        int bestIdx = cand.front();
        for (int c : cand)
        {
            const auto &p = rgb[size_t(c)];
            const long dr = long(p[0]) - tr, dg = long(p[1]) - tg, db = long(p[2]) - tb;
            const long dist = dr * dr + dg * dg + db * db;
            if (best < 0 || dist < best)
            {
                best = dist;
                bestIdx = c;
            }
        }
        out[size_t(i)] = uint8_t(bestIdx);
    }
    out[0] = 0;
    return out;
}

} // namespace bbmission::assets
