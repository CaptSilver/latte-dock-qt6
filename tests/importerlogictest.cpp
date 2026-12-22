/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Real-object behavioral test for the static parser/path helpers of
// app/layouts/importer.cpp (Latte::Layouts::Importer). The header drags in
// manager.h/lattecorona.h transitively, so importer.cpp is driven through the
// prebuilt latte-dock application objects (the lattedock-objs object library), not recompiled here.
//
// This test calls the REAL compiled statics rather than re-implementing the
// suffix/extension string logic in the test itself:
//   fileVersion() (incl. the .latterc KTar archive branch a mirror can't reach),
//   nameOfConfigFile(), layoutUserDir()/layoutUserFilePath(), layoutExists() and
//   existingLayoutFilePath() (both refuse a name that escapes the layouts dir),
//   uniqueLayoutName(), availableLayouts(), systemShellDataPath(),
//   layoutTemplateSystemFilePath(), standardPaths()/standardPathsFor() ordering,
//   and the multipleLayoutsStatus() KConfig round-trip.
// The directories the statics read come from XDG_CONFIG_HOME / XDG_DATA_*, all
// pointed at throwaway temp dirs so the host config is never touched.

#include "layouts/importer.h"
#include "layout/abstractlayout.h"
#include "apptypes.h"
#include "xdgsandbox.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KArchiveDirectory>
#include <KTar>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>

using Latte::Layouts::Importer;

class ImporterLogicTest : public QObject
{
    Q_OBJECT

private:
    XdgSandbox m_sandbox;    // XDG_CONFIG_HOME -> Latte::configPath(), XDG_DATA_HOME -> user data root
    QTemporaryDir m_dataDir; // XDG_DATA_DIRS   -> system data root

    QString configPath() const { return m_sandbox.configHome(); }
    QString latteDir() const { return m_sandbox.configHome() + QStringLiteral("/latte"); }

    // Write a .layout.latte KConfig with the given LayoutSettings/version.
    QString writeLayoutFile(const QString &path, int version)
    {
        KConfig c(path);
        c.group(QStringLiteral("LayoutSettings")).writeEntry(QStringLiteral("version"), version);
        c.sync();
        return path;
    }

    // A .layout.latte whose only content is the given group, with no LayoutSettings/version key:
    // what a hand-written or stripped file looks like. Latte's own files always carry the key.
    QString writeVersionlessLayoutFile(const QString &path, const QString &group)
    {
        KConfig c(path);
        c.group(group).group(QStringLiteral("1")).writeEntry(QStringLiteral("plugin"), QStringLiteral("org.kde.latte.containment"));
        c.sync();
        return path;
    }

    // Build a .latterc tar archive holding the named member files. Each pair is
    // (archive member name -> a KConfig group/key/value triplet rendered to text),
    // matching what fileVersion() peeks at: lattedockrc[UniversalSettings/version]
    // and lattedock-appletsrc[LayoutSettings/version].
    QString writeArchive(const QString &path,
                         int rcVersion,      // -1 = omit lattedockrc
                         int appletsVersion, // -1 = omit lattedock-appletsrc
                         bool withLatteDir)
    {
        KTar archive(path, QStringLiteral("application/x-tar"));
        if (!archive.open(QIODevice::WriteOnly)) {
            return QString();
        }

        if (rcVersion >= 0) {
            const QByteArray rc = QStringLiteral("[UniversalSettings]\nversion=%1\n")
                                      .arg(rcVersion)
                                      .toUtf8();
            archive.writeFile(QStringLiteral("lattedockrc"), rc);
        }
        if (appletsVersion >= 0) {
            const QByteArray applets = QStringLiteral("[LayoutSettings]\nversion=%1\n")
                                           .arg(appletsVersion)
                                           .toUtf8();
            archive.writeFile(QStringLiteral("lattedock-appletsrc"), applets);
        }
        if (withLatteDir) {
            // A directory entry; copyTo() recreates it so QDir(latte).exists() is true.
            archive.writeFile(QStringLiteral("latte/dummy"), QByteArray("x"));
        }

        archive.close();
        return path;
    }

    // Build an old-style lattedock-appletsrc: one Latte containment for the given
    // session (DefaultSession=0 / AlternativeSession=1) whose applet references a
    // systray containment, the systray containment itself, and the per-session
    // global launchers. No LayoutSettings/version, so it reads as pre-v2 and is
    // eligible for old-format import.
    QString writeOldAppletsrc(const QString &path, int session, int systrayId,
                              const QStringList &defaultLaunchers,
                              const QStringList &alternativeLaunchers)
    {
        KConfig config(path);
        KConfigGroup containments = config.group(QStringLiteral("Containments"));

        KConfigGroup latteContainment = containments.group(QStringLiteral("1"));
        latteContainment.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.kde.latte.containment"));
        latteContainment.writeEntry(QStringLiteral("session"), session);

        KConfigGroup appletConfig = latteContainment.group(QStringLiteral("Applets"))
                                        .group(QStringLiteral("10"))
                                        .group(QStringLiteral("Configuration"));
        appletConfig.writeEntry(QStringLiteral("SystrayContainmentId"), QString::number(systrayId));

        if (systrayId != -1) {
            KConfigGroup systray = containments.group(QString::number(systrayId));
            systray.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.kde.plasma.private.systemtray"));
        }

        KConfigGroup general = config.group(QStringLiteral("General"));
        general.writeEntry(QStringLiteral("globalLaunchers_default"), defaultLaunchers);
        general.writeEntry(QStringLiteral("globalLaunchers_alternative"), alternativeLaunchers);

        config.sync();
        return path;
    }

private Q_SLOTS:
    void initTestCase();

    void fileVersionLayoutFiles();
    void fileVersionLayoutWithoutVersionKey();
    void fileVersionLayoutWithoutVersionKeyOrKnownGroup();
    void fileVersionMissingAndForeign();
    void fileVersionArchiveConfigV1();
    void fileVersionArchiveConfigV2();
    void fileVersionArchiveUnknown();
    void nameOfConfigFile_data();
    void nameOfConfigFile();
    void layoutPaths();
    void layoutExistsAndAvailable();
    void uniqueLayoutNameDedups();
    void systemPaths();
    void standardPathsOrdering();
    void multipleLayoutsStatusRoundTrip();

