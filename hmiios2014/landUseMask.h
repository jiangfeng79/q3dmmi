#ifndef LANDUSEMASK_H
#define LANDUSEMASK_H

#include <QStringList>

#include <cstdint>

// Bit positions of display.landUsageMask; a set bit shows the type.
// Saved masks depend on this order, so only append new types (64 at most).
inline const QStringList& landUseMaskTypes()
{
    static const QStringList types = QStringLiteral(
                                         "cemetery cinema college commercial common farm farmland farmyard "
                                         "footway forest fuel garden golf_course grass hospital industrial "
                                         "library meadow nature_reserve park parking pedestrian pitch "
                                         "place_of_worship playground quarry recreation_ground residential "
                                         "retail school scrub sports_centre stadium theatre university "
                                         "village_green wood")
                                         .split(QLatin1Char(' '));
    return types;
}

inline QStringList hiddenLandUseTypesFromMask(std::uint64_t mask)
{
    QStringList hidden;
    const QStringList& types = landUseMaskTypes();
    for (int bit = 0; bit < types.size(); ++bit)
        if (!(mask & (std::uint64_t{1} << bit)))
            hidden.append(types[bit]);
    return hidden;
}

// Returns false, leaving the mask unchanged, for a type without a bit.
inline bool setLandUseMaskBit(std::uint64_t& mask, const QString& type, bool visible)
{
    const int bit = landUseMaskTypes().indexOf(type);
    if (bit < 0)
        return false;
    const std::uint64_t flag = std::uint64_t{1} << bit;
    mask = visible ? mask | flag : mask & ~flag;
    return true;
}

#endif  // LANDUSEMASK_H
