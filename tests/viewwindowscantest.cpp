/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "wm/tracker/viewwindowscan.h"

#include <QtTest>

using namespace Latte::WindowSystem;
using namespace Latte::WindowSystem::Tracker;

class ViewWindowScanTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void emptyList_nothingFound();
    void activeInScreenRecordsActiveWindow();
    void activeFlagAloneIsNotActiveInScreen();
    void touchingSplitsByActive();
    void firstInactiveMaximizedKeepsTheSlot();
    void activeMaximizedTakesTheSlotInEitherOrder();
    void laterCandidateOverwritesEarlier();

    void activeWindowMaximizedNeedsMaxToBeTheActiveToucher();
    void groupTouchCountsAsActiveAndExistingTouch();
    void existsTouchingFromEitherActiveOrInactive();
    void existsTouchingEdgeFromEitherActiveOrInactive();
    void existsActiveAndMaximizedMirrorTheScan();

    void touchingSchemeWindow_priority_data();
    void touchingSchemeWindow_priority();
    void touchingSchemeWindow_noneWhenNothingTouches();
};

static ViewWindowFacts makeFacts(const QString &id)
{
    ViewWindowFacts f;
    f.wid = id;
    return f;
}

static WindowId id(const QString &s)
{
    return WindowId(s);
}

void ViewWindowScanTest::emptyList_nothingFound()
{
    const ViewWindowScan s = scanWindowsForView({});

    QVERIFY(!s.activeInScreen);
    QVERIFY(!s.activeTouch);
    QVERIFY(!s.activeEdgeTouch);
    QVERIFY(!s.touch);
    QVERIFY(!s.edgeTouch);
    QVERIFY(!s.maximizedInScreen);
    QVERIFY(!s.activeWinId.isValid());
    QVERIFY(!s.maxWinId.isValid());
    QVERIFY(!s.touchWinId.isValid());
    QVERIFY(!s.touchEdgeWinId.isValid());
    QVERIFY(!s.activeTouchWinId.isValid());
    QVERIFY(!s.activeTouchEdgeWinId.isValid());
}

void ViewWindowScanTest::activeInScreenRecordsActiveWindow()
{
    ViewWindowFacts f = makeFacts(QStringLiteral("a"));
    f.activeInViewScreen = true;

    const ViewWindowScan s = scanWindowsForView({f});

    QVERIFY(s.activeInScreen);
    QCOMPARE(s.activeWinId, id(QStringLiteral("a")));
}

void ViewWindowScanTest::activeFlagAloneIsNotActiveInScreen()
{
    ViewWindowFacts f = makeFacts(QStringLiteral("a"));
    f.active = true;

    const ViewWindowScan s = scanWindowsForView({f});

    QVERIFY(!s.activeInScreen);
    QVERIFY(!s.activeWinId.isValid());
}

void ViewWindowScanTest::touchingSplitsByActive()
{
    ViewWindowFacts act = makeFacts(QStringLiteral("act"));
    act.active = true;
    act.touchingView = true;
    act.touchingViewEdge = true;
    ViewWindowScan s = scanWindowsForView({act});

    QVERIFY(s.activeTouch);
    QVERIFY(s.activeEdgeTouch);
    QVERIFY(!s.touch);
    QVERIFY(!s.edgeTouch);
    QCOMPARE(s.activeTouchWinId, id(QStringLiteral("act")));
    QCOMPARE(s.activeTouchEdgeWinId, id(QStringLiteral("act")));
    QVERIFY(!s.touchWinId.isValid());
    QVERIFY(!s.touchEdgeWinId.isValid());

    ViewWindowFacts inact = makeFacts(QStringLiteral("inact"));
    inact.touchingView = true;
    inact.touchingViewEdge = true;
    s = scanWindowsForView({inact});

    QVERIFY(!s.activeTouch);
    QVERIFY(!s.activeEdgeTouch);
    QVERIFY(s.touch);
    QVERIFY(s.edgeTouch);
    QCOMPARE(s.touchWinId, id(QStringLiteral("inact")));
    QCOMPARE(s.touchEdgeWinId, id(QStringLiteral("inact")));
    QVERIFY(!s.activeTouchWinId.isValid());
    QVERIFY(!s.activeTouchEdgeWinId.isValid());
}

void ViewWindowScanTest::firstInactiveMaximizedKeepsTheSlot()
{
    ViewWindowFacts a = makeFacts(QStringLiteral("a"));
    a.maximizedInViewScreen = true;
    ViewWindowFacts b = makeFacts(QStringLiteral("b"));
    b.maximizedInViewScreen = true;

    const ViewWindowScan s = scanWindowsForView({a, b});

    QVERIFY(s.maximizedInScreen);
    QCOMPARE(s.maxWinId, id(QStringLiteral("a")));
}

void ViewWindowScanTest::activeMaximizedTakesTheSlotInEitherOrder()
{
    ViewWindowFacts act = makeFacts(QStringLiteral("act"));
    act.active = true;
    act.maximizedInViewScreen = true;
    ViewWindowFacts other = makeFacts(QStringLiteral("other"));
    other.maximizedInViewScreen = true;

    QCOMPARE(scanWindowsForView({act, other}).maxWinId, id(QStringLiteral("act")));
    QCOMPARE(scanWindowsForView({other, act}).maxWinId, id(QStringLiteral("act")));
}