    void importLayoutHelperCopiesV2();
    void importLayoutHelperRejectsNonV2();
    void importLayoutHelperCopiesVersionless();
    void importLayoutHelperDedupsName();
    void importLayoutHelperRejectsNameThatEscapesTheLayoutsDir();
    void importLayoutHelperRejectsUnusableFileStem();
    void copyLayoutFileReportsAFailedCopy();
    void importLayoutHelperReturnsNothingWhenTheLayoutsDirCannotBeCreated();
    void importLayoutHelperReturnsNothingWhenTheCopyFails();
    void importLayoutInstanceRejectsUnusableName();
    void existingLayoutFilePathStaysInsideTheLayoutsDir();
    void availableTemplatesScanAndDedup();
    void autostartEnableDisableRoundTrip();
    void enableAutostartCopiesTheSystemDesktopFileOverTheUsers();
    void enableAutostartReportsFailure();
    void checkRepairMovesLinkedContainments();
    void importLayoutInstanceEmitsSignal();
    void storageTmpDirExists();
    void exportFullConfigurationArchivesTree();
    void importOldLayoutDefaultSession();
    void importOldLayoutAlternativeSession();
    void importOldLayoutRejectsWhenNoLatteContainment();
    void importOldConfigurationExtractsAndImports();
    void importOldConfigurationRejectsMissingAndWrongFormat();
    void importOldConfigurationDerivesNameFromArchive();
    void importHelperKeepsTheOldConfigurationWhenTheInstallFails();
    void importHelperInstallsVersionOneConfiguration();
    void importHelperExtractsConfigArchive();
};

void ImporterLogicTest::initTestCase()
{
    QVERIFY(m_dataDir.isValid());
    // configPath() reads ConfigLocation (XDG_CONFIG_HOME); layout dir lives under it.
    QVERIFY(m_sandbox.arm());
    // systemShellDataPath()/standardPaths() read GenericDataLocation. The two roots must be
    // DIFFERENT dirs: point both at one path and standardPaths() answers with two identical
    // strings, which makes it its own reverse and any ordering assertion vacuous.
    qputenv("XDG_DATA_DIRS", m_dataDir.path().toLocal8Bit());

    QDir(configPath()).mkpath(QStringLiteral("latte"));
}

void ImporterLogicTest::fileVersionLayoutFiles()
{
    const QString v2 = writeLayoutFile(latteDir() + QStringLiteral("/v2.layout.latte"), 2);
    const QString v1 = writeLayoutFile(latteDir() + QStringLiteral("/v1.layout.latte"), 1);

    QCOMPARE(Importer::fileVersion(v2), Importer::LayoutVersion2);
    // A .layout.latte with version != 2 is not a recognised modern layout.
    QCOMPARE(Importer::fileVersion(v1), Importer::UnknownFileType);
}

void ImporterLogicTest::fileVersionLayoutWithoutVersionKey()
{
    // The loader reads a missing version key as 2, so a file with a layout group but no key is a
    // current layout; an explicit version other than 2 is still refused (fileVersionLayoutFiles).
    const QString withSettings = writeVersionlessLayoutFile(configPath() + QStringLiteral("/nokey-settings.layout.latte"),
                                                            QStringLiteral("LayoutSettings"));
    const QString withContainments = writeVersionlessLayoutFile(configPath() + QStringLiteral("/nokey-containments.layout.latte"),
                                                                QStringLiteral("Containments"));

    QCOMPARE(Importer::fileVersion(withSettings), Importer::LayoutVersion2);
    QCOMPARE(Importer::fileVersion(withContainments), Importer::LayoutVersion2);
}

void ImporterLogicTest::fileVersionLayoutWithoutVersionKeyOrKnownGroup()
{
    // Without a version key the file must at least look like a layout.
    const QString empty = configPath() + QStringLiteral("/empty.layout.latte");
    QFile f(empty);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();
    const QString foreign = writeVersionlessLayoutFile(configPath() + QStringLiteral("/foreign.layout.latte"),
                                                       QStringLiteral("SomethingElse"));

    QCOMPARE(Importer::fileVersion(empty), Importer::UnknownFileType);
    QCOMPARE(Importer::fileVersion(foreign), Importer::UnknownFileType);
}

void ImporterLogicTest::fileVersionMissingAndForeign()
{
    QCOMPARE(Importer::fileVersion(latteDir() + QStringLiteral("/nope.layout.latte")),
             Importer::UnknownFileType);

    // A file that exists but is neither .layout.latte nor .latterc.
    const QString txt = configPath() + QStringLiteral("/plain.txt");
    QFile f(txt);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("hello");
    f.close();
    QCOMPARE(Importer::fileVersion(txt), Importer::UnknownFileType);

    // A .latterc path that does not exist at all.
    QCOMPARE(Importer::fileVersion(configPath() + QStringLiteral("/ghost.latterc")),
             Importer::UnknownFileType);
}

void ImporterLogicTest::fileVersionArchiveConfigV1()
{
    // version-1 rc + version-1 applets => ConfigVersion1.
    const QString arc = writeArchive(configPath() + QStringLiteral("/old.latterc"),
                                     /*rc*/ 1, /*applets*/ 1, /*latteDir*/ false);
    QVERIFY(!arc.isEmpty());
    QCOMPARE(Importer::fileVersion(arc), Importer::ConfigVersion1);
}

void ImporterLogicTest::fileVersionArchiveConfigV2()
{
    // version-2 rc + a latte/ directory => ConfigVersion2.
    const QString arc = writeArchive(configPath() + QStringLiteral("/new.latterc"),
                                     /*rc*/ 2, /*applets*/ -1, /*latteDir*/ true);
    QVERIFY(!arc.isEmpty());
    QCOMPARE(Importer::fileVersion(arc), Importer::ConfigVersion2);
}

void ImporterLogicTest::fileVersionArchiveUnknown()
{
    // version-2 rc but no latte/ dir: neither v1 nor a complete v2 => Unknown.
    const QString arc = writeArchive(configPath() + QStringLiteral("/partial.latterc"),
                                     /*rc*/ 2, /*applets*/ -1, /*latteDir*/ false);
    QVERIFY(!arc.isEmpty());
    QCOMPARE(Importer::fileVersion(arc), Importer::UnknownFileType);

    // A .latterc that is not a tar archive at all.
    const QString notar = configPath() + QStringLiteral("/garbage.latterc");
    QFile g(notar);
    QVERIFY(g.open(QIODevice::WriteOnly));
    g.write("this is not a tar archive");
    g.close();
    QCOMPARE(Importer::fileVersion(notar), Importer::UnknownFileType);
}

