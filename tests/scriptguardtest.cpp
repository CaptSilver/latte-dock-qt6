/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Guards for the shell entry points that used to hardcode a build tree. Each of these
// scripts resolved a path that was only correct for one particular checkout layout, and
// each failed in a way that looked like success:
//   * uninstall.sh          read build/install_manifest.txt and exited 0 when it was
//                           absent, so an uninstall silently removed nothing
//   * tests/e2e/run.sh      pinned $REPO/build with no override, exercising whatever
//                           binaries happened to be in that tree
//   * tests/sceneprobe/run.sh  fell back from the ASan probe to an uninstrumented one
//                           without saying so, then still printed a passing verdict
//   * tests/coverage/qml_coverage.sh  deleted the staged tree before the step that
//                           rebuilds it, so a failure there left nothing behind
// These live in shell, so there is no symbol to link against -- read the real scripts
// through REPO_ROOT and assert the shape of the fix, the way sourceguardtest does for
// one-token C++ fixes.
//
// The nested-kwin guards below are the same idea applied to a copy that had been made three
// times. The render, e2e and coverage harnesses each hand-rolled the same kwin_wayland
// incantation, and the copies had already drifted apart: all three resolved a Vulkan ICD
// manifest by glob order, which picks the 32-bit one and leaves a 64-bit process with no
// driver at all. That killed the render gate outright while the other two only got away with
// it because their process never asked for Vulkan.

#include "sourcereader.h"

#include <QDir>
#include <QFileInfo>
#include <QDirIterator>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QString>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <tuple>

using namespace LatteTest;

class ScriptGuardTest : public QObject
{
    Q_OBJECT

private:
    // Offset of the first line matching `needle`, or -1. Used to assert ordering
    // between two steps of a script.
    static int lineOffset(const QString &src, const QString &needle)
    {
        return src.indexOf(needle);
    }

    //! Repo-relative path of every *.sh under tests/, sorted. The "defined once" guards have to
    //! see the whole tree: a hand-listed set is exactly what a fourth copy would slip past.
    static QStringList testShellScripts()
    {
        const QDir repo(QStringLiteral(REPO_ROOT));
        QStringList rel;
        QDirIterator it(repoPath(QStringLiteral("tests")), QStringList() << QStringLiteral("*.sh"),
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            rel << repo.relativeFilePath(it.next());
        }
        rel.sort();
        return rel;
    }

    //! `src` with its whole-line comments removed. The guards below forbid a token from appearing
    //! outside its one home, and every one of those tokens is also the clearest word to use when
    //! explaining the rule -- matching prose would make the guards punish good comments.
    static QString codeOnly(const QString &src)
    {
        QStringList kept;
        const QStringList lines = src.split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            if (!line.trimmed().startsWith(QLatin1Char('#'))) {
                kept << line;
            }
        }
        return kept.join(QLatin1Char('\n'));
    }

    static QStringList shellScriptsContaining(const QString &needle)
    {
        QStringList hits;
        const QStringList scripts = testShellScripts();
        for (const QString &rel : scripts) {
            if (codeOnly(readRepoFile(rel)).contains(needle)) {
                hits << rel;
            }
        }
        return hits;
    }

    //! Asserts `needle` occurs in exactly `owner` and nowhere else under tests/.
    static void verifyOnlyOwnerHas(const QString &needle, const QString &owner)
    {
        const QStringList hits = shellScriptsContaining(needle);
        QVERIFY2(hits == QStringList{owner},
                 qPrintable(QStringLiteral("`%1` should live only in %2, found it in: %3")
                                .arg(needle, owner, hits.isEmpty() ? QStringLiteral("(nowhere)") : hits.join(QStringLiteral(", ")))));
    }

private Q_SLOTS:
    void uninstall_doesNotReadTheStaleBuildManifest();
    void uninstall_failsLoudlyWhenTheManifestIsMissing();
    void e2eRunner_honoursABuildDirOverride();
    void manualRunners_doNotDefaultToTheStaleBuildTree();
    void manualRunners_requireAStagedInstallInsteadOfMakingOne();
    void manualRunners_carryNoHardcodedStagePath();
    void qmlRunners_importQtModulesFromTheDirectoryTheBuildProbed();
    void testsThatBuildPlasmaObjects_runOnADeadSessionBus();
    void sceneprobeRunner_stagesFromTheSelectedBuildDir();
    void sceneprobeRunner_announcesAnUninstrumentedFallback();
    void qmlCoverage_honoursACoverageBuildOverride();
    void qmlCoverage_stagesBeforeDestroyingThePreviousStage();
    void qmlCoverage_reportsFilesMissingFromTheLiveOnlyList();
    void cxxCoverage_configuresAndBuildsOnce();
    void buildScripts_configureWithTheMandatoryQtPathsFlag();
    void nestedKwinLaunchers_pickAnArchMatchedVulkanIcd();
    void nestedKwinLaunchers_shareOneLauncher();
    void vulkanIcd_prefersTheArchMatchedManifest();
    void vulkanIcd_fallsBackToTheUnsuffixedManifest();
    void vulkanIcd_failsLoudlyWithNoManifest();
    void renderGateScenes_pinTheirFontSize();
    void dockCtl_refusesTheRealSessionBus();
    void loadGate_refusesToStartTheDockOutsideANestedSession();
    void loadGate_startsNoDockInTheCallersSession();
    void loadGate_judgesTheRun_data();
    void loadGate_judgesTheRun();
    void loadCompile_reportsItsSkippedFilesAsUnchecked();
    void sandboxHome_overridesInheritedXdgPaths();
    void nestedKwinCallers_doNotSeedAHomeOfTheirOwn();
    void nestedKwinLauncher_doesNotForceTheVulkanRhi();
    void nestedKwinLauncher_propagatesTheSessionExitCode_data();
    void nestedKwinLauncher_propagatesTheSessionExitCode();
    void nestedKwinLauncher_keepsARuntimeDirThatIsStillMounted_data();
    void nestedKwinLauncher_keepsARuntimeDirThatIsStillMounted();
    void nestedKwinLauncher_neverRemovesAcrossFilesystems();
    void nestedKwinLauncher_startsTheBusAndCompositorInTheSandbox_data();
    void nestedKwinLauncher_startsTheBusAndCompositorInTheSandbox();
    void nestedKwinLauncher_sandboxReachesTheRealCompositor();
    void dockCtl_isDefinedOnce();
    void dockCtl_doesNotSwallowMutatingCallErrors();
    void coveragePytests_runUnderCtestAndCannotSkip();
    void dockCtl_addAppletPrintsTheNewId_data();
    void dockCtl_addAppletPrintsTheNewId();
    void dockCtl_addAppletFailsWhenNoIdAppears();
    void dockCtl_addAppletFailsWhenTheListCannotBeRead();
    void dockCtl_firstContainment_data();
    void dockCtl_firstContainment();
    void dockCtl_addRemoveDriveNamesTheStepThatFailed_data();
    void dockCtl_addRemoveDriveNamesTheStepThatFailed();
    void liveHarnesses_addWidgetsThroughTheSharedHelper();
    void cxxCovExport_passesTheInstrumentedBinariesAndTheExtras();
    void cxxCovExport_failsWithNothingToExport_data();
    void cxxCovExport_failsWithNothingToExport();
    void cxxCovReport_passesTheRepoRoot();
    void cxxCoverageExport_isDefinedOnce();
    void stageQmlRel_reportsWhereTheStagePutTheModules_data();
    void stageQmlRel_reportsWhereTheStagePutTheModules();
    void stageQmlRel_failsLoudlyWithNoModule();
    void loadCompile_compilesTheModulesWhereverTheStagePutThem();
    void interactionRunner_importsTheStagesOwnQmlDir();
    void liveHarnesses_importTheStagesOwnQmlDir_data();
    void liveHarnesses_importTheStagesOwnQmlDir();
    void stagedQmlDir_isDerivedInOnePlace();
    void renderGateDgpu_takesTheDeviceFromTheCaller();
    void renderGateDgpu_refusesWithoutADevice();
};

void ScriptGuardTest::uninstall_doesNotReadTheStaleBuildManifest()
{
    const QString src = readRepoFile(QStringLiteral("uninstall.sh"));
    QVERIFY2(!src.isEmpty(), "uninstall.sh unreadable");

    // The manifest belongs to whichever tree ran the install; hardcoding build/ meant an
    // in-source build wrote install_manifest.txt at the repo root and the script removed
    // an older list from a stale out-of-source tree.
    QVERIFY2(!src.contains(QStringLiteral("build/install_manifest.txt")),
             "uninstall.sh still hardcodes the build/ manifest");
    QVERIFY2(src.contains(QStringLiteral("MANIFEST")),
             "uninstall.sh should resolve the manifest through an overridable variable");
}

void ScriptGuardTest::uninstall_failsLoudlyWhenTheManifestIsMissing()
{
    // Point the script at a manifest that cannot exist, so the removal branch is never
    // reached and nothing is passed to rm. A missing manifest must be an error: exiting 0
    // told the caller the uninstall had succeeded.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("MANIFEST"), tmp.filePath(QStringLiteral("absent_manifest.txt")));

    QProcess p;
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(tmp.path());
    p.start(QStringLiteral("bash"), {repoPath(QStringLiteral("uninstall.sh"))});
    QVERIFY2(p.waitForFinished(30000), "uninstall.sh did not terminate");

    QCOMPARE(p.exitStatus(), QProcess::NormalExit);
    QVERIFY2(p.exitCode() != 0, "uninstall.sh exited 0 with no manifest -- a silent no-op");
}

void ScriptGuardTest::e2eRunner_honoursABuildDirOverride()
{
    const QString src = readRepoFile(QStringLiteral("tests/e2e/run.sh"));
    QVERIFY2(!src.isEmpty(), "tests/e2e/run.sh unreadable");

    QVERIFY2(!src.contains(QStringLiteral("BUILD=\"$REPO/build\"")),
             "tests/e2e/run.sh still pins $REPO/build with no override");
    QVERIFY2(src.contains(QStringLiteral("BUILD=\"${BUILD:-")),
             "tests/e2e/run.sh should take BUILD from the environment");
}

void ScriptGuardTest::sceneprobeRunner_stagesFromTheSelectedBuildDir()
{
    const QString src = readRepoFile(QStringLiteral("tests/sceneprobe/run.sh"));
    QVERIFY2(!src.isEmpty(), "tests/sceneprobe/run.sh unreadable");

    // Staging from a different tree than the probe came from is how the gate ended up
    // rendering QML from a tree nobody had built in two months.
    QVERIFY2(!src.contains(QStringLiteral("STAGE_BUILD=\"$REPO/build\"")),
             "tests/sceneprobe/run.sh still stages from a hardcoded $REPO/build");
    QVERIFY2(src.contains(QStringLiteral("STAGE_BUILD=\"${STAGE_BUILD:-")),
             "tests/sceneprobe/run.sh should take STAGE_BUILD from the environment");
}

void ScriptGuardTest::sceneprobeRunner_announcesAnUninstrumentedFallback()
{
    const QString src = readRepoFile(QStringLiteral("tests/sceneprobe/run.sh"));
    QVERIFY2(!src.isEmpty(), "tests/sceneprobe/run.sh unreadable");

    // The fallback is legitimate -- build-asan is optional -- but it has to be visible,
    // because ASAN_OPTIONS stays exported and the run still reports PASS.
    const int fallback = lineOffset(src, QStringLiteral("latte-sceneprobe\" ]"));
    QVERIFY2(fallback != -1, "could not find the probe-presence check");
    const QString tail = src.mid(fallback, 400);
    QVERIFY2(tail.contains(QStringLiteral("ASan")) || tail.contains(QStringLiteral("asan")),
             "the fallback to an uninstrumented probe is silent");
}

void ScriptGuardTest::qmlCoverage_honoursACoverageBuildOverride()
{
    const QString src = readRepoFile(QStringLiteral("tests/coverage/qml_coverage.sh"));
    QVERIFY2(!src.isEmpty(), "tests/coverage/qml_coverage.sh unreadable");

    // Every other path in this script is overridable; this one was not, which tied the
    // QML stage to a clang tree that only cxx_coverage.sh knows how to build.
    QVERIFY2(src.contains(QStringLiteral("COV_BUILD=\"${COV_BUILD:-")),
             "qml_coverage.sh should take the staging build dir from the environment");
}

void ScriptGuardTest::qmlCoverage_stagesBeforeDestroyingThePreviousStage()
{
    const QString src = readRepoFile(QStringLiteral("tests/coverage/qml_coverage.sh"));
    QVERIFY2(!src.isEmpty(), "tests/coverage/qml_coverage.sh unreadable");

    const int destroy = lineOffset(src, QStringLiteral("rm -rf \"$STAGE\""));
    const int build = lineOffset(src, QStringLiteral("DESTDIR=\"$STAGE_NEW\""));
    QVERIFY2(build != -1, "qml_coverage.sh should install into a scratch stage first");
    QVERIFY2(destroy == -1 || build < destroy,
             "qml_coverage.sh destroys the stage before the step that rebuilds it");
}

