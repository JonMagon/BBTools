#include "combat_target.h"
#include "editor_tools.h"
#include "editor_window.h"
#include "firebomb.h"
#include "json_args.h"
#include "object_countdown.h"
#include "object_stats.h"
#include "spatial_rules.h"
#include "tables.hpp"
#include "terrain_materials.h"
#include "unit_classes.h"
#include <QPolygonF>
#include <QRandomGenerator>
#include <algorithm>

namespace bbmission
{
using namespace mcp;
namespace
{
QString normalized(QString s)
{
    s = s.toLower();
    s.remove(QRegularExpression("[^a-z0-9]"));
    return s;
}
int choice(const QJsonValue &value, const QMap<int, QString> &names, const QString &what)
{
    if (value.isDouble() && value.toDouble() >= 0 && value.toDouble() <= 65535 &&
        std::floor(value.toDouble()) == value.toDouble() && names.contains(value.toInt()))
        return value.toInt();
    if (value.isString())
        for (auto it = names.begin(); it != names.end(); ++it)
            if (normalized(it.value()) == normalized(value.toString()))
                return it.key();
    fail("Unknown " + what + "; consult bb_catalog");
}
QMap<int, QString> classNames()
{
    QMap<int, QString> names;
    for (const auto &entry : assets::kClasses)
        names[entry.id] = entry.name;
    return names;
}
QMap<int, QString> jsonNames(const QJsonObject &o)
{
    QMap<int, QString> names;
    for (auto it = o.begin(); it != o.end(); ++it)
        names[it.key().toInt()] = it.value().toString();
    return names;
}
QPointF position(const QJsonObject &o, const NativeMap &map)
{
    return {number(o, "x", 0, map.header.width - 1. / 65536),
            number(o, "y", 0, map.header.height - 1. / 65536)};
}
QList<QPoint> area(const QJsonObject &o, const NativeMap &map)
{
    keys(o, {"rect", "circle", "polygon", "tiles", "path"});
    if (o.size() != 1)
        fail("area needs exactly one of rect, circle, polygon, tiles or path");
    QList<QPoint> points;
    if (o.contains("rect"))
    {
        const auto r = array(o, "rect", 4);
        if (r.size() != 4)
            fail("rect must be [x,y,width,height]");
        for (const auto &v : r)
            if (!v.isDouble() || std::floor(v.toDouble()) != v.toDouble() || v.toDouble() < 0 ||
                v.toDouble() > 192)
                fail("Invalid rectangle");
        const int x = r[0].toInt(), y = r[1].toInt(), w = r[2].toInt(), h = r[3].toInt();
        if (w < 1 || h < 1 || x + w > map.header.width || y + h > map.header.height)
            fail("Rectangle is outside the map");
        for (int yy = y; yy < y + h; ++yy)
            for (int xx = x; xx < x + w; ++xx)
                points.append({xx, yy});
    }
    else if (o.contains("circle"))
    {
        const auto r = array(o, "circle", 3);
        if (r.size() != 3)
            fail("circle must be [x,y,radius]");
        for (const auto &v : r)
            if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() < 0 ||
                v.toDouble() > 192)
                fail("Invalid circle");
        const double x = r[0].toDouble(), y = r[1].toDouble(), radius = r[2].toDouble();
        if (radius > 96)
            fail("Maximum circle radius is 96");
        for (int yy = int(std::floor(y - radius)); yy <= int(std::ceil(y + radius)); ++yy)
            for (int xx = int(std::floor(x - radius)); xx <= int(std::ceil(x + radius)); ++xx)
                if ((xx - x) * (xx - x) + (yy - y) * (yy - y) <= radius * radius)
                    points.append({xx, yy});
    }
    else
    {
        const auto key = o.contains("polygon") ? "polygon" : o.contains("path") ? "path" : "tiles";
        const auto entries = array(o, key, 4096);
        QList<QPoint> vertices;
        for (const auto &v : entries)
        {
            if (!v.isArray() || v.toArray().size() != 2)
                fail("Points must be [x,y]");
            const auto p = v.toArray();
            for (const auto &n : p)
                if (!n.isDouble() || std::floor(n.toDouble()) != n.toDouble() || n.toDouble() < 0 ||
                    n.toDouble() >= 192)
                    fail("Invalid tile point");
            vertices.append({p[0].toInt(), p[1].toInt()});
        }
        if (QString(key) == "polygon")
        {
            if (vertices.size() < 3 || vertices.size() > 128)
                fail("Polygon needs 3..128 vertices");
            QPolygonF polygon;
            for (auto p : vertices)
                polygon.append(QPointF(p));
            const auto bounds = polygon.boundingRect().toAlignedRect();
            for (int y = bounds.top(); y <= bounds.bottom(); ++y)
                for (int x = bounds.left(); x <= bounds.right(); ++x)
                    if (polygon.containsPoint({x + .5, y + .5}, Qt::OddEvenFill))
                        points.append({x, y});
        }
        else if (QString(key) == "path")
        {
            if (vertices.isEmpty())
                fail("Path needs at least one vertex");
            points.append(vertices.front());
            for (int i = 1; i < vertices.size(); ++i)
            {
                auto p = vertices[i - 1];
                const auto end = vertices[i];
                const int dx = std::abs(end.x() - p.x()), dy = std::abs(end.y() - p.y());
                int error = dx - dy;
                while (p != end)
                {
                    const int twice = error * 2;
                    if (twice > -dy && p.x() != end.x())
                    {
                        error -= dy;
                        p.rx() += end.x() > p.x() ? 1 : -1;
                        points.append(p);
                    }
                    if (twice < dx && p.y() != end.y())
                    {
                        error += dx;
                        p.ry() += end.y() > p.y() ? 1 : -1;
                        points.append(p);
                    }
                    if (points.size() > 36864)
                        fail("Path is too long");
                }
            }
        }
        else
            points = vertices;
    }
    if (points.isEmpty() || points.size() > 36864)
        fail("Area must contain 1..36864 tiles");
    QSet<QPoint> seen;
    QList<QPoint> unique;
    for (auto p : points)
    {
        if (p.x() < 0 || p.y() < 0 || p.x() >= map.header.width || p.y() >= map.header.height)
            fail("Area extends outside map");
        if (!seen.contains(p))
        {
            seen.insert(p);
            unique.append(p);
        }
    }
    return unique;
}
} // namespace
QJsonObject EditorTools::edit(const QJsonObject &a)
{
    keys(a, {"label", "seed", "operations"});
    const auto operations = array(a, "operations", 256);
    if (operations.isEmpty())
        fail("operations must not be empty");
    const auto label = string(a, "label", "MCP map edit");
    QRandomGenerator random(quint32(integer(a, "seed", 0, UINT32_MAX, 1)));
    QMap<QString, int> ids;
    QJsonArray results;
    int created = 0;
    auto &document = window_.document();
    const int historyBefore = document.undoStack()->index();
    document.editMap(
        label,
        [&](NativeMap &map)
        {
            const auto liveCount = [&]
            {
                return std::count_if(map.objects.begin(), map.objects.end(), [](const auto &entry)
                                     { return entry.present && entry.disk.inUse; });
            };
            const auto liveBefore = liveCount();
            const auto ref = [&](const QJsonValue &v)
            {
                int slot = -1;
                if (v.isString())
                    slot = ids.value(v.toString(), -1);
                else if (v.isDouble() && std::floor(v.toDouble()) == v.toDouble() &&
                         v.toDouble() > 0 && v.toDouble() < int(map.objects.size()))
                    slot = v.toInt();
                if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present ||
                    !map.objects[slot].disk.inUse)
                    fail("Unknown object slot or batch id");
                return slot;
            };
            const auto place = [&](const QJsonObject &o, QPointF p)
            {
                if (++created > 2048)
                    fail("Maximum 2048 creations per batch");
                const int cls = choice(o["class"], classNames(), "object class");
                if (std::find(creatableObjectClasses.begin(), creatableObjectClasses.end(), cls) ==
                    creatableObjectClasses.end())
                    fail("This class cannot be created independently");
                int subtype = cls == 103 ? 1 : cls == 104 ? 23 : 0;
                if (o.contains("subtype"))
                    subtype = choice(o["subtype"], jsonNames(catalog_.units), "unit subtype");
                // Match the palette's class-specific unit filter; do not turn a
                // building or mushroom into an invalid unit union.
                if ((cls == 103 || cls == 104) && !isPlacementSubtype(cls, subtype))
                    fail("Choose a class-compatible subtype; demon creation is not supported");
                if (cls != 103 && cls != 104 && cls != 171 && cls != 191 && subtype != 0)
                    fail("This class has no independently selectable unit subtype");
                const int owner =
                    int(integer(o, "player", 0, 4,
                                cls == 104 || cls == 83 || cls == 171 || cls == 226 ? 4 : 0));
                const int state = int(integer(o, "state", 0, 255, 0));
                const auto activity =
                    o.contains("activity")
                        ? std::optional<quint8>(quint8(integer(o, "activity", 0, 255)))
                        : std::nullopt;
                const int x = int(p.x()), y = int(p.y());
                if (x < 0 || y < 0 || x >= map.header.width || y >= map.header.height)
                    fail("Object is outside map");
                const int slot = map.createObject(
                    quint8(cls), qint32(std::llround(p.x() * 65536)),
                    qint32(std::llround(p.y() * 65536)), map.rows[y].tiles[x].elevation * 65536,
                    quint8(owner), quint8(state), activity, random.generate(), quint8(subtype));
                if (cls == 226)
                    map.applyGeneratorPreset(slot, GeneratorPreset::WaspHive);
                return slot;
            };
            for (int index = 0; index < operations.size(); ++index)
            {
                try
                {
                    const auto o = object(operations[index], "operation");
                    const auto op = string(o, "op");
                    QJsonObject result{{"op", op}, {"index", index}};
                    if (op == "terrain" || op == "road")
                    {
                        keys(o, op == "terrain" ? QStringList{"op", "area", "material"}
                                                : QStringList{"op", "area", "present"});
                        const auto points = area(object(o["area"], "area"), map);
                        if (op == "terrain")
                        {
                            QMap<int, QString> materials;
                            for (const auto &m : terrainMaterials)
                                materials[m.texture] = m.name;
                            map.paintTerrain(points,
                                             choice(o["material"], materials, "terrain material"),
                                             random.generate());
                        }
                        else
                            for (auto tile : points)
                                map.setRoad(tile.x(), tile.y(), boolean(o, "present", true));
                        result["tiles"] = points.size();
                    }
                    else if (op == "height")
                    {
                        keys(o, {"op", "area", "raise", "steps"});
                        const auto points = area(object(o["area"], "area"), map);
                        if (points.size() > 256)
                            fail("Height stamps are limited to 256 centers per operation");
                        const int steps = int(integer(o, "steps", 1, 8, 1));
                        for (int i = 0; i < steps; ++i)
                            for (auto p : points)
                                map.stampTerrain(p, boolean(o, "raise", true), random.generate());
                        result["stamps"] = points.size() * steps;
                    }
                    else if (op == "create" || op == "village")
                    {
                        keys(o, op == "village"
                                    ? QStringList{"op", "x", "y", "player", "id", "name"}
                                    : QStringList{"op", "class", "x", "y", "player", "subtype",
                                                  "state", "activity", "id"});
                        const auto p = position(o, map);
                        const auto id = string(o, "id");
                        if (!id.isEmpty() && ids.contains(id))
                            fail("Duplicate batch id: " + id);
                        int slot;
                        if (op == "village")
                        {
                            const int campfire =
                                map.createVillage(qint32(std::llround(p.x() * 65536)),
                                                  qint32(std::llround(p.y() * 65536)),
                                                  quint8(integer(o, "player", 0, 3, 0)));
                            slot = -1;
                            for (int i = 1; i < int(map.objects.size()); ++i)
                                if (map.objects[i].present &&
                                    map.objects[i].disk.objectClass == 98 &&
                                    map.objects[i].disk.tileX == int(p.x()) + 2 &&
                                    map.objects[i].disk.tileY == int(p.y()) - 3)
                                    slot = i;
                            if (slot < 1)
                                fail("Starting village has no flagpost");
                            result["campfire_slot"] = campfire;
                            if (o.contains("name"))
                                map.renameVillage(slot, string(o, "name"));
                        }
                        else
                            slot = place(o, p);
                        if (!id.isEmpty())
                            ids[id] = slot;
                        result["slot"] = slot;
                    }
                    else if (op == "scatter")
                    {
                        keys(o, {"op", "area", "class", "count", "min_count", "spacing", "player",
                                 "subtype", "state", "activity"});
                        const auto candidates = area(object(o["area"], "area"), map);
                        const int count = int(integer(o, "count", 1, 500));
                        const int minimum = int(integer(o, "min_count", 0, count, count));
                        const double spacing = number(o, "spacing", 0, 32, 2);
                        const int cls = choice(o["class"], classNames(), "object class");
                        QJsonArray placedSlots;
                        int attempts = 0, blocked = 0;
                        QString lastError;
                        QSet<QPoint> used;
                        while (placedSlots.size() < count && attempts++ < count * 30)
                        {
                            const auto tile =
                                candidates[random.bounded(quint32(candidates.size()))];
                            if (used.contains(tile))
                                continue;
                            used.insert(tile);
                            const auto &ground = map.rows[tile.y()].tiles[tile.x()];
                            if (!(terrainFlags[ground.texture] & 4) || ground.road ||
                                ground.blockers || (qFromLittleEndian(ground.flags) & 0x300407))
                            {
                                ++blocked;
                                continue;
                            }
                            const QPointF p =
                                QPointF(tile) +
                                (usesTileCornerAnchor(quint8(cls)) ? QPointF{} : QPointF(.5, .5));
                            bool near = false;
                            for (int i = 1; i < int(map.objects.size()) && !near; ++i)
                                if (map.objects[i].present && map.objects[i].disk.inUse)
                                {
                                    const auto delta = map.loadedObjectPosition(i) - p;
                                    near = delta.x() * delta.x() + delta.y() * delta.y() <
                                           spacing * spacing;
                                }
                            if (near)
                            {
                                ++blocked;
                                continue;
                            }
                            // Some Init branches create companions before checking
                            // their placement. A rejected sample must not leave them.
                            auto snapshot = map;
                            try
                            {
                                placedSlots.append(place(o, p));
                            }
                            catch (const std::exception &e)
                            {
                                map = std::move(snapshot);
                                --created;
                                ++blocked;
                                lastError = QString::fromUtf8(e.what());
                            }
                        }
                        if (placedSlots.size() < minimum)
                            fail(QString("Scatter placed %1/%2 required objects; %3")
                                     .arg(placedSlots.size())
                                     .arg(minimum)
                                     .arg(lastError));
                        result["slots"] = placedSlots;
                        result["placed"] = placedSlots.size();
                        result["blocked"] = blocked;
                        if (!lastError.isEmpty())
                            result["last_placement_error"] = lastError;
                    }
                    else if (op == "move" || op == "delete" || op == "owner" || op == "subtype" ||
                             op == "stock" || op == "spring" || op == "stat" || op == "order")
                    {
                        QStringList allowed{"op", "slot"};
                        if (op == "move")
                            allowed << "x" << "y";
                        if (op == "owner")
                            allowed << "player";
                        if (op == "subtype")
                            allowed << "subtype";
                        if (op == "stock" || op == "spring")
                            allowed << "value";
                        if (op == "stat")
                            allowed << "name" << "value";
                        if (op == "order")
                            allowed << "target" << "x" << "y" << "hold" << "attack";
                        keys(o, allowed);
                        const int slot = ref(o["slot"]);
                        if (op == "move")
                        {
                            const auto p = position(o, map);
                            map.moveObject(slot, qint32(std::llround(p.x() * 65536)),
                                           qint32(std::llround(p.y() * 65536)));
                        }
                        else if (op == "delete")
                            map.deleteObjects({slot});
                        else if (op == "owner")
                            map.changeObjectOwner(slot, quint8(integer(o, "player", 0, 4)));
                        else if (op == "subtype")
                            map.changeObjectSubtype(
                                slot,
                                quint8(choice(o["subtype"], jsonNames(catalog_.units), "subtype")));
                        else if (op == "stock")
                            map.setObjectStock(slot, int(integer(o, "value", 0, 65535)));
                        else if (op == "spring")
                            map.setSpringWaterLevel(slot, int(integer(o, "value", 0, 3)));
                        else if (op == "stat")
                        {
                            bool found = false;
                            for (const auto &spec : objectStatSpecs())
                                if (normalized(spec.label) == normalized(string(o, "name")))
                                {
                                    changeObjectStat(
                                        map, slot, spec.id,
                                        integer(o, "value", spec.minimum, spec.maximum));
                                    found = true;
                                    break;
                                }
                            if (!found)
                                fail("Unknown stat name; inspect the object for applicable stat "
                                     "names");
                        }
                        else if (o.contains("target"))
                        {
                            if (o.contains("x") || o.contains("y") || o.contains("hold"))
                                fail("Choose target OR tile coordinates");
                            map.orderContextualObject(slot, ref(o["target"]), boolean(o, "attack"));
                        }
                        else
                        {
                            if (o.contains("attack"))
                                fail("attack requires an object target");
                            map.orderUnitToTile(slot,
                                                {int(integer(o, "x", 0, map.header.width - 1)),
                                                 int(integer(o, "y", 0, map.header.height - 1))},
                                                boolean(o, "hold"));
                            map.objects[slot].disk.actionTargetPointer = 0;
                        }
                        result["slot"] = slot;
                    }
                    else if (op == "turret_aim")
                    {
                        keys(o, {"op", "slot", "x", "y", "clear"});
                        const int slot = ref(o["slot"]);
                        if (boolean(o, "clear"))
                        {
                            if (o.contains("x") || o.contains("y"))
                                fail("Clearing aim cannot also specify a tile");
                            changeTurretAim(map, slot, std::nullopt);
                        }
                        else
                            changeTurretAim(map, slot,
                                            QPoint(int(integer(o, "x", 0, map.header.width - 1)),
                                                   int(integer(o, "y", 0, map.header.height - 1))));
                        result["slot"] = slot;
                    }
                    else if (op == "combat_target" || op == "firebomb_reload" ||
                             op == "turret_reload")
                    {
                        keys(o, op == "combat_target" ? QStringList{"op", "slot", "target"}
                                                      : QStringList{"op", "slot", "value"});
                        const int slot = ref(o["slot"]);
                        if (op == "firebomb_reload")
                            changeFirebombReload(map, slot, int(integer(o, "value", 0, 255)));
                        else if (op == "turret_reload")
                        {
                            if (map.objects[slot].disk.objectClass != 81)
                                fail("Choose a tower turret (class81)");
                            changeObjectCountdown(map.objects[slot].disk,
                                                  int(integer(o, "value", 0, 255)));
                        }
                        else
                            changeCombatTarget(map, slot,
                                               o["target"].isDouble() && o["target"].toDouble() == 0
                                                   ? 0
                                                   : ref(o["target"]));
                        result["slot"] = slot;
                    }
                    else if (op == "world")
                    {
                        keys(o, {"op", "title", "tick", "technology", "disease_chance",
                                 "briefing_background"});
                        auto w = map.worldSettings();
                        if (o.contains("title"))
                            w.title = string(o, "title");
                        if (o.contains("tick"))
                            w.tick = quint32(integer(o, "tick", 0, UINT32_MAX));
                        if (o.contains("technology"))
                            w.technology = int(integer(o, "technology", 0, 5));
                        if (o.contains("disease_chance"))
                            w.diseaseChance = int(integer(o, "disease_chance", 0, 255));
                        if (o.contains("briefing_background"))
                            w.briefingBackground =
                                o["briefing_background"].isString() &&
                                        o["briefing_background"].toString() == "none"
                                    ? NoBriefingBackground
                                    : int(integer(o, "briefing_background", 0, 255));
                        map.setWorldSettings(w);
                    }
                    else if (op == "player")
                    {
                        keys(o, {"op", "player", "name", "gold", "human", "color", "restrictions",
                                 "spells"});
                        const int id = int(integer(o, "player", 0, 3));
                        auto player = map.playerSettings(id);
                        if (o.contains("name"))
                            player.name = string(o, "name");
                        if (o.contains("gold"))
                            player.gold = qint32(integer(o, "gold", 0, INT32_MAX));
                        if (o.contains("human"))
                            player.humanControlled = boolean(o, "human");
                        if (o.contains("color"))
                            player.color = int(integer(o, "color", 0, 3));
                        if (o.contains("restrictions"))
                            player.restrictions = int(integer(o, "restrictions", 0, 7));
                        if (o.contains("spells"))
                            player.availableSpells = quint32(integer(o, "spells", 0, UINT32_MAX));
                        map.setPlayerSettings(id, player);
                    }
                    else if (op == "camera")
                    {
                        keys(o, {"op", "x", "y"});
                        map.setInitialViewTile(
                            {int(integer(o, "x", 0, 191)), int(integer(o, "y", 0, 191))});
                    }
                    else if (op == "script_block")
                    {
                        keys(o, {"op", "chain", "block", "current", "commands", "events"});
                        const int c = int(integer(o, "chain", 0, 4)),
                                  b = int(integer(o, "block", 0, 31));
                        auto &chain = map.scripts.chains[c];
                        auto &block = chain.blocks[b];
                        if (o.contains("current"))
                            chain.current = quint8(integer(o, "current", 0, 31));
                        if (o.contains("commands"))
                        {
                            block.commands.clear();
                            block.cursor = 0;
                            for (const auto &value : array(o, "commands", 256))
                            {
                                const auto spec = object(value, "command");
                                keys(spec, {"type", "player", "delay", "fields"});
                                const int type = choice(
                                    spec["type"], jsonNames(catalog_.root["commands"].toObject()),
                                    "command type");
                                auto command = bb::newCommand(
                                    quint16(type), quint8(integer(spec, "player", 0, 4, c)));
                                command.delay = quint32(integer(spec, "delay", 0, UINT32_MAX, 0));
                                if (spec.contains("fields"))
                                    for (const auto &v : array(spec, "fields", 32))
                                    {
                                        const auto f = object(v, "field");
                                        keys(f, {"name", "value"});
                                        bool found = false;
                                        for (const auto &field :
                                             catalog_.fields(map.scripts, command))
                                            if (field.name == string(f, "name"))
                                            {
                                                if (!field.set)
                                                    fail("Field is read-only: " + field.name);
                                                const qint64 number =
                                                    field.objectSlot && f["value"].isString()
                                                        ? ref(f["value"])
                                                        : integer(f, "value", field.low,
                                                                  field.high);
                                                if (field.fixed && !field.choices.contains(number))
                                                    fail("Choose a listed value for " + field.name);
                                                field.set(command, number);
                                                found = true;
                                                break;
                                            }
                                        if (!found)
                                            fail("Unknown command field; use bb_catalog "
                                                 "kind=command");
                                    }
                                block.commands.push_back(command);
                            }
                        }
                        if (o.contains("events"))
                        {
                            block.events.clear();
                            for (const auto &v : array(o, "events", 256))
                            {
                                const auto spec = object(v, "event");
                                keys(spec, {"type", "args", "destination", "enabled"});
                                bb::Event e;
                                e.type = quint8(choice(
                                    spec["type"], jsonNames(catalog_.root["events"].toObject()),
                                    "condition type"));
                                e.destination = quint8(integer(spec, "destination", 0, 31));
                                e.enabled = boolean(spec, "enabled", true) ? 1 : 0;
                                const auto args = array(spec, "args", 3);
                                const auto fields = catalog_.root["eventFields"]
                                                        .toObject()[QString::number(e.type)]
                                                        .toArray();
                                if (args.size() != fields.size())
                                    fail("Condition args must match catalog eventFields");
                                for (int i = 0; i < args.size(); ++i)
                                {
                                    if (args[i].isString())
                                    {
                                        if (!fields[i].toString().contains("object slot",
                                                                           Qt::CaseInsensitive) &&
                                            fields[i].toString() != "Object slot")
                                            fail("Only object-slot condition arguments accept "
                                                 "batch ids");
                                        e.args[i] = ref(args[i]);
                                    }
                                    else
                                        e.args[i] = qint32(integer(QJsonObject{{"arg", args[i]}},
                                                                   "arg", INT32_MIN, INT32_MAX));
                                }
                                block.events.push_back(e);
                            }
                        }
                    }
                    else
                        fail("Unknown operation: " + op);
                    if (liveCount() - liveBefore > 2048)
                        fail("Maximum 2048 additional objects per batch, including native "
                             "companions");
                    results.append(result);
                }
                catch (const std::exception &error)
                {
                    fail(QString("Operation %1 failed: %2. Entire batch rolled back.")
                             .arg(index)
                             .arg(QString::fromUtf8(error.what())));
                }
            }
        });
    QJsonObject aliases;
    for (auto it = ids.begin(); it != ids.end(); ++it)
        aliases[it.key()] = it.value();
    return {{"label", label},
            {"ids", aliases},
            {"results", results},
            {"undo_steps", document.undoStack()->index() == historyBefore ? 0 : 1}};
}
} // namespace bbmission
