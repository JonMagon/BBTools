#include "pe.hpp"

#include <stdexcept>

namespace bbmission::assets
{

PE::PE(const std::string &path)
{
    auto bytes = readFile(path);
    if (!bytes)
    {
        throw std::runtime_error("cannot read PE file: " + path);
    }
    data_ = std::move(*bytes);
    const uint8_t *d = data_.data();
    if (data_.size() < 0x40 || d[0] != 'M' || d[1] != 'Z')
    {
        throw std::runtime_error("not a PE file: " + path);
    }

    const uint32_t pe = rd32(d + 0x3C);
    if (pe + 24 + 112 > data_.size())
    {
        throw std::runtime_error("truncated PE header: " + path);
    }
    const uint16_t nsec = rd16(d + pe + 6);
    const uint16_t optSize = rd16(d + pe + 20);
    imageBase_ = rd32(d + pe + 24 + 28);
    // DataDirectory[2] = resource table: optional header + 96, each entry is 8 bytes.
    const uint32_t dirAt = pe + 24 + 96 + 2 * 8;
    if (dirAt + 8 > data_.size())
    {
        throw std::runtime_error("truncated PE data directories: " + path);
    }
    const uint32_t rsrcRva = rd32(d + dirAt);
    const uint32_t rsrcSize = rd32(d + dirAt + 4);
    (void)rsrcSize;

    const uint32_t sec0 = pe + 24 + optSize;
    for (uint16_t i = 0; i < nsec; ++i)
    {
        const uint32_t o = sec0 + 40u * i;
        if (o + 24 > data_.size())
        {
            break;
        }
        const uint32_t vsize = rd32(d + o + 8), va = rd32(d + o + 12);
        const uint32_t rawsz = rd32(d + o + 16), rawoff = rd32(d + o + 20);
        sections_.emplace_back(va, vsize > rawsz ? vsize : rawsz, rawoff);
    }

    if (!rsrcRva)
    {
        return;
    }
    const uint32_t base = rvaToOff(rsrcRva);
    std::vector<ResId> resPath;
    walk(base, 0, resPath);
}

uint32_t PE::rvaToOff(uint32_t rva) const
{
    for (const auto &[va, size, off] : sections_)
    {
        if (rva >= va && rva < va + size)
        {
            return rva - va + off;
        }
    }
    throw std::runtime_error("RVA outside every section: " + std::to_string(rva));
}

std::string PE::resName(uint32_t base, uint32_t off) const
{
    const uint32_t p = base + (off & 0x7FFFFFFF);
    if (p + 2 > data_.size())
    {
        return {};
    }
    const uint16_t n = rd16(data_.data() + p);
    if (p + 2 + 2u * n > data_.size())
    {
        return {};
    }
    std::string out;
    out.reserve(n);
    for (uint16_t i = 0; i < n; ++i)
    {
        // Resource names here are ASCII in practice; keep the low byte.
        out.push_back(char(data_[p + 2 + 2u * i]));
    }
    return out;
}

void PE::walk(uint32_t base, uint32_t off, std::vector<ResId> &path)
{
    if (path.size() >= 4)
    {
        return; // the tree is type/name/language; guard against loops
    }
    if (base + off + 16 > data_.size())
    {
        return;
    }
    const uint8_t *d = data_.data();
    const uint16_t named = rd16(d + base + off + 12);
    const uint16_t ids = rd16(d + base + off + 14);
    const uint32_t total = uint32_t(named) + ids;
    for (uint32_t k = 0; k < total; ++k)
    {
        const uint32_t at = base + off + 16 + 8 * k;
        if (at + 8 > data_.size())
        {
            break;
        }
        const uint32_t nm = rd32(d + at), tgt = rd32(d + at + 4);
        ResId key;
        if (nm & 0x80000000u)
        {
            key.named = true;
            key.name = resName(base, nm);
        }
        else
        {
            key.num = nm;
        }
        path.push_back(key);
        if (tgt & 0x80000000u)
        {
            walk(base, tgt & 0x7FFFFFFF, path);
        }
        else
        {
            if (base + tgt + 8 <= data_.size())
            {
                const uint32_t rva = rd32(d + base + tgt), size = rd32(d + base + tgt + 4);
                const uint32_t o = rvaToOff(rva);
                if (o + size <= data_.size())
                {
                    resources_.push_back({path, std::span<const uint8_t>(d + o, size)});
                }
            }
        }
        path.pop_back();
    }
}

} // namespace bbmission::assets
