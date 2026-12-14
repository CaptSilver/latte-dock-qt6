/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/view/tasksmodel.h"
#include "../app/view/indicator/indicatorinfo.h"
#include "appletitemfixture.h"

#include <QGuiApplication>
#include <QObject>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QVariant>

#include <PlasmaQuick/AppletQuickItem>

using Latte::ViewPart::TasksModel;
using Info = Latte::ViewPart::IndicatorPart::Info;

//! Armed in main() before the application object exists.
static AppletItemSandbox s_sandbox;

class ViewModelsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // TasksModel
    void tasksModel_emptyState();
    void tasksModel_roleNames();
    void tasksModel_addEmitsInsertAndCount();
    void tasksModel_addDedupesSamePlasmoid();
    void tasksModel_dataReturnsPlasmoidAtUserRole();
    void tasksModel_dataOutOfRangeIsInvalid();
    void tasksModel_dataNonUserRoleIsInvalid();
    void tasksModel_removeEmitsRemoveAndCount();
    void tasksModel_removeUnknownIsNoOp();
    void tasksModel_removeNullIsNoOp();
    void tasksModel_addNullIsNoOp();
    void tasksModel_addWhileWaitingDoesNotDuplicate();
    void tasksModel_removeWhileWaitingClearsIt();
    void tasksModel_rowCountOfAValidParentIsZero();
    void tasksModel_itemHasALiveApplet();
    void tasksModel_deletedAppletLeavesTheModel();
    void sandbox_redirectLandedInTheTempDir();

    // IndicatorPart::Info
    void info_defaults();
    void info_boolPropertiesSetGetAndSignal();
    void info_intPropertySetGetAndSignal();
    void info_floatPropertiesSetGetAndSignal();
    void info_signalFiresOnlyOnRealChange();
};

// ---------- TasksModel ----------

void ViewModelsTest::tasksModel_emptyState()
{
    TasksModel model;
    QCOMPARE(model.count(), 0);
    QCOMPARE(model.rowCount(), 0);
}

void ViewModelsTest::tasksModel_roleNames()
{
    TasksModel model;
    const auto roles = model.roleNames();
    QCOMPARE(roles.value(Qt::UserRole), QByteArrayLiteral("tasks"));
}

void ViewModelsTest::tasksModel_addEmitsInsertAndCount()
{
    TasksModel model;
    QSignalSpy insertSpy(&model, &QAbstractItemModel::rowsInserted);
    QSignalSpy countSpy(&model, &TasksModel::countChanged);

    HostedAppletItem itemHost(s_sandbox);
    QVERIFY(itemHost.item());
    PlasmaQuick::AppletQuickItem &item = *itemHost.item();
    model.addTask(&item);

    QCOMPARE(model.count(), 1);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(insertSpy.count(), 1);
    QCOMPARE(countSpy.count(), 1);

    // The inserted range is [0, 0] for the first element.
    const auto args = insertSpy.takeFirst();
    QCOMPARE(args.at(1).toInt(), 0);
    QCOMPARE(args.at(2).toInt(), 0);
}

//! A null plasmoid used to reach the applet connect, which dereferences it.
void ViewModelsTest::tasksModel_addNullIsNoOp()
{
    TasksModel model;
    QSignalSpy countSpy(&model, &TasksModel::countChanged);

    model.addTask(nullptr);

    QCOMPARE(model.count(), 0);
    QCOMPARE(countSpy.count(), 0);
}

