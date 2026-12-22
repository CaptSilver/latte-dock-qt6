/*
    SPDX-FileCopyrightText: 2026 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// local
#include "startupplatform.h"

// Qt
#include <QByteArray>
#include <QList>
#include <QtTest>

Q_DECLARE_METATYPE(Latte::StartupPlatform::Decision)

class StartupPlatformTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void decide_data();
    void decide();
    void hasPlatformArgument_data();
    void hasPlatformArgument();
};

void StartupPlatformTest::decide_data()
{
    using Latte::StartupPlatform::Decision;

    QTest::addColumn<bool>("qpaPlatformIsSet");
    QTest::addColumn<bool>("platformArgumentGiven");
    QTest::addColumn<QByteArray>("sessionType");
    QTest::addColumn<Decision>("expected");

    // the headless and nested harnesses export QT_QPA_PLATFORM whatever the session says
    QTest::newRow("variable set, wayland") << true << false << QByteArray("wayland") << Decision::LeaveAlone;
    QTest::newRow("variable set, x11") << true << false << QByteArray("x11") << Decision::LeaveAlone;
    QTest::newRow("argument given, x11") << false << true << QByteArray("x11") << Decision::LeaveAlone;
    QTest::newRow("argument given, wayland") << false << true << QByteArray("wayland") << Decision::LeaveAlone;
    QTest::newRow("no session type") << false << false << QByteArray() << Decision::LeaveAlone;
    QTest::newRow("wayland") << false << false << QByteArray("wayland") << Decision::UseWayland;
    QTest::newRow("x11") << false << false << QByteArray("x11") << Decision::RefuseX11;
    QTest::newRow("tty") << false << false << QByteArray("tty") << Decision::LeaveAlone;
    QTest::newRow("mir") << false << false << QByteArray("mir") << Decision::LeaveAlone;
    QTest::newRow("wrong case") << false << false << QByteArray("X11") << Decision::LeaveAlone;
    QTest::newRow("garbage") << false << false << QByteArray("not a session") << Decision::LeaveAlone;
}

void StartupPlatformTest::decide()
{
    QFETCH(bool, qpaPlatformIsSet);
    QFETCH(bool, platformArgumentGiven);
    QFETCH(QByteArray, sessionType);
    QFETCH(Latte::StartupPlatform::Decision, expected);

    QCOMPARE(Latte::StartupPlatform::decide(qpaPlatformIsSet, platformArgumentGiven, sessionType), expected);
}

void StartupPlatformTest::hasPlatformArgument_data()
{
    QTest::addColumn<QByteArrayList>("arguments");
    QTest::addColumn<bool>("expected");

    // every row carries the program name at index 0, the shape main() passes in
    QTest::newRow("none") << QByteArrayList{"latte-dock"} << false;
    QTest::newRow("-platform") << QByteArrayList{"latte-dock", "-platform", "offscreen"} << true;
    QTest::newRow("--platform") << QByteArrayList{"latte-dock", "--platform", "offscreen"} << true;
    QTest::newRow("-platform=") << QByteArrayList{"latte-dock", "-platform=offscreen"} << true;
    QTest::newRow("--platform=") << QByteArrayList{"latte-dock", "--platform=offscreen"} << true;
    QTest::newRow("after other options") << QByteArrayList{"latte-dock", "--replace", "-platform", "wayland"} << true;
    QTest::newRow("--platformtheme") << QByteArrayList{"latte-dock", "--platformtheme", "kde"} << false;
    QTest::newRow("-plat") << QByteArrayList{"latte-dock", "-plat"} << false;
    QTest::newRow("--replace") << QByteArrayList{"latte-dock", "--replace"} << false;
}

void StartupPlatformTest::hasPlatformArgument()
{
    QFETCH(QByteArrayList, arguments);
    QFETCH(bool, expected);

    QList<char *> argv;
    for (QByteArray &argument : arguments) {
        argv << argument.data();
    }

    QCOMPARE(Latte::StartupPlatform::hasPlatformArgument(argv.size(), argv.data()), expected);
}

QTEST_APPLESS_MAIN(StartupPlatformTest)

#include "startupplatformtest.moc"
