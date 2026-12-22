/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// CentralLayout's own settings (showInMenu, disableBordersForMaximizedWindows, activities)
// share the [LayoutSettings] group with AbstractLayout's keys but are loaded and saved by a
// separate pair of members. A file-backed CentralLayout with no Corona is enough to drive
// that persistence: the setters only assign and emit, and nothing here calls setCorona or
// initCorona, so the scheme-file handler that dereferences the Corona never runs.
//
// Every case uses its own file path: AbstractLayout::setFile opens the file through
// KSharedConfig, which caches per path inside the process, so a second layout on the same
// path would read the cache and not the disk.

#include "layout/centrallayout.h"

#include <KConfig>
#include <KConfigGroup>

#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QtTest>

using Latte::CentralLayout;

class CentralLayoutTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();

    void showInMenuIsSavedWhenChanged();
    void disabledBordersAreSavedWhenChanged();
    void activitiesAreSavedWhenChanged();
    void centralKeysAreLoadedFromTheFile();
    void baseKeysStillSaveThroughACentralLayout();

private:
    QString seededFile(const QString &name, const QMap<QString, QVariant> &entries = {});

    QTemporaryDir m_dir;
};

void CentralLayoutTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
}

QString CentralLayoutTest::seededFile(const QString &name, const QMap<QString, QVariant> &entries)
{
    const QString path = m_dir.filePath(name + QStringLiteral(".layout.latte"));
    KConfig seed(path);
    KConfigGroup group = seed.group(QStringLiteral("LayoutSettings"));
    group.writeEntry(QStringLiteral("version"), 2);
    for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
        group.writeEntry(it.key(), it.value());
    }
    seed.sync();
    return path;
}

void CentralLayoutTest::showInMenuIsSavedWhenChanged()
{
    const QString path = seededFile(QStringLiteral("ShowInMenu"));
    {
        CentralLayout layout(nullptr, path, QStringLiteral("ShowInMenu"));
        layout.setShowInMenu(true);
    }

    KConfig disk(path);
    QVERIFY(disk.group(QStringLiteral("LayoutSettings")).readEntry(QStringLiteral("showInMenu"), false));
}

void CentralLayoutTest::disabledBordersAreSavedWhenChanged()
{
    const QString path = seededFile(QStringLiteral("Borders"));
    {
        CentralLayout layout(nullptr, path, QStringLiteral("Borders"));
        layout.setDisableBordersForMaximizedWindows(true);
    }

    KConfig disk(path);
    QVERIFY(disk.group(QStringLiteral("LayoutSettings")).readEntry(QStringLiteral("disableBordersForMaximizedWindows"), false));
}

void CentralLayoutTest::activitiesAreSavedWhenChanged()
{
    const QString path = seededFile(QStringLiteral("Activities"));
    const QStringList activities = {QStringLiteral("a1"), QStringLiteral("a2")};
    {
        CentralLayout layout(nullptr, path, QStringLiteral("Activities"));
        layout.setActivities(activities);
    }

    KConfig disk(path);
    QCOMPARE(disk.group(QStringLiteral("LayoutSettings")).readEntry(QStringLiteral("activities"), QStringList()), activities);
}

void CentralLayoutTest::centralKeysAreLoadedFromTheFile()
{
    const QStringList activities = {QStringLiteral("a1"), QStringLiteral("a2")};
    const QString path = seededFile(QStringLiteral("Loaded"),
                                    {{QStringLiteral("showInMenu"), true},
                                     {QStringLiteral("disableBordersForMaximizedWindows"), true},
                                     {QStringLiteral("activities"), activities}});

    CentralLayout layout(nullptr, path, QStringLiteral("Loaded"));
    QVERIFY(layout.showInMenu());
    QVERIFY(layout.disableBordersForMaximizedWindows());
    QCOMPARE(layout.activities(), activities);
}

void CentralLayoutTest::baseKeysStillSaveThroughACentralLayout()
{
    const QString path = seededFile(QStringLiteral("BaseKeys"));
    {
        CentralLayout layout(nullptr, path, QStringLiteral("BaseKeys"));
        layout.setColor(QStringLiteral("purple"));
        layout.setIcon(QStringLiteral("starred-symbolic"));
    }

    KConfig disk(path);
    const KConfigGroup group = disk.group(QStringLiteral("LayoutSettings"));
    QCOMPARE(group.readEntry(QStringLiteral("color"), QString()), QStringLiteral("purple"));
    QCOMPARE(group.readEntry(QStringLiteral("icon"), QString()), QStringLiteral("starred-symbolic"));
}

QTEST_MAIN(CentralLayoutTest)

#include "centrallayouttest.moc"
