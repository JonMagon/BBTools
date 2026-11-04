#pragma once
// Texture byte -> spritesheet frame, and the isometric projection. Port of bbremake/render.py.
#include <cstdint>

namespace bbmission::assets
{

constexpr int kTileW = 78;  // Renderer.TILE_W
constexpr int kTileH = 40;  // Renderer.TILE_H
constexpr int kElevPx = 11; // Renderer.ELEV_PX: pixel lift per elevation step

struct TileRef
{
    const char *mfb = nullptr;
    int frame = 0;

    bool valid() const
    {
        return mfb != nullptr;
    }
};

// Renderer.tile_sprite: the authoritative texture -> (file, frame) table.
TileRef tileSprite(uint8_t tex, int season);

// Roads are a separate overlay: 0 and 17 mean "no road", otherwise frame = road - 1 of roads.mfb.
TileRef roadSprite(uint8_t road);

inline int isoX(int x, int y)
{
    return (x - y) * (kTileW / 2);
}

inline int isoY(int x, int y)
{
    return (x + y) * (kTileH / 2);
}

} // namespace bbmission::assets