void ScriptGuardTest::qmlCoverage_reportsFilesMissingFromTheLiveOnlyList()
{
    const QString src = codeOnly(readRepoFile(QStringLiteral("tests/coverage/qml_coverage.sh")));
    QVERIFY2(!src.isEmpty(), "tests/coverage/qml_coverage.sh unreadable");

    // The report only cross-checks zero-hit files against live-only.md when it is handed the
    // list; the argument has to sit on the report.py invocation, not on some other command.
    const int report = lineOffset(src, QStringLiteral("tools/qmlcov/report.py"));
    QVERIFY2(report != -1, "qml_coverage.sh should call tools/qmlcov/report.py");
    int end = src.indexOf(QStringLiteral("\n\n"), report);
    if (end == -1) {
        end = src.size();
    }
    const int arg = lineOffset(src.mid(report, end - report), QStringLiteral("--live-only \"$REPO/tests/coverage/live-only.md\""));
    QVERIFY2(arg != -1, "the report call should pass --live-only so untriaged zero-hit files are listed");
}

void ScriptGuardTest::cxxCoverage_configuresAndBuildsOnce()
{
    const QString src = readRepoFile(QStringLiteral("tests/coverage/cxx_coverage.sh"));
    QVERIFY2(!src.isEmpty(), "tests/coverage/cxx_coverage.sh unreadable");
    const QString code = codeOnly(src);

    // The tests link the app through the lattedock-objs object library, so the build
    // orders the app objects by itself. Building the app first and configuring again was
    // only ever needed while the tests collected *.o files by globbing at configure time.
    QCOMPARE(code.count(QStringLiteral("cmake -B ")), 1);
    QCOMPARE(code.count(QStringLiteral("cmake --build ")), 1);
    QVERIFY2(!code.contains(QStringLiteral("--target latte-dock")),
             "cxx_coverage.sh builds the app separately before the tests");
    static const QRegularExpression bareConfigure(QStringLiteral("^[ \\t]*configure[ \\t]*$"),
                                                  QRegularExpression::MultilineOption);
    QVERIFY2(!bareConfigure.match(code).hasMatch(),
             "cxx_coverage.sh re-runs its configure step");
}

void ScriptGuardTest::manualRunners_doNotDefaultToTheStaleBuildTree()
{
    // None of these three defines BUILD any more, so this assertion has nothing left to catch.
    // It stays as the door a hardcoded build tree used to come back through;
    // manualRunners_requireAStagedInstallInsteadOfMakingOne below is what covers them now.
    for (const QString &rel : {QStringLiteral("tests/manual/qml_load_compile.sh"),
                               QStringLiteral("tests/manual/qml_interaction_test.sh"),
                               QStringLiteral("tests/manual/qml_pkg_test.sh")}) {
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(rel + QStringLiteral(" unreadable")));
        QVERIFY2(!src.contains(QStringLiteral("${BUILD:-$REPO/build}")),
                 qPrintable(rel + QStringLiteral(" still defaults to the stale $REPO/build")));
    }
}

void ScriptGuardTest::manualRunners_requireAStagedInstallInsteadOfMakingOne()
{
    // All three gates need a staged install to resolve org.kde.latte.* from. Two of them used to
    // build their own into a fixed path shared by every checkout on the machine, so a second tree
    // -- or a second run -- read a stage it had not built. ctest already publishes one stage per
    // build dir as the shellpackage fixture; the runners consume that and refuse to run without it.
    //
    // Observe what the scripts do, not what they say. A `cmake` shim early on PATH touches a
    // marker file, so a runner that still stages itself is caught even when it goes on to fail for
    // an unrelated reason. The missing-stage message is the assertion with teeth: qml_load_compile.sh
    // already exits 2 on an empty stage with "no staged QML found", so a non-zero exit proves nothing
    // on its own.
    //
    // manualRunners_doNotDefaultToTheStaleBuildTree above is vacuous for all three now -- none of
    // them defines BUILD any more. This is the guard that holds the line.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString shim = tmp.filePath(QStringLiteral("cmake"));
    {
        QFile f(shim);
        QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Text), "could not write the cmake shim");
        f.write(QByteArrayLiteral("#!/bin/bash\ntouch \"$MARKER\"\nexit 0\n"));
        f.close();
        QVERIFY2(f.setPermissions(f.permissions() | QFileDevice::ExeOwner), "could not make the cmake shim executable");
    }

    int n = 0;
    for (const QString &rel : {QStringLiteral("tests/manual/qml_load_compile.sh"),
                               QStringLiteral("tests/manual/qml_interaction_test.sh"),
                               QStringLiteral("tests/manual/qml_pkg_test.sh")}) {
        ++n;
        // One stage per script: a runner that still stages deletes the directory it was handed,
        // which would leave the next script looking at a missing stage rather than an empty one.
        const QString stage = tmp.filePath(QStringLiteral("emptystage-%1").arg(n));
        QVERIFY(QDir().mkpath(stage));
        const QString marker = tmp.filePath(QStringLiteral("staged-%1.marker").arg(n));

        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("PATH"), tmp.path() + QLatin1Char(':') + env.value(QStringLiteral("PATH")));
        env.insert(QStringLiteral("MARKER"), marker);
        // STAGE has to reach the child. A runner that still falls back to a fixed path would
        // otherwise wipe and reinstall whatever this machine has staged there.
        env.insert(QStringLiteral("STAGE"), stage);
        // Keeps a runner that gets past the stage check from launching the real QML suite.
        env.insert(QStringLiteral("QMLTESTRUNNER"), QStringLiteral("/bin/true"));

        QProcess p;
        p.setProcessEnvironment(env);
        p.setWorkingDirectory(tmp.path());
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QStringLiteral("bash"), {repoPath(rel)});
        QVERIFY2(p.waitForFinished(60000), qPrintable(rel + QStringLiteral(" did not terminate")));
        const QString out = QString::fromUtf8(p.readAll()).trimmed();

        QVERIFY2(!QFile::exists(marker),
                 qPrintable(rel + QStringLiteral(" installed a stage of its own instead of consuming the shellpackage fixture")));
        QVERIFY2(p.exitCode() != 0,
                 qPrintable(rel + QStringLiteral(" exited 0 against an empty stage")));
        QVERIFY2(out.contains(QStringLiteral("no staged install at")),
                 qPrintable(rel + QStringLiteral(" did not name the missing stage, it said: ") + out));

        // The PATH shim only intercepts a literal `cmake`, so match the flag rather than the
        // command: staging reintroduced as ${CMAKE_COMMAND} or cmake3 walks straight past a
        // needle spelled "cmake --install". Per-file, not tree-wide: qml_coverage.sh and
        // sceneprobe/run.sh install their own stages by design.
        QVERIFY2(!codeOnly(readRepoFile(rel)).contains(QStringLiteral("--install")),
                 qPrintable(rel + QStringLiteral(" still carries an install step")));
    }
}

void ScriptGuardTest::manualRunners_carryNoHardcodedStagePath()
{
    // A default stage path is worse than none: drop the ctest ENVIRONMENT that passes STAGE and
    // the gates go green against whatever tree happens to sit at the fixed path, instead of going
    // red. Requiring STAGE is what makes the CMake half self-enforcing, so pin the property and
    // not one spelling of it -- any ${STAGE:-...} restores the failure mode, whatever path it names.
    QStringList defaulted;
    QStringList unguarded;

    for (const QString &rel : {QStringLiteral("tests/manual/qml_load_compile.sh"),
                               QStringLiteral("tests/manual/qml_interaction_test.sh"),
                               QStringLiteral("tests/manual/qml_pkg_test.sh")}) {
        const QString src = codeOnly(readRepoFile(rel));

        if (src.contains(QStringLiteral("${STAGE:-"))) {
            defaulted << rel;
        }

        if (!src.contains(QStringLiteral("${STAGE:?"))) {
            unguarded << rel;
        }
    }

    QVERIFY2(defaulted.isEmpty(),
             qPrintable(QStringLiteral("these still fall back to a default stage path: %1").arg(defaulted.join(QStringLiteral(", ")))));
    QVERIFY2(unguarded.isEmpty(),
             qPrintable(QStringLiteral("these do not require STAGE to be set: %1").arg(unguarded.join(QStringLiteral(", ")))));

    // The old fixed path, kept as its own needle: a bare STAGE=/tmp/lattestage assignment carries
    // no default syntax for the checks above to see.
    const QStringList hits = shellScriptsContaining(QStringLiteral("/tmp/lattestage"));
    QVERIFY2(hits.isEmpty(),
             qPrintable(QStringLiteral("these still name the old fixed stage path: %1").arg(hits.join(QStringLiteral(", ")))));
}

void ScriptGuardTest::qmlRunners_importQtModulesFromTheDirectoryTheBuildProbed()
{
    // tests/CMakeLists.txt decides from QT_INSTALL_QML whether libplasma's plasmoid modules are
    // on disk. A script that imports a different, hardcoded directory can then disagree with
    // that decision: the probe says the module is there and the runner cannot find it. The
    // scripts take the directory from LATTE_QT_QML_DIR, which CMake sets from the probed value.
    const QStringList scripts = {QStringLiteral("tests/manual/qml_load_compile.sh"),
                                 QStringLiteral("tests/manual/qml_interaction_test.sh"),
                                 QStringLiteral("tests/manual/qml_pkg_test.sh"),
                                 QStringLiteral("tests/coverage/qml_coverage.sh")};
    for (const QString &rel : scripts) {
        const QString src = codeOnly(readRepoFile(rel));
        QVERIFY2(!src.isEmpty(), qPrintable(rel + QStringLiteral(" unreadable")));
        QVERIFY2(!src.contains(QStringLiteral("-import /usr/lib64/qt6/qml")),
                 qPrintable(rel + QStringLiteral(" imports a hardcoded Qt QML directory instead of $LATTE_QT_QML_DIR")));
        QVERIFY2(src.contains(QStringLiteral("-import \"$LATTE_QT_QML_DIR\"")),
                 qPrintable(rel + QStringLiteral(" does not import $LATTE_QT_QML_DIR")));
    }

    const QString cmake = readRepoFile(QStringLiteral("tests/CMakeLists.txt"));
    QVERIFY2(!cmake.isEmpty(), "tests/CMakeLists.txt unreadable");
    QVERIFY2(cmake.contains(QStringLiteral("\"LATTE_QT_QML_DIR=${LATTE_QT_QML_DIR}\"")),
             "the QML gate environment must hand the scripts the directory the probe looked in");
    for (const char *test : {"qmlloadcompile", "qmlpkg", "qmlinteraction"}) {
        const int at = cmake.indexOf(QStringLiteral("set_tests_properties(%1 PROPERTIES").arg(QLatin1String(test)));
        QVERIFY2(at != -1, test);
        QVERIFY2(cmake.mid(at, 120).contains(QStringLiteral("ENVIRONMENT \"${LATTE_QML_GATE_ENV}\"")),
                 qPrintable(QStringLiteral("%1 must run with LATTE_QML_GATE_ENV").arg(QLatin1String(test))));
    }

    // The QML gates build a Plasma::Containment in the runner's setup, whose KActivities::Info
    // would start kactivitymanagerd on the developer's session bus.
    const int gateEnv = cmake.indexOf(QStringLiteral("set(LATTE_QML_GATE_ENV "));
    QVERIFY2(gateEnv != -1, "tests/CMakeLists.txt no longer sets LATTE_QML_GATE_ENV");
    const int gateEnvEnd = cmake.indexOf(QLatin1Char(')'), gateEnv);
    QVERIFY2(cmake.mid(gateEnv, gateEnvEnd - gateEnv).contains(QStringLiteral("${LATTE_NO_SESSION_BUS}")),
             "the QML gate environment must carry the dead session bus");
}

