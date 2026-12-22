/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "enabledbordersdecision.h"

#include <QObject>
#include <QRect>
#include <QRegion>
#include <QtTest>

namespace EnabledBordersDecision = Latte::ViewPart::EnabledBordersDecision;
using EnabledBordersDecision::Corners;
using EnabledBordersDecision::Inputs;

namespace {
constexpr int T = KSvg::FrameSvg::TopBorder;
constexpr int B = KSvg::FrameSvg::BottomBorder;
constexpr int L = KSvg::FrameSvg::LeftBorder;
constexpr int R = KSvg::FrameSvg::RightBorder;
constexpr int All = T | B | L | R;

QRegion square()
{
    return QRegion(QRect(0, 0, 4, 4));
}
}

class EnabledBordersDecisionTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void enabledBorders_data();
    void enabledBorders();

    void corners_data();
    void corners();

    void mask_allCornersAtOrigin();
    void mask_onlyTopRight();
    void mask_noCorners();
    void mask_rectOffTheOrigin();
};

void EnabledBordersDecisionTest::enabledBorders_data()
{
    // int columns: Latte::Types is a Q_GADGET and this target does not link its
    // meta-object, so the enum types cannot be QTest columns.
    QTest::addColumn<int>("location");
    QTest::addColumn<int>("alignment");
    QTest::addColumn<bool>("margin");
    QTest::addColumn<bool>("allCorners");
    QTest::addColumn<bool>("forceTop");
    QTest::addColumn<bool>("forceBottom");
    QTest::addColumn<float>("maxLength");
    QTest::addColumn<float>("offset");
    QTest::addColumn<int>("expected");

    const int bottom = Plasma::Types::BottomEdge;
    const int top = Plasma::Types::TopEdge;
    const int left = Plasma::Types::LeftEdge;
    const int right = Plasma::Types::RightEdge;
    const int center = Latte::Types::Center;
    const int justify = Latte::Types::Justify;
    const int aLeft = Latte::Types::Left;
    const int aRight = Latte::Types::Right;
    const int aTop = Latte::Types::Top;
    const int aBottom = Latte::Types::Bottom;

    QTest::newRow("bottom-center") << bottom << center << false << false << false << false << 0.5f << 0.f << (T | L | R);
    QTest::newRow("bottom-center-margin") << bottom << center << true << false << false << false << 0.5f << 0.f << (T | B | L | R);
    QTest::newRow("top-center") << top << center << false << false << false << false << 0.5f << 0.f << (B | L | R);
    QTest::newRow("bottom-justify-full") << bottom << justify << false << false << false << false << 1.f << 0.f << int(T);
    QTest::newRow("bottom-justify-full-margin") << bottom << justify << true << false << false << false << 1.f << 0.f << (T | B);
    QTest::newRow("bottom-justify-short") << bottom << justify << false << false << false << false << 0.99f << 0.f << (T | L | R);
    QTest::newRow("bottom-left") << bottom << aLeft << false << false << false << false << 0.5f << 0.f << (T | R);
    QTest::newRow("bottom-left-offset") << bottom << aLeft << false << false << false << false << 0.5f << 5.f << (T | L | R);
    QTest::newRow("bottom-right") << bottom << aRight << false << false << false << false << 0.5f << 0.f << (T | L);
    QTest::newRow("bottom-right-offset") << bottom << aRight << false << false << false << false << 0.5f << 5.f << (T | L | R);
    QTest::newRow("bottom-justify-force-ignored") << bottom << justify << false << false << true << true << 1.f << 0.f << int(T);
    QTest::newRow("left-center") << left << center << false << false << false << false << 0.5f << 0.f << (T | B | R);
    QTest::newRow("right-center") << right << center << false << false << false << false << 0.5f << 0.f << (T | B | L);
    QTest::newRow("left-top") << left << aTop << false << false << false << false << 0.5f << 0.f << (B | R);
    QTest::newRow("left-top-offset") << left << aTop << false << false << false << false << 0.5f << 5.f << (T | B | R);
    QTest::newRow("left-top-forced") << left << aTop << false << false << true << false << 0.5f << 0.f << (T | B | R);
    QTest::newRow("left-bottom") << left << aBottom << false << false << false << false << 0.5f << 0.f << (T | R);
    QTest::newRow("left-bottom-forced") << left << aBottom << false << false << false << true << 0.5f << 0.f << (T | B | R);
    QTest::newRow("left-justify-full") << left << justify << false << false << false << false << 1.f << 0.f << int(R);
    QTest::newRow("left-justify-full-forceTop") << left << justify << false << false << true << false << 1.f << 0.f << (T | R);
    QTest::newRow("left-justify-full-forceBottom") << left << justify << false << false << false << true << 1.f << 0.f << (B | R);
    QTest::newRow("left-justify-full-margin") << left << justify << true << false << false << false << 1.f << 0.f << (L | R);
    QTest::newRow("bottom-justify-allcorners") << bottom << justify << false << true << false << false << 1.f << 0.f << All;
    QTest::newRow("left-top-allcorners") << left << aTop << false << true << false << false << 0.5f << 0.f << All;
    QTest::newRow("floating-center") << int(Plasma::Types::Floating) << center << false << false << false << false << 0.5f << 0.f << All;
}

