/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// LayoutManager owns the containment's applet ordering and per-applet option lists (locked-zoom,
// colorizing-blocked, scheduled-destruction). Those lists drive what the QML side stores in the
// config, so a setter that emits a *Changed on a no-op write, or fails to emit on a real change,
// silently corrupts dock layout persistence. This drives the real object (no Plasma stack needed
// for these paths) and asserts each list/property mutator behaves: it changes the observable
// value, fires its NOTIFY exactly once on a real change, and stays silent on a redundant write.
// The masquerade index helpers are pure integer logic that the drag-and-drop path relies on for
// round-tripping a target index through a fake QPoint, so they're checked end-to-end too.
// The justify-splitter search is covered here as well: reordering anchors applets to the two
// splitters, so a search that skips a layout hands the reorder the wrong anchor (or none).
// restore() is covered through a manager wired to a real KConfigPropertyMap: the order it plans
// from the stored applet order is checked as a pure function, and the paths where the QML root
// builds no splitter or applet container must leave the layouts empty instead of dereferencing
// the missing item.
// The same fixture checks the config round trip of the applet-id lists (parsed on restore,
// written back on save, pruned of ids whose applet is gone) and where a widget dropped outside
// every layout ends up: at the nearer end of the layout closest to the pointer.

#include <QtTest>
#include <QGuiApplication>
#include <QObject>
#include <QPoint>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <KConfigPropertyMap>
#include <KCoreConfigSkeleton>
#include <KSharedConfig>

#include <PlasmaQuick/AppletQuickItem>

#include <plugin/lattetypes.h>

#include "layoutmanager.h"

using Latte::Containment::LayoutManager;

class LayoutManagerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void lockedZoomApplets_setAndSignal();
    void lockedZoomApplets_noSignalOnRedundantSet();
    void colorizingApplets_setAndSignal();
    void setOption_lockZoom_addRemove();
    void setOption_colorizing_addRemove();
    void setOption_unknownProperty_isNoOp();
    void scheduledDestruction_addRemoveAndSignal();
    void scheduledDestruction_idempotent();
    void splitterSearch_scansAllThreeLayouts();
    void splitterSearch_findsSplitterInMainOrEndLayout();
    void splitterSearch_toleratesUnsetLayouts();
    void itemPredicates_classifySplittersAndSpacers();
    void requestAppletsOrder_withoutLayoutsIsNoOp();
    void quickItemProperties_setAndSignal();
    void quickItemProperties_noSignalOnRedundantSet();
    void masqueradedIndex_roundTrip();
    void masqueradedIndex_isMasqueradedClassification();
    void justifySplitterIdConstant();
    void restore_justifyWithoutSplitterFactoryLeavesLayoutsEmpty();
    void addJustifySplitters_withoutSplitterFactoryIsNoOp();
    void addAppletItem_withoutContainerFactoryAddsNothing();
    void restore_justifyParksSplittersInStartAndEndLayouts();
    void plannedAppletOrder_data();
    void plannedAppletOrder();
    void restore_readsOptionListsAndDropsIdsOfMissingApplets();
    void restore_emptyStoredListsGiveEmptyLists();
    void optionChange_afterRestoreIsWrittenToConfig();
    void removedApplet_isDroppedFromOptionListsOnNextSave();
    void dropOutsideLayouts_landsAtNearerEndOfMainLayout_data();
    void dropOutsideLayouts_landsAtNearerEndOfMainLayout();
    void dropBesideStartLayout_landsAtItsNearerEnd_data();
    void dropBesideStartLayout_landsAtItsNearerEnd();
    void dropBesideEndLayout_landsAtItsNearerEnd_data();
    void dropBesideEndLayout_landsAtItsNearerEnd();
};

void LayoutManagerTest::lockedZoomApplets_setAndSignal()
{
    LayoutManager lm(nullptr);
    QSignalSpy spy(&lm, &LayoutManager::lockedZoomAppletsChanged);
    QVERIFY(spy.isValid());

    QVERIFY(lm.lockedZoomApplets().isEmpty());

    const QList<int> applets{3, 7, 11};
    lm.requestAppletsInLockedZoom(applets);

    QCOMPARE(lm.lockedZoomApplets(), applets);
    QCOMPARE(spy.count(), 1);
}