void ScriptGuardTest::testsThatBuildPlasmaObjects_runOnADeadSessionBus()
{
    // A Plasma::Containment or Applet creates a KActivities::Info, which starts kactivitymanagerd
    // on whatever session bus the process can reach. The variable has to be defined before the
    // first test is added: CMake expands an unset variable to nothing without a word, and the
    // test then runs on the live bus. The list also holds tests whose subject talks to KWin or
    // Unity over the bus directly, which a live bus would let it drive for real.
    const QString cmake = readRepoFile(QStringLiteral("tests/CMakeLists.txt"));
    QVERIFY2(!cmake.isEmpty(), "tests/CMakeLists.txt unreadable");

    const int definition = cmake.indexOf(QStringLiteral("set(LATTE_NO_SESSION_BUS "));
    QVERIFY2(definition != -1, "tests/CMakeLists.txt no longer defines LATTE_NO_SESSION_BUS");
    const int firstTest = cmake.indexOf(QStringLiteral("ecm_add_test("));
    QVERIFY2(firstTest != -1, "tests/CMakeLists.txt adds no tests");
    QVERIFY2(definition < firstTest, "LATTE_NO_SESSION_BUS must be defined before the first test is added");
    QCOMPARE(cmake.count(QStringLiteral("DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent")), 1);

    for (const char *test : {"alternativescreateapplettest", "viewmodelstest", "appletremovaltest",
                             "plasmascreenidtest", "universalsettingstest", "smartlauncheritemtest",
                             "tasksbackendtest", "genericlayoutaddviewtest"}) {
        const int at = cmake.indexOf(QStringLiteral("set_tests_properties(%1 PROPERTIES").arg(QLatin1String(test)));
        QVERIFY2(at != -1, test);
        const int end = cmake.indexOf(QLatin1Char(')'), at);
        QVERIFY2(cmake.mid(at, end - at).contains(QStringLiteral("${LATTE_NO_SESSION_BUS}")),
                 qPrintable(QStringLiteral("%1 must run with the dead session bus").arg(QLatin1String(test))));
    }
}

void ScriptGuardTest::buildScripts_configureWithTheMandatoryQtPathsFlag()
{
    // README calls -DKDE_INSTALL_USE_QT_SYS_PATHS=ON mandatory, and it is: without it the QML
    // packages land where Plasma does not look and the dock comes up with no widgets. A build
    // script that omits it produces an install that looks successful and does not work, which
    // is why install.sh was worse than having no script at all.
    static const QRegularExpression configureLine(QStringLiteral("^[ \\t]*(?:sudo[ \\t]+)?cmake\\b.*-DCMAKE_.*$"),
                                                  QRegularExpression::MultilineOption);

    const QStringList scripts = QDir(QStringLiteral(REPO_ROOT)).entryList(QStringList() << QStringLiteral("*.sh"), QDir::Files);
    QVERIFY2(!scripts.isEmpty(), "no top-level shell scripts found, REPO_ROOT is wrong");

    for (const QString &rel : scripts) {
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(rel + QStringLiteral(" unreadable")));

        QRegularExpressionMatchIterator it = configureLine.globalMatch(src);
        while (it.hasNext()) {
            const QString line = it.next().captured().trimmed();
            QVERIFY2(line.contains(QStringLiteral("KDE_INSTALL_USE_QT_SYS_PATHS")),
                     qPrintable(QStringLiteral("%1 configures without KDE_INSTALL_USE_QT_SYS_PATHS: %2").arg(rel, line)));
        }
    }
}

void ScriptGuardTest::nestedKwinLaunchers_pickAnArchMatchedVulkanIcd()
{
    // `ls lvp_icd.*.json | head -1` sorts i686 ahead of x86_64 and Mesa ships both, so the glob
    // handed a 64-bit process the 32-bit manifest. That is not a missing-file error the script
    // could catch: the loader finds the manifest, finds no usable driver behind it, and
    // vkCreateInstance returns ERROR_INCOMPATIBLE_DRIVER -- "QVulkanInstance::create failed
    // (err -9)", with the whole render gate down and nothing pointing at the ICD.
    const QStringList globbers = shellScriptsContaining(QStringLiteral("_icd.*.json"));
    QVERIFY2(globbers.isEmpty(),
             qPrintable(QStringLiteral("these resolve a Vulkan ICD by glob order: %1").arg(globbers.join(QStringLiteral(", ")))));

    const QString helper = readRepoFile(QStringLiteral("tests/lib/nested_kwin.sh"));
    QVERIFY2(!helper.isEmpty(), "tests/lib/nested_kwin.sh unreadable");
    QVERIFY2(helper.contains(QStringLiteral("uname -m")),
             "the shared launcher should match the ICD manifest to the machine architecture");
}

//! Runs vulkan_icd against a seeded directory through the VULKAN_ICD_DIR seam and returns
//! {exitCode, stdout, stderr}. Sourcing is safe: nested_kwin.sh only defines functions.
static std::tuple<int, QString, QString> runVulkanIcd(const QString &dir, const QString &driver)
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("VULKAN_ICD_DIR"), dir);

    QProcess p;
    p.setProcessEnvironment(env);
    p.start(QStringLiteral("bash"),
            {QStringLiteral("-c"),
             QStringLiteral(". %1; vulkan_icd %2").arg(repoPath(QStringLiteral("tests/lib/nested_kwin.sh")), driver)});
    if (!p.waitForFinished(30000)) {
        return {-1, QString(), QStringLiteral("vulkan_icd did not terminate")};
    }
    return {p.exitCode(),
            QString::fromUtf8(p.readAllStandardOutput()).trimmed(),
            QString::fromUtf8(p.readAllStandardError()).trimmed()};
}

static QString writeExecutable(const QString &dir, const QString &name, const QString &body)
{
    const QString path = QDir(dir).filePath(name);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return QString();
    }
    f.write(body.toUtf8());
    f.close();
    f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
    return path;
}

struct LauncherRun
{
    int exitCode = -1;
    QString out;
    QString err;
    QString runtimeDir; //!< what the launcher set XDG_RUNTIME_DIR to, as the fake bus saw it
    QString env;        //!< HOME and the four XDG_*_HOME values, as the fake bus saw them
};

//! Runs launch_nested_kwin with `dbus-run-session` and the fusermount helpers replaced by fakes
//! on PATH, so no compositor and no FUSE mount is involved. The fake bus records what the
//! launcher handed it and then runs the session in kwin's place. The mount table the launcher
//! reads is `<tmp>/mountinfo`, so a session can describe a standing mount by writing one line.
//! HOME and the XDG dirs of the caller are set to `decoy`: the launcher has to replace them.
static LauncherRun runLauncherWithFakes(const QString &tmp, const QString &decoy, const QStringList &launcherArgs,
                                        const QString &sessionBody, const QString &fusermountBody)
{
    LauncherRun run;
    const QString bin = tmp + QStringLiteral("/bin");
    const QString outDir = tmp + QStringLiteral("/out");
    if (!QDir().mkpath(bin) || !QDir().mkpath(outDir)) {
        run.err = QStringLiteral("could not create the fake tool directories");
        return run;
    }

    const QString fakeBus = QStringLiteral(
        "#!/bin/bash\n"
        "printf '%s\\n' \"$XDG_RUNTIME_DIR\" > \"$FAKE_OUT/runtime_dir\"\n"
        "printf 'HOME=%s\\nXDG_CONFIG_HOME=%s\\nXDG_DATA_HOME=%s\\nXDG_CACHE_HOME=%s\\nXDG_STATE_HOME=%s\\n' "
        "\"$HOME\" \"$XDG_CONFIG_HOME\" \"$XDG_DATA_HOME\" \"$XDG_CACHE_HOME\" \"$XDG_STATE_HOME\" > \"$FAKE_OUT/env\"\n"
        "exec \"${@: -1}\"\n");
    const QString fusermount = QStringLiteral("#!/bin/bash\n%1\n").arg(fusermountBody);
    const QString session = writeExecutable(tmp, QStringLiteral("session.sh"), QStringLiteral("#!/bin/bash\n%1\n").arg(sessionBody));
    if (writeExecutable(bin, QStringLiteral("dbus-run-session"), fakeBus).isEmpty() || writeExecutable(bin, QStringLiteral("fusermount3"), fusermount).isEmpty() || writeExecutable(bin, QStringLiteral("fusermount"), fusermount).isEmpty() || session.isEmpty()) {
        run.err = QStringLiteral("could not write the fake tools");
        return run;
    }
    QFile mountinfo(tmp + QStringLiteral("/mountinfo"));
    if (!mountinfo.open(QIODevice::WriteOnly)) {
        run.err = QStringLiteral("could not write the empty mount table");
        return run;
    }
    mountinfo.close();

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PATH"), bin + QLatin1Char(':') + env.value(QStringLiteral("PATH")));
    env.insert(QStringLiteral("NESTED_KWIN_MOUNTINFO"), tmp + QStringLiteral("/mountinfo"));
    env.insert(QStringLiteral("FAKE_OUT"), outDir);
    env.insert(QStringLiteral("HOME"), decoy);
    for (const QString &var : {QStringLiteral("XDG_CONFIG_HOME"), QStringLiteral("XDG_DATA_HOME"),
                               QStringLiteral("XDG_CACHE_HOME"), QStringLiteral("XDG_STATE_HOME")}) {
        env.insert(var, decoy);
    }

    QProcess p;
    p.setProcessEnvironment(env);
    p.start(QStringLiteral("bash"),
            {QStringLiteral("-c"),
             QStringLiteral(". %1; launch_nested_kwin %2 -- %3")
                 .arg(repoPath(QStringLiteral("tests/lib/nested_kwin.sh")), launcherArgs.join(QLatin1Char(' ')), session)});
    if (!p.waitForFinished(60000)) {
        run.err = QStringLiteral("launch_nested_kwin did not terminate");
        return run;
    }
    run.exitCode = p.exitCode();
    run.out = QString::fromUtf8(p.readAllStandardOutput());
    run.err = QString::fromUtf8(p.readAllStandardError());

    const auto slurp = [&outDir](const QString &name) {
        QFile f(outDir + QLatin1Char('/') + name);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };
    run.runtimeDir = slurp(QStringLiteral("runtime_dir")).trimmed();
    run.env = slurp(QStringLiteral("env"));
    return run;
}

static void seedIcd(const QString &dir, const QString &name)
{
    QFile f(QStringLiteral("%1/%2").arg(dir, name));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write("{}\n");
}

void ScriptGuardTest::sandboxHome_overridesInheritedXdgPaths()
{
    // Exporting HOME is not enough to sandbox a harness. Qt resolves its config through
    // QStandardPaths, which prefers XDG_CONFIG_HOME over $HOME/.config -- and the distrobox
    // exports XDG_CONFIG_HOME=/home/<user>/.config. A harness that seeds only HOME therefore
    // reads and writes the developer's REAL config while believing it is isolated. That is how
    // a test widget ended up in a live Latte layout and crashed the dock.
    //
    // The decoy below is that inherited value: the helper has to override it, not defer to it.
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QTemporaryDir decoy;
    QVERIFY(decoy.isValid());

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString &var : {QStringLiteral("XDG_CONFIG_HOME"), QStringLiteral("XDG_DATA_HOME"),
                               QStringLiteral("XDG_CACHE_HOME"), QStringLiteral("XDG_STATE_HOME")}) {
        env.insert(var, decoy.path());
    }

    QProcess p;
    p.setProcessEnvironment(env);
    p.start(QStringLiteral("bash"),
            {QStringLiteral("-c"),
             QStringLiteral(". %1; seed_sandbox_home %2 || exit 3; "
                            "printf 'HOME=%s\\nXDG_CONFIG_HOME=%s\\nXDG_DATA_HOME=%s\\nXDG_CACHE_HOME=%s\\nXDG_STATE_HOME=%s\\n' "
                            "\"$HOME\" \"$XDG_CONFIG_HOME\" \"$XDG_DATA_HOME\" \"$XDG_CACHE_HOME\" \"$XDG_STATE_HOME\"")
                 .arg(repoPath(QStringLiteral("tests/lib/nested_kwin.sh")), sandbox.path())});
    QVERIFY2(p.waitForFinished(30000), "seed_sandbox_home did not terminate");
    const QString out = QString::fromUtf8(p.readAllStandardOutput());
    QCOMPARE(p.exitCode(), 0);

    const QStringList lines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QVERIFY2(lines.size() == 5, qPrintable(QStringLiteral("expected five paths, got: %1").arg(out)));

    for (const QString &line : lines) {
        const QString value = line.section(QLatin1Char('='), 1);
        QVERIFY2(value.startsWith(sandbox.path()),
                 qPrintable(QStringLiteral("%1 must live under the sandbox %2, not the inherited %3")
                                .arg(line, sandbox.path(), decoy.path())));
    }
}

void ScriptGuardTest::nestedKwinCallers_doNotSeedAHomeOfTheirOwn()
{
    // The launcher sandboxes HOME and the XDG dirs before it starts the bus. A caller that
    // seeds again from inside its session script only reaches its own children -- the bus and
    // the compositor were already running with the real profile -- and a bare HOME export is
    // what left the XDG variables pointing at the real config in the first place.
    verifyOnlyOwnerHas(QStringLiteral("seed_sandbox_home"), QStringLiteral("tests/lib/nested_kwin.sh"));
    verifyOnlyOwnerHas(QStringLiteral("export HOME="), QStringLiteral("tests/lib/nested_kwin.sh"));
}

struct GateRun
{
    int exitCode = -1;
    QString out;
    bool dockRan = false;
    bool launcherRan = false;
};

