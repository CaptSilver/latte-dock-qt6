/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Real-object behavioral test for Latte::Indicator::Factory. factory.cpp pulls in
// the layouts/importer -> Corona chain through its includes, so it is driven via
// the prebuilt latte-dock application objects (the lattedock-objs object library). A real Factory is
// built over a throwaway XDG data tree holding a few indicator packages, exercising
// the discover -> reload -> alphabetical-register path plus the static helpers, and
// the removal confirmation against a stand-in kpackagetool6.

#include "indicator/factory.h"

#include <KDirWatch>
#include <KPluginMetaData>
#include <KTar>
#include <KZip>

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <memory>

#include <unistd.h>

using Latte::Indicator::Factory;

class IndicatorFactoryTest : public QObject
{
    Q_OBJECT

private:
    enum Format {
        Zip,
        Tar
    };

    QTemporaryDir m_dataDir; // XDG_DATA_HOME / XDG_DATA_DIRS

    QTemporaryDir m_scratch; // archives and loose metadata files, kept out of the data tree

    //! Writes a kpackagetool6 stand-in that records its arguments and exits with exitCode.
    //! Returns the file the arguments land in, or an empty string when the stand-in could not
    //! be made executable; without it the "tool was not run" checks would hold trivially.
    static QString installFakeKPackageTool(const QString &dir, int exitCode)
    {
        const QString argsFile = dir + QStringLiteral("/args");
        QFile tool(dir + QStringLiteral("/kpackagetool6"));
        if (!tool.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return QString();
        }
        const QByteArray script = QStringLiteral("#!/bin/sh\nprintf '%s\\n' \"$@\" > \"%1\"\nexit %2\n").arg(argsFile).arg(exitCode).toUtf8();
        if (tool.write(script) != script.size()) {
            return QString();
        }
        tool.close();
        if (!tool.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner)
            || !QFileInfo(tool.fileName()).isExecutable()) {
            return QString();
        }
        return argsFile;
    }

    //! The removal question removeIndicator() leaves on screen, if any.
    static QDialog *removalConfirmation()
    {
        const auto widgets = QApplication::topLevelWidgets();
        for (QWidget *widget : widgets) {
            auto dialog = qobject_cast<QDialog *>(widget);
            if (dialog && dialog->isVisible() && dialog->objectName() == QLatin1String("warning")) {
                return dialog;
            }
        }
        return nullptr;
    }

    QString indicatorsRoot() const { return m_dataDir.path() + QStringLiteral("/latte/indicators"); }

    //! The indicators directory exactly as Factory spells it for its KDirWatch
    //! registrations; the dirty handler compares by string, so it is not built from
    //! m_dataDir by hand.
    static QString watchedIndicatorsRoot()
    {
        return QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation).constFirst() + QStringLiteral("/latte/indicators");
    }

    static QString metadataJson(const QString &id, const QString &name, const QString &category, const QString &mainScript = QStringLiteral("main.qml"))
    {
        return QStringLiteral(
                   "{\n"
                   "  \"KPlugin\": { \"Id\": \"%1\", \"Name\": \"%2\", \"Category\": \"%3\" },\n"
                   "  \"X-Latte-MainScript\": \"%4\"\n"
                   "}\n")
            .arg(id, name, category, mainScript);
    }

    // Write an indicator package with a valid KPlugin metadata.json (and a main.qml).
    void writeIndicator(const QString &dirName, const QString &id, const QString &name, const QString &category,
                        const QString &mainScript = QStringLiteral("main.qml"), const QString &root = QString())
    {
        const QString dir = (root.isEmpty() ? indicatorsRoot() : root) + QLatin1Char('/') + dirName;
        const QString uiPath = dir + QStringLiteral("/package/") + mainScript;
        QVERIFY2(QDir().mkpath(QFileInfo(uiPath).absolutePath()), qPrintable(uiPath));

        const QString json = metadataJson(id, name, category, mainScript);
        QFile f(dir + QStringLiteral("/metadata.json"));
        QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Text), qPrintable(f.fileName()));
        f.write(json.toUtf8());
        f.close();

        QFile ui(uiPath);
        QVERIFY2(ui.open(QIODevice::WriteOnly | QIODevice::Text), qPrintable(ui.fileName()));
        ui.write("import QtQuick\nItem {}\n");
        ui.close();
    }

    // Build the kind of *.indicator.latte a user picks in "Add Indicator...": one
    // package directory, metadata.json and all, zipped or tarred as the import
    // supports both. A non-empty topLevelDesktopMetadata adds a metadata.desktop at the
    // archive root beside the package directory, as a leftover from the package's
    // Plasma 5 days.
    QString writeIndicatorArchive(const QString &fileName, const QString &dirName, const QString &id, Format format = Zip,
                                  const QByteArray &topLevelDesktopMetadata = QByteArray())
    {
        const QString path = m_scratch.path() + QLatin1Char('/') + fileName;
        std::unique_ptr<KArchive> archive;

        if (format == Zip) {
            archive = std::make_unique<KZip>(path);
        } else {
            archive = std::make_unique<KTar>(path, QStringLiteral("application/x-tar"));
        }

        if (!archive->open(QIODevice::WriteOnly)) {
            return QString();
        }

        archive->writeFile(dirName + QStringLiteral("/metadata.json"),
                           metadataJson(id, QStringLiteral("Payload Indicator"), QStringLiteral("Latte Indicator")).toUtf8());
        archive->writeFile(dirName + QStringLiteral("/package/main.qml"), QByteArray("import QtQuick\nItem {}\n"));

        if (!topLevelDesktopMetadata.isEmpty()) {
            archive->writeFile(QStringLiteral("metadata.desktop"), topLevelDesktopMetadata);
        }

        archive->close();

        return path;
    }

    // What a Plasma 5 indicator shipped instead of metadata.json.
    static QByteArray plasma5DesktopMetadata(const QString &id)
    {
        return QStringLiteral(
                   "[Desktop Entry]\n"
                   "Name=Old Format Indicator\n"
                   "Type=Service\n"
                   "X-KDE-ServiceTypes=Latte/Indicator\n"
                   "X-KDE-PluginInfo-Name=%1\n"
                   "X-KDE-PluginInfo-Category=Latte Indicator\n"
                   "X-Latte-MainScript=ui/main.qml\n")
            .arg(id)
            .toUtf8();
    }

    // A loose metadata.json for the record-level checks; the file name doubles as the
    // KPluginMetaData id fallback, so it is unique per case.
    KPluginMetaData loadMetadata(const QString &fileName, const QString &id)
    {
        const QString path = m_scratch.path() + QLatin1Char('/') + fileName;
        QFile f(path);

        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            return KPluginMetaData();
        }

        f.write(metadataJson(id, QStringLiteral("Some Indicator"), QStringLiteral("Latte Indicator")).toUtf8());
        f.close();

        return KPluginMetaData::fromJsonFile(path);
    }

