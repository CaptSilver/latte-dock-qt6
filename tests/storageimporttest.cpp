/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Storage::newView imports the containments of a view template into a real corona through
// importLayoutFile.
// libplasma 6.8 gives the corona no call that creates a containment with a chosen id, so the
// containments are created first, take whatever ids the corona hands out, and every id the
// file mentions (the containment an applet points at, the applets themselves) is rewritten to
// match. These tests import a file into a headless Latte::Corona and read the result back out
// of the corona's own configuration.

#include "../app/lattecorona.h"
#include "../app/layout/centrallayout.h"
#include "../app/data/viewdata.h"
#include "../app/layouts/storage.h"
#include "../app/screenpool.h"
#include "coronafixture.h"

#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <KConfigGroup>
#include <KSharedConfig>

#include <Plasma/Containment>

using namespace Latte;
using Layouts::Storage;

class StorageImportTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();

    void importedViewCarriesTheCoronasIds();
    void appletReferenceFollowsTheSubcontainmentsNewId();
    void containmentConfigurationIsCopiedUnderTheNewId();
    void desktopContainmentsOfTheFileAreLeftOut();
    void containmentAddedIsEmittedOncePerContainment();
    void importingTwiceKeepsEveryIdUnique();
    void templateFileBecomesAViewOfTheLayout();
    void missingTemplateFileCreatesNothing();
    void transientAndEmptyGroupsOfTheFileAreLeftOut();
    void templateWithTwoLatteContainmentsReturnsInvalidView();
    void templateWhoseLattePluginIsMissingReturnsInvalidView();

private:
    //! Latte containment 1 holding an applet that points at subcontainment 99, the
    //! subcontainment, and a desktop containment that must not be imported.
    QString writeLayout(const QString &name);

    //! Imports a fresh copy of the layout file as a new view of the layout.
    Latte::Data::View newView(CentralLayout &layout, const QString &templateName);

    //! Imports the file as a new view of the layout.
    Latte::Data::View newViewFromFile(CentralLayout &layout, const QString &templateFile);

    Plasma::Containment *containmentById(uint id) const;
    KConfigGroup coronaContainment(uint id) const;
    uint subcontainmentIdOf(Plasma::Containment *latte) const;

    XdgSandbox m_sandbox;
    Latte::Corona *m_corona{nullptr};
    QTemporaryDir m_files;
};

void StorageImportTest::initTestCase()
{
    QVERIFY(m_sandbox.arm());
    QVERIFY(m_files.isValid());

    m_corona = buildHeadlessCorona();
    QVERIFY(m_corona->layoutsManager() != nullptr);
}

QString StorageImportTest::writeLayout(const QString &name)
{
    const QString path = m_files.filePath(name);
    KSharedConfigPtr ptr = KSharedConfig::openConfig(path);
    KConfigGroup conts(ptr, QStringLiteral("Containments"));

    KConfigGroup c1 = conts.group(QStringLiteral("1"));
    c1.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.kde.latte.containment"));
    c1.writeEntry(QStringLiteral("name"), QStringLiteral("Imported Dock"));
    c1.writeEntry(QStringLiteral("lastScreen"), 12);
    c1.group(QStringLiteral("General")).writeEntry(QStringLiteral("appletOrder"), QStringLiteral("2"));

    KConfigGroup a2 = c1.group(QStringLiteral("Applets")).group(QStringLiteral("2"));
    a2.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.example.missingapplet"));
    a2.group(QStringLiteral("Configuration")).writeEntry(QStringLiteral("SystrayContainmentId"), 99);

    KConfigGroup c5 = conts.group(QStringLiteral("5"));
    c5.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.kde.desktopcontainment"));

    KConfigGroup c99 = conts.group(QStringLiteral("99"));
    c99.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.example.missingsubcontainment"));

    ptr->sync();
    return path;
}

Plasma::Containment *StorageImportTest::containmentById(uint id) const
{
    for (Plasma::Containment *containment : m_corona->containments()) {
        if (containment->id() == id) {
            return containment;
        }
    }

    return nullptr;
}

KConfigGroup StorageImportTest::coronaContainment(uint id) const
{
    return KConfigGroup(m_corona->config(), QStringLiteral("Containments")).group(QString::number(id));
}

