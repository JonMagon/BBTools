#pragma once
// BOX archives: 'BOX' + 5 header bytes, then records [name 256][path 256][time 16][size 4][data].
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "util.hpp"

namespace bbmission::assets
{

class Box
{
public:
    struct Entry
    {
        uint32_t offset = 0;
        uint32_t size = 0;
        std::string name; // original case
    };

    // Throws std::runtime_error when the file is missing or is not a BOX archive.
    explicit Box(const std::string &path);

    bool contains(const std::string &name) const;
    std::span<const uint8_t> read(const std::string &name) const; // throws if absent
    std::vector<std::string> names() const;                       // original case, archive order

    size_t entryCount() const
    {
        return order_.size();
    }

    const std::string &path() const
    {
        return path_;
    }

private:
    std::string path_;
    Bytes data_;
    std::vector<Entry> order_;
    std::unordered_map<std::string, size_t> index_; // lowercase name -> position in order_
};

} // namespace bbmission::assets