void ImporterLogicTest::nameOfConfigFile_data()
{
    QTest::addColumn<QString>("path");
    QTest::addColumn<QString>("expected");

    QTest::newRow("strips latterc") << QStringLiteral("/home/u/My Config.latterc") << QStringLiteral("My Config");
    QTest::newRow("bare latterc") << QStringLiteral("foo.latterc") << QStringLiteral("foo");
    QTest::newRow("non-latterc kept") << QStringLiteral("/p/lattedockrc") << QStringLiteral("lattedockrc");
    // The -1 lastIndexOf miss must NOT chop the trailing character (the Qt6
    // remove(-1,8) bug the chop()/endsWith() rewrite fixed).
    QTest::newRow("no extension kept") << QStringLiteral("/p/Plasma") << QStringLiteral("Plasma");
    QTest::newRow("single char kept") << QStringLiteral("/p/A") << QStringLiteral("A");
}

void ImporterLogicTest::nameOfConfigFile()
{
    QFETCH(QString, path);
    QFETCH(QString, expected);
    QCOMPARE(Importer::nameOfConfigFile(path), expected);
}

void ImporterLogicTest::layoutPaths()
{
    // layoutUserDir() == <configPath>/latte, layoutUserFilePath appends the name.
    QCOMPARE(Importer::layoutUserDir(), latteDir());
    QCOMPARE(Importer::layoutUserFilePath(QStringLiteral("My Layout")),
             latteDir() + QStringLiteral("/My Layout.layout.latte"));
}

void ImporterLogicTest::layoutExistsAndAvailable()
{
    writeLayoutFile(Importer::layoutUserFilePath(QStringLiteral("Alpha")), 2);
    writeLayoutFile(Importer::layoutUserFilePath(QStringLiteral("Beta")), 2);

    QVERIFY(Importer::layoutExists(QStringLiteral("Alpha")));
    QVERIFY(Importer::layoutExists(QStringLiteral("Beta")));
    QVERIFY(!Importer::layoutExists(QStringLiteral("Gamma")));

    const QStringList avail = Importer::availableLayouts();
    QVERIFY(avail.contains(QStringLiteral("Alpha")));
    QVERIFY(avail.contains(QStringLiteral("Beta")));
    QVERIFY(!avail.contains(QStringLiteral("Gamma")));
}

void ImporterLogicTest::uniqueLayoutNameDedups()
{
    // A name that doesn't exist is returned untouched.
    QCOMPARE(Importer::uniqueLayoutName(QStringLiteral("Fresh")), QStringLiteral("Fresh"));

    // Create "Taken", then the helper must produce "Taken - 2".
    writeLayoutFile(Importer::layoutUserFilePath(QStringLiteral("Taken")), 2);
    QCOMPARE(Importer::uniqueLayoutName(QStringLiteral("Taken")), QStringLiteral("Taken - 2"));

    // With "Taken" and "Taken - 2" present, the next free copy is "Taken - 3";
    // feeding the already-suffixed name must strip the old suffix, not stack it.
    writeLayoutFile(Importer::layoutUserFilePath(QStringLiteral("Taken - 2")), 2);
    QCOMPARE(Importer::uniqueLayoutName(QStringLiteral("Taken - 2")), QStringLiteral("Taken - 3"));
}

void ImporterLogicTest::systemPaths()
{
    const QString sysData = m_dataDir.path() + QStringLiteral("/plasma/shells/org.kde.latte.shell");
    QCOMPARE(Importer::systemShellDataPath(), sysData);
    QCOMPARE(Importer::layoutTemplateSystemFilePath(QStringLiteral("Default")),
             sysData + QStringLiteral("/contents/templates/Default.layout.latte"));
}

void ImporterLogicTest::standardPathsOrdering()
{
    const QStringList localFirst = Importer::standardPaths(true);
    const QStringList localLast = Importer::standardPaths(false);

    QVERIFY(localFirst.count() > 1);
    // Orientation, not just symmetry: a reversal assertion alone passes against a function
    // that never reverses anything. localfirst decides whether enableAutostart() finds the
    // system .desktop or a user-local override, so pin which end the user's dir lands on.
    QCOMPARE(localFirst.first(), m_sandbox.dataHome());
    QCOMPARE(localLast.last(), m_sandbox.dataHome());

    // localfirst=false is the exact reverse of localfirst=true.
    QStringList reversed = localFirst;
    std::reverse(reversed.begin(), reversed.end());
    QCOMPARE(localLast, reversed);

    // standardPathsFor appends the subPath to every entry, inserting a single
    // separator only when the subPath isn't already slash-prefixed.
    const QStringList withSub = Importer::standardPathsFor(QStringLiteral("latte"), true);
    QCOMPARE(withSub.count(), localFirst.count());
    for (int i = 0; i < withSub.count(); ++i) {
        QCOMPARE(withSub[i], localFirst[i] + QStringLiteral("/latte"));
    }

    const QStringList absSub = Importer::standardPathsFor(QStringLiteral("/abs"), true);
    for (int i = 0; i < absSub.count(); ++i) {
        QCOMPARE(absSub[i], localFirst[i] + QStringLiteral("/abs"));
    }
}

void ImporterLogicTest::multipleLayoutsStatusRoundTrip()
{
    // No linked file present yet => Uninitialized, and a set is a no-op.
    QCOMPARE(Importer::multipleLayoutsStatus(), Latte::MultipleLayouts::Uninitialized);
    Importer::setMultipleLayoutsStatus(Latte::MultipleLayouts::Running);
    QCOMPARE(Importer::multipleLayoutsStatus(), Latte::MultipleLayouts::Uninitialized);

    // Create the hidden linked file; now a status write round-trips through KConfig.
    const QString linked = Importer::layoutUserFilePath(
        QString::fromLatin1(Latte::Layout::MULTIPLELAYOUTSHIDDENNAME));
    writeLayoutFile(linked, 2);

    Importer::setMultipleLayoutsStatus(Latte::MultipleLayouts::Running);
    QCOMPARE(Importer::multipleLayoutsStatus(), Latte::MultipleLayouts::Running);

    Importer::setMultipleLayoutsStatus(Latte::MultipleLayouts::Paused);
    QCOMPARE(Importer::multipleLayoutsStatus(), Latte::MultipleLayouts::Paused);
}

