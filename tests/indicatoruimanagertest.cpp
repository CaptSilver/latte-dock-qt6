/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Real-object test for the settings window's indicator page cache. A real Factory
// over a throwaway XDG data tree feeds a real IndicatorUiManager, which builds the
// pages through a real QmlObjectLoader on the shared engine. The manager is driven
// through showUi(), since the window that normally calls ui() needs a real
// containment. Factory signals are produced the way the file watcher produces them.

#include "indicator/factory.h"
#include "qmlobjectloader.h"
#include "view/settings/indicatoruimanager.h"

#include <KDirWatch>

#include <QDir>
#include <QFile>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using Latte::Indicator::Factory;
using Latte::ViewPart::Config::IndicatorUiManager;

namespace {

const QString idA = QStringLiteral("org.kde.latte.custom.alpha");
const QString idB = QStringLiteral("org.kde.latte.custom.bravo");
const QString idGone = QStringLiteral("org.kde.latte.custom.gone");

}

class IndicatorUiManagerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void cleanup();

    void buildsThePageFromTheIndicatorPackage();
    void reusesTheCachedPageAndRepointsItsIndicator();
    void keepsPagesInTabOrder();

    void changedIndicatorGetsAFreshPageFromTheNewFile();
    void changeOfAnotherIndicatorKeepsThePage();
    void removalReportForARegisteredIndicatorKeepsItsPage();

    //! Declared last: it deletes a package from the data tree.
    void removedIndicatorFreesItsPage();

private:
    QString indicatorDir(const QString &id) const
    {
        return QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation).constFirst() + QStringLiteral("/latte/indicators/") + id;
    }

    void writeFile(const QString &path, const QByteArray &content)
    {
        QFile f(path);
        QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Text), qPrintable(path));
        f.write(content);
        f.close();
    }

    void writeConfigPage(const QString &id, const QString &revision)
    {
        writeFile(indicatorDir(id) + QStringLiteral("/package/config.qml"),
                  QStringLiteral("import QtQuick\nItem { property string revision: \"%1\"; property QtObject seenIndicator: indicator }\n")
                      .arg(revision)
                      .toUtf8());
    }

    void writeIndicator(const QString &id)
    {
        QDir().mkpath(indicatorDir(id) + QStringLiteral("/package"));
        writeFile(indicatorDir(id) + QStringLiteral("/metadata.json"),
                  QStringLiteral("{\n"
                                 "  \"KPlugin\": { \"Id\": \"%1\", \"Name\": \"%1\", \"Category\": \"Latte Indicator\" },\n"
                                 "  \"X-Latte-MainScript\": \"main.qml\",\n"
                                 "  \"X-Latte-ConfigUi\": \"config.qml\"\n"
                                 "}\n")
                      .arg(id)
                      .toUtf8());
        writeFile(indicatorDir(id) + QStringLiteral("/package/main.qml"), "import QtQuick\nItem {}\n");
        writeConfigPage(id, QStringLiteral("one"));
    }

    //! The single page the host holds.
    QQuickItem *onlyChild() const
    {
        const auto children = m_host->childItems();
        return children.count() == 1 ? children.constFirst() : nullptr;
    }

    std::function<int(const QString &)> order(const QStringList &types) const
    {
        return [types](const QString &t) { return types.indexOf(t); };
    }

    QTemporaryDir m_dataDir;
    std::unique_ptr<Latte::QmlObjectLoader> m_engineHolder;

    std::unique_ptr<Factory> m_factory;
    std::unique_ptr<IndicatorUiManager> m_manager;
    std::unique_ptr<QQuickItem> m_host;
};

void IndicatorUiManagerTest::initTestCase()
{
    QVERIFY(m_dataDir.isValid());

    // An on-disk compiled unit could answer a rewrite made within the same second.
    qputenv("QML_DISABLE_DISK_CACHE", "1");

    // KNotification would otherwise pop real toasts onto the session's desktop.
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/dev/null");

    qputenv("XDG_DATA_HOME", m_dataDir.path().toLocal8Bit());
    qputenv("XDG_DATA_DIRS", m_dataDir.path().toLocal8Bit());

    // Factory only discovers packages on construction and when the indicators root
    // changes, so every package is in place before the first Factory exists.
    writeIndicator(idA);
    writeIndicator(idB);
    writeIndicator(idGone);

    // Holds a reference on the shared engine the way a live dock does. Without it the
    // manager's loader can be the engine's only owner, and the engine dies with the
    // dropped page, which would make a stale compiled page impossible to observe.
    m_engineHolder = std::make_unique<Latte::QmlObjectLoader>();
    QVERIFY(m_engineHolder->engine());
}

void IndicatorUiManagerTest::init()
{
    m_factory = std::make_unique<Factory>(nullptr);
    QVERIFY(m_factory->pluginExists(idA));
    QVERIFY(m_factory->pluginExists(idB));

    QQmlComponent component(m_engineHolder->engine());
    component.setData("import QtQuick\nItem { property int shown: 0; function showNextIndicator() { shown++ } }\n", QUrl());
    m_host.reset(qobject_cast<QQuickItem *>(component.create()));
    QVERIFY2(m_host, qPrintable(component.errorString()));

    m_manager = std::make_unique<IndicatorUiManager>(m_factory.get());
    m_manager->setParentItem(m_host.get());
}

