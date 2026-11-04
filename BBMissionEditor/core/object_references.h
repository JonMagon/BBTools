#pragma once
#include "format.h"

namespace bbmission
{
enum class ObjectLinkKind
{
    Target,
    LinkedObject,
    WorkObject,
    GoingTo,
    Home,
    Occupant,
    AttackTarget,
    InsideBuilding,
    ReachedObject,
    Spouse,
    ActionTarget
};
struct ObjectLinkSpec
{
    ObjectLinkKind kind;
    const char *name;
    quint32 bb::MapObjectDisk::*member;
};
inline constexpr std::array<ObjectLinkSpec, 11> objectLinkSpecs{
    {{ObjectLinkKind::Target, "Target", &bb::MapObjectDisk::targetPointer},
     {ObjectLinkKind::LinkedObject, "Linked object", &bb::MapObjectDisk::linkedObjectPointer},
     {ObjectLinkKind::WorkObject, "Work object", &bb::MapObjectDisk::workObjectPointer},
     {ObjectLinkKind::GoingTo, "Going to", &bb::MapObjectDisk::goingToPointer},
     {ObjectLinkKind::Home, "Home", &bb::MapObjectDisk::homePointer},
     {ObjectLinkKind::Occupant, "Occupant", &bb::MapObjectDisk::occupantPointer},
     {ObjectLinkKind::AttackTarget, "Attack target", &bb::MapObjectDisk::attackTargetPointer},
     {ObjectLinkKind::InsideBuilding, "Inside building", &bb::MapObjectDisk::insideBuildingPointer},
     {ObjectLinkKind::ReachedObject, "Reached object", &bb::MapObjectDisk::reachedObjectPointer},
     {ObjectLinkKind::Spouse, "Spouse", &bb::MapObjectDisk::spousePointer},
     {ObjectLinkKind::ActionTarget, "Action target", &bb::MapObjectDisk::actionTargetPointer}}};

struct ScriptObjectReference
{
    int slot;
    int chain;
    int block;
    bool condition;
    int index;
    QString description() const;
    bool operator==(const ScriptObjectReference &) const = default;
};

struct ScriptObjectReferences
{
    QMap<int, QString> bySlot;
    QVector<ScriptObjectReference> locations;
    QString unverified;
};

QVector<int> commandObjectSlots(const bb::Command &command);
bool eventObjectArgument(int type, int argument);
QVector<int> eventObjectSlots(const bb::Event &event);
void remapScriptObjectReferences(bb::Mission &mission, const QMap<int, int> &slotMapping);
ScriptObjectReferences scriptObjectReferences(const bb::Mission &mission);
std::array<quint32, 11> objectReferences(const bb::MapObjectDisk &object);
} // namespace bbmission