private Q_SLOTS:
    void initTestCase();

    void discoversAndSortsCustomIndicators();
    void rejectsInvalidCategory();
    void pluginTypeQueries();
    void emptyTreeRegistersNoDefaultIndicator();
    void customListsAgreeWithIsCustomType();
    void pluginIndexOrdersBuiltinsBeforeCustoms();
    void metadataFileAbsolutePath_findsOnlyJson();
    void staticMetadataValidity();
    void desktopFormatMetadataIsNotLoadable();
    void commandSucceeded_reportsOnlyACleanExit_data();
    void commandSucceeded_reportsOnlyACleanExit();
    void removeIndicatorIgnoresAnUnknownId();
    void removeIndicatorDeclinedRunsNothing();
    void removeIndicatorConfirmedRunsThePackageTool_data();
    void removeIndicatorConfirmedRunsThePackageTool();

    //! Declared last: a successful import adds an indicator to the data tree, which
    //! would throw off discoversAndSortsCustomIndicators()'s exact count.
    void metadataAreValidRejectsUnsafeIds();
    void importRejectsTraversingPluginId();
    void importCreatesMissingIndicatorsRoot();
    void importFindsPackageBelowATopLevelDesktopFile();
    void importFailsWhenThePackageCannotBeMoved();
    void importAcceptsTarArchives();
    void importFailsCleanlyWithUnusableTmpdir();

    //! These add packages to the shared tree and remove them again, or work in trees of
    //! their own.
    void userCopyKeepsOwnershipOverASystemCopy();
    void reloadRefreshesMetadataOfAKnownIndicator();
};

void IndicatorFactoryTest::initTestCase()
{
    QVERIFY(m_dataDir.isValid());
    QVERIFY(m_scratch.isValid());

    // KNotification would otherwise pop real import toasts onto the session's desktop.
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/dev/null");

    qputenv("XDG_DATA_HOME", m_dataDir.path().toLocal8Bit());
    qputenv("XDG_DATA_DIRS", m_dataDir.path().toLocal8Bit());

    // Three well-formed custom indicators (discovered in filesystem order) plus one
    // with the wrong category that must be ignored.
    writeIndicator(QStringLiteral("zeta"), QStringLiteral("org.kde.latte.custom.zeta"), QStringLiteral("Zeta Indicator"), QStringLiteral("Latte Indicator"));
    writeIndicator(QStringLiteral("alpha"), QStringLiteral("org.kde.latte.custom.alpha"), QStringLiteral("Alpha Indicator"), QStringLiteral("Latte Indicator"));
    writeIndicator(QStringLiteral("mango"), QStringLiteral("org.kde.latte.custom.mango"), QStringLiteral("Mango Indicator"), QStringLiteral("Latte Indicator"));
    // Packages carrying the built-in ids: the factory has to keep them out of the
    // custom lists.
    writeIndicator(QStringLiteral("org.kde.latte.default"), QStringLiteral("org.kde.latte.default"), QStringLiteral("Latte"), QStringLiteral("Latte Indicator"));
    writeIndicator(QStringLiteral("org.kde.latte.plasma"), QStringLiteral("org.kde.latte.plasma"), QStringLiteral("Plasma"), QStringLiteral("Latte Indicator"));
    writeIndicator(QStringLiteral("org.kde.latte.plasmatabstyle"), QStringLiteral("org.kde.latte.plasmatabstyle"), QStringLiteral("Plasma Tab Style"), QStringLiteral("Latte Indicator"));
    writeIndicator(QStringLiteral("broken"), QStringLiteral("org.kde.latte.custom.broken"), QStringLiteral("Broken Indicator"), QStringLiteral("Not An Indicator"));
}

