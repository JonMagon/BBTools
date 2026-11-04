#include "resident_name.h"
#include <algorithm>
#include <stdexcept>

namespace bbmission
{
namespace
{
QString readPart(const std::array<char, 12> &part)
{
    const auto end = std::find(part.begin(), part.end(), '\0');
    return QString::fromLatin1(part.data(), end - part.begin());
}
QByteArray encodePart(const QString &text)
{
    const auto encoded = text.toLatin1();
    if (encoded.size() > 11 || encoded.contains('\0') || QString::fromLatin1(encoded) != text)
        throw std::runtime_error("Each name must fit 11 Latin-1 characters without NUL bytes");
    return encoded;
}
void writePart(std::array<char, 12> &part, const QByteArray &encoded)
{
    // Match native string writes: keep bytes after the new terminator intact.
    std::copy(encoded.begin(), encoded.end(), part.begin());
    part[size_t(encoded.size())] = '\0';
}
} // namespace
bool residentNameApplies(const bb::MapObjectDisk &object)
{
    return object.objectClass == 103 && qFromLittleEndian(object.inUse);
}
ResidentName residentName(const bb::MapObjectDisk &object)
{
    if (!residentNameApplies(object))
        throw std::runtime_error("Select an existing resident");
    return {readPart(object.residentName.firstName), readPart(object.residentName.surname)};
}
QString residentDisplayName(const bb::MapObjectDisk &object)
{
    if (!residentNameApplies(object))
        return {};
    const auto name = residentName(object);
    if (name.firstName.isEmpty())
        return name.surname;
    return name.surname.isEmpty() ? name.firstName : name.firstName + ' ' + name.surname;
}
void changeResidentName(bb::MapObjectDisk &object, const ResidentName &name)
{
    const auto current = residentName(object);
    const bool firstChanged = name.firstName != current.firstName;
    const bool surnameChanged = name.surname != current.surname;
    if (!firstChanged && !surnameChanged)
        return;
    // Validate both parts before writing either, including when used outside
    // the document's copy-on-edit transaction. Preserve unchanged legacy data.
    const auto first = firstChanged ? encodePart(name.firstName) : QByteArray{};
    const auto surname = surnameChanged ? encodePart(name.surname) : QByteArray{};
    if (firstChanged)
        writePart(object.residentName.firstName, first);
    if (surnameChanged)
        writePart(object.residentName.surname, surname);
}
} // namespace bbmission