//! Runs tests/manual/qml_load_gate.sh with a fake `latte-dock` first on PATH. The fake is chosen
//! by FAKE_DOCK_MODE and records that it started. A fake `dbus-run-session` that only records
//! itself and exits 7 stands in for the compositor, so the plain invocation never starts one.
//! The caller's display and bus are removed so a test bug that lets a real dock through still has
//! nothing to reach.
static GateRun runLoadGate(const QString &tmp, const QStringList &args, bool nested, const QString &mode)
{
    GateRun run;
    const QString bin = tmp + QStringLiteral("/bin");
    if (!QDir().mkpath(bin)) {
        run.out = QStringLiteral("could not create the fake tool directory");
        return run;
    }

    const QString dock = writeExecutable(bin, QStringLiteral("latte-dock"), QStringLiteral("#!/bin/bash\n"
                                                                                           "touch \"$FAKE_DOCK_RAN\"\n"
                                                                                           "log=\"\"\n"
                                                                                           "while [ $# -gt 0 ]; do [ \"$1\" = --log-file ] && log=\"$2\"; shift; done\n"
                                                                                           "case \"$FAKE_DOCK_MODE\" in\n"
                                                                                           "    crash)    echo 'LATTE-DBG started' > \"$log\"; exit 139;;\n"
                                                                                           "    exits)    echo 'LATTE-DBG started' > \"$log\"; exit 0;;\n"
                                                                                           "    missing)  exit 127;;\n"
                                                                                           "    nolog)    exec sleep 30;;\n"
                                                                                           "    emptylog) : > \"$log\"; exec sleep 30;;\n"
                                                                                           "    qmlerror) echo 'LATTE-DBG file:///x/main.qml:3 Foo is not a type' > \"$log\"; exec sleep 30;;\n"
                                                                                           "    healthy)  echo 'LATTE-DBG started' > \"$log\"; exec sleep 30;;\n"
                                                                                           "esac\n"));
    const QString launcher = writeExecutable(bin, QStringLiteral("dbus-run-session"), QStringLiteral("#!/bin/bash\ntouch \"$FAKE_LAUNCHER_RAN\"\nexit 7\n"));
    if (dock.isEmpty() || launcher.isEmpty() || !QFileInfo(dock).isExecutable() || !QFileInfo(launcher).isExecutable()) {
        run.out = QStringLiteral("could not write the fake tools");
        return run;
    }
    seedIcd(tmp, QStringLiteral("lvp_icd.json"));

    const QString dockMarker = tmp + QStringLiteral("/dock-ran");
    const QString launcherMarker = tmp + QStringLiteral("/launcher-ran");
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PATH"), bin + QLatin1Char(':') + env.value(QStringLiteral("PATH")));
    env.insert(QStringLiteral("FAKE_DOCK_RAN"), dockMarker);
    env.insert(QStringLiteral("FAKE_LAUNCHER_RAN"), launcherMarker);
    env.insert(QStringLiteral("FAKE_DOCK_MODE"), mode);
    env.insert(QStringLiteral("LATTE_GATE_SECONDS"), QStringLiteral("1"));
    env.insert(QStringLiteral("VULKAN_ICD_DIR"), tmp);
    env.insert(QStringLiteral("TMPDIR"), tmp);
    env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"), QStringLiteral("unix:path=/nonexistent"));
    env.remove(QStringLiteral("DISPLAY"));
    env.remove(QStringLiteral("WAYLAND_DISPLAY"));
    if (nested) {
        env.insert(QStringLiteral("LATTE_NESTED_SESSION"), QStringLiteral("1"));
    } else {
        env.remove(QStringLiteral("LATTE_NESTED_SESSION"));
    }

    QProcess p;
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(tmp);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(QStringLiteral("bash"), QStringList{repoPath(QStringLiteral("tests/manual/qml_load_gate.sh"))} + args);
    if (!p.waitForFinished(60000)) {
        p.kill();
        p.waitForFinished();
        run.out = QStringLiteral("qml_load_gate.sh did not terminate");
        return run;
    }
    run.exitCode = p.exitCode();
    run.out = QString::fromUtf8(p.readAll());
    run.dockRan = QFileInfo::exists(dockMarker);
    run.launcherRan = QFileInfo::exists(launcherMarker);
    return run;
}

void ScriptGuardTest::loadGate_refusesToStartTheDockOutsideANestedSession()
{
    // The half of the gate that starts the dock must not run on the caller's own desktop: a dock
    // there is the developer's dock, and its lock file is the live one.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const GateRun run = runLoadGate(tmp.path(), {QStringLiteral("--in-session"), tmp.path() + QStringLiteral("/gate.log")},
                                    false, QStringLiteral("exits"));

    QVERIFY2(run.exitCode != 0, qPrintable(run.out));
    QVERIFY2(run.out.contains(QStringLiteral("LATTE_NESTED_SESSION")), qPrintable(run.out));
    QVERIFY2(!run.dockRan, "latte-dock was started outside a nested session");
}

void ScriptGuardTest::loadGate_startsNoDockInTheCallersSession()
{
    // What a maintainer types. The dock may only start inside the session the launcher makes, so
    // with the launcher faked out nothing may start, and the launcher's status is the answer.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const GateRun run = runLoadGate(tmp.path(), {tmp.path() + QStringLiteral("/gate.log")}, false, QStringLiteral("exits"));

    QVERIFY2(!run.dockRan, qPrintable(QStringLiteral("latte-dock started in the caller's session: %1").arg(run.out)));
    QVERIFY2(run.launcherRan, qPrintable(QStringLiteral("the gate never went through launch_nested_kwin: %1").arg(run.out)));
    QVERIFY2(run.exitCode == 7, qPrintable(QStringLiteral("exit code %1: %2").arg(run.exitCode).arg(run.out)));
}

void ScriptGuardTest::loadGate_judgesTheRun_data()
{
    QTest::addColumn<QString>("mode");
    QTest::addColumn<bool>("expectPass");

    QTest::newRow("the dock crashes") << QStringLiteral("crash") << false;
    QTest::newRow("the dock exits cleanly at once") << QStringLiteral("exits") << false;
    QTest::newRow("the dock binary is missing") << QStringLiteral("missing") << false;
    QTest::newRow("the dock never writes a log") << QStringLiteral("nolog") << false;
    QTest::newRow("the dock writes an empty log") << QStringLiteral("emptylog") << false;
    QTest::newRow("the log names a QML load error") << QStringLiteral("qmlerror") << false;
    QTest::newRow("the dock runs clean until stopped") << QStringLiteral("healthy") << true;
}

void ScriptGuardTest::loadGate_judgesTheRun()
{
    // A dock that dies, never logs, or logs a load error must not pass; only one that survives
    // the whole run with a log free of the signatures may.
    QFETCH(QString, mode);
    QFETCH(bool, expectPass);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const GateRun run = runLoadGate(tmp.path(), {QStringLiteral("--in-session"), tmp.path() + QStringLiteral("/gate.log")},
                                    true, mode);

    if (expectPass) {
        QVERIFY2(run.exitCode == 0, qPrintable(run.out));
        QVERIFY2(run.out.contains(QStringLiteral("QML LOAD GATE: PASS")), qPrintable(run.out));
    } else {
        QVERIFY2(run.exitCode != 0, qPrintable(run.out));
        QVERIFY2(run.out.contains(QStringLiteral("QML LOAD GATE: FAIL")), qPrintable(run.out));
        QVERIFY2(!run.out.contains(QStringLiteral("QML LOAD GATE: PASS")), qPrintable(run.out));
    }
}

void ScriptGuardTest::loadCompile_reportsItsSkippedFilesAsUnchecked()
{
    // The files qml_load_compile.sh cannot judge are not all seen by the hand-run gate, so the
    // run-time message must not claim they are covered.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString shell = tmp.path() + QStringLiteral("/usr/share/plasma/shells/org.kde.latte.shell");
    QVERIFY(QDir().mkpath(shell));
    QVERIFY(!writeExecutable(shell, QStringLiteral("Skipped.qml"), QStringLiteral("import org.kde.latte.private.app 0.1 as LatteApp\n")).isEmpty());
    QVERIFY(!writeExecutable(shell, QStringLiteral("Kept.qml"), QStringLiteral("import QtQuick\n")).isEmpty());
    // The script asks the stage where the Latte modules went, so the stage needs a module dir.
    QVERIFY(QDir().mkpath(tmp.path() + QStringLiteral("/usr/lib64/qt6/qml/org/kde/latte")));

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("STAGE"), tmp.path());
    env.insert(QStringLiteral("QMLTESTRUNNER"), QStringLiteral("/bin/true"));
    env.insert(QStringLiteral("TMPDIR"), tmp.path());

    QProcess p;
    p.setProcessEnvironment(env);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(QStringLiteral("bash"), {repoPath(QStringLiteral("tests/manual/qml_load_compile.sh"))});
    QVERIFY2(p.waitForFinished(60000), "qml_load_compile.sh did not terminate");
    const QString out = QString::fromUtf8(p.readAll());

    QVERIFY2(p.exitCode() == 0, qPrintable(out));
    QVERIFY2(out.contains(QStringLiteral("skipped 1 ")), qPrintable(out));
    QVERIFY2(out.contains(QStringLiteral("not compile-checked")), qPrintable(out));
    QVERIFY2(!out.contains(QStringLiteral("covered by")), qPrintable(out));

    QVERIFY2(!readFile(repoPath(QStringLiteral("tests/manual/qml_load_compile.sh"))).contains(QStringLiteral("covered by qml_load_gate.sh")),
             "the header still says the skipped files are covered by the gate");
}

void ScriptGuardTest::dockCtl_refusesTheRealSessionBus()
{
    // dctl() drives whatever dock owns org.kde.lattedock on the bus `busctl --user` resolves
    // to. Inside the nested session that is the harness's own dock; outside it, it is the
    // developer's LIVE dock -- and wait_for_dock() cannot tell the difference, because its
    // poll succeeds instantly against the real bus where a dock is always present. A harness
    // that sources this outside the compositor therefore reports success and then drives the
    // user's desktop: saving their layout, opening their settings window. Refuse instead.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("LATTE_NESTED_SESSION"));

    QProcess p;
    p.setProcessEnvironment(env);
    p.start(QStringLiteral("bash"),
            {QStringLiteral("-c"),
             QStringLiteral(". %1; dctl Ping").arg(repoPath(QStringLiteral("tests/lib/dockctl.sh")))});
    QVERIFY2(p.waitForFinished(30000), "dctl did not terminate");

    const QString err = QString::fromUtf8(p.readAllStandardError());
    QVERIFY2(p.exitCode() != 0,
             "dctl ran against the caller's own session bus -- outside the nested compositor that is the live dock");
    QVERIFY2(err.contains(QStringLiteral("LATTE_NESTED_SESSION")),
             qPrintable(QStringLiteral("expected a refusal naming the marker, got: %1").arg(err)));
}

void ScriptGuardTest::renderGateScenes_pinTheirFontSize()
{
    // A render-gate scene is compared pixel-exact on lavapipe (tolerance {0, 0.0}), so any Text
    // that does not set font.pixelSize bakes the HOST's default font size into the reference.
    // That is not a property of the code under test, and it drifts: badgeeffect.qml was blessed
    // when the default resolved to 12px, the rebuilt box resolves it to 13px, and the scene
    // failed with 211 differing pixels while five sibling text scenes -- every one of which pins
    // its size -- kept matching exactly.
    const QString dir = repoPath(QStringLiteral("tests/sceneprobe/scenes"));
    QDirIterator it(dir, QStringList() << QStringLiteral("*.qml"), QDir::Files);

    QStringList offenders;
    int scanned = 0;

    while (it.hasNext()) {
        const QString path = it.next();
        const QString src = readFile(path);
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 unreadable").arg(path)));
        ++scanned;

        if (!src.contains(QRegularExpression(QStringLiteral("\\bText\\s*\\{")))) {
            continue;
        }
        if (!src.contains(QStringLiteral("font.pixelSize"))) {
            offenders << QFileInfo(path).fileName();
        }
    }

    QVERIFY2(scanned > 0, "no render-gate scenes found");
    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("these scenes render Text without pinning font.pixelSize, so their reference encodes the host's default font: %1")
                            .arg(offenders.join(QStringLiteral(", ")))));
}

void ScriptGuardTest::vulkanIcd_prefersTheArchMatchedManifest()
{
    // The defect this replaced: `ls lvp_icd.*.json | head -1` sorts i686 ahead of x86_64, and Mesa
    // ships both, so a 64-bit process got the 32-bit manifest. The loader then finds no usable
    // driver behind it and vkCreateInstance returns ERROR_INCOMPATIBLE_DRIVER, with nothing in the
    // failure pointing at the ICD. Seed both and require the machine's own architecture to win.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString arch = QSysInfo::currentCpuArchitecture() == QStringLiteral("x86_64")
        ? QStringLiteral("x86_64") : QSysInfo::currentCpuArchitecture();
    seedIcd(tmp.path(), QStringLiteral("lvp_icd.i686.json"));
    seedIcd(tmp.path(), QStringLiteral("lvp_icd.%1.json").arg(arch));
    seedIcd(tmp.path(), QStringLiteral("lvp_icd.json"));

    const auto [code, out, err] = runVulkanIcd(tmp.path(), QStringLiteral("lvp"));
    QCOMPARE(code, 0);
    QCOMPARE(out, QStringLiteral("%1/lvp_icd.%2.json").arg(tmp.path(), arch));
}