void IndicatorFactoryTest::discoversAndSortsCustomIndicators()
{
    Factory factory(nullptr);

    // The three valid customs are registered and their names sorted alphabetically
    // regardless of the discovery order (the reload() insertion sort).
    QCOMPARE(factory.customPluginsCount(), 3);
    QCOMPARE(factory.customPluginNames(),
             (QStringList{QStringLiteral("Alpha Indicator"), QStringLiteral("Mango Indicator"), QStringLiteral("Zeta Indicator")}));
    QCOMPARE(factory.customPluginIds(),
             (QStringList{QStringLiteral("org.kde.latte.custom.alpha"), QStringLiteral("org.kde.latte.custom.mango"), QStringLiteral("org.kde.latte.custom.zeta")}));

    QVERIFY(factory.metadata(QStringLiteral("org.kde.latte.custom.alpha")).isValid());
    QCOMPARE(factory.metadata(QStringLiteral("org.kde.latte.custom.alpha")).name(), QStringLiteral("Alpha Indicator"));
}

void IndicatorFactoryTest::rejectsInvalidCategory()
{
    Factory factory(nullptr);
    // The wrong-category package parses but fails metadataAreValid(), so it never
    // registers.
    QVERIFY(!factory.pluginExists(QStringLiteral("org.kde.latte.custom.broken")));
    QVERIFY(!factory.customPluginIds().contains(QStringLiteral("org.kde.latte.custom.broken")));
}

void IndicatorFactoryTest::pluginTypeQueries()
{
    Factory factory(nullptr);
    QVERIFY(factory.pluginExists(QStringLiteral("org.kde.latte.custom.zeta")));
    QVERIFY(!factory.pluginExists(QStringLiteral("org.kde.latte.custom.nope")));

    QVERIFY(factory.isCustomType(QStringLiteral("org.kde.latte.custom.zeta")));
    // The three built-in ids are never "custom".
    QVERIFY(!factory.isCustomType(QStringLiteral("org.kde.latte.default")));
    QVERIFY(!factory.isCustomType(QStringLiteral("org.kde.latte.plasma")));
    QVERIFY(!factory.isCustomType(QStringLiteral("org.kde.latte.plasmatabstyle")));
}

void IndicatorFactoryTest::emptyTreeRegistersNoDefaultIndicator()
{
    QTemporaryDir empty;
    QVERIFY(empty.isValid());

    const QByteArray previousDataHome = qgetenv("XDG_DATA_HOME");
    const QByteArray previousDataDirs = qgetenv("XDG_DATA_DIRS");
    auto restore = qScopeGuard([&]() {
        qputenv("XDG_DATA_HOME", previousDataHome);
        qputenv("XDG_DATA_DIRS", previousDataDirs);
    });
    qputenv("XDG_DATA_HOME", empty.path().toLocal8Bit());
    qputenv("XDG_DATA_DIRS", empty.path().toLocal8Bit());

    Factory factory(nullptr);

    const QString id = QStringLiteral("org.kde.latte.default");
    QVERIFY(!factory.pluginExists(id));
    QVERIFY(!factory.metadata(id).isValid());
}

void IndicatorFactoryTest::customListsAgreeWithIsCustomType()
{
    Factory factory(nullptr);

    const QStringList builtins{QStringLiteral("org.kde.latte.default"), QStringLiteral("org.kde.latte.plasma"), QStringLiteral("org.kde.latte.plasmatabstyle")};

    for (const QString &id : builtins) {
        QVERIFY2(factory.pluginExists(id), qPrintable(id));
        QVERIFY2(!factory.isCustomType(id), qPrintable(id));
        QVERIFY2(!factory.customPluginIds().contains(id), qPrintable(id));
    }

    for (const QString &id : factory.customPluginIds()) {
        QVERIFY2(factory.isCustomType(id), qPrintable(id));
    }
}