void ImporterLogicTest::importLayoutHelperCopiesV2()
{
    // A version-2 layout file outside the latte dir is copied in under the given name.
    const QString src = writeLayoutFile(configPath() + QStringLiteral("/import-source.layout.latte"), 2);
    const QString name = Importer::importLayoutHelper(src, QStringLiteral("Imported"));
    QCOMPARE(name, QStringLiteral("Imported"));
    QVERIFY(Importer::layoutExists(QStringLiteral("Imported")));
    QCOMPARE(Importer::fileVersion(Importer::layoutUserFilePath(QStringLiteral("Imported"))), Importer::LayoutVersion2);
}

void ImporterLogicTest::importLayoutHelperRejectsNonV2()
{
    // A version-1 file is not a modern layout, so nothing is imported.
    const QString bad = writeLayoutFile(configPath() + QStringLiteral("/bad-source.layout.latte"), 1);
    QVERIFY(Importer::importLayoutHelper(bad, QStringLiteral("Bad")).isEmpty());
    QVERIFY(!Importer::layoutExists(QStringLiteral("Bad")));
}

void ImporterLogicTest::importLayoutHelperCopiesVersionless()
{
    const QString src = writeVersionlessLayoutFile(configPath() + QStringLiteral("/versionless-source.layout.latte"),
                                                   QStringLiteral("LayoutSettings"));
    QCOMPARE(Importer::importLayoutHelper(src, QStringLiteral("Versionless")), QStringLiteral("Versionless"));
    QVERIFY(Importer::layoutExists(QStringLiteral("Versionless")));

    // Pins the loader's side of the agreement: it reads the missing key as the current version.
    Latte::Layout::AbstractLayout loaded(nullptr, Importer::layoutUserFilePath(QStringLiteral("Versionless")), QStringLiteral("Versionless"));
    QCOMPARE(loaded.version(), 2);
}

void ImporterLogicTest::importLayoutHelperDedupsName()
{
    // Importing the same source twice yields a "- 2" copy; with no suggested name the
    // source file's base name is used.
    const QString src = writeLayoutFile(configPath() + QStringLiteral("/Dup.layout.latte"), 2);
    QCOMPARE(Importer::importLayoutHelper(src), QStringLiteral("Dup"));
    QCOMPARE(Importer::importLayoutHelper(src), QStringLiteral("Dup - 2"));
    QVERIFY(Importer::layoutExists(QStringLiteral("Dup")));
    QVERIFY(Importer::layoutExists(QStringLiteral("Dup - 2")));
}

void ImporterLogicTest::importLayoutHelperRejectsNameThatEscapesTheLayoutsDir()
{
    const QString src = writeLayoutFile(configPath() + QStringLiteral("/escape-source.layout.latte"), 2);
    QFile::remove(configPath() + QStringLiteral("/evil.layout.latte"));

    const QStringList bad{QStringLiteral("../evil"), QStringLiteral("a/b"), QStringLiteral(".hidden"), QStringLiteral("a;;b"), QStringLiteral("a*")};

    for (const QString &name : bad) {
        QVERIFY2(Importer::importLayoutHelper(src, name).isEmpty(), qPrintable(name));
    }

    QVERIFY(!QFile::exists(configPath() + QStringLiteral("/evil.layout.latte")));
    QVERIFY(!QFile::exists(Importer::layoutUserFilePath(QStringLiteral(".hidden"))));
    QVERIFY(!QFile::exists(Importer::layoutUserFilePath(QStringLiteral("a;;b"))));
    QVERIFY(!QFile::exists(Importer::layoutUserFilePath(QStringLiteral("a*"))));
}

void ImporterLogicTest::importLayoutHelperRejectsUnusableFileStem()
{
    // With no suggested name the stem of the source file is the layout name.
    const QString src = writeLayoutFile(configPath() + QStringLiteral("/.dotted.layout.latte"), 2);
    QVERIFY(Importer::importLayoutHelper(src).isEmpty());
    QVERIFY(!QFile::exists(Importer::layoutUserFilePath(QStringLiteral(".dotted"))));
    QVERIFY(!QFile::exists(Importer::layoutUserFilePath(QStringLiteral(".dotted - 2"))));
}