void LayoutManagerTest::lockedZoomApplets_noSignalOnRedundantSet()
{
    LayoutManager lm(nullptr);
    const QList<int> applets{5, 9};
    lm.requestAppletsInLockedZoom(applets);

    QSignalSpy spy(&lm, &LayoutManager::lockedZoomAppletsChanged);
    // Same value again: the setter early-returns, so no NOTIFY.
    lm.requestAppletsInLockedZoom(applets);

    QCOMPARE(lm.lockedZoomApplets(), applets);
    QCOMPARE(spy.count(), 0);
}

void LayoutManagerTest::colorizingApplets_setAndSignal()
{
    LayoutManager lm(nullptr);
    QSignalSpy spy(&lm, &LayoutManager::userBlocksColorizingAppletsChanged);
    QVERIFY(spy.isValid());

    const QList<int> applets{2, 4, 8};
    lm.requestAppletsDisabledColoring(applets);

    QCOMPARE(lm.userBlocksColorizingApplets(), applets);
    QCOMPARE(spy.count(), 1);

    // Redundant write stays silent.
    lm.requestAppletsDisabledColoring(applets);
    QCOMPARE(spy.count(), 1);
}

void LayoutManagerTest::setOption_lockZoom_addRemove()
{
    LayoutManager lm(nullptr);
    QSignalSpy spy(&lm, &LayoutManager::lockedZoomAppletsChanged);

    // Enable for id 12 -> appended.
    lm.setOption(12, QStringLiteral("lockZoom"), true);
    QCOMPARE(lm.lockedZoomApplets(), QList<int>{12});
    QCOMPARE(spy.count(), 1);

    // Enabling an already-locked id is a no-op (the contains() guard).
    lm.setOption(12, QStringLiteral("lockZoom"), true);
    QCOMPARE(lm.lockedZoomApplets(), QList<int>{12});
    QCOMPARE(spy.count(), 1);

    // Add a second, then remove the first.
    lm.setOption(20, QStringLiteral("lockZoom"), true);
    QCOMPARE(spy.count(), 2);
    QCOMPARE(lm.lockedZoomApplets(), (QList<int>{12, 20}));

    lm.setOption(12, QStringLiteral("lockZoom"), false);
    QCOMPARE(lm.lockedZoomApplets(), QList<int>{20});
    QCOMPARE(spy.count(), 3);

    // Disabling an id that isn't locked is a no-op.
    lm.setOption(999, QStringLiteral("lockZoom"), false);
    QCOMPARE(spy.count(), 3);
}

void LayoutManagerTest::setOption_colorizing_addRemove()
{
    LayoutManager lm(nullptr);
    QSignalSpy spy(&lm, &LayoutManager::userBlocksColorizingAppletsChanged);

    lm.setOption(3, QStringLiteral("userBlocksColorizing"), true);
    QCOMPARE(lm.userBlocksColorizingApplets(), QList<int>{3});
    QCOMPARE(spy.count(), 1);

    lm.setOption(3, QStringLiteral("userBlocksColorizing"), false);
    QVERIFY(lm.userBlocksColorizingApplets().isEmpty());
    QCOMPARE(spy.count(), 2);
}

void LayoutManagerTest::setOption_unknownProperty_isNoOp()
{
    LayoutManager lm(nullptr);
    QSignalSpy lockSpy(&lm, &LayoutManager::lockedZoomAppletsChanged);
    QSignalSpy colorSpy(&lm, &LayoutManager::userBlocksColorizingAppletsChanged);

    // A property name LayoutManager doesn't know must touch nothing.
    lm.setOption(7, QStringLiteral("somethingElse"), true);

    QVERIFY(lm.lockedZoomApplets().isEmpty());
    QVERIFY(lm.userBlocksColorizingApplets().isEmpty());
    QCOMPARE(lockSpy.count(), 0);
    QCOMPARE(colorSpy.count(), 0);
}

void LayoutManagerTest::scheduledDestruction_addRemoveAndSignal()
{
    LayoutManager lm(nullptr);
    QSignalSpy spy(&lm, &LayoutManager::appletsInScheduledDestructionChanged);

    QVERIFY(lm.appletsInScheduledDestruction().isEmpty());

    // With no layouts wired, appletItem(id) resolves to nullptr but the id key is still tracked.
    lm.setAppletInScheduledDestruction(42, true);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(lm.appletsInScheduledDestruction(), QList<int>{42});

    lm.setAppletInScheduledDestruction(42, false);
    QCOMPARE(spy.count(), 2);
    QVERIFY(lm.appletsInScheduledDestruction().isEmpty());
}

