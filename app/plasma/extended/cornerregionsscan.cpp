/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cornerregionsscan.h"

// Qt
#include <QColor>
#include <QImage>
#include <QPainter>
#include <QTransform>

namespace Latte {
namespace PlasmaExtended {
namespace CornerRegionsScan {

CornerRegions cornerRegionsForRadius(int radius)
{
    CornerRegions corners;

    if (radius <= 0) {
        return corners;
    }

    int axis = (2 * radius) + 2;
    QImage cornerimage(axis, axis, QImage::Format_ARGB32);

    // The painter must be finished before scanLine() reads the pixels back.
    {
        QPainter painter(&cornerimage);
        //!does not provide valid masks ?
        painter.setRenderHints(QPainter::Antialiasing);

        QPen pen(Qt::black);
        pen.setStyle(Qt::SolidLine);
        pen.setWidth(1);
        painter.setPen(pen);

        QRect rectArea(0, 0, axis, axis);
        painter.fillRect(rectArea, Qt::white);
        painter.drawRoundedRect(rectArea, axis, axis);
    }

    QRegion topleft;
    for (int y = 0; y < radius; ++y) {
        QRgb *line = (QRgb *)cornerimage.scanLine(y);

        int width{0};
        for (int x = 0; x < radius; ++x) {
            QRgb point = line[x];

            if (QColor(point) != Qt::white) {
                width = qMax(0, x);
                break;
            }
        }

        if (width > 0) {
            topleft += QRect(0, y, width, 1);
        }
    }
    corners.topLeft = topleft;

    QTransform transform;
    transform.rotate(90);
    corners.topRight = transform.map(corners.topLeft);
    corners.topRight.translate(corners.topLeft.boundingRect().width(), 0);

    corners.bottomRight = transform.map(corners.topRight);
    corners.bottomRight.translate(corners.topLeft.boundingRect().width(), 0);

    corners.bottomLeft = transform.map(corners.bottomRight);
    corners.bottomLeft.translate(corners.topLeft.boundingRect().width(), 0);

    return corners;
}

}
}
}
