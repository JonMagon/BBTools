#include "native_map.h"
#include "object_state.h"
#include "spatial_rules.h"
#include <cstring>
#include <stdexcept>

namespace bbmission
{
namespace
{
void invalid(const char *message)
{
    throw std::runtime_error(message);
}

QByteArray decode(const QByteArray &packed, qsizetype size)
{
    QByteArray result(size, '\0');
    qsizetype output = 0;
    for (qsizetype input = 0; input < packed.size(); ++input)
    {
        const auto value = quint8(packed[input]);
        if (value)
        {
            if (output >= size)
            {
                invalid("RLE record exceeds its decoded size");
            }
            result[output++] = char(value);
        }
        else
        {
            if (++input == packed.size())
            {
                invalid("Truncated RLE run");
            }
            // Original records may end with a zero run extending beyond the
            // structure. The native decoder clamps these padding runs.
            output = qMin(size, output + quint8(packed[input]));
        }
    }
    return result;
}

void append32(QByteArray &bytes, quint32 value)
{
    value = qToLittleEndian(value);
    bytes.append(reinterpret_cast<const char *>(&value), sizeof(value));
}

QByteArray encode(const QByteArray &decoded)
{
    QByteArray packed;
    for (qsizetype index = 0; index < decoded.size();)
    {
        if (decoded[index])
        {
            packed.append(decoded[index++]);
        }
        else
        {
            qsizetype end = index + 1;
            while (end < decoded.size() && !decoded[end] && end - index < 255)
            {
                ++end;
            }
            packed.append('\0');
            packed.append(char(end - index));
            index = end;
        }
    }
    QByteArray record;
    append32(record, quint32(packed.size()));
    return record + packed;
}

template <class T> QByteArray bytesOf(const T &value)
{
    return QByteArray(reinterpret_cast<const char *>(&value), sizeof(T));
}

class Reader
{
  public:
    explicit Reader(const QByteArray &bytes) : bytes(bytes) {}

    qsizetype position = 0;

    QByteArray take(qsizetype size)
    {
        if (size < 0 || size > bytes.size() - position)
        {
            invalid("Truncated native map");
        }
        auto result = bytes.mid(position, size);
        position += size;
        return result;
    }

    template <class T> T record()
    {
        T value;
        auto data = take(sizeof(T));
        std::memcpy(&value, data.constData(), sizeof(T));
        return value;
    }

    QByteArray packed()
    {
        const auto start = position;
        const auto size = qFromLittleEndian(record<qint32>());
        take(size);
        return bytes.mid(start, position - start);
    }