void LayoutManagerTest::scheduledDestruction_idempotent()
{
    LayoutManager lm(nullptr);
    QSignalSpy spy(&lm, &LayoutManager::appletsInScheduledDestructionChanged);

    lm.setAppletInScheduledDestruction(5, true);
    QCOMPARE(spy.count(), 1);

    // Re-enabling an already-scheduled id changes nothing and stays silent.
    lm.setAppletInScheduledDestruction(5, true);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(lm.appletsInScheduledDestruction(), QList<int>{5});

    // Disabling an id that was never scheduled is also a no-op.
    lm.setAppletInScheduledDestruction(123, false);
    QCOMPARE(spy.count(), 1);
}

//! Builds a child of @p parent that answers the isInternalViewSplitter property the way
//! JustifySplitter.qml does, so the manager's splitter search treats it as a real splitter.
static QQuickItem *addSplitter(QQuickItem *parent, bool isSplitter)
{
    QQuickItem *item = new QQuickItem(parent);
    item->setProperty("isInternalViewSplitter", isSplitter);
    return item;
}

void LayoutManagerTest::splitterSearch_scansAllThreeLayouts()
{
    LayoutManager lm(nullptr);

    QQuickItem start, main, end;
    lm.setStartLayout(&start);
    lm.setMainLayout(&main);
    lm.setEndLayout(&end);

    // Both splitters parked in the start layout with a plain applet between them. firstSplitter
    // walks start -> main -> end, lastSplitter must walk the mirror end -> main -> start.
    QQuickItem *first = addSplitter(&start, true);
    addSplitter(&start, false);
    QQuickItem *last = addSplitter(&start, true);

    QCOMPARE(lm.firstSplitter(), first);
    QCOMPARE(lm.lastSplitter(), last);
}

void LayoutManagerTest::splitterSearch_findsSplitterInMainOrEndLayout()
{
    QQuickItem start, main, end;

    {
        // The transient state right after addJustifySplittersInMainLayout(): both splitters sit
        // in the main layout because the justify move has not run yet.
        LayoutManager lm(nullptr);
        lm.setStartLayout(&start);
        lm.setMainLayout(&main);
        lm.setEndLayout(&end);

        QQuickItem *first = addSplitter(&main, true);
        addSplitter(&main, false);
        QQuickItem *last = addSplitter(&main, true);

        QCOMPARE(lm.firstSplitter(), first);
        QCOMPARE(lm.lastSplitter(), last);
    }

    // The end layout wins over the start layout for lastSplitter, and loses to it for
    // firstSplitter, whichever order the layouts were populated in.
    LayoutManager lm(nullptr);
    QQuickItem start2, main2, end2;
    lm.setStartLayout(&start2);
    lm.setMainLayout(&main2);
    lm.setEndLayout(&end2);

    QQuickItem *inStart = addSplitter(&start2, true);
    QQuickItem *inEnd = addSplitter(&end2, true);

    QCOMPARE(lm.firstSplitter(), inStart);
    QCOMPARE(lm.lastSplitter(), inEnd);
}

void LayoutManagerTest::splitterSearch_toleratesUnsetLayouts()
{
    // Before main.qml assigns the layouts every pointer is null; searching must answer "none"
    // instead of dereferencing.
    LayoutManager lm(nullptr);
    QCOMPARE(lm.firstSplitter(), nullptr);
    QCOMPARE(lm.lastSplitter(), nullptr);

    // Partially wired up is the same story: the two null layouts are skipped, not dereferenced.
    QQuickItem start;
    lm.setStartLayout(&start);
    QQuickItem *only = addSplitter(&start, true);

    QCOMPARE(lm.firstSplitter(), only);
    QCOMPARE(lm.lastSplitter(), only);
}

//! Mirrors ParabolicEdgeSpacer.qml, which answers isParabolicEdgeSpacer the way
//! JustifySplitter.qml answers isInternalViewSplitter.
static QQuickItem *addParabolicSpacer(QQuickItem *parent, bool isSpacer)
{
    QQuickItem *item = new QQuickItem(parent);
    item->setProperty("isParabolicEdgeSpacer", isSpacer);
    return item;
}

