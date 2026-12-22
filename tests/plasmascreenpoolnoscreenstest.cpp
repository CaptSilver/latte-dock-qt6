/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The Plasma-extended ScreenPool with no monitor attached. QGuiApplication::primaryScreen()
// is null then, and the pool must answer instead of dereferencing it. The empty screen list
// comes from offscreen-no-screens.json, set through QT_QPA_PLATFORM by ctest.

// local
#include "plasma/extended/screenpool.h"
#include "xdgsandbox.h"

// Qt
#include <QGuiApplication>
#include <QObject>
#include <QScreen>
#include <QString>
#include <QTest>

// KDE
#include <KConfigGroup>
#include <KSharedConfig>

class PlasmaScreenPoolNoScreensTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void unmappedConnectorIsNotFoundWithoutScreens();
    void primaryIdHasNoConnectorWithoutScreens();
    void mappedEntriesStillResolveWithoutScreens();
};

static void seedPlasmaShellRc()
{
    auto config = KSharedConfig::openConfig(QStringLiteral("plasmashellrc"));
    KConfigGroup group(config, QStringLiteral("ScreenConnectors"));
    group.writeEntry(QStringLiteral("0"), QStringLiteral("eDP-1"));
    group.writeEntry(QStringLiteral("1"), QStringLiteral("DP-2"));
    group.writeEntry(QStringLiteral("2"), QStringLiteral("HDMI-A-1"));
    group.sync();
}

void PlasmaScreenPoolNoScreensTest::initTestCase()
{
    QVERIFY2(qGuiApp->screens().isEmpty(), "needs the empty screen list of offscreen-no-screens.json");
    QVERIFY(qGuiApp->primaryScreen() == nullptr);
    seedPlasmaShellRc();
}

void PlasmaScreenPoolNoScreensTest::unmappedConnectorIsNotFoundWithoutScreens()
{
    Latte::PlasmaExtended::ScreenPool pool;

    QCOMPARE(pool.id(QStringLiteral("totally-unknown-output")), -1);
}

void PlasmaScreenPoolNoScreensTest::primaryIdHasNoConnectorWithoutScreens()
{
    Latte::PlasmaExtended::ScreenPool pool;

    QVERIFY(pool.connector(0).isEmpty());
}

void PlasmaScreenPoolNoScreensTest::mappedEntriesStillResolveWithoutScreens()
{
    Latte::PlasmaExtended::ScreenPool pool;

    QCOMPARE(pool.id(QStringLiteral("DP-2")), 1);
    QCOMPARE(pool.connector(2), QStringLiteral("HDMI-A-1"));
}

int main(int argc, char *argv[])
{
    // plasmashellrc is hardcoded in the pool, so XDG_CONFIG_HOME has to point at a
    // throwaway dir before the application exists.
    static XdgSandbox sandbox;
    const bool armed = sandbox.arm();

    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }

    QGuiApplication app(argc, argv);
    if (!armed) {
        qCritical("could not arm the XDG sandbox");
        return 1;
    }
    PlasmaScreenPoolNoScreensTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "plasmascreenpoolnoscreenstest.moc"