  private:
    const QByteArray &bytes;
};
} // namespace

QByteArray NativeMap::packRecord(const QByteArray &decoded)
{
    return encode(decoded);
}

NativeMap NativeMap::parse(const QByteArray &bytes, const QString &name)
{
    NativeMap result;
    result.scripts = bb::Mission::parse(bytes, name);
    Reader reader(bytes);
    result.header = reader.record<bb::MapHeaderDisk>();
    for (int y = 0; y < result.header.height; ++y)
    {
        MapRow row;
        const auto rowSize = result.header.width * sizeof(MapTileDisk);
        if (result.scripts.version >= 119)
        {
            row.originalPacked = reader.packed();
            row.originalDecoded = decode(row.originalPacked.mid(4), rowSize);
        }
        else
        {
            row.originalPacked = row.originalDecoded = reader.take(rowSize);
        }
        row.tiles.resize(result.header.width);
        std::memcpy(row.tiles.data(), row.originalDecoded.constData(),
                    size_t(row.originalDecoded.size()));
        result.rows.push_back(std::move(row));
    }
    result.objectArray = reader.record<bb::ObjectArrayDisk>();
    const auto count = qFromLittleEndian(result.objectArray.slotCount);
    if (count < 0 || count > 5000)
    {
        invalid("Invalid native object slot count");
    }
    result.objects.resize(size_t(count));
    for (auto &object : result.objects)
    {
        object.present = reader.record<quint8>();
        if (!object.present)
        {
            continue;
        }
        if (result.scripts.version >= 119)
        {
            object.originalPacked = reader.packed();
            object.originalDecoded =
                decode(object.originalPacked.mid(4), sizeof(bb::MapObjectDisk));
        }
        else
        {
            object.originalPacked = object.originalDecoded = reader.take(sizeof(bb::MapObjectDisk));
        }
        std::memcpy(&object.disk, object.originalDecoded.constData(), sizeof(object.disk));
        if (qFromLittleEndian(object.disk.pathPointer))
        {
            object.auxiliary += reader.take(object.disk.pathLength);
        }
        if (object.disk.objectClass == 98)
        {
            object.auxiliary += reader.take(32);
        }
        if (qFromLittleEndian(object.disk.stockPointer))
        {
            object.auxiliary += reader.take(2);
        }
    }
    result.afterObjects = reader.take(result.scripts.scriptStart - reader.position);
    return result;
}

QByteArray NativeMap::serializePrefix() const
{
    QByteArray bytes = bytesOf(header);
    for (const auto &row : rows)
    {
        QByteArray decoded(reinterpret_cast<const char *>(row.tiles.data()),
                           qsizetype(row.tiles.size() * sizeof(MapTileDisk)));
        bytes += scripts.version < 119            ? decoded
                 : decoded == row.originalDecoded ? row.originalPacked
                                                  : encode(decoded);
    }
    bytes += bytesOf(objectArray);
    for (const auto &object : objects)
    {
        bytes.append(char(object.present));
        if (!object.present)
        {
            continue;
        }
        const auto decoded = bytesOf(object.disk);
        bytes += scripts.version < 119               ? decoded
                 : decoded == object.originalDecoded ? object.originalPacked
                                                     : encode(decoded);
        bytes += object.auxiliary;
    }
    bytes += afterObjects;
    return bytes;
}

QByteArray NativeMap::serialize() const
{
    auto bytes = serializePrefix();
    bytes += scripts.serialize().mid(scripts.scriptStart);
    bb::Mission::parse(bytes);
    return bytes;
}

QByteArray NativeMap::prefixHash() const
{
    return QCryptographicHash::hash(scripts.source.first(scripts.scriptStart),
                                    QCryptographicHash::Sha256)
        .toHex();
}

void NativeMap::save(const QString &filename) const
{
    auto bytes = serialize();
    QSaveFile file(filename);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
    {
        invalid("Cannot atomically save native map");
    }
}

bb::MapObjectDisk NativeMap::loadedObjectDisk(int slot) const
{
    auto object = objects.at(size_t(slot)).disk;
    if (legacyAppearanceState(object, scripts.version))
    {
        object.state = object.unitType;
        object.unitType = 0;
    }
    return object;
}

QPointF NativeMap::loadedObjectPosition(int slot) const
{
    const auto &object = objects.at(size_t(slot)).disk;
    if (scripts.version < 125 && object.objectClass == 83)
    {
        // loadmission 0x415ed0 centers legacy mushrooms using cached tiles.
        return QPointF(object.tileX + 0.5, object.tileY + 0.5);
    }
    return QPointF(qFromLittleEndian(object.positionX) / 65536.0,
                   qFromLittleEndian(object.positionY) / 65536.0);
}

void NativeMap::moveObject(int slot, qint32 x, qint32 y)
{
    NativeMap edited = *this;
    edited.moveObjectWithRoutes(slot, x, y);
    *this = std::move(edited);
}
void NativeMap::moveObjectWithRoutes(int slot, qint32 x, qint32 y)
{
    std::vector<QPoint> oldTiles;
    std::vector<QPoint> oldPositions;
    oldTiles.reserve(objects.size());
    for (const auto &entry : objects)
    {
        oldTiles.emplace_back(entry.disk.tileX, entry.disk.tileY);
        oldPositions.emplace_back(qFromLittleEndian(entry.disk.positionX),
                                  qFromLittleEndian(entry.disk.positionY));
    }
    const auto &object = objects.at(size_t(slot)).disk;
    if ((object.objectClass == 103 || object.objectClass == 104 || object.objectClass == 110) &&
        (object.going || object.pathPointer || object.insideBuildingPointer ||
         (object.objectClass == 103 && (x >> 16) >= 0 && (y >> 16) >= 0 &&
          (x >> 16) < header.width && (y >> 16) < header.height &&
          (qFromLittleEndian(rows[y >> 16].tiles[x >> 16].flags) & 0x100000))))
        moveUnitWithRoute(slot, x, y);
    else
        moveObjectPosition(slot, x, y);
    QSet<int> moved;
    for (int i = 1; i < int(objects.size()); ++i)
        if (objects[size_t(i)].present &&
            oldPositions[size_t(i)] != QPoint(qFromLittleEndian(objects[size_t(i)].disk.positionX),
                                              qFromLittleEndian(objects[size_t(i)].disk.positionY)))
            moved.insert(i);
    QSet<int> relocatedResidents;
    // Direct unit relocation already rebuilds its own route. Residents carried
    // by a compound building move need the same update from their new origin.
    for (int index : moved)
        if (index != slot && objects[size_t(index)].disk.insideBuildingPointer)
            relocatedResidents.insert(index);
    refreshRoutesAfterMove(moved, relocatedResidents);
    // Compound moves can move residents and their companions as well.
    // UpdateTilePos reveals sight only after crossing an integer tile boundary.
    for (int i = 0; i < int(objects.size()); ++i)
        if (objects[size_t(i)].present &&
            oldTiles[size_t(i)] !=
                QPoint(objects[size_t(i)].disk.tileX, objects[size_t(i)].disk.tileY))
            revealObjectSight(i);
}

void NativeMap::moveObjectPosition(int slot, qint32 x, qint32 y, bool interior, bool movingOrigin)
{
    auto &object = objects.at(size_t(slot)).disk;
    if ((qFromLittleEndian(object.flags) & 0x1000000) || hasTransportCarrier(slot))
    {
        invalid("Move a carried item together with its carrier");
    }
    if ((object.objectClass == 103 &&
         (object.heldItemClass || object.carriedResource == 13 || object.carriedResource == 14)) ||
        (object.objectClass == 104 && object.heldItemClass))
    {
        moveItemCarrier(slot, x, y, interior);
        return;
    }
    if (object.objectClass == 103 || object.objectClass == 104 || object.objectClass == 110)
    {
        validateStandingUnitMove(slot, x, y, false, interior, movingOrigin);
    }
    if (object.objectClass == 29 || object.objectClass == 82 || object.objectClass == 129 ||
        object.objectClass == 169 || object.objectClass == 219)
    {
        moveWall(slot, x, y);
        return;
    }
    if (object.objectClass == 74)
    {
        moveBridge(slot, x, y);
        return;
    }
    if (object.objectClass == 95 || object.objectClass == 97 || object.objectClass == 98 ||
        object.objectClass == 111 || object.objectClass == 144)
    {
        moveOccupiedPoint(slot, x, y);
        return;
    }
    if (object.objectClass == 70)
    {
        moveBoltTrap(slot, x, y);
        return;
    }
    if (supportsBuildingRelocation(object.objectClass))
    {
        moveBuilding(slot, x, y);
        return;
    }
    moveSimpleObject(slot, x, y, interior);
}

void NativeMap::moveSimpleObject(int slot, qint32 x, qint32 y, bool interior)
{
    auto &object = objects.at(size_t(slot)).disk;
    const auto &rule = spatialRules[object.objectClass];
    if (rule.building || rule.finishedClass || (rule.bridge && object.objectClass != 74))
    {
        invalid("Relocation of this building class, bridge or flagpost is not supported yet");
    }
    if (qFromLittleEndian(object.linkedObjectPointer))
    {
        invalid(
            "Moving this linked object requires companion relocation, which is not supported yet");
    }
    if (qFromLittleEndian(object.insideBuildingPointer) ||
        (rule.blocksTile &&
         ((object.objectClass != 103 && object.objectClass != 104 && object.objectClass != 110) ||
          object.going || qFromLittleEndian(object.pathPointer))))
    {
        invalid("Moving contained objects or active walkers is not supported yet");
    }
    if (object.objectClass == 50 || object.objectClass == 71)
    {
        const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                                quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
        for (const auto &entry : objects)
        {
            if (entry.present && qFromLittleEndian(entry.disk.inUse) &&
                ((object.objectClass == 50 && entry.disk.objectClass == 150) ||
                 (object.objectClass == 71 && entry.disk.objectClass == 70)) &&
                qFromLittleEndian(entry.disk.linkedObjectPointer) == pointer)
            {
                invalid("Move this companion together with its parent object");
            }
        }
    }
    const int newTileX = x >> 16, newTileY = y >> 16;
    if (newTileX < 0 || newTileY < 0 || newTileX >= header.width || newTileY >= header.height)
    {
        invalid("Object position is outside the native map");
    }
    if (scripts.version < 125 && object.objectClass == 83 &&
        ((quint32(x) & 0xffff) != 0x8000 || (quint32(y) & 0xffff) != 0x8000))
    {
        invalid(
            "This mission version snaps mushrooms to tile centers; place at half-tile coordinates");
    }
    const auto tileAt = [this](int tx, int ty) -> MapTileDisk *
    {
        if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height)
        {
            return nullptr;
        }
        return &rows[size_t(ty)].tiles[size_t(tx)];
    };
    if (!interior && (qFromLittleEndian(tileAt(newTileX, newTileY)->flags) & 0x100000u))
    {
        invalid("Moving onto a building entrance requires containment updates and is not supported "
                "yet");
    }
    bool transferCollider = true;
    if (object.objectClass == 199)
    {
        const auto origin = tileAt(object.tileX, object.tileY);
        if (!origin)
            invalid("Magic gate origin is outside the map");
        // Gate animations can unmark the collider while retaining the same
        // ObjectTypes mask. Preserve the saved blocking state on relocation.
        transferCollider = origin->blockers != 0;
        if (origin->blockers > 1)
            invalid("Cannot separate a magic gate from overlapping source colliders");
        if ((newTileX != object.tileX || newTileY != object.tileY) &&
            tileAt(newTileX, newTileY)->blockers)
            invalid("Magic gate destination contains a collider");
        for (int i = 0; i < int(objects.size()); ++i)
        {
            const auto &other = objects[size_t(i)];
            if (i == slot || !other.present || !qFromLittleEndian(other.disk.inUse) ||
                (qFromLittleEndian(other.disk.flags) & 0x1000000))
                continue;
            const auto &spatial = spatialRules[other.disk.objectClass];
            const int dx = int(object.tileX) - other.disk.tileX + 3;
            const int dy = int(object.tileY) - other.disk.tileY + 3;
            if (dx >= 0 && dx < 7 && dy >= 0 && dy < 7 && spatial.collisionEnabled &&
                (!spatial.finishedClass || other.disk.activity) &&
                (spatial.collisionCells & (quint64(1) << (dy * 7 + dx))))
                invalid("Cannot determine a magic gate collider shared with another object");
        }
    }
    const auto mark = [&](int tx, int ty, bool add)
    {
        for (int cell = 0; cell < 49; ++cell)
        {
            if (transferCollider && rule.collisionEnabled &&
                (rule.collisionCells & (quint64(1) << cell)) != 0)
            {
                if (auto tile = tileAt(tx + cell % 7 - 3, ty + cell / 7 - 3))
                {
                    tile->blockers =
                        add ? quint8(tile->blockers + 1) : quint8(qMax(0, int(tile->blockers) - 1));
                }
            }
        }
        // Init marks Standing for all mobile classes. Native MoveTo transfers
        // it explicitly only for villagers; authoring also transfers the claim
        // for idle creatures/cows so the old cell cannot retain a ghost blocker.
        quint32 bits = rule.blocksTile ? 1 : 0;
        if (rule.bridge)
        {
            bits |= 4;
        }
        if (object.objectClass == 49 || object.objectClass == 57 || object.objectClass == 78 ||
            object.objectClass == 111)
        {
            bits |= 0x200000;
        }
        if (auto tile = tileAt(tx, ty))
        {
            const auto flags = qFromLittleEndian(tile->flags);
            tile->flags = qToLittleEndian(add ? flags | bits : flags & ~bits);
        }
    };
    if (object.tileX != newTileX || object.tileY != newTileY)
    {
        mark(object.tileX, object.tileY, false);
        mark(newTileX, newTileY, true);
    }
    object.positionX = qToLittleEndian(x);
    object.positionY = qToLittleEndian(y);
    object.tileX = quint8(newTileX);
    object.tileY = quint8(newTileY);
    if (object.objectClass == 103)
    {
        // MoveTo calls SnapToTile for a villager, cancelling residual motion.
        object.velocityX = object.velocityY = 0;
        object.targetVelocityX = object.targetVelocityY = 0;
    }
    resortObject(slot);
}