void LayoutManagerTest::itemPredicates_classifySplittersAndSpacers()
{
    // Every layout scan asks these two questions of each child, and both answers steer whether
    // the item is treated as a real applet. A splitter that reads as an applet lands in the
    // saved order and corrupts the config; a spacer that reads as an applet shifts every
    // drag-and-drop index by one.
    QQuickItem parent;
    QQuickItem *splitter = addSplitter(&parent, true);
    QQuickItem *plainChild = addSplitter(&parent, false);
    QQuickItem *spacer = addParabolicSpacer(&parent, true);
    QQuickItem *notSpacer = addParabolicSpacer(&parent, false);

    QVERIFY(LayoutManager::isJustifySplitter(splitter));
    QVERIFY(!LayoutManager::isJustifySplitter(plainChild));
    QVERIFY(!LayoutManager::isJustifySplitter(spacer));

    QVERIFY(LayoutManager::isParabolicSpacer(spacer));
    QVERIFY(!LayoutManager::isParabolicSpacer(notSpacer));
    QVERIFY(!LayoutManager::isParabolicSpacer(splitter));

    // A bare item never declares either property, so the read yields an invalid QVariant.
    QQuickItem undeclared;
    QVERIFY(!LayoutManager::isJustifySplitter(&undeclared));
    QVERIFY(!LayoutManager::isParabolicSpacer(&undeclared));

    QVERIFY(!LayoutManager::isJustifySplitter(nullptr));
    QVERIFY(!LayoutManager::isParabolicSpacer(nullptr));
}

void LayoutManagerTest::requestAppletsOrder_withoutLayoutsIsNoOp()
{
    // Reordering reads the containment configuration and the three layouts; with none of them
    // present it must bail out rather than dereference.
    LayoutManager lm(nullptr);
    lm.requestAppletsOrder({1, LayoutManager::JUSTIFYSPLITTERID, 2});
    QVERIFY(lm.order().isEmpty());
}

void LayoutManagerTest::quickItemProperties_setAndSignal()
{
    LayoutManager lm(nullptr);

    QQuickItem root, mainL, startL, endL, dnd, metrics;

    QSignalSpy rootSpy(&lm, &LayoutManager::rootItemChanged);
    QSignalSpy mainSpy(&lm, &LayoutManager::mainLayoutChanged);
    QSignalSpy startSpy(&lm, &LayoutManager::startLayoutChanged);
    QSignalSpy endSpy(&lm, &LayoutManager::endLayoutChanged);
    QSignalSpy dndSpy(&lm, &LayoutManager::dndSpacerChanged);
    QSignalSpy metricsSpy(&lm, &LayoutManager::metricsChanged);

    lm.setRootItem(&root);
    lm.setMainLayout(&mainL);
    lm.setStartLayout(&startL);
    lm.setEndLayout(&endL);
    lm.setDndSpacer(&dnd);
    lm.setMetrics(&metrics);

    QCOMPARE(lm.rootItem(), &root);
    QCOMPARE(lm.mainLayout(), &mainL);
    QCOMPARE(lm.startLayout(), &startL);
    QCOMPARE(lm.endLayout(), &endL);
    QCOMPARE(lm.dndSpacer(), &dnd);
    QCOMPARE(lm.metrics(), &metrics);

    QCOMPARE(rootSpy.count(), 1);
    QCOMPARE(mainSpy.count(), 1);
    QCOMPARE(startSpy.count(), 1);
    QCOMPARE(endSpy.count(), 1);
    QCOMPARE(dndSpy.count(), 1);
    QCOMPARE(metricsSpy.count(), 1);
}

void LayoutManagerTest::quickItemProperties_noSignalOnRedundantSet()
{
    LayoutManager lm(nullptr);
    QQuickItem mainL;
    lm.setMainLayout(&mainL);

    QSignalSpy mainSpy(&lm, &LayoutManager::mainLayoutChanged);
    lm.setMainLayout(&mainL); // same pointer -> no emit
    QCOMPARE(mainSpy.count(), 0);
    QCOMPARE(lm.mainLayout(), &mainL);
}

void LayoutManagerTest::masqueradedIndex_roundTrip()
{
    LayoutManager lm(nullptr);

    for (int index : {0, 1, 5, 42, 1000}) {
        QPoint p = lm.indexToMasquearadedPoint(index);
        // Encoded as a degenerate diagonal point so it can't collide with a real coordinate.
        QCOMPARE(p.x(), p.y());
        QVERIFY(lm.isMasqueradedIndex(p.x(), p.y()));
        QCOMPARE(lm.masquearadedIndex(p.x(), p.y()), index);
    }
}

void LayoutManagerTest::masqueradedIndex_isMasqueradedClassification()
{
    LayoutManager lm(nullptr);

    // Real on-screen coordinates are positive and unequal -> never classified as masqueraded.
    QVERIFY(!lm.isMasqueradedIndex(10, 20));
    QVERIFY(!lm.isMasqueradedIndex(100, 100)); // equal but well above the base threshold
    QVERIFY(!lm.isMasqueradedIndex(0, 0));

    // The base itself (index 0) is the boundary and must classify as masqueraded.
    QPoint base = lm.indexToMasquearadedPoint(0);
    QVERIFY(lm.isMasqueradedIndex(base.x(), base.y()));

    // x != y is rejected even when both are deep in the masquerade range.
    QVERIFY(!lm.isMasqueradedIndex(base.x(), base.y() - 1));
}

