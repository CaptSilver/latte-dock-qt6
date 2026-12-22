/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Tests for the rounded-corner region scan behind the blur/contrast cut-outs.
// Expected values for the scan itself are pinned from an instrument-first run, not
// computed by hand; the mirror and containment cases are the contract
// Effects::customMask relies on and hold for any Qt raster.

#include "cornerregionsscan.h"

#include <QtTest>

using namespace Latte::PlasmaExtended;

class CornerRegionsScanTest : public QObject
{
    Q_OBJECT

private:
    // Mirrors every rect of a region inside the box [0,w) x [0,h).
    static QRegion mirrored(const QRegion &region, int w, int h, bool horizontal, bool vertical)
    {
        QRegion out;
        for (const QRect &r : region) {
            const int x = horizontal ? w - r.x() - r.width() : r.x();
            const int y = vertical ? h - r.y() - r.height() : r.y();
            out += QRect(x, y, r.width(), r.height());
        }
        return out;
    }

    // Row y of width w becomes column x = y of height w.
    static QRegion transposed(const QRegion &region)
    {
        QRegion out;
        for (const QRect &r : region) {
            out += QRect(r.y(), r.x(), r.height(), r.width());
        }
        return out;
    }

    static QRect extent(const CornerRegions &c)
    {
        const QRect b = c.topLeft.boundingRect();
        return QRect(0, 0, b.right() + 1, b.bottom() + 1);
    }

    static QString dump(const QRegion &region)
    {
        QStringList parts;
        for (const QRect &r : region) {
            parts << QStringLiteral("%1,%2,%3,%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
        }
        return parts.join(QLatin1Char(' '));
    }

private Q_SLOTS:
    void nonPositiveRadiusGivesNoCorners_data();
    void nonPositiveRadiusGivesNoCorners();
    void radiusOneGivesNoCorners();
    void topLeftIsAStaircaseAnchoredAtTheOrigin_data();
    void topLeftIsAStaircaseAnchoredAtTheOrigin();
    void otherCornersAreMirrorsOfTopLeft_data();
    void otherCornersAreMirrorsOfTopLeft();
    void cornersFitTheBoxTheMaskPlacesThemIn_data();
    void cornersFitTheBoxTheMaskPlacesThemIn();
    void cutsARoundedRectangle();
    void pinnedScanForOneRadius();
};

static void fillRadii()
{
    QTest::addColumn<int>("radius");
    for (int r = 1; r <= 40; ++r) {
        QTest::newRow(qPrintable(QStringLiteral("radius %1").arg(r))) << r;
    }
}

void CornerRegionsScanTest::nonPositiveRadiusGivesNoCorners_data()
{
    QTest::addColumn<int>("radius");
    QTest::newRow("zero") << 0;
    QTest::newRow("minus one") << -1;
    QTest::newRow("far below zero") << -50;
}

void CornerRegionsScanTest::nonPositiveRadiusGivesNoCorners()
{
    QFETCH(int, radius);

    // A paint on a null image warns; any warning here is a failure.
    QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));

    const CornerRegions c = CornerRegionsScan::cornerRegionsForRadius(radius);
    QVERIFY(c.topLeft.isEmpty());
    QVERIFY(c.topRight.isEmpty());
    QVERIFY(c.bottomLeft.isEmpty());
    QVERIFY(c.bottomRight.isEmpty());
}

void CornerRegionsScanTest::radiusOneGivesNoCorners()
{
    // The only scanned pixel of a radius-1 image is column 0, and a hit at column 0
    // has no width to cut, so every region stays empty.
    const CornerRegions c = CornerRegionsScan::cornerRegionsForRadius(1);
    QVERIFY(c.topLeft.isEmpty());
    QVERIFY(c.topRight.isEmpty());
    QVERIFY(c.bottomLeft.isEmpty());
    QVERIFY(c.bottomRight.isEmpty());
}

void CornerRegionsScanTest::topLeftIsAStaircaseAnchoredAtTheOrigin_data()
{
    fillRadii();
}