void NativeMap::resortObject(int slot)
{
    // ObjectManager::ResortByDepth, 0x433d50. Saved pointers stay in the
    // original address space; loadmission relocates them as usual.
    auto &object = objects.at(size_t(slot)).disk;
    const auto loaded = loadedObjectPosition(slot);
    const qint64 depth = qint64(loaded.x() * 65536) + qint64(loaded.y() * 65536) +
                         qMin(qFromLittleEndian(object.positionZ), qint32(4 * 65536));
    object.sortDepth = qToLittleEndian(qint32(quint32(depth)));
    const auto base = qFromLittleEndian(objectArray.savedBase);
    const quint32 pointer = base + quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    const auto resolve = [&](quint32 saved) -> bb::MapObjectDisk *
    {
        const auto address = qFromLittleEndian(saved);
        if (!address)
        {
            return nullptr;
        }
        const quint64 offset = quint64(address) - base;
        const auto index = offset / sizeof(bb::MapObjectDisk);
        if (address < base || offset % sizeof(bb::MapObjectDisk) || index >= objects.size() ||
            !objects[size_t(index)].present)
        {
            invalid("Invalid object list pointer; cannot update native draw order");
        }
        return &objects[size_t(index)].disk;
    };
    for (size_t step = 0; step <= objects.size(); ++step)
    {
        auto previous = resolve(object.previousPointer);
        auto next = resolve(object.nextPointer);
        const auto currentDepth = qFromLittleEndian(object.sortDepth);
        if (next && qFromLittleEndian(next->sortDepth) < currentDepth)
        {
            if (auto after = resolve(next->nextPointer))
            {
                after->previousPointer = qToLittleEndian(pointer);
            }
            const auto nextPointer = object.nextPointer;
            object.nextPointer = next->nextPointer;
            next->previousPointer = object.previousPointer;
            object.previousPointer = nextPointer;
            next->nextPointer = qToLittleEndian(pointer);
            if (previous)
            {
                previous->nextPointer = nextPointer;
            }
            else
            {
                objectArray.listHead = nextPointer;
            }
        }
        else if (previous && qFromLittleEndian(previous->sortDepth) > currentDepth)
        {
            if (next)
            {
                next->previousPointer = object.previousPointer;
            }
            if (auto before = resolve(previous->previousPointer))
            {
                before->nextPointer = qToLittleEndian(pointer);
            }
            else
            {
                objectArray.listHead = qToLittleEndian(pointer);
            }
            const auto previousPointer = object.previousPointer;
            previous->nextPointer = object.nextPointer;
            object.nextPointer = previousPointer;
            object.previousPointer = previous->previousPointer;
            previous->previousPointer = qToLittleEndian(pointer);
        }
        else
        {
            return;
        }
    }
    invalid("Cyclic object list; cannot update native draw order");
}

