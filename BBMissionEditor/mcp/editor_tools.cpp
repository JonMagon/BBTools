#include "editor_tools.h"
#include "editor_window.h"
#include "json_args.h"
#include "spatial_rules.h"
#include "tables.hpp"
#include "terrain_materials.h"
#include <QBuffer>
#include <QPainter>
#include <QScopeGuard>
#include <algorithm>

namespace bbmission
{
using namespace mcp;
EditorTools::EditorTools(EditorWindow &window) : window_(window) {}
QString EditorTools::instructions()
{
    return "You control the user's currently open Beasts & Bumpkins map editor. "
           "MCP was explicitly enabled in its Tools menu. Preserve its visibility unless the "
           "user requests a change; bb_editor can show or hide it. "
           "Read bb_catalog and bb_inspect first. "
           "Create a balanced, visually coherent playable mission, not random clutter: design "
           "regions, "
           "water, forests, clear buildable village areas, connected roads, food/water and "
           "challenges. "
           "Coordinates are world tiles on a fixed 192x192 isometric map; leave a 4-tile border. "
           "Paint terrain before objects. Build settlements with the village operation, not "
           "campfire "
           "objects alone. Use names/IDs from the catalog; units have class-specific subtypes. "
           "Use deterministic scatter for groves/resources, explicitly inspect skipped placements. "
           "bb_edit is atomic, one Undo per batch; unknown fields and invalid edits fail the "
           "batch. "
           "Use ids to name creations and refer to them later in the SAME batch; retain returned "
           "slots "
           "for subsequent calls. Make a few coherent batches, inspect regions, use bb_preview to "
           "judge "
           "composition, then bb_validate. Structural validation is not a playthrough or proof of "
           "balance. "
           "Never overwrite a source campaign/save by default: save a new .MIS path and report it. "
           "This server edits only its own launched editor window, not another running instance. "
           "The game is not ticking. MCP does not execute arbitrary code or generate new "
           "copyrighted assets.";
}
QJsonArray EditorTools::list() const
{
    QJsonArray tools;
    const auto add = [&](const char *name, const QString &description, QJsonObject input, bool read)
    {
        tools.append(QJsonObject{{"name", name},
                                 {"description", description},
                                 {"inputSchema", input},
                                 {"annotations", QJsonObject{{"readOnlyHint", read},
                                                             {"destructiveHint", !read},
                                                             {"openWorldHint", false}}}});
    };
    add("bb_editor",
        "Show, hide or query this server's editor window. The server starts hidden; "
        "only show the window when the user asks to see it. Does not change map data.",
        schema({{"action",
                 QJsonObject{{"type", "string"}, {"enum", QJsonArray{"status", "show", "hide"}}}}}),
        false);
    add("bb_catalog",
        "Discover object names/IDs, creatable classes, unit subtypes, terrain materials, "
        "script types and named command fields. Call before designing. Choose kind guide, objects, "
        "terrain, units, scripts, command. For command supply type to see editable fields and "
        "ranges.",
        schema({{"kind", QJsonObject{{"type", "string"},
                                     {"enum", QJsonArray{"guide", "objects", "terrain", "units",
                                                         "scripts", "command"}}}},
                {"query", type("string")},
                {"type", type("integer")}}),
        true);
    add("bb_new", "Create a fresh 192x192 mission. Requires discard=true to replace unsaved work.",
        schema(
            {{"title", type("string")}, {"seed", type("integer")}, {"discard", type("boolean")}}),
        false);
    add("bb_open",
        "Open a MIS/SAV path or campaign name such as M1.MIS. Requires discard=true for unsaved "
        "work.",
        schema(
            {{"path", type("string")}, {"campaign", type("boolean")}, {"discard", type("boolean")}},
            {"path"}),
        false);
    add("bb_inspect",
        "Read mission summary and paginated live objects. Optional slot gives details, "
        "stats and saved route. Optional region [x,y,width,height] restricts objects and includes "
        "tiles. "
        "Optional chain (0..4) and block (0..31) read script records and explanations.",
        schema(
            {{"slot", type("integer")},
             {"region",
              QJsonObject{
                  {"type", "array"}, {"items", type("integer")}, {"minItems", 4}, {"maxItems", 4}}},
             {"offset", type("integer")},
             {"limit", type("integer")},
             {"chain", type("integer")},
             {"block", type("integer")}}),
        true);
    add("bb_edit",
        "Apply an atomic batch of typed map operations (one Undo). Use bb_catalog kind=guide "
        "for operation fields/examples. No raw offsets. Operations: terrain, height, road, create, "
        "scatter, village, move, delete, stat, owner, subtype, stock, spring, order, world, "
        "player, "
        "camera, combat_target, firebomb_reload, turret_reload, turret_aim, script_block. Each "
        "operation "
        "rejects unknown "
        "fields. On failure nothing changes. "
        "Scatter skips blocked candidates and reports counts/errors; other placements never skip.",
        schema({{"label", type("string")},
                {"seed", type("integer")},
                {"operations",
                 QJsonObject{
                     {"type", "array"},
                     {"minItems", 1},
                     {"maxItems", 256},
                     {"items", QJsonObject{{"type", "object"},
                                           {"required", QJsonArray{"op"}},
                                           {"properties", QJsonObject{{"op", type("string")}}}}}}}},
               {"operations"}),
        false);
    add("bb_validate",
        "Check native serialization round trip and script reference/field issues. "
        "Reports structural problems; does not simulate gameplay.",
        schema({}), true);
    add("bb_preview",
        "Return a PNG image of the map, fitted to the whole map or region [x,y,width,height]. "
        "Use this to review composition and refine. Does not change camera, selection, grid or "
        "map.",
        schema(
            {{"region",
              QJsonObject{
                  {"type", "array"}, {"items", type("integer")}, {"minItems", 4}, {"maxItems", 4}}},
             {"width", type("integer")},
             {"height", type("integer")},
             {"grid", type("boolean")}}),
        true);
    add("bb_save",
        "Save native .MIS to an explicit path. Existing files require overwrite=true. "
        "Saving performs the editor's native validation and atomic file write.",
        schema({{"path", type("string")}, {"overwrite", type("boolean")}}, {"path"}), false);
    add("bb_history", "Undo or redo one atomic batch in the live editor.",
        schema(
            {{"direction", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"undo", "redo"}}}}},
            {"direction"}),
        false);
    return tools;
}
QJsonObject EditorTools::overview() const
{
    auto out = window_.report();
    const auto &d = window_.document();
    out["dirty"] = d.dirty();
    if (const auto map = d.map())
    {
        const auto w = map->worldSettings();
        out["title"] = w.title;
        out["tick"] = double(w.tick);
        out["technology"] = w.technology;
        out["season"] = seasonForTick(w.tick);
        out["briefing_background"] =
            w.briefingBackground ? QJsonValue(*w.briefingBackground) : QJsonValue(QJsonValue::Null);
        QJsonArray players;
        for (int p = 0; p < 4; ++p)
        {
            const auto player = map->playerSettings(p);
            players.append(QJsonObject{{"id", p},
                                       {"name", player.name},
                                       {"gold", player.gold},
                                       {"human", player.humanControlled}});
        }
        out["players"] = players;
    }
    return out;
}
QJsonObject EditorTools::catalog(const QJsonObject &a) const
{
    keys(a, {"kind", "query", "type"});
    const auto kind = string(a, "kind", "guide");
    const auto query = string(a, "query");
    QJsonObject out;
    if (kind == "guide")
    {
        out["instructions"] = instructions();
        const auto file = bb::readFile(":/mcp/operations.json");
        out["operations"] = QJsonDocument::fromJson(file).object();
        return out;
    }
    if (kind == "objects")
    {
        QJsonArray objects;
        for (int id : creatableObjectClasses)
        {
            QString name;
            for (const auto &entry : assets::kClasses)
                if (entry.id == id)
                    name = entry.name;
            const auto label = catalog_.className(id);
            if (!query.isEmpty() && !name.contains(query, Qt::CaseInsensitive) &&
                !label.contains(query, Qt::CaseInsensitive) && QString::number(id) != query)
                continue;
            objects.append(QJsonObject{
                {"class", id},
                {"name", name},
                {"label", label},
                {"building", spatialRules[id].building},
                {"anchor", usesTileCornerAnchor(quint8(id)) ? "tile corner" : "tile center"},
                {"default_player", id == 104 || id == 83 || id == 171 || id == 226 ? 4 : 0}});
        }
        out["objects"] = objects;
        out["note"] =
            "Only independently creatable classes are listed. Villager class=103 "
            "subtype=1..22,32,33; "
            "creature class=104 subtype=18,23..25,27..31. Demon creation is unsupported. Generator "
            "defaults/presets come from native "
            "creation. "
            "village also creates its native residents/buildings. Consult guide for exact fields.";
    }
    else if (kind == "terrain")
    {
        QJsonArray entries;
        for (const auto &t : terrainMaterials)
            entries.append(
                QJsonObject{{"texture", t.texture}, {"name", t.name}, {"variants", t.variants}});
        out["materials"] = entries;
    }
    else if (kind == "units")
        out["units"] = catalog_.units;
    else if (kind == "scripts")
    {
        for (auto key : {"commands", "events", "eventFields", "eventExplanations", "properties",
                         "jobs", "spells"})
            out[key] = catalog_.root[key];
        out["chains"] =
            "5 chains (0..4), 32 blocks each; block 31 runs in the background. Player 0 is local. "
            "Use script_block to replace a block; events need an explicit destination.";
    }
    else if (kind == "command")
    {
        const int t = int(integer(a, "type", 1, 65535));
        if (!catalog_.root["commands"].toObject().contains(QString::number(t)))
            fail("Unknown command type");
        auto command = bb::newCommand(quint16(t));
        bb::Mission mission;
        if (window_.document().map())
            mission = window_.document().map()->scripts;
        QJsonArray fields;
        for (const auto &f : catalog_.fields(mission, command))
        {
            QJsonObject choices;
            for (auto it = f.choices.begin(); it != f.choices.end(); ++it)
                choices[QString::number(it.key())] = it.value();
            fields.append(QJsonObject{{"name", f.name},
                                      {"min", double(f.low)},
                                      {"max", double(f.high)},
                                      {"choices", choices},
                                      {"editable", bool(f.set)},
                                      {"closed_choices", f.fixed},
                                      {"object_slot", f.objectSlot}});
        }
        out["fields"] = fields;
        out["explanation"] = catalog_.explanation(mission, command);
    }
    else
        fail("Unknown catalog kind");
    return out;
}
QJsonObject EditorTools::inspect(const QJsonObject &a) const
{
    keys(a, {"slot", "region", "offset", "limit", "chain", "block"});
    auto out = overview();
    const auto map = window_.document().map();
    if (!map)
        return out;
    QRect region(0, 0, map->header.width, map->header.height);
    if (a.contains("region"))
    {
        const auto r = array(a, "region", 4);
        if (r.size() != 4)
            fail("region must be [x,y,width,height]");
        for (const auto &v : r)
            if (!v.isDouble() || std::floor(v.toDouble()) != v.toDouble())
                fail("region requires integers");
        region = QRect(r[0].toInt(), r[1].toInt(), r[2].toInt(), r[3].toInt());
        if (region.width() < 1 || region.height() < 1 ||
            !QRect(0, 0, map->header.width, map->header.height).contains(region) ||
            region.width() * region.height() > 4096)
            fail("Inspection region must be inside the map and contain at most 4096 tiles");
        QJsonArray tiles;
        for (int y = region.top(); y <= region.bottom(); ++y)
        {
            QJsonArray row;
            for (int x = region.left(); x <= region.right(); ++x)
            {
                const auto &t = map->rows[y].tiles[x];
                row.append(QJsonArray{int(t.texture), int(t.elevation), int(t.road), int(t.owner),
                                      int(t.blockers)});
            }
            tiles.append(row);
        }
        out["tiles"] = tiles;
        out["tile_columns"] = QJsonArray{"texture", "elevation", "road", "player", "blockers"};
    }
    const int selected =
        a.contains("slot") ? int(integer(a, "slot", 1, map->objects.size() - 1)) : -1;
    const int offset = int(integer(a, "offset", 0, 5000, 0)),
              limit = int(integer(a, "limit", 1, 200, 50));
    int count = 0;
    QJsonArray objects;
    for (int slot = 1; slot < int(map->objects.size()); ++slot)
    {
        const auto &entry = map->objects[slot];
        const auto &o = entry.disk;
        if (!entry.present || !o.inUse || (selected > 0 && slot != selected) ||
            !region.contains(o.tileX, o.tileY))
            continue;
        if (count++ < offset || objects.size() >= limit)
            continue;
        const auto p = map->loadedObjectPosition(slot);
        QJsonObject row{{"slot", slot},
                        {"class", int(o.objectClass)},
                        {"name", catalog_.className(o.objectClass)},
                        {"x", p.x()},
                        {"y", p.y()},
                        {"player", int(o.owner)},
                        {"subtype", int(o.unitType)},
                        {"activity", int(o.activity)},
                        {"state", int(o.state)}};
        if (selected > 0)
        {
            QJsonObject stats;
            for (const auto &spec : objectStatSpecs())
                if (objectStatApplies(o, spec))
                    stats[spec.label] = double(spec.read(o));
            row["stats"] = stats;
            if (o.objectClass == 103 || o.objectClass == 104 || o.objectClass == 110)
            {
                row["heading"] = int(o.heading);
                row["going"] = int(o.going);
                row["action"] = int(o.action);
                row["job"] = int(o.job);
                row["cargo"] = int(o.carriedResource);
            }
            if (o.objectClass == 103 || o.objectClass == 104)
                row["disease"] = int(o.disease);
            row["elevation"] = qFromLittleEndian(o.positionZ) / 65536.;
            const auto reference = [&](quint32 saved)
            {
                const auto base = qFromLittleEndian(map->objectArray.savedBase);
                const auto pointer = qFromLittleEndian(saved);
                if (!pointer)
                    return 0;
                if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
                    return -1;
                const auto slot = (pointer - base) / sizeof(bb::MapObjectDisk);
                return slot < map->objects.size() && map->objects[slot].present ? int(slot) : -1;
            };
            row["references"] = QJsonObject{{"going_to", reference(o.goingToPointer)},
                                            {"target", reference(o.targetPointer)},
                                            {"home", reference(o.homePointer)},
                                            {"inside_building", reference(o.insideBuildingPointer)},
                                            {"work_object", reference(o.workObjectPointer)},
                                            {"action_target", reference(o.actionTargetPointer)},
                                            {"linked_object", reference(o.linkedObjectPointer)},
                                            {"spouse", reference(o.spousePointer)}};
            if (residentNameApplies(o))
                row["resident_name"] = residentDisplayName(o);
            if (o.objectClass == 98)
                row["village_name"] = map->villageName(slot);
            if (const auto stock = map->objectStock(slot))
                row["stock"] = int(*stock);
            if (o.objectClass == 144)
                row["spring_water"] = int(o.water);
            if (o.objectClass == 67)
                row["firebomb"] =
                    QJsonObject{{"status", o.activity == 58 ? "Firing"
                                           : o.activity     ? "Unsupported saved phase"
                                           : o.timer        ? "Reloading"
                                                            : "Ready"},
                                {"reload_updates", int(o.timer)},
                                {"linked_fireball", reference(o.linkedObjectPointer)}};
            if (o.objectClass == 81)
                row["turret"] = QJsonObject{{"status", o.activity == 59 ? "Aiming and firing"
                                                       : o.activity     ? "Unsupported saved phase"
                                                       : o.timer        ? "Reloading"
                                                                        : "Ready"},
                                            {"reload_updates", int(o.timer)},
                                            {"destination_x", int(o.destinationX)},
                                            {"destination_y", int(o.destinationY)}};
            if (const auto gen = map->generatorSettings(slot))
                row["generator"] =
                    QJsonObject{{"class", gen->objectClass},
                                {"subtype", gen->subtype},
                                {"period", gen->period},
                                {"population_limit", gen->populationLimit},
                                {"emission_limit", gen->emissionLimit},
                                {"emitted", gen->emitted},
                                {"timer", gen->timer},
                                {"destination", QJsonArray{gen->destinationX, gen->destinationY}}};
            QJsonArray route;
            for (auto tile : map->savedUnitMovementRoute(slot))
                route.append(QJsonArray{tile.x(), tile.y()});
            row["route"] = route;
        }
        objects.append(row);
    }
    if (selected > 0 && count == 0)
        fail("No live object in this slot/region");
    out["objects"] = objects;
    out["total_matching"] = count;
    out["next_offset"] = offset + objects.size() < count ? QJsonValue(offset + objects.size())
                                                         : QJsonValue(QJsonValue::Null);
    if (a.contains("chain"))
    {
        const int c = int(integer(a, "chain", 0, 4)), b = int(integer(a, "block", 0, 31, 0));
        const auto &block = map->scripts.chains[c].blocks[b];
        QJsonArray commands, events;
        for (const auto &command : block.commands)
        {
            QJsonObject fields;
            for (const auto &f : catalog_.fields(map->scripts, command))
                fields[f.name] = double(f.value);
            commands.append(
                QJsonObject{{"type", int(command.type)},
                            {"player", int(command.player)},
                            {"delay", double(command.delay)},
                            {"fields", fields},
                            {"description", catalog_.explanation(map->scripts, command)}});
        }
        for (const auto &e : block.events)
            events.append(
                QJsonObject{{"type", int(e.type)},
                            {"args", QJsonArray{e.args[0], e.args[1], e.args[2]}},
                            {"destination", e.destination ? QJsonValue(int(*e.destination))
                                                          : QJsonValue(QJsonValue::Null)},
                            {"description", catalog_.eventExplanation(e)}});
        out["script_block"] = QJsonObject{{"chain", c},
                                          {"block", b},
                                          {"current", int(map->scripts.chains[c].current)},
                                          {"commands", commands},
                                          {"events", events}};
    }
    return out;
}
QJsonObject EditorTools::call(const QString &name, const QJsonObject &a)
{
    auto &document = window_.document();
    if (catalog_.gameDirectory != window_.gameDirectory() && !window_.gameDirectory().isEmpty())
        catalog_.setGameDirectory(window_.gameDirectory());
    if (name == "bb_editor")
    {
        keys(a, {"action"});
        const auto action = string(a, "action", "status");
        if (action == "show")
        {
            window_.show();
            window_.raise();
            window_.activateWindow();
        }
        else if (action == "hide")
            window_.hide();
        else if (action != "status")
            fail("Choose status, show or hide");
        return result({{"visible", window_.isVisible()}, {"mission_loaded", window_.hasMission()}});
    }
    if (name == "bb_catalog")
        return result(catalog(a));
    if (name == "bb_inspect")
        return result(inspect(a));
    if (name == "bb_new" || name == "bb_open")
    {
        const bool discard = boolean(a, "discard");
        if (document.dirty() && !discard)
            fail("Unsaved work: save it or explicitly set discard=true");
        if (name == "bb_new")
        {
            keys(a, {"title", "seed", "discard"});
            window_.createMission({string(a, "title", "Untitled mission"),
                                   quint32(integer(a, "seed", 0, UINT32_MAX, 1))},
                                  true);
        }
        else
        {
            keys(a, {"path", "campaign", "discard"});
            const auto path = string(a, "path");
            if (path.isEmpty())
                fail("path is required");
            window_.openMission(path, boolean(a, "campaign"), true);
        }
        return result(overview());
    }
    if (!document.map())
        fail("Create or open a mission first");
    window_.statusBar()->showMessage("MCP: " + name, 5000);
    if (name == "bb_edit")
        return result(edit(a));
    if (name == "bb_save")
    {
        keys(a, {"path", "overwrite"});
        const auto path = string(a, "path");
        if (path.isEmpty() || QFileInfo(path).suffix().compare("mis", Qt::CaseInsensitive))
            fail("Specify a .MIS output path");
        if (QFileInfo::exists(path) && !boolean(a, "overwrite"))
            fail("Output exists; choose a new path or set overwrite=true");
        document.save(path);
        return result(
            {{"path", QFileInfo(path).absoluteFilePath()}, {"bytes", document.bytes().size()}});
    }
    if (name == "bb_history")
    {
        keys(a, {"direction"});
        const auto direction = string(a, "direction");
        if (direction == "undo" && document.undoStack()->canUndo())
            document.undoStack()->undo();
        else if (direction == "redo" && document.undoStack()->canRedo())
            document.undoStack()->redo();
        else
            fail("No history entry for the requested direction");
        return result(overview());
    }
    if (name == "bb_validate")
    {
        keys(a, {});
        const auto bytes = document.bytes();
        const auto parsed = NativeMap::parse(bytes);
        if (parsed.serialize() != bytes)
            fail("Native round-trip mismatch");
        QJsonArray issues;
        int errors = 0;
        for (const auto &i : bb::validate(parsed.scripts, catalog_))
        {
            errors += i.error;
            issues.append(QJsonObject{{"error", i.error},
                                      {"chain", i.chain},
                                      {"block", i.block},
                                      {"record", i.record},
                                      {"message", i.message}});
        }
        return result(
            {{"round_trip", true},
             {"errors", errors},
             {"issues", issues},
             {"scope", "Native serialization and script validation; not gameplay simulation"}});
    }
    if (name == "bb_preview")
    {
        keys(a, {"width", "height", "region", "grid"});
        const int w = int(integer(a, "width", 256, 2048, 1280)),
                  h = int(integer(a, "height", 256, 2048, 800));
        auto scene = window_.mapView()->scene();
        QRectF source = scene->sceneRect();
        if (a.contains("region"))
        {
            const auto r = array(a, "region", 4);
            if (r.size() != 4)
                fail("region must be [x,y,width,height]");
            for (const auto &v : r)
                if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() < 0 ||
                    v.toDouble() > 192)
                    fail("Invalid preview region");
            const double x = r[0].toDouble(), y = r[1].toDouble(), rw = r[2].toDouble(),
                         rh = r[3].toDouble();
            if (rw <= 0 || rh <= 0 || x + rw > 192 || y + rh > 192)
                fail("Preview region must be inside the map");
            const auto project = [](double x, double y)
            { return QPointF((x - y) * 39, (x + y) * 20); };
            source = QPolygonF{project(x, y), project(x + rw, y), project(x + rw, y + rh),
                               project(x, y + rh)}
                         .boundingRect()
                         .adjusted(-100, -300, 100, 80);
        }
        QGraphicsItem *grid = nullptr;
        for (auto item : scene->items())
            if (item->data(1).toString() == "ground-grid")
            {
                grid = item;
                break;
            }
        const bool gridWasVisible = grid && grid->isVisible();
        if (grid)
            grid->setVisible(boolean(a, "grid"));
        const auto restoreGrid = qScopeGuard(
            [&]
            {
                if (grid)
                    grid->setVisible(gridWasVisible);
            });
        QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor("#20252c"));
        QPainter painter(&image);
        scene->render(&painter, QRectF(0, 0, w, h), source, Qt::KeepAspectRatio);
        painter.end();
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        if (!image.save(&buffer, "PNG"))
            fail("PNG encoding failed");
        return {
            {"content", QJsonArray{QJsonObject{{"type", "image"},
                                               {"mimeType", "image/png"},
                                               {"data", QString::fromLatin1(bytes.toBase64())}}}},
            {"isError", false}};
    }
    fail("Unknown tool: " + name);
}
} // namespace bbmission