void ImporterLogicTest::copyLayoutFileReportsAFailedCopy()
{
    const QString src = writeLayoutFile(configPath() + QStringLiteral("/copysource.layout.latte"), 2);
    QVERIFY(QFile::setPermissions(src, QFileDevice::ReadOwner));
    const auto restore = qScopeGuard([&]() {
        QFile::setPermissions(src, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QFile::remove(src);
    });

    // QFile::copy does not create parent directories, so the destination cannot be written
    const QString bad = latteDir() + QStringLiteral("/nosuchdir/x.layout.latte");
    QVERIFY(!Importer::copyLayoutFile(src, bad));
    QVERIFY(!QFile::exists(bad));

    // a read-only source still yields a writable copy
    const QString good = latteDir() + QStringLiteral("/copied.layout.latte");
    QFile::remove(good);
    QVERIFY(Importer::copyLayoutFile(src, good));
    QVERIFY(QFile::exists(good));
    QVERIFY(QFileInfo(good).isWritable());
    QVERIFY(QFile::remove(good));
}

void ImporterLogicTest::importLayoutHelperReturnsNothingWhenTheLayoutsDirCannotBeCreated()
{
    const QString aside = configPath() + QStringLiteral("/latte-aside");
    QVERIFY(QDir().rename(latteDir(), aside));

    const auto restore = qScopeGuard([&]() {
        QFile::remove(latteDir());
        QDir().rename(aside, latteDir());
    });

    // a regular file named latte makes the mkdir fail
    QFile blocker(latteDir());
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    blocker.write("x");
    blocker.close();

    const QString validV2 = writeLayoutFile(configPath() + QStringLiteral("/blocked.layout.latte"), 2);
    QVERIFY(Importer::importLayoutHelper(validV2, QStringLiteral("Blocked")).isEmpty());

    Importer imp(nullptr);
    QSignalSpy added(&imp, &Importer::newLayoutAdded);
    QVERIFY(imp.importLayout(validV2, QStringLiteral("Blocked")).isEmpty());
    QCOMPARE(added.count(), 0);

    QFile::remove(validV2);
}

void ImporterLogicTest::importLayoutHelperReturnsNothingWhenTheCopyFails()
{
    // a dangling link where the layout would land: nothing is there as far as the name
    // lookup can tell, but writing through the link has no directory to write into
    const QString link = latteDir() + QStringLiteral("/Dangling.layout.latte");
    QVERIFY(QFile::link(configPath() + QStringLiteral("/no/such/dir/target"), link));
    const auto restore = qScopeGuard([&]() {
        QFile::remove(link);
    });
    QVERIFY(!Importer::layoutExists(QStringLiteral("Dangling")));

    const QString validV2 = writeLayoutFile(configPath() + QStringLiteral("/dangling.layout.latte"), 2);
    QVERIFY(Importer::importLayoutHelper(validV2, QStringLiteral("Dangling")).isEmpty());

    QFile::remove(validV2);
}

void ImporterLogicTest::importLayoutInstanceRejectsUnusableName()
{
    Importer imp(nullptr);
    const QString src = writeLayoutFile(configPath() + QStringLiteral("/InstanceEscapeSrc.layout.latte"), 2);
    QSignalSpy spy(&imp, &Importer::newLayoutAdded);

    QVERIFY(imp.importLayout(src, QStringLiteral("../evil2")).isEmpty());
    QCOMPARE(spy.count(), 0);
    QVERIFY(!QFile::exists(configPath() + QStringLiteral("/evil2.layout.latte")));
}

void ImporterLogicTest::existingLayoutFilePathStaysInsideTheLayoutsDir()
{
    const QString outside = configPath() + QStringLiteral("/outside.layout.latte");
    writeLayoutFile(outside, 2);
    writeLayoutFile(Importer::layoutUserFilePath(QStringLiteral("Inside")), 2);

    QCOMPARE(Importer::existingLayoutFilePath(QStringLiteral("Inside")), Importer::layoutUserFilePath(QStringLiteral("Inside")));
    QVERIFY(Importer::existingLayoutFilePath(QStringLiteral("Missing")).isEmpty());

    // the file exists, so this is the escape check and not the exists check
    QVERIFY(QFile::exists(outside));
    QVERIFY(Importer::existingLayoutFilePath(QStringLiteral("../outside")).isEmpty());
    QVERIFY(!Importer::layoutExists(QStringLiteral("../outside")));

    // names the creation rule refuses still resolve when the file is already on disk
    const QString hiddenName = QString::fromLatin1(Latte::Layout::MULTIPLELAYOUTSHIDDENNAME);
    const QString hidden = Importer::layoutUserFilePath(hiddenName);
    if (!QFile::exists(hidden)) {
        writeLayoutFile(hidden, 2);
    }

    writeLayoutFile(Importer::layoutUserFilePath(QStringLiteral("odd;")), 2);

    QCOMPARE(Importer::existingLayoutFilePath(hiddenName), hidden);
    QCOMPARE(Importer::existingLayoutFilePath(QStringLiteral("odd;")), Importer::layoutUserFilePath(QStringLiteral("odd;")));
    QVERIFY(Importer::layoutExists(QStringLiteral("odd;")));
}

void ImporterLogicTest::availableTemplatesScanAndDedup()
{
    const QString userTemplates = latteDir() + QStringLiteral("/templates");
    QVERIFY(QDir().mkpath(userTemplates));
    writeLayoutFile(userTemplates + QStringLiteral("/UserView.view.latte"), 2);
    writeLayoutFile(userTemplates + QStringLiteral("/UserLayout.layout.latte"), 2);

    const QString sysTemplates = m_dataDir.path() + QStringLiteral("/plasma/shells/org.kde.latte.shell/contents/templates");
    QVERIFY(QDir().mkpath(sysTemplates));
    writeLayoutFile(sysTemplates + QStringLiteral("/SysView.view.latte"), 2);
    // Same name in both trees must appear once (the system entry is deduped).
    writeLayoutFile(sysTemplates + QStringLiteral("/UserView.view.latte"), 2);

    const QStringList views = Importer::availableViewTemplates();
    QVERIFY(views.contains(QStringLiteral("UserView")));
    QVERIFY(views.contains(QStringLiteral("SysView")));
    QCOMPARE(views.count(QStringLiteral("UserView")), 1);

    QVERIFY(Importer::hasViewTemplate(QStringLiteral("UserView")));
    QVERIFY(!Importer::hasViewTemplate(QStringLiteral("NoSuchTemplate")));

    QVERIFY(Importer::availableLayoutTemplates().contains(QStringLiteral("UserLayout")));
}

void ImporterLogicTest::autostartEnableDisableRoundTrip()
{
    // enableAutostart copies the shipped .desktop from a data dir into the config
    // autostart dir and drops the deprecated file; disableAutostart removes it.
    const QString apps = m_dataDir.path() + QStringLiteral("/applications");
    QVERIFY(QDir().mkpath(apps));
    QFile meta(apps + QStringLiteral("/org.kde.latte-dock.desktop"));
    QVERIFY(meta.open(QIODevice::WriteOnly | QIODevice::Text));
    meta.write("[Desktop Entry]\nType=Application\nName=Latte\n");
    meta.close();

    // Seed the deprecated autostart file so its removal branch runs.
    QVERIFY(QDir().mkpath(configPath() + QStringLiteral("/autostart")));
    QFile old(configPath() + QStringLiteral("/autostart/latte-dock.desktop"));
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.write("x");
    old.close();

    QVERIFY(!Importer::isAutostartEnabled());
    QVERIFY(Importer::enableAutostart());
    QVERIFY(Importer::isAutostartEnabled());
    QVERIFY(!QFile::exists(configPath() + QStringLiteral("/autostart/latte-dock.desktop")));

    // A second enable with the file already present is a no-op.
    QVERIFY(Importer::enableAutostart());
    QVERIFY(Importer::isAutostartEnabled());

    Importer::disableAutostart();
    QVERIFY(!Importer::isAutostartEnabled());
}

void ImporterLogicTest::enableAutostartCopiesTheSystemDesktopFileOverTheUsers()
{
    // The autostart entry comes from the packaged launcher even when the user has a local
    // override of it, so the system data dirs are searched before the user's.
    const QString name = QStringLiteral("/applications/org.kde.latte-dock.desktop");
    QVERIFY(QDir().mkpath(m_dataDir.path() + QStringLiteral("/applications")));
    QVERIFY(QDir().mkpath(m_sandbox.dataHome() + QStringLiteral("/applications")));

    QFile system(m_dataDir.path() + name);
    QVERIFY(system.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate));
    system.write("[Desktop Entry]\nType=Application\nName=FromSystem\n");
    system.close();

    QFile user(m_sandbox.dataHome() + name);
    QVERIFY(user.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate));
    user.write("[Desktop Entry]\nType=Application\nName=FromUser\n");
    user.close();

    QVERIFY(!Importer::isAutostartEnabled());
    QVERIFY(Importer::enableAutostart());
    QVERIFY(Importer::isAutostartEnabled());

    QFile copied(configPath() + QStringLiteral("/autostart/org.kde.latte-dock.desktop"));
    QVERIFY(copied.open(QIODevice::ReadOnly | QIODevice::Text));
    const QByteArray content = copied.readAll();
    copied.close();
    QVERIFY2(content.contains("Name=FromSystem"), content.constData());
    QVERIFY2(!content.contains("Name=FromUser"), content.constData());

    Importer::disableAutostart();
    QVERIFY(!Importer::isAutostartEnabled());
    QVERIFY(QFile::remove(m_sandbox.dataHome() + name));
}