void IndicatorUiManagerTest::cleanup()
{
    m_manager.reset();
    m_host.reset();
    m_factory.reset();
}

void IndicatorUiManagerTest::buildsThePageFromTheIndicatorPackage()
{
    QObject indicator;
    m_manager->showUi(idA, &indicator, order({idA}));

    QCOMPARE(m_manager->index(idA), 0);
    QQuickItem *root = onlyChild();
    QVERIFY(root);
    QCOMPARE(root->property("revision").toString(), QStringLiteral("one"));
    QCOMPARE(root->property("seenIndicator").value<QObject *>(), &indicator);
    QCOMPARE(m_host->property("shown").toInt(), 1);
}

void IndicatorUiManagerTest::reusesTheCachedPageAndRepointsItsIndicator()
{
    QObject first, second;
    m_manager->showUi(idA, &first, order({idA}));
    QQuickItem *root = onlyChild();
    QVERIFY(root);

    m_manager->showUi(idA, &second, order({idA}));

    QCOMPARE(onlyChild(), root);
    QCOMPARE(root->property("seenIndicator").value<QObject *>(), &second);
    QCOMPARE(m_host->property("shown").toInt(), 2);
}

void IndicatorUiManagerTest::keepsPagesInTabOrder()
{
    QObject indicator;
    const QStringList tabs{idA, idB};

    m_manager->showUi(idB, &indicator, order(tabs));
    m_manager->showUi(idA, &indicator, order(tabs));

    QCOMPARE(m_manager->index(idA), 0);
    QCOMPARE(m_manager->index(idB), 1);
}

void IndicatorUiManagerTest::changedIndicatorGetsAFreshPageFromTheNewFile()
{
    QObject indicator;
    m_manager->showUi(idA, &indicator, order({idA}));
    QPointer<QQuickItem> first = onlyChild();
    QVERIFY(first);
    QCOMPARE(first->property("revision").toString(), QStringLiteral("one"));

    writeConfigPage(idA, QStringLiteral("second edition"));

    QSignalSpy changed(m_factory.get(), &Factory::indicatorChanged);
    KDirWatch::self()->setDirty(indicatorDir(idA));
    QCOMPARE(changed.count(), 1);

    m_manager->showUi(idA, &indicator, order({idA}));

    QVERIFY(first.isNull());
    QQuickItem *fresh = onlyChild();
    QVERIFY(fresh);
    QCOMPARE(fresh->property("revision").toString(), QStringLiteral("second edition"));
    QCOMPARE(m_manager->index(idA), 0);

    // leave the package as the other tests expect it
    writeConfigPage(idA, QStringLiteral("one"));
}

void IndicatorUiManagerTest::changeOfAnotherIndicatorKeepsThePage()
{
    QObject indicator;
    const QStringList tabs{idA, idB};
    m_manager->showUi(idA, &indicator, order(tabs));
    const QPointer<QQuickItem> rootA = m_host->childItems().constFirst();
    m_manager->showUi(idB, &indicator, order(tabs));
    QCOMPARE(m_host->childItems().count(), 2);
    QVERIFY(rootA);

    QSignalSpy changed(m_factory.get(), &Factory::indicatorChanged);
    KDirWatch::self()->setDirty(indicatorDir(idB));
    QCOMPARE(changed.count(), 1);

    m_manager->showUi(idA, &indicator, order(tabs));

    QVERIFY(!rootA.isNull());
    QCOMPARE(m_host->childItems().count(), 2);
    QVERIFY(m_host->childItems().contains(rootA.data()));
    QCOMPARE(m_manager->index(idA), 0);
}

void IndicatorUiManagerTest::removalReportForARegisteredIndicatorKeepsItsPage()
{
    QObject indicator;
    m_manager->showUi(idA, &indicator, order({idA}));
    QPointer<QQuickItem> root = onlyChild();
    QVERIFY(root);
    QVERIFY(m_factory->pluginExists(idA));

    // What the delayed report does after a re-import: the id is registered again.
    Q_EMIT m_factory->indicatorRemoved(idA);

    QVERIFY(!root.isNull());
    QCOMPARE(m_manager->index(idA), 0);
    m_manager->showUi(idA, &indicator, order({idA}));
    QCOMPARE(onlyChild(), root.data());
}

void IndicatorUiManagerTest::removedIndicatorFreesItsPage()
{
    QObject indicator;
    m_manager->showUi(idGone, &indicator, order({idGone}));
    QPointer<QQuickItem> root = onlyChild();
    QVERIFY(root);

    QSignalSpy removed(m_factory.get(), &Factory::indicatorRemoved);
    QVERIFY(QDir(indicatorDir(idGone)).removeRecursively());
    KDirWatch::self()->setDeleted(indicatorDir(idGone));
    // the report is one second late by design; the factory has to outlive it
    QVERIFY(removed.wait(5000));
    QVERIFY(!m_factory->pluginExists(idGone));

    QCOMPARE(m_manager->index(idGone), -1);
    QVERIFY(root.isNull());
}

QTEST_MAIN(IndicatorUiManagerTest)

#include "indicatoruimanagertest.moc"