void CornerRegionsScanTest::topLeftIsAStaircaseAnchoredAtTheOrigin()
{
    QFETCH(int, radius);
    const CornerRegions c = CornerRegionsScan::cornerRegionsForRadius(radius);

    if (c.topLeft.isEmpty()) {
        QVERIFY(c.topRight.isEmpty() && c.bottomLeft.isEmpty() && c.bottomRight.isEmpty());
        return;
    }

    int previousWidth = radius + 1;
    for (const QRect &r : c.topLeft) {
        QCOMPARE(r.x(), 0);
        QVERIFY2(r.width() <= previousWidth, "row widths grew as y increased");
        previousWidth = r.width();
    }
    QVERIFY(c.topLeft.boundingRect().width() <= radius);

    // Effects::customMask places every corner inside the top-left bounding box and
    // the derived corners only line up when that box is a square at the origin and
    // the staircase is symmetric about its diagonal. Holds for every radius 1..40.
    const QRect box = c.topLeft.boundingRect();
    QCOMPARE(box.topLeft(), QPoint(0, 0));
    QCOMPARE(box.width(), box.height());
    QCOMPARE(transposed(c.topLeft), c.topLeft);
}

void CornerRegionsScanTest::otherCornersAreMirrorsOfTopLeft_data()
{
    fillRadii();
}

void CornerRegionsScanTest::otherCornersAreMirrorsOfTopLeft()
{
    QFETCH(int, radius);
    const CornerRegions c = CornerRegionsScan::cornerRegionsForRadius(radius);
    const QRect box = extent(c);
    const int w = box.width();
    const int h = box.height();

    QCOMPARE(c.topRight, mirrored(c.topLeft, w, h, true, false));
    QCOMPARE(c.bottomLeft, mirrored(c.topLeft, w, h, false, true));
    QCOMPARE(c.bottomRight, mirrored(c.topLeft, w, h, true, true));
}

void CornerRegionsScanTest::cornersFitTheBoxTheMaskPlacesThemIn_data()
{
    fillRadii();
}

void CornerRegionsScanTest::cornersFitTheBoxTheMaskPlacesThemIn()
{
    QFETCH(int, radius);
    const CornerRegions c = CornerRegionsScan::cornerRegionsForRadius(radius);
    const QRect box = extent(c);

    for (const QRegion &region : {c.topLeft, c.topRight, c.bottomLeft, c.bottomRight}) {
        if (region.isEmpty()) {
            continue;
        }
        QVERIFY2(box.contains(region.boundingRect()),
                 qPrintable(QStringLiteral("%1 escapes the box").arg(dump(region))));
    }
}

void CornerRegionsScanTest::cutsARoundedRectangle()
{
    const CornerRegions c = CornerRegionsScan::cornerRegionsForRadius(12);
    QVERIFY(!c.topLeft.isEmpty());

    const QRect box = extent(c);
    const QRect rect(0, 0, 100, 60);

    // The same placement Effects::customMask does.
    const int dx = rect.right() - box.width() + 1;
    const int dy = rect.bottom() - box.height() + 1;

    QRegion mask(rect);
    mask -= c.topLeft;
    mask -= c.topRight.translated(dx, 0);
    mask -= c.bottomLeft.translated(0, dy);
    mask -= c.bottomRight.translated(dx, dy);

    // Symmetric under flips of the rectangle.
    QCOMPARE(mask, mirrored(mask, rect.width(), rect.height(), true, false));
    QCOMPARE(mask, mirrored(mask, rect.width(), rect.height(), false, true));

    QVERIFY(mask.contains(rect.center()));
    QVERIFY(mask.contains(QPoint(rect.center().x(), 0)));
    QVERIFY(mask.contains(QPoint(rect.center().x(), rect.bottom())));
    QVERIFY(mask.contains(QPoint(0, rect.center().y())));
    QVERIFY(mask.contains(QPoint(rect.right(), rect.center().y())));

    QVERIFY(!mask.contains(rect.topLeft()));
    QVERIFY(!mask.contains(rect.topRight()));
    QVERIFY(!mask.contains(rect.bottomLeft()));
    QVERIFY(!mask.contains(rect.bottomRight()));
}

void CornerRegionsScanTest::pinnedScanForOneRadius()
{
    // Pinned on Qt 6.12.1's raster so a change to the non-white threshold or the scan
    // image size shows up. Only this one small radius is pinned: antialiased pixels can
    // differ between Qt versions, the mirror and containment cases above do not.
    const CornerRegions c = CornerRegionsScan::cornerRegionsForRadius(6);
    QCOMPARE(dump(c.topLeft), QStringLiteral("0,0,3,1 0,1,2,1 0,2,1,1"));
}

QTEST_MAIN(CornerRegionsScanTest)
#include "cornerregionsscantest.moc"