void ImporterLogicTest::enableAutostartReportsFailure()
{
    const QString desktopName = QStringLiteral("/applications/org.kde.latte-dock.desktop");
    const QString systemDesktop = m_dataDir.path() + desktopName;
    const QString userDesktop = m_sandbox.dataHome() + desktopName;
    const QString autostartPath = configPath() + QStringLiteral("/autostart");

    const auto restore = qScopeGuard([&]() {
        if (QFileInfo(systemDesktop).isDir()) {
            QDir(systemDesktop).removeRecursively();
        }
        QFile::remove(systemDesktop);
        QFile::remove(userDesktop);
        if (QFileInfo(autostartPath).isDir()) {
            QDir(autostartPath).removeRecursively();
        } else {
            QFile::remove(autostartPath);
        }
    });

    QFile::remove(systemDesktop);
    QFile::remove(userDesktop);
    if (QFileInfo(autostartPath).isDir()) {
        QVERIFY(QDir(autostartPath).removeRecursively());
    }

    // no packaged launcher anywhere on the data path: nothing to enable
    QVERIFY(!Importer::enableAutostart());
    QVERIFY(!Importer::isAutostartEnabled());
    QVERIFY(!QFileInfo::exists(autostartPath));

    // a launcher is there but the autostart directory cannot be created
    QVERIFY(QDir().mkpath(m_dataDir.path() + QStringLiteral("/applications")));
    QFile meta(systemDesktop);
    QVERIFY(meta.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate));
    meta.write("[Desktop Entry]\nType=Application\nName=Latte\n");
    meta.close();

    QFile blocker(autostartPath);
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    blocker.write("x");
    blocker.close();

    QVERIFY(!Importer::enableAutostart());
    QVERIFY(!Importer::isAutostartEnabled());
    QVERIFY(QFile::remove(autostartPath));

    // the autostart directory is fine but the launcher cannot be copied: a directory
    // where the file should be passes the existence check and then refuses to copy
    QVERIFY(QDir().mkpath(autostartPath));
    QVERIFY(QFile::remove(systemDesktop));
    QVERIFY(QDir().mkpath(systemDesktop));
    QVERIFY(!Importer::enableAutostart());
    QVERIFY(!Importer::isAutostartEnabled());
}

void ImporterLogicTest::checkRepairMovesLinkedContainments()
{
    writeLayoutFile(Importer::layoutUserFilePath(QStringLiteral("Work")), 2);

    const QString linkedPath = Importer::layoutUserFilePath(QString::fromLatin1(Latte::Layout::MULTIPLELAYOUTSHIDDENNAME));
    KSharedConfigPtr linkedPtr = KSharedConfig::openConfig(linkedPath);
    KConfigGroup linkedContainments(linkedPtr, QStringLiteral("Containments"));
    linkedContainments.group(QStringLiteral("101")).writeEntry(QStringLiteral("layoutId"), QStringLiteral("Work"));
    // A containment pointing at a non-existent layout is left unmoved and cleared as a ghost.
    linkedContainments.group(QStringLiteral("102")).writeEntry(QStringLiteral("layoutId"), QStringLiteral("GhostLayout"));
    linkedPtr->sync();

    const QStringList updated = Importer::checkRepairMultipleLayoutsLinkedFile();
    QVERIFY(updated.contains(QStringLiteral("Work")));
    QVERIFY(!updated.contains(QStringLiteral("GhostLayout")));

    // Containment 101 now lives in Work's file...
    KSharedConfigPtr workPtr = KSharedConfig::openConfig(Importer::layoutUserFilePath(QStringLiteral("Work")));
    QVERIFY(KConfigGroup(workPtr, QStringLiteral("Containments")).hasGroup(QStringLiteral("101")));

    // ...and the linked file's containments are emptied.
    KSharedConfigPtr linkedAfter = KSharedConfig::openConfig(linkedPath);
    QVERIFY(KConfigGroup(linkedAfter, QStringLiteral("Containments")).groupList().isEmpty());
}

void ImporterLogicTest::importLayoutInstanceEmitsSignal()
{
    // The instance importLayout wraps the static helper and announces the new path.
    // A null parent means no Manager, which importLayout never dereferences.
    Importer imp(nullptr);
    QVERIFY(!imp.storageTmpDir().isEmpty());

    const QString src = writeLayoutFile(configPath() + QStringLiteral("/InstanceSrc.layout.latte"), 2);
    QSignalSpy spy(&imp, &Importer::newLayoutAdded);

    const QString name = imp.importLayout(src, QStringLiteral("InstanceImported"));
    QCOMPARE(name, QStringLiteral("InstanceImported"));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().first().toString(), Importer::layoutUserFilePath(QStringLiteral("InstanceImported")));

    // A rejected import emits nothing.
    const QString bad = writeLayoutFile(configPath() + QStringLiteral("/InstanceBad.layout.latte"), 1);
    QVERIFY(imp.importLayout(bad, QStringLiteral("InstanceBad")).isEmpty());
    QCOMPARE(spy.count(), 1);
}

void ImporterLogicTest::storageTmpDirExists()
{
    Importer imp(nullptr);
    const QString tmp = imp.storageTmpDir();
    QVERIFY(!tmp.isEmpty());
    QVERIFY(QDir(tmp).exists());
}