uint StorageImportTest::subcontainmentIdOf(Plasma::Containment *latte) const
{
    const KConfigGroup applets = coronaContainment(latte->id()).group(QStringLiteral("Applets"));
    const QStringList ids = applets.groupList();

    if (ids.size() != 1) {
        return 0;
    }

    return applets.group(ids.first()).group(QStringLiteral("Configuration")).readEntry(QStringLiteral("SystrayContainmentId"), 0u);
}

Latte::Data::View StorageImportTest::newView(CentralLayout &layout, const QString &templateName)
{
    return newViewFromFile(layout, writeLayout(templateName));
}

Latte::Data::View StorageImportTest::newViewFromFile(CentralLayout &layout, const QString &templateFile)
{
    Data::View next;
    next.name = QStringLiteral("Imported Dock");
    next.screen = 12;
    next.setState(Data::View::OriginFromViewTemplate, templateFile);
    return Storage::self()->newView(&layout, next);
}

void StorageImportTest::importedViewCarriesTheCoronasIds()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("ids.latte")), QStringLiteral("importids"));
    layout.setCorona(m_corona);

    const int before = m_corona->containments().size();
    const Data::View view = newView(layout, QStringLiteral("ids-template.latte"));

    QVERIFY(view.isValid());
    Plasma::Containment *created = containmentById(view.id.toUInt());
    QVERIFY2(created, "the id the view reports is not a containment of the corona");
    QVERIFY2(created->pluginMetaData().isValid(), "the Latte containment plugin did not resolve from the staged shell package");
    QVERIFY(Storage::self()->isLatteContainment(created));

    //! the Latte containment and the subcontainment, not the desktop containment
    QCOMPARE(m_corona->containments().size(), before + 2);
}

void StorageImportTest::templateFileBecomesAViewOfTheLayout()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("fromfile.latte")), QStringLiteral("fromfile"));
    layout.setCorona(m_corona);

    const int before = m_corona->containments().size();
    const int primaryId = m_corona->screenPool()->primaryScreenId();
    QVERIFY(layout.newViewFromTemplateFile(writeLayout(QStringLiteral("fromfile-template.latte")), primaryId));

    //! the Latte containment and its subcontainment, not the desktop containment
    QCOMPARE(m_corona->containments().size(), before + 2);
}

void StorageImportTest::missingTemplateFileCreatesNothing()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("missing.latte")), QStringLiteral("missing"));
    layout.setCorona(m_corona);

    const int before = m_corona->containments().size();
    const int primaryId = m_corona->screenPool()->primaryScreenId();
    QVERIFY(!layout.newViewFromTemplateFile(m_files.filePath(QStringLiteral("absent.latte")), primaryId));
    QVERIFY(!layout.newViewFromTemplateFile(QString(), primaryId));
    QCOMPARE(m_corona->containments().size(), before);
}

void StorageImportTest::appletReferenceFollowsTheSubcontainmentsNewId()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("refs.latte")), QStringLiteral("importrefs"));
    layout.setCorona(m_corona);

    const Data::View view = newView(layout, QStringLiteral("refs-template.latte"));
    QVERIFY(view.isValid());
    Plasma::Containment *latte = containmentById(view.id.toUInt());
    QVERIFY(latte);

    const uint referenced = subcontainmentIdOf(latte);
    QVERIFY2(referenced != 0, "the applet lost its subcontainment reference");

    //! the id in the applet's configuration is the id of a containment that now exists
    Plasma::Containment *sub = containmentById(referenced);
    QVERIFY2(sub, "the applet points at a containment that does not exist in the corona");
    QVERIFY(sub != latte);
    QCOMPARE(coronaContainment(sub->id()).readEntry(QStringLiteral("plugin"), QString()),
             QStringLiteral("org.example.missingsubcontainment"));
}

void StorageImportTest::containmentConfigurationIsCopiedUnderTheNewId()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("cfg.latte")), QStringLiteral("importcfg"));
    layout.setCorona(m_corona);

    const Data::View view = newView(layout, QStringLiteral("cfg-template.latte"));
    QVERIFY(view.isValid());

    const KConfigGroup group = coronaContainment(view.id.toUInt());
    QCOMPARE(group.readEntry(QStringLiteral("name"), QString()), QStringLiteral("Imported Dock"));
    QCOMPARE(group.readEntry(QStringLiteral("plugin"), QString()), QStringLiteral("org.kde.latte.containment"));

    //! The applet order lists applet ids, which are made unique too: the id in the list is the
    //! id of the applet group that exists under the containment.
    const QString order = group.group(QStringLiteral("General")).readEntry(QStringLiteral("appletOrder"), QString());
    QVERIFY2(!order.isEmpty() && group.group(QStringLiteral("Applets")).hasGroup(order),
             qPrintable(QStringLiteral("applet order '") + order + QStringLiteral("' names no applet")));
}

