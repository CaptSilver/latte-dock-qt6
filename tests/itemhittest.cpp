/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The context menu layer hit-tests every applet of the dock for the right-click position. The
// item of an applet that is being removed can be gone (itemForApplet() answers nullptr), and the
// hit test must report "not hit" for it instead of dereferencing it.

#include "tools/itemhit.h"

#include <QQuickItem>
#include <QtTest>

class ItemHitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void nullItemIsNeverHit();
    void positionInsideItemIsHit();
    void positionOutsideItemIsNotHit();
    void positionIsMappedFromTheReferenceItem();
};

void ItemHitTest::nullItemIsNeverHit()
{
    QQuickItem reference;

    QVERIFY(!Latte::itemContainsPosition(nullptr, &reference, QPointF(1, 1)));
}

void ItemHitTest::positionInsideItemIsHit()
{
    QQuickItem reference;
    QQuickItem item(&reference);
    item.setSize(QSizeF(10, 10));

    QVERIFY(Latte::itemContainsPosition(&item, &reference, QPointF(5, 5)));
}

void ItemHitTest::positionOutsideItemIsNotHit()
{
    QQuickItem reference;
    QQuickItem item(&reference);
    item.setSize(QSizeF(10, 10));

    QVERIFY(!Latte::itemContainsPosition(&item, &reference, QPointF(15, 5)));
}

//! The item sits at x=20 inside the reference, so reference x=25 is item x=5 and reference x=5
//! is outside it.
void ItemHitTest::positionIsMappedFromTheReferenceItem()
{
    QQuickItem reference;
    QQuickItem item(&reference);
    item.setPosition(QPointF(20, 0));
    item.setSize(QSizeF(10, 10));

    QVERIFY(Latte::itemContainsPosition(&item, &reference, QPointF(25, 5)));
    QVERIFY(!Latte::itemContainsPosition(&item, &reference, QPointF(5, 5)));
}

QTEST_MAIN(ItemHitTest)
#include "itemhittest.moc"