void LayoutManagerTest::justifySplitterIdConstant()
{
    // The justify-splitter sentinel must stay distinct from any real applet id (ids are positive)
    // and from -1, the "no stored position" value of splitterPosition/splitterPosition2.
    QCOMPARE(LayoutManager::JUSTIFYSPLITTERID, -10);
    QVERIFY(LayoutManager::JUSTIFYSPLITTERID < 0);
    QVERIFY(LayoutManager::JUSTIFYSPLITTERID != -1);
}

//! A manager wired to a KConfigPropertyMap backed by a skeleton on a file in a temporary
//! directory, with bare layouts and a bare root item. The plasmoid is a plain QObject that only
//! answers "configuration", so the applet list is empty and nothing touches Plasma or the real
//! config home. A bare root has neither createAppletItem nor createJustifySplitter, so every
//! item the manager asks it for comes back null.
struct ConfiguredManager
{
    QTemporaryDir dir;
    KSharedConfig::Ptr config;
    int alignment{0};
    int splitterPosition{-1};
    int splitterPosition2{-1};
    QString appletOrder;
    QString lockedZoomApplets;
    QString userBlocksColorizingApplets;
    KCoreConfigSkeleton skeleton;
    std::unique_ptr<KConfigPropertyMap> map; //built after the skeleton items exist, it snapshots them
    QObject plasmoid;
    QQuickItem root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    LayoutManager lm;

    static KSharedConfig::Ptr openConfig(const QTemporaryDir &dir)
    {
        return KSharedConfig::openConfig(dir.filePath(QStringLiteral("containmentrc")), KConfig::SimpleConfig);
    }

    explicit ConfiguredManager(int alignmentValue)
        : config(openConfig(dir)), alignment(alignmentValue), skeleton(config)
    {
        skeleton.addItemInt(QStringLiteral("alignment"), alignment, alignmentValue);
        skeleton.addItemInt(QStringLiteral("splitterPosition"), splitterPosition, -1);
        skeleton.addItemInt(QStringLiteral("splitterPosition2"), splitterPosition2, -1);
        skeleton.addItemString(Latte::ConfigKeys::APPLETORDER, appletOrder);
        skeleton.addItemString(Latte::ConfigKeys::LOCKEDZOOMAPPLETS, lockedZoomApplets);
        skeleton.addItemString(Latte::ConfigKeys::USERBLOCKSCOLORIZINGAPPLETS, userBlocksColorizingApplets);

        map = std::make_unique<KConfigPropertyMap>(&skeleton);
        plasmoid.setProperty("configuration", QVariant::fromValue<QObject *>(map.get()));
        lm.setPlasmoid(&plasmoid);
        lm.setStartLayout(&start);
        lm.setMainLayout(&main);
        lm.setEndLayout(&end);
        lm.setRootItem(&root);
    }
};

void LayoutManagerTest::restore_justifyWithoutSplitterFactoryLeavesLayoutsEmpty()
{
    ConfiguredManager fixture(Latte::Types::Justify);

    fixture.lm.restore();

    QVERIFY(fixture.start.childItems().isEmpty());
    QVERIFY(fixture.main.childItems().isEmpty());
    QVERIFY(fixture.end.childItems().isEmpty());
    QVERIFY(fixture.lm.appletOrder().isEmpty());
}

void LayoutManagerTest::addJustifySplitters_withoutSplitterFactoryIsNoOp()
{
    ConfiguredManager fixture(Latte::Types::Justify);

    fixture.lm.addJustifySplittersInMainLayout();

    QVERIFY(fixture.main.childItems().isEmpty());
}

void LayoutManagerTest::addAppletItem_withoutContainerFactoryAddsNothing()
{
    ConfiguredManager fixture(Latte::Types::Justify);

    QQuickItem dndSpacer(&fixture.root);
    fixture.lm.setDndSpacer(&dndSpacer);

    // An applet-less graphic item still passes appletGraphicItem(), and the bare root builds no
    // container, so there is nothing to put at the end of the main layout.
    PlasmaQuick::AppletQuickItem appletItem;
    fixture.lm.addAppletItem(&appletItem, -1, -1);

    QVERIFY(fixture.main.childItems().isEmpty());
}