void ScriptGuardTest::vulkanIcd_fallsBackToTheUnsuffixedManifest()
{
    // Distros that ship one manifest per driver have no architecture suffix at all.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    seedIcd(tmp.path(), QStringLiteral("lvp_icd.json"));

    const auto [code, out, err] = runVulkanIcd(tmp.path(), QStringLiteral("lvp"));
    QCOMPARE(code, 0);
    QCOMPARE(out, QStringLiteral("%1/lvp_icd.json").arg(tmp.path()));
}

void ScriptGuardTest::vulkanIcd_failsLoudlyWithNoManifest()
{
    // Returning 0 with an empty path would hand the caller an empty VK_ICD_FILENAMES and the
    // render gate would fail somewhere further down with no idea why.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const auto [code, out, err] = runVulkanIcd(tmp.path(), QStringLiteral("lvp"));
    QVERIFY2(code != 0, "vulkan_icd exited 0 with no manifest to report");
    QVERIFY2(out.isEmpty(), "vulkan_icd printed a path it did not find");
    QVERIFY2(err.contains(QStringLiteral("lvp")), qPrintable(QStringLiteral("expected a message naming the driver, got: %1").arg(err)));
}

void ScriptGuardTest::nestedKwinLaunchers_shareOneLauncher()
{
    // Three harnesses had three copies of the launch line and they had already drifted --
    // different sizes, timeouts, and outer env. Pin the count at one so a fourth cannot be
    // added quietly.
    verifyOnlyOwnerHas(QStringLiteral("kwin_wayland"), QStringLiteral("tests/lib/nested_kwin.sh"));
}

void ScriptGuardTest::nestedKwinLauncher_doesNotForceTheVulkanRhi()
{
    const QString src = readRepoFile(QStringLiteral("tests/lib/nested_kwin.sh"));
    QVERIFY2(!src.isEmpty(), "tests/lib/nested_kwin.sh unreadable");

    // The render probe picks its own RHI backend. If the shared launcher forced Vulkan too, the
    // e2e and coverage harnesses -- which run the real latte-dock on the default OpenGL RHI --
    // would be dragged onto Vulkan the moment they started sharing this code.
    QVERIFY2(!src.contains(QStringLiteral("QSG_RHI_BACKEND")),
             "the shared launcher must not choose an RHI backend for its callers");
}

void ScriptGuardTest::nestedKwinLauncher_propagatesTheSessionExitCode_data()
{
    QTest::addColumn<int>("sessionExitCode");

    QTest::newRow("success") << 0;
    QTest::newRow("failure") << 7;
}

void ScriptGuardTest::nestedKwinLauncher_propagatesTheSessionExitCode()
{
    // The launcher this replaced echoed $? into a tempfile and re-exited with it, on the premise
    // -- stated in its header comment -- that kwin's own exit code says nothing about the
    // session's. That is not how --exit-with-session behaves, and nobody had ever checked. Assert
    // the contract directly, so the next person to touch the launcher finds out from a test.
    if (QStandardPaths::findExecutable(QStringLiteral("kwin_wayland")).isEmpty()
        || QStandardPaths::findExecutable(QStringLiteral("dbus-run-session")).isEmpty()) {
        QSKIP("needs kwin_wayland and dbus-run-session");
    }

    QFETCH(int, sessionExitCode);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString session = writeExecutable(tmp.path(), QStringLiteral("session.sh"),
                                            QStringLiteral("#!/bin/bash\nexit %1\n").arg(sessionExitCode));
    QVERIFY2(!session.isEmpty(), "could not write the session script");

    const QString driver = writeExecutable(tmp.path(), QStringLiteral("driver.sh"),
                                           QStringLiteral("#!/bin/bash\nset -u\n. %1\nlaunch_nested_kwin --width 64 --height 64 --timeout 60 -- %2\n")
                                               .arg(repoPath(QStringLiteral("tests/lib/nested_kwin.sh")), session));
    QVERIFY2(!driver.isEmpty(), "could not write the driver script");

    QProcess p;
    p.setWorkingDirectory(tmp.path());
    p.start(QStringLiteral("bash"), {driver});
    QVERIFY2(p.waitForFinished(120000), "the nested kwin session did not terminate");

    QCOMPARE(p.exitStatus(), QProcess::NormalExit);
    QCOMPARE(p.exitCode(), sessionExitCode);
}

void ScriptGuardTest::nestedKwinLauncher_keepsARuntimeDirThatIsStillMounted_data()
{
    QTest::addColumn<QString>("sessionBody");
    QTest::addColumn<QString>("fusermountBody");
    QTest::addColumn<bool>("kept");

    // A live document-portal mount is described by one mountinfo line; nothing is really mounted.
    const QString mounted = QStringLiteral(
        "mkdir -p \"$XDG_RUNTIME_DIR/doc\"; : > \"$XDG_RUNTIME_DIR/doc/canary\"\n"
        "printf '99 1 0:99 / %s rw,nosuid,nodev - fuse.portal portal rw\\n' \"$XDG_RUNTIME_DIR/doc\" > \"$NESTED_KWIN_MOUNTINFO\"\n");

    QTest::newRow("unmount fails") << mounted + QStringLiteral("exit 7") << QStringLiteral("exit 1") << true;
    QTest::newRow("unmount succeeds") << mounted + QStringLiteral("exit 7") << QStringLiteral(": > \"$NESTED_KWIN_MOUNTINFO\"; exit 0") << false;
    QTest::newRow("nothing mounted") << QStringLiteral("exit 7") << QStringLiteral("exit 1") << false;
    QTest::newRow("mount table unreadable") << mounted + QStringLiteral("rm -f \"$NESTED_KWIN_MOUNTINFO\"\nexit 7") << QStringLiteral("exit 1") << true;
}

void ScriptGuardTest::nestedKwinLauncher_keepsARuntimeDirThatIsStillMounted()
{
    // rm -rf on a directory with a live FUSE mount in it descends into the mount and tries to
    // unlink whatever the mount exports -- for the document portal, the user's own files. The
    // launcher ignored whether its unmount worked and removed the directory regardless.
    QFETCH(QString, sessionBody);
    QFETCH(QString, fusermountBody);
    QFETCH(bool, kept);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QTemporaryDir decoy;
    QVERIFY(decoy.isValid());

    const LauncherRun run = runLauncherWithFakes(tmp.path(), decoy.path(), {QStringLiteral("--home"), tmp.filePath(QStringLiteral("home"))}, sessionBody, fusermountBody);
    QVERIFY2(!run.runtimeDir.isEmpty(), qPrintable(QStringLiteral("the fake bus never ran: %1").arg(run.err)));

    // A failing QVERIFY returns from the slot, so remove what the launcher kept with a guard
    // rather than a trailing statement. Only ever touch what the launcher itself would have made.
    const auto cleanup = qScopeGuard([&run] {
        if (run.runtimeDir.startsWith(QLatin1String("/tmp/nested-kwin-xdg."))) {
            QDir(run.runtimeDir).removeRecursively();
        }
    });

    QCOMPARE(run.exitCode, 7);
    if (kept) {
        QVERIFY2(QFileInfo::exists(run.runtimeDir + QStringLiteral("/doc/canary")),
                 qPrintable(QStringLiteral("%1 was removed while a mount was standing in it").arg(run.runtimeDir)));
        QVERIFY2(run.err.contains(run.runtimeDir) && run.err.contains(QStringLiteral("still mounted")),
                 qPrintable(QStringLiteral("expected a warning naming the kept directory, got: %1").arg(run.err)));
    } else {
        QVERIFY2(!QFileInfo::exists(run.runtimeDir), qPrintable(QStringLiteral("%1 was left behind").arg(run.runtimeDir)));
    }
}

void ScriptGuardTest::nestedKwinLauncher_neverRemovesAcrossFilesystems()
{
    // Source-text guard, because the property only shows with a foreign mount inside the
    // directory and a unit test cannot make one unprivileged. The behavioural test above covers
    // the mount-table check; this covers the second line of defence if that check ever misses.
    const QString src = codeOnly(readRepoFile(QStringLiteral("tests/lib/nested_kwin.sh")));
    QVERIFY2(!src.isEmpty(), "tests/lib/nested_kwin.sh unreadable");

    int removals = 0;
    for (const QString &line : src.split(QLatin1Char('\n'))) {
        if (line.contains(QStringLiteral("rm -rf"))) {
            ++removals;
            QVERIFY2(line.contains(QStringLiteral("--one-file-system")),
                     qPrintable(QStringLiteral("recursive removal without --one-file-system: %1").arg(line.trimmed())));
        }
    }
    QVERIFY2(removals > 0, "no rm -rf found; the guard no longer looks at the removal it exists for");
}

void ScriptGuardTest::nestedKwinLauncher_startsTheBusAndCompositorInTheSandbox_data()
{
    QTest::addColumn<bool>("callerSuppliesHome");

    QTest::newRow("caller's home") << true;
    QTest::newRow("no home given") << false;
}

void ScriptGuardTest::nestedKwinLauncher_startsTheBusAndCompositorInTheSandbox()
{
    // Services the private bus activates inherit the daemon's environment, and the compositor
    // inherits the launcher's. Seeding from inside the session script is therefore too late for
    // everything except the session itself, so look at what the launcher hands to the bus.
    QFETCH(bool, callerSuppliesHome);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QTemporaryDir decoy;
    QVERIFY(decoy.isValid());

    const QString callerHome = tmp.filePath(QStringLiteral("home"));
    const QStringList args = callerSuppliesHome ? QStringList{QStringLiteral("--home"), callerHome} : QStringList();

    const LauncherRun run = runLauncherWithFakes(tmp.path(), decoy.path(), args, QStringLiteral("exit 0"), QStringLiteral("exit 1"));
    QVERIFY2(!run.env.isEmpty(), qPrintable(QStringLiteral("the fake bus never ran: %1").arg(run.err)));
    QCOMPARE(run.exitCode, 0);

    const QString prefix = callerSuppliesHome ? callerHome : QStringLiteral("/tmp/nested-kwin-home.");
    const QStringList lines = run.env.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 5);
    QString home;
    for (const QString &line : lines) {
        const QString value = line.section(QLatin1Char('='), 1);
        if (line.startsWith(QLatin1String("HOME="))) {
            home = value;
        }
        QVERIFY2(value.startsWith(prefix) && !value.startsWith(decoy.path()),
                 qPrintable(QStringLiteral("%1 must live under %2, not the inherited %3").arg(line, prefix, decoy.path())));
    }

    if (callerSuppliesHome) {
        QVERIFY2(QFileInfo(callerHome).isDir(), "the launcher removed a home directory it did not make");
    } else {
        // Reaching here with the throwaway home still on disk would leak one per run.
        const auto cleanup = qScopeGuard([&home] {
            if (home.startsWith(QLatin1String("/tmp/nested-kwin-home."))) {
                QDir(home).removeRecursively();
            }
        });
        QVERIFY2(!QFileInfo::exists(home), qPrintable(QStringLiteral("%1 was left behind").arg(home)));
    }
}

