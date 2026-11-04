#include "native_map.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace bbmission
{
void NativeMap::moveObjects(const QList<int> &objectSlots, qint32 dx, qint32 dy)
{
    if (objectSlots.isEmpty())
        throw std::runtime_error("Select objects to move");
    QMap<int, QPoint> destinations;
    for (int slot : objectSlots)
    {
        if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present)
            throw std::runtime_error("The selection contains an object that no longer exists");
        const auto &object = objects[slot].disk;
        const qint64 x = qint64(qFromLittleEndian(object.positionX)) + dx;
        const qint64 y = qint64(qFromLittleEndian(object.positionY)) + dy;
        if (x < 0 || y < 0 || x >= qint64(header.width) * 65536 ||
            y >= qint64(header.height) * 65536)
            throw std::runtime_error(
                QString("Object #%1 would leave the map").arg(slot).toStdString());
        destinations.insert(slot, QPoint(qint32(x), qint32(y)));
    }
    if (!dx && !dy)
        return;
    NativeMap moved = *this;
    auto pending = destinations.keys();
    // Vacate the leading edge first. Retry dependent objects after their
    // building/carrier moves; ordinary native relocation owns companion updates.
    std::sort(pending.begin(), pending.end(),
              [&](int a, int b)
              {
                  const auto pa = destinations[a], pb = destinations[b];
                  return qint64(pa.x()) * dx + qint64(pa.y()) * dy >
                         qint64(pb.x()) * dx + qint64(pb.y()) * dy;
              });
    while (!pending.isEmpty())
    {
        bool progress = false;
        QString failure;
        for (int i = 0; i < pending.size();)
        {
            const int slot = pending[i];
            const auto destination = destinations[slot];
            const auto &object = moved.objects[slot].disk;
            try
            {
                if (qFromLittleEndian(object.positionX) != destination.x() ||
                    qFromLittleEndian(object.positionY) != destination.y())
                    moved.moveObject(slot, destination.x(), destination.y());
                pending.removeAt(i);
                progress = true;
            }
            catch (const std::exception &error)
            {
                failure = QString("Cannot move group: object #%1: %2")
                              .arg(slot)
                              .arg(QString::fromUtf8(error.what()));
                ++i;
            }
        }
        if (!progress)
            throw std::runtime_error(failure.toStdString());
    }
    // A selected dependent must not be translated twice by another root.
    for (auto it = destinations.begin(); it != destinations.end(); ++it)
    {
        const auto &object = moved.objects[it.key()].disk;
        if (qFromLittleEndian(object.positionX) != it.value().x() ||
            qFromLittleEndian(object.positionY) != it.value().y())
            throw std::runtime_error("Selected linked objects cannot retain this group layout");
    }
    *this = std::move(moved);
}
} // namespace bbmission