void LayoutManagerTest::restore_justifyParksSplittersInStartAndEndLayouts()
{
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(QByteArrayLiteral(
                          "import QtQuick\n"
                          "Item {\n"
                          "    id: root\n"
                          "    function createAppletItem(applet) { return null }\n"
                          "    function createJustifySplitter() {\n"
                          "        return Qt.createQmlObject('import QtQuick; Item { property bool isInternalViewSplitter: true }', root)\n"
                          "    }\n"
                          "}\n"),
                      QUrl());
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> created(component.create());
    QVERIFY(created);
    QQuickItem *qmlRoot = qobject_cast<QQuickItem *>(created.get());
    QVERIFY(qmlRoot);

    ConfiguredManager fixture(Latte::Types::Justify);
    fixture.lm.setRootItem(qmlRoot);

    fixture.lm.restore();

    QCOMPARE(fixture.start.childItems().count(), 1);
    QVERIFY(LayoutManager::isJustifySplitter(fixture.start.childItems().first()));
    QCOMPARE(fixture.end.childItems().count(), 1);
    QVERIFY(LayoutManager::isJustifySplitter(fixture.end.childItems().first()));
    QVERIFY(fixture.main.childItems().isEmpty());
    QCOMPARE(fixture.lm.splitterPosition(), 1);
    QCOMPARE(fixture.lm.splitterPosition2(), 2);
    QCOMPARE(fixture.lm.order(), (QList<int>{LayoutManager::JUSTIFYSPLITTERID, LayoutManager::JUSTIFYSPLITTERID}));
}

void LayoutManagerTest::plannedAppletOrder_data()
{
    QTest::addColumn<QList<int>>("recorded");
    QTest::addColumn<QList<int>>("loaded");
    QTest::addColumn<bool>("justify");
    QTest::addColumn<int>("position");
    QTest::addColumn<int>("position2");
    QTest::addColumn<QList<int>>("expected");

    const int S = LayoutManager::JUSTIFYSPLITTERID;

    QTest::newRow("plain order kept") << QList<int>{3, 1, 2} << QList<int>{1, 2, 3} << false << -1 << -1 << QList<int>{3, 1, 2};
    QTest::newRow("unloaded ids dropped") << QList<int>{3, 9, 1} << QList<int>{1, 3} << false << -1 << -1 << QList<int>{3, 1};
    QTest::newRow("unrecorded applets appended in containment order") << QList<int>{2} << QList<int>{5, 2, 4} << false << -1 << -1 << QList<int>{2, 5, 4};
    QTest::newRow("empty record") << QList<int>{} << QList<int>{4, 1} << false << -1 << -1 << QList<int>{4, 1};
    QTest::newRow("positions ignored when not justify") << QList<int>{1, 2} << QList<int>{1, 2} << false << 1 << 3 << QList<int>{1, 2};
    QTest::newRow("justify, stored positions") << QList<int>{1, 2, 3} << QList<int>{1, 2, 3} << true << 2 << 4 << QList<int>{1, S, 2, S, 3};
    QTest::newRow("justify, no stored positions") << QList<int>{1, 2} << QList<int>{1, 2} << true << -1 << -1 << QList<int>{S, 1, 2, S};
    QTest::newRow("justify, one position missing") << QList<int>{1, 2} << QList<int>{1, 2} << true << 2 << -1 << QList<int>{S, 1, 2, S};
    QTest::newRow("splitters placed before dead ids are dropped") << QList<int>{9, 1, 2, 3} << QList<int>{1, 2, 3} << true << 3 << 5 << QList<int>{1, S, 2, S, 3};
    QTest::newRow("justify, unrecorded applet goes after the second splitter") << QList<int>{1, 2} << QList<int>{1, 2, 7} << true << 2 << 3 << QList<int>{1, S, S, 2, 7};
    QTest::newRow("position zero clamps to the front") << QList<int>{1, 2} << QList<int>{1, 2} << true << 0 << 3 << QList<int>{S, 1, S, 2};
    QTest::newRow("position past the end clamps to the back") << QList<int>{1, 2} << QList<int>{1, 2} << true << 1 << 99 << QList<int>{S, 1, 2, S};
    QTest::newRow("duplicate id planned once") << QList<int>{1, 2, 1} << QList<int>{1, 2} << false << -1 << -1 << QList<int>{1, 2};
    QTest::newRow("stored non-positive entries are not splitters") << QList<int>{1, -1, 0, -10, 2} << QList<int>{1, 2} << true << 1 << 6 << QList<int>{S, 1, S, 2};
}

