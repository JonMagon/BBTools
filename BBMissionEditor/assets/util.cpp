#include "util.hpp"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <zlib.h>

namespace bbmission::assets
{

std::optional<Bytes> readFile(const std::string &path)
{
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    if (!f)
    {
        return std::nullopt;
    }
    f.seekg(0, std::ios::end);
    auto n = f.tellg();
    if (n < 0)
    {
        return std::nullopt;
    }
    f.seekg(0, std::ios::beg);
    Bytes out(static_cast<size_t>(
        n)); // parentheses, not braces: braces would build a 1-element init list
    if (n && !f.read(reinterpret_cast<char *>(out.data()), std::streamsize(n)))
    {
        return std::nullopt;
    }
    return out;
}

bool writeFile(const std::string &path, const void *data, size_t size)
{
    const auto p = std::filesystem::u8path(path);
    if (p.has_parent_path())
    {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f)
    {
        return false;
    }
    if (size)
    {
        f.write(static_cast<const char *>(data), std::streamsize(size));
    }
    return bool(f);
}

bool makeDirs(const std::string &path)
{
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(path), ec);
    return !ec;
}

Bytes unrle0(const uint8_t *src, size_t srcLen, size_t size)
{
    Bytes d(size, 0);
    size_t j = 0, k = 0;
    while (j < srcLen)
    {
        uint8_t t = src[j++];
        if (t)
        {
            if (k < size)
            {
                d[k] = t;
            }
            ++k;
        }
        else
        {
            if (j >= srcLen)
            {
                break;
            }
            size_t n = src[j++];
            k = k + n < size ? k + n : size;
        }
    }
    return d;
}

Bytes unrleMarker(const uint8_t *raw, size_t rawLen, size_t size)
{
    Bytes out;
    if (!rawLen)
    {
        out.assign(size, 0);
        return out;
    }
    const uint8_t marker = raw[0];
    out.reserve(size);
    size_t i = 0;
    while (i < rawLen && out.size() < size)
    {
        if (raw[i] == marker)
        {
            if (i + 1 >= rawLen)
            {
                break;
            }
            size_t n = raw[i + 1];
            i += 2;
            for (size_t t = 0; t < n && out.size() < size; ++t)
            {
                out.push_back(marker);
            }
        }
        else
        {
            out.push_back(raw[i++]);
        }
    }
    if (out.size() < size)
    {
        out.resize(size, marker);
    }
    return out;
}

std::string toLower(std::string s)
{
    for (char &c : s)
    {
        c = char(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string base64Encode(const uint8_t *data, size_t n)
{
    static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((n + 2) / 3) * 4);
    for (size_t i = 0; i < n; i += 3)
    {
        uint32_t v = uint32_t(data[i]) << 16;
        if (i + 1 < n)
        {
            v |= uint32_t(data[i + 1]) << 8;
        }
        if (i + 2 < n)
        {
            v |= uint32_t(data[i + 2]);
        }
        out.push_back(T[(v >> 18) & 63]);
        out.push_back(T[(v >> 12) & 63]);
        out.push_back(i + 1 < n ? T[(v >> 6) & 63] : '=');
        out.push_back(i + 2 < n ? T[v & 63] : '=');
    }
    return out;
}

uint32_t crc32Of(const uint8_t *data, size_t n)
{
    return uint32_t(crc32(crc32(0L, Z_NULL, 0), data, uInt(n)));
}

std::string toHex(const uint8_t *data, size_t n)
{
    static const char *D = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i)
    {
        out.push_back(D[data[i] >> 4]);
        out.push_back(D[data[i] & 15]);
    }
    return out;
}

} // namespace bbmission::assets