//! Removing a widget parks it in the waiting list so undo can bring it back. It
//! is still known to the model while it sits there, so a second addTask must not
//! append a row -- otherwise the restore appends another and one plasmoid ends up
//! with two rows.
void ViewModelsTest::tasksModel_addWhileWaitingDoesNotDuplicate()
{
    TasksModel model;
    HostedAppletItem itemHost(s_sandbox);
    QVERIFY(itemHost.item());
    PlasmaQuick::AppletQuickItem &item = *itemHost.item();

    model.addTask(&item);
    QCOMPARE(model.count(), 1);

    QVERIFY(QMetaObject::invokeMethod(&model, "moveIntoWaitingTasks",
                                      Q_ARG(PlasmaQuick::AppletQuickItem *, &item)));
    QCOMPARE(model.count(), 0);

    model.addTask(&item);
    QCOMPARE(model.count(), 0);

    QVERIFY(QMetaObject::invokeMethod(&model, "restoreFromWaitingTasks",
                                      Q_ARG(PlasmaQuick::AppletQuickItem *, &item)));
    QCOMPARE(model.count(), 1);
}

//! Removing for real while parked must forget it, or a later restore resurrects a
//! widget the user already deleted.
void ViewModelsTest::tasksModel_removeWhileWaitingClearsIt()
{
    TasksModel model;
    HostedAppletItem itemHost(s_sandbox);
    QVERIFY(itemHost.item());
    PlasmaQuick::AppletQuickItem &item = *itemHost.item();

    model.addTask(&item);
    QVERIFY(QMetaObject::invokeMethod(&model, "moveIntoWaitingTasks",
                                      Q_ARG(PlasmaQuick::AppletQuickItem *, &item)));

    model.removeTask(&item);

    QVERIFY(QMetaObject::invokeMethod(&model, "restoreFromWaitingTasks",
                                      Q_ARG(PlasmaQuick::AppletQuickItem *, &item)));
    QCOMPARE(model.count(), 0);
}

void ViewModelsTest::tasksModel_rowCountOfAValidParentIsZero()
{
    TasksModel model;
    HostedAppletItem itemHost(s_sandbox);
    QVERIFY(itemHost.item());
    PlasmaQuick::AppletQuickItem &item = *itemHost.item();
    model.addTask(&item);

    QCOMPARE(model.rowCount(QModelIndex()), 1);
    QCOMPARE(model.rowCount(model.index(0, 0)), 0);
}

void ViewModelsTest::tasksModel_addDedupesSamePlasmoid()
{
    TasksModel model;
    HostedAppletItem itemHost(s_sandbox);
    QVERIFY(itemHost.item());
    PlasmaQuick::AppletQuickItem &item = *itemHost.item();

    model.addTask(&item);
    QCOMPARE(model.count(), 1);

    QSignalSpy countSpy(&model, &TasksModel::countChanged);
    // Adding the same plasmoid again is rejected by the contains() guard.
    model.addTask(&item);
    QCOMPARE(model.count(), 1);
    QCOMPARE(countSpy.count(), 0);
}

void ViewModelsTest::tasksModel_dataReturnsPlasmoidAtUserRole()
{
    TasksModel model;
    HostedAppletItem firstHost(s_sandbox);
    QVERIFY(firstHost.item());
    PlasmaQuick::AppletQuickItem &first = *firstHost.item();
    HostedAppletItem secondHost(s_sandbox);
    QVERIFY(secondHost.item());
    PlasmaQuick::AppletQuickItem &second = *secondHost.item();
    model.addTask(&first);
    model.addTask(&second);

    QCOMPARE(model.count(), 2);

    auto *got0 = model.data(model.index(0, 0), Qt::UserRole).value<PlasmaQuick::AppletQuickItem *>();
    auto *got1 = model.data(model.index(1, 0), Qt::UserRole).value<PlasmaQuick::AppletQuickItem *>();
    QCOMPARE(got0, &first);
    QCOMPARE(got1, &second);
}

void ViewModelsTest::tasksModel_dataOutOfRangeIsInvalid()
{
    TasksModel model;
    HostedAppletItem itemHost(s_sandbox);
    QVERIFY(itemHost.item());
    PlasmaQuick::AppletQuickItem &item = *itemHost.item();
    model.addTask(&item);

    // Row past the end yields an invalid QVariant (the rowIsValid guard).
    QVERIFY(!model.data(model.index(5, 0), Qt::UserRole).isValid());
    QVERIFY(!model.data(model.index(-1, 0), Qt::UserRole).isValid());
}