void NativeMap::setObjectElevation(int slot, qint32 z)
{
    auto &object = objects.at(size_t(slot)).disk;
    if (qFromLittleEndian(object.positionZ) != z)
    {
        const auto &rule = spatialRules[object.objectClass];
        const bool material =
            object.objectClass == 114 || object.objectClass == 115 || object.objectClass == 116;
        if (supportsBuildingRelocation(object.objectClass) || rule.building || rule.finishedClass ||
            qFromLittleEndian(object.insideBuildingPointer) ||
            (material && qFromLittleEndian(object.homePointer)) ||
            ((object.objectClass == 103 || object.objectClass == 104) &&
             (object.heldItemClass || object.carriedResource == 13 ||
              object.carriedResource == 14)) ||
            hasTransportCarrier(slot) || (qFromLittleEndian(object.flags) & 0x1000000))
        {
            invalid("Changing elevation of buildings, sites, contained objects or carried items "
                    "separately is not supported yet");
        }
        bool paired = object.objectClass == 70 && qFromLittleEndian(object.linkedObjectPointer);
        if (object.objectClass == 71 || object.objectClass == 50)
        {
            const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                                    quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
            for (const auto &entry : objects)
            {
                paired |= entry.present && qFromLittleEndian(entry.disk.inUse) &&
                          entry.disk.objectClass == (object.objectClass == 71 ? 70 : 150) &&
                          qFromLittleEndian(entry.disk.linkedObjectPointer) == pointer;
            }
        }
        if (paired || qFromLittleEndian(object.linkedObjectPointer))
        {
            invalid("Changing elevation of linked companions separately is not supported yet");
        }
        object.positionZ = qToLittleEndian(z);
        resortObject(slot);
    }
}
} // namespace bbmission
