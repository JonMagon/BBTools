#include "box.hpp"

#include <stdexcept>

namespace bbmission::assets
{

namespace
{
constexpr size_t kHeader = 8; // 'BOX' + 5 bytes
constexpr size_t kNameLen = 256;
constexpr size_t kPathLen = 256;
constexpr size_t kTimeLen = 16;
constexpr size_t kMetaLen = kNameLen + kPathLen + kTimeLen + 4; // 0x214
} // namespace

Box::Box(const std::string &path) : path_(path)
{
    auto bytes = readFile(path);
    if (!bytes)
    {
        throw std::runtime_error("cannot read BOX archive: " + path);
    }
    data_ = std::move(*bytes);
    if (data_.size() < kHeader || data_[0] != 'B' || data_[1] != 'O' || data_[2] != 'X')
    {
        throw std::runtime_error("not a BOX archive: " + path);
    }

    size_t p = kHeader;
    while (p + kMetaLen <= data_.size())
    {
        Entry e;
        const char *nm = reinterpret_cast<const char *>(data_.data() + p);
        size_t nl = 0;
        while (nl < kNameLen && nm[nl])
        {
            ++nl;
        }
        e.name.assign(nm, nl);
        e.size = rd32(data_.data() + p + 0x210);
        e.offset = uint32_t(p + kMetaLen);
        if (size_t(e.offset) + e.size > data_.size())
        {
            break; // truncated tail: stop like the native walk
        }
        size_t pos = order_.size();
        order_.push_back(e);
        index_[toLower(e.name)] =
            pos; // a repeated name shadows the earlier one, as in the reference reader
        p += kMetaLen + e.size;
    }
}

bool Box::contains(const std::string &name) const
{
    return index_.count(toLower(name)) != 0;
}

std::span<const uint8_t> Box::read(const std::string &name) const
{
    auto it = index_.find(toLower(name));
    if (it == index_.end())
    {
        throw std::runtime_error("no such entry in BOX: " + name);
    }
    const Entry &e = order_[it->second];
    return std::span<const uint8_t>(data_.data() + e.offset, e.size);
}

std::vector<std::string> Box::names() const
{
    std::vector<std::string> out;
    out.reserve(order_.size());
    for (size_t i = 0; i < order_.size(); ++i)
    {
        if (index_.at(toLower(order_[i].name)) == i)
        {
            out.push_back(order_[i].name);
        }
    }
    return out;
}

} // namespace bbmission::assets