void ViewModelsTest::tasksModel_dataNonUserRoleIsInvalid()
{
    TasksModel model;
    HostedAppletItem itemHost(s_sandbox);
    QVERIFY(itemHost.item());
    PlasmaQuick::AppletQuickItem &item = *itemHost.item();
    model.addTask(&item);

    // Only Qt::UserRole returns a value; DisplayRole falls through to QVariant().
    QVERIFY(!model.data(model.index(0, 0), Qt::DisplayRole).isValid());
}

void ViewModelsTest::tasksModel_removeEmitsRemoveAndCount()
{
    TasksModel model;
    HostedAppletItem firstHost(s_sandbox);
    QVERIFY(firstHost.item());
    PlasmaQuick::AppletQuickItem &first = *firstHost.item();
    HostedAppletItem secondHost(s_sandbox);
    QVERIFY(secondHost.item());
    PlasmaQuick::AppletQuickItem &second = *secondHost.item();
    model.addTask(&first);
    model.addTask(&second);
    QCOMPARE(model.count(), 2);

    QSignalSpy removeSpy(&model, &QAbstractItemModel::rowsRemoved);
    QSignalSpy countSpy(&model, &TasksModel::countChanged);

    model.removeTask(&first);

    QCOMPARE(model.count(), 1);
    QCOMPARE(removeSpy.count(), 1);
    QCOMPARE(countSpy.count(), 1);

    // first was at index 0, so the removed range is [0, 0].
    const auto args = removeSpy.takeFirst();
    QCOMPARE(args.at(1).toInt(), 0);
    QCOMPARE(args.at(2).toInt(), 0);

    // The survivor shifts into row 0.
    auto *survivor = model.data(model.index(0, 0), Qt::UserRole).value<PlasmaQuick::AppletQuickItem *>();
    QCOMPARE(survivor, &second);
}

void ViewModelsTest::tasksModel_removeUnknownIsNoOp()
{
    TasksModel model;
    HostedAppletItem knownHost(s_sandbox);
    QVERIFY(knownHost.item());
    PlasmaQuick::AppletQuickItem &known = *knownHost.item();
    HostedAppletItem strangerHost(s_sandbox);
    QVERIFY(strangerHost.item());
    PlasmaQuick::AppletQuickItem &stranger = *strangerHost.item();
    model.addTask(&known);

    QSignalSpy countSpy(&model, &TasksModel::countChanged);
    // Removing a plasmoid the model never tracked is rejected by the contains() guard.
    model.removeTask(&stranger);
    QCOMPARE(model.count(), 1);
    QCOMPARE(countSpy.count(), 0);
}

void ViewModelsTest::tasksModel_removeNullIsNoOp()
{
    TasksModel model;
    HostedAppletItem itemHost(s_sandbox);
    QVERIFY(itemHost.item());
    PlasmaQuick::AppletQuickItem &item = *itemHost.item();
    model.addTask(&item);

    QSignalSpy countSpy(&model, &TasksModel::countChanged);
    // The leading !plasmoid guard short-circuits before any list touch.
    model.removeTask(nullptr);
    QCOMPARE(model.count(), 1);
    QCOMPARE(countSpy.count(), 0);
}

//! The dock only ever hands addTask an item that came out of itemForApplet, so
//! that is what the cases above have to be using.
void ViewModelsTest::tasksModel_itemHasALiveApplet()
{
    HostedAppletItem host(s_sandbox);
    QVERIFY(host.item());
    QCOMPARE(host.item()->applet(), host.applet());
    QCOMPARE(PlasmaQuick::AppletQuickItem::itemForApplet(host.applet()), host.item());
}

