/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// libplasma 6.8 keeps a containment's screen as plain state that only changes when the shell calls
// setScreen(), and its ContainmentView does not do that for us; older libplasma asks the corona
// each time. Either way, a containment given to a view must report the screen the view is on.
// The tests check that, and that a resize arriving before the view has loaded its QML does not
// touch a root object that does not exist yet. They also check that the positioner forwards the
// geometry changes of the screen it follows and of no other.

#include "../app/lattecorona.h"
#include "../app/plasmascreenid.h"
#include "../app/screenpool.h"
#include "../app/view/originalview.h"
#include "../app/view/positioner.h"
#include "coronafixture.h"

#include <QResizeEvent>
#include <QScreen>
#include <QSignalSpy>
#include <QtTest>

#include <Plasma/Containment>
#include <PlasmaActivities/Consumer>

using namespace Latte;

class ViewContainmentScreenTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();

    void resizeBeforeTheViewHasItsQmlIsIgnored();
    void containmentIsToldTheScreenOfTheViewItIsGivenTo();
    void containmentFollowsTheViewWhetherItIsOnPrimaryOrExplicit();
    void geometryChangeOfAScreenTheViewLeftIsNotForwarded();
    void followingTheSameScreenAgainDoesNotForwardItsGeometryTwice();
    void activitiesAreLimitedToTheOnesTheSessionKnows();

private:
    QScreen *secondaryScreen() const;

    XdgSandbox m_sandbox;
    Latte::Corona *m_corona{nullptr};
};

void ViewContainmentScreenTest::initTestCase()
{
    QVERIFY(m_sandbox.arm());

    m_corona = buildHeadlessCorona();
    QVERIFY(m_corona->screenPool()->primaryScreen() != nullptr);
}

QScreen *ViewContainmentScreenTest::secondaryScreen() const
{
    QScreen *primary = m_corona->screenPool()->primaryScreen();

    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen != primary) {
            return screen;
        }
    }

    return nullptr;
}

void ViewContainmentScreenTest::resizeBeforeTheViewHasItsQmlIsIgnored()
{
    auto *view = new OriginalView(m_corona, m_corona->screenPool()->primaryScreen(), false);
    QVERIFY(!view->rootObject());

    //! ContainmentView::resizeEvent would dereference the missing root object
    QResizeEvent resize(QSize(300, 60), QSize(100, 40));
    QCoreApplication::sendEvent(view, &resize);

    QVERIFY(!view->rootObject());
    delete view;
}

void ViewContainmentScreenTest::containmentIsToldTheScreenOfTheViewItIsGivenTo()
{
    Plasma::Containment *containment = m_corona->createContainment(QStringLiteral("org.kde.latte.containment"));
    QVERIFY(containment);
    QVERIFY2(containment->pluginMetaData().isValid(), "the Latte containment plugin did not resolve from the staged shell package");

    //! a containment that was never placed
    QCOMPARE(latteScreenId(containment->screen()), NOSCREEN);

    auto *view = new OriginalView(m_corona, m_corona->screenPool()->primaryScreen(), false);
    view->setContainment(containment);

    QCOMPARE(latteScreenId(containment->screen()), m_corona->screenPool()->primaryScreenId());
    delete view;
}