void IndicatorFactoryTest::pluginIndexOrdersBuiltinsBeforeCustoms()
{
    const QString defaultId = QStringLiteral("org.kde.latte.default");
    const QString plasmaId = QStringLiteral("org.kde.latte.plasma");
    const QString tabStyleId = QStringLiteral("org.kde.latte.plasmatabstyle");

    {
        Factory factory(nullptr);

        QCOMPARE(factory.pluginIndex(defaultId), 0);
        QCOMPARE(factory.pluginIndex(plasmaId), 1);
        QCOMPARE(factory.pluginIndex(tabStyleId), 2);

        const QStringList ids = factory.customPluginIds();
        QVERIFY(!ids.isEmpty());

        for (int i = 0; i < ids.count(); ++i) {
            QCOMPARE(factory.pluginIndex(ids.at(i)), 3 + i);
        }

        QCOMPARE(factory.pluginIndex(QStringLiteral("org.kde.latte.custom.nope")), -1);
    }

    // The built-ins keep their place whether or not their packages are installed.
    QTemporaryDir empty;
    QVERIFY(empty.isValid());

    const QByteArray previousDataHome = qgetenv("XDG_DATA_HOME");
    const QByteArray previousDataDirs = qgetenv("XDG_DATA_DIRS");
    auto restore = qScopeGuard([&]() {
        qputenv("XDG_DATA_HOME", previousDataHome);
        qputenv("XDG_DATA_DIRS", previousDataDirs);
    });
    qputenv("XDG_DATA_HOME", empty.path().toLocal8Bit());
    qputenv("XDG_DATA_DIRS", empty.path().toLocal8Bit());

    Factory emptyFactory(nullptr);

    QCOMPARE(emptyFactory.pluginIndex(defaultId), 0);
    QCOMPARE(emptyFactory.pluginIndex(plasmaId), 1);
    QCOMPARE(emptyFactory.pluginIndex(tabStyleId), 2);
    QCOMPARE(emptyFactory.pluginIndex(QStringLiteral("org.kde.latte.custom.zeta")), -1);
}

void IndicatorFactoryTest::metadataFileAbsolutePath_findsOnlyJson()
{
    QTemporaryDir probe;
    QVERIFY(probe.isValid());

    // Empty dir -> nothing found.
    QVERIFY(Factory::metadataFileAbsolutePath(probe.path()).isEmpty());

    // A desktop file alone is not metadata: nothing downstream can parse it.
    const QString desktop = probe.path() + QStringLiteral("/metadata.desktop");
    QFile d(desktop);
    QVERIFY(d.open(QIODevice::WriteOnly));
    d.write(plasma5DesktopMetadata(QStringLiteral("org.kde.latte.custom.oldformat")));
    d.close();
    QCOMPARE(Factory::metadataFileAbsolutePath(probe.path()), QString());

    // metadata.json is found whether or not a desktop file sits next to it.
    const QString jsonPath = probe.path() + QStringLiteral("/metadata.json");
    QFile j(jsonPath);
    QVERIFY(j.open(QIODevice::WriteOnly));
    j.write("{}\n");
    j.close();
    QCOMPARE(Factory::metadataFileAbsolutePath(probe.path()), jsonPath);
}

void IndicatorFactoryTest::desktopFormatMetadataIsNotLoadable()
{
    // The Factory looks only for metadata.json because fromJsonFile() cannot read a
    // desktop file. If it ever can, the lookup has to consider metadata.desktop again.
    const QString dir = m_scratch.path() + QStringLiteral("/oldformat");
    QVERIFY(QDir().mkpath(dir));

    const QString path = dir + QStringLiteral("/metadata.desktop");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(plasma5DesktopMetadata(QStringLiteral("org.kde.latte.custom.oldformat")));
    f.close();

    KPluginMetaData parsed = KPluginMetaData::fromJsonFile(path);
    QVERIFY2(parsed.pluginId() != QLatin1String("org.kde.latte.custom.oldformat") && parsed.category().isEmpty() && parsed.value(QStringLiteral("X-Latte-MainScript")).isEmpty(),
             "fromJsonFile() read a .desktop file; the Factory would have to look for metadata.desktop again");
    QVERIFY(!Factory::metadataAreValid(parsed));
}

void IndicatorFactoryTest::staticMetadataValidity()
{
    // A non-existent file is never valid.
    QString missing = m_dataDir.path() + QStringLiteral("/nowhere/metadata.json");
    QVERIFY(!Factory::metadataAreValid(missing));

    // A real indicator's metadata.json parses valid.
    QString good = indicatorsRoot() + QStringLiteral("/alpha/metadata.json");
    QVERIFY(Factory::metadataAreValid(good));

    // The record-level check enforces category + main script.
    KPluginMetaData valid = KPluginMetaData::fromJsonFile(good);
    QVERIFY(Factory::metadataAreValid(valid));

    KPluginMetaData wrongCategory = KPluginMetaData::fromJsonFile(indicatorsRoot() + QStringLiteral("/broken/metadata.json"));
    QVERIFY(!Factory::metadataAreValid(wrongCategory));
}

