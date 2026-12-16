/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// XdgSandbox is what every sandboxed test stands on, so what it promises is checked directly:
// the writable config and data dirs land inside the temp dir, apart from each other and from
// the root the test keeps its own files in.

#include "xdgsandbox.h"

#include <QFileInfo>
#include <QStandardPaths>
#include <QtTest>

class XdgSandboxTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void arm_redirectsTheWritableConfigAndDataDirs();
    void arm_keepsConfigDataAndRootApart();

private:
    XdgSandbox m_sandbox;
};

void XdgSandboxTest::initTestCase()
{
    QVERIFY(m_sandbox.arm());
}

void XdgSandboxTest::arm_redirectsTheWritableConfigAndDataDirs()
{
    QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), m_sandbox.configHome());
    QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation), m_sandbox.dataHome());
    QVERIFY(QFileInfo(m_sandbox.configHome()).isDir());
    QVERIFY(QFileInfo(m_sandbox.dataHome()).isDir());
}

void XdgSandboxTest::arm_keepsConfigDataAndRootApart()
{
    QVERIFY(m_sandbox.configHome() != m_sandbox.dataHome());
    QVERIFY(m_sandbox.configHome() != m_sandbox.path());
    QVERIFY(m_sandbox.dataHome() != m_sandbox.path());
    QVERIFY(m_sandbox.configHome().startsWith(m_sandbox.path() + QLatin1Char('/')));
    QVERIFY(m_sandbox.dataHome().startsWith(m_sandbox.path() + QLatin1Char('/')));
}

QTEST_GUILESS_MAIN(XdgSandboxTest)

#include "xdgsandboxtest.moc"