void ScriptGuardTest::nestedKwinLauncher_sandboxReachesTheRealCompositor()
{
    // The fake bus above proves what the launcher passes on; this proves a real dbus-run-session,
    // its dbus-daemon and the session kwin starts end up with it. kwin_wayland itself cannot be
    // read back: it carries file capabilities, so /proc/<pid>/environ is root-only. Its parent
    // (dbus-run-session) and that parent's dbus-daemon child are readable, and the session
    // script's own $HOME shows kwin passed its environment on.
    if (QStandardPaths::findExecutable(QStringLiteral("kwin_wayland")).isEmpty() || QStandardPaths::findExecutable(QStringLiteral("dbus-run-session")).isEmpty() || QStandardPaths::findExecutable(QStringLiteral("pgrep")).isEmpty()) {
        QSKIP("needs kwin_wayland, dbus-run-session and pgrep");
    }

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QTemporaryDir decoy;
    QVERIFY(decoy.isValid());

    const QString home = tmp.filePath(QStringLiteral("home"));
    const QString busFile = tmp.filePath(QStringLiteral("bus"));
    const QString homeFile = tmp.filePath(QStringLiteral("session_home"));

    const QString session = writeExecutable(
        tmp.path(), QStringLiteral("session.sh"),
        QStringLiteral("#!/bin/bash\n"
                       "bus=$(awk '/^PPid:/{print $2}' /proc/$PPID/status)\n"
                       "for p in $bus $(pgrep -P $bus -x dbus-daemon); do\n"
                       "  comm=$(cat /proc/$p/comm)\n"
                       "  tr '\\0' '\\n' < /proc/$p/environ | grep -E '^(HOME|XDG_(CONFIG|DATA|CACHE|STATE)_HOME)=' | sed \"s|^|$comm:|\"\n"
                       "done > '%1'\n"
                       "printf '%s\\n' \"$HOME\" > '%2'\n")
            .arg(busFile, homeFile));
    QVERIFY2(!session.isEmpty(), "could not write the session script");

    const QString driver = writeExecutable(
        tmp.path(), QStringLiteral("driver.sh"),
        QStringLiteral("#!/bin/bash\nset -u\n. %1\nlaunch_nested_kwin --home %2 --width 64 --height 64 --timeout 60 -- %3\n")
            .arg(repoPath(QStringLiteral("tests/lib/nested_kwin.sh")), home, session));
    QVERIFY2(!driver.isEmpty(), "could not write the driver script");

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("HOME"), decoy.path());
    for (const QString &var : {QStringLiteral("XDG_CONFIG_HOME"), QStringLiteral("XDG_DATA_HOME"),
                               QStringLiteral("XDG_CACHE_HOME"), QStringLiteral("XDG_STATE_HOME")}) {
        env.insert(var, decoy.path());
    }

    QProcess p;
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(tmp.path());
    p.start(QStringLiteral("bash"), {driver});
    QVERIFY2(p.waitForFinished(120000), "the nested kwin session did not terminate");
    QCOMPARE(p.exitCode(), 0);

    const auto slurp = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QStringList lines = slurp(busFile).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QVERIFY2(lines.size() == 10,
             qPrintable(QStringLiteral("expected five variables from each of dbus-run-session and dbus-daemon, got: %1").arg(lines.join(QLatin1Char(' ')))));
    for (const QString &line : lines) {
        QVERIFY2(line.section(QLatin1Char('='), 1).startsWith(home),
                 qPrintable(QStringLiteral("%1 must live under %2, not the inherited %3").arg(line, home, decoy.path())));
    }
    QVERIFY2(lines.filter(QStringLiteral("dbus-daemon:")).size() == 5, "the private dbus-daemon was not inspected");
    QVERIFY2(slurp(homeFile).trimmed().startsWith(home),
             qPrintable(QStringLiteral("the session's own HOME is %1, expected it under %2").arg(slurp(homeFile).trimmed(), home)));
}

void ScriptGuardTest::dockCtl_isDefinedOnce()
{
    verifyOnlyOwnerHas(QStringLiteral("busctl --user call org.kde.lattedock"), QStringLiteral("tests/lib/dockctl.sh"));
}

void ScriptGuardTest::dockCtl_doesNotSwallowMutatingCallErrors()
{
    const QString src = codeOnly(readRepoFile(QStringLiteral("tests/lib/dockctl.sh")));
    QVERIFY2(!src.isEmpty(), "tests/lib/dockctl.sh unreadable");

    const int def = src.indexOf(QStringLiteral("busctl --user call org.kde.lattedock"));
    QVERIFY2(def != -1, "no dctl definition in the shared helper");
    const QString line = src.mid(def, src.indexOf(QLatin1Char('\n'), def) - def);

    // One of the two copies appended 2>/dev/null. Hoisting that version would erase the errors
    // from addApplet and triggerAppletAction -- the two calls the e2e harness deliberately
    // leaves unmuted, because when they fail their stderr is the only clue why.
    QVERIFY2(!line.contains(QStringLiteral("2>/dev/null")),
             "the shared dctl swallows stderr; read-only callers should mute it per-site instead");
}

void ScriptGuardTest::coveragePytests_runUnderCtestAndCannotSkip()
{
    // The coverage scripts' own tests only count if a plain ctest runs them, and a skip on a
    // machine without pytest is the same as never running them. So the entry must sit at top
    // level (column 0, not inside an if() that could drop it) and no property may skip,
    // disable or invert it, wherever in the file the property is set.
    const QString cmake = readRepoFile(QStringLiteral("tests/CMakeLists.txt"));
    QVERIFY2(!cmake.isEmpty(), "tests/CMakeLists.txt unreadable");

    const QString addTest = QStringLiteral("\nadd_test(NAME coveragepytests");
    const int start = cmake.indexOf(addTest);
    QVERIFY2(start != -1, "tests/CMakeLists.txt has no top-level add_test(NAME coveragepytests ...)");

    const int blockEnd = cmake.indexOf(QStringLiteral("\n\n"), start + 1);
    const QString block = cmake.mid(start, blockEnd == -1 ? -1 : blockEnd - start);
    QVERIFY2(block.contains(QStringLiteral("-m pytest")), "coveragepytests does not run pytest");
    QVERIFY2(block.contains(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/coverage/pytests")),
             "coveragepytests does not point at tests/coverage/pytests");

    const QStringList banned = {QStringLiteral("SKIP_RETURN_CODE"), QStringLiteral("SKIP_REGULAR_EXPRESSION"),
                                QStringLiteral("DISABLED"), QStringLiteral("WILL_FAIL")};
    int from = 0;
    int mentions = 0;
    while ((from = cmake.indexOf(QStringLiteral("coveragepytests"), from)) != -1) {
        ++mentions;
        const int close = cmake.indexOf(QLatin1Char(')'), from);
        const QString stmt = cmake.mid(from, close == -1 ? -1 : close - from);
        for (const QString &prop : banned) {
            QVERIFY2(!stmt.contains(prop),
                     qPrintable(QStringLiteral("coveragepytests carries %1; it must fail, not skip, when pytest is missing").arg(prop)));
        }
        from += 1;
    }
    QVERIFY(mentions >= 1);
}

//! A fake tool on PATH. `body` is the script after the shebang.
static QString seedFakeTool(const QString &dir, const QString &name, const QString &body)
{
    return writeExecutable(dir, name, QStringLiteral("#!/bin/bash\n") + body);
}

static void seedFile(const QString &dir, const QString &name, const QString &content = QString())
{
    QFile f(QDir(dir).filePath(name));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write(content.toUtf8());
}

static QString slurpFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

//! Sources the dock and coverage helpers and runs `script`, with `dir` first on PATH so the fakes
//! seeded there win. LATTE_NESTED_SESSION is the marker that lets dctl talk to a bus, so the bus
//! is pointed at nothing: if a fake were missed, the call would fail instead of reaching the
//! developer's live dock.
static std::tuple<int, QString, QString> runWithFakes(const QString &dir, const QString &script)
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PATH"), dir + QLatin1Char(':') + env.value(QStringLiteral("PATH")));
    env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"), QStringLiteral("unix:path=/nonexistent"));
    env.insert(QStringLiteral("LATTE_NESTED_SESSION"), QStringLiteral("1"));
    env.insert(QStringLiteral("FAKE_DIR"), dir);

    QProcess p;
    p.setProcessEnvironment(env);
    p.start(QStringLiteral("bash"),
            {QStringLiteral("-c"),
             QStringLiteral(". %1; . %2; %3")
                 .arg(repoPath(QStringLiteral("tests/lib/dockctl.sh")),
                      repoPath(QStringLiteral("tests/lib/cxx_cov.sh")),
                      script)});
    if (!p.waitForFinished(30000)) {
        p.kill();
        return {-1, QString(), QStringLiteral("script did not terminate")};
    }
    return {p.exitCode(),
            QString::fromUtf8(p.readAllStandardOutput()).trimmed(),
            QString::fromUtf8(p.readAllStandardError()).trimmed()};
}

static const char *const s_fakeBusctl =
    "echo \"$*\" >> \"$FAKE_DIR/calls\"\n"
    "case \"$6\" in\n"
    "    containmentIds) [ -e \"$FAKE_DIR/containments\" ] || exit 1; cat \"$FAKE_DIR/containments\" ;;\n"
    "    appletIds)      [ -e \"$FAKE_DIR/applets-fail\" ] && exit 1\n"
    "                    if [ -e \"$FAKE_DIR/added\" ]; then cat \"$FAKE_DIR/after\"; else cat \"$FAKE_DIR/before\"; fi ;;\n"
    // Anything the call prints on stdout would corrupt the id the helper hands back, so the fake prints a line.
    "    addApplet)      echo 'called addApplet'; [ -e \"$FAKE_DIR/refuse-add\" ] || touch \"$FAKE_DIR/added\" ;;\n"
    "    triggerAppletAction) [ -e \"$FAKE_DIR/refuse-remove\" ] && exit 1 ;;\n"
    "esac\n"
    "exit 0\n";

//! Seeds the fake busctl and the applet lists it answers with.
static void seedFakeDock(const QString &dir, const QString &before, const QString &after)
{
    QVERIFY(!seedFakeTool(dir, QStringLiteral("busctl"), QString::fromLatin1(s_fakeBusctl)).isEmpty());
    seedFile(dir, QStringLiteral("before"), before + QLatin1Char('\n'));
    seedFile(dir, QStringLiteral("after"), after + QLatin1Char('\n'));
}

void ScriptGuardTest::dockCtl_addAppletPrintsTheNewId_data()
{
    QTest::addColumn<QString>("before");
    QTest::addColumn<QString>("after");
    QTest::addColumn<QString>("expected");

    QTest::newRow("appended") << "au 2 12 14" << "au 3 12 14 15" << "15";
    // The count is a number too. Treating it as an id made the old count look like the new applet.
    QTest::newRow("id equal to the old count") << "au 2 12 14" << "au 3 12 14 2" << "2";
    QTest::newRow("first applet") << "au 0" << "au 1 5" << "5";
}

void ScriptGuardTest::dockCtl_addAppletPrintsTheNewId()
{
    QFETCH(QString, before);
    QFETCH(QString, after);
    QFETCH(QString, expected);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    seedFakeDock(tmp.path(), before, after);

    const auto [code, out, err] = runWithFakes(tmp.path(), QStringLiteral("dock_add_applet 7 org.example.widget 0"));
    const QString calls = slurpFile(tmp.filePath(QStringLiteral("calls")));
    QVERIFY2(!calls.isEmpty(), "the fake busctl was never reached");
    QVERIFY2(code == 0, qPrintable(err));
    QCOMPARE(out, expected);
    QVERIFY2(calls.contains(QStringLiteral("addApplet us 7 org.example.widget")), qPrintable(calls));
}

void ScriptGuardTest::dockCtl_addAppletFailsWhenNoIdAppears()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    seedFakeDock(tmp.path(), QStringLiteral("au 2 12 14"), QStringLiteral("au 2 12 14"));
    seedFile(tmp.path(), QStringLiteral("refuse-add"));

    const auto [code, out, err] = runWithFakes(tmp.path(), QStringLiteral("dock_add_applet 7 org.example.widget 0"));
    QVERIFY2(!slurpFile(tmp.filePath(QStringLiteral("calls"))).isEmpty(), "the fake busctl was never reached");
    QVERIFY2(code != 0, "an add that produced no new id must fail");
    QVERIFY2(out.isEmpty(), qPrintable(out));
    QVERIFY2(err.contains(QStringLiteral("org.example.widget")), qPrintable(err));
}

void ScriptGuardTest::dockCtl_addAppletFailsWhenTheListCannotBeRead()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    seedFakeDock(tmp.path(), QStringLiteral("au 2 12 14"), QStringLiteral("au 3 12 14 15"));
    seedFile(tmp.path(), QStringLiteral("applets-fail"));

    const auto [code, out, err] = runWithFakes(tmp.path(), QStringLiteral("dock_add_applet 7 org.example.widget 0"));
    const QString calls = slurpFile(tmp.filePath(QStringLiteral("calls")));
    QVERIFY2(!calls.isEmpty(), "the fake busctl was never reached");
    QVERIFY2(code != 0, "an unreadable applet list must fail the add");
    QVERIFY2(out.isEmpty(), qPrintable(out));
    // A dock that cannot be read is not one to change.
    QVERIFY2(!calls.contains(QStringLiteral("addApplet")), qPrintable(calls));
}

void ScriptGuardTest::dockCtl_firstContainment_data()
{
    QTest::addColumn<QString>("containments"); //!< empty: the call fails
    QTest::addColumn<bool>("ok");
    QTest::addColumn<QString>("expected");

    QTest::newRow("two containments") << "au 2 7 9" << true << "7";
    QTest::newRow("none") << "au 0" << false << "";
    QTest::newRow("call failed") << "" << false << "";
}