void IndicatorFactoryTest::commandSucceeded_reportsOnlyACleanExit_data()
{
    QTest::addColumn<QString>("program");
    QTest::addColumn<QStringList>("arguments");
    QTest::addColumn<int>("timeoutMsecs");
    QTest::addColumn<bool>("expected");

    QTest::newRow("clean exit") << QStringLiteral("true") << QStringList() << 30000 << true;
    QTest::newRow("non-zero exit") << QStringLiteral("false") << QStringList() << 30000 << false;
    // An absolute path under the scratch dir, so PATH cannot make it exist.
    QTest::newRow("never started") << (m_scratch.path() + QStringLiteral("/no-such-program")) << QStringList() << 30000 << false;
    // sleep itself, not sh -c: killing a shell would orphan the sleep.
    QTest::newRow("timed out") << QStringLiteral("sleep") << QStringList{QStringLiteral("30")} << 200 << false;
}

void IndicatorFactoryTest::commandSucceeded_reportsOnlyACleanExit()
{
    QFETCH(QString, program);
    QFETCH(QStringList, arguments);
    QFETCH(int, timeoutMsecs);
    QFETCH(bool, expected);

    QElapsedTimer timer;
    timer.start();
    QCOMPARE(Factory::commandSucceeded(program, arguments, timeoutMsecs), expected);
    // The timed-out row must return near its timeout, not when the child ends.
    QVERIFY2(timer.elapsed() < 10000, qPrintable(QStringLiteral("took %1 ms").arg(timer.elapsed())));
}

void IndicatorFactoryTest::removeIndicatorIgnoresAnUnknownId()
{
    if (QGuiApplication::platformName() != QLatin1String("offscreen")) {
        QSKIP("needs QT_QPA_PLATFORM=offscreen");
    }
    QVERIFY(removalConfirmation() == nullptr);

    QTemporaryDir bin(m_scratch.path() + QStringLiteral("/bin-XXXXXX"));
    QVERIFY(bin.isValid());
    const QString argsFile = installFakeKPackageTool(bin.path(), 0);
    QVERIFY(!argsFile.isEmpty());
    // the stand-in alone on PATH, so the real kpackagetool6 cannot run
    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", bin.path().toLocal8Bit());
    auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

    Factory factory(nullptr);
    factory.removeIndicator(QStringLiteral("org.kde.latte.custom.nosuch"));
    QCoreApplication::processEvents();

    QVERIFY(removalConfirmation() == nullptr);
    QVERIFY(!QFile::exists(argsFile));
}

void IndicatorFactoryTest::removeIndicatorDeclinedRunsNothing()
{
    if (QGuiApplication::platformName() != QLatin1String("offscreen")) {
        QSKIP("needs QT_QPA_PLATFORM=offscreen");
    }
    QVERIFY(removalConfirmation() == nullptr);

    QTemporaryDir bin(m_scratch.path() + QStringLiteral("/bin-XXXXXX"));
    QVERIFY(bin.isValid());
    const QString argsFile = installFakeKPackageTool(bin.path(), 0);
    QVERIFY(!argsFile.isEmpty());
    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", bin.path().toLocal8Bit());
    auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

    Factory factory(nullptr);
    factory.removeIndicator(QStringLiteral("org.kde.latte.custom.alpha"));

    QPointer<QDialog> dialog = removalConfirmation();
    QVERIFY(dialog);
    bool namesTheIndicator = false;
    const auto labels = dialog->findChildren<QLabel *>();
    for (const QLabel *label : labels) {
        namesTheIndicator = namesTheIndicator || label->text().contains(QStringLiteral("Alpha Indicator"));
    }
    QVERIFY(namesTheIndicator);

    auto buttons = dialog->findChild<QDialogButtonBox *>();
    QVERIFY(buttons);
    buttons->button(QDialogButtonBox::No)->click();

    QTRY_VERIFY(!dialog);
    QVERIFY(!QFile::exists(argsFile));
    QVERIFY(QFile::exists(indicatorsRoot() + QStringLiteral("/alpha/metadata.json")));
}

void IndicatorFactoryTest::removeIndicatorConfirmedRunsThePackageTool_data()
{
    QTest::addColumn<int>("exitCode");

    QTest::newRow("tool succeeds") << 0;
    QTest::newRow("tool fails") << 1;
}

