#ifndef LANDUSECOLORS_H
#define LANDUSECOLORS_H

#include <QColor>

// Shared by the 2D map and 3D terrain; the index is the type's position among the sorted land-use types.
inline QColor landUseTypeColor(int index)
{
    return QColor::fromHsv((index * 137) % 360, 190, 245);
}

#endif  // LANDUSECOLORS_H