void ViewContainmentScreenTest::containmentFollowsTheViewWhetherItIsOnPrimaryOrExplicit()
{
    Plasma::Containment *containment = m_corona->createContainment(QStringLiteral("org.kde.latte.containment"));
    QVERIFY(containment);

    //! the test runs on two offscreen screens, so an explicit view can be on a screen
    //! that is not the primary one
    QScreen *primary = m_corona->screenPool()->primaryScreen();
    QScreen *other = secondaryScreen();

    QVERIFY2(other, "needs the two screens of offscreen-two-screens.json");

    const int primaryId = m_corona->screenPool()->primaryScreenId();
    const int otherId = m_corona->screenPool()->id(other->name());
    QVERIFY(primaryId >= 0);
    QVERIFY(otherId >= 0);
    QVERIFY(otherId != primaryId);

    auto *view = new OriginalView(m_corona, primary, false);
    view->setContainment(containment);
    view->positioner()->setScreenToFollow(other);
    QCOMPARE(view->positioner()->currentScreenId(), otherId);

    //! a screen the view is not on, left over from an earlier placement. Only libplasma 6.8
    //! can hold a screen the view is not on; before that the corona answers with the view's.
    setContainmentScreen(containment, 99);
#if LATTE_LIBPLASMA_6_8_API
    QCOMPARE(latteScreenId(containment->screen()), 99);
#endif

    //! a primary view is on whatever the primary screen is, not on the screen it follows
    QSignalSpy screenChanged(containment, &Plasma::Containment::screenChanged);
    view->setOnPrimary(true);
    view->positioner()->updateContainmentScreen();
    QCOMPARE(latteScreenId(containment->screen()), primaryId);
#if !LATTE_LIBPLASMA_6_8_API
    //! containment->screen() is the corona's live answer there, so it would be right even if
    //! the update did nothing. What only the update causes is the containment re-reading it.
    QVERIFY(screenChanged.count() >= 1);
    QCOMPARE(containment->lastScreen(), primaryId);
#endif

    setContainmentScreen(containment, 99);

    //! an explicit view is on the screen it follows
    view->setOnPrimary(false);
    view->positioner()->updateContainmentScreen();
    QCOMPARE(latteScreenId(containment->screen()), otherId);
#if !LATTE_LIBPLASMA_6_8_API
    QCOMPARE(containment->lastScreen(), otherId);
#endif

    delete view;
}

void ViewContainmentScreenTest::geometryChangeOfAScreenTheViewLeftIsNotForwarded()
{
    QScreen *primary = m_corona->screenPool()->primaryScreen();
    QScreen *other = secondaryScreen();
    QVERIFY2(other, "needs the two screens of offscreen-two-screens.json");

    //! the constructor follows primary; no containment, so nothing arms the sync timer
    QScopedPointer<OriginalView> view(new OriginalView(m_corona, primary, false));
    view->positioner()->setScreenToFollow(other);
    view->positioner()->setScreenToFollow(primary);
    QCOMPARE(view->screen(), primary);

    //! setScreenToFollow emits the signal itself, so the spy starts after the switches.
    //! No event loop is spun below: that would let the screen sync timer run.
    QSignalSpy forwarded(view->positioner(), &ViewPart::Positioner::screenGeometryChanged);

    Q_EMIT other->geometryChanged(other->geometry());
    QCOMPARE(forwarded.count(), 0);

    Q_EMIT primary->geometryChanged(primary->geometry());
    QCOMPARE(forwarded.count(), 1);
}

void ViewContainmentScreenTest::followingTheSameScreenAgainDoesNotForwardItsGeometryTwice()
{
    QScreen *primary = m_corona->screenPool()->primaryScreen();
    QScreen *other = secondaryScreen();
    QVERIFY2(other, "needs the two screens of offscreen-two-screens.json");

    QScopedPointer<OriginalView> view(new OriginalView(m_corona, primary, false));

    //! the window ends up on another screen behind the positioner's back, and
    //! reconsiderScreen() answers by following the same screen again
    view->setScreen(other);
    QCOMPARE(view->screen(), other);
    view->positioner()->setScreenToFollow(primary);
    QCOMPARE(view->screen(), primary);

    QSignalSpy forwarded(view->positioner(), &ViewPart::Positioner::screenGeometryChanged);
    Q_EMIT primary->geometryChanged(primary->geometry());
    QCOMPARE(forwarded.count(), 1);
}

void ViewContainmentScreenTest::activitiesAreLimitedToTheOnesTheSessionKnows()
{
    //! The view has no containment and no layout, so it has no visibility manager and
    //! setActivities() only stores the list: nothing reacts to the change. Without a session
    //! bus the consumer usually knows no activity at all, which makes this a check that ids the
    //! session does not know are dropped, duplicates included. Keeping known ids and their
    //! order is covered by the activity set algebra test.
    QScopedPointer<OriginalView> view(new OriginalView(m_corona, m_corona->screenPool()->primaryScreen(), false));

    const QStringList known = m_corona->activitiesConsumer()->activities();
    const QString unknown = QStringLiteral("not-an-activity");
    QVERIFY(!known.contains(unknown));

    view->setActivities(QStringList{unknown} + known + QStringList{unknown});
    QCOMPARE(view->activities(), known);
}

QTEST_MAIN(ViewContainmentScreenTest)

#include "viewcontainmentscreentest.moc"