void LayoutManagerTest::plannedAppletOrder()
{
    QFETCH(QList<int>, recorded);
    QFETCH(QList<int>, loaded);
    QFETCH(bool, justify);
    QFETCH(int, position);
    QFETCH(int, position2);
    QFETCH(QList<int>, expected);

    QCOMPARE(LayoutManager::plannedAppletOrder(recorded, loaded, justify, position, position2), expected);
}

//! Puts an item in @p layout that looks like a container to save(): its "applet" property
//! is an object whose "id" property is @p id.
static QQuickItem *addApplet(QQuickItem *layout, int id)
{
    QQuickItem *item = new QQuickItem(layout);
    QObject *applet = new QObject(item);
    applet->setProperty("id", id);
    item->setProperty("applet", QVariant::fromValue<QObject *>(applet));
    return item;
}

//! Lays the three layouts out on one row of the root, each 100x40 with a 100 px gap between
//! them, the start layout at @p offset.
static void placeLayouts(ConfiguredManager &fixture, qreal offset = 0)
{
    QQuickItem *layouts[] = {&fixture.start, &fixture.main, &fixture.end};
    for (int i = 0; i < 3; ++i) {
        layouts[i]->setParentItem(&fixture.root);
        layouts[i]->setPosition(QPointF(offset + i * 200, 0));
        layouts[i]->setSize(QSizeF(100, 40));
    }
}

static QQuickItem *addPlainChild(QQuickItem *layout)
{
    QQuickItem *child = new QQuickItem(layout);
    child->setSize(QSizeF(20, 40));
    return child;
}

void LayoutManagerTest::restore_readsOptionListsAndDropsIdsOfMissingApplets()
{
    ConfiguredManager fixture(Latte::Types::Center);
    addApplet(&fixture.main, 3);
    addApplet(&fixture.main, 7);
    fixture.map->insert(Latte::ConfigKeys::LOCKEDZOOMAPPLETS, QStringLiteral("3;9;"));
    fixture.map->insert(Latte::ConfigKeys::USERBLOCKSCOLORIZINGAPPLETS, QStringLiteral("7;9"));

    fixture.lm.restore();

    QCOMPARE(fixture.lm.appletOrder(), (QList<int>{3, 7}));
    QCOMPARE(fixture.lm.lockedZoomApplets(), (QList<int>{3}));
    QCOMPARE(fixture.lm.userBlocksColorizingApplets(), (QList<int>{7}));
    QCOMPARE((*fixture.map)[Latte::ConfigKeys::APPLETORDER].toString(), QStringLiteral("3;7"));
}

void LayoutManagerTest::restore_emptyStoredListsGiveEmptyLists()
{
    ConfiguredManager fixture(Latte::Types::Center);
    fixture.map->insert(Latte::ConfigKeys::LOCKEDZOOMAPPLETS, QString());
    fixture.map->insert(Latte::ConfigKeys::USERBLOCKSCOLORIZINGAPPLETS, QString());

    fixture.lm.restore();

    QVERIFY(fixture.lm.appletOrder().isEmpty());
    QVERIFY(fixture.lm.lockedZoomApplets().isEmpty());
    QVERIFY(fixture.lm.userBlocksColorizingApplets().isEmpty());
}

void LayoutManagerTest::optionChange_afterRestoreIsWrittenToConfig()
{
    ConfiguredManager fixture(Latte::Types::Center);
    addApplet(&fixture.main, 3);
    addApplet(&fixture.main, 7);
    fixture.map->insert(Latte::ConfigKeys::LOCKEDZOOMAPPLETS, QStringLiteral("3"));
    fixture.lm.restore();

    fixture.lm.setOption(7, QStringLiteral("lockZoom"), true);

    QCOMPARE((*fixture.map)[Latte::ConfigKeys::LOCKEDZOOMAPPLETS].toString(), QStringLiteral("3;7"));
}