void IndicatorFactoryTest::removeIndicatorConfirmedRunsThePackageTool()
{
    if (QGuiApplication::platformName() != QLatin1String("offscreen")) {
        QSKIP("needs QT_QPA_PLATFORM=offscreen");
    }
    QFETCH(int, exitCode);
    QVERIFY(removalConfirmation() == nullptr);

    QTemporaryDir bin(m_scratch.path() + QStringLiteral("/bin-XXXXXX"));
    QVERIFY(bin.isValid());
    const QString argsFile = installFakeKPackageTool(bin.path(), exitCode);
    QVERIFY(!argsFile.isEmpty());
    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", bin.path().toLocal8Bit());
    auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

    Factory factory(nullptr);
    factory.removeIndicator(QStringLiteral("org.kde.latte.custom.alpha"));

    QPointer<QDialog> dialog = removalConfirmation();
    QVERIFY(dialog);
    auto buttons = dialog->findChild<QDialogButtonBox *>();
    QVERIFY(buttons);
    buttons->button(QDialogButtonBox::Yes)->click();

    // the stand-in runs synchronously inside the click. Whether the success or the failure
    // notification follows is not observable on a dead bus; the source guard pins that branch.
    QFile args(argsFile);
    QVERIFY2(args.open(QIODevice::ReadOnly), "the package tool was not run");
    QCOMPARE(QString::fromUtf8(args.readAll()), QStringLiteral("-r\norg.kde.latte.custom.alpha\n-t\nLatte/Indicator\n"));
    QTRY_VERIFY(!dialog);
}

void IndicatorFactoryTest::metadataAreValidRejectsUnsafeIds()
{
    // The id ends up as a directory name under the indicators tree and as the argument
    // kpackagetool6 removes, so anything that is not a plain component is refused.
    KPluginMetaData traversing = loadMetadata(QStringLiteral("traversing.json"), QStringLiteral("../../x"));
    QVERIFY(!Factory::metadataAreValid(traversing));

    KPluginMetaData dot = loadMetadata(QStringLiteral("dot.json"), QStringLiteral("."));
    QVERIFY(!Factory::metadataAreValid(dot));

    KPluginMetaData dotdot = loadMetadata(QStringLiteral("dotdot.json"), QStringLiteral(".."));
    QVERIFY(!Factory::metadataAreValid(dotdot));

    KPluginMetaData nested = loadMetadata(QStringLiteral("nested.json"), QStringLiteral("ok/sub"));
    QVERIFY(!Factory::metadataAreValid(nested));

    // A trailing newline must not sneak past an unanchored match either.
    KPluginMetaData newline = loadMetadata(QStringLiteral("newline.json"), QStringLiteral("evil\\n"));
    QVERIFY(!Factory::metadataAreValid(newline));

    KPluginMetaData ordinary = loadMetadata(QStringLiteral("ordinary.json"), QStringLiteral("org.kde.latte.custom.alpha"));
    QVERIFY(Factory::metadataAreValid(ordinary));
}

void IndicatorFactoryTest::importRejectsTraversingPluginId()
{
    // Everything the crafted id can reach stays inside the test's own temp tree:
    // <data>/latte/indicators/../../victim resolves to <data>/victim.
    const QString victim = m_dataDir.path() + QStringLiteral("/victim");
    QDir().mkpath(victim);
    QFile keep(victim + QStringLiteral("/keepme.txt"));
    QVERIFY(keep.open(QIODevice::WriteOnly | QIODevice::Text));
    keep.write("precious\n");
    keep.close();

    const QString archivePath = writeIndicatorArchive(QStringLiteral("evil.indicator.latte"),
                                                      QStringLiteral("pkg"),
                                                      QStringLiteral("../../victim"));
    QVERIFY(!archivePath.isEmpty());

    QCOMPARE(Factory::importIndicatorFile(archivePath), Latte::ImportExport::FailedState);

    QVERIFY(QFile::exists(victim + QStringLiteral("/keepme.txt")));
    QVERIFY(!QDir(victim + QStringLiteral("/package")).exists());
}

void IndicatorFactoryTest::importCreatesMissingIndicatorsRoot()
{
    // A profile that never downloaded an indicator has no <data>/latte/indicators.
    QTemporaryDir fresh;
    QVERIFY(fresh.isValid());

    const QByteArray previousDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", fresh.path().toLocal8Bit());

    const QString archivePath = writeIndicatorArchive(QStringLiteral("fresh.indicator.latte"),
                                                      QStringLiteral("pkg"),
                                                      QStringLiteral("org.kde.latte.custom.fresh"));
    const Latte::ImportExport::State state = archivePath.isEmpty() ? Latte::ImportExport::FailedState
                                                                   : Factory::importIndicatorFile(archivePath);

    qputenv("XDG_DATA_HOME", previousDataHome);

    QVERIFY(!archivePath.isEmpty());
    QCOMPARE(state, Latte::ImportExport::InstalledState);
    QVERIFY(QFile::exists(fresh.path() + QStringLiteral("/latte/indicators/org.kde.latte.custom.fresh/metadata.json")));
}