void ImporterLogicTest::exportFullConfigurationArchivesTree()
{
    // Lay down a small config tree: the rc file, one user layout, and two custom
    // templates.
    const QString rc = configPath() + QStringLiteral("/lattedockrc");
    QFile rcFile(rc);
    QVERIFY(rcFile.open(QIODevice::WriteOnly));
    rcFile.write("[UniversalSettings]\nversion=2\n");
    rcFile.close();

    writeLayoutFile(latteDir() + QStringLiteral("/MyLayout.layout.latte"), 2);

    QVERIFY(QDir(latteDir()).mkpath(QStringLiteral("templates")));
    const QString templatesDir = latteDir() + QStringLiteral("/templates");
    writeLayoutFile(templatesDir + QStringLiteral("/Custom.layout.latte"), 2);
    QFile viewTemplate(templatesDir + QStringLiteral("/Custom.view.latte"));
    QVERIFY(viewTemplate.open(QIODevice::WriteOnly));
    viewTemplate.write("[ViewTemplateSettings]\nversion=2\n");
    viewTemplate.close();

    const QString archivePath = configPath() + QStringLiteral("/full-export.latterc");

    Importer imp(nullptr);
    QVERIFY(imp.exportFullConfiguration(archivePath));
    QVERIFY(QFile::exists(archivePath));

    // The archive holds the rc at the root and the layouts + templates under latte/.
    KTar archive(archivePath, QStringLiteral("application/x-tar"));
    QVERIFY(archive.open(QIODevice::ReadOnly));
    const KArchiveDirectory *root = archive.directory();
    QVERIFY(root->entries().contains(QStringLiteral("lattedockrc")));

    const auto *latte = dynamic_cast<const KArchiveDirectory *>(root->entry(QStringLiteral("latte")));
    QVERIFY(latte);
    QVERIFY(latte->entries().contains(QStringLiteral("MyLayout.layout.latte")));

    const auto *templates = dynamic_cast<const KArchiveDirectory *>(latte->entry(QStringLiteral("templates")));
    QVERIFY(templates);
    QVERIFY(templates->entries().contains(QStringLiteral("Custom.layout.latte")));
    QVERIFY(templates->entries().contains(QStringLiteral("Custom.view.latte")));
    archive.close();

    // Exporting again over the existing file exercises the remove-then-rewrite path.
    QVERIFY(imp.exportFullConfiguration(archivePath));
}

void ImporterLogicTest::importOldLayoutDefaultSession()
{
    const QString oldPath = configPath() + QStringLiteral("/default-appletsrc");
    writeOldAppletsrc(oldPath, /*DefaultSession*/ 0, /*systrayId*/ 2,
                      {QStringLiteral("a.desktop"), QStringLiteral("b.desktop")}, {});

    Importer imp(nullptr);
    QVERIFY(imp.importOldLayout(oldPath, QStringLiteral("ImportedDefault"), false, QString()));

    const QString newPath = latteDir() + QStringLiteral("/ImportedDefault.layout.latte");
    QVERIFY(QFile::exists(newPath));

    // The Latte containment and the systray it referenced were both carried over.
    KSharedConfigPtr newFile = KSharedConfig::openConfig(newPath);
    KConfigGroup newContainments = KConfigGroup(newFile, QStringLiteral("Containments"));
    QVERIFY(newContainments.hasGroup(QStringLiteral("1")));
    QVERIFY(newContainments.hasGroup(QStringLiteral("2")));

    // A default-session import is version 2, blue, with the default launchers.
    Latte::Layout::AbstractLayout imported(nullptr, newPath, QStringLiteral("ImportedDefault"));
    QCOMPARE(imported.version(), 2);
    QCOMPARE(imported.color(), QStringLiteral("blue"));
    QCOMPARE(imported.launchers(),
             QStringList({QStringLiteral("a.desktop"), QStringLiteral("b.desktop")}));
}

void ImporterLogicTest::importOldLayoutAlternativeSession()
{
    const QString oldPath = configPath() + QStringLiteral("/alt-appletsrc");
    writeOldAppletsrc(oldPath, /*AlternativeSession*/ 1, -1, {}, {QStringLiteral("x.desktop")});

    Importer imp(nullptr);
    QVERIFY(imp.importOldLayout(oldPath, QStringLiteral("ImportedAlt"), true, QString()));

    const QString newPath = latteDir() + QStringLiteral("/ImportedAlt.layout.latte");
    QVERIFY(QFile::exists(newPath));

    // An alternative-session import is purple, with the alternative launchers.
    Latte::Layout::AbstractLayout imported(nullptr, newPath, QStringLiteral("ImportedAlt"));
    QCOMPARE(imported.color(), QStringLiteral("purple"));
    QCOMPARE(imported.launchers(), QStringList({QStringLiteral("x.desktop")}));
}

void ImporterLogicTest::importOldLayoutRejectsWhenNoLatteContainment()
{
    const QString oldPath = configPath() + QStringLiteral("/nolatte-appletsrc");
    {
        KConfig config(oldPath);
        KConfigGroup containment = config.group(QStringLiteral("Containments")).group(QStringLiteral("1"));
        containment.writeEntry(QStringLiteral("plugin"), QStringLiteral("org.kde.desktopcontainment"));
        config.sync();
    }

    Importer imp(nullptr);
    QVERIFY(!imp.importOldLayout(oldPath, QStringLiteral("ShouldFail"), false, QString()));
    QVERIFY(!QFile::exists(latteDir() + QStringLiteral("/ShouldFail.layout.latte")));
}

// Wrap an old appletsrc into a .latterc archive next to a (content-irrelevant)
// lattedockrc, the pair importOldConfiguration() expects.
static QString buildOldLatterc(const QString &arcPath, const QString &appletsrcPath)
{
    QFile appletsFile(appletsrcPath);
    if (!appletsFile.open(QIODevice::ReadOnly)) {
        return QString();
    }
    const QByteArray appletsBytes = appletsFile.readAll();
    appletsFile.close();

    KTar archive(arcPath, QStringLiteral("application/x-tar"));
    if (!archive.open(QIODevice::WriteOnly)) {
        return QString();
    }
    archive.writeFile(QStringLiteral("lattedockrc"), QByteArray("[ScreenConnectors]\n"));
    archive.writeFile(QStringLiteral("lattedock-appletsrc"), appletsBytes);
    archive.close();
    return arcPath;
}

