/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef CORNERREGIONSSCAN_H
#define CORNERREGIONSSCAN_H

// Qt
#include <QRegion>

namespace Latte {
namespace PlasmaExtended {

// The four regions cut out of a view's blur/contrast area for a custom background
// radius. Each one is placed inside the bounding box of topLeft by Effects::customMask.
struct CornerRegions {
    QRegion topLeft;
    QRegion topRight;
    QRegion bottomLeft;
    QRegion bottomRight;
};

namespace CornerRegionsScan {

// Rasterizes a rounded rectangle of the given radius and reads the corner regions
// off the pixels. Radii that cannot produce a corner (<= 0, and 1) give empty regions.
CornerRegions cornerRegionsForRadius(int radius);

}
}
}

#endif