void IndicatorFactoryTest::importFindsPackageBelowATopLevelDesktopFile()
{
    // An archive root can carry a desktop file left over from the package's Plasma 5
    // days; the package one directory down is still importable.
    QTemporaryDir fresh;
    QVERIFY(fresh.isValid());

    const QByteArray previousDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", fresh.path().toLocal8Bit());

    const QString archivePath = writeIndicatorArchive(QStringLiteral("leftover.indicator.latte"),
                                                      QStringLiteral("pkg"),
                                                      QStringLiteral("org.kde.latte.custom.leftover"),
                                                      Zip,
                                                      plasma5DesktopMetadata(QStringLiteral("org.kde.latte.custom.leftover")));
    const Latte::ImportExport::State state = archivePath.isEmpty() ? Latte::ImportExport::FailedState
                                                                   : Factory::importIndicatorFile(archivePath);

    qputenv("XDG_DATA_HOME", previousDataHome);

    const QString installed = fresh.path() + QStringLiteral("/latte/indicators/org.kde.latte.custom.leftover");
    QVERIFY(!archivePath.isEmpty());
    QCOMPARE(state, Latte::ImportExport::InstalledState);
    QVERIFY(QFile::exists(installed + QStringLiteral("/metadata.json")));
    QVERIFY(!QFile::exists(installed + QStringLiteral("/metadata.desktop")));
}

void IndicatorFactoryTest::importFailsWhenThePackageCannotBeMoved()
{
    // mv into a read-only indicators directory exits non-zero; the import must say so.
    if (geteuid() == 0) {
        QSKIP("root ignores directory mode bits, so mv would succeed");
    }

    QTemporaryDir fresh;
    QVERIFY(fresh.isValid());
    const QString indicatorsDir = fresh.path() + QStringLiteral("/latte/indicators");
    QVERIFY(QDir().mkpath(indicatorsDir));

    const QString archivePath = writeIndicatorArchive(QStringLiteral("unmovable.indicator.latte"),
                                                      QStringLiteral("pkg"),
                                                      QStringLiteral("org.kde.latte.custom.unmovable"));
    QVERIFY(!archivePath.isEmpty());

    // No QVERIFY/QCOMPARE between here and the restore: an early return would leave a
    // read-only directory the QTemporaryDir cannot delete and a stale XDG_DATA_HOME.
    const QByteArray previousDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", fresh.path().toLocal8Bit());
    QFile::setPermissions(indicatorsDir, QFileDevice::ReadOwner | QFileDevice::ExeOwner);

    const Latte::ImportExport::State state = Factory::importIndicatorFile(archivePath);

    QFile::setPermissions(indicatorsDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("XDG_DATA_HOME", previousDataHome);

    QCOMPARE(state, Latte::ImportExport::FailedState);
    QVERIFY(!QDir(indicatorsDir + QStringLiteral("/org.kde.latte.custom.unmovable")).exists());
}

void IndicatorFactoryTest::importAcceptsTarArchives()
{
    // A tarred package must import too: KArchive::isOpen() stays true after a failed
    // open(), so a naive isOpen() check would keep feeding a tar to the zip reader.
    const QString archivePath = writeIndicatorArchive(QStringLiteral("tarred.indicator.latte"),
                                                      QStringLiteral("pkg"),
                                                      QStringLiteral("org.kde.latte.custom.tarred"),
                                                      Tar);
    QVERIFY(!archivePath.isEmpty());

    QCOMPARE(Factory::importIndicatorFile(archivePath), Latte::ImportExport::InstalledState);
    QVERIFY(QFile::exists(indicatorsRoot() + QStringLiteral("/org.kde.latte.custom.tarred/metadata.json")));
}

void IndicatorFactoryTest::importFailsCleanlyWithUnusableTmpdir()
{
    // With no usable temp dir the extraction target is an empty string, which resolves
    // to the working directory - so run this from a scratch dir and check it stays clean.
    QTemporaryDir cwd;
    QVERIFY(cwd.isValid());

    const QString archivePath = writeIndicatorArchive(QStringLiteral("valid.indicator.latte"),
                                                      QStringLiteral("pkg"),
                                                      QStringLiteral("org.kde.latte.custom.tmpdir"));
    QVERIFY(!archivePath.isEmpty());

    const QString previousCwd = QDir::currentPath();
    const QByteArray previousTmpDir = qgetenv("TMPDIR");
    QVERIFY(QDir::setCurrent(cwd.path()));
    qputenv("TMPDIR", "/nonexistent/zz");

    const Latte::ImportExport::State state = Factory::importIndicatorFile(archivePath);
    const QStringList leftovers = QDir(cwd.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries);

    if (previousTmpDir.isEmpty()) {
        qunsetenv("TMPDIR");
    } else {
        qputenv("TMPDIR", previousTmpDir);
    }
    QVERIFY(QDir::setCurrent(previousCwd));

    QCOMPARE(state, Latte::ImportExport::FailedState);
    QVERIFY2(leftovers.isEmpty(), qPrintable(leftovers.join(QLatin1Char(','))));
}

void IndicatorFactoryTest::userCopyKeepsOwnershipOverASystemCopy()
{
    QTemporaryDir user;
    QTemporaryDir system;
    QVERIFY(user.isValid());
    QVERIFY(system.isValid());

    const QString id = QStringLiteral("org.kde.latte.custom.shadow");
    const QString userRoot = user.path() + QStringLiteral("/latte/indicators");
    const QString systemRoot = system.path() + QStringLiteral("/latte/indicators");

    writeIndicator(id, id, QStringLiteral("Owner Indicator"), QStringLiteral("Latte Indicator"), QStringLiteral("main.qml"), userRoot);
    if (QTest::currentTestFailed()) {
        return;
    }
    writeIndicator(id, id, QStringLiteral("Intruder Indicator"), QStringLiteral("Latte Indicator"), QStringLiteral("main.qml"), systemRoot);
    if (QTest::currentTestFailed()) {
        return;
    }

    const QByteArray previousDataHome = qgetenv("XDG_DATA_HOME");
    const QByteArray previousDataDirs = qgetenv("XDG_DATA_DIRS");
    auto restore = qScopeGuard([&]() {
        qputenv("XDG_DATA_HOME", previousDataHome);
        qputenv("XDG_DATA_DIRS", previousDataDirs);
    });
    qputenv("XDG_DATA_HOME", user.path().toLocal8Bit());
    qputenv("XDG_DATA_DIRS", system.path().toLocal8Bit());

    Factory factory(nullptr);

    auto checkOwnerKept = [&]() {
        QCOMPARE(factory.metadata(id).name(), QStringLiteral("Owner Indicator"));
        QCOMPARE(factory.uiPath(id), userRoot + QLatin1Char('/') + id + QStringLiteral("/package"));
        QVERIFY(factory.customPluginNames().contains(QStringLiteral("Owner Indicator")));
        QVERIFY(!factory.customPluginNames().contains(QStringLiteral("Intruder Indicator")));
        QCOMPARE(factory.customPluginIds().count(id), 1);
    };

    checkOwnerKept();
    if (QTest::currentTestFailed()) {
        return;
    }

    QSignalSpy changed(&factory, &Factory::indicatorChanged);

    const QString systemDirty = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation).constLast() + QStringLiteral("/latte/indicators/") + id;
    KDirWatch::self()->setDirty(systemDirty);

    checkOwnerKept();
    QCOMPARE(changed.count(), 0);
}