void ScriptGuardTest::dockCtl_firstContainment()
{
    QFETCH(QString, containments);
    QFETCH(bool, ok);
    QFETCH(QString, expected);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    seedFakeDock(tmp.path(), QStringLiteral("au 0"), QStringLiteral("au 0"));
    if (!containments.isEmpty()) {
        seedFile(tmp.path(), QStringLiteral("containments"), containments + QLatin1Char('\n'));
    }

    const auto [code, out, err] = runWithFakes(tmp.path(), QStringLiteral("dock_first_containment"));
    QVERIFY2(!slurpFile(tmp.filePath(QStringLiteral("calls"))).isEmpty(), "the fake busctl was never reached");
    QCOMPARE(code == 0, ok);
    QCOMPARE(out, expected);
}

void ScriptGuardTest::dockCtl_addRemoveDriveNamesTheStepThatFailed_data()
{
    QTest::addColumn<QString>("containments");
    QTest::addColumn<QString>("flag"); //!< marker file the fake busctl reacts to, or empty
    QTest::addColumn<QString>("result");
    QTest::addColumn<bool>("ok");
    QTest::addColumn<bool>("adds");
    QTest::addColumn<bool>("removes");

    QTest::newRow("no containment") << "au 0" << "" << "RESULT: no-containment-id" << false << false << false;
    QTest::newRow("add refused") << "au 2 7 9" << "refuse-add" << "RESULT: add-failed (no new applet id)" << false << true << false;
    QTest::newRow("remove refused") << "au 2 7 9" << "refuse-remove" << "RESULT: remove-failed" << false << true << true;
    QTest::newRow("drove") << "au 2 7 9" << "" << "RESULT: drove add/remove" << true << true << true;
}

void ScriptGuardTest::dockCtl_addRemoveDriveNamesTheStepThatFailed()
{
    QFETCH(QString, containments);
    QFETCH(QString, flag);
    QFETCH(QString, result);
    QFETCH(bool, ok);
    QFETCH(bool, adds);
    QFETCH(bool, removes);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const bool refuseAdd = flag == QLatin1String("refuse-add");
    seedFakeDock(tmp.path(), QStringLiteral("au 2 12 14"), refuseAdd ? QStringLiteral("au 2 12 14") : QStringLiteral("au 3 12 14 15"));
    seedFile(tmp.path(), QStringLiteral("containments"), containments + QLatin1Char('\n'));
    if (!flag.isEmpty()) {
        seedFile(tmp.path(), flag);
    }

    const auto [code, out, err] = runWithFakes(tmp.path(), QStringLiteral("dock_add_remove_applet org.example.widget 0"));
    const QString calls = slurpFile(tmp.filePath(QStringLiteral("calls")));
    QVERIFY2(!calls.isEmpty(), "the fake busctl was never reached");
    QVERIFY2(out.contains(result), qPrintable(out + QStringLiteral("\n--\n") + err));
    QCOMPARE(code == 0, ok);
    QCOMPARE(calls.contains(QStringLiteral("addApplet")), adds);
    QCOMPARE(calls.contains(QStringLiteral("triggerAppletAction")), removes);
    if (ok) {
        QVERIFY2(calls.contains(QStringLiteral("triggerAppletAction uus 7 15 remove")), qPrintable(calls));
    } else {
        QVERIFY2(!out.contains(QStringLiteral("drove add/remove")), qPrintable(out));
    }
}

void ScriptGuardTest::liveHarnesses_addWidgetsThroughTheSharedHelper()
{
    const QString owner = QStringLiteral("tests/lib/dockctl.sh");
    verifyOnlyOwnerHas(QStringLiteral("dctl addApplet"), owner);
    verifyOnlyOwnerHas(QStringLiteral("dctl containmentIds"), owner);
    verifyOnlyOwnerHas(QStringLiteral("RESULT: drove add/remove"), owner);

    const QString e2e = readRepoFile(QStringLiteral("tests/e2e/run.sh"));
    QVERIFY2(e2e.contains(QStringLiteral("dock_first_containment")), "run.sh should find the containment through the helper");
    QVERIFY2(e2e.contains(QStringLiteral("dock_add_applet")), "run.sh should add its widget through the helper");

    const QString live = readRepoFile(QStringLiteral("tests/coverage/live_capture.sh"));
    QVERIFY2(live.contains(QStringLiteral("dock_add_remove_applet")), "live_capture.sh should drive add/remove through the helper");
    QVERIFY2(live.contains(QStringLiteral("drive.ok")), "live_capture.sh should report whether the drive completed");
}

void ScriptGuardTest::cxxCovExport_passesTheInstrumentedBinariesAndTheExtras()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString cov = tmp.path();
    QVERIFY(QDir().mkpath(cov + QStringLiteral("/bin")));
    seedFile(cov, QStringLiteral("cov_targets.txt"), QStringLiteral("atest\nbtest\nabsenttest\n"));
    QVERIFY(!writeExecutable(cov + QStringLiteral("/bin"), QStringLiteral("atest"), QStringLiteral("#!/bin/sh\n")).isEmpty());
    QVERIFY(!writeExecutable(cov + QStringLiteral("/bin"), QStringLiteral("btest"), QStringLiteral("#!/bin/sh\n")).isEmpty());
    QVERIFY(!seedFakeTool(cov, QStringLiteral("llvm-cov"),
                          QStringLiteral("printf '%s\\n' \"$@\" > \"$FAKE_DIR/llvm-cov.args\"\necho '{}'\n"))
                 .isEmpty());

    const auto [code, out, err] = runWithFakes(
        cov, QStringLiteral("cxx_cov_export %1 %1/x.profdata /opt/extra-binary").arg(cov));
    QVERIFY2(code == 0, qPrintable(err));
    QCOMPARE(out, QStringLiteral("{}"));

    const QStringList args = slurpFile(cov + QStringLiteral("/llvm-cov.args")).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QVERIFY2(args.size() == 7, qPrintable(args.join(QLatin1Char(' '))));
    QCOMPARE(args.mid(0, 6), (QStringList{QStringLiteral("export"),
                                          QStringLiteral("-instr-profile=%1/x.profdata").arg(cov),
                                          QStringLiteral("-format=text"),
                                          cov + QStringLiteral("/bin/atest"),
                                          QStringLiteral("-object=/opt/extra-binary"),
                                          QStringLiteral("-object=%1/bin/btest").arg(cov)}));
    QVERIFY2(args.at(6).startsWith(QStringLiteral("-ignore-filename-regex=")), qPrintable(args.at(6)));
    QVERIFY2(!args.join(QLatin1Char(' ')).contains(QStringLiteral("absenttest")), "a target that was not built must not be passed");
}

void ScriptGuardTest::cxxCovExport_failsWithNothingToExport_data()
{
    QTest::addColumn<bool>("seedTargets");
    QTest::addColumn<QString>("message");

    QTest::newRow("no target list") << false << "cov_targets.txt";
    QTest::newRow("no binary built") << true << "no instrumented";
}

void ScriptGuardTest::cxxCovExport_failsWithNothingToExport()
{
    QFETCH(bool, seedTargets);
    QFETCH(QString, message);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString cov = tmp.path();
    QVERIFY(QDir().mkpath(cov + QStringLiteral("/bin")));
    if (seedTargets) {
        seedFile(cov, QStringLiteral("cov_targets.txt"), QStringLiteral("atest\n"));
    }
    // The fake has to be on PATH or the real llvm-cov would run and the "never called" check below proves nothing.
    QVERIFY(!seedFakeTool(cov, QStringLiteral("llvm-cov"),
                          QStringLiteral("printf '%s\\n' \"$@\" > \"$FAKE_DIR/llvm-cov.args\"\necho '{}'\n"))
                 .isEmpty());

    const auto [code, out, err] = runWithFakes(cov, QStringLiteral("cxx_cov_export %1 %1/x.profdata").arg(cov));
    QVERIFY2(code != 0, "an export with no objects must fail");
    QVERIFY2(out.isEmpty(), qPrintable(out));
    QVERIFY2(err.contains(message), qPrintable(err));
    QVERIFY2(!QFileInfo::exists(cov + QStringLiteral("/llvm-cov.args")), "llvm-cov must not run without objects");
}

void ScriptGuardTest::cxxCovReport_passesTheRepoRoot()
{
    // What --repo-root does to the keys is pinned by the python tests; this pins that the shell passes it.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(!seedFakeTool(tmp.path(), QStringLiteral("python3"), QStringLiteral("echo \"$*\" > \"$FAKE_DIR/python3.args\"\n")).isEmpty());

    const auto [code, out, err] = runWithFakes(tmp.path(), QStringLiteral("cxx_cov_report /some/repo /a/export.json /a/out.json"));
    QVERIFY2(code == 0, qPrintable(err));
    QCOMPARE(slurpFile(tmp.filePath(QStringLiteral("python3.args"))).trimmed(),
             QStringLiteral("/some/repo/tests/coverage/cxx_report.py --export /a/export.json --json-out /a/out.json --repo-root /some/repo"));
}

void ScriptGuardTest::cxxCoverageExport_isDefinedOnce()
{
    const QString owner = QStringLiteral("tests/lib/cxx_cov.sh");
    verifyOnlyOwnerHas(QStringLiteral("-ignore-filename-regex"), owner);
    verifyOnlyOwnerHas(QStringLiteral("llvm-cov export"), owner);
    verifyOnlyOwnerHas(QStringLiteral("cxx_report.py"), owner);

    const QString live = readRepoFile(QStringLiteral("tests/coverage/live_capture.sh"));
    QVERIFY2(live.contains(QStringLiteral("OUT=\"${OUT:-")), "live_capture.sh should honour an inherited OUT like cxx_coverage.sh");
    QVERIFY2(live.contains(QStringLiteral("no headless profraw")), "live_capture.sh should refuse to label a live-only number headless+live");
}

static const QString s_multiarchQmlRel = QStringLiteral("usr/lib/x86_64-linux-gnu/qt6/qml");

//! stage_qml_rel's answer for `stage`, through the same bash -c source-and-call pattern as
//! runVulkanIcd, with the stage passed as an argument so no path is spliced into a command line.
static std::tuple<int, QString, QString> runStageQmlRel(const QString &stage)
{
    QProcess p;
    p.start(QStringLiteral("bash"),
            {QStringLiteral("-c"), QStringLiteral(". \"$1\"; stage_qml_rel \"$2\""), QStringLiteral("_"),
             repoPath(QStringLiteral("tests/lib/stage_qml.sh")), stage});
    if (!p.waitForFinished(30000)) {
        return {-1, QString(), QStringLiteral("stage_qml_rel did not terminate")};
    }
    return {p.exitCode(),
            QString::fromUtf8(p.readAllStandardOutput()).trimmed(),
            QString::fromUtf8(p.readAllStandardError()).trimmed()};
}

void ScriptGuardTest::stageQmlRel_reportsWhereTheStagePutTheModules_data()
{
    QTest::addColumn<QString>("rel");

    QTest::newRow("lib64 layout") << QStringLiteral("usr/lib64/qt6/qml");
    QTest::newRow("multiarch layout") << s_multiarchQmlRel;
}

void ScriptGuardTest::stageQmlRel_reportsWhereTheStagePutTheModules()
{
    QFETCH(QString, rel);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(QDir().mkpath(tmp.path() + QLatin1Char('/') + rel + QStringLiteral("/org/kde/latte/core")));

    const auto [code, out, err] = runStageQmlRel(tmp.path());
    QVERIFY2(code == 0, qPrintable(err));
    QCOMPARE(out, rel);
}

void ScriptGuardTest::stageQmlRel_failsLoudlyWithNoModule()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const auto [code, out, err] = runStageQmlRel(tmp.path());
    QVERIFY2(code != 0, "an empty stage has no module dir to report");
    QVERIFY2(out.isEmpty(), qPrintable(out));
    QVERIFY2(err.contains(tmp.path()), qPrintable(err));
}

//! A staged install holding one Latte module file under the multiarch layout and one shell file.
static bool seedMultiarchStage(const QString &stage)
{
    const QString shell = stage + QStringLiteral("/usr/share/plasma/shells/org.kde.latte.shell");
    const QString module = stage + QLatin1Char('/') + s_multiarchQmlRel + QStringLiteral("/org/kde/latte/components");
    return QDir().mkpath(shell) && QDir().mkpath(module) && !writeExecutable(shell, QStringLiteral("Kept.qml"), QStringLiteral("import QtQuick\n")).isEmpty() && !writeExecutable(module, QStringLiteral("Probe.qml"), QStringLiteral("import QtQuick\n")).isEmpty();
}