//! Deleting the applet deletes its item; the row has to go with it or the model
//! hands QML a dangling pointer.
void ViewModelsTest::tasksModel_deletedAppletLeavesTheModel()
{
    TasksModel model;
    HostedAppletItem host(s_sandbox);
    QVERIFY(host.item());
    model.addTask(host.item());
    QCOMPARE(model.count(), 1);

    QSignalSpy removeSpy(&model, &QAbstractItemModel::rowsRemoved);
    host.destroy();

    QVERIFY(!host.item());
    QCOMPARE(model.count(), 0);
    QCOMPARE(removeSpy.count(), 1);
}

//! libplasma writes into the applet's config group when an item goes away (before
//! 6.6 it also records a PreloadWeight). With no containment that group is the
//! application rc, so a redirect that stopped working would put it in the
//! developer's home.
void ViewModelsTest::sandbox_redirectLandedInTheTempDir()
{
    const QString sandbox = s_sandbox.path();
    QVERIFY(!sandbox.isEmpty());
    QVERIFY2(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation).startsWith(sandbox),
             qPrintable(QStringLiteral("config dir escaped the sandbox: ") + QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)));
    QVERIFY2(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation).startsWith(sandbox),
             qPrintable(QStringLiteral("data dir escaped the sandbox: ") + QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)));
}

// ---------- IndicatorPart::Info ----------

void ViewModelsTest::info_defaults()
{
    Info info(nullptr);

    QCOMPARE(info.needsIconColors(), false);
    QCOMPARE(info.needsMouseEventCoordinates(), false);
    QCOMPARE(info.providesClickedAnimation(), false);
    QCOMPARE(info.providesHoveredAnimation(), false);
    QCOMPARE(info.providesInAttentionAnimation(), false);
    QCOMPARE(info.providesTaskLauncherAnimation(), false);
    QCOMPARE(info.providesGroupedWindowAddedAnimation(), false);
    QCOMPARE(info.providesGroupedWindowRemovedAnimation(), false);
    QCOMPARE(info.providesFrontLayer(), false);
    QCOMPARE(info.extraMaskThickness(), 0);
    QCOMPARE(info.minLengthPadding(), 0.0f);
    QCOMPARE(info.minThicknessPadding(), 0.0f);
}

void ViewModelsTest::info_boolPropertiesSetGetAndSignal()
{
    Info info(nullptr);

    struct BoolProp {
        const char *signal;
        std::function<void(Info &, bool)> setter;
        std::function<bool(const Info &)> getter;
    };

    const std::vector<BoolProp> props = {
        {SIGNAL(needsIconColorsChanged()), [](Info &i, bool v) { i.setNeedsIconColors(v); }, [](const Info &i) { return i.needsIconColors(); }},
        {SIGNAL(needsMouseEventCoordinatesChanged()), [](Info &i, bool v) { i.setNeedsMouseEventCoordinates(v); }, [](const Info &i) { return i.needsMouseEventCoordinates(); }},
        {SIGNAL(providesClickedAnimationChanged()), [](Info &i, bool v) { i.setProvidesClickedAnimation(v); }, [](const Info &i) { return i.providesClickedAnimation(); }},
        {SIGNAL(providesHoveredAnimationChanged()), [](Info &i, bool v) { i.setProvidesHoveredAnimation(v); }, [](const Info &i) { return i.providesHoveredAnimation(); }},
        {SIGNAL(providesInAttentionAnimationChanged()), [](Info &i, bool v) { i.setProvidesInAttentionAnimation(v); }, [](const Info &i) { return i.providesInAttentionAnimation(); }},
        {SIGNAL(providesTaskLauncherAnimationChanged()), [](Info &i, bool v) { i.setProvidesTaskLauncherAnimation(v); }, [](const Info &i) { return i.providesTaskLauncherAnimation(); }},
        {SIGNAL(providesGroupedWindowAddedAnimationChanged()), [](Info &i, bool v) { i.setProvidesGroupedWindowAddedAnimation(v); }, [](const Info &i) { return i.providesGroupedWindowAddedAnimation(); }},
        {SIGNAL(providesGroupedWindowRemovedAnimationChanged()), [](Info &i, bool v) { i.setProvidesGroupedWindowRemovedAnimation(v); }, [](const Info &i) { return i.providesGroupedWindowRemovedAnimation(); }},
        {SIGNAL(providesFrontLayerChanged()), [](Info &i, bool v) { i.setProvidesFrontLayer(v); }, [](const Info &i) { return i.providesFrontLayer(); }},
    };

    for (const auto &p : props) {
        QSignalSpy spy(&info, p.signal);
        QVERIFY(spy.isValid());
        QCOMPARE(p.getter(info), false);
        p.setter(info, true);
        QCOMPARE(p.getter(info), true);
        QCOMPARE(spy.count(), 1);
    }
}