void IndicatorFactoryTest::reloadRefreshesMetadataOfAKnownIndicator()
{
    // Indicators under the home directory count as the user's own.
    const QByteArray previousHome = qgetenv("HOME");
    auto restoreHome = qScopeGuard([&]() { qputenv("HOME", previousHome); });
    qputenv("HOME", m_dataDir.path().toLocal8Bit());

    const QString id = QStringLiteral("org.kde.latte.custom.reload");
    const QString category = QStringLiteral("Latte Indicator");
    auto removePackage = qScopeGuard([&]() { QDir(indicatorsRoot() + QLatin1Char('/') + id).removeRecursively(); });

    writeIndicator(id, id, QStringLiteral("Beta Indicator"), category);
    if (QTest::currentTestFailed()) {
        return;
    }

    Factory factory(nullptr);
    QSignalSpy changed(&factory, &Factory::indicatorChanged);

    QCOMPARE(factory.metadata(id).name(), QStringLiteral("Beta Indicator"));
    QCOMPARE(factory.customLocalPluginIds().count(id), 1);

    writeIndicator(id, id, QStringLiteral("Yak Indicator"), category, QStringLiteral("ui/renamed.qml"));
    if (QTest::currentTestFailed()) {
        return;
    }

    KDirWatch::self()->setDirty(watchedIndicatorsRoot() + QLatin1Char('/') + id);

    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().first().toString(), id);

    QCOMPARE(factory.metadata(id).name(), QStringLiteral("Yak Indicator"));
    QCOMPARE(factory.metadata(id).value(QStringLiteral("X-Latte-MainScript")), QStringLiteral("ui/renamed.qml"));
    QVERIFY(factory.uiPath(id).endsWith(QLatin1Char('/') + id + QStringLiteral("/package/ui")));

    const QStringList ids = factory.customPluginIds();
    const QStringList names = factory.customPluginNames();
    QCOMPARE(ids.count(id), 1);
    QCOMPARE(ids.size(), names.size());
    QCOMPARE(names.at(ids.indexOf(id)), QStringLiteral("Yak Indicator"));
    QVERIFY(!names.contains(QStringLiteral("Beta Indicator")));
    QVERIFY(std::is_sorted(names.constBegin(), names.constEnd(), [](const QString &a, const QString &b) {
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    }));

    QCOMPARE(factory.customLocalPluginIds().count(id), 1);
}

QTEST_MAIN(IndicatorFactoryTest)
#include "indicatorfactorytest.moc"