void StorageImportTest::desktopContainmentsOfTheFileAreLeftOut()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("desktop.latte")), QStringLiteral("importdesktop"));
    layout.setCorona(m_corona);

    QVERIFY(newView(layout, QStringLiteral("desktop-template.latte")).isValid());

    for (Plasma::Containment *containment : m_corona->containments()) {
        QVERIFY2(containment->pluginMetaData().pluginId() != QLatin1String("org.kde.desktopcontainment"),
                 "a desktop containment was imported into the dock's corona");
        QVERIFY(coronaContainment(containment->id()).readEntry(QStringLiteral("plugin"), QString()) != QLatin1String("org.kde.desktopcontainment"));
    }
}

void StorageImportTest::containmentAddedIsEmittedOncePerContainment()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("added.latte")), QStringLiteral("importadded"));
    layout.setCorona(m_corona);

    QSignalSpy added(m_corona, &Plasma::Corona::containmentAdded);
    //! a view is made for the containment as soon as this fires, so by then its configuration
    //! has to be readable from the corona
    QStringList namesSeen;
    connect(m_corona, &Plasma::Corona::containmentAdded, this, [this, &namesSeen](Plasma::Containment *containment) {
        namesSeen << coronaContainment(containment->id()).readEntry(QStringLiteral("name"), QString());
    });

    QVERIFY(newView(layout, QStringLiteral("added-template.latte")).isValid());

    QCOMPARE(added.count(), 2);
    QVERIFY(namesSeen.contains(QStringLiteral("Imported Dock")));
    m_corona->disconnect(this);
}

void StorageImportTest::importingTwiceKeepsEveryIdUnique()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("twice.latte")), QStringLiteral("importtwice"));
    layout.setCorona(m_corona);

    const Data::View first = newView(layout, QStringLiteral("twice-a.latte"));
    const Data::View second = newView(layout, QStringLiteral("twice-b.latte"));
    QVERIFY(first.isValid());
    QVERIFY(second.isValid());
    QVERIFY(first.id != second.id);

    //! each dock points at a subcontainment of its own
    const uint firstSub = subcontainmentIdOf(containmentById(first.id.toUInt()));
    const uint secondSub = subcontainmentIdOf(containmentById(second.id.toUInt()));
    QVERIFY(firstSub != 0);
    QVERIFY(secondSub != 0);
    QVERIFY(firstSub != secondSub);

    //! no id is used by two containments or by a containment and an applet
    QStringList containmentIds;
    QStringList appletIds;
    for (Plasma::Containment *containment : m_corona->containments()) {
        containmentIds << QString::number(containment->id());
        appletIds << coronaContainment(containment->id()).group(QStringLiteral("Applets")).groupList();
    }

    QCOMPARE(QSet<QString>(containmentIds.begin(), containmentIds.end()).size(), containmentIds.size());
    QCOMPARE(QSet<QString>(appletIds.begin(), appletIds.end()).size(), appletIds.size());

    for (const QString &id : containmentIds) {
        QVERIFY2(!appletIds.contains(id), qPrintable(QStringLiteral("id %1 names a containment and an applet").arg(id)));
    }
}