void ViewWindowScanTest::laterCandidateOverwritesEarlier()
{
    ViewWindowFacts a = makeFacts(QStringLiteral("a"));
    a.touchingView = true;
    ViewWindowFacts b = makeFacts(QStringLiteral("b"));
    b.touchingView = true;

    QCOMPARE(scanWindowsForView({a, b}).touchWinId, id(QStringLiteral("b")));
}

void ViewWindowScanTest::activeWindowMaximizedNeedsMaxToBeTheActiveToucher()
{
    ViewWindowScan s;
    s.maxWinId = id(QStringLiteral("m"));
    s.activeTouchWinId = id(QStringLiteral("m"));
    QVERIFY(hintsFor(s, false).activeWindowMaximized);

    s = ViewWindowScan();
    s.maxWinId = id(QStringLiteral("m"));
    s.activeTouchEdgeWinId = id(QStringLiteral("m"));
    QVERIFY(hintsFor(s, false).activeWindowMaximized);

    s = ViewWindowScan();
    s.maxWinId = id(QStringLiteral("m"));
    s.activeTouchWinId = id(QStringLiteral("other"));
    s.activeTouchEdgeWinId = id(QStringLiteral("another"));
    QVERIFY(!hintsFor(s, false).activeWindowMaximized);

    //! all ids invalid compare equal, only the empty-id guard keeps this false
    QVERIFY(!hintsFor(ViewWindowScan(), false).activeWindowMaximized);
}

void ViewWindowScanTest::groupTouchCountsAsActiveAndExistingTouch()
{
    const ViewWindowHints h = hintsFor(ViewWindowScan(), true);

    QVERIFY(h.activeWindowTouching);
    QVERIFY(h.existsWindowTouching);
    QVERIFY(!h.activeWindowTouchingEdge);
    QVERIFY(!h.existsWindowTouchingEdge);

    const ViewWindowHints none = hintsFor(ViewWindowScan(), false);
    QVERIFY(!none.activeWindowTouching);
    QVERIFY(!none.existsWindowTouching);
}

void ViewWindowScanTest::existsTouchingFromEitherActiveOrInactive()
{
    ViewWindowScan s;
    s.touch = true;
    ViewWindowHints h = hintsFor(s, false);
    QVERIFY(h.existsWindowTouching);
    QVERIFY(!h.activeWindowTouching);

    s = ViewWindowScan();
    s.activeTouch = true;
    h = hintsFor(s, false);
    QVERIFY(h.existsWindowTouching);
    QVERIFY(h.activeWindowTouching);
}

void ViewWindowScanTest::existsTouchingEdgeFromEitherActiveOrInactive()
{
    ViewWindowScan s;
    s.edgeTouch = true;
    ViewWindowHints h = hintsFor(s, false);
    QVERIFY(h.existsWindowTouchingEdge);
    QVERIFY(!h.activeWindowTouchingEdge);

    s = ViewWindowScan();
    s.activeEdgeTouch = true;
    h = hintsFor(s, false);
    QVERIFY(h.existsWindowTouchingEdge);
    QVERIFY(h.activeWindowTouchingEdge);
}

void ViewWindowScanTest::existsActiveAndMaximizedMirrorTheScan()
{
    ViewWindowScan s;
    s.activeInScreen = true;
    s.maximizedInScreen = true;
    ViewWindowHints h = hintsFor(s, false);
    QVERIFY(h.existsWindowActive);
    QVERIFY(h.existsWindowMaximized);

    h = hintsFor(ViewWindowScan(), false);
    QVERIFY(!h.existsWindowActive);
    QVERIFY(!h.existsWindowMaximized);
}

//! arms in priority order, highest first
void ViewWindowScanTest::touchingSchemeWindow_priority_data()
{
    QTest::addColumn<int>("arm");
    QTest::addColumn<QString>("expected");

    QTest::newRow("active touch") << 0 << "at";
    QTest::newRow("active edge touch") << 1 << "aet";
    QTest::newRow("maximized") << 2 << "max";
    QTest::newRow("touch") << 3 << "t";
    QTest::newRow("edge touch") << 4 << "et";
}

void ViewWindowScanTest::touchingSchemeWindow_priority()
{
    QFETCH(int, arm);
    QFETCH(QString, expected);

    //! the arm under test plus every lower-priority one, each with its own id
    ViewWindowScan s;
    if (arm <= 0) {
        s.activeTouch = true;
        s.activeTouchWinId = id(QStringLiteral("at"));
    }
    if (arm <= 1) {
        s.activeEdgeTouch = true;
        s.activeTouchEdgeWinId = id(QStringLiteral("aet"));
    }
    if (arm <= 2) {
        s.maximizedInScreen = true;
        s.maxWinId = id(QStringLiteral("max"));
    }
    if (arm <= 3) {
        s.touch = true;
        s.touchWinId = id(QStringLiteral("t"));
    }
    if (arm <= 4) {
        s.edgeTouch = true;
        s.touchEdgeWinId = id(QStringLiteral("et"));
    }

    const auto w = touchingSchemeWindow(s);
    QVERIFY(w.has_value());
    QCOMPARE(*w, id(expected));
}

void ViewWindowScanTest::touchingSchemeWindow_noneWhenNothingTouches()
{
    QVERIFY(!touchingSchemeWindow(ViewWindowScan()).has_value());
}

QTEST_GUILESS_MAIN(ViewWindowScanTest)
#include "viewwindowscantest.moc"