void ImporterLogicTest::importOldConfigurationExtractsAndImports()
{
    const QString srcApplets = configPath() + QStringLiteral("/config-appletsrc");
    writeOldAppletsrc(srcApplets, /*DefaultSession*/ 0, -1, {QStringLiteral("k.desktop")}, {});

    const QString arc = configPath() + QStringLiteral("/oldconfig.latterc");
    QVERIFY(!buildOldLatterc(arc, srcApplets).isEmpty());

    Importer imp(nullptr);
    QVERIFY(imp.importOldConfiguration(arc, QStringLiteral("ArchiveImport")));
    QVERIFY(QFile::exists(latteDir() + QStringLiteral("/ArchiveImport.layout.latte")));
}

void ImporterLogicTest::importOldConfigurationRejectsMissingAndWrongFormat()
{
    Importer imp(nullptr);

    // A .latterc that does not exist.
    QVERIFY(!imp.importOldConfiguration(configPath() + QStringLiteral("/ghost.latterc"),
                                        QStringLiteral("x")));

    // A tar that holds an unexpected member is rejected as the wrong format.
    const QString badArc = configPath() + QStringLiteral("/badformat.latterc");
    {
        KTar archive(badArc, QStringLiteral("application/x-tar"));
        QVERIFY(archive.open(QIODevice::WriteOnly));
        archive.writeFile(QStringLiteral("lattedockrc"), QByteArray("[X]\n"));
        archive.writeFile(QStringLiteral("junk.txt"), QByteArray("nope"));
        archive.close();
    }
    QVERIFY(!imp.importOldConfiguration(badArc, QStringLiteral("x")));
}

void ImporterLogicTest::importOldConfigurationDerivesNameFromArchive()
{
    const QString srcApplets = configPath() + QStringLiteral("/derive-appletsrc");
    writeOldAppletsrc(srcApplets, /*DefaultSession*/ 0, -1, {}, {});

    // An empty target name falls back to the archive's base name.
    const QString arc = configPath() + QStringLiteral("/DerivedName.latterc");
    QVERIFY(!buildOldLatterc(arc, srcApplets).isEmpty());

    Importer imp(nullptr);
    QVERIFY(imp.importOldConfiguration(arc, QString()));
    QVERIFY(QFile::exists(latteDir() + QStringLiteral("/DerivedName.layout.latte")));
}

static QStringList stagingLeftovers(const QString &configDir)
{
    return QDir(configDir).entryList({QStringLiteral("latte-import-*")}, QDir::AllEntries | QDir::NoDotAndDotDot);
}

void ImporterLogicTest::importHelperKeepsTheOldConfigurationWhenTheInstallFails()
{
    // a directory where the archive wants to put the lattedockrc file cannot be replaced
    // by it, so the whole install has to be refused with the old layouts still in place
    const QString marker = latteDir() + QStringLiteral("/marker.layout.latte");
    writeLayoutFile(marker, 2);

    const QString rcDir = configPath() + QStringLiteral("/lattedockrc");
    QFile::remove(rcDir);
    QVERIFY(QDir().mkpath(rcDir));
    const QString rcDirFile = rcDir + QStringLiteral("/keep");
    QFile keep(rcDirFile);
    QVERIFY(keep.open(QIODevice::WriteOnly));
    keep.write("kept");
    keep.close();

    const auto restore = qScopeGuard([&]() {
        QFile::remove(rcDirFile);
        QDir().rmdir(rcDir);
    });

    const QString arc = writeArchive(configPath() + QStringLiteral("/blocked.latterc"),
                                     /*rc*/ 2, /*applets*/ -1, /*latteDir*/ true);
    QVERIFY(!arc.isEmpty());
    QCOMPARE(Importer::fileVersion(arc), Importer::ConfigVersion2);

    QVERIFY(!Importer::importHelper(arc));

    QVERIFY(QFile::exists(marker));
    KConfig markerConfig(marker);
    QCOMPARE(markerConfig.group(QStringLiteral("LayoutSettings")).readEntry("version", 0), 2);
    QVERIFY(!QFile::exists(latteDir() + QStringLiteral("/dummy")));
    QVERIFY(QFileInfo(rcDir).isDir());
    QVERIFY(QFile::exists(rcDirFile));
    QVERIFY(stagingLeftovers(configPath()).isEmpty());
}

void ImporterLogicTest::importHelperInstallsVersionOneConfiguration()
{
    // a version 1 archive carries no latte/ directory: the old layouts are cleared and the
    // applets file is left for the old-configuration update to rebuild from
    QVERIFY(QFile::remove(latteDir() + QStringLiteral("/marker.layout.latte")));
    writeLayoutFile(latteDir() + QStringLiteral("/old.layout.latte"), 2);

    const QString arc = writeArchive(configPath() + QStringLiteral("/v1config.latterc"),
                                     /*rc*/ 1, /*applets*/ 1, /*latteDir*/ false);
    QVERIFY(!arc.isEmpty());
    QCOMPARE(Importer::fileVersion(arc), Importer::ConfigVersion1);

    QVERIFY(Importer::importHelper(arc));

    QVERIFY(QFile::exists(configPath() + QStringLiteral("/lattedock-appletsrc")));
    QVERIFY(!QFile::exists(latteDir() + QStringLiteral("/old.layout.latte")));
    QVERIFY(!QDir(latteDir()).exists());
    QVERIFY(stagingLeftovers(configPath()).isEmpty());
}

void ImporterLogicTest::importHelperExtractsConfigArchive()
{
    // A ConfigVersion2 .latterc archive replaces the latte/ dir and the rc files, so it
    // runs last.
    const QString arc = writeArchive(configPath() + QStringLiteral("/toimport.latterc"),
                                     /*rc*/ 2, /*applets*/ -1, /*latteDir*/ true);
    QVERIFY(!arc.isEmpty());

    // A plain layout file is not a config archive and is rejected.
    const QString layout = writeLayoutFile(configPath() + QStringLiteral("/plain.layout.latte"), 2);
    QVERIFY(!Importer::importHelper(layout));

    const QString marker = writeLayoutFile(latteDir() + QStringLiteral("/marker.layout.latte"), 2);
    QVERIFY(QFile::exists(marker));

    QVERIFY(Importer::importHelper(arc));
    QVERIFY(QFile::exists(latteDir() + QStringLiteral("/dummy")));
    QVERIFY(!QFile::exists(marker));

    KConfig rc(configPath() + QStringLiteral("/lattedockrc"));
    QCOMPARE(rc.group(QStringLiteral("UniversalSettings")).readEntry("version", 0), 2);
    QVERIFY(stagingLeftovers(configPath()).isEmpty());
}

QTEST_GUILESS_MAIN(ImporterLogicTest)

#include "importerlogictest.moc"