void ViewModelsTest::info_intPropertySetGetAndSignal()
{
    Info info(nullptr);
    QSignalSpy spy(&info, &Info::extraMaskThicknessChanged);
    QVERIFY(spy.isValid());

    info.setExtraMaskThickness(7);
    QCOMPARE(info.extraMaskThickness(), 7);
    QCOMPARE(spy.count(), 1);
}

void ViewModelsTest::info_floatPropertiesSetGetAndSignal()
{
    Info info(nullptr);

    QSignalSpy lengthSpy(&info, &Info::minLengthPaddingChanged);
    QSignalSpy thicknessSpy(&info, &Info::minThicknessPaddingChanged);
    QVERIFY(lengthSpy.isValid());
    QVERIFY(thicknessSpy.isValid());

    info.setMinLengthPadding(0.25f);
    QCOMPARE(info.minLengthPadding(), 0.25f);
    QCOMPARE(lengthSpy.count(), 1);

    info.setMinThicknessPadding(0.5f);
    QCOMPARE(info.minThicknessPadding(), 0.5f);
    QCOMPARE(thicknessSpy.count(), 1);
}

void ViewModelsTest::info_signalFiresOnlyOnRealChange()
{
    Info info(nullptr);

    // bool: set to current value -> equality guard suppresses the signal.
    QSignalSpy boolSpy(&info, &Info::needsIconColorsChanged);
    info.setNeedsIconColors(false); // already false
    QCOMPARE(boolSpy.count(), 0);
    info.setNeedsIconColors(true);
    QCOMPARE(boolSpy.count(), 1);
    info.setNeedsIconColors(true); // no change
    QCOMPARE(boolSpy.count(), 1);

    // int: idempotent set is suppressed.
    QSignalSpy intSpy(&info, &Info::extraMaskThicknessChanged);
    info.setExtraMaskThickness(0); // already 0
    QCOMPARE(intSpy.count(), 0);
    info.setExtraMaskThickness(3);
    QCOMPARE(intSpy.count(), 1);
    info.setExtraMaskThickness(3); // no change
    QCOMPARE(intSpy.count(), 1);

    // float: idempotent set is suppressed.
    QSignalSpy floatSpy(&info, &Info::minLengthPaddingChanged);
    info.setMinLengthPadding(0.0f); // already 0
    QCOMPARE(floatSpy.count(), 0);
    info.setMinLengthPadding(1.0f);
    QCOMPARE(floatSpy.count(), 1);
    info.setMinLengthPadding(1.0f); // no change
    QCOMPARE(floatSpy.count(), 1);
}

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    //! The package lives at a fresh temp path every run, so each run would leave
    //! another compiled main.qml behind in the cache dir.
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    const bool armed = s_sandbox.arm();
    QGuiApplication app(argc, argv);
    if (!armed) {
        qCritical("could not stage the test applet package");
        return 1;
    }
    ViewModelsTest tc;
    return QTest::qExec(&tc, argc, argv);
}
#include "viewmodelstest.moc"
