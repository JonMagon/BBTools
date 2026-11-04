#include "object_stock.h"
#include "native_map.h"
#include <cstring>
#include <stdexcept>

namespace bbmission
{
const char *stockResourceName(quint8 objectClass)
{
    switch (objectClass)
    {
    case 47:
    case 118:
        return "Water";
    case 51:
    case 119:
        return "Milk";
    case 53:
    case 117:
        return "Bread";
    case 54:
    case 124:
        return "Cider";
    default:
        return nullptr;
    }
}
namespace
{
qsizetype stockOffset(const MapObject &entry)
{
    // Native serialization order is path, flagpost name, then stock word.
    return (entry.disk.pathPointer ? qsizetype(entry.disk.pathLength) : 0) +
           (entry.disk.objectClass == 98 ? qsizetype(sizeof(bb::VillageNameDisk)) : 0);
}
} // namespace
std::optional<quint16> NativeMap::objectStock(int slot) const
{
    const auto &entry = objects.at(size_t(slot));
    if (!entry.present || !qFromLittleEndian(entry.disk.inUse))
        throw std::runtime_error("Select a live object first");
    if (!entry.disk.stockPointer)
        return {};
    const auto offset = stockOffset(entry);
    if (entry.auxiliary.size() < offset + qsizetype(sizeof(bb::StockWordDisk)))
        throw std::runtime_error("Incomplete saved stock word");
    bb::StockWordDisk stock;
    std::memcpy(&stock, entry.auxiliary.constData() + offset, sizeof(stock));
    return qFromLittleEndian(stock.value);
}
void NativeMap::setObjectStock(int slot, int count)
{
    const auto current = objectStock(slot);
    if (!current || !stockResourceName(objects.at(size_t(slot)).disk.objectClass))
        throw std::runtime_error(
            "Stock editing requires a supported building/site with saved stock storage");
    if (count == *current)
        return; // Preserve unusual loaded values on inspection/no-op edits.
    // StockWord::Set (0x421670) accepts unsigned values below 128. Normal
    // production AddStock (0x453430) caps at 24; do not clamp loaded saves.
    if (count < 0 || count >= 128)
        throw std::runtime_error("Stored output must be 0–127");
    auto &entry = objects.at(size_t(slot));
    const bb::StockWordDisk stock{qToLittleEndian(quint16(count))};
    std::memcpy(entry.auxiliary.data() + stockOffset(entry), &stock, sizeof(stock));
}
} // namespace bbmission