//! Runs `script` with STAGE and a recording QMLTESTRUNNER. `recorder` is the runner's body; it
//! gets $FAKE_OUT as the directory to leave its evidence in.
static std::tuple<int, QString> runStagedRunner(const QString &tmp, const QString &script, const QString &recorder)
{
    const QString runner = writeExecutable(tmp, QStringLiteral("qmltestrunner"), QStringLiteral("#!/bin/bash\n") + recorder);
    if (runner.isEmpty()) {
        return {-1, QStringLiteral("could not write the fake runner")};
    }
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("STAGE"), tmp);
    env.insert(QStringLiteral("QMLTESTRUNNER"), runner);
    env.insert(QStringLiteral("FAKE_OUT"), tmp);
    env.insert(QStringLiteral("TMPDIR"), tmp);

    QProcess p;
    p.setProcessEnvironment(env);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(QStringLiteral("bash"), {repoPath(script)});
    if (!p.waitForFinished(60000)) {
        p.kill();
        p.waitForFinished();
        return {-1, script + QStringLiteral(" did not terminate")};
    }
    return {p.exitCode(), QString::fromUtf8(p.readAll())};
}

void ScriptGuardTest::loadCompile_compilesTheModulesWhereverTheStagePutThem()
{
    // KDE_INSTALL_QMLDIR is lib64 on Fedora and lib/<triplet> on Debian. A script that spells
    // lib64 compiles no module file on the second kind of machine and still says it passed.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(seedMultiarchStage(tmp.path()));

    const auto [code, out] = runStagedRunner(tmp.path(), QStringLiteral("tests/manual/qml_load_compile.sh"),
                                             QStringLiteral("printf '%s\\n' \"$@\" > \"$FAKE_OUT/args\"\n"
                                                            "while [ $# -gt 0 ]; do [ \"$1\" = -input ] && cp \"$2\" \"$FAKE_OUT/input.qml\"; shift; done\n"));
    QVERIFY2(code == 0, qPrintable(out));

    const QString args = slurpFile(tmp.filePath(QStringLiteral("args")));
    QVERIFY2(args.split(QLatin1Char('\n')).contains(QStringLiteral("%1/%2").arg(tmp.path(), s_multiarchQmlRel)),
             qPrintable(QStringLiteral("no -import of the stage's own module dir in: %1").arg(args)));
    QVERIFY2(slurpFile(tmp.filePath(QStringLiteral("input.qml"))).contains(QStringLiteral("Probe.qml")),
             qPrintable(QStringLiteral("the staged module file was not compiled: %1").arg(out)));
}

void ScriptGuardTest::interactionRunner_importsTheStagesOwnQmlDir()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(seedMultiarchStage(tmp.path()));

    const auto [code, out] = runStagedRunner(tmp.path(), QStringLiteral("tests/manual/qml_interaction_test.sh"),
                                             QStringLiteral("printf '%s\\n' \"$*\" >> \"$FAKE_OUT/calls\"\n"));
    QVERIFY2(code == 0, qPrintable(out));

    const QStringList calls = slurpFile(tmp.filePath(QStringLiteral("calls"))).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QVERIFY2(!calls.isEmpty(), qPrintable(out));
    const QString needle = QStringLiteral("-import %1/%2").arg(tmp.path(), s_multiarchQmlRel);
    for (const QString &call : calls) {
        QVERIFY2(call.contains(needle), qPrintable(call));
    }
}

//! What a live harness did before it reached its compositor.
struct HarnessRun
{
    QString out;
    bool busRan = false;
    bool kwinRan = false;
    QString session;
};

//! Drives a script that ends in launch_nested_kwin as far as the launcher, with fakes first on PATH:
//! `cmake` stages an empty Latte module dir in the multiarch layout, `dbus-run-session` copies the
//! session script it was handed and returns WITHOUT running it, and `kwin_wayland` only records that
//! it ran. The session script of a live harness starts the dock, so letting the fake bus run it
//! would be a real run; the kwin marker is the second line of defence if the fake ever falls off PATH.
static HarnessRun runHarnessToTheLauncher(const QString &tmp, const QString &script, const QStringList &args,
                                          const QHash<QString, QString> &extraEnv)
{
    HarnessRun run;
    const QString bin = tmp + QStringLiteral("/bin");
    const QString fakeOut = tmp + QStringLiteral("/fake-out");
    if (!QDir().mkpath(bin) || !QDir().mkpath(fakeOut)) {
        run.out = QStringLiteral("could not create the fake tool directories");
        return run;
    }
    const bool wrote = !writeExecutable(bin, QStringLiteral("cmake"),
                                        QStringLiteral("#!/bin/bash\nmkdir -p \"$DESTDIR/%1/org/kde/latte\"\nexit 0\n").arg(s_multiarchQmlRel))
                            .isEmpty() &&
                       !writeExecutable(bin, QStringLiteral("dbus-run-session"),
                                        QStringLiteral("#!/bin/bash\ncp \"${@: -1}\" \"$FAKE_OUT/session.sh\"\ntouch \"$FAKE_OUT/bus-ran\"\nexit 0\n"))
                            .isEmpty() &&
                       !writeExecutable(bin, QStringLiteral("kwin_wayland"), QStringLiteral("#!/bin/bash\ntouch \"$FAKE_OUT/kwin-ran\"\nexit 1\n")).isEmpty();
    if (!wrote) {
        run.out = QStringLiteral("could not write the fake tools");
        return run;
    }
    seedIcd(tmp, QStringLiteral("lvp_icd.json"));
    seedIcd(tmp, QStringLiteral("radeon_icd.json"));

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PATH"), bin + QLatin1Char(':') + env.value(QStringLiteral("PATH")));
    env.insert(QStringLiteral("FAKE_OUT"), fakeOut);
    env.insert(QStringLiteral("VULKAN_ICD_DIR"), tmp);
    env.insert(QStringLiteral("TMPDIR"), tmp);
    env.insert(QStringLiteral("HOME"), tmp);
    env.insert(QStringLiteral("XDG_DATA_HOME"), tmp + QStringLiteral("/xdg/data"));
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), tmp + QStringLiteral("/xdg/config"));
    env.insert(QStringLiteral("XDG_STATE_HOME"), tmp + QStringLiteral("/xdg/state"));
    env.insert(QStringLiteral("XDG_CACHE_HOME"), tmp + QStringLiteral("/xdg/cache"));
    env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"), QStringLiteral("unix:path=/nonexistent"));
    env.remove(QStringLiteral("DISPLAY"));
    env.remove(QStringLiteral("WAYLAND_DISPLAY"));
    env.remove(QStringLiteral("LATTE_NESTED_SESSION"));
    env.remove(QStringLiteral("MESA_VK_DEVICE_SELECT"));
    for (auto it = extraEnv.cbegin(); it != extraEnv.cend(); ++it) {
        if (it.value().isNull()) {
            env.remove(it.key());
        } else {
            env.insert(it.key(), it.value());
        }
    }

    QProcess p;
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(tmp);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(QStringLiteral("bash"), QStringList{repoPath(script)} + args);
    if (!p.waitForFinished(120000)) {
        p.kill();
        p.waitForFinished();
        run.out = script + QStringLiteral(" did not terminate");
        return run;
    }
    run.out = QString::fromUtf8(p.readAll());
    run.busRan = QFileInfo::exists(fakeOut + QStringLiteral("/bus-ran"));
    run.kwinRan = QFileInfo::exists(fakeOut + QStringLiteral("/kwin-ran"));
    run.session = slurpFile(fakeOut + QStringLiteral("/session.sh"));
    return run;
}

void ScriptGuardTest::liveHarnesses_importTheStagesOwnQmlDir_data()
{
    QTest::addColumn<QString>("script");

    QTest::newRow("e2e") << QStringLiteral("tests/e2e/run.sh");
    QTest::newRow("live coverage capture") << QStringLiteral("tests/coverage/live_capture.sh");
    QTest::newRow("render gate") << QStringLiteral("tests/sceneprobe/run.sh");
}

void ScriptGuardTest::liveHarnesses_importTheStagesOwnQmlDir()
{
    // Only the session script each harness hands the compositor is judged; every one of them goes
    // on to fail for lack of a real session, so their exit codes say nothing.
    QFETCH(QString, script);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString build = tmp.path() + QStringLiteral("/build");
    QVERIFY(QDir().mkpath(build + QStringLiteral("/bin")));
    QVERIFY(!writeExecutable(build + QStringLiteral("/bin"), QStringLiteral("latte-dock"), QStringLiteral("#!/bin/bash\nexit 0\n")).isEmpty());

    QStringList args;
    QHash<QString, QString> env;
    if (script == QLatin1String("tests/e2e/run.sh")) {
        QVERIFY(!writeExecutable(build + QStringLiteral("/bin"), QStringLiteral("latte-imgdiff"), QStringLiteral("#!/bin/bash\nexit 0\n")).isEmpty());
        env.insert(QStringLiteral("BUILD"), build);
    } else if (script == QLatin1String("tests/coverage/live_capture.sh")) {
        QVERIFY(QDir().mkpath(build + QStringLiteral("/coverage")));
        QVERIFY(!writeExecutable(build + QStringLiteral("/coverage"), QStringLiteral("x.profraw"), QString()).isEmpty());
        env.insert(QStringLiteral("COV_DIR"), build);
        env.insert(QStringLiteral("OUT"), tmp.path() + QStringLiteral("/out"));
    } else {
        QVERIFY(!writeExecutable(build + QStringLiteral("/bin"), QStringLiteral("latte-sceneprobe"), QStringLiteral("#!/bin/bash\nexit 0\n")).isEmpty());
        env.insert(QStringLiteral("STAGE_BUILD"), build);
        env.insert(QStringLiteral("SCENEPROBE_ARTIFACTS"), tmp.path() + QStringLiteral("/artifacts"));
        args << build;
    }

    const HarnessRun run = runHarnessToTheLauncher(tmp.path(), script, args, env);
    QVERIFY2(!run.kwinRan, "a real compositor binary was reached");
    QVERIFY2(run.busRan, qPrintable(QStringLiteral("the harness never reached the launcher: %1").arg(run.out)));
    QVERIFY2(run.session.contains(QLatin1Char('/') + s_multiarchQmlRel), qPrintable(run.session));
    QVERIFY2(!run.session.contains(QStringLiteral("/usr/lib64/qt6/qml")), qPrintable(run.session));
}

void ScriptGuardTest::stagedQmlDir_isDerivedInOnePlace()
{
    const QStringList literal = shellScriptsContaining(QStringLiteral("$STAGE/usr/lib"));
    QVERIFY2(literal.isEmpty(),
             qPrintable(QStringLiteral("these spell the staged QML dir instead of asking the stage: %1").arg(literal.join(QStringLiteral(", ")))));
    verifyOnlyOwnerHas(QStringLiteral("-path '*/org/kde/latte'"), QStringLiteral("tests/lib/stage_qml.sh"));

    const QString coverage = codeOnly(readRepoFile(QStringLiteral("tests/coverage/qml_coverage.sh")));
    QCOMPARE(coverage.count(QStringLiteral("--qml-rel \"$QMLREL\"")), 2);
    QVERIFY2(!readRepoFile(QStringLiteral("tests/coverage/remap_catalog.py")).contains(QStringLiteral("lib64")),
             "remap_catalog.py hardcodes the staged module dir");
}

//! Runs run_in_kwin.sh in dgpu mode with the device variable set to `device`, or removed when null.
static HarnessRun runDgpuGate(const QString &tmp, const QString &device)
{
    QHash<QString, QString> env;
    env.insert(QStringLiteral("SCENEPROBE_DEVICE"), QStringLiteral("dgpu"));
    env.insert(QStringLiteral("MESA_VK_DEVICE_SELECT"), device);
    return runHarnessToTheLauncher(tmp, QStringLiteral("tests/sceneprobe/run_in_kwin.sh"), {QStringLiteral("/bin/true")}, env);
}

void ScriptGuardTest::renderGateDgpu_takesTheDeviceFromTheCaller()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const HarnessRun run = runDgpuGate(tmp.path(), QStringLiteral("10de:beef"));
    QVERIFY2(!run.kwinRan, "a real compositor binary was reached");
    QVERIFY2(run.busRan, qPrintable(run.out));
    QVERIFY2(run.session.contains(QStringLiteral("MESA_VK_DEVICE_SELECT=10de:beef")), qPrintable(run.session));
    QVERIFY2(!run.session.contains(QStringLiteral("1002:7550")), qPrintable(run.session));

    // Comments count: the script must not name one machine's cards anywhere.
    const QString src = readRepoFile(QStringLiteral("tests/sceneprobe/run_in_kwin.sh"));
    QVERIFY2(!src.contains(QStringLiteral("1002:")) && !src.contains(QStringLiteral("9070")),
             "run_in_kwin.sh names a specific GPU");
}

void ScriptGuardTest::renderGateDgpu_refusesWithoutADevice()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const HarnessRun run = runDgpuGate(tmp.path(), QString());
    QVERIFY2(!run.kwinRan, "a real compositor binary was reached");
    QVERIFY2(!run.busRan, "the launcher ran with no device chosen");
    QVERIFY2(run.out.contains(QStringLiteral("MESA_VK_DEVICE_SELECT")), qPrintable(run.out));
}

QTEST_MAIN(ScriptGuardTest)
#include "scriptguardtest.moc"
