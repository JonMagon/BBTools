#include "native_map.h"
#include <cstring>
#include <stdexcept>

namespace bbmission
{
bb::CameraDisk NativeMap::savedCamera() const
{
    if (afterObjects.size() < qsizetype(sizeof(bb::CameraDisk)))
        throw std::runtime_error("Missing saved camera record");
    bb::CameraDisk camera;
    std::memcpy(&camera, afterObjects.constData() + afterObjects.size() - sizeof(camera),
                sizeof(camera));
    return camera;
}
void NativeMap::writeSavedCamera(const bb::CameraDisk &camera)
{
    savedCamera();
    std::memcpy(afterObjects.data() + afterObjects.size() - sizeof(camera), &camera,
                sizeof(camera));
}
WorldSettings NativeMap::worldSettings() const
{
    bb::ScriptGlobalsDisk globals;
    if (scripts.scriptChainsEnd < 0 ||
        scripts.source.size() < scripts.scriptChainsEnd + qsizetype(sizeof(globals)))
        throw std::runtime_error("Missing saved script globals");
    std::memcpy(&globals, scripts.source.constData() + scripts.scriptChainsEnd, sizeof(globals));
    std::optional<int> background;
    if (scripts.version >= 120)
    {
        bb::ScriptPresentationDisk presentation;
        const auto position = scripts.scriptChainsEnd + qsizetype(sizeof(globals));
        if (scripts.source.size() < position + qsizetype(sizeof(presentation)))
            throw std::runtime_error("Missing saved script presentation settings");
        std::memcpy(&presentation, scripts.source.constData() + position, sizeof(presentation));
        background = presentation.briefingBackground;
    }
    return {scripts.title, quint32(qFromLittleEndian(savedCamera().gameTick)), scripts.tech,
            globals.diseaseChance, background};
}
void NativeMap::setWorldSettings(const WorldSettings &settings)
{
    const auto name = settings.title.toLatin1();
    if (settings.title != scripts.title &&
        (name.size() > 63 || name.contains('\0') || QString::fromLatin1(name) != settings.title))
        throw std::runtime_error("Mission title must fit 63 Latin-1 characters without NUL bytes");
    if (settings.technology < 0 || settings.technology > 255)
        throw std::runtime_error("Technology level must be 0–255");
    if (settings.diseaseChance && (*settings.diseaseChance < 0 || *settings.diseaseChance > 255))
        throw std::runtime_error("Disease/fire threshold must be 0–255");
    if (scripts.scriptChainsEnd < 0 ||
        scripts.source.size() < scripts.scriptChainsEnd + qsizetype(sizeof(bb::ScriptGlobalsDisk)))
        throw std::runtime_error("Missing saved script globals");
    const auto previous = worldSettings();
    if (settings.briefingBackground)
    {
        if (!previous.briefingBackground)
            throw std::runtime_error(
                "This MIS version chooses a random briefing background on load");
        if (*settings.briefingBackground < 0 || *settings.briefingBackground > 255)
            throw std::runtime_error(
                "Briefing background must be 0–255; values above 8 load no image");
    }
    auto camera = savedCamera();
    if (settings.title != scripts.title)
    {
        std::memcpy(header.title, name.constData(), size_t(name.size()));
        header.title[name.size()] = '\0';
        scripts.title = settings.title;
    }
    camera.gameTick = qToLittleEndian(qint32(settings.tick));
    writeSavedCamera(camera);
    scripts.tick = settings.tick;
    bb::ScriptGlobalsDisk globals;
    std::memcpy(&globals, scripts.source.constData() + scripts.scriptChainsEnd, sizeof(globals));
    globals.technology = quint8(settings.technology);
    if (settings.diseaseChance)
        globals.diseaseChance = quint8(*settings.diseaseChance);
    std::memcpy(scripts.source.data() + scripts.scriptChainsEnd, &globals, sizeof(globals));
    if (settings.briefingBackground)
    {
        const auto position = scripts.scriptChainsEnd + qsizetype(sizeof(globals));
        bb::ScriptPresentationDisk presentation;
        std::memcpy(&presentation, scripts.source.constData() + position, sizeof(presentation));
        presentation.briefingBackground = quint8(*settings.briefingBackground);
        std::memcpy(scripts.source.data() + position, &presentation, sizeof(presentation));
    }
    scripts.tech = globals.technology;
}
QPoint NativeMap::initialView() const
{
    const auto camera = savedCamera();
    return {qFromLittleEndian(camera.cameraX), qFromLittleEndian(camera.cameraY)};
}
void NativeMap::setInitialView(QPoint point)
{
    // GUI::Draw clamps the original game's camera to these pixel limits.
    if (point.x() < -7680 || point.x() > 7680 || point.y() < 0 || point.y() > 7680)
        throw std::runtime_error("The starting view is outside the original game's camera bounds");
    auto camera = savedCamera();
    camera.scrollX = camera.cameraX = camera.viewCenterX = qToLittleEndian(qint32(point.x()));
    camera.scrollY = camera.cameraY = camera.viewCenterY = qToLittleEndian(qint32(point.y()));
    camera.scrollMoving = 0;
    camera.scrollVelocityX = camera.scrollVelocityY = 0;
    writeSavedCamera(camera);
}
void NativeMap::setInitialViewTile(QPoint tile)
{
    if (tile.x() < 0 || tile.y() < 0 || tile.x() >= header.width || tile.y() >= header.height)
        throw std::runtime_error("Starting-view tile is outside the map");
    // Camera::CenterOnTile (0x41ae20), using the cell center and its ground height.
    setInitialView(
        {(tile.x() - tile.y()) * 39,
         (tile.x() + tile.y() + 1) * 20 - rows[tile.y()].tiles[tile.x()].elevation * 11 - 1});
}
} // namespace bbmission
