#include "object_references.h"
#include <stdexcept>

namespace bbmission
{
std::array<quint32, 11> objectReferences(const bb::MapObjectDisk &object)
{
    std::array<quint32, objectLinkSpecs.size()> result{};
    for (size_t index = 0; index < objectLinkSpecs.size(); ++index)
        result[index] = object.*objectLinkSpecs[index].member;
    return result;
}

void remapScriptObjectReferences(bb::Mission &mission, const QMap<int, int> &slotMapping)
{
    const auto references = scriptObjectReferences(mission);
    bool needed = false;
    for (auto it = slotMapping.cbegin(); it != slotMapping.cend(); ++it)
    {
        needed |= references.bySlot.contains(it.key()) && it.key() != it.value();
    }
    if (!needed)
    {
        return;
    }
    if (!references.unverified.isEmpty())
    {
        throw std::runtime_error(
            ("Cannot remap object references: unsupported packet at " + references.unverified)
                .toStdString());
    }
    const auto remap = [&slotMapping](qint32 &slot) { slot = slotMapping.value(slot, slot); };
    for (auto &chain : mission.chains)
    {
        for (auto &block : chain.blocks)
        {
            for (auto &command : block.commands)
            {
                std::visit(
                    [&](auto &payload)
                    {
                        if constexpr (requires { payload.object; })
                        {
                            remap(payload.object);
                            if constexpr (requires {
                                              payload.property;
                                              payload.value;
                                          })
                            {
                                if (payload.property == 7 || payload.property == 23)
                                {
                                    remap(payload.value);
                                }
                            }
                        }
                        else if constexpr (requires { payload.speaker; })
                        {
                            if (payload.speech)
                            {
                                remap(payload.speaker);
                            }
                        }
                        else if constexpr (requires { payload.objects; })
                        {
                            for (auto &slot : payload.objects)
                            {
                                remap(slot);
                            }
                        }
                    },
                    command.payload);
            }
            for (auto &event : block.events)
            {
                switch (event.type)
                {
                case 6:
                case 7:
                case 8:
                case 14:
                    remap(event.args[0]);
                    break;
                case 9:
                case 12:
                case 13:
                    remap(event.args[1]);
                    break;
                case 10:
                    remap(event.args[0]);
                    remap(event.args[1]);
                    break;
                default:
                    break;
                }
            }
        }
    }
}

QVector<int> commandObjectSlots(const bb::Command &command)
{
    QVector<int> targets;
    if (command.malformed || std::holds_alternative<bb::Unknown>(command.payload))
        return targets;
    const auto add = [&](int slot)
    {
        if (!targets.contains(slot))
            targets.append(slot);
    };
    std::visit(
        [&](const auto &payload)
        {
            if constexpr (requires { payload.object; })
            {
                add(payload.object);
                if constexpr (requires {
                                  payload.property;
                                  payload.value;
                              })
                    if (payload.property == 7 || payload.property == 23)
                        add(payload.value);
            }
            else if constexpr (requires { payload.speaker; })
            {
                if (payload.speech)
                    add(payload.speaker);
            }
            else if constexpr (requires { payload.objects; })
                for (int slot : payload.objects)
                    add(slot);
        },
        command.payload);
    return targets;
}
bool eventObjectArgument(int type, int argument)
{
    switch (type)
    {
    case 6:
    case 7:
    case 8:
    case 14:
        return argument == 0;
    case 9:
    case 12:
    case 13:
        return argument == 1;
    case 10:
        return argument == 0 || argument == 1;
    default:
        return false;
    }
}
QVector<int> eventObjectSlots(const bb::Event &event)
{
    switch (event.type)
    {
    case 6:
    case 7:
    case 8:
    case 14:
        return {event.args[0]};
    case 9:
    case 12:
    case 13:
        return {event.args[1]};
    case 10:
        return event.args[0] == event.args[1] ? QVector<int>{event.args[0]}
                                              : QVector<int>{event.args[0], event.args[1]};
    default:
        return {};
    }
}

QString ScriptObjectReference::description() const
{
    return QString("script chain %1, block %2, %3 %4")
        .arg(chain)
        .arg(block)
        .arg(condition ? "condition" : "command")
        .arg(index + 1);
}

ScriptObjectReferences scriptObjectReferences(const bb::Mission &mission)
{
    ScriptObjectReferences result;
    for (int chain = 0; chain < int(mission.chains.size()); ++chain)
    {
        for (int block = 0; block < bb::BlockCount; ++block)
        {
            const auto &node = mission.chains[size_t(chain)].blocks[size_t(block)];
            const auto context = [chain, block](const QString &kind, int index)
            {
                return QString("script chain %1, block %2, %3 %4")
                    .arg(chain)
                    .arg(block)
                    .arg(kind)
                    .arg(index + 1);
            };
            const auto add = [&](int slot, bool condition, int index)
            {
                const ScriptObjectReference reference{slot, chain, block, condition, index};
                result.bySlot.insert(slot, reference.description());
                if (!result.locations.contains(reference))
                    result.locations.append(reference);
            };
            for (int i = 0; i < int(node.commands.size()); ++i)
            {
                const auto &command = node.commands[size_t(i)];
                const auto location = context("command", i);
                if (command.malformed || std::holds_alternative<bb::Unknown>(command.payload))
                {
                    if (result.unverified.isEmpty())
                    {
                        result.unverified = location;
                    }
                    continue;
                }
                // Known packet handlers ignore preserved trailing bytes. Only
                // typed payload members can address objects.
                for (int slot : commandObjectSlots(command))
                    add(slot, false, i);
            }
            for (int i = 0; i < int(node.events.size()); ++i)
            {
                const auto &event = node.events[size_t(i)];
                const auto location = context("condition", i);
                for (int slot : eventObjectSlots(event))
                    add(slot, true, i);
                if ((event.type < 1 || event.type > 14) && result.unverified.isEmpty())
                    result.unverified = location;
            }
        }
    }
    return result;
}
} // namespace bbmission
