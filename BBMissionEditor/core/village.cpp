#include "native_map.h"
#include "spatial_rules.h"
#include <cstring>
#include <stdexcept>

namespace bbmission
{
namespace
{
qsizetype villageOffset(const MapObject &entry)
{
    if (!entry.present || !qFromLittleEndian(entry.disk.inUse) || entry.disk.objectClass != 98)
        throw std::runtime_error("Select a village flagpost first");
    const qsizetype offset = entry.disk.pathPointer ? entry.disk.pathLength : 0;
    if (entry.auxiliary.size() < offset + qsizetype(sizeof(bb::VillageNameDisk)))
        throw std::runtime_error("The flagpost has no complete saved village name");
    return offset;
}
} // namespace

QString NativeMap::villageName(int slot) const
{
    const auto &entry = objects.at(size_t(slot));
    const auto offset = villageOffset(entry);
    const auto bytes = entry.auxiliary.mid(offset, sizeof(bb::VillageNameDisk));
    const auto end = bytes.indexOf('\0');
    return QString::fromLatin1(end < 0 ? bytes : bytes.first(end));
}

void NativeMap::renameVillage(int slot, const QString &name)
{
    auto &entry = objects.at(size_t(slot));
    const auto offset = villageOffset(entry);
    if (name == villageName(slot))
        return;
    const auto encoded = name.toLatin1();
    if (encoded.size() > 31 || encoded.contains('\0') || QString::fromLatin1(encoded) != name)
        throw std::runtime_error("Village name must fit 31 Latin-1 characters without NUL bytes");
    // NET_RENAME_VILLAGE uses strcpy: change only the text and its terminator,
    // preserving trailing name bytes, path/stock records and the player's name.
    const auto terminated = encoded + '\0';
    entry.auxiliary.replace(offset, terminated.size(), terminated);
}

void NativeMap::validateOccupiedPointFootprint(int slot) const
{
    const auto &root = objects.at(size_t(slot)).disk;
    if (root.tileX >= header.width || root.tileY >= header.height || root.owner > 4)
        throw std::runtime_error("Invalid occupied point cell or owner");
    const auto &tile = rows[root.tileY].tiles[root.tileX];
    if (tile.blockers > (root.objectClass == 98 ? 1 : 0) ||
        (qFromLittleEndian(tile.flags) & 0x100402))
        throw std::runtime_error(
            "The object overlaps another footprint or unknown collision claims");
    // Flagposts have a single-cell collider; older loadmission also forces
    // that count to one. The generic footprint code transfers/removes it.
    // Validate shared claims before clearing the flagpost's Occupied bit.
    for (int other = 0; other < int(objects.size()); ++other)
    {
        const auto &entry = objects[size_t(other)];
        if (other == slot || !entry.present || !qFromLittleEndian(entry.disk.inUse))
            continue;
        const auto &object = entry.disk;
        const auto &rule = spatialRules[object.objectClass];
        if (!(qFromLittleEndian(object.flags) & 0x1000000) && object.tileX == root.tileX &&
            object.tileY == root.tileY &&
            qFromLittleEndian(object.positionZ) <= qFromLittleEndian(root.positionZ))
            throw std::runtime_error("Another ground object shares this cell");
        const int cx = int(root.tileX) - object.tileX + 3, cy = int(root.tileY) - object.tileY + 3;
        if (cx >= 0 && cx < 7 && cy >= 0 && cy < 7 && rule.collisionEnabled &&
            (!rule.finishedClass || object.activity) &&
            (rule.collisionCells & (quint64(1) << (cy * 7 + cx))))
            throw std::runtime_error("Another object's collider overlaps this cell");
        const int fx = int(root.tileX) - object.tileX + 5, fy = int(root.tileY) - object.tileY + 5;
        if ((rule.building || rule.finishedClass) && fx >= 0 && fx < 11 && fy >= 0 && fy < 11 &&
            (rule.footprintCells[size_t((fy * 11 + fx) / 64)] &
             (quint64(1) << ((fy * 11 + fx) % 64))))
            throw std::runtime_error("Another building or site shares this occupied cell");
    }
}
} // namespace bbmission