void LayoutManagerTest::removedApplet_isDroppedFromOptionListsOnNextSave()
{
    ConfiguredManager fixture(Latte::Types::Center);
    addApplet(&fixture.main, 3);
    QQuickItem *seven = addApplet(&fixture.main, 7);
    fixture.map->insert(Latte::ConfigKeys::LOCKEDZOOMAPPLETS, QStringLiteral("3;7"));
    fixture.map->insert(Latte::ConfigKeys::USERBLOCKSCOLORIZINGAPPLETS, QStringLiteral("7"));
    fixture.lm.restore();
    QCOMPARE(fixture.lm.lockedZoomApplets(), (QList<int>{3, 7}));
    QCOMPARE(fixture.lm.userBlocksColorizingApplets(), (QList<int>{7}));

    seven->setParentItem(nullptr);
    delete seven;
    fixture.lm.save();

    QCOMPARE(fixture.lm.appletOrder(), (QList<int>{3}));
    QCOMPARE(fixture.lm.lockedZoomApplets(), (QList<int>{3}));
    QVERIFY(fixture.lm.userBlocksColorizingApplets().isEmpty());
    QCOMPARE((*fixture.map)[Latte::ConfigKeys::LOCKEDZOOMAPPLETS].toString(), QStringLiteral("3"));
    QCOMPARE((*fixture.map)[Latte::ConfigKeys::USERBLOCKSCOLORIZINGAPPLETS].toString(), QString());
}

void LayoutManagerTest::dropOutsideLayouts_landsAtNearerEndOfMainLayout_data()
{
    QTest::addColumn<bool>("hasChild");
    QTest::addColumn<int>("x");
    QTest::addColumn<bool>("itemFirst");

    QTest::newRow("before the layout") << true << 190 << true;
    QTest::newRow("past the layout") << true << 310 << false;
    QTest::newRow("empty layout, before") << false << 190 << true;
    QTest::newRow("empty layout, past") << false << 310 << true;
}

void LayoutManagerTest::dropOutsideLayouts_landsAtNearerEndOfMainLayout()
{
    QFETCH(bool, hasChild);
    QFETCH(int, x);
    QFETCH(bool, itemFirst);

    ConfiguredManager fixture(Latte::Types::Center);
    placeLayouts(fixture);
    QQuickItem *a = hasChild ? addPlainChild(&fixture.main) : nullptr;
    QQuickItem item;

    fixture.lm.insertAtCoordinates(&item, x, 20);

    QList<QQuickItem *> expected;
    if (!a) {
        expected = {&item};
    } else if (itemFirst) {
        expected = {&item, a};
    } else {
        expected = {a, &item};
    }
    QCOMPARE(fixture.main.childItems(), expected);
}

void LayoutManagerTest::dropBesideStartLayout_landsAtItsNearerEnd_data()
{
    QTest::addColumn<qreal>("offset");
    QTest::addColumn<bool>("withSplitter");
    QTest::addColumn<int>("x");
    QTest::addColumn<bool>("itemBeforeChild");

    QTest::newRow("past the start layout") << qreal(0) << false << 110 << false;
    QTest::newRow("before the start layout") << qreal(50) << false << 40 << true;
    QTest::newRow("past the start layout, splitter last") << qreal(0) << true << 110 << false;
}

void LayoutManagerTest::dropBesideStartLayout_landsAtItsNearerEnd()
{
    QFETCH(qreal, offset);
    QFETCH(bool, withSplitter);
    QFETCH(int, x);
    QFETCH(bool, itemBeforeChild);

    ConfiguredManager fixture(Latte::Types::Justify);
    placeLayouts(fixture, offset);
    QQuickItem *a = addPlainChild(&fixture.start);
    QQuickItem *splitter = withSplitter ? addSplitter(&fixture.start, true) : nullptr;
    QQuickItem item;

    fixture.lm.insertAtCoordinates(&item, x, 20);

    QList<QQuickItem *> expected;
    if (itemBeforeChild) {
        expected = {&item, a};
    } else {
        expected = {a, &item};
    }
    if (splitter) {
        expected << splitter;
    }
    QCOMPARE(fixture.start.childItems(), expected);
}

void LayoutManagerTest::dropBesideEndLayout_landsAtItsNearerEnd_data()
{
    QTest::addColumn<int>("x");
    QTest::addColumn<bool>("itemFirst");

    QTest::newRow("past the end layout") << 510 << false;
    QTest::newRow("before the end layout") << 390 << true;
}

void LayoutManagerTest::dropBesideEndLayout_landsAtItsNearerEnd()
{
    QFETCH(int, x);
    QFETCH(bool, itemFirst);

    ConfiguredManager fixture(Latte::Types::Justify);
    placeLayouts(fixture);
    QQuickItem *a = addPlainChild(&fixture.end);
    QQuickItem item;

    fixture.lm.insertAtCoordinates(&item, x, 20);

    const QList<QQuickItem *> expected = itemFirst ? QList<QQuickItem *>{&item, a} : QList<QQuickItem *>{a, &item};
    QCOMPARE(fixture.end.childItems(), expected);
}

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    LayoutManagerTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "layoutmanagertest.moc"
