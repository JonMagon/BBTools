#pragma once
// Shared primitives: little-endian reads, the two RLE variants the game uses, file IO.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bbmission::assets
{

using Bytes = std::vector<uint8_t>;

// File and directory paths use UTF-8 on every platform.
std::optional<Bytes> readFile(const std::string &path);
bool writeFile(const std::string &path, const void *data, size_t size);
bool makeDirs(const std::string &path);

inline uint16_t rd16(const uint8_t *p)
{
    return uint16_t(p[0]) | uint16_t(p[1]) << 8;
}

inline int16_t rd16s(const uint8_t *p)
{
    return int16_t(rd16(p));
}

inline uint32_t rd32(const uint8_t *p)
{
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

inline int32_t rd32s(const uint8_t *p)
{
    return int32_t(rd32(p));
}

inline void wr16(uint8_t *p, uint16_t v)
{
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
}

inline void wr32(uint8_t *p, uint32_t v)
{
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
    p[2] = uint8_t(v >> 16);
    p[3] = uint8_t(v >> 24);
}

// Zero-run RLE of .MIS: a nonzero byte is literal, a 0 byte is followed by a count of zeros.
// The write cursor keeps advancing past `size` (the output is clipped), matching the native reader.
Bytes unrle0(const uint8_t *src, size_t srcLen, size_t size);

// Marker RLE of .MFB frames: raw[0] is the marker, "marker N" means N marker pixels.
// Short output is padded with the marker, not with zero.
Bytes unrleMarker(const uint8_t *raw, size_t rawLen, size_t size);

std::string toLower(std::string s);
std::string base64Encode(const uint8_t *data, size_t n);
std::string toHex(const uint8_t *data, size_t n);
uint32_t crc32Of(const uint8_t *data, size_t n); // zlib crc32, for parity dumps

} // namespace bbmission::assets