void EnabledBordersDecisionTest::enabledBorders()
{
    QFETCH(int, location);
    QFETCH(int, alignment);
    QFETCH(bool, margin);
    QFETCH(bool, allCorners);
    QFETCH(bool, forceTop);
    QFETCH(bool, forceBottom);
    QFETCH(float, maxLength);
    QFETCH(float, offset);
    QFETCH(int, expected);

    Inputs in;
    in.location = static_cast<Plasma::Types::Location>(location);
    in.alignment = static_cast<Latte::Types::Alignment>(alignment);
    in.screenEdgeMarginEnabled = margin;
    in.backgroundAllCorners = allCorners;
    in.forceTopBorder = forceTop;
    in.forceBottomBorder = forceBottom;
    in.maxLength = maxLength;
    in.offset = offset;

    QCOMPARE(int(EnabledBordersDecision::enabledBorders(in)), expected);
}

void EnabledBordersDecisionTest::corners_data()
{
    QTest::addColumn<int>("borders");
    QTest::addColumn<bool>("topLeft");
    QTest::addColumn<bool>("topRight");
    QTest::addColumn<bool>("bottomLeft");
    QTest::addColumn<bool>("bottomRight");

    QTest::newRow("all") << All << true << true << true << true;
    QTest::newRow("top-left-right") << (T | L | R) << true << true << false << false;
    QTest::newRow("top-right") << (T | R) << false << true << false << false;
    QTest::newRow("top-bottom") << (T | B) << false << false << false << false;
    QTest::newRow("none") << 0 << false << false << false << false;
}

void EnabledBordersDecisionTest::corners()
{
    QFETCH(int, borders);
    QFETCH(bool, topLeft);
    QFETCH(bool, topRight);
    QFETCH(bool, bottomLeft);
    QFETCH(bool, bottomRight);

    const Corners c = EnabledBordersDecision::corners(KSvg::FrameSvg::EnabledBorders(borders));
    QCOMPARE(c.topLeft, topLeft);
    QCOMPARE(c.topRight, topRight);
    QCOMPARE(c.bottomLeft, bottomLeft);
    QCOMPARE(c.bottomRight, bottomRight);
}

void EnabledBordersDecisionTest::mask_allCornersAtOrigin()
{
    Corners c{true, true, true, true};
    const QRect rect(0, 0, 100, 40);
    const QRegion result = EnabledBordersDecision::maskWithoutCorners(rect, c, square(), square(), square(), square());

    QRegion expected(rect);
    expected -= QRect(0, 0, 4, 4);
    expected -= QRect(96, 0, 4, 4);
    expected -= QRect(0, 36, 4, 4);
    expected -= QRect(96, 36, 4, 4);
    QCOMPARE(result, expected);
}

void EnabledBordersDecisionTest::mask_onlyTopRight()
{
    Corners c;
    c.topRight = true;
    const QRect rect(0, 0, 100, 40);
    const QRegion result = EnabledBordersDecision::maskWithoutCorners(rect, c, square(), square(), square(), square());

    QCOMPARE(result, QRegion(rect).subtracted(QRect(96, 0, 4, 4)));
}

void EnabledBordersDecisionTest::mask_noCorners()
{
    const QRect rect(0, 0, 100, 40);
    QCOMPARE(EnabledBordersDecision::maskWithoutCorners(rect, Corners(), square(), square(), square(), square()), QRegion(rect));
}

void EnabledBordersDecisionTest::mask_rectOffTheOrigin()
{
    Corners c{true, true, true, true};
    const QRect rect(10, 20, 100, 40);
    const QRegion result = EnabledBordersDecision::maskWithoutCorners(rect, c, square(), square(), square(), square());

    QRegion expected(rect);
    expected -= QRect(10, 20, 4, 4);
    expected -= QRect(106, 20, 4, 4);
    expected -= QRect(10, 56, 4, 4);
    expected -= QRect(106, 56, 4, 4);
    QCOMPARE(result, expected);
}

QTEST_GUILESS_MAIN(EnabledBordersDecisionTest)
#include "enabledbordersdecisiontest.moc"