void StorageImportTest::transientAndEmptyGroupsOfTheFileAreLeftOut()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("importskip.latte")), QStringLiteral("importskip"));
    layout.setCorona(m_corona);

    const QString path = writeLayout(QStringLiteral("skip-template.latte"));
    {
        //! released before Storage copies the file from disk
        KSharedConfigPtr ptr = KSharedConfig::openConfig(path);
        KConfigGroup conts(ptr, QStringLiteral("Containments"));
        //! only a subgroup, no entry of its own
        conts.group(QStringLiteral("7")).group(QStringLiteral("General")).writeEntry(QStringLiteral("note"), QStringLiteral("only a subgroup"));
        KConfigGroup transient = conts.group(QStringLiteral("8"));
        transient.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.example.transientcontainment"));
        transient.writeEntry(QStringLiteral("transient"), true);
        ptr->sync();
    }

    //! the file must really hold both groups, or the skip assertions below pass for nothing
    {
        KSharedConfigPtr ptr = KSharedConfig::openConfig(path);
        KConfigGroup conts(ptr, QStringLiteral("Containments"));
        QVERIFY(conts.groupList().contains(QStringLiteral("7")));
        QVERIFY(conts.groupList().contains(QStringLiteral("8")));
        QVERIFY2(conts.group(QStringLiteral("7")).entryMap().isEmpty(), "group 7 has an entry of its own, so it is not the empty-group case");
    }

    //! a skip that stops working must not be hidden by the corona refusing the group instead
    QTest::failOnWarning(QRegularExpression(QStringLiteral("the corona created no containment")));

    const int before = m_corona->containments().size();
    QSignalSpy added(m_corona, &Plasma::Corona::containmentAdded);

    const Data::View view = newViewFromFile(layout, path);

    QVERIFY(view.isValid());
    //! the Latte containment and subcontainment 99, not 5, 7 or 8
    QCOMPARE(m_corona->containments().size(), before + 2);
    QCOMPARE(added.count(), 2);

    const KConfigGroup all(m_corona->config(), QStringLiteral("Containments"));
    for (const QString &id : all.groupList()) {
        QVERIFY(all.group(id).readEntry(QStringLiteral("plugin"), QString()) != QLatin1String("org.example.transientcontainment"));
    }
}

void StorageImportTest::templateWithTwoLatteContainmentsReturnsInvalidView()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("importtwo.latte")), QStringLiteral("importtwo"));
    layout.setCorona(m_corona);

    const QString path = writeLayout(QStringLiteral("two-template.latte"));
    {
        KSharedConfigPtr ptr = KSharedConfig::openConfig(path);
        KConfigGroup second = KConfigGroup(ptr, QStringLiteral("Containments")).group(QStringLiteral("3"));
        second.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.kde.latte.containment"));
        second.writeEntry(QStringLiteral("name"), QStringLiteral("Second Dock"));
        ptr->sync();
    }
    QCOMPARE(Storage::self()->views(path).rowCount(), 2);

    //! The ignored message tells this return apart from the silent one for a file with no
    //! views. The containments the import already created are left out of the assertions: what
    //! a rejected two-dock template leaves behind is not settled behaviour.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("the template does not hold exactly one loadable Latte containment")));
    QVERIFY(!newViewFromFile(layout, path).isValid());
}

void StorageImportTest::templateWhoseLattePluginIsMissingReturnsInvalidView()
{
    CentralLayout layout(nullptr, writeLayout(QStringLiteral("importmissing.latte")), QStringLiteral("importmissing"));
    layout.setCorona(m_corona);

    QSet<uint> known;
    for (Plasma::Containment *containment : m_corona->containments()) {
        known << containment->id();
    }

    const QString path = writeLayout(QStringLiteral("missing-template.latte"));

    {
        //! The template has to name org.kde.latte.containment to count as a view at all, so the
        //! plugin is made unresolvable by emptying the search path instead of renaming it.
        const QTemporaryDir empty;
        QVERIFY(empty.isValid());
        const QByteArray previous = qgetenv("XDG_DATA_DIRS");
        qputenv("XDG_DATA_DIRS", empty.path().toUtf8());
        const auto restore = qScopeGuard([&previous] {
            if (previous.isNull()) {
                qunsetenv("XDG_DATA_DIRS");
            } else {
                qputenv("XDG_DATA_DIRS", previous);
            }
        });

        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("the template does not hold exactly one loadable Latte containment")));
        QVERIFY(!newViewFromFile(layout, path).isValid());

        //! libplasma keeps a placeholder for the plugin it could not load
        QList<Plasma::Containment *> placeholders;
        for (Plasma::Containment *containment : m_corona->containments()) {
            if (!known.contains(containment->id())
                    && coronaContainment(containment->id()).readEntry(QStringLiteral("plugin"), QString()) == QLatin1String("org.kde.latte.containment")) {
                placeholders << containment;
            }
        }
        QCOMPARE(placeholders.size(), 1);
        QVERIFY(!placeholders.first()->pluginMetaData().isValid());
    }

    //! the search path is back and no failed lookup stayed cached
    QVERIFY(newView(layout, QStringLiteral("after-missing.latte")).isValid());
}

QTEST_MAIN(StorageImportTest)

#include "storageimporttest.moc"
