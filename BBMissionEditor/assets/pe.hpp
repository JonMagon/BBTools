#pragma once
// Minimal PE reader: sections and the resource tree. The palettes live in BEASTS.EXE as
// RT_BITMAP resources named SPRING, SUMMER, AUTUMN, WINTER and PALETTE.
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "util.hpp"

namespace bbmission::assets
{

class PE
{
public:
    // One level of a resource path is either a number or a UTF-16 name.
    struct ResId
    {
        bool named = false;
        uint32_t num = 0;
        std::string name;

        bool operator==(const ResId &o) const
        {
            return named == o.named && num == o.num && name == o.name;
        }
    };

    struct Resource
    {
        std::vector<ResId> path; // type, name, language
        std::span<const uint8_t> blob;
    };

    explicit PE(const std::string &path); // throws std::runtime_error

    const std::vector<Resource> &resources() const
    {
        return resources_;
    }

    uint32_t imageBase() const
    {
        return imageBase_;
    }

private:
    uint32_t rvaToOff(uint32_t rva) const;
    std::string resName(uint32_t base, uint32_t off) const;
    void walk(uint32_t base, uint32_t off, std::vector<ResId> &path);

    Bytes data_;
    uint32_t imageBase_ = 0;
    std::vector<std::tuple<uint32_t, uint32_t, uint32_t>> sections_; // va, size, rawOffset
    std::vector<Resource> resources_;
};

} // namespace bbmission::assets
