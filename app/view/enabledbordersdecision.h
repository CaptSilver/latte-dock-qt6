/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef ENABLEDBORDERSDECISION_H
#define ENABLEDBORDERSDECISION_H

// local
#include <coretypes.h>

// Qt
#include <QRect>
#include <QRegion>

// KDE
#include <KSvg/FrameSvg>

// Plasma
#include <Plasma/Plasma>

namespace Latte {
namespace ViewPart {
namespace EnabledBordersDecision {

// Everything the border decision reads off the live View. Populated by
// Effects::updateEnabledBorders() before calling into the pure layer.
struct Inputs {
    Plasma::Types::Location location{Plasma::Types::BottomEdge};
    Latte::Types::Alignment alignment{Latte::Types::Center};
    bool screenEdgeMarginEnabled{false};
    bool backgroundAllCorners{false};
    bool forceTopBorder{false};
    bool forceBottomBorder{false};
    float maxLength{1.0f};
    float offset{0.0f};
};

struct Corners {
    bool topLeft{false};
    bool topRight{false};
    bool bottomLeft{false};
    bool bottomRight{false};
};

inline KSvg::FrameSvg::EnabledBorders enabledBorders(const Inputs &in)
{
    KSvg::FrameSvg::EnabledBorders borders = KSvg::FrameSvg::AllBorders;

    if (!in.screenEdgeMarginEnabled && !in.backgroundAllCorners) {
        switch (in.location) {
        case Plasma::Types::TopEdge:
            borders &= ~KSvg::FrameSvg::TopBorder;
            break;

        case Plasma::Types::LeftEdge:
            borders &= ~KSvg::FrameSvg::LeftBorder;
            break;

        case Plasma::Types::RightEdge:
            borders &= ~KSvg::FrameSvg::RightBorder;
            break;

        case Plasma::Types::BottomEdge:
            borders &= ~KSvg::FrameSvg::BottomBorder;
            break;

        default:
            break;
        }
    }

    if (!in.backgroundAllCorners) {
        const bool vertical = (in.location == Plasma::Types::LeftEdge || in.location == Plasma::Types::RightEdge);
        const bool horizontal = (in.location == Plasma::Types::TopEdge || in.location == Plasma::Types::BottomEdge);

        if (vertical) {
            if (in.maxLength == 1 && in.alignment == Latte::Types::Justify) {
                if (!in.forceTopBorder) {
                    borders &= ~KSvg::FrameSvg::TopBorder;
                }

                if (!in.forceBottomBorder) {
                    borders &= ~KSvg::FrameSvg::BottomBorder;
                }
            }

            if (in.alignment == Latte::Types::Top && !in.forceTopBorder && in.offset == 0) {
                borders &= ~KSvg::FrameSvg::TopBorder;
            }

            if (in.alignment == Latte::Types::Bottom && !in.forceBottomBorder && in.offset == 0) {
                borders &= ~KSvg::FrameSvg::BottomBorder;
            }
        }

        if (horizontal) {
            if (in.maxLength == 1 && in.alignment == Latte::Types::Justify) {
                borders &= ~KSvg::FrameSvg::LeftBorder;
                borders &= ~KSvg::FrameSvg::RightBorder;
            }

            if (in.alignment == Latte::Types::Left && in.offset == 0) {
                borders &= ~KSvg::FrameSvg::LeftBorder;
            }

            if (in.alignment == Latte::Types::Right && in.offset == 0) {
                borders &= ~KSvg::FrameSvg::RightBorder;
            }
        }
    }

    return borders;
}

// A corner is rounded when both borders that meet there are drawn.
inline Corners corners(KSvg::FrameSvg::EnabledBorders borders)
{
    Corners c;
    c.topLeft = (borders & KSvg::FrameSvg::TopBorder) && (borders & KSvg::FrameSvg::LeftBorder);
    c.topRight = (borders & KSvg::FrameSvg::TopBorder) && (borders & KSvg::FrameSvg::RightBorder);
    c.bottomLeft = (borders & KSvg::FrameSvg::BottomBorder) && (borders & KSvg::FrameSvg::LeftBorder);
    c.bottomRight = (borders & KSvg::FrameSvg::BottomBorder) && (borders & KSvg::FrameSvg::RightBorder);
    return c;
}

// The corner regions are anchored at the origin of their own box; the far
// corners are moved by the rect's size so its own origin is counted once.
inline QRegion maskWithoutCorners(const QRect &rect, const Corners &corners,
                                  const QRegion &topLeft, const QRegion &topRight,
                                  const QRegion &bottomLeft, const QRegion &bottomRight)
{
    QRegion result = rect;
    const int dx = rect.width() - topLeft.boundingRect().width();
    const int dy = rect.height() - topLeft.boundingRect().height();

    if (corners.topLeft) {
        QRegion tl = topLeft;
        tl.translate(rect.x(), rect.y());
        result = result.subtracted(tl);
    }

    if (corners.topRight) {
        QRegion tr = topRight;
        tr.translate(rect.x() + dx, rect.y());
        result = result.subtracted(tr);
    }

    if (corners.bottomRight) {
        QRegion br = bottomRight;
        br.translate(rect.x() + dx, rect.y() + dy);
        result = result.subtracted(br);
    }

    if (corners.bottomLeft) {
        QRegion bl = bottomLeft;
        bl.translate(rect.x(), rect.y() + dy);
        result = result.subtracted(bl);
    }

    return result;
}

}
}
}

#endif
