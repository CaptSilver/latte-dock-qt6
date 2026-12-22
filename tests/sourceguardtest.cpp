/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Source-level guards for three one-token correctness fixes that have no feasible
// headless behavioral repro: each lives behind the full View / Corona / settings
// graph and cannot be constructed offscreen. Mirrors bindingrestoremodetest --
// read the real source via REPO_ROOT, extract the function body by brace match,
// and assert the fixed form so the typo / empty-guard cannot silently return:
//   * VisibilityManager::updateSidebarState   '==' typo for '=' (state never set)
//   * Layouts::modeIsChanged                  missing '>' -> pointer arithmetic +
//                                             infinite self-recursion
//   * ContainmentInterface::updateContainmentConfigProperty  empty guard body
//                                             falls through to a null deref

#include "sourcereader.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QtTest>

using namespace LatteTest;

class SourceGuardTest : public QObject
{
    Q_OBJECT

private:
    // Absolute paths make a failure message unreadable and machine-specific; the tree-walking
    // guards report what a reader can paste into an editor.
    static QString relativeToRepo(const QString &abs)
    {
        QString rel = abs;
        rel.remove(QStringLiteral("%1/").arg(QStringLiteral(REPO_ROOT)));
        return rel;
    }

    // Comment-free copy of a C++ source, with string and char literals left alone so a `//` inside
    // a URL cannot eat the rest of its line. A name that survives only in prose is not a use:
    // generictoolstest.cpp writes ICONMARGIN three times in comments and never once in code, which
    // is exactly the direction a raw text count reads backwards.
    static QString withoutComments(const QString &src)
    {
        QString out;
        out.reserve(src.size());

        for (int i = 0; i < src.size();) {
            const QChar c = src.at(i);

            if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                const QChar quote = c;
                out += c;
                ++i;
                while (i < src.size()) {
                    if (src.at(i) == QLatin1Char('\\')) {
                        out += QLatin1String("  ");
                        i += 2;
                        continue;
                    }
                    out += src.at(i);
                    const bool closing = src.at(i) == quote;
                    ++i;
                    if (closing) {
                        break;
                    }
                }
                continue;
            }

            if (c == QLatin1Char('/') && i + 1 < src.size() && src.at(i + 1) == QLatin1Char('/')) {
                while (i < src.size() && src.at(i) != QLatin1Char('\n')) {
                    ++i;
                }
                continue;
            }

            if (c == QLatin1Char('/') && i + 1 < src.size() && src.at(i + 1) == QLatin1Char('*')) {
                i += 2;
                while (i < src.size() && !(src.at(i) == QLatin1Char('*') && i + 1 < src.size() && src.at(i + 1) == QLatin1Char('/'))) {
                    //! newlines are kept so the line-anchored declaration scan still sees line starts
                    if (src.at(i) == QLatin1Char('\n')) {
                        out += src.at(i);
                    }
                    ++i;
                }
                i += 2;
                continue;
            }

            out += c;
            ++i;
        }

        return out;
    }

    // Emptied string and char literals, on top of withoutComments. A macro name inside a
    // literal is not a use of the macro: settingsdialog.cpp prints "VERSION :::: " and would
    // otherwise vouch for a #cmakedefine no translation unit reads.
    static QString withoutStringBodies(const QString &commentFree)
    {
        // withoutComments has already flattened every escape, so a literal cannot contain
        // its own delimiter by the time this runs.
        static const QRegularExpression literal(QStringLiteral("\"[^\"]*\"|'[^']*'"));
        QString out = commentFree;
        out.remove(literal);
        return out;
    }

    static QStringList linesMatching(const QString &commentFree, const QRegularExpression &re)
    {
        QStringList out;
        for (const QString &line : commentFree.split(QLatin1Char('\n'))) {
            if (line.contains(re)) {
                out << line.simplified();
            }
        }
        return out;
    }

    // An operator-shaped pattern cannot tell static_cast<uint>(PLASMA_VERSION) from a comparison
    // and never sees an aliased read, so the guard lists the places the macros may be named.
    // Returns the simplified text of every comment-free line that names one.
    static QStringList libplasmaVersionMentions(const QString &source)
    {
        static const QRegularExpression version(QStringLiteral("\\bPLASMA_(WORKSPACE_)?VERSION(_[A-Z]+)?\\b"));
        return linesMatching(withoutComments(source), version);
    }

    // The QML twin: lines of a .qml/.js source that read the compiled-in libplasma version, or
    // listen for it changing.
    static QStringList qmlLibplasmaVersionReads(const QString &source)
    {
        static const QRegularExpression version(QStringLiteral("\\b(frameworksVersion|plasmaDesktopVersion|onFrameworksVersionChanged|onPlasmaDesktopVersionChanged)\\b"));
        return linesMatching(withoutComments(source), version);
    }

    // Absolute paths of every file matching `glob` under the given REPO_ROOT-relative directories.
    static QStringList sourcesUnder(const QStringList &relDirs, const QString &glob)
    {
        QStringList out;
        for (const QString &rel : relDirs) {
            QDirIterator it(repoPath(rel),
                            QStringList() << glob,
                            QDir::Files,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString path = it.next();
                //! this repo configures in-source, so moc output sits beside the sources it was
                //! generated from; scanning it makes a guard answer for code nobody wrote
                if (path.contains(QStringLiteral("_autogen/")) || path.contains(QStringLiteral("/CMakeFiles/"))) {
                    continue;
                }
                out << path;
            }
        }
        return out;
    }

    static QStringList qmlSourcesUnder(const QStringList &relDirs)
    {
        return sourcesUnder(relDirs, QStringLiteral("*.qml"));
    }

    // Absolute paths of the scripts a QML file imports, resolved against the file's own directory.
    static QStringList importedScripts(const QString &qmlPath, const QString &qmlSource)
    {
        static const QRegularExpression jsImport(QStringLiteral("^[ \\t]*import\\s+\"([^\"]+\\.js)\""),
                                                 QRegularExpression::MultilineOption);

        QStringList out;
        const QString dir = QFileInfo(qmlPath).absolutePath();
        QRegularExpressionMatchIterator it = jsImport.globalMatch(qmlSource);
        while (it.hasNext()) {
            out << QDir::cleanPath(QStringLiteral("%1/%2").arg(dir, it.next().captured(1)));
        }
        return out;
    }

    // Aliases a QML source imports and never reads. `sharedScripts` is the text of every script the
    // file imports that has no `.pragma library`: such a script resolves names through its
    // importer, so an alias read only there is still in use.
    static QStringList unreadImportAliases(const QString &qmlSource, const QString &sharedScripts)
    {
        static const QRegularExpression aliasedImport(
            QStringLiteral("^[ \\t]*import[ \\t]+[^\\n]+?[ \\t]+as[ \\t]+([A-Za-z_]\\w*)[ \\t]*;?[ \\t]*$"),
            QRegularExpression::MultilineOption);
        static const QRegularExpression anyImport(QStringLiteral("^[ \\t]*import\\b[^\\n]*$"),
                                                  QRegularExpression::MultilineOption);

        const QString live = withoutComments(qmlSource);

        // Every import line goes, aliased or not: `import QtQuick.Controls.Material` must not vouch
        // for an alias named `Controls`. Strings are left alone on purpose, a stray quote can
        // desynchronise the stripper and hide live code.
        QString body = live;
        body.remove(anyImport);
        body += QLatin1Char('\n') + withoutComments(sharedScripts);

        QStringList unread;
        QRegularExpressionMatchIterator it = aliasedImport.globalMatch(live);
        while (it.hasNext()) {
            const QString alias = it.next().captured(1);
            const QRegularExpression read(QStringLiteral("\\b%1\\s*\\.").arg(QRegularExpression::escape(alias)));
            if (!read.match(body).hasMatch() && !unread.contains(alias)) {
                unread << alias;
            }
        }
        return unread;
    }

    // Every member name the given ability layers declare: properties (aliases included),
    // signals and functions. Commented-out declarations do not count -- the four dead
    // `//margin.thickness:` lines left behind by the margin split are exactly the trap.
    static QSet<QString> declaredMembers(const QStringList &relFiles)
    {
        // An ability object is an Item, so a read of an inherited member is not a typo.
        static const QSet<QString> itemMembers = {
            QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z"),
            QStringLiteral("width"), QStringLiteral("height"), QStringLiteral("visible"),
            QStringLiteral("opacity"), QStringLiteral("enabled"), QStringLiteral("parent"),
            QStringLiteral("children"), QStringLiteral("data"), QStringLiteral("anchors"),
            QStringLiteral("state"), QStringLiteral("states"), QStringLiteral("transitions"),
            QStringLiteral("clip"), QStringLiteral("focus"), QStringLiteral("scale"),
            QStringLiteral("rotation"), QStringLiteral("objectName")};

        static const QRegularExpression decl(
            QStringLiteral("^\\s*(?:readonly\\s+)?property\\s+(?:alias\\s+)?[A-Za-z_][\\w.<>]*\\s+([A-Za-z_]\\w*)\\s*[:{]"
                           "|^\\s*signal\\s+([A-Za-z_]\\w*)"
                           "|^\\s*function\\s+([A-Za-z_]\\w*)"),
            QRegularExpression::MultilineOption);

        QSet<QString> names = itemMembers;
        for (const QString &rel : relFiles) {
            const QString src = readRepoFile(rel);
            if (src.isEmpty()) {
                return QSet<QString>(); // caller turns an unreadable layer into a failure
            }
            QRegularExpressionMatchIterator it = decl.globalMatch(src);
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                for (int g = 1; g <= 3; ++g) {
                    if (!m.captured(g).isEmpty()) {
                        names.insert(m.captured(g));
                    }
                }
            }
        }
        return names;
    }

    // "file:line  expr" for every `<ns>.<member>` read whose member no layer declares.
    static QStringList unresolvedReads(const QString &ns, const QSet<QString> &declared, const QStringList &absFiles)
    {
        const QRegularExpression use(QStringLiteral("\\b%1\\.([A-Za-z_]\\w*)").arg(QRegularExpression::escape(ns)));
        QStringList bad;
        for (const QString &abs : absFiles) {
            const QString src = readFile(abs);
            if (src.isEmpty()) {
                continue;
            }
            const QStringList lines = src.split(QLatin1Char('\n'));
            for (int i = 0; i < lines.size(); ++i) {
                if (lines.at(i).trimmed().startsWith(QStringLiteral("//"))) {
                    continue;
                }
                QRegularExpressionMatchIterator it = use.globalMatch(lines.at(i));
                while (it.hasNext()) {
                    const QString member = it.next().captured(1);
                    if (!declared.contains(member)) {
                        const QString rel = relativeToRepo(abs);
                        bad << QStringLiteral("%1:%2  %3.%4").arg(rel).arg(i + 1).arg(ns, member);
                    }
                }
            }
        }
        return bad;
    }

private Q_SLOTS:
    void coronaHeader_isIncludedOnlyWhereTheFullTypeIsNeeded();
    void visibilityManager_updateSidebarState_assignsState();
    void libplasmaVersionGuard_seesEveryFormOfRead_data();
    void libplasmaVersionGuard_seesEveryFormOfRead();
    void libplasmaVersionIsComparedInOneHeader();
    void contextMenuData_definesNothingPerTranslationUnit();
    void libplasmaVersionIsNotReadFromQml();
    void deprecatedLocalizedContextIsNotIncluded();
    void layoutsController_modeIsChanged_delegatesToModel();
    void containmentInterface_updateContainmentConfigProperty_guardReturns();
    void primaryScreen_dereferencesAreNullGuarded();
    void layoutsController_selectedLayoutOriginalData_guardsNegativeRow();
    void synchronizer_switchToLayoutInMultipleMode_guardsEmptyActivities();
    void panelBackground_cornerScansShareOneWalk();
    void panelBackground_shadowRowScanKeepsTheBaseline();
    void configWindows_shareTheirHideBordersAndBlurCode();
    void theme_cornersMask_delegatesTheScan();
    void genericLayout_recreateView_usesQPointerAndAlwaysDequeues();
    void addView_constructsViewsThroughFactory();
    void realViewFactory_initsViewBeforeSettingContainment();
    void contextMenuLayer_mousePress_hitTestsThroughTheNullSafeHelper();
    void contextMenuLayer_appletMenu_addsContainmentActionsDirectly();
    void commentedOutBlocks_stayDeleted_data();
    void commentedOutBlocks_stayDeleted();
    void factory_reload_keepsIdNameListsLockstep();
    void panelBackground_updateShadow_emitsNotify();
    void synchronizer_unloadLayouts_unloadsViewsBeforeContainments();
    void corona_showSettingsWindow_warnsWhenInStartup();
    void corona_addView_resolvesTheTemplateOnceForBothBranches();
    void corona_windowColorScheme_forwardsToTheSchemesTracker();
    void deadCompositingBranchesAreCollapsed();
    void shippedQml_doesNotReadCompositingActive();
    void themeExtended_hasNoCompositingState();
    void synchronizer_runningActivities_usesStatesCache();
    void synchronizer_syncMultipleLayouts_invalidatesStatesCacheOnce();
    void synchronizer_syncMultipleLayouts_activatesThroughActivateLayout();
    void synchronizer_activateLayout_keepsTheStartupOrder();
    void statesCache_refresh_callsFetchUnconditionally();
    void waylandInterface_windowFor_usesIndexFastPath();
    void waylandInterface_windowActions_shareShownWindowFor();
    void genericLayout_viewTransitions_useTransitionHelpers();
    void genericLayout_viewFactoryIsOneUnownedHandle();
    void genericLayout_containmentsHandsOutAReference();
    void hashLookupsAvoidKeysContains();
    void positioner_dropsDeadAvailableRegionMember();
    void positioner_geometryMethodsDelegateToPureUnit();
    void synchronizer_freeActivities_delegatesToHelper();
    void synchronizer_freeRunningActivities_delegatesToHelper();
    void synchronizer_validActivities_delegatesToHelper();
    void view_activities_delegatesToHelper();
    void iconItem_setSource_routesThroughClassifier();
    void iconItem_setLastValidSourceName_usesFilter();
    void iconItem_isValid_delegatesToClassifier();
    void layoutsController_uniqueLayoutName_delegatesToHelper();
    void synchronizer_layoutPath_resolvesThroughTheImporter();
    void layoutsController_rowForId_delegatesToHelper();
    void layoutsController_rowForName_delegatesToHelper();
    void viewsController_uniqueViewName_delegatesToHelper();
    void settingsControllers_listenToTheBaseRowSignals();
    void viewsController_rowForId_delegatesToHelper();
    void viewsController_pasteSelectedViews_delegatesToHelper();
    void storage_newUniqueIdsFile_delegatesToRemapper();
    void windowstracker_predicatesDelegate();
    void x11BranchesAreGone();
    void abstractWindowInterface_classifiersDelegate();
    void windowsTracker_updateExtraViewHints_delegatesToBucketing();
    void windowsTracker_updateHintsForView_delegatesToScan();
    void windowsTracker_perEventIterationAvoidsKeysCopy();
    void storageValidationDelegatesToValidator();
    void visibilityManager_setViewOnFrontLayer_appliesConfiguredMode();
    void infoView_showEvent_keepsPopupOnTopLayer();
    void canvasConfigView_showEvent_staysAboveTheDock();
    void iconItem_appliesEffectsThroughTheStaticApi();
    void tabLayouts_onRawLayoutDropped_reportsAFailedImport();
    void settingsHandlerBase_declaresNoDefaultsHooks();
    void tabLayouts_importLayout_reportsARejectedFile();
    void settingsDialog_importFullConfiguration_reportsARejectedFile();
    void layoutsController_addLayoutByText_guardsTheTemporaryFile();
    void importer_checksEveryArchiveOpen();
    void importer_fileVersion_checksTheExtraction();
    void importer_importHelper_stagesBeforeTouchingTheConfiguration();
    void layoutsController_layoutFileCopiesAreChecked();
    void layoutsController_importLayoutsFromV1ConfigFile_checksTheExtraction();
    void layoutsController_save_checksTheLayoutRemoval();
    void tabLayouts_addedLayouts_areCheckedBeforeTheSuccessMessage();
    void abilityMemberReadsResolve();
    void abilityGroupMembersAreBoundByTheContainment();
    void shippedJavaScriptIsImported();
    void abilityLayoutWalksShareOneScript();
    void everyScriptImportResolves();
    void unreadImportAliases_classifiesEachCase();
    void aliasedQmlImportsAreRead();
    void sandboxUsersLeaveTheXdgHomesToTheSandbox();
    void eventsSink_mouseCasesShareOneBody();
    void notifyrcEventsMatchTheirEmitters();
    void factory_removeIndicator_reportsAFailedRemoval();
    void dialog_dropsCommentedOutAdjustGeometry();
    void containmentInterface_appletExpansionTrackedThroughOneHelper();
    void containmentInterface_trackAppletExpansion_guardsBeforeConnecting();
    void wm_skipTaskBarNoOpIsGone();
    void corona_dropsTheOrphanAboutDialog();
    void dataTables_dropDeadCopyAndRedundantEarlyOuts();
    void alignmentStateSelfReadsResolve();
    void commonTools_standardPath_dropsTheDeadReverseSearch();
    void main_clearCacheUsesTheQmlDiskCacheHelpers();
    void main_refusesAnX11SessionThroughTheStartupPlatformDecision();
    void main_registersOptionsThroughTheSharedTable();
    void orphanHeaderDeclarationsAreGone();
    void mouseSensitivityChainIsGone();
    void containmentMain_loadTimeBindingsGuardLatteView();
    void editModeLogSinkExistsOnlyInDebugOutput();
    void namespaceConstantsNobodyReadsAreDeleted();
    void delegatePaintDropsItsUnreadLocals();
    void stdNamespaceIsNotReopened();
    void stringConnectsAreLimitedToRuntimeResolvedSites();
    void configuredHeaderMacrosAreAllRead();
    void qmlSignalHandlersDeclareTheirParameters();
    void parabolicRelaysDropTheirUnreadScales();
    void stackViewSlidesShareOneTransition();
    void kwinReshowRetriesAreNamedAndHandledOnce();
    void latteQmlModulesShipNoUnreachableFiles();
    void qmldirExportsResolveToTheirFiles();
    void comboBoxDropsItsDeadMobileTextMachinery();
    void layout_deadTypeEnumIsGone();
    void centralLayout_doesNotReuseTheBaseConfigNames();
    void dataLayerIncludesStayInsideTheDataLayer();
    void plasmaScreenPoolHasOneOwner();
    void enumsNobodyReadsAreGone();
    void view_isSingleIsOriginalViewOnly();
    void layout_genericVirtualsMatchOverrides();
    void unreadAbilityMembersAndHostApiAreGone();
    void unreadPackagePropertiesAreGone();
    void checkBoxesNameTheirConfigKeyOnce();
    void checkBoxesDoNotReadTheShadowedIndicatorName();
    void checkBoxBindPropertiesResolveToABoolConfigKey();
    void upgrader_carriesNoTasksAppletMigration();
    void appletIdListKeys_areSpelledOnce();
    void layoutManager_classifiesChildrenThroughOnePredicate();
    void layoutManager_createsQmlItemsThroughNullReturningCreators();
    void containmentInterface_reflectedLayoutManagerNamesResolve();
    void qmlInvocationsRouteThroughTheSharedHelper();
    void latteFileExtensions_areSpelledOnce();
    void templatesUserDir_isSpelledOnce();
    void canvasImagesDir_isSpelledOnce();
    void abstractLayout_layoutName_delegatesToTheSharedStrip();
    void templatesManager_templateName_delegatesToTheSharedStrip();
    void viewsHandler_importView_stripsTheSuffixNotEveryOccurrence();
    void rawPointerMembersAreNullInitialized();
    void buildPortability_plasmaAndFrameworksVersionsAreSeparate();
    void buildPortability_noQmlModuleProbes();
    void buildPortability_qtTestIsRequiredOnlyByTheTestTree();
    void buildPortability_widgetsAddonsIsFoundAndLinkedWhereItIsUsed();
    void appLinkingTests_takeAppObjectsFromTheObjectLibrary();
    void viewSettingsFactory_isTheOnlySettingsWindowDeleter();
    void indicatorDestructor_freesExactlyItsParentlessObjects();
    void view_readsTheSettingsWindowThroughTheFactory();
    void packageConfigReadsResolveToASchemaEntry();
    void tasksContextMenu_groupingItemFollowsTheGroupingSetting();
    void tasksContextMenu_hasNoShadeEntry();
    void tasksMediaControls_useTheMprisModuleThroughMediaPlayers();
    void alternativesHelper_createAppletArgsMatchThePinnedSignature();
    void dialogs_ownTheirUiStructThroughUniquePtr();
    void settingsDialog_fileMenuBuildsActionsThroughTheSharedBuilder();
    void contextMenuPayload_positionsAreNamedOnlyInTheSharedHeader();
    void coprRecipe_chrootDenylist_sparesDistrosTheSpecBuilds();
    void effects_delegatesBorderDecisionToThePureLayer();
    void configPageTests_walkTreesThroughTheSharedHelper();
};

void SourceGuardTest::libplasmaVersionGuard_seesEveryFormOfRead_data()
{
    QTest::addColumn<QString>("snippet");
    QTest::addColumn<bool>("qml");
    QTest::addColumn<int>("hits");

    QTest::newRow("forward") << QStringLiteral("#if PLASMA_VERSION >= QT_VERSION_CHECK(6, 7, 90)") << false << 1;
    QTest::newRow("reversed") << QStringLiteral("#if QT_VERSION_CHECK(6, 7, 90) <= PLASMA_VERSION") << false << 1;
    QTest::newRow("parenthesised") << QStringLiteral("if ((PLASMA_VERSION) >= 0x060800) {") << false << 1;
    QTest::newRow("component") << QStringLiteral("#if PLASMA_VERSION_MINOR > 7") << false << 1;
    QTest::newRow("aliased") << QStringLiteral("const uint v = PLASMA_VERSION;") << false << 1;
    QTest::newRow("string macro") << QStringLiteral("QVersionNumber::fromString(QStringLiteral(PLASMA_VERSION_STRING));") << false << 1;
    QTest::newRow("workspace macro") << QStringLiteral("QStringLiteral(PLASMA_WORKSPACE_VERSION).split(QLatin1Char('.'));") << false << 1;
    QTest::newRow("comment only") << QStringLiteral("// PLASMA_VERSION >= QT_VERSION_CHECK(6, 7, 90)\nint x;") << false << 0;
    QTest::newRow("gate macro") << QStringLiteral("#if LATTE_LIBPLASMA_6_8_API") << false << 0;
    QTest::newRow("include") << QStringLiteral("#include <plasma_version.h>") << false << 0;
    QTest::newRow("qml frameworks") << QStringLiteral("if (LatteCore.Environment.frameworksVersion >= 336384) {") << true << 1;
    QTest::newRow("qml desktop") << QStringLiteral("if (LatteCore.Environment.plasmaDesktopVersion >= LatteCore.Environment.makeVersion(5,9,0)) {") << true << 1;
    QTest::newRow("qml handler") << QStringLiteral("function onFrameworksVersionChanged() {}") << true << 1;
    QTest::newRow("qml comment") << QStringLiteral("// frameworksVersion was read here") << true << 0;
    QTest::newRow("qml makeVersion") << QStringLiteral("readonly property int version: LatteCore.Environment.makeVersion(0,9,75)") << true << 0;
}

void SourceGuardTest::libplasmaVersionGuard_seesEveryFormOfRead()
{
    QFETCH(QString, snippet);
    QFETCH(bool, qml);
    QFETCH(int, hits);

    QCOMPARE((qml ? qmlLibplasmaVersionReads(snippet) : libplasmaVersionMentions(snippet)).size(), hits);
}

void SourceGuardTest::libplasmaVersionIsNotReadFromQml()
{
    // Both Environment properties are the compiled-in libplasma version: frameworksVersion
    // returns the macro and plasmaDesktopVersion parses the string CMake defines from the same
    // package version. A QML comparison is therefore a second opinion on where the API line
    // falls, just as a C++ one is.
    const QStringList dirs = {QStringLiteral("containment"), QStringLiteral("plasmoid"), QStringLiteral("shell"),
                              QStringLiteral("declarativeimports"), QStringLiteral("indicators"), QStringLiteral("tests")};
    QStringList offenders;
    int scanned = 0;
    for (const QString &glob : {QStringLiteral("*.qml"), QStringLiteral("*.js")}) {
        for (const QString &abs : sourcesUnder(dirs, glob)) {
            ++scanned;
            const QStringList reads = qmlLibplasmaVersionReads(readFile(abs));
            if (!reads.isEmpty()) {
                offenders << QStringLiteral("%1  reads the libplasma version from QML (%2); decide in C++ behind LATTE_LIBPLASMA_6_8_API and expose the answer")
                                 .arg(relativeToRepo(abs), reads.first());
            }
        }
    }
    QVERIFY2(scanned > 0, "no QML or JS sources found to scan");
    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("libplasma version reads in QML:\n  %1").arg(offenders.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::deprecatedLocalizedContextIsNotIncluded()
{
    // The app localizes QML through KLocalizedQmlContext (see QmlObjectLoader); KLocalizedContext
    // is deprecated and a bare include of it only pulls in a header nothing uses.
    const QStringList dirs = {QStringLiteral("app"), QStringLiteral("containment"), QStringLiteral("containmentactions"),
                              QStringLiteral("declarativeimports"), QStringLiteral("plasmoid")};
    QStringList offenders;
    int scanned = 0;
    for (const QString &glob : {QStringLiteral("*.cpp"), QStringLiteral("*.h")}) {
        for (const QString &abs : sourcesUnder(dirs, glob)) {
            ++scanned;
            if (withoutComments(readFile(abs)).contains(QStringLiteral("KLocalizedContext"))) {
                offenders << relativeToRepo(abs);
            }
        }
    }
    QVERIFY2(scanned > 0, "no C++ sources found to scan");
    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("KLocalizedContext is deprecated, the app localizes QML through KLocalizedQmlContext:\n  %1")
                            .arg(offenders.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::contextMenuData_definesNothingPerTranslationUnit()
{
    // A static definition in this header is duplicated in every includer, and for the string
    // lists that means one startup-initialised copy each. Shared definitions are inline.
    const QString rel = QStringLiteral("app/data/contextmenudata.h");
    const QString header = readRepoFile(rel);
    QVERIFY2(!header.isEmpty(), qPrintable(QStringLiteral("%1 unreadable").arg(rel)));

    const QString commentFree = withoutComments(header);
    const QStringList statics = linesMatching(commentFree, QRegularExpression(QStringLiteral("^\\s*static\\b")));
    QVERIFY2(statics.isEmpty(), qPrintable(QStringLiteral("static definitions in %1:\n%2").arg(rel, statics.join(QLatin1Char('\n')))));
    QVERIFY2(!commentFree.contains(QStringLiteral("ACTIONSVISIBLEONLYINEDIT")), "the unread list is back");
}

void SourceGuardTest::libplasmaVersionIsComparedInOneHeader()
{
    // Latte builds on libplasma before and from 6.7.90, whose screen id and QML engine APIs differ.
    // The version comparison lives in app/libplasmaapi.h and everything else asks the macro it
    // defines. A second comparison somewhere else is a second opinion about where the line falls,
    // and the two drift: the build then passes on one libplasma and breaks on the other.
    // Outside the header the version macros may only be named on the listed lines, which hand the
    // number on without judging it.
    const QString gateRel = QStringLiteral("app/libplasmaapi.h");
    const QString gate = readRepoFile(gateRel);
    QVERIFY2(!gate.isEmpty(), qPrintable(QStringLiteral("%1 unreadable").arg(gateRel)));
    QVERIFY(withoutComments(gate).contains(QStringLiteral("#define LATTE_LIBPLASMA_6_8_API 1")));
    QVERIFY(withoutComments(gate).contains(QStringLiteral("#define LATTE_LIBPLASMA_6_8_API 0")));
    QCOMPARE(libplasmaVersionMentions(gate).size(), 1);

    const QHash<QString, QStringList> allowed = {
        {QStringLiteral("declarativeimports/core/environment.cpp"),
         {QStringLiteral("return PLASMA_VERSION;"),
          QStringLiteral("QStringList plasmaDesktopVersionParts = QStringLiteral(PLASMA_WORKSPACE_VERSION).split(QLatin1Char('.'));")}},
        {QStringLiteral("tests/coretoolstest.cpp"),
         {QStringLiteral("QCOMPARE(env.frameworksVersion(), static_cast<uint>(PLASMA_VERSION));")}},
    };

    QStringList strays;
    QSet<QString> seen;
    const QStringList dirs = {QStringLiteral("app"), QStringLiteral("containment"), QStringLiteral("containmentactions"),
                              QStringLiteral("plasmoid"), QStringLiteral("declarativeimports"), QStringLiteral("shell"),
                              QStringLiteral("tests")};
    for (const QString &glob : {QStringLiteral("*.cpp"), QStringLiteral("*.h")}) {
        for (const QString &abs : sourcesUnder(dirs, glob)) {
            const QString rel = relativeToRepo(abs);
            if (rel == gateRel || rel == QStringLiteral("tests/sourceguardtest.cpp")) {
                continue;
            }

            for (const QString &line : libplasmaVersionMentions(readFile(abs))) {
                if (allowed.value(rel).contains(line)) {
                    seen << rel + QLatin1Char('\n') + line;
                } else {
                    strays << QStringLiteral("%1  names the libplasma version (%2); ask LATTE_LIBPLASMA_6_8_API from libplasmaapi.h").arg(rel, line);
                }
            }
        }
    }

    for (auto it = allowed.constBegin(); it != allowed.constEnd(); ++it) {
        for (const QString &line : it.value()) {
            if (!seen.contains(it.key() + QLatin1Char('\n') + line)) {
                strays << QStringLiteral("%1  stale allowance (%2): the line is gone, drop it from the list").arg(it.key(), line);
            }
        }
    }
    QVERIFY2(strays.isEmpty(),
             qPrintable(QStringLiteral("libplasma version reads outside the one header:\n  %1").arg(strays.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::visibilityManager_updateSidebarState_assignsState()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/view/visibilitymanager.cpp")),
                                            QStringLiteral("void VisibilityManager::updateSidebarState()")));
    QVERIFY2(!s.isEmpty(), "updateSidebarState() not found");
    // Must ASSIGN the freshly computed state before emitting, not compare-and-discard.
    QVERIFY2(s.contains(QStringLiteral("m_isSidebar=cursidebarstate;")),
             "updateSidebarState must assign m_isSidebar (single '='), not compare it");
    QVERIFY2(!s.contains(QStringLiteral("m_isSidebar==cursidebarstate;")),
             "updateSidebarState has a discarded '==' comparison statement");
}

void SourceGuardTest::layoutsController_modeIsChanged_delegatesToModel()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                            QStringLiteral("bool Layouts::modeIsChanged() const")));
    QVERIFY2(!s.isEmpty(), "Layouts::modeIsChanged() not found");
    QVERIFY2(s.contains(QStringLiteral("m_model->modeIsChanged()")),
             "modeIsChanged must delegate via m_model->modeIsChanged()");
    QVERIFY2(!s.contains(QStringLiteral("m_model-modeIsChanged")),
             "modeIsChanged has the missing-'>' pointer-arithmetic / self-recursion typo");
}

void SourceGuardTest::containmentInterface_updateContainmentConfigProperty_guardReturns()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/view/containmentinterface.cpp")),
                                            QStringLiteral("void ContainmentInterface::updateContainmentConfigProperty")));
    QVERIFY2(!s.isEmpty(), "updateContainmentConfigProperty() not found");
    // The null/missing-key guard must early-return instead of an empty body that
    // falls through to dereferencing a possibly-null m_configuration.
    QVERIFY2(s.contains(QStringLiteral("contains(key)){return;")),
             "updateContainmentConfigProperty guard must early-return on a null/absent config");
}

void SourceGuardTest::primaryScreen_dereferencesAreNullGuarded()
{
    // qGuiApp->primaryScreen() can be null (all monitors off / transient unplug),
    // so every site that dereferences it must guard first. An offscreen config file with
    // an empty "screens" list reproduces it headlessly, which is how the Plasma-extended
    // pool is covered (plasmascreenpoolnoscreenstest); the sites below are pinned by text.
    const QString screenPool = stripped(functionBody(readRepoFile(QStringLiteral("app/screenpool.cpp")),
                                                     QStringLiteral("int ScreenPool::primaryScreenId() const")));
    QVERIFY2(screenPool.contains(QStringLiteral("if(!primary){returnNOSCREENID;}")),
             "primaryScreenId must null-check primaryScreen() before ->name()");

    const QString screenInfo = stripped(functionBody(readRepoFile(QStringLiteral("app/realscreeninfo.cpp")),
                                                     QStringLiteral("QRect RealScreenInfo::screenGeometry(int id) const")));
    QVERIFY2(screenInfo.contains(QStringLiteral("if(!screen){return")),
             "RealScreenInfo::screenGeometry must null-check the resolved screen before ->geometry()");

    const QString watcher = stripped(functionBody(readRepoFile(QStringLiteral("app/primaryoutputwatcher.cpp")),
                                                  QStringLiteral("void PrimaryOutputWatcher::setupRegistry()")));
    QVERIFY2(watcher.contains(QStringLiteral("if(QScreen*primary=qGuiApp->primaryScreen())")),
             "setupRegistry must guard qGuiApp->primaryScreen() before ->name()");
}

void SourceGuardTest::layoutsController_selectedLayoutOriginalData_guardsNegativeRow()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                            QStringLiteral("const Latte::Data::Layout Layouts::selectedLayoutOriginalData() const")));
    QVERIFY2(!s.isEmpty(), "selectedLayoutOriginalData() not found");
    // Must short-circuit a -1 (no selection) row like its three siblings, rather
    // than building m_proxyModel->index(-1, ...) and reading from it.
    QVERIFY2(s.contains(QStringLiteral("if(selectedRow<0)")),
             "selectedLayoutOriginalData must guard selectedRow < 0");
}

void SourceGuardTest::synchronizer_switchToLayoutInMultipleMode_guardsEmptyActivities()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("bool Synchronizer::switchToLayoutInMultipleMode(QString layoutName)")));
    QVERIFY2(!s.isEmpty(), "switchToLayoutInMultipleMode() not found");
    // appliedActivities can be empty; indexing [0] is an OOB read.
    QVERIFY2(!s.contains(QStringLiteral("appliedActivities[0]")),
             "switchToLayoutInMultipleMode indexes a possibly-empty list");
    QVERIFY2(s.contains(QStringLiteral("appliedActivities.isEmpty()")),
             "switchToLayoutInMultipleMode must guard the empty-activities case");
}

void SourceGuardTest::panelBackground_cornerScansShareOneWalk()
{
    // The topleft and bottomright corners are the same scan run in opposite directions.
    // Both scanners take their bounds from the shared walk descriptor, so the exclusive
    // row bound is written once instead of copied per branch — an inclusive copy is what
    // once made scanLine() read a row past the image buffer.
    const QString src = readRepoFile(QStringLiteral("app/plasma/extended/panelbackgroundscan.cpp"));
    QVERIFY2(!src.isEmpty(), "panelbackgroundscan.cpp not found");

    const QStringList scanners{QStringLiteral("int roundnessFromMaskCorner(const QImage &corner, bool topLeftCorner)"),
                               QStringLiteral("int roundnessFromShadowCorner(const QImage &corner, bool topLeftCorner)")};

    for (const QString &sig : scanners) {
        const QString s = stripped(functionBody(src, sig));
        QVERIFY2(!s.isEmpty(), qPrintable(QStringLiteral("%1 not found").arg(sig)));
        QVERIFY2(!s.contains(QStringLiteral("img.height()")) && !s.contains(QStringLiteral("img.width()")),
                 qPrintable(QStringLiteral("%1 spells its own image bounds instead of asking the walk descriptor").arg(sig)));
    }
}

void SourceGuardTest::theme_cornersMask_delegatesTheScan()
{
    // The raster scan lives in cornerregionsscan.cpp, where cornerregionsscantest can link
    // it. Theme needs the whole Corona graph, so a scan written back into cornersMask would
    // be untestable again, and a per-row qDebug is what it printed on every new radius.
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/plasma/extended/theme.cpp")),
                                            QStringLiteral("const CornerRegions &Theme::cornersMask(const int &radius)")));
    QVERIFY2(!s.isEmpty(), "Theme::cornersMask() not found");
    QVERIFY2(s.contains(QStringLiteral("cornerRegionsForRadius(")),
             "cornersMask must get its regions from CornerRegionsScan::cornerRegionsForRadius");
    QVERIFY2(!s.contains(QStringLiteral("qDebug")),
             "cornersMask must not print debug output per radius");
    QVERIFY2(!s.contains(QStringLiteral("QImage")),
             "cornersMask must not rasterize the corner itself");
}

void SourceGuardTest::panelBackground_shadowRowScanKeepsTheBaseline()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/plasma/extended/panelbackgroundscan.cpp")),
                                            QStringLiteral("int roundnessFromShadowCorner(const QImage &corner, bool topLeftCorner)")));
    QVERIFY2(!s.isEmpty(), "roundnessFromShadowCorner() not found");

    // The base line is measured once, before the row scan; every later line is judged
    // against THAT reach. Re-measuring baseLineLength inside the row scan compares a
    // line against itself, which silently changes roundness for top/left docks.
    const int rowScan = s.indexOf(QStringLiteral("for(intr="));
    QVERIFY2(rowScan != -1, "the per-row scan loop was not found");
    QVERIFY2(!s.mid(rowScan).contains(QStringLiteral("baseLineLength=")),
             "the per-row scan reassigns baseLineLength; a line must be measured against the base line, not against itself");
}

void SourceGuardTest::genericLayout_recreateView_usesQPointerAndAlwaysDequeues()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layout/genericlayout.cpp")),
                                            QStringLiteral("void GenericLayout::recreateView(Plasma::Containment *containment, bool delayed)")));
    QVERIFY2(!s.isEmpty(), "recreateView() not found");
    // The deferred chain dereferences the containment ~600ms later, so it must
    // hold a QPointer, not a raw pointer that can dangle.
    QVERIFY2(s.contains(QStringLiteral("QPointer")),
             "recreateView must capture the containment via QPointer");
    // The queue entry must always be removed, not only inside the addView branch.
    QVERIFY2(s.contains(QStringLiteral("addView(containment);}m_viewsToRecreate.removeAll")),
             "recreateView must dequeue m_viewsToRecreate unconditionally, not inside the addView guard");
}

void SourceGuardTest::factory_reload_keepsIdNameListsLockstep()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/indicator/factory.cpp")),
                                            QStringLiteral("void Factory::reload(const QString &indicatorPath)")));
    QVERIFY2(!s.isEmpty(), "Factory::reload() not found");
    // The id and name lists are index-parallel, so the name must be inserted under
    // the same id-uniqueness guard, never an independent name-contains guard that
    // desyncs them.
    QVERIFY2(!s.contains(QStringLiteral("m_customPluginNames.contains")),
             "reload gates the name insert independently, desyncing the parallel lists");
}

void SourceGuardTest::panelBackground_updateShadow_emitsNotify()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/plasma/extended/panelbackground.cpp")),
                                            QStringLiteral("void PanelBackground::updateShadow(KSvg::Svg *svg)")));
    QVERIFY2(!s.isEmpty(), "updateShadow() not found");
    // The shadowSize/shadowColor Q_PROPERTYs back reactive QML bindings; without
    // their NOTIFY the drop-shadow goes stale on a theme switch.
    QVERIFY2(s.contains(QStringLiteral("Q_EMITshadowSizeChanged()")),
             "updateShadow must emit shadowSizeChanged when the size changes");
    QVERIFY2(s.contains(QStringLiteral("Q_EMITshadowColorChanged()")),
             "updateShadow must emit shadowColorChanged when the color changes");
}

void SourceGuardTest::synchronizer_unloadLayouts_unloadsViewsBeforeContainments()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("void Synchronizer::unloadLayouts(const QStringList &layoutNames, const QStringList &preloadedLayouts)")));
    QVERIFY2(!s.isEmpty(), "unloadLayouts() not found");
    const int views = s.indexOf(QStringLiteral("unloadLatteViews"));
    const int containments = s.indexOf(QStringLiteral("unloadContainments"));
    QVERIFY2(views >= 0 && containments >= 0, "unloadLayouts must unload both views and containments");
    // Views first is the crash-safe order (containment delete re-enters
    // containmentDestroyed, which tears down views); the reverse races.
    QVERIFY2(views < containments,
             "unloadLayouts must unload views before containments");
}

void SourceGuardTest::corona_showSettingsWindow_warnsWhenInStartup()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/lattecorona.cpp")),
                                            QStringLiteral("void Corona::showSettingsWindow(int page)")));
    QVERIFY2(!s.isEmpty(), "showSettingsWindow() not found");
    // A degraded session where KActivities never reaches Running leaves m_inStartup
    // true forever; the guard must log rather than silently swallow the request.
    QVERIFY2(s.contains(QStringLiteral("if(m_inStartup){qWarning")),
             "showSettingsWindow must warn, not silently return, while startup is blocked");
}

void SourceGuardTest::corona_addView_resolvesTheTemplateOnceForBothBranches()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/lattecorona.cpp")),
                                            QStringLiteral("void Corona::addView(const uint &containmentId, const QString &templateId)")));
    QVERIFY2(!s.isEmpty(), "Corona::addView() not found");
    // Callers send a template name or a template file; the zero branch used to read it as a
    // name and the other as a file. One mapping up front feeds both.
    const int resolved = s.indexOf(QStringLiteral("templatesManager()->viewTemplateFileFor(templateId)"));
    QVERIFY2(resolved >= 0, "addView must map templateId to a file through the templates manager");
    QVERIFY2(resolved < s.indexOf(QStringLiteral("if(containmentId")), "the mapping must happen before the branch on containmentId");
    // the mapping call is the only place the raw argument may appear, besides the warning
    QCOMPARE(s.count(QStringLiteral("templateId")), 2);
    QVERIFY2(s.contains(QStringLiteral("newViewFromTemplateFile(templateFile,")), "the layout branch must get the mapped file");
    QVERIFY2(s.contains(QStringLiteral("view->newView(templateFile)")), "the view branch must get the mapped file");
    QVERIFY2(s.contains(QStringLiteral("qWarning")), "addView must say so when no view was created");
}

void SourceGuardTest::corona_windowColorScheme_forwardsToTheSchemesTracker()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/lattecorona.cpp")),
                                            QStringLiteral("void Corona::windowColorScheme(QString windowIdAndScheme)")));
    QVERIFY2(!s.isEmpty(), "windowColorScheme() not found");
    // Window ids are strings on Wayland; squeezing one through an unsigned integer files the
    // scheme under key 0, which nothing reads. The tracker owns the active-window lookup.
    QVERIFY2(s.contains(QStringLiteral("setColorSchemeForActiveWindow(")),
             "windowColorScheme must hand the scheme to the tracker's active-window setter");
    QVERIFY2(!s.contains(QStringLiteral("toUInt")),
             "windowColorScheme must not convert the window id to an integer");
    QVERIFY2(!s.contains(QStringLiteral("isPlatformWayland")),
             "windowColorScheme has no non-Wayland branch");
}

void SourceGuardTest::deadCompositingBranchesAreCollapsed()
{
    // KF6 dropped KWindowSystem::compositingActive(); the migration replaced it with
    // the literal true, leaving if(true)/if(!true) dead branches (Wayland always
    // composites). They obscure which path runs and must be collapsed away.
    const char *files[] = {
        "app/view/effects.cpp",
        "app/view/helpers/screenedgeghostwindow.cpp",
        "app/view/visibilitymanager.cpp",
        "app/view/settings/secondaryconfigview.cpp",
        "app/view/settings/primaryconfigview.cpp",
        "app/view/settings/widgetexplorerview.cpp",
        "app/view/settings/subconfigview.cpp",
    };
    for (const char *f : files) {
        const QString s = stripped(readRepoFile(QString::fromUtf8(f)));
        QVERIFY2(!s.isEmpty(), qPrintable(QStringLiteral("could not read %1").arg(QString::fromUtf8(f))));
        QVERIFY2(!s.contains(QStringLiteral("if(true)")),
                 qPrintable(QStringLiteral("%1 still has an if(true) dead branch").arg(QString::fromUtf8(f))));
        QVERIFY2(!s.contains(QStringLiteral("!true")),
                 qPrintable(QStringLiteral("%1 still has a !true dead branch").arg(QString::fromUtf8(f))));
    }
}

void SourceGuardTest::shippedQml_doesNotReadCompositingActive()
{
    // The flag is a constant true on Wayland, so every read is a dead branch (and a
    // !read an unreachable one). The property itself stays on the org.kde.latte.core
    // module for applets; the shipped QML must not consult it. Case-insensitive so the
    // onCompositingActiveChanged handler is caught too.
    const QStringList sources = qmlSourcesUnder({QStringLiteral("containment"),
                                                 QStringLiteral("plasmoid"),
                                                 QStringLiteral("declarativeimports"),
                                                 QStringLiteral("shell")});
    QVERIFY2(sources.size() > 100, qPrintable(QStringLiteral("only %1 QML sources found").arg(sources.size())));

    QStringList offenders;
    for (const QString &path : sources) {
        QFile f(path);
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(QStringLiteral("%1 is unreadable").arg(path)));
        if (QString::fromUtf8(f.readAll()).contains(QStringLiteral("compositingactive"), Qt::CaseInsensitive)) {
            offenders << path;
        }
    }
    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("QML still reads the always-true compositingActive: %1").arg(offenders.join(QStringLiteral(", ")))));
}

void SourceGuardTest::themeExtended_hasNoCompositingState()
{
    // Theme tracked a compositing flag that was only ever assigned true and never read.
    for (const char *rel : {"app/plasma/extended/theme.h", "app/plasma/extended/theme.cpp"}) {
        const QString src = readRepoFile(QString::fromUtf8(rel));
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(QString::fromUtf8(rel))));
        QVERIFY2(!src.contains(QStringLiteral("m_compositing")),
                 qPrintable(QStringLiteral("%1 still carries the write-only m_compositing").arg(QString::fromUtf8(rel))));
    }
}

void SourceGuardTest::addView_constructsViewsThroughFactory()
{
    const QString addView = stripped(functionBody(readRepoFile(QStringLiteral("app/layout/genericlayout.cpp")),
                                                  QStringLiteral("void GenericLayout::addView(Plasma::Containment *containment)")));
    QVERIFY2(!addView.isEmpty(), "addView() not found");
    QVERIFY2(!addView.contains(QStringLiteral("newLatte::OriginalView(")) && !addView.contains(QStringLiteral("newLatte::ClonedView(")),
             "addView must not construct views inline; it routes through the view factory");
    QVERIFY2(addView.contains(QStringLiteral("viewFactory()->createView(")),
             "addView must create views via viewFactory()->createView()");

    const QString factory = stripped(functionBody(readRepoFile(QStringLiteral("app/layout/realviewfactory.cpp")),
                                                  QStringLiteral("Latte::View *RealViewFactory::createView(GenericLayout *layout, const AddViewRequest &request)")));
    QVERIFY2(factory.contains(QStringLiteral("layout->registerLatteView(")), "factory must register the view (store-before-wire)");
    QVERIFY2(factory.contains(QStringLiteral("->setupWaylandLayerShell();")) && factory.contains(QStringLiteral("->show();")),
             "factory must wire the view (layer shell + show)");
}

void SourceGuardTest::realViewFactory_initsViewBeforeSettingContainment()
{
    // Before libplasma 6.5 org.kde.plasma.plasmoid is not a module on disk. libplasma registers
    // its types the first time AppletQuickItem::itemForApplet() runs, and View::init() is what
    // reaches it. setContainment() emits containmentChanged, which creates the Indicator, and
    // the Indicator loads QML that imports org.kde.plasma.plasmoid. Swap the two calls and the
    // indicator QML is compiled before the types exist: it fails to load on those libplasma
    // releases and on nothing newer, so a build against a newer libplasma never shows it.
    const QString factory = stripped(functionBody(readRepoFile(QStringLiteral("app/layout/realviewfactory.cpp")),
                                                  QStringLiteral("Latte::View *RealViewFactory::createView(GenericLayout *layout, const AddViewRequest &request)")));
    QVERIFY2(!factory.isEmpty(), "RealViewFactory::createView() not found");

    const int init = factory.indexOf(QStringLiteral("latteView->init(containment);"));
    const int setContainment = factory.indexOf(QStringLiteral("latteView->setContainment(containment);"));
    QVERIFY2(init != -1, "the factory must call latteView->init(containment)");
    QVERIFY2(setContainment != -1, "the factory must call latteView->setContainment(containment)");
    QVERIFY2(init < setContainment,
             "latteView->init(containment) must come before latteView->setContainment(containment): init() makes libplasma register org.kde.plasma.plasmoid, which the indicator QML that setContainment() loads imports");
}

void SourceGuardTest::contextMenuLayer_mousePress_hitTestsThroughTheNullSafeHelper()
{
    // AppletQuickItem::itemForApplet() answers nullptr for an applet that is being removed, and
    // the fallback branch of mousePressEvent used to call contains() on that item before
    // checking it, so a right click mid-removal crashed the dock. itemContainsPosition() treats
    // a missing item as a miss; a direct ai->contains() brings the crash back.
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/declarativeimports/contextmenulayerquickitem.cpp")),
                                            QStringLiteral("void ContextMenuLayerQuickItem::mousePressEvent(QMouseEvent *event)")));
    QVERIFY2(!s.isEmpty(), "ContextMenuLayerQuickItem::mousePressEvent() not found");
    QVERIFY2(s.contains(QStringLiteral("itemContainsPosition(ai,this,event->position())")),
             "mousePressEvent must hit-test the applet item through itemContainsPosition()");
    QVERIFY2(!s.contains(QStringLiteral("ai->contains(")),
             "mousePressEvent must not call contains() on the applet item directly: itemForApplet() can return null");
}

void SourceGuardTest::contextMenuLayer_appletMenu_addsContainmentActionsDirectly()
{
    // menuAction()->menu() is the menu itself, so the old code that "copied the containment menu's
    // actions into desktopMenu" re-added desktopMenu's own actions to desktopMenu and tacked a
    // second separator on the end. The raw body is searched because part of that block was
    // commented out and the comment is what made the loop look meaningful.
    const QString body = functionBody(readRepoFile(QStringLiteral("app/declarativeimports/contextmenulayerquickitem.cpp")),
                                      QStringLiteral("void ContextMenuLayerQuickItem::addAppletActions(QMenu *desktopMenu, Plasma::Applet *applet, QEvent *event)"));
    const QString s = stripped(body);
    QVERIFY2(!s.isEmpty(), "ContextMenuLayerQuickItem::addAppletActions() not found");
    QVERIFY2(s.contains(QStringLiteral("addContainmentActions(desktopMenu,event)")),
             "containment actions must be added to desktopMenu directly");
    QVERIFY2(!body.contains(QStringLiteral("menuAction()")) && !body.contains(QStringLiteral("containmentAction")),
             "desktopMenu->menuAction() aliases desktopMenu itself; do not route the containment actions through it");
    QCOMPARE(s.count(QStringLiteral("desktopMenu->addSeparator()")), 1);
    QVERIFY2(s.contains(QStringLiteral("desktopMenu->setTitle(i18nc(")),
             "the menu keeps its containment title, which is its accessible name");
}

void SourceGuardTest::commentedOutBlocks_stayDeleted_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("needle");

    const QString ctx = QStringLiteral("app/declarativeimports/contextmenulayerquickitem.cpp");
    QTest::newRow("contextmenu qDebug markers") << ctx << QStringLiteral("//qDebug");
    QTest::newRow("contextmenu single-action copy") << ctx << QStringLiteral("/*if (plugin->contextualActions()");
    QTest::newRow("contextmenu oxygen polish loop") << ctx << QStringLiteral("act->menu()->setAttribute");
    QTest::newRow("view deprecated connect") << QStringLiteral("app/view/view.cpp") << QStringLiteral("Deprecated because with Plasma 5.19.3");
    QTest::newRow("visibilitymanager hiding events") << QStringLiteral("app/view/visibilitymanager.cpp") << QStringLiteral("m_blockHidingEvents.contains(Q_FUNC_INFO)");
    QTest::newRow("manager message box") << QStringLiteral("app/layouts/manager.cpp") << QStringLiteral("createKMessageBox");
    QTest::newRow("manager startup warning") << QStringLiteral("app/layouts/manager.cpp") << QStringLiteral("Multiple Layouts Startup Warning");
    QTest::newRow("widgetexplorer qt5.9 timer") << QStringLiteral("app/view/settings/widgetexplorerview.cpp") << QStringLiteral("qt5.9");
    QTest::newRow("menu add widgets action") << QStringLiteral("containmentactions/contextmenu/menu.cpp") << QStringLiteral("m_addWidgetsAction");
    QTest::newRow("menu widget explorer toggle") << QStringLiteral("containmentactions/contextmenu/menu.cpp") << QStringLiteral("toggleWidgetExplorer");
    QTest::newRow("layoutscontroller screen dump") << QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp") << QStringLiteral("NO REMOVABLE EXP SCREEN");
}

void SourceGuardTest::commentedOutBlocks_stayDeleted()
{
    // Raw file text on purpose: these blocks were inside comments, so a comment-stripped read
    // would never see them.
    QFETCH(QString, file);
    QFETCH(QString, needle);
    const QString src = readRepoFile(file);
    QVERIFY2(!src.isEmpty(), qPrintable(file + QStringLiteral(" not readable")));
    QVERIFY2(!src.contains(needle), qPrintable(file + QStringLiteral(" still contains commented-out code: ") + needle));
}

void SourceGuardTest::synchronizer_runningActivities_usesStatesCache()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("QStringList Synchronizer::runningActivities()")));
    QVERIFY2(!s.isEmpty(), "Synchronizer::runningActivities() not found");
    QVERIFY2(s.contains(QStringLiteral("m_activityStates.runningActivities()")),
             "runningActivities must read through the memoizing cache");
    QVERIFY2(!s.contains(QStringLiteral("ActivitiesInfo::runningActivities()")),
             "runningActivities must not re-query the activity manager directly");
}

void SourceGuardTest::synchronizer_syncMultipleLayouts_invalidatesStatesCacheOnce()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("void Synchronizer::syncMultipleLayoutsToActivities(QStringList preloadedLayouts)")));
    QVERIFY2(!s.isEmpty(), "syncMultipleLayoutsToActivities() not found");
    QVERIFY2(s.contains(QStringLiteral("m_activityStates.invalidate();")),
             "each sync must refresh the activity-states cache exactly once");
}

void SourceGuardTest::synchronizer_syncMultipleLayouts_activatesThroughActivateLayout()
{
    // The activation steps live in activateLayout(), where a test can drive them. A copy
    // written back into the sync loop would leave the tested function unused.
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("void Synchronizer::syncMultipleLayoutsToActivities(QStringList preloadedLayouts)")));
    QVERIFY2(!s.isEmpty(), "syncMultipleLayoutsToActivities() not found");
    QVERIFY2(s.contains(QStringLiteral("activateLayout(")),
             "the sync must activate layouts through activateLayout()");
    QVERIFY2(!s.contains(QStringLiteral("importToCorona(")),
             "the sync must not import containments itself");
    QVERIFY2(!s.contains(QStringLiteral("initContainments(")),
             "the sync must not run the activation steps itself");
}

void SourceGuardTest::synchronizer_activateLayout_keepsTheStartupOrder()
{
    // Nothing a test can observe tells a reordering apart, and the order is what keeps a layout
    // from connecting to the corona before its containments exist.
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("CentralLayout *Synchronizer::activateLayout(const QString &layoutName, bool importContainments)")));
    QVERIFY2(!s.isEmpty(), "activateLayout() not found");

    const QStringList steps{QStringLiteral("setCorona("), QStringLiteral("importToCorona("), QStringLiteral("initCorona("),
                            QStringLiteral("addLayout("), QStringLiteral("initContainments(")};
    int previous = -1;

    for (const QString &step : steps) {
        const int at = s.indexOf(step);
        QVERIFY2(at >= 0, qPrintable(QStringLiteral("activateLayout must call %1").arg(step)));
        QVERIFY2(at > previous, qPrintable(QStringLiteral("%1 is out of order in activateLayout").arg(step)));
        previous = at;
    }
}

void SourceGuardTest::statesCache_refresh_callsFetchUnconditionally()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/data/activitystatescache.h")),
                                            QStringLiteral("void refresh()")));
    QVERIFY2(!s.isEmpty(), "StatesCache::refresh() not found");
    QVERIFY2(s.contains(QStringLiteral("=m_fetch();")),
             "refresh must take whatever the fetch callback returns");
    QVERIFY2(!s.contains(QStringLiteral("m_fetch?")),
             "an empty fetch callback must not read as 'the activity manager did not answer'");
    QVERIFY2(!s.contains(QStringLiteral("value_or(")),
             "refresh stores the fetched records only when there are some; no fallback value");
}

void SourceGuardTest::waylandInterface_windowFor_usesIndexFastPath()
{
    const QString src = readRepoFile(QStringLiteral("app/wm/waylandinterface.cpp"));

    const QString wf = stripped(functionBody(src,
                                             QStringLiteral("KWayland::Client::PlasmaWindow *WaylandInterface::windowFor(WindowId wid)")));
    QVERIFY2(!wf.isEmpty(), "windowFor() not found");
    QVERIFY2(wf.contains(QStringLiteral("m_windowIndex.lookup(wid)")),
             "windowFor must consult the id index before scanning");

    const QString track = stripped(functionBody(src,
                                                QStringLiteral("void WaylandInterface::trackWindow(KWayland::Client::PlasmaWindow *w)")));
    QVERIFY2(!track.isEmpty(), "trackWindow() not found");
    QVERIFY2(track.contains(QStringLiteral("m_windowIndex.insert(idFor(w),w);")),
             "trackWindow must index the window");

    const QString untrack = stripped(functionBody(src,
                                                  QStringLiteral("void WaylandInterface::untrackWindow(KWayland::Client::PlasmaWindow *w)")));
    QVERIFY2(!untrack.isEmpty(), "untrackWindow() not found");
    QVERIFY2(untrack.contains(QStringLiteral("m_windowIndex.remove(idFor(w));")),
             "untrackWindow must drop the window from the index");
}

void SourceGuardTest::waylandInterface_windowActions_shareShownWindowFor()
{
    const QString src = readRepoFile(QStringLiteral("app/wm/waylandinterface.cpp"));

    struct Site
    {
        const char *signature;
        const char *ability;
    };
    const Site sites[] = {
        {"bool WaylandInterface::windowCanBeDragged(WindowId wid)", "->isMovable()"},
        {"bool WaylandInterface::windowCanBeMaximized(WindowId wid)", "->isMaximizeable()"},
        {"void WaylandInterface::requestMoveWindow(WindowId wid, QPoint from)", "->isMovable()"},
        {"void WaylandInterface::requestToggleMaximized(WindowId wid)", "->isMaximizeable()"},
    };

    for (const Site &site : sites) {
        const QString sig = QString::fromLatin1(site.signature);
        const QString body = stripped(functionBody(src, sig));
        QVERIFY2(!body.isEmpty(), qPrintable(sig + QStringLiteral(" not found")));
        QVERIFY2(body.contains(QStringLiteral("shownWindowFor(wid)")),
                 qPrintable(sig + QStringLiteral(" must resolve the window through shownWindowFor")));
        for (const QString &forbidden : {QStringLiteral("inCurrentDesktopActivity("), QStringLiteral("isValidWindow("), QStringLiteral("requestInfo(")}) {
            QVERIFY2(!body.contains(forbidden),
                     qPrintable(sig + QStringLiteral(" repeats the eligibility rule via ") + forbidden));
        }
        QVERIFY2(body.contains(QString::fromLatin1(site.ability)),
                 qPrintable(sig + QStringLiteral(" must ask the window for ") + QString::fromLatin1(site.ability)));
    }

    const QString helper = stripped(functionBody(src,
                                                 QStringLiteral("KWayland::Client::PlasmaWindow *WaylandInterface::shownWindowFor(WindowId wid)")));
    QVERIFY2(!helper.isEmpty(), "shownWindowFor() not found");
    QVERIFY2(helper.contains(QStringLiteral("isShownInCurrentDesktopActivity(requestInfo(wid))")),
             "shownWindowFor must apply the shared shown-window rule to the window's info");

    const QString minimize = stripped(functionBody(src, QStringLiteral("void WaylandInterface::requestToggleMinimized(WindowId wid)")));
    QVERIFY2(!minimize.isEmpty(), "requestToggleMinimized() not found");
    QVERIFY2(!minimize.contains(QStringLiteral("shownWindowFor(")),
             "minimize must keep accepting a minimized window, or it cannot restore one");
    QVERIFY2(minimize.contains(QStringLiteral("inCurrentDesktopActivity(wInfo)")),
             "requestToggleMinimized must keep its own desktop/activity check");
}

void SourceGuardTest::genericLayout_viewTransitions_useTransitionHelpers()
{
    const QString src = readRepoFile(QStringLiteral("app/layout/genericlayout.cpp"));

    const QString dc = stripped(functionBody(src, QStringLiteral("void GenericLayout::destroyedChanged(bool destroyed)")));
    QVERIFY2(!dc.isEmpty(), "destroyedChanged() not found");
    QVERIFY2(dc.contains(QStringLiteral("ViewContainerTransition::moveBetween(m_latteViews,m_waitingLatteViews")),
             "destroyedChanged must move active->waiting via the transition helper");
    QVERIFY2(dc.contains(QStringLiteral("ViewContainerTransition::moveBetween(m_waitingLatteViews,m_latteViews")),
             "destroyedChanged must move waiting->active via the transition helper");

    const QString cd = stripped(functionBody(src, QStringLiteral("void GenericLayout::containmentDestroyed(QObject *cont)")));
    QVERIFY2(!cd.isEmpty(), "containmentDestroyed() not found");
    QVERIFY2(cd.contains(QStringLiteral("ViewContainerTransition::takeFromEither(m_latteViews,m_waitingLatteViews,containment)")),
             "containmentDestroyed must take from either map via the transition helper");
}

void SourceGuardTest::genericLayout_viewFactoryIsOneUnownedHandle()
{
    // The layout used to carry a raw factory pointer next to a hand-written ownership bool, and
    // deleted through that pointer in two places -- so handing viewFactory()'s own answer back to
    // setViewFactory() freed the default and then stored the freed address. Holding the default
    // by value instead leaves no ownership question to answer. Nothing a test can call sees the
    // difference: both shapes hand out the same pointers, so it is pinned here.
    const QString h = stripped(readRepoFile(QStringLiteral("app/layout/genericlayout.h")));
    QVERIFY2(!h.isEmpty(), "genericlayout.h is unreadable");
    QVERIFY2(!h.contains(QStringLiteral("boolm_ownsViewFactory")),
             "genericlayout.h must not track factory ownership by hand");

    const QString cpp = stripped(withoutComments(readRepoFile(QStringLiteral("app/layout/genericlayout.cpp"))));
    QVERIFY2(!cpp.isEmpty(), "genericlayout.cpp is unreadable");
    QVERIFY2(!cpp.contains(QStringLiteral("deletem_viewFactory")),
             "the layout must not delete a factory it also hands out to callers");
}

void SourceGuardTest::genericLayout_containmentsHandsOutAReference()
{
    // containments() returned the address of the by-value m_containments member: a pointer that
    // can never be null and that every caller dereferenced on the spot. A const reference says
    // the same thing without the ceremony. This has to be source text -- returning by value
    // would bind to the same `const QList &` at every call site and pass any assertion a test
    // could write, while silently copying the list.
    const QString h = stripped(readRepoFile(QStringLiteral("app/layout/genericlayout.h")));
    QVERIFY2(!h.isEmpty(), "genericlayout.h is unreadable");
    QVERIFY2(h.contains(QStringLiteral("constQList<Plasma::Containment*>&containments()const;")),
             "genericlayout.h must declare containments() as a const reference");

    const QString cpp = stripped(withoutComments(readRepoFile(QStringLiteral("app/layout/genericlayout.cpp"))));
    QVERIFY2(!cpp.isEmpty(), "genericlayout.cpp is unreadable");
    QVERIFY2(!cpp.contains(QStringLiteral("return&m_containments;")),
             "containments() must not hand out the address of the internal list");
}

void SourceGuardTest::positioner_dropsDeadAvailableRegionMember()
{
    const QString h = readRepoFile(QStringLiteral("app/view/positioner.h"));
    const QString cpp = readRepoFile(QStringLiteral("app/view/positioner.cpp"));
    QVERIFY2(!h.isEmpty() && !cpp.isEmpty(), "positioner sources not found");
    QVERIFY2(!h.contains(QStringLiteral("m_lastAvailableScreenRegion")),
             "the dead m_lastAvailableScreenRegion member must be removed from the header");
    QVERIFY2(!cpp.contains(QStringLiteral("m_lastAvailableScreenRegion")),
             "the dead m_lastAvailableScreenRegion write must be removed from positioner.cpp");
}

void SourceGuardTest::hashLookupsAvoidKeysContains()
{
    const QString bg = readRepoFile(QStringLiteral("app/plasma/extended/backgroundcache.cpp"));
    QVERIFY2(!bg.isEmpty(), "backgroundcache.cpp not found");
    QVERIFY2(!bg.contains(QStringLiteral("keys().contains(")),
             "backgroundcache.cpp must use contains(), not the allocating keys().contains()");
    const QString gl = readRepoFile(QStringLiteral("app/layout/genericlayout.cpp"));
    QVERIFY2(!gl.isEmpty(), "genericlayout.cpp not found");
    QVERIFY2(!gl.contains(QStringLiteral("keys().contains(")),
             "genericlayout.cpp must use contains(), not keys().contains()");
}

void SourceGuardTest::positioner_geometryMethodsDelegateToPureUnit()
{
    const QString cpp = readRepoFile(QStringLiteral("app/view/positioner.cpp"));
    QVERIFY2(!cpp.isEmpty(), "positioner.cpp not found");

    // updatePosition must call dockPosition
    const QString updatePos = stripped(functionBody(cpp, QStringLiteral("void Positioner::updatePosition")));
    QVERIFY2(updatePos.contains(QStringLiteral("PositionerGeometry::dockPosition(")),
             "updatePosition must delegate to PositionerGeometry::dockPosition");

    // resizeWindow must call windowSize
    const QString resize = stripped(functionBody(cpp, QStringLiteral("void Positioner::resizeWindow")));
    QVERIFY2(resize.contains(QStringLiteral("PositionerGeometry::windowSize(")),
             "resizeWindow must delegate to PositionerGeometry::windowSize");

    // maximumNormalGeometry must call the pure function
    const QString maxNorm = stripped(functionBody(cpp, QStringLiteral("QRect Positioner::maximumNormalGeometry")));
    QVERIFY2(maxNorm.contains(QStringLiteral("PositionerGeometry::maximumNormalGeometry(")),
             "maximumNormalGeometry must delegate to PositionerGeometry::maximumNormalGeometry");

    // updateCanvasGeometry must call canvasGeometry
    const QString canvas = stripped(functionBody(cpp, QStringLiteral("void Positioner::updateCanvasGeometry")));
    QVERIFY2(canvas.contains(QStringLiteral("PositionerGeometry::canvasGeometry(")),
             "updateCanvasGeometry must delegate to PositionerGeometry::canvasGeometry");

    // slideLocation must call slideEdge (via static_cast of PositionerGeometry::slideEdge)
    const QString slide = stripped(functionBody(cpp, QStringLiteral("WindowSystem::AbstractWindowInterface::Slide Positioner::slideLocation")));
    QVERIFY2(slide.contains(QStringLiteral("PositionerGeometry::slideEdge(")),
             "slideLocation must delegate to PositionerGeometry::slideEdge");

    // validateTopBottomBorders must call forcedBorders
    const QString borders = stripped(functionBody(cpp, QStringLiteral("void Positioner::validateTopBottomBorders")));
    QVERIFY2(borders.contains(QStringLiteral("PositionerGeometry::forcedBorders(")),
             "validateTopBottomBorders must delegate to PositionerGeometry::forcedBorders");
}

void SourceGuardTest::synchronizer_freeActivities_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("QStringList Synchronizer::freeActivities()")));
    QVERIFY2(!s.isEmpty(), "freeActivities() not found");
    QVERIFY2(s.contains(QStringLiteral("ActivitySetAlgebra::freeActivities(activities(),m_assignedLayouts.keys())")),
             "freeActivities must delegate to ActivitySetAlgebra::freeActivities");
}

void SourceGuardTest::synchronizer_freeRunningActivities_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("QStringList Synchronizer::freeRunningActivities()")));
    QVERIFY2(!s.isEmpty(), "freeRunningActivities() not found");
    QVERIFY2(s.contains(QStringLiteral("ActivitySetAlgebra::freeRunningActivities(runningActivities(),m_assignedLayouts.keys())")),
             "freeRunningActivities must delegate to ActivitySetAlgebra::freeRunningActivities");
}

void SourceGuardTest::synchronizer_validActivities_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("QStringList Synchronizer::validActivities(const QStringList &layoutActivities)")));
    QVERIFY2(!s.isEmpty(), "validActivities() not found");
    QVERIFY2(s.contains(QStringLiteral("ActivitySetAlgebra::validActivities(layoutActivities,activities())")),
             "validActivities must delegate to ActivitySetAlgebra::validActivities");
}

void SourceGuardTest::view_activities_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/view/view.cpp")),
                                            QStringLiteral("QStringList View::activities() const")));
    QVERIFY2(!s.isEmpty(), "View::activities() not found");
    QVERIFY2(s.contains(QStringLiteral("ActivitySetAlgebra::validActivities(m_activities,m_corona->activitiesConsumer()->activities())")),
             "View::activities must delegate to ActivitySetAlgebra::validActivities");
}

void SourceGuardTest::iconItem_setSource_routesThroughClassifier()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("declarativeimports/core/iconitem.cpp")),
                                            QStringLiteral("void IconItem::setSource(const QVariant &source)")));
    QVERIFY2(!s.isEmpty(), "setSource() not found");
    QVERIFY2(s.contains(QStringLiteral("IconSourceClassifier::classify(")),
             "setSource must route through IconSourceClassifier::classify()");
    QVERIFY2(s.contains(QStringLiteral("IconSourceClassifier::sourceName(")),
             "setSource must derive the source string via IconSourceClassifier::sourceName()");
}

void SourceGuardTest::iconItem_setLastValidSourceName_usesFilter()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("declarativeimports/core/iconitem.cpp")),
                                            QStringLiteral("void IconItem::setLastValidSourceName(QString name)")));
    QVERIFY2(!s.isEmpty(), "setLastValidSourceName() not found");
    QVERIFY2(s.contains(QStringLiteral("IconSourceClassifier::isFilteredSourceName(")),
             "setLastValidSourceName must delegate the empty/executable guard to IconSourceClassifier::isFilteredSourceName()");
    QVERIFY2(!s.contains(QStringLiteral("application-x-executable")),
             "setLastValidSourceName must not inline the application-x-executable literal");
}

void SourceGuardTest::iconItem_isValid_delegatesToClassifier()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("declarativeimports/core/iconitem.cpp")),
                                            QStringLiteral("bool IconItem::isValid() const")));
    QVERIFY2(!s.isEmpty(), "isValid() not found");
    QVERIFY2(s.contains(QStringLiteral("IconSourceClassifier::isValid(")),
             "isValid must delegate to IconSourceClassifier::isValid()");
}

void SourceGuardTest::layoutsController_uniqueLayoutName_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                            QStringLiteral("QString Layouts::uniqueLayoutName(")));
    QVERIFY2(!s.isEmpty(), "uniqueLayoutName() not found");
    QVERIFY2(s.contains(QStringLiteral("Settings::uniqueName(")),
             "uniqueLayoutName must delegate to Settings::uniqueName()");
}

void SourceGuardTest::synchronizer_layoutPath_resolvesThroughTheImporter()
{
    // layoutPath is private and only reachable by loading a layout in a full Corona, so the
    // escape check is pinned by what the body calls: the importer's checked lookup, not the
    // raw path builder.
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/synchronizer.cpp")),
                                            QStringLiteral("QString Synchronizer::layoutPath(")));
    QVERIFY2(!s.isEmpty(), "Synchronizer::layoutPath() not found");
    QVERIFY2(s.contains(QStringLiteral("Importer::existingLayoutFilePath(")),
             "layoutPath must resolve through Importer::existingLayoutFilePath()");
    QVERIFY2(!s.contains(QStringLiteral("layoutUserFilePath(")),
             "layoutPath must not build the path itself: a name with a separator would leave the layouts dir");
}

void SourceGuardTest::layoutsController_rowForId_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                            QStringLiteral("int Layouts::rowForId(")));
    QVERIFY2(!s.isEmpty(), "Layouts::rowForId() not found");
    QVERIFY2(s.contains(QStringLiteral("Settings::rowForValue(")),
             "Layouts::rowForId must delegate to Settings::rowForValue()");
}

void SourceGuardTest::layoutsController_rowForName_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                            QStringLiteral("int Layouts::rowForName(")));
    QVERIFY2(!s.isEmpty(), "Layouts::rowForName() not found");
    QVERIFY2(s.contains(QStringLiteral("Settings::rowForValue(")),
             "Layouts::rowForName must delegate to Settings::rowForValue()");
}

void SourceGuardTest::viewsController_uniqueViewName_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/viewsdialog/viewscontroller.cpp")),
                                            QStringLiteral("QString Views::uniqueViewName(")));
    QVERIFY2(!s.isEmpty(), "Views::uniqueViewName() not found");
    QVERIFY2(s.contains(QStringLiteral("Settings::uniqueName(")),
             "uniqueViewName must delegate to Settings::uniqueName()");
}

void SourceGuardTest::settingsControllers_listenToTheBaseRowSignals()
{
    // Neither controller can be built without the whole dialog, so the connect lines are pinned
    // textually. A model that redeclares rowsInserted()/rowsRemoved() hides the base signals, and
    // the same connect expression then means two different things in the two controllers.
    struct Case
    {
        const char *file;
        const char *ctor;
        const char *model;
    };
    const Case cases[] = {
        {"app/settings/viewsdialog/viewscontroller.cpp", "Views::Views(Settings::Handler::ViewsHandler *parent)", "Views"},
        {"app/settings/settingsdialog/layoutscontroller.cpp", "Layouts::Layouts(Settings::Handler::TabLayouts *parent)", "Layouts"}};

    for (const Case &c : cases) {
        const QString name = QString::fromLatin1(c.model);
        const QString s = stripped(functionBody(readRepoFile(QString::fromLatin1(c.file)), QString::fromLatin1(c.ctor)));
        QVERIFY2(!s.isEmpty(), c.ctor);
        QVERIFY2(s.contains(QStringLiteral("loadConfig(")), "constructor body not reached past the init list");
        QVERIFY2(s.contains(QStringLiteral("&QAbstractItemModel::rowsInserted")), c.file);
        QVERIFY2(s.contains(QStringLiteral("&QAbstractItemModel::rowsRemoved")), c.file);
        QVERIFY2(s.contains(QStringLiteral("&Model::%1::originalDataChanged").arg(name)), c.file);
        QVERIFY2(!s.contains(QStringLiteral("&Model::%1::rowsInserted").arg(name)), c.file);
        QVERIFY2(!s.contains(QStringLiteral("&Model::%1::rowsRemoved").arg(name)), c.file);
    }
}

void SourceGuardTest::viewsController_rowForId_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/viewsdialog/viewscontroller.cpp")),
                                            QStringLiteral("int Views::rowForId(")));
    QVERIFY2(!s.isEmpty(), "Views::rowForId() not found");
    QVERIFY2(s.contains(QStringLiteral("Settings::rowForValue(")),
             "Views::rowForId must delegate to Settings::rowForValue()");
}

void SourceGuardTest::viewsController_pasteSelectedViews_delegatesToHelper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/viewsdialog/viewscontroller.cpp")),
                                            QStringLiteral("void Views::pasteSelectedViews()")));
    QVERIFY2(!s.isEmpty(), "pasteSelectedViews() not found");
    QVERIFY2(s.contains(QStringLiteral("Settings::pasteSkipsView(")),
             "pasteSelectedViews must delegate the skip-decision to Settings::pasteSkipsView()");
}

void SourceGuardTest::storage_newUniqueIdsFile_delegatesToRemapper()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/storage.cpp")),
                                            QStringLiteral("QString Storage::newUniqueIdsFile(")));
    QVERIFY2(!s.isEmpty(), "newUniqueIdsFile() not found");
    // The assignment algorithm was moved to StorageIdRemapper::remap; the adapter
    // must call through it rather than inline the old loops.
    QVERIFY2(s.contains(QStringLiteral("StorageIdRemapper::remap(")),
             "newUniqueIdsFile must delegate id assignment to StorageIdRemapper::remap()");
    // The old inline assignment loops and 2-cycle fix must not remain.
    QVERIFY2(!s.contains(QStringLiteral("availableId(allIds,assignedIds,12)")),
             "newUniqueIdsFile must not still contain the old inline containment availableId call");
    QVERIFY2(!s.contains(QStringLiteral("PROBLEMAPPEARED")),
             "newUniqueIdsFile must not still contain the old inline PROBLEM APPEARED 2-cycle fix");
}

void SourceGuardTest::windowstracker_predicatesDelegate()
{
    const QString src = readRepoFile(QStringLiteral("app/wm/tracker/windowstracker.cpp"));

    const QString intersectsBody = functionBody(src, QStringLiteral("Windows::intersects"));
    QVERIFY2(intersectsBody.contains(QStringLiteral("WindowTrackingPredicates::")),
             "intersects must delegate to WindowTrackingPredicates");

    const QString isActiveBody = functionBody(src, QStringLiteral("Windows::isActive"));
    QVERIFY2(isActiveBody.contains(QStringLiteral("WindowTrackingPredicates::")),
             "isActive must delegate to WindowTrackingPredicates");

    const QString isActiveScreenBody = functionBody(src, QStringLiteral("Windows::isActiveInViewScreen"));
    QVERIFY2(isActiveScreenBody.contains(QStringLiteral("WindowTrackingPredicates::")),
             "isActiveInViewScreen must delegate to WindowTrackingPredicates");

    const QString isMaxScreenBody = functionBody(src, QStringLiteral("Windows::isMaximizedInViewScreen"));
    QVERIFY2(isMaxScreenBody.contains(QStringLiteral("WindowTrackingPredicates::")),
             "isMaximizedInViewScreen must delegate to WindowTrackingPredicates");
}

// The fork is Wayland-only, so a KWindowSystem::isPlatformX11() branch can never run. Three
// bodies keep theirs on purpose: VisibilityManager::hide()/show() and Effects::updateMask() are
// invoked from QML, and InfoView::setOnActivities stands in for a Wayland implementation nobody
// has written. Whoever removes one of them tightens this list.
void SourceGuardTest::x11BranchesAreGone()
{
    const QString x11 = QStringLiteral("isPlatformX11");
    const QStringList sources = sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.cpp")) + sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.h"));
    QVERIFY2(sources.size() > 100, "no app sources found");

    const QString visibilityPath = QStringLiteral("app/view/visibilitymanager.cpp");
    const QString effectsPath = QStringLiteral("app/view/effects.cpp");
    const QString infoPath = QStringLiteral("app/infoview.cpp");

    for (const QString &abs : sources) {
        const QString rel = relativeToRepo(abs);
        const QString src = withoutComments(readFile(abs));

        if (rel == visibilityPath || rel == effectsPath) {
            QStringList bodies;
            if (rel == visibilityPath) {
                bodies << functionBody(src, QStringLiteral("void VisibilityManager::hide()"))
                       << functionBody(src, QStringLiteral("void VisibilityManager::show()"));
            } else {
                bodies << functionBody(src, QStringLiteral("void Effects::updateMask()"));
            }

            int inBodies = 0;
            for (const QString &body : bodies) {
                QVERIFY2(!body.isEmpty(), qPrintable(QStringLiteral("%1: an exempt body moved, update the list").arg(rel)));
                inBodies += body.count(x11);
            }
            QVERIFY2(src.count(x11) == inBodies,
                     qPrintable(QStringLiteral("%1 reads isPlatformX11 outside hide()/show()/updateMask()").arg(rel)));
        } else {
            QVERIFY2(!src.contains(x11), qPrintable(QStringLiteral("%1 reads isPlatformX11").arg(rel)));
        }

        if (rel != infoPath) {
            QVERIFY2(!src.contains(QStringLiteral("KX11Extras")), qPrintable(QStringLiteral("%1 uses KX11Extras").arg(rel)));
        }
        QVERIFY2(!src.contains(QStringLiteral("scaledForGlobalScale")),
                 qPrintable(QStringLiteral("%1 uses scaledForGlobalScale").arg(rel)));
    }

    const QString wmHeader = withoutComments(readRepoFile(QStringLiteral("app/wm/abstractwindowinterface.h")));
    QVERIFY2(!wmHeader.isEmpty(), "abstractwindowinterface.h is unreadable");
    QVERIFY2(!wmHeader.contains(QStringLiteral("setInputMask")), "nothing calls AbstractWindowInterface::setInputMask any more");
    QVERIFY2(!wmHeader.contains(QStringLiteral("isKWinRunning")), "nothing calls AbstractWindowInterface::isKWinRunning any more");
}

void SourceGuardTest::windowsTracker_updateExtraViewHints_delegatesToBucketing()
{
    const QString src = functionBody(readRepoFile(QStringLiteral("app/wm/tracker/windowstracker.cpp")),
                                     QStringLiteral("void Windows::updateExtraViewHints()"));
    QVERIFY2(src.contains(QStringLiteral("ExtraViewHints::bucketHorizontalTouchingBusyVertical(")),
             "updateExtraViewHints must delegate to ExtraViewHints::bucketHorizontalTouchingBusyVertical");
}

void SourceGuardTest::windowsTracker_updateHintsForView_delegatesToScan()
{
    const QString body = functionBody(readRepoFile(QStringLiteral("app/wm/tracker/windowstracker.cpp")),
                                      QStringLiteral("void Windows::updateHints(Latte::View *view)"));
    QVERIFY2(!body.isEmpty(), "updateHints(Latte::View *) not found");
    QVERIFY2(!body.contains(QStringLiteral("m_layouts")), "read the layout overload instead of the view one");
    QVERIFY2(body.contains(QStringLiteral("scanWindowsForView(")), "updateHints must delegate the window scan to scanWindowsForView");
    QVERIFY2(body.contains(QStringLiteral("hintsFor(")), "updateHints must derive the hints with hintsFor");
    QVERIFY2(body.contains(QStringLiteral("touchingSchemeWindow(")), "updateHints must pick the touching scheme window with touchingSchemeWindow");
    QCOMPARE(body.count(QStringLiteral("setTouchingWindowScheme(")), 1);
    QVERIFY2(!body.contains(QStringLiteral("foundActive")), "the per-flag locals belong to the scan result now");

    //! the facts carry the raw window state, the validity-checking isActive() is a different test
    QVERIFY2(!body.contains(QStringLiteral("isActive(winfo)")), "facts.active must be winfo.isActive(), not Windows::isActive(winfo)");

    //! cleanup must still run before the active-group pass reads m_windows
    const int cleanup = body.indexOf(QStringLiteral("cleanupFaultyWindows()"));
    const int groupPass = body.indexOf(QStringLiteral("m_windows["));
    QVERIFY2(cleanup >= 0, "updateHints must still clean up faulty windows");
    QVERIFY2(groupPass >= 0, "the active-group pass must still read m_windows");
    QVERIFY2(cleanup < groupPass, "faulty windows must be cleaned up before the active-group pass");
}

void SourceGuardTest::abstractWindowInterface_classifiersDelegate()
{
    const QString file = readRepoFile(QStringLiteral("app/wm/abstractwindowinterface.cpp"));

    const QString isIgnoredBody = functionBody(file, QStringLiteral("AbstractWindowInterface::isIgnored"));
    QVERIFY2(isIgnoredBody.contains(QStringLiteral("WindowTrackingPredicates::")),
             "isIgnored must delegate to WindowTrackingPredicates");

    const QString whiteBody = functionBody(file, QStringLiteral("AbstractWindowInterface::isWhitelistedWindow"));
    QVERIFY2(whiteBody.contains(QStringLiteral("WindowTrackingPredicates::")),
             "isWhitelistedWindow must delegate to WindowTrackingPredicates");

    const QString blockedBody = functionBody(file, QStringLiteral("AbstractWindowInterface::hasBlockedTracking"));
    QVERIFY2(blockedBody.contains(QStringLiteral("WindowTrackingPredicates::")),
             "hasBlockedTracking must delegate to WindowTrackingPredicates");

    const QString registerBody = functionBody(file, QStringLiteral("AbstractWindowInterface::registerIgnoredWindow"));
    QVERIFY2(registerBody.contains(QStringLiteral("Q_EMIT windowChanged")),
             "registerIgnoredWindow must still emit windowChanged");
}

void SourceGuardTest::windowsTracker_perEventIterationAvoidsKeysCopy()
{
    const QString file = readRepoFile(QStringLiteral("app/wm/tracker/windowstracker.cpp"));

    // m_views.keys() must no longer appear in the file
    QVERIFY2(!file.contains(QStringLiteral("m_views.keys()")),
             "m_views.keys() must not appear — use cbegin/cend iterators");

    // m_layouts.keys() must also not appear (the layouts loop was de-keyed too)
    QVERIFY2(!file.contains(QStringLiteral("m_layouts.keys()")),
             "m_layouts.keys() must not appear — use cbegin/cend iterators");

    // m_windows.keys() must appear exactly once, inside cleanupFaultyWindows, which
    // legitimately snapshots keys before removing entries during iteration.
    const int count = file.count(QStringLiteral("m_windows.keys()"));
    QVERIFY2(count == 1, "m_windows.keys() must appear exactly once in windowstracker.cpp");
    const QString cleanup = stripped(functionBody(file, QStringLiteral("void Windows::cleanupFaultyWindows()")));
    QVERIFY2(!cleanup.isEmpty(), "cleanupFaultyWindows() not found");
    QVERIFY2(cleanup.contains(QStringLiteral("m_windows.keys()")),
             "m_windows.keys() must be inside cleanupFaultyWindows");
}

void SourceGuardTest::storageValidationDelegatesToValidator()
{
    const QString src = readRepoFile(QStringLiteral("app/layouts/storage.cpp"));
    const QString body = functionBody(src, QStringLiteral("Storage::hasDifferentAppletsWithSameId"));
    QVERIFY2(body.contains(QStringLiteral("StorageValidator::differentAppletsWithSameId")),
             "hasDifferentAppletsWithSameId must delegate to the shared validator");
    QVERIFY2(body.contains(QStringLiteral("modelFromLive")) && body.contains(QStringLiteral("modelFromFile")),
             "hasDifferentAppletsWithSameId must build the model from live or file source");

    const QString orphanSub = functionBody(src, QStringLiteral("Storage::hasOrphanedSubContainments"));
    QVERIFY2(orphanSub.contains(QStringLiteral("StorageValidator::orphanedSubcontainments")),
             "hasOrphanedSubContainments inactive branch must delegate to the shared validator");
    QVERIFY2(orphanSub.contains(QStringLiteral("qobject_cast<Plasma::Applet")),
             "hasOrphanedSubContainments active branch must keep its live parent-walk");
}

void SourceGuardTest::visibilityManager_setViewOnFrontLayer_appliesConfiguredMode()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/view/visibilitymanager.cpp")),
                                            QStringLiteral("void VisibilityManager::setViewOnFrontLayer()")));
    QVERIFY2(!s.isEmpty(), "setViewOnFrontLayer() not found");
    // The front-layer path must hand the view's ACTUAL visibility mode to the window system so
    // layerFor(mode) resolves it -- AlwaysVisible/AutoHide/Dodge* -> LayerTop (above windows),
    // WindowsGoBelow -> LayerBottom. Omitting the mode falls back to the setViewExtraFlags default
    // (Types::WindowsGoBelow), which layerFor maps to LayerBottom, dropping an always-visible dock
    // underneath every window (the reported bug).
    QVERIFY2(s.contains(QStringLiteral("setViewExtraFlags(m_latteView,true,m_mode)")),
             "setViewOnFrontLayer must pass the configured m_mode, not rely on the WindowsGoBelow default");
    QVERIFY2(!s.contains(QStringLiteral("setViewExtraFlags(m_latteView,true);")),
             "setViewOnFrontLayer must not call the 2-arg form that defaults the layer to WindowsGoBelow/LayerBottom");
}

void SourceGuardTest::infoView_showEvent_keepsPopupOnTopLayer()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/infoview.cpp")),
                                            QStringLiteral("void InfoView::showEvent(QShowEvent *ev)")));
    QVERIFY2(!s.isEmpty(), "InfoView::showEvent() not found");
    // setupWaylandIntegration() puts the message popup on LayerTop so it is visible above windows.
    // showEvent must not clobber that with the mode-less setViewExtraFlags(this) whose default
    // (WindowsGoBelow) maps to LayerBottom, hiding the popup behind windows. Pass an explicit
    // above-windows mode instead.
    QVERIFY2(!s.contains(QStringLiteral("setViewExtraFlags(this);")),
             "InfoView::showEvent must not call the mode-less setViewExtraFlags(this) that defaults the popup to LayerBottom");
    QVERIFY2(s.contains(QStringLiteral("setViewExtraFlags(this,true,Latte::Types::AlwaysVisible)")),
             "InfoView::showEvent must keep the popup on the top layer via an explicit above-windows mode");
}

void SourceGuardTest::canvasConfigView_showEvent_staysAboveTheDock()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/view/settings/canvasconfigview.cpp")),
                                            QStringLiteral("void CanvasConfigView::showEvent(QShowEvent *ev)")));
    QVERIFY2(!s.isEmpty(), "CanvasConfigView::showEvent() not found");
    // The edit canvas overlays the dock -- its input region is click-through so events reach the widgets
    // beneath -- so it must sit on the top layer, above the dock. The dock now takes LayerTop in edit mode
    // (setViewOnFrontLayer passes the real mode), so the mode-less setViewExtraFlags(this,true) here,
    // defaulting to WindowsGoBelow -> LayerBottom, would leave the canvas stranded behind the dock.
    QVERIFY2(!s.contains(QStringLiteral("setViewExtraFlags(this,true);")),
             "CanvasConfigView::showEvent must not default the canvas to LayerBottom");
    QVERIFY2(s.contains(QStringLiteral("setViewExtraFlags(this,true,Latte::Types::AlwaysVisible)")),
             "CanvasConfigView::showEvent must keep the canvas on the top layer, above the dock");
}

void SourceGuardTest::iconItem_appliesEffectsThroughTheStaticApi()
{
    const QString s = readRepoFile(QStringLiteral("declarativeimports/core/iconitem.cpp"));
    QVERIFY2(!s.isEmpty(), "iconitem.cpp unreadable");
    // KIconLoader::iconEffect() and KIconEffect::apply() went away in KF 6.5. The static
    // helpers mutate the pixmap in place, so a half-converted call site would compile as
    // a copy that is applied to nothing and silently drop the disabled/active rendering.
    QVERIFY2(!s.contains(QStringLiteral("iconEffect()->apply(")),
             "iconitem.cpp must not use the removed KIconLoader::iconEffect() API");
    QVERIFY2(s.contains(QStringLiteral("KIconEffect::toDisabled(")) && s.contains(QStringLiteral("KIconEffect::toActive(")),
             "iconitem.cpp must still apply the disabled and active icon effects");
}

void SourceGuardTest::tabLayouts_onRawLayoutDropped_reportsAFailedImport()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/tablayoutshandler.cpp")),
                                            QStringLiteral("void TabLayouts::onRawLayoutDropped(const QString &rawLayout)")));
    QVERIFY2(!s.isEmpty(), "TabLayouts::onRawLayoutDropped() not found");
    // addLayoutByText() returns a default-constructed layout when the drop cannot be imported.
    // Announcing that unconditionally produced a green "Layout <b></b> imported successfully".
    QVERIFY2(s.contains(QStringLiteral("importedlayout.isEmpty()")),
             "a failed raw-layout drop must be detected before the success message");
    QVERIFY2(s.contains(QStringLiteral("KMessageWidget::Error")),
             "a failed raw-layout drop must be reported as an error");
}

void SourceGuardTest::settingsHandlerBase_declaresNoDefaultsHooks()
{
    // Only the handlers whose dialog has a Restore Defaults or Reset button own the pair; a page
    // without defaults should not have to answer for them, so the base must not require them.
    const QStringList headers = {
        QStringLiteral("app/settings/generic/generichandler.h"),
        QStringLiteral("app/settings/detailsdialog/detailshandler.h"),
        QStringLiteral("app/settings/viewsdialog/viewshandler.h"),
        QStringLiteral("app/settings/settingsdialog/tablayoutshandler.h"),
        QStringLiteral("app/settings/screensdialog/screenshandler.h")};
    for (const QString &rel : headers) {
        const QString s = stripped(readRepoFile(rel));
        QVERIFY2(!s.isEmpty(), qPrintable(rel + QStringLiteral(" not found")));
        QVERIFY2(!s.contains(QStringLiteral("inDefaultValues")), qPrintable(rel + QStringLiteral(" still declares inDefaultValues")));
        QVERIFY2(!s.contains(QStringLiteral("resetDefaults")), qPrintable(rel + QStringLiteral(" still declares resetDefaults")));
    }

    // The export dialog's Reset button is wired to reset(); its resetDefaults() had no caller.
    // inDefaultValues() stays there, so only the other name is checked.
    const QString exportHeader = stripped(readRepoFile(QStringLiteral("app/settings/exporttemplatedialog/exporttemplatehandler.h")));
    QVERIFY2(!exportHeader.isEmpty(), "exporttemplatehandler.h not found");
    QVERIFY2(!exportHeader.contains(QRegularExpression(QStringLiteral("\\bresetDefaults\\b"))),
             "ExportTemplateHandler still declares resetDefaults");

    // Screens::inDefaultValues() was the negation of hasChangedData() and only fed the removed override.
    const QString modelHeader = stripped(readRepoFile(QStringLiteral("app/settings/screensdialog/screensmodel.h")));
    QVERIFY2(!modelHeader.isEmpty(), "screensmodel.h not found");
    QVERIFY2(!modelHeader.contains(QRegularExpression(QStringLiteral("\\binDefaultValues\\b"))),
             "Screens model still declares inDefaultValues");
}

void SourceGuardTest::tabLayouts_importLayout_reportsARejectedFile()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/tablayoutshandler.cpp")),
                                            QStringLiteral("void TabLayouts::importLayout()")));
    QVERIFY2(!s.isEmpty(), "TabLayouts::importLayout() not found");
    // fileVersion() also returns UnknownFileType and ConfigVersion2 (a full-configuration archive,
    // which the dialog's own *.latterc filter offers). With no final else the dialog closed and
    // nothing happened.
    QVERIFY2(s.contains(QStringLiteral("}else{showInlineMessage(i18nc(\"settings:layoutimportfailed\"")),
             "a file the layout importer rejects must be reported, not dropped silently");
}

void SourceGuardTest::settingsDialog_importFullConfiguration_reportsARejectedFile()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/settingsdialog.cpp")),
                                            QStringLiteral("void SettingsDialog::importFullConfiguration()")));
    QVERIFY2(!s.isEmpty(), "SettingsDialog::importFullConfiguration() not found");
    // A file that is not a full-configuration archive used to close the dialog and do nothing.
    QVERIFY2(s.contains(QStringLiteral("}else{showInlineMessage(i18n(\"Fullconfigurationimport")),
             "a file that is not a full configuration must be reported, not dropped silently");
}

void SourceGuardTest::layoutsController_addLayoutByText_guardsTheTemporaryFile()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                            QStringLiteral("const Latte::Data::Layout Layouts::addLayoutByText(QString rawLayoutText)")));
    QVERIFY2(!s.isEmpty(), "Layouts::addLayoutByText() not found");
    // An unopened QTemporaryFile has an empty fileName(), so carrying on built a CentralLayout
    // over a nonexistent path and pushed a phantom row into the model.
    QVERIFY2(s.contains(QStringLiteral("if(!tempFile.open())")),
             "addLayoutByText must not continue when the temporary file cannot be opened");
}

void SourceGuardTest::importer_checksEveryArchiveOpen()
{
    const QString s = stripped(readRepoFile(QStringLiteral("app/layouts/importer.cpp")));
    QVERIFY2(!s.isEmpty(), "importer.cpp unreadable");
    // KArchive::open() is nodiscard for a reason: every directory() walk below it dereferences
    // a null entry when the archive never opened.
    QVERIFY2(!s.contains(QStringLiteral("archive.open(QIODevice::ReadOnly);")),
             "importer.cpp must not ignore the result of KArchive::open()");
}

void SourceGuardTest::importer_fileVersion_checksTheExtraction()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/importer.cpp")),
                                            QStringLiteral("Importer::LatteFileVersion Importer::fileVersion(QString file)")));
    QVERIFY2(!s.isEmpty(), "Importer::fileVersion() not found");
    // An invalid QTemporaryDir has an empty path(), and copyTo("") unpacks into the working directory.
    QVERIFY2(s.contains(QStringLiteral("archiveTempDir.isValid()")),
             "fileVersion must not unpack into a temporary directory it never checked");
    QVERIFY2(s.contains(QStringLiteral("if(!archiveTempDir.isValid()||!archive.directory()->copyTo(")),
             "fileVersion must treat an archive that cannot be unpacked as an unknown file");
}

void SourceGuardTest::importer_importHelper_stagesBeforeTouchingTheConfiguration()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layouts/importer.cpp")),
                                            QStringLiteral("bool Importer::importHelper(QString fileName)")));
    QVERIFY2(!s.isEmpty(), "Importer::importHelper() not found");
    // The archive is unpacked into a staging directory and only then moved over the user's
    // layouts; a failed unpack must leave them alone.
    QVERIFY2(s.contains(QStringLiteral("if(!archive.directory()->copyTo(stage.path()))")),
             "importHelper must refuse an archive that cannot be unpacked into the staging directory");
    QVERIFY2(!s.contains(QStringLiteral("removeRecursively")),
             "importHelper must not delete the layouts before the archive is known to unpack");
    QVERIFY2(!s.contains(QStringLiteral("copyTo(Latte::configPath())")),
             "importHelper must not unpack straight over the configuration directory");
}

void SourceGuardTest::layoutsController_layoutFileCopiesAreChecked()
{
    const QString file = readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp"));
    const QStringList signatures = {QStringLiteral("const Latte::Data::Layout Layouts::addLayoutForFile(QString file, QString layoutName, bool newTempDirectory)"),
                                    QStringLiteral("void Layouts::duplicateSelectedLayout()")};

    for (const auto &signature : signatures) {
        const QString s = stripped(functionBody(file, signature));
        const QByteArray missing = signature.toUtf8();
        const QByteArray unchecked = QStringLiteral("%1 must check the copy of the layout file").arg(signature).toUtf8();
        QVERIFY2(!s.isEmpty(), missing.constData());
        QVERIFY2(s.contains(QStringLiteral("if(!Latte::Layouts::Importer::copyLayoutFile(")), unchecked.constData());
        QVERIFY2(!s.contains(QStringLiteral(".copy(")), unchecked.constData());
    }
}

void SourceGuardTest::layoutsController_importLayoutsFromV1ConfigFile_checksTheExtraction()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                            QStringLiteral("bool Layouts::importLayoutsFromV1ConfigFile(QString file)")));
    QVERIFY2(!s.isEmpty(), "Layouts::importLayoutsFromV1ConfigFile() not found");
    // file() answers null for a directory entry
    QVERIFY2(s.contains(QStringLiteral("if(!fileEntry){continue;}")),
             "a directory entry in the archive must be skipped, not dereferenced");
    QVERIFY2(s.contains(QStringLiteral("if(!fileEntry->copyTo(")),
             "a file that cannot be extracted must fail the import");
}

void SourceGuardTest::layoutsController_save_checksTheLayoutRemoval()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                            QStringLiteral("void Layouts::save()")));
    QVERIFY2(!s.isEmpty(), "Layouts::save() not found");
    QVERIFY2(s.contains(QStringLiteral("if(!QFile::remove(removedLayouts[i].id))")),
             "a layout file that cannot be deleted must be logged, not forgotten");
}

void SourceGuardTest::tabLayouts_addedLayouts_areCheckedBeforeTheSuccessMessage()
{
    const QString file = readRepoFile(QStringLiteral("app/settings/settingsdialog/tablayoutshandler.cpp"));
    // addLayoutForFile() returns a default-constructed layout when the copy fails; every caller has
    // to look at the variable it stored that in before announcing success.
    const struct
    {
        QString signature;
        QString check;
    } sites[] = {
        {QStringLiteral("void TabLayouts::newLayout(const QString &templateName)"), QStringLiteral("newlayout.isNull()")},
        {QStringLiteral("void TabLayouts::downloadLayout()"), QStringLiteral("downloaded.isNull()")},
        {QStringLiteral("void TabLayouts::importLayout()"), QStringLiteral("importedlayout.isNull()")},
        {QStringLiteral("void TabLayouts::onLayoutFilesDropped(const QStringList &paths)"), QStringLiteral("importedlayout.isNull()")},
    };

    for (const auto &site : sites) {
        const QString s = stripped(functionBody(file, site.signature));
        const QByteArray missing = site.signature.toUtf8();
        const QByteArray unchecked = QStringLiteral("%1 must test %2 before reporting success").arg(site.signature, site.check).toUtf8();
        QVERIFY2(!s.isEmpty(), missing.constData());
        QVERIFY2(s.contains(site.check), unchecked.constData());
    }
}

void SourceGuardTest::abilityMemberReadsResolve()
{
    // QML answers a read of a member nothing declares with `undefined` instead of an error, so a
    // renamed or mistyped ability member dies silently: the binding keeps its previous value, the
    // animation quietly falls back to a Qt default, or -- worst -- the expression throws mid-call
    // and abandons the rest of the function body. Nothing else catches these; the qmlloadcompile
    // gate only compiles the QML, and undefined member reads are resolved at run time.
    //
    // So resolve them here. For each ability namespace, collect the names its layers declare and
    // require every read across the shipped QML to be one of them.
    const QStringList shippedQml = qmlSourcesUnder({QStringLiteral("containment"),
                                                    QStringLiteral("plasmoid"),
                                                    QStringLiteral("declarativeimports"),
                                                    QStringLiteral("shell")});
    QVERIFY2(shippedQml.size() > 100, "found suspiciously few QML sources to scan");

    struct Namespace
    {
        QString reads;          // how the namespace is spelled at the call sites
        QStringList declaredIn; // every layer that may contribute a member
    };

    const QList<Namespace> namespaces = {
        {QStringLiteral("metrics"),
         {QStringLiteral("declarativeimports/abilities/definition/Metrics.qml"),
          QStringLiteral("declarativeimports/abilities/host/Metrics.qml"),
          QStringLiteral("declarativeimports/abilities/client/Metrics.qml"),
          QStringLiteral("containment/package/contents/ui/abilities/Metrics.qml"),
          QStringLiteral("containment/package/contents/ui/abilities/privates/MetricsPrivate.qml")}},
        {QStringLiteral("metrics.margin"),
         {QStringLiteral("declarativeimports/abilities/definition/metrics/Margin.qml")}},
        {QStringLiteral("metrics.totals"),
         {QStringLiteral("declarativeimports/abilities/definition/metrics/Totals.qml")}},
        {QStringLiteral("animations.duration"),
         {QStringLiteral("declarativeimports/abilities/definition/animations/Duration.qml")}},
        {QStringLiteral("myView.itemShadow"),
         {QStringLiteral("declarativeimports/abilities/definition/myview/ItemShadow.qml")}},
        {QStringLiteral("myView"),
         {QStringLiteral("declarativeimports/abilities/definition/MyView.qml"),
          QStringLiteral("declarativeimports/abilities/host/MyView.qml"),
          QStringLiteral("declarativeimports/abilities/client/MyView.qml"),
          // bridge/MyView.qml is an empty BridgeItem; host/client come from the base
          QStringLiteral("declarativeimports/abilities/bridge/BridgeItem.qml"),
          QStringLiteral("containment/package/contents/ui/abilities/MyView.qml"),
          QStringLiteral("containment/package/contents/ui/abilities/privates/MyViewPrivate.qml")}},
        {QStringLiteral("metrics.mask"),
         {QStringLiteral("declarativeimports/abilities/definition/metrics/Mask.qml")}},
        {QStringLiteral("mask.thickness"),
         {QStringLiteral("declarativeimports/abilities/definition/metrics/mask/Thickness.qml")}},
        {QStringLiteral("metrics.padding"),
         {QStringLiteral("declarativeimports/abilities/definition/metrics/Padding.qml")}},
        {QStringLiteral("metrics.marginsArea"),
         {QStringLiteral("declarativeimports/abilities/definition/metrics/MarginsArea.qml")}},
        {QStringLiteral("parabolic.factor"),
         {QStringLiteral("declarativeimports/abilities/definition/paraboliceffect/Factor.qml")}},
        {QStringLiteral("animations.speedFactor"),
         {QStringLiteral("declarativeimports/abilities/definition/animations/SpeedFactor.qml")}},
        {QStringLiteral("animations.requirements"),
         {QStringLiteral("declarativeimports/abilities/definition/animations/Requirements.qml")}},
        {QStringLiteral("animations.needBothAxis"),
         {QStringLiteral("declarativeimports/abilities/definition/animations/Tracker.qml")}},
        {QStringLiteral("animations.needLength"),
         {QStringLiteral("declarativeimports/abilities/definition/animations/Tracker.qml")}},
        {QStringLiteral("animations.needThickness"),
         {QStringLiteral("declarativeimports/abilities/definition/animations/Tracker.qml")}},
        {QStringLiteral("indicators.info"),
         {QStringLiteral("declarativeimports/abilities/definition/indicators/IndicatorInfo.qml")}},
    };

    QStringList unresolved;
    for (const Namespace &ns : namespaces) {
        const QSet<QString> declared = declaredMembers(ns.declaredIn);
        QVERIFY2(!declared.isEmpty(), qPrintable(QStringLiteral("no declarations found for %1").arg(ns.reads)));
        unresolved << unresolvedReads(ns.reads, declared, shippedQml);
    }

    QVERIFY2(unresolved.isEmpty(),
             qPrintable(QStringLiteral("ability member reads that resolve to undefined:\n  %1")
                            .arg(unresolved.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::abilityGroupMembersAreBoundByTheContainment()
{
    // A group member nobody binds reads as its placeholder default, and a placeholder looks like a
    // real measurement: the deleted mask.thickness.mediumForItems read 48 for as long as it lived.
    // For the value groups below the containment binds every writable member today, so a member
    // added to a definition without a binding in the containment layer is a bug, not a default.
    struct Group
    {
        QString prefix;     // how the containment spells the group in its bindings
        QString definition; // the file that declares the group's members
        QString bindings;   // the containment file that binds them
    };

    const QString defs = QStringLiteral("declarativeimports/abilities/definition/");
    const QString impl = QStringLiteral("containment/package/contents/ui/abilities/");
    const QList<Group> groups = {
        {QStringLiteral("margin"), defs + QStringLiteral("metrics/Margin.qml"), impl + QStringLiteral("Metrics.qml")},
        {QStringLiteral("marginsArea"), defs + QStringLiteral("metrics/MarginsArea.qml"), impl + QStringLiteral("Metrics.qml")},
        {QStringLiteral("padding"), defs + QStringLiteral("metrics/Padding.qml"), impl + QStringLiteral("Metrics.qml")},
        {QStringLiteral("mask"), defs + QStringLiteral("metrics/Mask.qml"), impl + QStringLiteral("Metrics.qml")},
        {QStringLiteral("mask.thickness"), defs + QStringLiteral("metrics/mask/Thickness.qml"), impl + QStringLiteral("Metrics.qml")},
        {QStringLiteral("duration"), defs + QStringLiteral("animations/Duration.qml"), impl + QStringLiteral("Animations.qml")},
        {QStringLiteral("speedFactor"), defs + QStringLiteral("animations/SpeedFactor.qml"), impl + QStringLiteral("Animations.qml")},
        {QStringLiteral("factor"), defs + QStringLiteral("paraboliceffect/Factor.qml"), impl + QStringLiteral("ParabolicEffect.qml")},
        {QStringLiteral("itemShadow"), defs + QStringLiteral("myview/ItemShadow.qml"), impl + QStringLiteral("MyView.qml")},
    };

    // `readonly property` is derived, so it is not a binding target. The type may be dotted
    // (`MaskTypes.Thickness`), which a bare \w+ would silently skip.
    static const QRegularExpression writable(
        QStringLiteral("^\\s*property\\s+[A-Za-z_][\\w.<>]*\\s+([A-Za-z_]\\w*)\\s*[:{]"),
        QRegularExpression::MultilineOption);

    QStringList unbound;
    for (const Group &g : groups) {
        const QString def = withoutComments(readRepoFile(g.definition));
        const QString bind = withoutComments(readRepoFile(g.bindings));
        QVERIFY2(!def.isEmpty() && !bind.isEmpty(), qPrintable(QStringLiteral("cannot read %1 or %2").arg(g.definition, g.bindings)));

        QStringList names;
        QRegularExpressionMatchIterator it = writable.globalMatch(def);
        while (it.hasNext()) {
            names << it.next().captured(1);
        }
        QVERIFY2(!names.isEmpty(), qPrintable(QStringLiteral("no writable members found in %1").arg(g.definition)));

        for (const QString &name : names) {
            // Anchored at the line start: a looser match would take the false branch of a ternary
            // (`cond ? a : margin.length`) for a binding.
            const QRegularExpression bound(QStringLiteral("^\\s*%1\\.%2(\\.\\w+)*\\s*:")
                                               .arg(QRegularExpression::escape(g.prefix), QRegularExpression::escape(name)),
                                           QRegularExpression::MultilineOption);
            if (!bound.match(bind).hasMatch()) {
                unbound << QStringLiteral("%1  %2.%3").arg(g.bindings, g.prefix, name);
            }
        }
    }

    QVERIFY2(unbound.isEmpty(),
             qPrintable(QStringLiteral("declared with a placeholder default and never bound by the containment: bind it or delete it:\n  %1")
                            .arg(unbound.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::sandboxUsersLeaveTheXdgHomesToTheSandbox()
{
    // tests/xdgsandbox.h is the only place a test redirects XDG_CONFIG_HOME, and it redirects
    // XDG_DATA_HOME with it. A test that moves the config home and stops there is still reading
    // the developer's XDG_DATA_HOME, and Latte resolves packages through it: a shell package
    // installed under ~/.local/share/plasma/shells shadows the staged one and the test fails for
    // reasons that have nothing to do with the code under test.
    //
    // Fixture headers count too: a redirect done there reaches every test that includes it. And a
    // test that arms an XdgSandbox and then sets XDG_DATA_HOME again undoes part of it, silently:
    // Corona tests pointed the data home back at the sandbox root for as long as nothing noticed.
    QStringList sources = sourcesUnder({QStringLiteral("tests")}, QStringLiteral("*.cpp"));
    sources << sourcesUnder({QStringLiteral("tests")}, QStringLiteral("*.h"));
    QVERIFY2(!sources.isEmpty(), "no test sources found");

    const QString header = withoutComments(readFile(repoPath(QStringLiteral("tests/xdgsandbox.h"))));
    QVERIFY2(header.contains(QStringLiteral("qputenv(\"XDG_CONFIG_HOME\"")) && header.contains(QStringLiteral("qputenv(\"XDG_DATA_HOME\"")),
             "tests/xdgsandbox.h must redirect both XDG_CONFIG_HOME and XDG_DATA_HOME");

    QStringList setsConfigHome;
    QStringList resetsDataHome;
    for (const QString &path : sources) {
        const QString rel = relativeToRepo(path);
        if (rel == QStringLiteral("tests/xdgsandbox.h")) {
            continue;
        }
        const QString src = withoutComments(readFile(path));
        if (src.contains(QStringLiteral("qputenv(\"XDG_CONFIG_HOME\""))) {
            setsConfigHome << rel;
        }
        if ((src.contains(QStringLiteral("XdgSandbox")) || src.contains(QStringLiteral("AppletItemSandbox"))) && src.contains(QStringLiteral("qputenv(\"XDG_DATA_HOME\""))) {
            resetsDataHome << rel;
        }
    }

    setsConfigHome.sort();
    resetsDataHome.sort();
    QVERIFY2(setsConfigHome.isEmpty(),
             qPrintable(QStringLiteral("these tests set XDG_CONFIG_HOME themselves instead of arming an XdgSandbox: %1")
                            .arg(setsConfigHome.join(QStringLiteral(", ")))));
    QVERIFY2(resetsDataHome.isEmpty(),
             qPrintable(QStringLiteral("these tests arm a sandbox and then set XDG_DATA_HOME themselves: %1")
                            .arg(resetsDataHome.join(QStringLiteral(", ")))));
}

void SourceGuardTest::everyScriptImportResolves()
{
    // The mirror of shippedJavaScriptIsImported(). That one catches a script nobody imports;
    // this one catches an import with no script behind it -- the failure a dead-code sweep
    // actually risks, because deleting the last caller of a helper and deleting the helper are
    // two edits and only the second one is obvious.
    //
    // Nothing else would catch it either. A missing script import is not a compile error the
    // way a missing type is: the engine reports "Script ... unavailable" at load, on the user's
    // machine, and only for the branch that instantiates that component. Latte's colorizer
    // Manager sits behind a Loader, so it stays silent until something asks for it.
    const QStringList packages = {QStringLiteral("containment"),
                                  QStringLiteral("plasmoid"),
                                  QStringLiteral("declarativeimports"),
                                  QStringLiteral("shell"),
                                  QStringLiteral("indicators")};

    static const QRegularExpression jsImport(QStringLiteral("^[ \\t]*import\\s+\"([^\"]+\\.js)\""),
                                             QRegularExpression::MultilineOption);

    QStringList dangling;
    int seen = 0;

    for (const QString &qml : qmlSourcesUnder(packages)) {
        const QString src = readFile(qml);
        if (src.isEmpty()) {
            continue;
        }
        const QString dir = QFileInfo(qml).absolutePath();
        QRegularExpressionMatchIterator it = jsImport.globalMatch(src);
        while (it.hasNext()) {
            const QString rel = it.next().captured(1);
            ++seen;
            if (!QFileInfo::exists(QDir(dir).absoluteFilePath(rel))) {
                dangling << QStringLiteral("%1 -> %2").arg(relativeToRepo(qml), rel);
            }
        }
    }

    QVERIFY2(seen > 0, "found no script imports to resolve");
    QVERIFY2(dangling.isEmpty(),
             qPrintable(QStringLiteral("these QML files import a script that is not shipped beside them: %1")
                            .arg(dangling.join(QStringLiteral(", ")))));
}

void SourceGuardTest::unreadImportAliases_classifiesEachCase()
{
    const auto unread = [](const char *qml, const char *scripts = "") {
        return unreadImportAliases(QString::fromUtf8(qml), QString::fromUtf8(scripts));
    };
    const QStringList none;
    const QStringList foo{QStringLiteral("Foo")};

    QCOMPARE(unread("import a.b 1.0 as Foo\nFoo.Bar {}\n"), none);
    QCOMPARE(unread("import a.b 1.0 as Foo\nItem {}\n"), foo);

    // A mention in a comment is not a read.
    QCOMPARE(unread("import a.b 1.0 as Foo\nItem {\n // Foo.Bar\n /* Foo.Bar {} */\n}\n"), foo);

    // An import that only exists inside a comment is not an import.
    QCOMPARE(unread("/*\nimport a.b 1.0 as Foo\n*/\nItem {}\n"), none);
    QCOMPARE(unread("// import a.b 1.0 as Foo\nItem {}\n"), none);

    QCOMPARE(unread("import \"x.js\" as Tools\nItem { Component.onCompleted: Tools.f() }\n"), none);
    QCOMPARE(unread("import \"x.js\" as Tools\nItem {}\n"), QStringList{QStringLiteral("Tools")});
    QCOMPARE(unread("import \"dir\" as Dir\nItem {}\n"), QStringList{QStringLiteral("Dir")});

    // A script without `.pragma library` reads the importer's aliases.
    QCOMPARE(unread("import a.b 1.0 as Foo\nItem {}\n", "function f() { return Foo.Types.X }\n"), none);

    // A longer identifier is not a read of the shorter one.
    QCOMPARE(unread("import a.b 1.0 as Foo\nFooBar.Baz {}\n"), foo);

    // Neither is the module path of an unaliased import.
    QCOMPARE(unread("import a.Foo.b 1.0\nimport c.d 1.0 as Foo\nItem {}\n"), foo);

    QCOMPARE(unread("import a.b 1.0 as Foo\nimport c.d 1.0 as Bar\nBar.Baz {}\n"), foo);
}

void SourceGuardTest::aliasedQmlImportsAreRead()
{
    // An `import X as Alias` gives a file nothing unless it reads `Alias.` somewhere, yet the
    // engine still resolves the module when the file loads, so a module missing at runtime takes
    // down a component that uses nothing from it.
    const QStringList packages = {QStringLiteral("containment"),
                                  QStringLiteral("plasmoid"),
                                  QStringLiteral("declarativeimports"),
                                  QStringLiteral("shell"),
                                  QStringLiteral("indicators")};

    static const QRegularExpression aliasedImport(QStringLiteral("^[ \\t]*import[ \\t]+[^\\n]+?[ \\t]+as[ \\t]+[A-Za-z_]\\w*[ \\t]*;?[ \\t]*$"),
                                                  QRegularExpression::MultilineOption);
    static const QRegularExpression pragmaLibrary(QStringLiteral("\\.pragma\\s+library"));

    QStringList offenders;
    int seen = 0;

    for (const QString &qml : qmlSourcesUnder(packages)) {
        const QString src = readFile(qml);
        if (src.isEmpty()) {
            continue;
        }
        seen += withoutComments(src).count(aliasedImport);

        QString shared;
        for (const QString &script : importedScripts(qml, src)) {
            const QString text = readFile(script);
            if (!pragmaLibrary.match(text).hasMatch()) {
                shared += text + QLatin1Char('\n');
            }
        }
        for (const QString &alias : unreadImportAliases(src, shared)) {
            offenders << QStringLiteral("%1: %2").arg(relativeToRepo(qml), alias);
        }
    }

    QVERIFY2(seen > 200, qPrintable(QStringLiteral("scanned only %1 aliased imports, the package roots are wrong").arg(seen)));
    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("QML imports an alias it never reads:\n  %1").arg(offenders.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::shippedJavaScriptIsImported()
{
    // A .js in a shipped package has exactly one entry point: an `import "....js"` from a QML
    // file next to it. Nothing else can reach it -- plasma_install_package ships the directory
    // wholesale, so no build file names the individual scripts, and qmlloadcompile only compiles
    // what the QML actually imports. A script nobody imports is therefore dead the moment its
    // last import goes, yet it keeps getting packaged and keeps reading like live code.
    const QStringList packages = {QStringLiteral("containment"),
                                  QStringLiteral("plasmoid"),
                                  QStringLiteral("declarativeimports"),
                                  QStringLiteral("shell"),
                                  QStringLiteral("indicators")};

    const QStringList scripts = sourcesUnder(packages, QStringLiteral("*.js"));
    QVERIFY2(!scripts.isEmpty(), "found no shipped JavaScript to scan");

    // Resolve each import against the importing file's own directory instead of matching base
    // names, so an import of a same-named script elsewhere in the tree cannot vouch for this one.
    // A leading `//` keeps a commented-out import from counting, which is the whole point.
    static const QRegularExpression jsImport(QStringLiteral("^[ \\t]*import\\s+\"([^\"]+\\.js)\""),
                                             QRegularExpression::MultilineOption);

    QSet<QString> imported;
    for (const QString &qml : qmlSourcesUnder(packages)) {
        const QString src = readFile(qml);
        if (src.isEmpty()) {
            continue;
        }
        const QString dir = QFileInfo(qml).absolutePath();
        QRegularExpressionMatchIterator it = jsImport.globalMatch(src);
        while (it.hasNext()) {
            imported.insert(QDir::cleanPath(QStringLiteral("%1/%2").arg(dir, it.next().captured(1))));
        }
    }

    QStringList orphans;
    for (const QString &js : scripts) {
        if (!imported.contains(QDir::cleanPath(js))) {
            orphans << relativeToRepo(js);
        }
    }

    QVERIFY2(orphans.isEmpty(),
             qPrintable(QStringLiteral("shipped JavaScript no QML imports:\n  %1").arg(orphans.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::abilityLayoutWalksShareOneScript()
{
    // The containment abilities read the start, main and end layouts through
    // code/AppletLayouts.js. A file that spells the walk out again can drift from the others on
    // which entries it skips or whether it stops at the first match, and nothing else would
    // notice. IndexerPrivate keeps exactly one direct reference pair: the per-layout
    // visibleIndex / visibleItemsBeforeCount helpers.
    const QString dir = QStringLiteral("containment/package/contents/ui/abilities/");
    const QStringList files = {QStringLiteral("privates/IndexerPrivate.qml"),
                               QStringLiteral("privates/AnimationsPrivate.qml"),
                               QStringLiteral("privates/LaunchersPrivate.qml"),
                               QStringLiteral("privates/PositionShortcutsPrivate.qml"),
                               QStringLiteral("privates/ParabolicEffectPrivate.qml"),
                               QStringLiteral("privates/MyViewPrivate.qml"),
                               QStringLiteral("privates/ThinTooltipPrivate.qml"),
                               QStringLiteral("Indexer.qml")};

    static const QRegularExpression scriptImport(
        QStringLiteral("^[ \\t]*import\\s+\"(?:\\.\\./)+code/AppletLayouts\\.js\"\\s+as\\s+AppletLayouts\\b"),
        QRegularExpression::MultilineOption);

    QStringList problems;
    for (const QString &file : files) {
        const QString rel = dir + file;
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(rel + QStringLiteral(" is missing or empty")));
        const QString live = withoutComments(src);

        if (!scriptImport.match(live).hasMatch()) {
            problems << rel + QStringLiteral(": does not import code/AppletLayouts.js as AppletLayouts");
        }

        const bool keepsVisibleIndexPair = file == QLatin1String("privates/IndexerPrivate.qml");
        const int expectedStarts = keepsVisibleIndexPair ? 1 : 0;
        const int expectedLengths = keepsVisibleIndexPair ? 1 : 0;
        if (live.count(QStringLiteral("startLayout")) != expectedStarts) {
            problems << rel + QStringLiteral(": reads startLayout %1 times, expected %2")
                                  .arg(live.count(QStringLiteral("startLayout")))
                                  .arg(expectedStarts);
        }
        if (live.count(QStringLiteral("children.length")) != expectedLengths) {
            problems << rel + QStringLiteral(": has %1 children.length loops, expected %2")
                                  .arg(live.count(QStringLiteral("children.length")))
                                  .arg(expectedLengths);
        }
    }

    QVERIFY2(problems.isEmpty(),
             qPrintable(QStringLiteral("layout walks not shared:\n  %1").arg(problems.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::eventsSink_mouseCasesShareOneBody()
{
    const QString body = functionBody(readRepoFile(QStringLiteral("app/view/eventssink.cpp")),
                                      QStringLiteral("QEvent *EventsSink::onEvent(QEvent *e)"));
    QVERIFY2(!body.isEmpty(), "EventsSink::onEvent() not found");

    // Move, press and release all clone the mouse event the same way; three copies of that
    // clone is three places for the argument list to drift apart.
    QCOMPARE(body.count(QStringLiteral("new QMouseEvent")), 1);

    const QString s = stripped(body);
    QVERIFY2(s.contains(QStringLiteral("caseQEvent::MouseMove:caseQEvent::MouseButtonPress:caseQEvent::MouseButtonRelease:")),
             "the three mouse cases must fall through to one shared body");

    // The cursor check belongs to moves alone. Applying it to press and release would swallow
    // clicks, and dropping the null test dereferences a positioner that teardown already took.
    QVERIFY2(s.contains(QStringLiteral("(me->type()!=QEvent::MouseMove)||(m_view->positioner()&&m_view->positioner()->isCursorInsideView())")),
             "presses and releases must sink unconditionally; only a move may consult the positioner, and only behind its null check");

    QVERIFY2(!body.contains(QStringLiteral("qDebug")),
             "onEvent must not print on every sunk press");

    // Wheel reads position() rather than scenePosition() and builds a different event, so it
    // stays out of the shared body.
    QCOMPARE(body.count(QStringLiteral("new QWheelEvent")), 1);
    QVERIFY2(s.contains(QStringLiteral("caseQEvent::Wheel:if(autowe=dynamic_cast<QWheelEvent*>(e))")),
             "the wheel case must keep its own cast and body");
}

void SourceGuardTest::notifyrcEventsMatchTheirEmitters()
{
    // The two halves of a notification live in different files and neither one checks the other.
    // A [Event/id] block nobody raises is dead weight that still lists itself in System Settings >
    // Notifications as if the user could configure something, and a KNotification whose id has no
    // block is worse -- KNotification answers a missing id with library defaults rather than an
    // error, so the popup silently stops appearing. Tie the two sides together here.
    const QString notifyrc = readRepoFile(QStringLiteral("app/lattedock.notifyrc"));
    QVERIFY2(!notifyrc.isEmpty(), "app/lattedock.notifyrc not found");

    static const QRegularExpression eventHeader(QStringLiteral("^\\[Event/([^\\]]+)\\]"),
                                                QRegularExpression::MultilineOption);
    QSet<QString> declared;
    QRegularExpressionMatchIterator dit = eventHeader.globalMatch(notifyrc);
    while (dit.hasNext()) {
        declared.insert(dit.next().captured(1));
    }
    QVERIFY2(!declared.isEmpty(), "no [Event/...] blocks parsed out of lattedock.notifyrc");

    //! matches every spelling that reaches KNotification with a literal id: the QStringLiteral
    //! ctor, a bare "..." ctor, and the static KNotification::event()
    static const QRegularExpression emitterId(QStringLiteral("KNotification(?:::event)?\\s*\\(\\s*(?:QStringLiteral\\s*\\(\\s*)?\"([^\"]+)\""));
    QSet<QString> emitted;
    const QStringList cppRoots = {QStringLiteral("app"), QStringLiteral("plasmoid"), QStringLiteral("containment"), QStringLiteral("declarativeimports")};
    for (const QString &cpp : sourcesUnder(cppRoots, QStringLiteral("*.cpp"))) {
        const QString src = readFile(cpp);
        if (src.isEmpty()) {
            continue;
        }
        QRegularExpressionMatchIterator eit = emitterId.globalMatch(src);
        while (eit.hasNext()) {
            emitted.insert(eit.next().captured(1));
        }
    }
    QVERIFY2(!emitted.isEmpty(), "found no KNotification event ids in any C++ source");

    QStringList unraised(declared.cbegin(), declared.cend());
    unraised.removeIf([&emitted](const QString &id) { return emitted.contains(id); });
    unraised.sort();
    QVERIFY2(unraised.isEmpty(),
             qPrintable(QStringLiteral("lattedock.notifyrc declares events nothing raises: %1").arg(unraised.join(QStringLiteral(", ")))));

    QStringList undeclared(emitted.cbegin(), emitted.cend());
    undeclared.removeIf([&declared](const QString &id) { return declared.contains(id); });
    undeclared.sort();
    QVERIFY2(undeclared.isEmpty(),
             qPrintable(QStringLiteral("KNotification ids with no lattedock.notifyrc block: %1").arg(undeclared.join(QStringLiteral(", ")))));
}

void SourceGuardTest::factory_removeIndicator_reportsAFailedRemoval()
{
    // indicatorfactorytest drives confirming and declining the removal against a stand-in
    // kpackagetool6, and tests what commandSucceeded() returns. Which notification follows the
    // result cannot be seen there, so the succeed/fail branch is pinned by text here.
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/indicator/factory.cpp")),
                                            QStringLiteral("void Factory::removeIndicator(QString id)")));
    QVERIFY2(!s.isEmpty(), "Factory::removeIndicator() not found");
    QVERIFY2(s.contains(QStringLiteral("constboolremoved=commandSucceeded(QStringLiteral(\"kpackagetool6\"),")),
             "the removal must go through commandSucceeded() so a missing or hung kpackagetool6 counts as failed");
    QVERIFY2(s.contains(QStringLiteral("if(removed){showRemovedSucceed(pluginName);}else{showRemovedFailed(pluginName);}")),
             "a kpackagetool6 removal that fails must report it, not return silently");
    QVERIFY2(!s.contains(QStringLiteral("process.exitCode()")),
             "a bare exitCode() test reads 0 for a process still running when the wait gives up");
}

void SourceGuardTest::dialog_dropsCommentedOutAdjustGeometry()
{
    const QString h = readRepoFile(QStringLiteral("declarativeimports/core/dialog.h"));
    const QString cpp = readRepoFile(QStringLiteral("declarativeimports/core/dialog.cpp"));
    QVERIFY2(!h.isEmpty() && !cpp.isEmpty(), "dialog sources not found");

    // Popup placement moved to popupPosition() in 2021 and the superseded adjustGeometry() override
    // was left behind commented out. Every fix since landed in popupPosition() only, so the copy had
    // drifted into a decoy: it clamped x to screengeometry.right()-1, pinning a popup's LEFT edge one
    // pixel inside the screen edge and pushing the rest of it off-screen.
    QVERIFY2(!cpp.contains(QStringLiteral("Dialog::adjustGeometry")),
             "the commented-out adjustGeometry copy must stay out of dialog.cpp");
    QVERIFY2(!h.contains(QStringLiteral("adjustGeometry")),
             "the commented-out adjustGeometry declaration must stay out of dialog.h");

    // The arithmetic the dead copy never grew, and the reason resurrecting it would regress placement.
    const QString s = stripped(functionBody(cpp, QStringLiteral("QPoint Dialog::popupPosition(QQuickItem *item, const QSize &size)")));
    QVERIFY2(!s.isEmpty(), "popupPosition() not found");
    QVERIFY2(s.contains(QStringLiteral("screengeometry-=QMargins(0,popupmargin,0,popupmargin)")),
             "popupPosition must inset the screen by the popup margin on the vertical edges");
    QVERIFY2(s.contains(QStringLiteral("screengeometry-=QMargins(popupmargin,0,popupmargin,0)")),
             "popupPosition must inset the screen by the popup margin on the horizontal edges");
    QVERIFY2(s.contains(QStringLiteral("screengeometry.right()-size.width()+1")),
             "popupPosition must clamp x so the popup's right edge stays on screen, not its left");
    QVERIFY2(s.contains(QStringLiteral("screengeometry.bottom()-size.height()+1")),
             "popupPosition must clamp y so the popup's bottom edge stays on screen, not its top");
}

void SourceGuardTest::containmentInterface_appletExpansionTrackedThroughOneHelper()
{
    const QString cpp = readRepoFile(QStringLiteral("app/view/containmentinterface.cpp"));
    QVERIFY2(!cpp.isEmpty(), "containmentinterface.cpp not found");

    const QString body = functionBody(cpp, QStringLiteral("void ContainmentInterface::onAppletAdded"));
    QVERIFY2(!body.isEmpty(), "onAppletAdded() not found");

    // The sub-containment host, each of its internal applets and the plain-applet arm all register
    // the same pair of connections. Three verbatim pastes is three places for one to drift.
    QCOMPARE(body.count(QStringLiteral("trackAppletExpansion(")), 3);
    QVERIFY2(!body.contains(QStringLiteral("expandedChanged")),
             "onAppletAdded must not wire expandedChanged itself; that belongs to trackAppletExpansion");

    const QString s = stripped(body);
    // Tasks applets must stay out of expansion tracking. appletIsExpandable() does not exclude them,
    // so calling the helper above these two tests would flip hasExpandedApplet on every task popup
    // and repaint the panel background -- with nothing headless to catch it.
    QVERIFY2(s.contains(QStringLiteral("org.kde.latte.plasmoid")) && s.contains(QStringLiteral("org.kde.plasma.multitasking")),
             "the tasks branches must keep claiming their applets before expansion tracking");
    QVERIFY2(s.contains(QStringLiteral("}else{trackAppletExpansion(ai);}")),
             "the plain-applet registration must stay the else arm of the tasks chain");
    QVERIFY2(s.lastIndexOf(QStringLiteral("trackAppletExpansion(")) > s.indexOf(QStringLiteral("org.kde.plasma.multitasking")),
             "expansion tracking must be reached only after both tasks tests have failed");
}

void SourceGuardTest::containmentInterface_trackAppletExpansion_guardsBeforeConnecting()
{
    const QString h = readRepoFile(QStringLiteral("app/view/containmentinterface.h"));
    const QString cpp = readRepoFile(QStringLiteral("app/view/containmentinterface.cpp"));
    QVERIFY2(!h.isEmpty() && !cpp.isEmpty(), "containmentinterface sources not found");

    const QString s = stripped(functionBody(cpp, QStringLiteral("void ContainmentInterface::trackAppletExpansion")));
    QVERIFY2(!s.isEmpty(), "trackAppletExpansion() not found");

    // updateAppletsTracking() replays onAppletAdded over every applet on a timer, so the membership
    // guard is the only thing stopping the connects from stacking up.
    QVERIFY2(s.contains(QStringLiteral("m_expansionTrackedApplets.contains(appletQuickItem)")),
             "trackAppletExpansion must skip an applet it already tracks");
    QVERIFY2(s.contains(QStringLiteral("{return;}")),
             "the already-tracked guard must early-return");
    QVERIFY2(s.contains(QStringLiteral("m_expansionTrackedApplets.insert(appletQuickItem);")),
             "an applet must join the tracked set, or the guard above can never fire");
    QVERIFY2(s.contains(QStringLiteral("AppletQuickItem::expandedChanged")) && s.contains(QStringLiteral("QObject::destroyed")),
             "trackAppletExpansion must make both the expandedChanged and the destroyed connection");
    QVERIFY2(!s.contains(QStringLiteral("[&,")),
             "the destroyed lambda reads nothing by reference; capture this and the pointer by value");

    // Membership is all the code ever asked of the container: the stored QMetaObject::Connection was
    // written at three sites, read at none, and no disconnect() ever consumed it.
    QVERIFY2(!stripped(h).contains(QStringLiteral("QHash<PlasmaQuick::AppletQuickItem*,QMetaObject::Connection>")),
             "the write-only connection handle must be gone from the header");
    QVERIFY2(stripped(h).contains(QStringLiteral("QSet<PlasmaQuick::AppletQuickItem*>m_expansionTrackedApplets;")),
             "the tracked applets must be a plain QSet");
}

void SourceGuardTest::wm_skipTaskBarNoOpIsGone()
{
    // skipTaskBar's only implementation was an empty Q_UNUSED body plus a TODO, so the
    // About dialog never skipped anything. The virtual, both overrides and the single
    // call site have to go together -- any half of that edit is ill-formed.
    const QStringList files = {QStringLiteral("app/wm/abstractwindowinterface.h"),
                               QStringLiteral("app/wm/waylandinterface.h"),
                               QStringLiteral("app/wm/waylandinterface.cpp"),
                               QStringLiteral("app/lattecorona.cpp"),
                               QStringLiteral("tests/lastactivewindowtest.cpp")};

    for (const QString &rel : files) {
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));
        QVERIFY2(!src.contains(QStringLiteral("skipTaskBar")),
                 qPrintable(QStringLiteral("%1 still mentions skipTaskBar").arg(rel)));
    }

    // Losing the QDialog parameter leaves five includes in a header 47 translation units deep
    // that nothing below it reads.
    const QString h = stripped(readRepoFile(QStringLiteral("app/wm/abstractwindowinterface.h")));
    QVERIFY2(!h.isEmpty(), "abstractwindowinterface.h is unreadable");
    const QStringList dead = {QStringLiteral("#include<unordered_map>"),
                              QStringLiteral("#include<list>"),
                              QStringLiteral("#include<QDialog>"),
                              QStringLiteral("#include<QMap>"),
                              QStringLiteral("#include<QScreen>")};

    for (const QString &inc : dead) {
        QVERIFY2(!h.contains(inc),
                 qPrintable(QStringLiteral("abstractwindowinterface.h still carries %1").arg(inc)));
    }

    // currentScreenGeometries() dereferences QScreen and used to get the type from its own
    // header; pin the include so the removal above cannot silently break it.
    QVERIFY2(stripped(readRepoFile(QStringLiteral("app/wm/abstractwindowinterface.cpp"))).contains(QStringLiteral("#include<QScreen>")),
             "abstractwindowinterface.cpp must include <QScreen> for its own use");
}

void SourceGuardTest::coronaHeader_isIncludedOnlyWhereTheFullTypeIsNeeded()
{
    // A header that only passes a Corona* around forward-declares it: every include of
    // lattecorona.h from a header is multiplied into all of that header's includers, and
    // lattecorona.h itself must not drag the layout storage or panel shadow headers along.
    const QString h = stripped(readRepoFile(QStringLiteral("app/lattecorona.h")));
    QVERIFY(!h.isEmpty());
    QVERIFY2(!h.contains(QStringLiteral("#include\"layouts/storage.h\"")),
             "lattecorona.h must forward-declare Layouts::Storage, not include storage.h");
    QVERIFY2(!h.contains(QStringLiteral("#include\"view/panelshadows_p.h\"")),
             "lattecorona.h must forward-declare PanelShadows, not include panelshadows_p.h");
    // the forward declarations are only meaningful while these uses exist
    QVERIFY(h.contains(QStringLiteral("friendclassLayouts::Storage;")));
    QVERIFY(h.contains(QStringLiteral("PanelShadows*dialogShadows()const;")));

    const QStringList headers = sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.h"));
    QStringList offenders;
    bool sawUniversalSettings = false;
    for (const QString &path : headers) {
        if (path.endsWith(QStringLiteral("/universalsettings.h")) && path.endsWith(QStringLiteral("app/settings/universalsettings.h"))) {
            sawUniversalSettings = true;
        }
        // generated by qt_add_dbus_adaptor into the source dir; it includes the header by design
        if (path.endsWith(QStringLiteral("/lattedockadaptor.h"))) {
            continue;
        }
        QFile f(path);
        QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(path));
        if (stripped(withoutComments(QString::fromUtf8(f.readAll()))).contains(QStringLiteral("lattecorona.h\""))) {
            offenders << QDir(repoPath(QString())).relativeFilePath(path);
        }
    }
    QVERIFY2(sawUniversalSettings, "the header walk did not reach app/settings/universalsettings.h");
    offenders.sort();
    QVERIFY2(offenders.isEmpty(), qPrintable(QStringLiteral("headers including lattecorona.h: ") + offenders.join(QLatin1Char(' '))));
}

void SourceGuardTest::corona_dropsTheOrphanAboutDialog()
{
    // Corona::aboutApplication and Layouts::Manager::showAboutDialog are leftovers from the
    // switch to KHelpMenu: the QAction that reached them was deleted, so nothing called either
    // one. Their only cost was dragging <KAboutApplicationDialog> through every translation
    // unit that includes lattecorona.h.
    const QString coronaHeader = readRepoFile(QStringLiteral("app/lattecorona.h"));
    QVERIFY2(!coronaHeader.isEmpty(), "lattecorona.h is unreadable");
    QVERIFY2(!coronaHeader.contains(QStringLiteral("KAboutApplicationDialog")),
             "lattecorona.h must not name KAboutApplicationDialog");
    QVERIFY2(!coronaHeader.contains(QStringLiteral("aboutApplication")),
             "lattecorona.h must not declare aboutApplication");

    const QString coronaSource = readRepoFile(QStringLiteral("app/lattecorona.cpp"));
    QVERIFY2(!coronaSource.isEmpty(), "lattecorona.cpp is unreadable");
    QVERIFY2(!coronaSource.contains(QStringLiteral("aboutDialog")),
             "lattecorona.cpp must not keep the About dialog member alive");
    QVERIFY2(!coronaSource.contains(QStringLiteral("KAboutData")),
             "lattecorona.cpp must drop <KAboutData> once its only user is gone");

    for (const QString &rel : {QStringLiteral("app/layouts/manager.h"), QStringLiteral("app/layouts/manager.cpp")}) {
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));
        QVERIFY2(!src.contains(QStringLiteral("showAboutDialog")),
                 qPrintable(QStringLiteral("%1 still forwards to the orphaned About dialog").arg(rel)));
    }

    // The settings window's Help menu is the About surface users actually reach, which is why
    // the code above is dead rather than missing. Anyone tempted to "restore" it should see
    // this first: KHelpMenu already ships an About Latte entry, and nothing hides it.
    const QString settings = readRepoFile(QStringLiteral("app/settings/settingsdialog/settingsdialog.cpp"));
    QVERIFY2(!settings.isEmpty(), "settingsdialog.cpp is unreadable");
    QVERIFY2(settings.contains(QStringLiteral("new KHelpMenu(")),
             "the settings window must still build a KHelpMenu");
    QVERIFY2(!settings.contains(QStringLiteral("KHelpMenu::menuAboutApp")),
             "nothing may hide the KHelpMenu About entry, it is the only About surface left");
}

void SourceGuardTest::dataTables_dropDeadCopyAndRedundantEarlyOuts()
{
    const QString views = readRepoFile(QStringLiteral("app/data/viewstable.cpp"));
    QVERIFY2(!views.isEmpty(), "viewstable.cpp is unreadable");

    const QString equality = stripped(functionBody(views, QStringLiteral("bool ViewsTable::operator==(const ViewsTable &rhs) const")));
    QVERIFY2(!equality.isEmpty(), "ViewsTable::operator== not found");
    QVERIFY2(!equality.contains(QStringLiteral("tempView")),
             "ViewsTable::operator== must not build a table copy it never reads");
    //! a C-style cast to a non-reference class type slices a whole temporary into existence on
    //! each side; the base operator takes rhs by reference, so name it instead
    QVERIFY2(!equality.contains(QStringLiteral("(GenericTable<View>)")),
             "ViewsTable::operator== must not slice both sides through C-style casts");
    QVERIFY2(equality.contains(QStringLiteral("GenericTable<View>::operator==(rhs)")),
             "ViewsTable::operator== must qualify the base comparison it hides");
    //! isInitialized is the whole of Views::hasChangedData(), and layoutscontroller is its only
    //! writer -- trimming this term leaves a dialog that has changes reporting none, silently
    QVERIFY2(equality.contains(QStringLiteral("isInitialized==rhs.isInitialized")),
             "ViewsTable::operator== must keep comparing isInitialized");

    //! when the two sides compare equal every id is in rhs, so the loop below the early-out
    //! appends nothing and returns the same empty table the early-out returned
    const QString viewsSubtracted = stripped(functionBody(views, QStringLiteral("ViewsTable ViewsTable::subtracted(const ViewsTable &rhs) const")));
    QVERIFY2(!viewsSubtracted.isEmpty(), "ViewsTable::subtracted not found");
    QVERIFY2(!viewsSubtracted.contains(QStringLiteral("(*this)==rhs")),
             "ViewsTable::subtracted must not keep an early-out that cannot change its result");

    const QString layouts = readRepoFile(QStringLiteral("app/data/layoutstable.cpp"));
    QVERIFY2(!layouts.isEmpty(), "layoutstable.cpp is unreadable");
    const QString layoutsSubtracted = stripped(functionBody(layouts, QStringLiteral("LayoutsTable LayoutsTable::subtracted(const LayoutsTable &rhs) const")));
    QVERIFY2(!layoutsSubtracted.isEmpty(), "LayoutsTable::subtracted not found");
    QVERIFY2(!layoutsSubtracted.contains(QStringLiteral("(*this)==rhs")),
             "LayoutsTable::subtracted must not keep an early-out that cannot change its result");
    QVERIFY2(!stripped(layouts).contains(QStringLiteral("#include<QDebug>")),
             "layoutstable.cpp must drop <QDebug>, nothing in it logs");
}

void SourceGuardTest::main_clearCacheUsesTheQmlDiskCacheHelpers()
{
    // main() cannot be linked into a test, so nothing behavioural reaches --clear-cache. A literal
    // cache path or a recursive delete there would bypass the tested helpers and go back to
    // clearing a directory Qt may not be writing to.
    const QString raw = readRepoFile(QStringLiteral("app/main.cpp"));
    QVERIFY2(!raw.isEmpty(), "main.cpp is unreadable");
    const QString src = stripped(withoutComments(raw));

    QVERIFY2(src.contains(QStringLiteral("Latte::clearQmlDiskCache(")),
             "--clear-cache must delete through Latte::clearQmlDiskCache");
    QVERIFY2(src.contains(QStringLiteral("Latte::qmlDiskCachePath()")),
             "--clear-cache must locate the cache through Latte::qmlDiskCachePath");
    QVERIFY2(!src.contains(QStringLiteral("/.cache/lattedock")),
             "main.cpp must not hard-code the cache directory");
    QVERIFY2(!src.contains(QStringLiteral("removeRecursively")),
             "main.cpp must not delete a cache directory recursively");
}

void SourceGuardTest::main_refusesAnX11SessionThroughTheStartupPlatformDecision()
{
    // main() cannot be linked into a test, and no test may start the dock, so the decision is
    // tested in startupplatformtest and this pins that main() acts on it: an xcb plugin choice
    // would send an X11 session to a dock with no window-management backend.
    const QString raw = readRepoFile(QStringLiteral("app/main.cpp"));
    QVERIFY2(!raw.isEmpty(), "main.cpp is unreadable");
    const QString src = stripped(withoutComments(raw));

    QVERIFY2(!src.contains(QStringLiteral("\"xcb\"")), "main.cpp must not select the xcb platform plugin");
    QVERIFY2(!src.contains(QStringLiteral("detectPlatform")), "main.cpp must take the platform decision from StartupPlatform");
    QVERIFY2(src.contains(QStringLiteral("StartupPlatform::decide(")), "main() must ask StartupPlatform::decide()");

    const int refuse = src.indexOf(QStringLiteral("StartupPlatform::Decision::RefuseX11"));
    const int app = src.indexOf(QStringLiteral("QApplicationapp("));
    QVERIFY2(refuse != -1 && app != -1 && refuse < app, "main() must handle RefuseX11 before QApplication exists");
    QVERIFY2(src.mid(refuse, app - refuse).contains(QStringLiteral("return1;")),
             "main() must return a failure status for an X11 session");
}

void SourceGuardTest::main_registersOptionsThroughTheSharedTable()
{
    // The option table lives in commandline.cpp, where debugoutputtest and commandlinetest parse
    // against it. A switch registered in main() again would be invisible to both.
    const QString raw = readRepoFile(QStringLiteral("app/main.cpp"));
    QVERIFY2(!raw.isEmpty(), "main.cpp is unreadable");
    const QString src = stripped(withoutComments(raw));

    QVERIFY2(src.contains(QStringLiteral("Latte::CommandLine::addOptions(parser)")),
             "main() must register its switches through Latte::CommandLine::addOptions");
    QVERIFY2(!src.contains(QStringLiteral("QCommandLineOption::HiddenFromHelp")),
             "hidden switches belong in commandline.cpp, not main()");
    QVERIFY2(!src.contains(QStringLiteral("parser.addOption")),
             "main() must not register switches beside the shared table");
}

void SourceGuardTest::alignmentStateSelfReadsResolve()
{
    // Same silent-undefined class as abilityMemberReadsResolve, one scope down: these two
    // alignment state machines address their own root by id, so a member the file no longer
    // declares still parses and still binds. `lastMargin` was exactly that -- deleted in 2019,
    // read by both files for years afterwards. It never warned, because QQuickAnchors gives
    // every side margin a RESET, so an undefined result resets the margin instead of failing
    // the assignment. ScrollableList.qml is a copy of AppletsContainer.qml, so anything that
    // rots in one rots in both.
    struct RootScope
    {
        QString file;
        QString id;
    };

    const QList<RootScope> scopes = {
        {QStringLiteral("containment/package/contents/ui/layouts/AppletsContainer.qml"), QStringLiteral("appletsContainer")},
        {QStringLiteral("plasmoid/package/contents/ui/taskslayout/ScrollableList.qml"), QStringLiteral("flickableContainer")}};

    QStringList unresolved;
    for (const RootScope &scope : scopes) {
        const QSet<QString> declared = declaredMembers({scope.file});
        QVERIFY2(!declared.isEmpty(), qPrintable(QStringLiteral("no declarations found in %1").arg(scope.file)));
        unresolved << unresolvedReads(scope.id, declared, {repoPath(scope.file)});
    }

    QVERIFY2(unresolved.isEmpty(),
             qPrintable(QStringLiteral("alignment-state reads that resolve to undefined:\n  %1")
                            .arg(unresolved.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::commonTools_standardPath_dropsTheDeadReverseSearch()
{
    // Latte::standardPath took a localfirst bool that selected between a forward and a
    // reverse walk of GenericDataLocation. Every caller in the tree took the default, so
    // the reverse walk could never run -- and it is the kind of dead branch that reads
    // like a supported mode, so the next caller reaches for a flag that was never used.
    // Nothing behavioural can catch its return, hence the source-level guard. A caller that
    // needs a different order passes its own list to standardPathIn.
    const QString src = readRepoFile(QStringLiteral("app/tools/commontools.cpp"));
    QVERIFY2(!src.isEmpty(), "commontools.cpp is unreadable");

    const QString s = stripped(functionBody(src, QStringLiteral("QString standardPath(QString subPath)")));
    QVERIFY2(!s.isEmpty(), "standardPath(QString subPath) not found -- it must take the subPath alone");
    QVERIFY2(!s.contains(QStringLiteral("localfirst")),
             "standardPath must not keep a branch on localfirst, no caller ever passes it");
    QVERIFY2(!s.contains(QStringLiteral("}else{")),
             "standardPath must not keep the unreachable reverse-order search");

    const QString header = stripped(readRepoFile(QStringLiteral("app/tools/commontools.h")));
    QVERIFY2(!header.isEmpty(), "commontools.h is unreadable");
    QVERIFY2(header.contains(QStringLiteral("QStringstandardPath(QStringsubPath);")),
             "commontools.h must declare standardPath without the localFirst parameter");

    // The walk now lives in standardPathIn, where a flag would have to reappear.
    const QString walk = stripped(functionBody(src, QStringLiteral("QString standardPathIn(")));
    QVERIFY2(!walk.isEmpty(), "standardPathIn not found");
    QVERIFY2(!walk.contains(QStringLiteral("localfirst")),
             "standardPathIn takes the order from the caller's list, not from a flag");

    const QString importerHeader = stripped(readRepoFile(QStringLiteral("app/layouts/importer.h")));
    QVERIFY2(!importerHeader.isEmpty(), "importer.h is unreadable");
    QVERIFY2(!importerHeader.contains(QStringLiteral("QStringstandardPath(")),
             "the lookup lives in commontools; a caller that needs another search order passes its own list to standardPathIn");
}

void SourceGuardTest::orphanHeaderDeclarationsAreGone()
{
    // Declarations left behind by the port: no definition anywhere, no caller anywhere.
    // The private member functions cost nothing but a reader's time -- the linker would
    // have caught anyone calling them. The signals are the reason this guard exists: moc
    // defines them, so a stale signal keeps a meta-object slot alive and reads as a live
    // notification that nothing ever emits.
    //
    // This list is a known set, NOT an inventory of the tree. Finding these by "the name
    // occurs once tree-wide" structurally cannot see an orphan whose name collides with a
    // live symbol on another class, which is how the second half of this table stayed
    // hidden through two passes -- GlobalShortcuts::modifiersChanged behind
    // ModifierTracker's, View::containmentById behind ContextMenuLayerQuickItem's. Search
    // for `<Class>::<name>(` instead, and remember a declared-but-undefined member only
    // link-errors if something calls it.
    struct Orphan
    {
        const char *header;
        const char *name;
    };

    static const Orphan orphans[] = {
        {"app/lattecorona.h", "configurationShown"},
        {"app/wm/tracker/windowstracker.h", "enabledChangedForLayout"},
        {"app/layouts/synchronizer.h", "runningActicitiesChanged"},
        {"app/settings/universalsettings.h", "downloadWindowSizeChanged"},
        {"app/settings/universalsettings.h", "layoutsColumnWidthsChanged"},
        {"app/settings/universalsettings.h", "layoutsWindowSizeChanged"},
        {"app/view/effects.h", "backgroundRadiusIsEnabled"},
        {"app/plasma/extended/theme.h", "loadCompositingRoundness"},
        {"app/plasma/extended/theme.h", "compositingChanged"},
        {"app/layout/centrallayout.h", "importLocalLayout"},
        {"app/layouts/manager.h", "setMenuLayouts"},
        {"app/settings/exporttemplatedialog/exporttemplatehandler.h", "loadViewApplets"},
        {"app/settings/settingsdialog/settingsdialog.h", "setCurrentFreeActivitiesLayout"},
        {"app/shortcuts/globalshortcuts.h", "initModifiers"},
        {"containment/plugin/layoutmanager.h", "saveOption"},
        {"declarativeimports/core/environment.h", "loadPlasmaDesktopVersion"},
        {"plasmoid/plugin/smartlauncherbackend.h", "setupApplicationJobs"},
        //! found only by class-qualified search -- each of these shares its name with a live
        //! member of an unrelated class, so a bare grep reports the sibling and moves on
        {"app/shortcuts/globalshortcuts.h", "modifiersChanged"},
        {"app/settings/settingsdialog/settingsdialog.h", "initLayoutMenu"},
        {"app/settings/settingsdialog/settingsdialog.h", "showLayoutInformation"},
        {"app/settings/settingsdialog/settingsdialog.h", "showScreensInformation"},
        {"app/layout/abstractlayout.h", "setTextColor"},
        {"app/view/view.h", "initSignalingForLocationChangeSliding"},
        {"app/view/view.h", "updateAppletContainsMethod"},
        {"app/view/view.h", "containmentById"},
        {"app/settings/viewsdialog/viewscontroller.h", "sortByColumn"},
        {"app/settings/settingsdialog/tabpreferenceshandler.h", "borderlessMaximizedChanged"},
        //! signals: moc made each a real signal, and either nothing emitted it or nothing
        //! listened, so the declaration compiled and looked used
        {"app/lattecorona.h", "raiseViewsTemporaryChanged"},
        {"app/view/settings/primaryconfigview.h", "raiseDocksTemporaryChanged"},
        {"app/layout/abstractlayout.h", "fileChanged"},
        {"app/settings/settingsdialog/templateskeeper.h", "clipboardContentsChanged"},
        {"plasmoid/plugin/backend.h", "addLauncher"},
        {"app/view/view.h", "dockLocationChanged"},
    };

    for (const Orphan &orphan : orphans) {
        const QString rel = QString::fromUtf8(orphan.header);
        const QString name = QString::fromUtf8(orphan.name);
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));
        // Word-bounded, not contains(): saveOption is a prefix of the live saveOptions()
        // sitting a few lines above it in the same header.
        QVERIFY2(!src.contains(QRegularExpression(QStringLiteral("\\b%1\\b").arg(name))),
                 qPrintable(QStringLiteral("%1 still declares the orphan %2").arg(rel, name)));
    }

    // The signal's only handler. qmlloadcompile rejects a handler for a signal its type no
    // longer has, but only once the shell package stage is rebuilt; this catches it from the
    // source text alone.
    const QString tasksMain = readRepoFile(QStringLiteral("plasmoid/package/contents/ui/main.qml"));
    QVERIFY2(!tasksMain.isEmpty(), "plasmoid main.qml is unreadable");
    QVERIFY2(!withoutComments(tasksMain).contains(QStringLiteral("onAddLauncher")),
             "plasmoid main.qml still handles Backend::addLauncher, which no longer exists");

    // configurationShown was the only thing in lattecorona.h naming a PlasmaQuick type, and
    // that header reaches most of app/ -- put the include back and every one of those
    // translation units pays for QQmlEngine and QQuickWindow again.
    QVERIFY2(!readRepoFile(QStringLiteral("app/lattecorona.h")).contains(QStringLiteral("PlasmaQuick/ConfigView")),
             "lattecorona.h must not include <PlasmaQuick/ConfigView>, nothing in it needs the type");
}

void SourceGuardTest::mouseSensitivityChainIsGone()
{
    // UniversalSettings::sensitivity() hard-returned HighMouseSensitivity and the setter's
    // Q_EMIT was commented out, so the property never changed, never saved and never loaded --
    // the containment's single reader could only ever take the High branch. Half the chain
    // survived as commented-out code, which neither the compiler nor a behavioural test can
    // see, so reading the files is the only way to pin the removal.
    const QStringList files = {QStringLiteral("app/apptypes.h"),
                               QStringLiteral("app/settings/universalsettings.h"),
                               QStringLiteral("app/settings/universalsettings.cpp"),
                               QStringLiteral("app/data/preferencesdata.h"),
                               QStringLiteral("app/data/preferencesdata.cpp")};

    // Deliberately NOT withoutComments(): the load and save entries were already commented
    // out, and stripping comments would report them gone while they still sat in the file.
    // Case-insensitive catches m_sensitivity, setSensitivity, mouseSensitivity and
    // MOUSESENSITIVITY in one rule -- no live name in these five files contains the word.
    const QRegularExpression sensitivity(QStringLiteral("sensitivity"), QRegularExpression::CaseInsensitiveOption);

    for (const QString &rel : files) {
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));
        QVERIFY2(!src.contains(sensitivity),
                 qPrintable(QStringLiteral("%1 still names the mouse sensitivity chain").arg(rel)));
    }

    // MouseSensitivity was the only reason Latte::Settings carried a namespace meta-object.
    // ImportExport still needs one, and apptypes.cpp exists to give moc a translation unit.
    QVERIFY2(stripped(readRepoFile(QStringLiteral("app/apptypes.h"))).contains(QStringLiteral("Q_ENUM_NS(State);")),
             "ImportExport::State must keep its namespace meta-object");

    // The deletion stops at the enum. Latte::Settings itself is reopened by the whole
    // settings-dialog hierarchy, so removing the namespace instead takes ~30 headers with it.
    QVERIFY2(readRepoFile(QStringLiteral("app/settings/settingsdialog/tabpreferenceshandler.h"))
                 .contains(QStringLiteral("Latte::Settings::Dialog::SettingsDialog")),
             "the Latte::Settings namespace must survive, the settings dialog lives in it");

    // The uncreatable metaobject registration was the enum's only C++ reader. The QML module
    // it registered into stays: three live types are still imported from it.
    const QString corona = readRepoFile(QStringLiteral("app/lattecorona.cpp"));
    QVERIFY2(!corona.isEmpty(), "lattecorona.cpp is unreadable");
    QVERIFY2(!corona.contains(QStringLiteral("Latte::Settings::staticMetaObject")),
             "lattecorona.cpp still registers the Latte::Settings meta-object with QML");
    QVERIFY2(corona.contains(QStringLiteral("qmlRegisterType<Latte::BackgroundTracker>(\"org.kde.latte.private.app\"")),
             "org.kde.latte.private.app must keep its live registrations");

    // The containment binding was the only QML reader, and it must go BEFORE the registration:
    // a missing enum resolves to undefined rather than failing, which would silently pin
    // hoverPixelSensitivity at undefined and disable every parabolic hover comparison.
    const QString animations = readRepoFile(QStringLiteral("containment/package/contents/ui/abilities/Animations.qml"));
    QVERIFY2(!animations.isEmpty(), "containment Animations.qml is unreadable");
    QVERIFY2(!animations.contains(QRegularExpression(QStringLiteral("\\bLatteApp\\b"))),
             "containment Animations.qml still names the LatteApp module alias");
    QVERIFY2(!animations.contains(QStringLiteral("MouseSensitivity")),
             "containment Animations.qml still reads a MouseSensitivity enumerator");

    // metrics and settings were plumbed into AnimationsPrivate for the two dead branches alone.
    // The declaration must not outlive the assignment: QML errors on assigning a property that
    // does not exist, and at containment load that error takes the whole dock down.
    const QString privates = readRepoFile(QStringLiteral("containment/package/contents/ui/abilities/privates/AnimationsPrivate.qml"));
    QVERIFY2(!privates.isEmpty(), "AnimationsPrivate.qml is unreadable");
    QVERIFY2(!privates.contains(QRegularExpression(QStringLiteral("property\\s+\\w+\\s+(metrics|settings)\\b"))),
             "AnimationsPrivate.qml still declares the metrics/settings sinks only the dead branches read");
    QVERIFY2(privates.contains(QStringLiteral("property Item layouts")),
             "AnimationsPrivate.qml must keep layouts, the zoomFactor Binding walks it");

    const QString block = functionBody(readRepoFile(QStringLiteral("containment/package/contents/ui/main.qml")),
                                       QStringLiteral("Ability.Animations"));
    QVERIFY2(!block.isEmpty(), "the Ability.Animations block in main.qml was not found");
    QVERIFY2(!block.contains(QRegularExpression(QStringLiteral("\\b(metrics|settings)\\s*:"))),
             "main.qml still feeds metrics/settings to Ability.Animations");
}

void SourceGuardTest::containmentMain_loadTimeBindingsGuardLatteView()
{
    // latteView is null while main.qml loads, and its windowsTracker and visibility appear one
    // step after the view itself. A root binding that dereferences the chain unguarded throws a
    // TypeError into the log on every start. main.qml cannot be instantiated by the QML tests
    // (ContainmentItem root, attached Plasmoid), so the guarded forms are pinned as text.
    const QString src = withoutComments(readRepoFile(QStringLiteral("containment/package/contents/ui/main.qml")));
    QVERIFY2(!src.isEmpty(), "main.qml is unreadable");

    // functionBody takes the first match and brace-matches after it. A later readonly property
    // also contains this text, but the root binding comes first in the file.
    const QString maxLength = stripped(functionBody(src, QStringLiteral("property int maxLength:")));
    QVERIFY2(!maxLength.isEmpty(), "the maxLength binding in main.qml was not found");
    QVERIFY2(maxLength.contains(QStringLiteral("maximizeWhenMaximized&&latteView&&latteView.windowsTracker&&latteView.windowsTracker.currentScreen.existsWindowMaximized")),
             "maxLength reads latteView.windowsTracker without checking both for null");

    const QString all = stripped(src);
    QVERIFY2(all.contains(QStringLiteral("root.screenEdgeMarginEnabled&&latteView&&!latteView.byPassWM")),
             "hasFloatingGapInputEventsDisabled reads latteView.byPassWM without a null check");
    QVERIFY2(all.contains(QStringLiteral("Plasmoid.configuration.floatingGapIsMirrored&&latteView&&latteView.visibility&&latteView.visibility.mode===LatteCore.Types.AlwaysVisible")),
             "mirrorScreenGap reads latteView.visibility.mode without checking both for null");
}

void SourceGuardTest::editModeLogSinkExistsOnlyInDebugOutput()
{
    // View::debugLog and Interfaces::debugLog each carried a private copy of the same
    // O_NOFOLLOW/fdopen sink, so the process held two never-closed handles on one file.
    // Both must now forward to the single implementation in debugoutput.cpp.
    const QString sink = readRepoFile(QStringLiteral("app/debugoutput.cpp"));
    QVERIFY2(sink.contains(QStringLiteral("O_NOFOLLOW")) && sink.contains(QStringLiteral("fdopen")),
             "the edit-mode log sink must live in debugoutput.cpp");

    // One handle for the process lifetime is the whole point of the merge, and no behavioural
    // test can see it: O_APPEND plus a per-line fflush makes N handles byte-identical to one.
    // Drop the static and every call leaks a fresh descriptor, which is worse than the two this
    // replaced -- so pin it here.
    QVERIFY2(stripped(functionBody(sink, QStringLiteral("void editModeLog(const QString &msg)"))).contains(QStringLiteral("staticFILE*logfile")),
             "the sink must be a single process-lifetime handle, not one per call");

    struct Forwarder
    {
        const char *file;
        const char *signature;
    };

    static const Forwarder forwarders[] = {
        {"app/view/view.cpp", "void View::debugLog(const QString &msg) const"},
        {"app/declarativeimports/interfaces.cpp", "void Interfaces::debugLog(const QString &msg) const"},
    };

    for (const Forwarder &forwarder : forwarders) {
        const QString rel = QString::fromUtf8(forwarder.file);
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));
        QVERIFY2(!src.contains(QStringLiteral("O_NOFOLLOW")) && !src.contains(QStringLiteral("fdopen")),
                 qPrintable(QStringLiteral("%1 has grown its own copy of the edit-mode log sink").arg(rel)));

        const QString body = stripped(functionBody(src, QString::fromUtf8(forwarder.signature)));
        QVERIFY2(body.contains(QStringLiteral("DebugOutput::editModeLog(msg)")),
                 qPrintable(QStringLiteral("%1 must forward debugLog to DebugOutput::editModeLog").arg(rel)));
    }
}

void SourceGuardTest::namespaceConstantsNobodyReadsAreDeleted()
{
    // A const at namespace scope has internal linkage, so a SHOUTY name that appears exactly once
    // in its own .cpp -- the definition -- cannot be read from anywhere at all. Nothing in the
    // build says so: app/ compiles with -Wextra and no -Wall, and GCC leaves C++ out of
    // -Wunused-const-variable regardless, which is how eleven copy-pasted drawing margins piled up
    // unnoticed. Being dead was the lesser problem -- layoutnamedelegate.cpp declared
    // INDICATORCHANGESMARGIN = 2 beside the 5 that generictools.cpp actually draws that indicator
    // with, so reading the delegate told you the wrong geometry.
    //
    // Headers are deliberately out of scope: a constant declared there exists to be read from
    // other translation units, so the appears-once rule means nothing.
    static const QRegularExpression declaration(QStringLiteral("^(?:static\\s+)?const(?:expr)?\\s+[\\w:]+(?:\\s*<[^>]*>)?\\s*[*&]?\\s*([A-Z][A-Z0-9_]{2,})\\s*(?:=|\\{)"));

    const QStringList cppRoots = {QStringLiteral("app"), QStringLiteral("containment"), QStringLiteral("containmentactions"), QStringLiteral("declarativeimports"), QStringLiteral("plasmoid")};
    const QStringList sources = sourcesUnder(cppRoots, QStringLiteral("*.cpp"));
    QVERIFY2(sources.size() > 100, qPrintable(QStringLiteral("only %1 C++ sources walked, the roots are wrong").arg(sources.size())));

    int declarations = 0;
    QStringList unread;

    for (const QString &path : sources) {
        const QString raw = readFile(path);
        if (raw.isEmpty()) {
            continue;
        }

        const QString src = withoutComments(raw);
        const QStringList lines = src.split(QLatin1Char('\n'));

        for (const QString &line : lines) {
            const QRegularExpressionMatch m = declaration.match(line);
            if (!m.hasMatch()) {
                continue;
            }
            ++declarations;

            const QString name = m.captured(1);
            int uses = 0;
            QRegularExpressionMatchIterator it = QRegularExpression(QStringLiteral("\\b%1\\b").arg(name)).globalMatch(src);
            while (it.hasNext()) {
                it.next();
                ++uses;
            }

            if (uses == 1) {
                unread << QStringLiteral("%1: %2").arg(QFileInfo(path).fileName(), name);
            }
        }
    }

    //! a regex that has quietly stopped matching would report a spotless tree forever
    QVERIFY2(declarations > 20, qPrintable(QStringLiteral("only %1 namespace-scope constants recognised, the declaration pattern has drifted").arg(declarations)));

    unread.sort();
    QVERIFY2(unread.isEmpty(),
             qPrintable(QStringLiteral("namespace-scope constants nothing reads: %1").arg(unread.join(QStringLiteral(", ")))));
}

void SourceGuardTest::delegatePaintDropsItsUnreadLocals()
{
    // paint() runs per cell per repaint, and both of these threw their result away.
    // backgrounddelegate copied a whole QStyleOptionViewItem and then handed `option` to the draw
    // helpers anyway; layoutnamedelegate paid for a virtual model data() call and a QVariant
    // convert for a flag it never branched on. -Wunused-variable is off in this build, so a
    // reader is the only thing that catches them coming back.
    struct DeadLocal
    {
        const char *file;
        const char *signature;
        const char *local;
    };

    static const DeadLocal deadLocals[] = {
        {"app/settings/settingsdialog/delegates/backgrounddelegate.cpp",
         "void BackgroundDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const",
         "myOptions"},
        {"app/settings/settingsdialog/delegates/layoutnamedelegate.cpp",
         "void LayoutName::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const",
         "inMultiple"},
    };

    for (const DeadLocal &dead : deadLocals) {
        const QString rel = QString::fromUtf8(dead.file);
        const QString body = functionBody(withoutComments(readRepoFile(rel)), QString::fromUtf8(dead.signature));
        QVERIFY2(!body.isEmpty(), qPrintable(QStringLiteral("%1 paint() not found").arg(rel)));

        const QString local = QString::fromUtf8(dead.local);
        QVERIFY2(!QRegularExpression(QStringLiteral("\\b%1\\b").arg(local)).match(body).hasMatch(),
                 qPrintable(QStringLiteral("%1 paint() computes %2 and never reads it").arg(rel, local)));
    }
}

void SourceGuardTest::stdNamespaceIsNotReopened()
{
    // Adding an overload to the standard library's own namespace is undefined behaviour, and
    // for make_unique it is a plain redefinition against any C++14-or-later libstdc++. The one
    // that lived in extras.h was reachable only through a build flag no supported entry point
    // set, so it sat there as a landmine for whoever first turned it on.
    const QStringList cppRoots = {QStringLiteral("app"), QStringLiteral("containment"), QStringLiteral("containmentactions"),
                                  QStringLiteral("declarativeimports"), QStringLiteral("plasmoid"), QStringLiteral("shell"),
                                  QStringLiteral("tests")};

    //! written with escapes, so this file does not match its own guard and needs no exemption --
    //! an exemption here would blind the guard to the one file most likely to grow a copy
    static const QRegularExpression reopened(QStringLiteral("\\bnamespace\\s+std\\s*\\{"));

    QStringList sources = sourcesUnder(cppRoots, QStringLiteral("*.cpp"));
    sources << sourcesUnder(cppRoots, QStringLiteral("*.h"));
    QVERIFY2(sources.size() > 100, qPrintable(QStringLiteral("only %1 C++ sources walked, the roots are wrong").arg(sources.size())));

    for (const QString &path : std::as_const(sources)) {
        QVERIFY2(!reopened.match(withoutComments(readFile(path))).hasMatch(),
                 qPrintable(QStringLiteral("%1 reopens the standard library namespace").arg(relativeToRepo(path))));
    }
}

void SourceGuardTest::stringConnectsAreLimitedToRuntimeResolvedSites()
{
    // A SIGNAL()/SLOT() connect is only checked when it runs: a typo or a signature drift makes
    // connect() return false with one warning while the build stays green. Everything with a
    // compile-time form uses pointer-to-member. The four lines below are the ones that cannot:
    // QDBusConnection::connect takes its slot as a const char * and has no functor overload, and
    // the two QML ones name a signal that no C++ type declares (it lives in QML, or on a root
    // object of unknown type), so there is no member to point at.
    static const QHash<QString, QStringList> allowed = {
        {QStringLiteral("app/wm/abstractwindowinterface.cpp"),
         {QStringLiteral("SLOT(onVirtualDesktopNavigationWrappingAroundChanged(bool)));")}},
        {QStringLiteral("plasmoid/plugin/smartlauncherbackend.cpp"),
         {QStringLiteral("SLOT(update(QString, QMap<QString, QVariant>)))) {")}},
        {QStringLiteral("app/qmlobjectloader.cpp"),
         {QStringLiteral("connect(m_rootObject.data(), SIGNAL(visibleChanged(bool)), this, SLOT(onRootVisibleChanged(bool)));")}},
        {QStringLiteral("declarativeimports/core/dialog.cpp"),
         {QStringLiteral("m_visualParentConnections[0] = connect(visualParent(), SIGNAL(anchoredTooltipPositionChanged()) , this, SLOT(updateGeometry()));")}}};

    //! tests are left out on purpose: QSignalSpy and receivers() take the string form
    const QStringList cppRoots = {QStringLiteral("app"), QStringLiteral("containment"), QStringLiteral("containmentactions"),
                                  QStringLiteral("declarativeimports"), QStringLiteral("plasmoid"), QStringLiteral("shell")};

    //! written with escapes, so this file does not match its own pattern
    static const QRegularExpression stringConnect(QStringLiteral("\\b(SIGNAL|SLOT)\\s*\\("));

    QStringList sources = sourcesUnder(cppRoots, QStringLiteral("*.cpp"));
    sources << sourcesUnder(cppRoots, QStringLiteral("*.h"));
    QVERIFY2(sources.size() > 100, qPrintable(QStringLiteral("only %1 C++ sources walked, the roots are wrong").arg(sources.size())));

    QStringList offenders;
    QSet<QString> seen;

    for (const QString &path : std::as_const(sources)) {
        const QString rel = relativeToRepo(path);
        const QStringList lines = linesMatching(withoutComments(readFile(path)), stringConnect);
        const QStringList permitted = allowed.value(rel);

        for (const QString &line : lines) {
            if (permitted.contains(line)) {
                seen.insert(rel + QLatin1Char('|') + line);
            } else {
                offenders << QStringLiteral("%1 has an unexpected string connect: %2 -- use pointer-to-member").arg(rel, line);
            }
        }
    }

    for (auto it = allowed.constBegin(); it != allowed.constEnd(); ++it) {
        for (const QString &line : it.value()) {
            if (!seen.contains(it.key() + QLatin1Char('|') + line)) {
                offenders << QStringLiteral("%1 no longer has the exempted line %2 -- drop it from the table").arg(it.key(), line);
            }
        }
    }

    QVERIFY2(offenders.isEmpty(), qPrintable(offenders.join(QLatin1Char('\n'))));
}

void SourceGuardTest::configuredHeaderMacrosAreAllRead()
{
    // A #cmakedefine nobody reads keeps its whole chain alive: the CMake variable behind it,
    // whatever computes that variable, and the include path that lets the generated header
    // resolve. KF6_VERSION_MINOR cost two string(REGEX) calls and a status line at configure
    // time for a macro that appeared in no translation unit at all.
    const QStringList configRoots = {QStringLiteral("app"), QStringLiteral("declarativeimports")};
    const QStringList templates = sourcesUnder(configRoots, QStringLiteral("*.h.cmake"));
    QVERIFY2(!templates.isEmpty(), "no configured header templates found");

    // This tree configures in-source, so each generated header sits beside its own template and
    // #defines every name in it. Scanning those would let the question answer itself.
    QSet<QString> generated;
    for (const QString &tmpl : templates) {
        generated.insert(tmpl.chopped(QStringLiteral(".cmake").size()));
    }

    const QStringList cppRoots = {QStringLiteral("app"), QStringLiteral("containment"), QStringLiteral("containmentactions"),
                                  QStringLiteral("declarativeimports"), QStringLiteral("plasmoid"), QStringLiteral("tests")};
    QStringList sources = sourcesUnder(cppRoots, QStringLiteral("*.cpp"));
    sources << sourcesUnder(cppRoots, QStringLiteral("*.h"));
    QVERIFY2(sources.size() > 100, qPrintable(QStringLiteral("only %1 C++ sources walked, the roots are wrong").arg(sources.size())));

    QString corpus;
    for (const QString &path : std::as_const(sources)) {
        if (generated.contains(path)) {
            continue;
        }
        corpus += withoutStringBodies(withoutComments(readFile(path)));
    }

    static const QRegularExpression cmakedefine(QStringLiteral("^#cmakedefine(?:01)?\\s+(\\w+)"), QRegularExpression::MultilineOption);
    for (const QString &tmpl : templates) {
        QRegularExpressionMatchIterator it = cmakedefine.globalMatch(readFile(tmpl));
        int names = 0;
        while (it.hasNext()) {
            const QString name = it.next().captured(1);
            ++names;
            QVERIFY2(corpus.contains(QRegularExpression(QStringLiteral("\\b%1\\b").arg(name))),
                     qPrintable(QStringLiteral("%1 configures %2 and no C++ source reads it").arg(relativeToRepo(tmpl), name)));
        }
        QVERIFY2(names > 0, qPrintable(QStringLiteral("%1 parsed as having no #cmakedefine at all").arg(relativeToRepo(tmpl))));
    }
}

void SourceGuardTest::qmlSignalHandlersDeclareTheirParameters()
{
    // `onFoo: { ... mouseX ... }` only sees mouseX because Qt injects the signal's parameters into
    // the handler's scope, which Qt 6 deprecated and will eventually drop. The day it goes, the
    // read does not throw -- it resolves to undefined, so the hover anchor silently pins to 0 and
    // the parabolic effect stops following the mouse. Nothing compiles or lints this: the handler
    // stays valid QML either way. So require the arrow/function form, which names its parameters.
    //
    // Only the brace-bodied shape is injection-prone. An expression handler like
    // `onPressedChanged: button.pressedChanged(pressed)` reads its own object's property and is
    // not what this is after.
    const QStringList shippedQml = qmlSourcesUnder({QStringLiteral("containment"),
                                                    QStringLiteral("plasmoid"),
                                                    QStringLiteral("declarativeimports"),
                                                    QStringLiteral("shell"),
                                                    QStringLiteral("indicators")});
    QVERIFY2(shippedQml.size() > 100, "found suspiciously few QML sources to scan");

    static const QRegularExpression signalDecl(QStringLiteral("^\\s*signal\\s+([A-Za-z_]\\w*)\\s*\\(\\s*[^)\\s][^)]*\\)"),
                                               QRegularExpression::MultilineOption);

    QStringList injected;
    for (const QString &abs : shippedQml) {
        const QString src = withoutComments(readFile(abs));
        QSet<QString> handlers;
        QRegularExpressionMatchIterator it = signalDecl.globalMatch(src);
        while (it.hasNext()) {
            const QString name = it.next().captured(1);
            handlers.insert(QStringLiteral("on%1%2").arg(name.left(1).toUpper(), name.mid(1)));
        }
        if (handlers.isEmpty()) {
            continue;
        }

        const QStringList lines = src.split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size(); ++i) {
            for (const QString &handler : std::as_const(handlers)) {
                if (lines.at(i).contains(QRegularExpression(QStringLiteral("^\\s*%1\\s*:\\s*\\{\\s*$").arg(handler)))) {
                    injected << QStringLiteral("%1:%2  %3").arg(relativeToRepo(abs)).arg(i + 1).arg(handler);
                }
            }
        }
    }

    QVERIFY2(injected.isEmpty(),
             qPrintable(QStringLiteral("signal handlers relying on deprecated parameter injection:\n  %1")
                            .arg(injected.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::parabolicRelaysDropTheirUnreadScales()
{
    // Both scale relays banked applyParabolicEffect's return in a `var scales` nothing ever read.
    // The trap is that the call is not a getter: it emits sglUpdateLower/HigherItemScale and IS the
    // relay, so "delete the dead assignment" reads as "delete the line" and quietly reduces the
    // parabolic effect to zooming the hovered item alone. Pin both halves -- the call stays, the
    // local does not come back.
    static const char *relays[] = {"containment/package/contents/ui/applet/ParabolicArea.qml",
                                   "declarativeimports/abilities/items/basicitem/ParabolicEventsArea.qml"};

    for (const char *relay : relays) {
        const QString rel = QString::fromUtf8(relay);
        const QString src = withoutComments(readRepoFile(rel));
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 unreadable").arg(rel)));

        QVERIFY2(src.contains(QRegularExpression(QStringLiteral("\\bapplyParabolicEffect\\s*\\("))),
                 qPrintable(QStringLiteral("%1 no longer relays through applyParabolicEffect").arg(rel)));
        QVERIFY2(!src.contains(QRegularExpression(QStringLiteral("[^=!<>]=\\s*[^=;\\n]*\\bapplyParabolicEffect\\s*\\("))),
                 qPrintable(QStringLiteral("%1 assigns applyParabolicEffect's return to a local nothing reads").arg(rel)));
    }
}

void SourceGuardTest::stackViewSlidesShareOneTransition()
{
    // The settings dialog and the indicator sub-options run the same page slide. Written
    // inline it was eight copies of `duration: 350` across two files, so retuning the slide
    // meant finding all eight; miss one and the two halves of a swap disagree.
    const QString componentRel = QStringLiteral("shell/package/contents/controls/SlidingReplaceTransition.qml");
    const QString component = withoutComments(readRepoFile(componentRel));
    QVERIFY2(!component.isEmpty(), qPrintable(QStringLiteral("%1 unreadable").arg(componentRel)));
    QCOMPARE(component.count(QStringLiteral("350")), 1);

    const QRegularExpression duration(QStringLiteral("duration\\s*:\\s*350"));
    const QRegularExpression inlineReplace(QStringLiteral("replace(Enter|Exit)\\s*:\\s*Transition\\b"));

    QStringList strays;
    QDirIterator it(repoPath(QStringLiteral("shell")),
                    QStringList() << QStringLiteral("*.qml"), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString abs = it.next();
        const QString rel = relativeToRepo(abs);
        if (rel == componentRel) {
            continue;
        }

        const QString src = withoutComments(readFile(abs));
        if (src.contains(duration)) {
            strays << QStringLiteral("%1  writes a raw 350ms animation; the page slide's duration belongs to the shared component").arg(rel);
        }
        if (src.contains(inlineReplace)) {
            strays << QStringLiteral("%1  declares a replace transition inline").arg(rel);
        }
    }
    QVERIFY2(strays.isEmpty(),
             qPrintable(QStringLiteral("page slides that did not move to SlidingReplaceTransition:\n  %1").arg(strays.join(QStringLiteral("\n  ")))));

    // The distance stays the caller's. The dock settings pages travel the width of the
    // background behind the stack, not the stack's own -- that one is `currentItem ?
    // currentItem.width : 0` and would collapse the slide into a motionless fade.
    const QString dock = stripped(withoutComments(readRepoFile(QStringLiteral("shell/package/contents/configuration/LatteDockConfiguration.qml"))));
    QCOMPARE(dock.count(QStringLiteral("LatteExtraControls.SlidingReplaceTransition{")), 2);
    QCOMPARE(dock.count(QStringLiteral("slideWidth:pagesBackground.width")), 2);
    QCOMPARE(dock.count(QStringLiteral("forward:pagesStackView.forwardSliding")), 2);

    const QString effects = stripped(withoutComments(readRepoFile(QStringLiteral("shell/package/contents/configuration/pages/EffectsConfig.qml"))));
    QCOMPARE(effects.count(QStringLiteral("LatteExtraControls.SlidingReplaceTransition{")), 2);
    QCOMPARE(effects.count(QStringLiteral("slideWidth:indicatorsStackView.width")), 2);
    QCOMPARE(effects.count(QStringLiteral("forward:indicatorsStackView.forwardSliding")), 2);
}

void SourceGuardTest::kwinReshowRetriesAreNamedAndHandledOnce()
{
    // KWin hides every view when an activity stops. The View and its SubWindow helpers each
    // answer with two retries, one early and one late, and each wrote both raw millisecond
    // counts and both timeout bodies out twice -- four edits to retune one delay, and two
    // handlers that had already been kept in sync by hand.
    const QString view = stripped(withoutComments(readRepoFile(QStringLiteral("app/view/view.cpp"))));
    QVERIFY2(!view.isEmpty(), "view.cpp unreadable");
    QCOMPARE(view.count(QStringLiteral("constexprintKWINHACKEARLYRETRYMS=400;")), 1);
    QCOMPARE(view.count(QStringLiteral("constexprintKWINHACKLATERETRYMS=2500;")), 1);
    QCOMPARE(view.count(QStringLiteral("m_visibleHackTimer1.setInterval(KWINHACKEARLYRETRYMS);")), 1);
    QCOMPARE(view.count(QStringLiteral("m_visibleHackTimer2.setInterval(KWINHACKLATERETRYMS);")), 1);
    QCOMPARE(view.count(QStringLiteral("applyActivitiesToWindows();showHiddenViewFromActivityStopping();Q_EMITactivitiesChanged();")), 1);

    // Both retries stay appended to connectionsLayout: that list is the only handle
    // setLayout()'s disconnect sweep has, and a survivor fires against the replaced layout.
    QCOMPARE(view.count(QStringLiteral("connectionsLayout<<connect(&m_visibleHackTimer1,&QTimer::timeout,this,&View::restoreViewFromActivityStopping);")), 1);
    QCOMPARE(view.count(QStringLiteral("connectionsLayout<<connect(&m_visibleHackTimer2,&QTimer::timeout,this,&View::restoreViewFromActivityStopping);")), 1);

    const QString sub = stripped(withoutComments(readRepoFile(QStringLiteral("app/view/helpers/subwindow.cpp"))));
    QVERIFY2(!sub.isEmpty(), "subwindow.cpp unreadable");
    QCOMPARE(sub.count(QStringLiteral("constexprintKWINHACKEARLYRETRYMS=400;")), 1);
    QCOMPARE(sub.count(QStringLiteral("constexprintKWINHACKLATERETRYMS=2500;")), 1);
    QCOMPARE(sub.count(QStringLiteral("m_visibleHackTimer1.setInterval(KWINHACKEARLYRETRYMS);")), 1);
    QCOMPARE(sub.count(QStringLiteral("m_visibleHackTimer2.setInterval(KWINHACKLATERETRYMS);")), 1);
    QCOMPARE(sub.count(QStringLiteral("show();Q_EMITforcedShown();")), 1);

    // Same constraint on the destructor's sweep over connectionsHack.
    QCOMPARE(sub.count(QStringLiteral("connectionsHack<<connect(&m_visibleHackTimer1,&QTimer::timeout,this,&SubWindow::enforceReshow);")), 1);
    QCOMPARE(sub.count(QStringLiteral("connectionsHack<<connect(&m_visibleHackTimer2,&QTimer::timeout,this,&SubWindow::enforceReshow);")), 1);
}

void SourceGuardTest::latteQmlModulesShipNoUnreachableFiles()
{
    // A .qml inside an installed QML module has exactly two ways in: a qmldir export, which makes it
    // a type any third-party indicator can import, or an instantiation by name from other QML. The
    // module is installed with install(DIRECTORY), so no build file names the individual files and
    // nothing notices when the last reader of one goes away -- three files under components/private/
    // were reachable only from commented-out Plasma 5 code and still shipped to every user's import
    // path, reading like live code the whole time.
    const QStringList packages = {QStringLiteral("containment"),
                                  QStringLiteral("plasmoid"),
                                  QStringLiteral("declarativeimports"),
                                  QStringLiteral("shell"),
                                  QStringLiteral("indicators")};

    const QStringList sources = qmlSourcesUnder(packages);
    QVERIFY2(sources.size() > 50, qPrintable(QStringLiteral("only %1 QML files walked, the roots are wrong").arg(sources.size())));

    // A name surviving only in a comment is not a reader: every ref below is checked against the
    // comment-free body, which is the whole reason the dead private/ files looked used.
    QHash<QString, QString> readable;
    for (const QString &path : sources) {
        readable.insert(path, withoutComments(readFile(path)));
    }

    QStringList unreachable;
    int checked = 0;

    for (const QString &path : sources) {
        // Only declarativeimports/ installs as QML modules. A package file under shell/ or
        // containment/ is reached by path from its own package, so the rule does not apply.
        if (!path.contains(QStringLiteral("/declarativeimports/"))) {
            continue;
        }
        ++checked;

        const QFileInfo info(path);

        bool exported = false;
        const QStringList qmldirLines = readFile(info.absolutePath() + QStringLiteral("/qmldir")).split(QLatin1Char('\n'));
        for (const QString &line : qmldirLines) {
            if (line.simplified().split(QLatin1Char(' ')).contains(info.fileName())) {
                exported = true;
                break;
            }
        }
        if (exported) {
            continue;
        }

        // Base names are unique among the files that are not exported, so a whole-word match tells
        // "somebody instantiates this" from "nobody does" without parsing QML.
        const QRegularExpression use(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(info.completeBaseName())));
        bool referenced = false;
        for (auto it = readable.constBegin(); it != readable.constEnd(); ++it) {
            if (it.key() == path) {
                continue;
            }
            if (it.value().contains(use)) {
                referenced = true;
                break;
            }
        }

        if (!referenced) {
            unreachable << relativeToRepo(path);
        }
    }

    QVERIFY2(checked > 40, qPrintable(QStringLiteral("only %1 module QML files checked, the roots are wrong").arg(checked)));
    unreachable.sort();
    QVERIFY2(unreachable.isEmpty(),
             qPrintable(QStringLiteral("installed QML modules ship files nothing can reach -- neither exported in their qmldir nor instantiated anywhere: %1").arg(unreachable.join(QStringLiteral(", ")))));
}

void SourceGuardTest::qmldirExportsResolveToTheirFiles()
{
    // A qmldir line is the module's public declaration of a type and the only thing that makes it
    // importable from outside this tree. Delete the .qml without the line and the installed module
    // keeps offering a type whose file is gone -- an error that surfaces in whichever third-party
    // applet imports it, never here. qmlloadcompile cannot catch it either: it enumerates the files
    // that exist, so an export pointing at nothing is invisible to it by construction.
    const QStringList qmldirs = sourcesUnder({QStringLiteral("containment"), QStringLiteral("plasmoid"), QStringLiteral("declarativeimports")},
                                             QStringLiteral("qmldir"));
    QVERIFY2(qmldirs.size() >= 8, qPrintable(QStringLiteral("only %1 qmldir files walked, the roots are wrong").arg(qmldirs.size())));

    static const QRegularExpression exportLine(QStringLiteral("^\\s*(?:singleton\\s+)?\\w+\\s+[\\d.]+\\s+(\\S+\\.qml)\\s*$"));

    QStringList dangling;
    int exports = 0;

    for (const QString &path : qmldirs) {
        const QString dir = QFileInfo(path).absolutePath();
        const QStringList lines = readFile(path).split(QLatin1Char('\n'));

        for (const QString &line : lines) {
            const QRegularExpressionMatch m = exportLine.match(line);
            if (!m.hasMatch()) {
                continue;
            }
            ++exports;

            if (!QFileInfo::exists(QStringLiteral("%1/%2").arg(dir, m.captured(1)))) {
                dangling << QStringLiteral("%1 exports a missing %2").arg(relativeToRepo(path), m.captured(1));
            }
        }
    }

    QVERIFY2(exports > 50, qPrintable(QStringLiteral("only %1 qmldir exports parsed, the line pattern is wrong").arg(exports)));
    QVERIFY2(dangling.isEmpty(), qPrintable(dangling.join(QStringLiteral("; "))));
}

void SourceGuardTest::comboBoxDropsItsDeadMobileTextMachinery()
{
    const QString raw = readRepoFile(QStringLiteral("declarativeimports/components/ComboBox.qml"));
    QVERIFY2(!raw.isEmpty(), "ComboBox.qml not found");

    // The editable/tablet-mode TextField path was commented out well before the Qt6 port and never
    // came back -- nothing in the tree sets `editable`. It kept two cursor delegates, a mobile
    // selection toolbar and an `undefinedCursor` Component alive on paper, all of them named only
    // from inside the comment, plus a `theme.buttonTextColor` that stopped existing in Plasma 6.
    const QStringList dead = {QStringLiteral("MobileCursor"),
                              QStringLiteral("MobileTextActionsToolBar"),
                              QStringLiteral("undefinedCursor"),
                              QStringLiteral("T.TextField"),
                              QStringLiteral("theme.buttonTextColor"),
                              QStringLiteral("console.log"),
                              // Screen.devicePixelRatio inside that block was the only thing this import was for.
                              QStringLiteral("import QtQuick.Window")};
    for (const QString &name : dead) {
        QVERIFY2(!raw.contains(name), qPrintable(QStringLiteral("ComboBox.qml still carries the dead %1").arg(name)));
    }

    // The trap: TextFieldFocus reads exactly as dead as the rest -- it is only ever visible when
    // `editable` is set, which nothing does -- but the background's opacity binding reads its id, so
    // removing it turns that binding into a ReferenceError and the transparent button stops hiding.
    const QString live = stripped(withoutComments(raw));
    QVERIFY2(live.contains(QStringLiteral("Private.TextFieldFocus{id:textFieldPrivate")),
             "ComboBox.qml must keep Private.TextFieldFocus: its id is read by the background opacity binding");
    QVERIFY2(live.contains(QStringLiteral("textFieldPrivate.state!==\"hover\"")),
             "the background opacity binding must still read textFieldPrivate.state");
    QVERIFY2(live.contains(QStringLiteral("Private.ButtonShadow{")),
             "ComboBox.qml must keep the live Private.ButtonShadow");

    // ItemDelegate's only tie to private/ was a commented-out background line. The import has to go
    // with it, or the file keeps importing a directory it no longer takes anything from.
    const QString delegate = readRepoFile(QStringLiteral("declarativeimports/components/ItemDelegate.qml"));
    QVERIFY2(!delegate.isEmpty(), "ItemDelegate.qml not found");
    QVERIFY2(!delegate.contains(QStringLiteral("DefaultListItemBackground")),
             "ItemDelegate.qml still names the deleted DefaultListItemBackground");
    QVERIFY2(!delegate.contains(QStringLiteral("import \"private\"")),
             "ItemDelegate.qml imports private/ but instantiates nothing from it");

    // Slider is the other live consumer of private/, and the reason the directory has to survive.
    QVERIFY2(withoutComments(readRepoFile(QStringLiteral("declarativeimports/components/Slider.qml"))).contains(QStringLiteral("Private.RoundShadow")),
             "Slider.qml must keep the live Private.RoundShadow");
}

void SourceGuardTest::dataLayerIncludesStayInsideTheDataLayer()
{
    // app/data is the plain-value layer. Reaching up into the ScreenPool service or the
    // AbstractLayout class for one constant each pulled QObject, QScreen, KConfig and Plasma
    // headers into every translation unit that touches a table row.
    const QDir dataDir(repoPath(QStringLiteral("app/data")));
    const QStringList names = dataDir.entryList(QStringList() << QStringLiteral("*.h") << QStringLiteral("*.cpp"), QDir::Files);
    QVERIFY2(names.contains(QStringLiteral("viewdata.h")) && names.contains(QStringLiteral("layoutdata.h")),
             "app/data was not listed");

    const QStringList allowed = {QStringLiteral("../layout/layouttypes.h"), QStringLiteral("../tools/commontools.h")};
    static const QRegularExpression upward(QStringLiteral("^\\s*#\\s*include\\s+\"(\\.\\./[^\"]+)\""), QRegularExpression::MultilineOption);
    for (const QString &name : names) {
        const QString src = withoutComments(readFile(dataDir.filePath(name)));
        QVERIFY2(!src.isEmpty(), qPrintable(name + QStringLiteral(" is unreadable")));
        QRegularExpressionMatchIterator it = upward.globalMatch(src);
        while (it.hasNext()) {
            const QString inc = it.next().captured(1);
            QVERIFY2(allowed.contains(inc),
                     qPrintable(QStringLiteral("app/data/%1 includes %2 from outside the data layer").arg(name, inc)));
        }
    }

    // The enum header has to stay a leaf, or the data layer inherits whatever it pulls in.
    const QString types = withoutComments(readRepoFile(QStringLiteral("app/layout/layouttypes.h")));
    QVERIFY2(!types.isEmpty(), "app/layout/layouttypes.h is missing");
    QVERIFY2(!types.contains(QStringLiteral("class ")), "layouttypes.h declares a class");
    QVERIFY2(!types.contains(QStringLiteral("#include \"")), "layouttypes.h includes a local header");

    // Without the header in the source list moc never generates the namespace meta-object, and
    // that only fails at link time where something uses it.
    QVERIFY2(readRepoFile(QStringLiteral("app/layout/CMakeLists.txt")).contains(QStringLiteral("layouttypes.h")),
             "app/layout/CMakeLists.txt does not list layouttypes.h for moc");

    // The sentinels live in the data layer; the service and the round-trip test must not
    // carry their own literals.
    const QString pool = withoutComments(readRepoFile(QStringLiteral("app/screenpool.h")));
    QVERIFY2(!pool.isEmpty(), "app/screenpool.h is unreadable");
    static const QRegularExpression literal(QStringLiteral("\\b(FIRSTSCREENID|NOSCREENID)\\s*=\\s*-?\\d"));
    QVERIFY2(!pool.contains(literal), "screenpool.h defines a screen id sentinel as a literal");
    const QString rt = withoutComments(readRepoFile(QStringLiteral("tests/storageroundtriptest.cpp")));
    QVERIFY2(!rt.isEmpty(), "tests/storageroundtriptest.cpp is unreadable");
    QVERIFY2(!rt.contains(literal), "storageroundtriptest.cpp hand-copies a screen id sentinel");
}

void SourceGuardTest::plasmaScreenPoolHasOneOwner()
{
    // The engine built a PlasmaExtended::ScreenPool that nothing read: a second primary-output
    // watcher and a second plasmashellrc reparse on every change. BackgroundCache builds the pool
    // that is actually used. The runtime test sees the child object; this sees the accessors and
    // the unused member, which it cannot.
    const QStringList files = {QStringLiteral("app/coronaengine.h"),
                               QStringLiteral("app/coronaengine.cpp"),
                               QStringLiteral("app/lattecorona.h"),
                               QStringLiteral("app/lattecorona.cpp")};

    for (const QString &rel : files) {
        const QString src = withoutComments(readRepoFile(rel));
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));
        QVERIFY2(!src.contains(QStringLiteral("plasmaScreenPool")),
                 qPrintable(QStringLiteral("%1 still names plasmaScreenPool").arg(rel)));
        QVERIFY2(!src.contains(QStringLiteral("PlasmaExtended::ScreenPool")),
                 qPrintable(QStringLiteral("%1 still names PlasmaExtended::ScreenPool").arg(rel)));
        QVERIFY2(!src.contains(QStringLiteral("plasma/extended/screenpool.h")),
                 qPrintable(QStringLiteral("%1 still includes plasma/extended/screenpool.h").arg(rel)));
    }

    // Word-bounded: m_screensGroup is live.
    QVERIFY2(!withoutComments(readRepoFile(QStringLiteral("app/plasma/extended/screenpool.h"))).contains(QRegularExpression(QStringLiteral("\\bm_screens\\b"))),
             "PlasmaExtended::ScreenPool::m_screens is declared and never used");

    // The pool that remains, so this guard cannot pass by the class disappearing.
    QVERIFY2(stripped(withoutComments(readRepoFile(QStringLiteral("app/plasma/extended/backgroundcache.cpp")))).contains(QStringLiteral("m_pool=newScreenPool(this);")),
             "BackgroundCache must keep building the Plasma screen pool");
}

void SourceGuardTest::enumsNobodyReadsAreGone()
{
    // Read as raw text on purpose: half of what tasktools.h used to carry was commented-out
    // declarations of functions nobody defined, which the compiler cannot see come back.
    const QString config = readRepoFile(QStringLiteral("app/view/settings/primaryconfigview.h"));
    QVERIFY2(!config.isEmpty(), "primaryconfigview.h is unreadable");
    QVERIFY2(!config.contains(QRegularExpression(QStringLiteral("\\bConfigViewType\\b"))),
             "primaryconfigview.h still declares the unread ConfigViewType");

    const QString tasktools = readRepoFile(QStringLiteral("app/wm/tasktools.h"));
    QVERIFY2(!tasktools.isEmpty(), "tasktools.h is unreadable");
    for (const QString &name : {QStringLiteral("UrlComparisonMode"), QStringLiteral("launcherUrlsMatch"), QStringLiteral("appsMatch")}) {
        QVERIFY2(!tasktools.contains(name), qPrintable(QStringLiteral("tasktools.h still names %1").arg(name)));
    }
    QVERIFY2(!tasktools.contains(QRegularExpression(QStringLiteral("^//"), QRegularExpression::MultilineOption)),
             "tasktools.h has a column-0 // line: no commented-out declarations here; write prose as a /** */ block");

    const QString types = readRepoFile(QStringLiteral("app/apptypes.h"));
    QVERIFY2(!types.isEmpty(), "apptypes.h is unreadable");
    QVERIFY2(!types.contains(QRegularExpression(QStringLiteral("\\bUpdatedState\\b"))),
             "apptypes.h still declares ImportExport::UpdatedState, which nothing returns");
}

void SourceGuardTest::centralLayout_doesNotReuseTheBaseConfigNames()
{
    // A member of CentralLayout named like AbstractLayout's hides it without overriding it, and an
    // unqualified call or connect left on the old name still compiles and runs only the base half,
    // so the central keys silently stop loading or saving. The names must stay distinct.
    for (const QString &rel : {QStringLiteral("app/layout/centrallayout.h"), QStringLiteral("app/layout/centrallayout.cpp")}) {
        const QString src = withoutComments(readRepoFile(rel));
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));

        for (const QString &pattern : {QStringLiteral("\\bloadConfig\\b"), QStringLiteral("\\bsaveConfig\\b"), QStringLiteral("\\binit\\s*\\(")}) {
            QVERIFY2(!src.contains(QRegularExpression(pattern)),
                     qPrintable(QStringLiteral("%1 uses a name AbstractLayout already owns (%2)").arg(rel, pattern)));
        }
    }

    const QString header = withoutComments(readRepoFile(QStringLiteral("app/layout/centrallayout.h")));
    for (const QString &name : {QStringLiteral("loadCentralConfig"), QStringLiteral("saveCentralConfig"), QStringLiteral("initCentral")}) {
        QVERIFY2(header.contains(name), qPrintable(QStringLiteral("centrallayout.h no longer declares %1").arg(name)));
    }
}

void SourceGuardTest::layout_deadTypeEnumIsGone()
{
    // Layout::Type existed to tell the three layout classes apart, and its Shared member named a
    // subclass this fork does not have. Its one remaining reader was a qDebug on a pointer already
    // statically typed CentralLayout*, so the enum answered a question nobody could ask. Enum,
    // Q_ENUM_NS, the three type() declarations and the three definitions go together -- a leftover
    // declaration with no definition only link-errors if something calls it.
    const QStringList files = {QStringLiteral("app/layout/abstractlayout.h"),
                               QStringLiteral("app/layout/layouttypes.h"),
                               QStringLiteral("app/layout/abstractlayout.cpp"),
                               QStringLiteral("app/layout/genericlayout.h"),
                               QStringLiteral("app/layout/genericlayout.cpp"),
                               QStringLiteral("app/layout/centrallayout.h"),
                               QStringLiteral("app/layout/centrallayout.cpp")};

    for (const QString &rel : files) {
        const QString src = withoutComments(readRepoFile(rel));
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));

        // Matches every form the member took: `virtual Type type()`, `Type type() ... override`,
        // `Layout::Type type() ... override` and the three `Type <Class>::type()` definitions.
        // Anchoring on the RETURN type is what keeps this off View::type(), QEvent::type() and the
        // rest of the tree's several dozen unrelated type() members.
        QVERIFY2(!src.contains(QRegularExpression(QStringLiteral("\\bType\\s+(?:\\w+::)?type\\s*\\(\\s*\\)"))),
                 qPrintable(QStringLiteral("%1 still declares or defines a Layout::Type type()").arg(rel)));
        QVERIFY2(!stripped(src).contains(QStringLiteral("Q_ENUM_NS(Type)")),
                 qPrintable(QStringLiteral("%1 still exposes Type to the meta-object system").arg(rel)));
        QVERIFY2(!src.contains(QRegularExpression(QStringLiteral("\\benum\\s+Type\\b"))),
                 qPrintable(QStringLiteral("%1 still declares enum Type").arg(rel)));
    }

    // Shared named a layout class this fork removed; abstractlayout.h holds the tree's only
    // occurrence of the bare word, which makes it a sentinel that cannot collide.
    const QString h = readRepoFile(QStringLiteral("app/layout/abstractlayout.h"));
    QVERIFY2(!h.contains(QRegularExpression(QStringLiteral("\\bShared\\b"))),
             "abstractlayout.h still names the Shared layout type");

    // The deletion must stop at the enum. Q_NAMESPACE and the namespace meta-object it declares are
    // what BackgroundStyle's Q_ENUM_NS still needs, and BackgroundStyle is live.
    const QString types = readRepoFile(QStringLiteral("app/layout/layouttypes.h"));
    QVERIFY2(stripped(types).contains(QStringLiteral("Q_NAMESPACE")),
             "Layout's Q_NAMESPACE must survive, BackgroundStyle is registered against it");
    QVERIFY2(stripped(types).contains(QStringLiteral("Q_ENUM_NS(BackgroundStyle)")),
             "BackgroundStyle must stay registered in the Layout namespace meta-object");
    QVERIFY2(stripped(h).contains(QStringLiteral("#include\"layouttypes.h\"")),
             "abstractlayout.h must include layouttypes.h, which carries the Layout namespace enum");

    // The only caller. Dropping the token but keeping the label leaves a log line whose text no
    // longer matches what it prints.
    const QString save = functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/layoutscontroller.cpp")),
                                      QStringLiteral("void Layouts::save()"));
    QVERIFY2(!save.isEmpty(), "Layouts::save() not found");
    QVERIFY2(!save.contains(QStringLiteral("->type()")),
             "Layouts::save() still calls a layout type()");
    QVERIFY2(!save.contains(QStringLiteral("of Type:")),
             "Layouts::save() still labels a log line with a layout type it no longer prints");
}

void SourceGuardTest::view_isSingleIsOriginalViewOnly()
{
    // Only OriginalView ever had an answer worth asking for -- ClonedView returned a constant false
    // and the sole call site is OriginalView's own private syncClonesToScreens(). The base pure
    // virtual and ClonedView's override have to go in the same edit: delete view.h's declaration
    // alone and ClonedView is "marked override but does not override"; drop OriginalView's override
    // keyword first and that one fails instead.
    const QStringList cleared = {QStringLiteral("app/view/view.h"),
                                 QStringLiteral("app/view/clonedview.h"),
                                 QStringLiteral("app/view/clonedview.cpp")};

    for (const QString &rel : cleared) {
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));
        QVERIFY2(!src.contains(QStringLiteral("isSingle")),
                 qPrintable(QStringLiteral("%1 still mentions isSingle").arg(rel)));
    }

    // View stays abstract on its own account; nothing here should have taken the other three with it.
    const QString view = stripped(readRepoFile(QStringLiteral("app/view/view.h")));
    for (const QString &pure : {QStringLiteral("virtualboolisCloned()const=0;"),
                                QStringLiteral("virtualboolisOriginal()const=0;"),
                                QStringLiteral("virtualLatte::Types::ScreensGroupscreensGroup()const=0;")}) {
        QVERIFY2(view.contains(pure),
                 qPrintable(QStringLiteral("view.h must keep %1").arg(pure)));
    }

    // The absence of `override` is the assertion: it is what proves the base virtual really went,
    // rather than the declaration having merely moved.
    const QString oh = stripped(readRepoFile(QStringLiteral("app/view/originalview.h")));
    QVERIFY2(oh.contains(QStringLiteral("boolisSingle()const;")),
             "OriginalView must keep isSingle(), without an override keyword");
    QVERIFY2(!oh.contains(QStringLiteral("boolisSingle()constoverride;")),
             "OriginalView::isSingle() overrides nothing any more");

    // Its one caller is a private Q_SLOT of the same class, so the declaration belongs below the
    // public block -- keeping it public advertises an API nothing outside the class uses.
    const int at = oh.indexOf(QStringLiteral("boolisSingle()const;"));
    const int firstPrivate = oh.indexOf(QStringLiteral("private:"));
    QVERIFY2(firstPrivate != -1, "originalview.h has no private section");
    QVERIFY2(at > firstPrivate, "OriginalView::isSingle() is still declared in the public block");

    QVERIFY2(stripped(readRepoFile(QStringLiteral("app/view/originalview.cpp"))).contains(QStringLiteral("boolOriginalView::isSingle()const")),
             "OriginalView::isSingle() lost its definition");
}

void SourceGuardTest::layout_genericVirtualsMatchOverrides()
{
    // GenericLayout carried `virtual` on eleven members while CentralLayout, its only subclass,
    // overrode three. A virtual nobody overrides reads as an extension point and invites one.
    // Going the other way is worse and compiles clean: strip `virtual` from isCurrent and every
    // GenericLayout* call site silently stops reaching CentralLayout's answer.
    const QString h = stripped(readRepoFile(QStringLiteral("app/layout/genericlayout.h")));
    QVERIFY2(!h.isEmpty(), "genericlayout.h is unreadable");

    const QStringList deVirtualized = {QStringLiteral("QList<Latte::View*>viewsWithPlasmaShortcuts();"),
                                       QStringLiteral("QList<Latte::View*>latteViews();"),
                                       QStringLiteral("QList<Latte::View*>onlyOriginalViews();"),
                                       QStringLiteral("voidsyncLatteViewsToScreens();"),
                                       QStringLiteral("voidunloadContainments();"),
                                       QStringLiteral("voidsetLastConfigViewFor(Latte::View*view);"),
                                       QStringLiteral("Latte::View*lastConfigViewFor();"),
                                       QStringLiteral("voidaddView(Plasma::Containment*containment);")};

    for (const QString &decl : deVirtualized) {
        QVERIFY2(h.contains(decl),
                 qPrintable(QStringLiteral("genericlayout.h no longer declares %1").arg(decl)));
        QVERIFY2(!h.contains(QStringLiteral("virtual%1").arg(decl)),
                 qPrintable(QStringLiteral("%1 is virtual but nothing overrides it").arg(decl)));
    }

    // The three that stay virtual, paired with the override that earns each one.
    const QString ch = stripped(readRepoFile(QStringLiteral("app/layout/centrallayout.h")));
    QVERIFY2(!ch.isEmpty(), "centrallayout.h is unreadable");

    struct Kept
    {
        const char *base;
        const char *derived;
    };

    static const Kept kept[] = {
        // Pure, and the only reason GenericLayout cannot be instantiated.
        {"virtualconstQStringListappliedActivities()=0;", "constQStringListappliedActivities()override;"},
        {"virtualboolinitCorona();", "boolinitCorona()override;"},
        {"virtualboolisCurrent();", "Q_INVOKABLEboolisCurrent()override;"},
    };

    for (const Kept &k : kept) {
        QVERIFY2(h.contains(QString::fromUtf8(k.base)),
                 qPrintable(QStringLiteral("genericlayout.h must keep %1").arg(QString::fromUtf8(k.base))));
        QVERIFY2(ch.contains(QString::fromUtf8(k.derived)),
                 qPrintable(QStringLiteral("centrallayout.h must keep %1").arg(QString::fromUtf8(k.derived))));
    }
}

void SourceGuardTest::unreadAbilityMembersAndHostApiAreGone()
{
    // QML answers a missing property with `undefined` rather than failing, so an ability member
    // nothing reads rots in place and no part of the build can say so. Three of these were worse
    // than merely dead: the containment kept recomputing mask.thickness.medium/maxMedium/maxZoomed
    // on every zoom change for a reader that never existed. host/ParabolicEffect's publicApi is
    // unreachable for a subtler reason -- LatteBridge passes `host: appletItem.parabolic`, the raw
    // host, where every sibling entry passes `.publicApi` -- and IndicatorItem's `bridge` branch
    // matches no level object, because the only thing ever bound to a Loader's `level` is
    // LevelOptions, which declares `indicator` and has never declared `bridge`.
    struct Rule
    {
        const char *file;
        const char *needle;
        const char *why;
    };

    static const Rule gone[] = {
        {"declarativeimports/abilities/definition/metrics/mask/Thickness.qml", "propertyintmedium:", "no reader tree-wide"},
        {"declarativeimports/abilities/definition/metrics/mask/Thickness.qml", "propertyintmaxMedium:", "no reader tree-wide"},
        {"declarativeimports/abilities/definition/metrics/mask/Thickness.qml", "propertyintmaxZoomed:", "no reader tree-wide"},
        {"declarativeimports/abilities/definition/metrics/mask/Thickness.qml", "propertyintmediumForItems:", "an unbound placeholder 48"},
        {"declarativeimports/abilities/definition/metrics/mask/Thickness.qml", "propertyintmaxMediumForItems:", "an unbound placeholder 48"},
        // The grouped initializer must lose the same members: assigning to a property that no longer
        // exists is a hard QML compile error, unlike reading one.
        {"declarativeimports/abilities/definition/Metrics.qml", "medium:48", "initializer for a deleted member"},
        {"declarativeimports/abilities/definition/Metrics.qml", "maxMedium:48", "initializer for a deleted member"},
        {"declarativeimports/abilities/definition/Metrics.qml", "maxZoomed:48", "initializer for a deleted member"},
        {"declarativeimports/abilities/definition/Metrics.qml", "mediumForItems:48", "initializer for a deleted member"},
        {"declarativeimports/abilities/definition/Metrics.qml", "maxMediumForItems:48", "initializer for a deleted member"},
        {"containment/package/contents/ui/abilities/Metrics.qml", "mask.thickness.medium:", "bound for nobody"},
        {"containment/package/contents/ui/abilities/Metrics.qml", "mask.thickness.maxMedium:", "bound for nobody"},
        {"containment/package/contents/ui/abilities/Metrics.qml", "mask.thickness.maxZoomed:", "bound for nobody"},
        {"containment/package/contents/ui/abilities/privates/MetricsPrivate.qml", "mediumFactor:", "only the deleted medium bindings used it"},
        {"containment/package/contents/ui/abilities/privates/MetricsPrivate.qml", "mediumMarginsFactor:", "only the deleted medium bindings used it"},
        {"declarativeimports/abilities/host/ParabolicEffect.qml", "publicApi", "LatteBridge passes the raw host, so nothing can reach it"},
        {"declarativeimports/components/IndicatorItem.qml", "hasOwnProperty(\"bridge\")", "no level object declares bridge"},
        {"declarativeimports/components/IndicatorItem.qml", "level.bridge", "no level object declares bridge"},
        {"containment/package/contents/ui/VisibilityManager.qml", "floatingInternalGapAcceptsInput", "assigned and never read"},
    };

    for (const Rule &r : gone) {
        const QString rel = QString::fromUtf8(r.file);
        const QString s = stripped(withoutComments(readRepoFile(rel)));
        QVERIFY2(!s.isEmpty(), qPrintable(QStringLiteral("%1 not found").arg(rel)));
        QVERIFY2(!s.contains(QString::fromUtf8(r.needle)),
                 qPrintable(QStringLiteral("%1 still carries %2 -- %3").arg(rel, QString::fromUtf8(r.needle), QString::fromUtf8(r.why))));
    }

    // The live neighbours. Each sits inside or beside a block being deleted, and QML would answer a
    // block-delete with undefined rather than an error: maxMarginsFactor shares three contiguous
    // lines with the two factors that die, and taking it out turns the plasmoid's clip thickness
    // into NaN on a live dock while every test still passes.
    static const Rule kept[] = {
        {"containment/package/contents/ui/abilities/Metrics.qml", "mask.thickness.zoomed:", "read by plasmoid main.qml, and it sits between two deleted bindings"},
        {"containment/package/contents/ui/abilities/Metrics.qml", "mask.thickness.maxZoomedForItemsWithoutScreenEdge:", "feeds maxZoomedForItems, which the plasmoid clips against"},
        {"containment/package/contents/ui/abilities/privates/MetricsPrivate.qml", "readonlypropertyrealmaxMarginsFactor:", "still read by the zoomed and maxZoomedForItemsWithoutScreenEdge bindings"},
        {"declarativeimports/abilities/host/ParabolicEffect.qml", "readonlypropertybooldirectRenderingEnabled:", "ten live readers across the containment, items and client layers"},
        {"declarativeimports/abilities/definition/metrics/mask/Thickness.qml", "propertyintzoomed:", "live, and spelled like the deleted maxZoomed"},
        {"declarativeimports/abilities/definition/metrics/mask/Thickness.qml", "propertyintmaxZoomedForItems:", "live, and spelled like the deleted maxMediumForItems"},
        {"declarativeimports/components/IndicatorItem.qml", "level.indicator", "the branch that actually resolves an indicator"},
    };

    for (const Rule &r : kept) {
        const QString rel = QString::fromUtf8(r.file);
        const QString s = stripped(withoutComments(readRepoFile(rel)));
        QVERIFY2(!s.isEmpty(), qPrintable(QStringLiteral("%1 not found").arg(rel)));
        QVERIFY2(s.contains(QString::fromUtf8(r.needle)),
                 qPrintable(QStringLiteral("%1 must keep %2 -- %3").arg(rel, QString::fromUtf8(r.needle), QString::fromUtf8(r.why))));
    }
}

void SourceGuardTest::unreadPackagePropertiesAreGone()
{
    // Properties declared on package-internal items that nothing reads. QML answers a missing
    // property with `undefined`, so an over-deletion next to one of these goes unnoticed, and the
    // containment main.qml is not compiled by qmlloadcompile at all: the kept list is the only
    // mechanical check that a block delete stopped at the right line.
    struct Rule
    {
        const char *file;
        const char *needle;
        const char *why;
    };

    static const Rule gone[] = {
        {"containment/package/contents/ui/applet/ItemWrapper.qml", "readonlypropertyrealappletMaximumThickness:", "no reader tree-wide"},
        {"containment/package/contents/ui/applet/AppletItem.qml", "readonlypropertyboolatScreenEdge:", "no reader tree-wide"},
        {"containment/package/contents/ui/applet/AppletItem.qml", "readonlypropertyboolacceptMouseEvents:", "no reader tree-wide"},
        {"containment/package/contents/ui/main.qml", "propertyboolwindowIsTouching:", "no reader tree-wide"},
        {"containment/package/contents/ui/main.qml", "propertyboolinFullJustify:", "no reader tree-wide"},
        {"containment/package/contents/ui/main.qml", "propertyboolonlyAddingStarup:", "no reader tree-wide"},
        {"containment/package/contents/ui/main.qml", "propertyintpanelEdgeSpacing:", "read background.lengthMargins, which no item declares"},
        {"containment/package/contents/ui/main.qml", "propertyintcurrentIconIndex:", "no reader tree-wide"},
        {"containment/package/contents/ui/background/BackgroundProperties.qml", "readonlypropertyboolhasBothLengthShadows:", "no reader tree-wide"},
        {"plasmoid/package/contents/ui/main.qml", "propertyboolinitializationStep:", "no reader tree-wide"},
        {"plasmoid/package/contents/ui/main.qml", "propertyintclearWidth", "no reader tree-wide"},
        {"plasmoid/package/contents/ui/main.qml", "propertyintclearHeight", "no reader tree-wide"},
        {"plasmoid/package/contents/ui/main.qml", "propertyintnewDroppedPosition:", "no reader tree-wide"},
        {"plasmoid/package/contents/ui/main.qml", "propertyintthemePanelSize:", "no reader tree-wide"},
        {"plasmoid/package/contents/ui/task/TaskItem.qml", "propertyboolinPopup:", "no reader tree-wide"},
        {"shell/package/contents/views/Panel.qml", "readonlypropertyboolverticalPanel:", "no reader tree-wide"},
        // Both imports served only hasBothLengthShadows.
        {"containment/package/contents/ui/background/BackgroundProperties.qml", "org.kde.plasma.plasmoid", "its only user was hasBothLengthShadows"},
        {"containment/package/contents/ui/background/BackgroundProperties.qml", "org.kde.plasma.core", "its only user was hasBothLengthShadows"},
    };

    for (const Rule &r : gone) {
        const QString rel = QString::fromUtf8(r.file);
        const QString s = stripped(withoutComments(readRepoFile(rel)));
        QVERIFY2(!s.isEmpty(), qPrintable(QStringLiteral("%1 not found").arg(rel)));
        QVERIFY2(!s.contains(QString::fromUtf8(r.needle)),
                 qPrintable(QStringLiteral("%1 still carries %2 -- %3").arg(rel, QString::fromUtf8(r.needle), QString::fromUtf8(r.why))));
    }

    // The live neighbours of each deleted block.
    static const Rule kept[] = {
        {"containment/package/contents/ui/applet/ItemWrapper.qml", "readonlypropertyrealappletLength:", "neighbour of the deleted block"},
        {"containment/package/contents/ui/applet/ItemWrapper.qml", "readonlypropertyrealappletThickness:", "neighbour of the deleted block"},
        {"containment/package/contents/ui/applet/ItemWrapper.qml", "readonlypropertyrealappletMinimumThickness:", "read by onAppletMinimumThicknessChanged"},
        {"containment/package/contents/ui/applet/ItemWrapper.qml", "readonlypropertyrealappletPreferredThickness:", "still read by the thickness bindings"},
        {"containment/package/contents/ui/applet/AppletItem.qml", "propertyboollastChildOfEndLayout:", "sits directly above the deleted atScreenEdge"},
        {"containment/package/contents/ui/applet/AppletItem.qml", "propertyboolfirstAppletInContainer:", "sits directly below the deleted atScreenEdge"},
        {"containment/package/contents/ui/main.qml", "propertybooleditMode:", "sits above the deleted windowIsTouching"},
        {"containment/package/contents/ui/main.qml", "propertyboolfloatingInternalGapIsForced:", "sits below the deleted windowIsTouching"},
        {"containment/package/contents/ui/main.qml", "propertyboolinStartup:", "sits beside the deleted inFullJustify and onlyAddingStarup"},
        {"containment/package/contents/ui/main.qml", "readonlypropertyintnoApplets:", "sits above the deleted currentIconIndex"},
        {"containment/package/contents/ui/main.qml", "propertyboolbackgroundShadowsInRegularStateEnabled:", "sits below the deleted panelEdgeSpacing"},
        {"plasmoid/package/contents/ui/main.qml", "propertyintnoTasksInAnimation:", "sits between the deleted clearHeight and themePanelSize"},
    };

    for (const Rule &r : kept) {
        const QString rel = QString::fromUtf8(r.file);
        const QString s = stripped(withoutComments(readRepoFile(rel)));
        QVERIFY2(!s.isEmpty(), qPrintable(QStringLiteral("%1 not found").arg(rel)));
        QVERIFY2(s.contains(QString::fromUtf8(r.needle)),
                 qPrintable(QStringLiteral("%1 must keep %2 -- %3").arg(rel, QString::fromUtf8(r.needle), QString::fromUtf8(r.why))));
    }
}

void SourceGuardTest::checkBoxesNameTheirConfigKeyOnce()
{
    // A settings checkbox used to spell its config key three times: once in `value:`, twice more
    // in a hand-written `key = !key` onClicked. Three chances to name the wrong key, and nothing
    // catches the mismatch -- QML answers a misspelled key with undefined, so the box just renders
    // permanently unchecked and writes nowhere. The key is now named once, in bindProperty.
    const QStringList packages = {QStringLiteral("shell"), QStringLiteral("indicators"), QStringLiteral("declarativeimports"), QStringLiteral("containment"), QStringLiteral("plasmoid")};

    const QRegularExpression checkBox(QStringLiteral("LatteComponents\\.CheckBox\\s*\\{"));
    // The same identifier on both sides of `= !`, which is the whole hand-written toggle.
    const QRegularExpression selfInversion(QStringLiteral("([A-Za-z_][A-Za-z0-9_.]*)\\s*=\\s*!\\s*\\1\\s*;"));

    QStringList handWrittenToggles;
    QStringList stackedHandlers;
    int blocks = 0;

    for (const QString &path : qmlSourcesUnder(packages)) {
        // Commented-out blocks are not code: two dead CheckBoxes sit inside /* */ in the Plasma
        // indicator's config page and would otherwise be reported forever. String bodies go too,
        // so a brace inside a translated label cannot throw off the block match.
        const QString src = withoutStringBodies(withoutComments(readFile(path)));

        QRegularExpressionMatchIterator it = checkBox.globalMatch(src);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const QString block = bracedBlockAfter(src, m.capturedStart());
            if (block.isEmpty()) {
                continue;
            }
            ++blocks;

            const QString where = QStringLiteral("%1:%2").arg(relativeToRepo(path)).arg(src.left(m.capturedStart()).count(QLatin1Char('\n')) + 1);

            if (block.contains(selfInversion)) {
                handWrittenToggles << where;
            }

            // A handler declared in CheckBox.qml is a separate connection from one declared at a
            // use site -- the use site does not override it, both run. Two inverting handlers
            // cancel, so the config value never moves while QQC2 has already flipped `checked`:
            // the box ticks on screen and reverts on the next reload. Carrying both is the bug.
            if (block.contains(QStringLiteral("bindTarget:")) && block.contains(QStringLiteral("onClicked:"))) {
                stackedHandlers << where;
            }
        }
    }

    QVERIFY2(blocks >= 40, qPrintable(QStringLiteral("only %1 CheckBox blocks walked, the roots are wrong").arg(blocks)));

    QVERIFY2(handWrittenToggles.isEmpty(),
             qPrintable(QStringLiteral("%1 checkboxes still invert their config key by hand instead of naming it once in bindProperty: %2")
                            .arg(handWrittenToggles.size())
                            .arg(handWrittenToggles.join(QStringLiteral(", ")))));

    QVERIFY2(stackedHandlers.isEmpty(),
             qPrintable(QStringLiteral("%1 checkboxes declare both bindTarget and their own onClicked -- both handlers fire and the two writes cancel: %2")
                            .arg(stackedHandlers.size())
                            .arg(stackedHandlers.join(QStringLiteral(", ")))));
}

void SourceGuardTest::checkBoxesDoNotReadTheShadowedIndicatorName()
{
    // QQC2 declares `indicator` on AbstractButton -- the tick/mark delegate -- so EVERY button-like
    // control shadows it, not just CheckBox. Inside such a block the control is the scope object and
    // wins the unqualified lookup over the settings view's `indicator` context object, so every
    // `indicator.configuration.x` read there comes back undefined. QML does not call that an error:
    // the two indicator config pages rendered fine while none of their checkboxes showed a saved
    // value, and the style and glow buttons did nothing at all. Reach the configuration through the
    // page root, where the name is not shadowed.
    const QStringList packages = {QStringLiteral("shell"), QStringLiteral("indicators"), QStringLiteral("declarativeimports"), QStringLiteral("containment"), QStringLiteral("plasmoid")};

    const QRegularExpression checkBox(QStringLiteral("(?:LatteComponents|PlasmaComponents|QQC2)\\.(?:CheckBox|Button|ToolButton|RadioButton|Switch)\\s*\\{"));
    //! not preceded by a dot or word character, so `root.indicatorConfig` and `latteView.indicator` are fine
    const QRegularExpression shadowed(QStringLiteral("(?<![.\\w])indicator\\."));

    QStringList offenders;

    for (const QString &path : qmlSourcesUnder(packages)) {
        const QString src = withoutStringBodies(withoutComments(readFile(path)));

        QRegularExpressionMatchIterator it = checkBox.globalMatch(src);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const QString block = bracedBlockAfter(src, m.capturedStart());
            if (block.contains(shadowed)) {
                offenders << QStringLiteral("%1:%2").arg(relativeToRepo(path)).arg(src.left(m.capturedStart()).count(QLatin1Char('\n')) + 1);
            }
        }
    }

    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("%1 controls read an unqualified `indicator.` inside a button-like block, where it resolves to the control's own delegate and not the settings view's indicator: %2")
                            .arg(offenders.size())
                            .arg(offenders.join(QStringLiteral(", ")))));
}

void SourceGuardTest::checkBoxBindPropertiesResolveToABoolConfigKey()
{
    // bindProperty is a string, and QML answers a key the target does not have with undefined
    // rather than an error: a typo renders the checkbox permanently unchecked and writes nowhere,
    // with no warning anywhere. The click tests catch that against their mocks; this ties every
    // key to the config definition that actually ships. Bool matters too -- the toggle is `!key`,
    // which is nonsense on an Enum or a Double.
    struct Page {
        const char *qml;
        const char *target;
        const char *schema;
    };

    static const Page pages[] = {
        {"shell/package/contents/configuration/pages/TasksConfig.qml", "tasks.configuration", "plasmoid/package/contents/config/main.xml"},
        {"shell/package/contents/configuration/pages/BehaviorConfig.qml", "plasmoid.configuration", "containment/package/contents/config/main.xml"},
        {"shell/package/contents/configuration/pages/AppearanceConfig.qml", "plasmoid.configuration", "containment/package/contents/config/main.xml"},
        {"indicators/default/package/config/config.qml", "root.indicatorConfig", "indicators/default/package/config/main.xml"},
        {"indicators/org.kde.latte.plasma/package/config/config.qml", "root.indicatorConfig", "indicators/org.kde.latte.plasma/package/config/main.xml"},
    };

    const QRegularExpression binding(QStringLiteral("bindTarget:\\s*([^\\n]+?)\\s*\\n\\s*bindProperty:\\s*\"([^\"]+)\""));
    int checked = 0;

    for (const Page &page : pages) {
        const QString qml = withoutComments(readRepoFile(QString::fromUtf8(page.qml)));
        QVERIFY2(!qml.isEmpty(), page.qml);

        const QString schema = readRepoFile(QString::fromUtf8(page.schema));
        QVERIFY2(!schema.isEmpty(), page.schema);

        QSet<QString> boolKeys;
        const QRegularExpression entry(QStringLiteral("<entry name=\"([^\"]+)\"\\s+type=\"Bool\""));
        QRegularExpressionMatchIterator entries = entry.globalMatch(schema);
        while (entries.hasNext()) {
            boolKeys.insert(entries.next().captured(1));
        }
        QVERIFY2(boolKeys.size() >= 3, qPrintable(QStringLiteral("%1 parsed to %2 Bool entries, the schema did not parse").arg(QString::fromUtf8(page.schema)).arg(boolKeys.size())));

        QRegularExpressionMatchIterator it = binding.globalMatch(qml);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            //! only the sites this page's schema answers for; latteView's are C++ Q_PROPERTYs
            if (m.captured(1) != QString::fromUtf8(page.target)) {
                continue;
            }
            ++checked;
            QVERIFY2(boolKeys.contains(m.captured(2)),
                     qPrintable(QStringLiteral("%1 binds %2, which is not a Bool entry in %3").arg(QString::fromUtf8(page.qml), m.captured(2), QString::fromUtf8(page.schema))));
        }
    }

    QVERIFY2(checked >= 35, qPrintable(QStringLiteral("only %1 bindProperty keys checked, the pages or targets are wrong").arg(checked)));
}

void SourceGuardTest::upgrader_carriesNoTasksAppletMigration()
{
    // The model role `tasks` is the applet's PlasmoidItem. On Plasma 6 PlasmoidItem declares no
    // `configuration` (libplasma's AppletQuickItem header and the plasmoid qmltypes), so the old
    // per-applet copy read an undefined object and could not have copied anything. It is gone;
    // what must stay is the flag write, so a layout opened by a Latte that still has the copy
    // does not run it over the applet's settings.
    const QString raw = readRepoFile(QStringLiteral("containment/package/contents/ui/Upgrader.qml"));
    QVERIFY2(!raw.isEmpty(), "Upgrader.qml not found");

    const QString live = withoutComments(raw);
    const QStringList gone = {QStringLiteral("tasks.configuration"),
                              QStringLiteral("latteTasksModel"),
                              QStringLiteral("Repeater"),
                              QStringLiteral("Timer")};
    for (const QString &name : gone) {
        QVERIFY2(!live.contains(name), qPrintable(QStringLiteral("Upgrader.qml still carries %1 from the Tasks applet migration").arg(name)));
    }

    QVERIFY2(stripped(live).contains(QStringLiteral("Plasmoid.configuration.tasksUpgraded=true")),
             "Upgrader.qml must still mark the Tasks migration as done");
}

void SourceGuardTest::appletIdListKeys_areSpelledOnce()
{
    // appletOrder / lockedZoomApplets / userBlocksColorizingApplets are frozen on-disk [General]
    // entry names - the shipped .latte templates and the containment's main.xml carry them
    // literally, so they can never be renamed, only spelled in one place. The app (import
    // remapping, cloned-view sync) and the separately loaded containment plugin both write them,
    // and a divergence there is silent: the config entry is simply never found.
    const QString shared = readRepoFile(QStringLiteral("declarativeimports/coretypes.h.in"));
    QVERIFY2(!shared.isEmpty(), "coretypes.h.in not found");

    struct Key
    {
        const char *constant;
        const char *spelling;
    };
    const QList<Key> keys{{"APPLETORDER", "appletOrder"},
                          {"LOCKEDZOOMAPPLETS", "lockedZoomApplets"},
                          {"USERBLOCKSCOLORIZINGAPPLETS", "userBlocksColorizingApplets"}};

    for (const Key &key : keys) {
        const QString decl = QStringLiteral("%1 = QStringLiteral(\"%2\")").arg(QString::fromUtf8(key.constant), QString::fromUtf8(key.spelling));
        QVERIFY2(shared.contains(decl), qPrintable(QStringLiteral("coretypes.h.in must own the %1 spelling as %2").arg(QString::fromUtf8(key.spelling), QString::fromUtf8(key.constant))));
    }

    const QStringList consumers{QStringLiteral("app/layouts/storage.cpp"),
                                QStringLiteral("app/view/clonedview.cpp"),
                                QStringLiteral("app/view/clonedview.h"),
                                QStringLiteral("containment/plugin/layoutmanager.cpp")};

    for (const QString &rel : consumers) {
        const QString src = readRepoFile(rel);
        QVERIFY2(!src.isEmpty(), qPrintable(rel + QStringLiteral(" not found")));

        for (const Key &key : keys) {
            const QString literal = QStringLiteral("QStringLiteral(\"%1\")").arg(QString::fromUtf8(key.spelling));
            QVERIFY2(!src.contains(literal),
                     qPrintable(QStringLiteral("%1 must reach for Latte::ConfigKeys, not a bare %2").arg(rel, literal)));
        }
    }

    // The two callers that need all three at once must share the one list, not rebuild it.
    for (const QString &rel : {QStringLiteral("app/layouts/storage.cpp"), QStringLiteral("app/view/clonedview.cpp")}) {
        const QString src = readRepoFile(rel);
        QVERIFY2(src.contains(QStringLiteral("ConfigKeys::appletIdListKeys()")),
                 qPrintable(QStringLiteral("%1 must use the shared ConfigKeys::appletIdListKeys() list").arg(rel)));
    }
}

void SourceGuardTest::layoutManager_classifiesChildrenThroughOnePredicate()
{
    // Every layout scan asks whether a child is a justify splitter or a parabolic edge spacer.
    // Those two property names must be typed once each, inside the predicates, so the reads stay
    // null-safe and a QML rename has a single C++ site to follow.
    const QString cpp = readRepoFile(QStringLiteral("containment/plugin/layoutmanager.cpp"));
    QVERIFY2(!cpp.isEmpty(), "layoutmanager.cpp not found");

    const int splitterreads = cpp.count(QStringLiteral("property(\"isInternalViewSplitter\")"));
    QVERIFY2(splitterreads == 1,
             qPrintable(QStringLiteral("layoutmanager.cpp reads isInternalViewSplitter %1 times, expected only isJustifySplitter()").arg(splitterreads)));

    const int spacerreads = cpp.count(QStringLiteral("property(\"isParabolicEdgeSpacer\")"));
    QVERIFY2(spacerreads == 1,
             qPrintable(QStringLiteral("layoutmanager.cpp reads isParabolicEdgeSpacer %1 times, expected only isParabolicSpacer()").arg(spacerreads)));
}

void SourceGuardTest::layoutManager_createsQmlItemsThroughNullReturningCreators()
{
    // The QML root hands back nothing when it fails to build a container or splitter. The two
    // creators return that as a null item and every caller checks it, so a new invoke() site
    // that unwraps the variant on its own would bring the unchecked dereference back.
    const QString cpp = readRepoFile(QStringLiteral("containment/plugin/layoutmanager.cpp"));
    QVERIFY2(!cpp.isEmpty(), "layoutmanager.cpp not found");

    const int appletinvokes = cpp.count(QStringLiteral("m_createAppletItemMethod.invoke("));
    QVERIFY2(appletinvokes == 1,
             qPrintable(QStringLiteral("layoutmanager.cpp invokes createAppletItem %1 times, expected only inside createAppletItem()").arg(appletinvokes)));

    const int splitterinvokes = cpp.count(QStringLiteral("m_createJustifySplitterMethod.invoke("));
    QVERIFY2(splitterinvokes == 1,
             qPrintable(QStringLiteral("layoutmanager.cpp invokes createJustifySplitter %1 times, expected only inside createJustifySplitter()").arg(splitterinvokes)));
}

void SourceGuardTest::containmentInterface_reflectedLayoutManagerNamesResolve()
{
    // ContainmentInterface reaches the containment plugin's LayoutManager only by name: the two
    // live in separately loaded binaries, so the compiler checks nothing. A misspelling makes
    // indexOfProperty() answer -1 and the whole connect block is skipped in silence - the dock
    // simply stops reacting to applet reordering. A shared C++ constant cannot fix this, because
    // Q_PROPERTY takes a bare token and not a string, so the contract is pinned here instead.
    const QString cpp = readRepoFile(QStringLiteral("app/view/containmentinterface.cpp"));
    const QString managerh = readRepoFile(QStringLiteral("containment/plugin/layoutmanager.h"));
    QVERIFY2(!cpp.isEmpty(), "containmentinterface.cpp not found");
    QVERIFY2(!managerh.isEmpty(), "layoutmanager.h not found");

    // Names the notify-signal wiring resolves; these additionally need a NOTIFY to connect to.
    QStringList reflected;
    QRegularExpressionMatchIterator it = QRegularExpression(QStringLiteral("m_layoutManager->metaObject\\(\\)->indexOfProperty\\(\"([^\"]+)\"\\)")).globalMatch(cpp);
    while (it.hasNext()) {
        reflected << it.next().captured(1);
    }
    QVERIFY2(reflected.count() >= 3, qPrintable(QStringLiteral("only %1 indexOfProperty() names parsed out of containmentinterface.cpp").arg(reflected.count())));

    for (const QString &name : reflected) {
        const QRegularExpression declared(QStringLiteral("Q_PROPERTY\\([^)]*\\b%1 READ [^)]*NOTIFY").arg(name));
        QVERIFY2(declared.match(managerh).hasMatch(),
                 qPrintable(QStringLiteral("containmentinterface.cpp connects to LayoutManager's \"%1\", which is not a NOTIFYing Q_PROPERTY in layoutmanager.h").arg(name)));
    }

    // Names the value reads resolve; a NOTIFY is not required for these.
    QStringList read;
    it = QRegularExpression(QStringLiteral("m_layoutManager->property\\(\"([^\"]+)\"\\)")).globalMatch(cpp);
    while (it.hasNext()) {
        read << it.next().captured(1);
    }
    QVERIFY2(read.count() >= 3, qPrintable(QStringLiteral("only %1 property() names parsed out of containmentinterface.cpp").arg(read.count())));

    for (const QString &name : read) {
        const QRegularExpression declared(QStringLiteral("Q_PROPERTY\\([^)]*\\b%1 READ ").arg(name));
        QVERIFY2(declared.match(managerh).hasMatch(),
                 qPrintable(QStringLiteral("containmentinterface.cpp reads LayoutManager's \"%1\", which is not a Q_PROPERTY in layoutmanager.h").arg(name)));
    }
}

void SourceGuardTest::qmlInvocationsRouteThroughTheSharedHelper()
{
    // Reflecting a QML method by signature, bailing out on -1 and invoking it is one operation,
    // and it lives in app/tools/qmlinvoke.h. Only two sites in app/ legitimately keep the
    // QMetaMethod instead of calling it there and then: ContainmentInterface caches the shortcut
    // host's four methods once it has found the host, and ContextMenuLayerQuickItem caches
    // appletContainsPos across right clicks. Every other indexOfMethod() is the four-step dance
    // written out by hand again. ContainmentInterface::addApplet is why this is a guard rather
    // than a style preference -- though not for the reason it looks: handing an invalid
    // QMetaMethod to invoke() is harmless, since method(-1) walks up to a null superdata and
    // invoke() just returns false. What addApplet was actually missing is the null check on its
    // QPointer target, which the helper does for every caller. The containment plugin is a
    // separate binary that cannot reach app/tools, so it is out of scope here.
    static const QHash<QString, int> allowedReflection = {
        {QStringLiteral("app/tools/qmlinvoke.h"), 1},
        {QStringLiteral("app/view/containmentinterface.cpp"), 4},
        {QStringLiteral("app/declarativeimports/contextmenulayerquickitem.cpp"), 1}};

    QStringList sources = sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.cpp"));
    sources += sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.h"));
    QVERIFY2(!sources.isEmpty(), "no app sources found");

    QStringList offenders;

    for (const QString &abs : sources) {
        const QString rel = relativeToRepo(abs);
        const int expected = allowedReflection.value(rel, 0);
        const int found = withoutComments(readFile(abs)).count(QStringLiteral("indexOfMethod("));

        if (found != expected) {
            offenders << QStringLiteral("%1 calls indexOfMethod() %2 times, expected %3 -- use Latte::invokeIfPresent()").arg(rel).arg(found).arg(expected);
        }
    }

    QVERIFY2(offenders.isEmpty(), qPrintable(offenders.join(QLatin1Char('\n'))));
}

void SourceGuardTest::latteFileExtensions_areSpelledOnce()
{
    // ".layout.latte" / ".view.latte" are a frozen on-disk contract: every layout a user
    // ever saved, the shipped shell templates and the .latterc archives all carry them
    // literally. Spelling them at forty call sites means a typo in any one of them makes
    // files silently invisible rather than failing loudly, so they live in coronahelpers.h.
    // Two files keep raw hits on purpose:
    //   * coronahelpers.h defines the constants
    //   * lattepackage.cpp registers presets/*.layout.latte package entries -- a dead
    //     definition set (no presets/ dir ships and nobody reads preset1..preset10) that
    //     should be deleted rather than dressed up in the constant
    // The token searched for ends at the closing quote of a string literal, so it also
    // catches the dot-less "layout.latte" that QFileDialog::setDefaultSuffix() wants, and
    // deliberately misses the i18n messages in exporttemplatehandler.cpp that spell the
    // extension inside the translatable text ("does not end with <i>.layout.latte</i>") --
    // substituting there would change the msgid and orphan it in every .po catalogue.
    const QHash<QString, int> allowedExtensionSpellings{
        {QStringLiteral("app/coronahelpers.h"), 2},
        {QStringLiteral("app/package/lattepackage.cpp"), 5}};

    QStringList sources = sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.cpp"));
    sources += sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.h"));
    QVERIFY2(!sources.isEmpty(), "no app sources found");

    QStringList offenders;

    for (const QString &abs : sources) {
        const QString rel = relativeToRepo(abs);
        const QString src = withoutComments(readFile(abs));
        const int found = src.count(QStringLiteral("layout.latte\"")) + src.count(QStringLiteral("view.latte\""));
        const int expected = allowedExtensionSpellings.value(rel, 0);

        if (found != expected) {
            offenders << QStringLiteral("%1 spells a latte file extension %2 times, expected %3 -- use Latte::CoronaHelpers::LAYOUTEXTENSION / VIEWEXTENSION").arg(rel).arg(found).arg(expected);
        }
    }

    QVERIFY2(offenders.isEmpty(), qPrintable(offenders.join(QLatin1Char('\n'))));
}

void SourceGuardTest::templatesUserDir_isSpelledOnce()
{
    // The custom-templates directory had three spellings -- configPath()+"/latte/templates",
    // layoutUserDir()+"/templates", and a bare mkdir("templates") -- so a grep for any one of
    // them found only part of the call sites. Importer::layoutTemplatesUserDir() is the name.
    // importer.cpp keeps two "latte/templates/" hits: without a leading slash they are entry
    // names INSIDE the exported .latterc, matched when importHelper() unpacks the archive and moves it into configPath().
    // Turning those into absolute host paths embeds /home/<user>/... in every backup.
    const QHash<QString, int> allowedDirSpellings{{QStringLiteral("app/layouts/importer.cpp"), 2}};

    QStringList sources = sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.cpp"));
    sources += sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.h"));
    QVERIFY2(!sources.isEmpty(), "no app sources found");

    QStringList offenders;

    for (const QString &abs : sources) {
        const QString rel = relativeToRepo(abs);
        const QString src = withoutComments(readFile(abs));
        const int found = src.count(QStringLiteral("latte/templates"));
        const int expected = allowedDirSpellings.value(rel, 0);

        if (found != expected) {
            offenders << QStringLiteral("%1 spells the templates directory %2 times, expected %3 -- use Latte::Layouts::Importer::layoutTemplatesUserDir()").arg(rel).arg(found).arg(expected);
        }
    }

    QVERIFY2(offenders.isEmpty(), qPrintable(offenders.join(QLatin1Char('\n'))));

    // ... and layoutUserDir() + "/templates" is the other spelling the grep above cannot see.
    const QString importer = withoutComments(readRepoFile(QStringLiteral("app/layouts/importer.cpp")));
    QVERIFY2(!importer.isEmpty(), "importer.cpp not found");
    QCOMPARE(importer.count(QStringLiteral("\"/templates\"")), 1);
}

void SourceGuardTest::canvasImagesDir_isSpelledOnce()
{
    // The layout colour images used to be reached by climbing out of the shell package and back
    // in (".../../shells/<package id>/contents/images/canvas/") at every site, which repeats the
    // package id and its internal layout. Latte::Package registers the directory and
    // Latte::Package::canvasImagesPath() is the one name for it.
    const QHash<QString, int> allowedDirSpellings{{QStringLiteral("app/package/lattepackage.cpp"), 1}};

    QStringList sources = sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.cpp"));
    sources += sourcesUnder({QStringLiteral("app")}, QStringLiteral("*.h"));
    QVERIFY2(!sources.isEmpty(), "no app sources found");

    QStringList offenders;

    for (const QString &abs : sources) {
        const QString rel = relativeToRepo(abs);
        const QString src = withoutComments(readFile(abs));

        if (src.contains(QStringLiteral("../../shells/"))) {
            offenders << QStringLiteral("%1 climbs out of the shell package with ../../shells/ -- use Latte::Package::canvasImagesPath()").arg(rel);
        }

        const int found = src.count(QStringLiteral("images/canvas"));
        const int expected = allowedDirSpellings.value(rel, 0);

        if (found != expected) {
            offenders << QStringLiteral("%1 spells the canvas images directory %2 times, expected %3 -- use Latte::Package::canvasImagesPath()").arg(rel).arg(found).arg(expected);
        }
    }

    QVERIFY2(offenders.isEmpty(), qPrintable(offenders.join(QLatin1Char('\n'))));
}

void SourceGuardTest::abstractLayout_layoutName_delegatesToTheSharedStrip()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/layout/abstractlayout.cpp")),
                                            QStringLiteral("QString AbstractLayout::layoutName(const QString &fileName)")));
    QVERIFY2(!s.isEmpty(), "AbstractLayout::layoutName() not found");
    // A layout file only ever carries the layout extension; widening this to the view
    // extension would rename every .view.latte the settings dialog shows.
    QVERIFY2(s.contains(QStringLiteral("CoronaHelpers::strippedLatteName(fileName,{CoronaHelpers::LAYOUTEXTENSION})")),
             "layoutName must delegate to CoronaHelpers::strippedLatteName with the layout extension alone");
}

void SourceGuardTest::templatesManager_templateName_delegatesToTheSharedStrip()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/templates/templatesmanager.cpp")),
                                            QStringLiteral("QString Manager::templateName(const QString &filePath)")));
    QVERIFY2(!s.isEmpty(), "Manager::templateName() not found");
    QVERIFY2(s.contains(QStringLiteral("CoronaHelpers::strippedLatteName(filePath,{CoronaHelpers::LAYOUTEXTENSION,CoronaHelpers::VIEWEXTENSION})")),
             "templateName must delegate to CoronaHelpers::strippedLatteName with both extensions");
}

void SourceGuardTest::viewsHandler_importView_stripsTheSuffixNotEveryOccurrence()
{
    const QString s = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/viewsdialog/viewshandler.cpp")),
                                            QStringLiteral("void ViewsHandler::importView()")));
    QVERIFY2(!s.isEmpty(), "ViewsHandler::importView() not found");
    // QString::remove(const QString &) deletes EVERY occurrence anywhere in the name, so
    // importing "My .view.latte backup.view.latte" used to come out as "My  backup".
    QVERIFY2(!s.contains(QStringLiteral(".remove(")),
             "importView must strip the trailing extension, not remove() every occurrence");
    QVERIFY2(s.contains(QStringLiteral("CoronaHelpers::strippedLatteName(file,{CoronaHelpers::VIEWEXTENSION})")),
             "importView must name the imported view through CoronaHelpers::strippedLatteName");
}

void SourceGuardTest::rawPointerMembersAreNullInitialized()
{
    // A raw pointer member with no in-class initializer is indeterminate until some constructor
    // remembers to assign it, and every future constructor has to keep remembering. The two in
    // app/shortcuts/globalshortcuts.h are the ones that stopped: GlobalShortcuts skips init()
    // when it is handed a null corona, which is how CoronaEngine builds it headlessly.
    const QStringList roots = {QStringLiteral("app"), QStringLiteral("containment"), QStringLiteral("containmentactions"),
                               QStringLiteral("plasmoid"), QStringLiteral("declarativeimports"), QStringLiteral("tests")};

    //! The star may hang off either side -- `QGraphicsDropShadowEffect* m_shadowEffect` is spelled
    //! that way in this tree -- so whitespace before it cannot be required. Making it optional is
    //! what forces the keyword lookahead: `return a * m_b;` otherwise reads as a declaration.
    //! The type class carries a star of its own so a pointer to a container of pointers,
    //! `QHash<QString, QAction *> *m_x;`, is still a declaration and not a miss.
    static const QRegularExpression member(
        QStringLiteral("^[ \\t]*(?!return\\b|delete\\b|case\\b|throw\\b)[A-Za-z_][A-Za-z0-9_:<>,&* ]*\\*+[ \\t]*(m_[A-Za-z0-9_]+)[ \\t]*;[ \\t]*$"),
        QRegularExpression::MultilineOption);

    //! uic, qdbusxml2cpp, qtwaylandscanner and kconfig_compiler all drop headers into app/ and
    //! plasmoid/ next to hand-written ones, because this repo configures in-source. Their member
    //! shapes belong to the generator and an edit there is thrown away on the next build, so they
    //! are recognised by the banner they announce themselves with rather than by a filename that
    //! goes stale the next time a generator lands. It has to be the generator's phrasing and not
    //! the bare word, or any header mentioning "generated" in prose exempts itself wholesale.
    static const QRegularExpression generated(QStringLiteral("generated (by|from)|do not edit"), QRegularExpression::CaseInsensitiveOption);

    const QStringList headers = sourcesUnder(roots, QStringLiteral("*.h"));
    QVERIFY2(headers.size() > 100, qPrintable(QStringLiteral("only %1 headers walked, the roots are wrong").arg(headers.size())));

    QStringList offenders;
    for (const QString &path : headers) {
        const QString src = readFile(path);
        const QString banner = src.split(QLatin1Char('\n')).mid(0, 10).join(QLatin1Char('\n'));
        if (generated.match(banner).hasMatch()) {
            continue;
        }

        QRegularExpressionMatchIterator it = member.globalMatch(withoutComments(src));
        while (it.hasNext()) {
            offenders << QStringLiteral("%1:%2").arg(relativeToRepo(path), it.next().captured(1));
        }
    }

    offenders.sort();
    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("raw pointer members with no in-class initializer:\n  %1").arg(offenders.join(QStringLiteral("\n  ")))));
}

void SourceGuardTest::buildPortability_noQmlModuleProbes()
{
    // ecm_find_qmlmodule cannot check a Qt module's version, and the root set(VERSION ...) leaks
    // into the macro so even a versionless call becomes a probe for the project's own version.
    // It then runs qmlplugindump at configure time and makes Qt6QmlTools a configure requirement.
    // The Qt floor is find_package(Qt6 ${QT_MIN_VERSION}), so the probes add nothing.
    QStringList code;
    const QStringList lines = readRepoFile(QStringLiteral("CMakeLists.txt")).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        code << line.left(line.indexOf(QLatin1Char('#')) < 0 ? line.size() : line.indexOf(QLatin1Char('#')));
    }
    const QString cmakelists = code.join(QLatin1Char('\n'));
    QVERIFY2(!cmakelists.trimmed().isEmpty(), "CMakeLists.txt is unreadable");

    QVERIFY2(!cmakelists.contains(QStringLiteral("ecm_find_qmlmodule"), Qt::CaseInsensitive),
             "CMakeLists.txt probes a QML module with ecm_find_qmlmodule");
    QVERIFY2(!cmakelists.contains(QStringLiteral("ECMFindQmlModule"), Qt::CaseInsensitive),
             "CMakeLists.txt includes ECMFindQmlModule, which only the probes use");
}

void SourceGuardTest::buildPortability_plasmaAndFrameworksVersionsAreSeparate()
{
    // Plasma and Frameworks version independently -- openSUSE Leap 16.0 ships Plasma 6.4.2 next
    // to KF6 6.16 -- so asking a Plasma package for the Frameworks floor rejects a perfectly good
    // Plasma over a number that says nothing about it. That is what kept Leap from building.
    const QString cmakelists = withoutComments(readRepoFile(QStringLiteral("CMakeLists.txt")));
    QVERIFY2(!cmakelists.isEmpty(), "CMakeLists.txt is unreadable");

    static const QRegularExpression plasmaFind(
        QStringLiteral("find_package\\((Plasma|PlasmaQuick|PlasmaActivities|PlasmaActivitiesStats|KSysGuard)[ \t]+\\$\\{KF6_MIN_VERSION\\}"));
    const QRegularExpressionMatch m = plasmaFind.match(cmakelists);
    QVERIFY2(!m.hasMatch(),
             qPrintable(QStringLiteral("%1 is a Plasma package and must use PLASMA_MIN_VERSION").arg(m.captured(1))));

    // A framework's headers land in /usr/include/KF6/<Module>/, and that directory is what the
    // CMake target puts on the include path -- so <Module/Header> only resolves somewhere that
    // /usr/include/KF6 itself is ALSO on the path. Fedora arranges that and Mageia does not.
    // KArchive is the awkward one: Fedora installs a nested KF6/KArchive/KArchive/ directory,
    // while Mageia and openSUSE put KTar straight in KF6/KArchive/, so only the bare spelling
    // builds on all three. KConfigQml and KIconThemes never nest, so the prefix is always wrong
    // for them. KPackage, KSvg and KIO nest everywhere and keep their prefix: KIO and
    // KNSWidgets consumers get /usr/include/KF6 on the include path and genuinely need it,
    // which is why upstream KDE writes <KIO/OpenUrlJob> next to a bare <KIconLoader>.
    // Unprefixing KIO or KNSWidgets breaks the Fedora build outright.
    const QStringList flat = {QStringLiteral("KArchive"), QStringLiteral("KConfigQml"), QStringLiteral("KIconThemes")};
    const QRegularExpression prefixed(QStringLiteral("#include[ \t]*<(%1)/").arg(flat.join(QLatin1Char('|'))));
    // The tests include framework headers too, and a prefixed include there breaks the build
    // on the same distros.
    const QStringList roots = {QStringLiteral("app"), QStringLiteral("declarativeimports"),
                               QStringLiteral("containment"), QStringLiteral("containmentactions"),
                               QStringLiteral("plasmoid"), QStringLiteral("tests")};
    QStringList offenders;

    for (const QString &path : sourcesUnder(roots, QStringLiteral("*.cpp")) + sourcesUnder(roots, QStringLiteral("*.h"))) {
        const QRegularExpressionMatch hit = prefixed.match(withoutComments(readFile(path)));
        if (hit.hasMatch()) {
            offenders << QStringLiteral("%1 (%2)").arg(relativeToRepo(path), hit.captured(1));
        }
    }

    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("the prefixed include of these frameworks only resolves on some distros, use the bare header name:\n  %1")
                            .arg(offenders.join(QStringLiteral("\n  ")))));
}

// Only the tests link Qt6::Test, so asking for it at the top level makes a -DBUILD_TESTING=OFF
// configure fail on a machine without the Qt6Test package for nothing it builds.
void SourceGuardTest::buildPortability_qtTestIsRequiredOnlyByTheTestTree()
{
    const QString top = readRepoFile(QStringLiteral("CMakeLists.txt"));
    QVERIFY2(!top.isEmpty(), "CMakeLists.txt is unreadable");
    static const QRegularExpression topWantsTest(
        QStringLiteral("^[ \\t]*find_package\\(Qt6(?:Test\\b|\\b[^)]*\\bTest\\b)"), QRegularExpression::MultilineOption);
    QVERIFY2(!topWantsTest.match(top).hasMatch(),
             "the top-level find_package(Qt6) must not ask for Test: a -DBUILD_TESTING=OFF build links nothing from it");

    const QString tests = readRepoFile(QStringLiteral("tests/CMakeLists.txt"));
    QVERIFY2(!tests.isEmpty(), "tests/CMakeLists.txt is unreadable");
    static const QRegularExpression testsWantTest(
        QStringLiteral("^[ \\t]*find_package\\(Qt6\\b[^)]*\\bREQUIRED\\b[^)]*\\bCOMPONENTS\\b[^)]*\\bTest\\b"),
        QRegularExpression::MultilineOption);
    QVERIFY2(testsWantTest.match(tests).hasMatch(),
             "tests/CMakeLists.txt must find_package the Qt6 Test component it links");
}

// The KF6::WidgetsAddons target only existed because KIO, XmlGui and IconThemes look the package
// up for themselves; app/ includes its headers directly, so it has to be found and linked by name.
void SourceGuardTest::buildPortability_widgetsAddonsIsFoundAndLinkedWhereItIsUsed()
{
    const QString top = readRepoFile(QStringLiteral("CMakeLists.txt"));
    QVERIFY2(!top.isEmpty(), "CMakeLists.txt is unreadable");
    static const QRegularExpression found(
        QStringLiteral("^[ \\t]*find_package\\(KF6WidgetsAddons[ \\t]+\\$\\{KF6_MIN_VERSION\\}[ \\t]+REQUIRED\\)"),
        QRegularExpression::MultilineOption);
    QVERIFY2(found.match(top).hasMatch(),
             "KF6::WidgetsAddons is linked by name, so CMakeLists.txt has to find_package(KF6WidgetsAddons) itself");

    const QString app = readRepoFile(QStringLiteral("app/CMakeLists.txt"));
    QVERIFY2(!app.isEmpty(), "app/CMakeLists.txt is unreadable");
    const qsizetype start = app.indexOf(QStringLiteral("target_link_libraries(lattedock-objs PUBLIC"));
    QVERIFY2(start >= 0, "the lattedock-objs link list is missing");
    const QString block = app.mid(start, app.indexOf(QLatin1Char(')'), start) - start);
    static const QRegularExpression linked(
        QStringLiteral("^[ \\t]*KF6::WidgetsAddons\\b"), QRegularExpression::MultilineOption);
    QVERIFY2(linked.match(block).hasMatch(),
             "app/ includes KWidgetsAddons headers, so lattedock-objs must link KF6::WidgetsAddons");
}

// The tests get the app's objects as a target dependency on lattedock-objs. A configure-time
// glob over built files would bring back the need to build the app, then configure again.
void SourceGuardTest::appLinkingTests_takeAppObjectsFromTheObjectLibrary()
{
    static const QRegularExpression glob(QStringLiteral("^[ \\t]*file\\([ \\t]*GLOB"),
                                         QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    const QStringList files{QStringLiteral("CMakeLists.txt"), QStringLiteral("app/CMakeLists.txt"),
                            QStringLiteral("tests/CMakeLists.txt")};
    QString app;
    QString tests;
    for (const QString &rel : files) {
        const QString text = readRepoFile(rel);
        QVERIFY2(!text.isEmpty(), qPrintable(QStringLiteral("%1 is unreadable").arg(rel)));
        QVERIFY2(!glob.match(text).hasMatch(),
                 qPrintable(QStringLiteral("%1 globs at configure time; link lattedock-objs instead").arg(rel)));
        if (rel == QLatin1String("app/CMakeLists.txt")) {
            app = text;
        } else if (rel == QLatin1String("tests/CMakeLists.txt")) {
            tests = text;
        }
    }
    QVERIFY2(app.contains(QStringLiteral("add_library(lattedock-objs OBJECT")),
             "app/CMakeLists.txt should build the app objects as the lattedock-objs object library");
    QVERIFY2(tests.contains(QStringLiteral("target_link_libraries(viewsmodeltest lattedock-objs)")),
             "the app-linking tests should link the lattedock-objs object library");
}

void SourceGuardTest::viewSettingsFactory_isTheOnlySettingsWindowDeleter()
{
    // The single PrimaryConfigView had two deleters: ~ViewSettingsFactory, and a block in ~View
    // that fired whenever the corona was quitting. Corona::onAboutToQuit only *posted* the
    // factory's deleteLater() and then unloaded the layouts synchronously, so ~View is what
    // actually destroyed the window and the factory's delete was the never-taken branch. The
    // window now dies through one synchronous call, at the same point in the quit sequence.
    // No test can observe that: Latte::View is abstract and a PrimaryConfigView needs a real
    // containment plus the installed shell QML, so the shape is pinned here instead.
    const QString corona = withoutComments(readRepoFile(QStringLiteral("app/lattecorona.cpp")));
    QVERIFY2(!corona.isEmpty(), "lattecorona.cpp is unreadable");
    const QString quitBody = stripped(functionBody(corona, QStringLiteral("void Corona::onAboutToQuit()")));
    QVERIFY2(!quitBody.isEmpty(), "Corona::onAboutToQuit() not found");
    QVERIFY2(quitBody.contains(QStringLiteral("viewSettingsFactory()->unloadSettingsWindow();")),
             "onAboutToQuit() must tear the settings window down synchronously, before unload()");
    QVERIFY2(!quitBody.contains(QStringLiteral("viewSettingsFactory()->deleteLater();")),
             "a deleteLater() here is never delivered -- unload() destroys the views first");

    // WHICH function deletes the window is only half of it; WHEN is the rest, and it is the half
    // a reader is most likely to undo. Both bounds are real: hoisted above hideAllViews() the
    // window never closes itself, so hideEvent never clears userConfiguring on the containment;
    // dropped below unload() it outlives the views it points back into.
    const int hideAll = quitBody.indexOf(QStringLiteral("layoutsManager()->synchronizer()->hideAllViews();"));
    const int unloadWindow = quitBody.indexOf(QStringLiteral("viewSettingsFactory()->unloadSettingsWindow();"));
    const int unloadAll = quitBody.indexOf(QStringLiteral("layoutsManager()->unload();"));
    QVERIFY2(hideAll >= 0 && unloadAll >= 0, "onAboutToQuit() no longer hides the views or unloads the layouts");
    QVERIFY2(hideAll < unloadWindow,
             "the settings window must be torn down after hideAllViews(), which is what closes it");
    QVERIFY2(unloadWindow < unloadAll,
             "the settings window must be torn down before unload() destroys the views it points at");

    const QString factory = withoutComments(readRepoFile(QStringLiteral("app/view/settings/viewsettingsfactory.cpp")));
    QVERIFY2(!factory.isEmpty(), "viewsettingsfactory.cpp is unreadable");
    const QString unloadBody = stripped(functionBody(factory, QStringLiteral("void ViewSettingsFactory::unloadSettingsWindow()")));
    QVERIFY2(!unloadBody.isEmpty(), "ViewSettingsFactory::unloadSettingsWindow() not found");
    QVERIFY2(unloadBody.contains(QStringLiteral("deletem_primaryConfigView;")),
             "unloadSettingsWindow() must actually delete the window, not just exist");
    const QString factoryDtor = stripped(functionBody(factory, QStringLiteral("ViewSettingsFactory::~ViewSettingsFactory()")));
    QVERIFY2(!factoryDtor.isEmpty(), "~ViewSettingsFactory() not found");
    QVERIFY2(factoryDtor.contains(QStringLiteral("unloadSettingsWindow();")),
             "the orphan fallback must go through the same deleter");

    const QString view = withoutComments(readRepoFile(QStringLiteral("app/view/view.cpp")));
    QVERIFY2(!view.isEmpty(), "view.cpp is unreadable");
    const QString viewDtor = stripped(functionBody(view, QStringLiteral("View::~View()")));
    QVERIFY2(!viewDtor.isEmpty(), "View::~View() not found");
    QVERIFY2(!viewDtor.contains(QStringLiteral("m_primaryConfigView")),
             "~View must not be a second deleter for the settings window");
}

void SourceGuardTest::indicatorDestructor_freesExactlyItsParentlessObjects()
{
    // Every Latte::View owns an Indicator, and the Plasma-style component it creates has no
    // QObject parent, so it leaked once per dock removed or recreated. The destructor must free
    // the parentless objects and only those: the children go with ~QObject. Nothing here is
    // observable from a test, since an Indicator can only be built from a live Latte::View
    // (abstract, needs a compositor), so the ownership is pinned in the source text.
    const QString source = withoutComments(readRepoFile(QStringLiteral("app/view/indicator/indicator.cpp")));
    QVERIFY2(!source.isEmpty(), "indicator.cpp is unreadable");
    const QString dtor = stripped(functionBody(source, QStringLiteral("Indicator::~Indicator()")));
    QVERIFY2(!dtor.isEmpty(), "Indicator::~Indicator() not found");

    QVERIFY2(dtor.contains(QStringLiteral("m_component->deleteLater();")),
             "m_component is created without a parent, so ~Indicator() must deleteLater() it");
    QVERIFY2(dtor.contains(QStringLiteral("m_plasmaComponent->deleteLater();")),
             "the plasma component is created without a parent, so ~Indicator() must deleteLater() it");
    QVERIFY2(dtor.contains(QStringLiteral("m_configLoader->deleteLater();")),
             "m_configLoader is created without a parent, so ~Indicator() must deleteLater() it");
    QVERIFY2(!dtor.contains(QStringLiteral("m_configuration->deleteLater();")),
             "m_configuration is a child, freed by ~QObject: drop this redundant deleteLater()");
    QVERIFY2(!dtor.contains(QStringLiteral("m_info->deleteLater();")),
             "m_info is a child, freed by ~QObject: drop this redundant deleteLater()");

    // Tie the destructor to the creation sites, so a later re-parenting is caught here and the
    // matching destructor line gets dropped instead of left redundant.
    const QString flat = stripped(source);
    QVERIFY2(flat.count(QStringLiteral("newQQmlComponent(")) == 2,
             "a new QQmlComponent appeared or went away: check it is freed in ~Indicator() if parentless");
    QVERIFY2(flat.contains(QStringLiteral("m_component=newQQmlComponent(m_view->rootContext()->engine(),uiPath);")),
             "m_component gained a parent: drop its deleteLater() from ~Indicator()");
    QVERIFY2(flat.contains(QStringLiteral("m_plasmaComponent=newQQmlComponent(m_view->rootContext()->engine(),uiPath);")),
             "the plasma component gained a parent: drop its deleteLater() from ~Indicator()");
    QVERIFY2(flat.contains(QStringLiteral(".group(m_metadata.pluginId()),&file);")),
             "m_configLoader gained a parent: drop its deleteLater() from ~Indicator()");
    QVERIFY2(flat.contains(QStringLiteral("m_configuration=newKConfigPropertyMap(m_configLoader,this);")),
             "m_configuration is no longer a child of the Indicator: it needs a deleteLater() in ~Indicator()");
    QVERIFY2(flat.contains(QStringLiteral("m_info(newIndicatorPart::Info(this))")),
             "m_info is no longer a child of the Indicator: it needs a deleteLater() in ~Indicator()");
}

void SourceGuardTest::view_readsTheSettingsWindowThroughTheFactory()
{
    // The factory holds the one settings window; View used to cache a second pointer to it, and
    // the factory called View::releaseConfigView() on the previous holder to null that cache
    // before handing the window to the next dock. The View now asks the factory each time and
    // gates the answer on ownership, so there is no second handle left to keep in sync.
    // Nothing here is observable from a test: Latte::View is abstract, and a PrimaryConfigView
    // needs a real containment plus the installed shell QML.
    const QString header = withoutComments(readRepoFile(QStringLiteral("app/view/view.h")));
    QVERIFY2(!header.isEmpty(), "view.h is unreadable");
    const QString decls = stripped(header);
    QVERIFY2(!decls.contains(QStringLiteral("QPointer<ViewPart::PrimaryConfigView>m_primaryConfigView;")),
             "View must not keep its own handle on the settings window");
    QVERIFY2(!decls.contains(QStringLiteral("QQuickView*configView();")),
             "configView() handed the cached window out untyped and had no callers");
    QVERIFY2(!decls.contains(QStringLiteral("releaseConfigView")),
             "releaseConfigView() existed only to null the cache from the factory");
    QVERIFY2(decls.contains(QStringLiteral("ViewPart::PrimaryConfigView*settingsWindow()const;")),
             "View must offer one accessor for the window the factory owns");

    // The applet config window is a different object whose spelling only differs in case, and it
    // is what view.h's PlasmaQuick/ConfigView include is for. A sweep for the word configView
    // takes that include with it, and view.cpp then fails on constructing the incomplete type.
    // Only view.cpp: Plasma's applet.h forward-declares the class, and a QPointer member is
    // happy with an incomplete T, so merely including view.h keeps compiling.
    QVERIFY2(decls.contains(QStringLiteral("QPointer<PlasmaQuick::ConfigView>m_appletConfigView;")),
             "the applet config window is unrelated to the settings window and stays");
    QVERIFY2(header.contains(QStringLiteral("#include <PlasmaQuick/ConfigView>")),
             "m_appletConfigView needs the complete PlasmaQuick::ConfigView type");

    const QString view = withoutComments(readRepoFile(QStringLiteral("app/view/view.cpp")));
    QVERIFY2(!view.isEmpty(), "view.cpp is unreadable");
    QVERIFY2(!view.contains(QStringLiteral("View::configView")), "configView() must lose its definition too");
    QVERIFY2(!view.contains(QStringLiteral("View::releaseConfigView")), "releaseConfigView() must lose its definition too");

    const QString accessor = stripped(functionBody(view, QStringLiteral("ViewPart::PrimaryConfigView *View::settingsWindow() const")));
    QVERIFY2(!accessor.isEmpty(), "View::settingsWindow() not found");
    QVERIFY2(accessor.contains(QStringLiteral("parentView()==this")),
             "one window is shared between docks, so the accessor must answer for this one only");

    const QString shown = stripped(functionBody(view, QStringLiteral("bool View::settingsWindowIsShown()")));
    QVERIFY2(!shown.isEmpty(), "View::settingsWindowIsShown() not found");
    QVERIFY2(shown.contains(QStringLiteral("settingsWindow()")),
             "settingsWindowIsShown() answers positioner and the shortcuts, and must read the one handle");

    const QString factory = withoutComments(readRepoFile(QStringLiteral("app/view/settings/viewsettingsfactory.cpp")));
    QVERIFY2(!factory.isEmpty(), "viewsettingsfactory.cpp is unreadable");
    QVERIFY2(!factory.contains(QStringLiteral("releaseConfigView")),
             "the back-channel's only caller must go with it");

    // setParentView() defers initParentView() by the slide-out delay, so for those 400ms
    // parentView() still names the dock the window is leaving. View::applyActivitiesToWindows()
    // now gates on ownership and therefore cannot reach the window during the move; the window
    // has to pick the activities up itself once it lands.
    const QString configWindow = withoutComments(readRepoFile(QStringLiteral("app/view/settings/primaryconfigview.cpp")));
    QVERIFY2(!configWindow.isEmpty(), "primaryconfigview.cpp is unreadable");
    const QString initParent = stripped(functionBody(configWindow, QStringLiteral("void PrimaryConfigView::initParentView(Latte::View *view)")));
    QVERIFY2(!initParent.isEmpty(), "PrimaryConfigView::initParentView() not found");
    QVERIFY2(initParent.contains(QStringLiteral("setOnActivities(m_latteView->activities());")),
             "the window must apply the activities of the dock it just landed on");
}

void SourceGuardTest::packageConfigReadsResolveToASchemaEntry()
{
    // A key the schema lacks reads as undefined with no warning, so a comparison against it is a
    // constant: the tasks menu's grouping item compared an undefined key against 0 and showed for
    // every window. This ties each direct `Plasmoid.configuration.<key>` read to the main.xml of
    // its own package. Reads through an alias (`tasks.configuration.x`, `cfg_*` properties,
    // `root.indicatorConfig`) are out of scope by construction, so a green run does not mean every
    // config read resolves. The walk is over the filesystem, not git, and is scoped to the package
    // directories where both the reads and the schemas live.
    struct Package
    {
        const char *name;
        const char *dir;
        const char *schema;
        int minEntries;
        int minReads;
    };

    static const Package packages[] = {
        {"plasmoid", "plasmoid/package", "plasmoid/package/contents/config/main.xml", 40, 60},
        {"containment", "containment/package", "containment/package/contents/config/main.xml", 60, 100},
    };

    const QRegularExpression entry(QStringLiteral("<entry name=\"([^\"]+)\""));
    const QRegularExpression read(QStringLiteral("(?<![.\\w])[Pp]lasmoid\\.configuration\\.(\\w+)"));
    QStringList offenders;

    for (const Package &pkg : packages) {
        const QString schema = readRepoFile(QString::fromUtf8(pkg.schema));
        QVERIFY2(!schema.isEmpty(), pkg.schema);

        QSet<QString> keys;
        QRegularExpressionMatchIterator entries = entry.globalMatch(schema);
        while (entries.hasNext()) {
            keys.insert(entries.next().captured(1));
        }
        QVERIFY2(keys.size() >= pkg.minEntries,
                 qPrintable(QStringLiteral("%1 schema parsed to %2 entries, it did not parse").arg(QString::fromUtf8(pkg.name)).arg(keys.size())));

        QStringList files = sourcesUnder({QString::fromUtf8(pkg.dir)}, QStringLiteral("*.qml"));
        files << sourcesUnder({QString::fromUtf8(pkg.dir)}, QStringLiteral("*.js"));

        int checked = 0;
        for (const QString &abs : files) {
            const QString src = withoutComments(readFile(abs));
            QRegularExpressionMatchIterator it = read.globalMatch(src);
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                ++checked;
                if (!keys.contains(m.captured(1))) {
                    offenders << QStringLiteral("%1:%2 %3").arg(relativeToRepo(abs)).arg(src.left(m.capturedStart()).count(QLatin1Char('\n')) + 1).arg(m.captured(1));
                }
            }
        }
        QVERIFY2(checked >= pkg.minReads,
                 qPrintable(QStringLiteral("only %1 %2 config reads checked, the walk is broken").arg(checked).arg(QString::fromUtf8(pkg.name))));
    }

    QVERIFY2(offenders.isEmpty(),
             qPrintable(QStringLiteral("config reads with no entry in their package's main.xml: %1").arg(offenders.join(QStringLiteral(", ")))));
}

void SourceGuardTest::tasksContextMenu_groupingItemFollowsTheGroupingSetting()
{
    // The grouping toggle used to be gated on a config key the plasmoid does not define, which made
    // the gate a constant. It has to follow the setting that drives tasksModel.groupMode, and a
    // negated read would invert the bug rather than fix it.
    const QString src = withoutComments(readRepoFile(QStringLiteral("plasmoid/package/contents/ui/ContextMenu.qml")));
    QVERIFY2(!src.isEmpty(), "ContextMenu.qml is unreadable");
    QVERIFY2(src.count(QStringLiteral("requestToggleGrouping")) == 1,
             "expected exactly one grouping item; this test anchors on it");

    const int call = src.indexOf(QStringLiteral("requestToggleGrouping"));
    const int start = src.lastIndexOf(QStringLiteral("PlasmaExtras.MenuItem"), call);
    QVERIFY2(start != -1, "the grouping item is not a PlasmaExtras.MenuItem");
    const QString block = bracedBlockAfter(src, start);
    QVERIFY2(block.contains(QStringLiteral("requestToggleGrouping")), "cut the wrong block");

    const QRegularExpression visible(QStringLiteral("visible:\\s*([^\\n]+)"));
    const QRegularExpressionMatch m = visible.match(block);
    QVERIFY2(m.hasMatch(), "the grouping item has no visible binding");
    const QString expr = m.captured(1);
    const QRegularExpression gate(QStringLiteral("(?<![!\\w.])root\\.groupTasksByDefault\\b"));
    QVERIFY2(gate.match(expr).hasMatch(),
             qPrintable(QStringLiteral("the grouping item must show only while grouping is on, but its visible binding is: %1").arg(expr)));
}

void SourceGuardTest::tasksContextMenu_hasNoShadeEntry()
{
    // libtaskmanager 6 has neither the IsShadeable / IsShaded roles nor requestToggleShaded, so
    // the entry was always disabled and its handler would have thrown. Exact names on purpose: a
    // case-insensitive "shade" search would bind to any Shader* added to this file later.
    const QString src = withoutComments(readRepoFile(QStringLiteral("plasmoid/package/contents/ui/ContextMenu.qml")));
    QVERIFY2(!src.isEmpty(), "ContextMenu.qml is unreadable");
    QVERIFY2(src.contains(QStringLiteral("requestToggleFullScreen")), "ContextMenu.qml no longer has its sibling entries; the file moved");

    QVERIFY2(!src.contains(QStringLiteral("requestToggleShaded")), "libtaskmanager 6 has no requestToggleShaded");
    QVERIFY2(!src.contains(QStringLiteral("IsShadeable")), "libtaskmanager 6 has no IsShadeable role");
    QVERIFY2(!src.contains(QStringLiteral("IsShaded")), "libtaskmanager 6 has no IsShaded role");
}

void SourceGuardTest::tasksMediaControls_useTheMprisModuleThroughMediaPlayers()
{
    // Plasma 6 ships no "mpris2" dataengine, so the old P5Support source never had a player and
    // the tooltip and menu controls silently never appeared. Players now come from MediaPlayers.qml,
    // which main.qml loads; the capitalised PlayerContainer verbs stay in that one file because it
    // is the one tst_mediaplayers runs against the real module.
    const QString ui = QStringLiteral("plasmoid/package/contents/ui/");
    const QString mainQml = withoutComments(readRepoFile(ui + QStringLiteral("main.qml")));
    const QString menu = withoutComments(readRepoFile(ui + QStringLiteral("ContextMenu.qml")));
    const QString tooltip = withoutComments(readRepoFile(ui + QStringLiteral("previews/ToolTipInstance.qml")));
    QVERIFY2(!mainQml.isEmpty() && !menu.isEmpty() && !tooltip.isEmpty(), "a task manager QML file is unreadable");

    QVERIFY2(!mainQml.contains(QStringLiteral("engine: \"mpris2\"")), "main.qml reads the mpris2 dataengine Plasma 6 does not ship");
    QVERIFY2(!mainQml.contains(QStringLiteral("plasma5support")), "main.qml imports plasma5support only for the removed mpris2 engine");
    QVERIFY2(mainQml.contains(QStringLiteral("\"MediaPlayers.qml\"")), "main.qml must load MediaPlayers.qml");

    for (const QString &consumer : {menu, tooltip}) {
        QVERIFY2(!consumer.contains(QStringLiteral("sourceNameForLauncherUrl")), "a consumer still asks for a dataengine source name");
        QVERIFY2(!consumer.contains(QStringLiteral("mpris2Source.data")), "a consumer still reads dataengine data");
        for (const QString &verb : {QStringLiteral(".Play("), QStringLiteral(".Pause("), QStringLiteral(".PlayPause("),
                                    QStringLiteral(".Next("), QStringLiteral(".Previous("), QStringLiteral(".Stop("),
                                    QStringLiteral(".Quit("), QStringLiteral(".Raise(")}) {
            QVERIFY2(!consumer.contains(verb), qPrintable(QStringLiteral("a consumer calls the player verb %1 itself; go through MediaPlayers.qml").arg(verb)));
        }
    }

    QVERIFY2(menu.contains(QStringLiteral("mediaEntries.addEntries(")), "ContextMenu.qml no longer calls the media entries helper");
}

void SourceGuardTest::alternativesHelper_createAppletArgsMatchThePinnedSignature()
{
    // loadAlternative reaches ContainmentItem::createApplet by name, so the compiler never sees
    // the argument types: a Q_ARG that disagrees with libplasma fails to resolve at run time and
    // the applet swap does nothing. alternativescreateapplettest pins the signature libplasma
    // registers. This ties the helper's arguments to the signature that test looks up, so the
    // signature is written once and neither side can move without the other.
    const QString helper = stripped(functionBody(withoutComments(readRepoFile(QStringLiteral("app/alternativeshelper.cpp"))),
                                                 QStringLiteral("void AlternativesHelper::loadAlternative(const QString &plugin)")));
    QVERIFY2(!helper.isEmpty(), "AlternativesHelper::loadAlternative() not found");

    const QString invoke = QStringLiteral("QMetaObject::invokeMethod(contItem,\"createApplet\",");
    const int start = helper.indexOf(invoke);
    QVERIFY2(start != -1, "loadAlternative no longer invokes createApplet on the containment item");
    const int end = helper.indexOf(QLatin1Char(';'), start);
    QVERIFY2(end != -1, "the createApplet invocation has no end");
    const QString call = helper.mid(start, end - start);

    static const QRegularExpression argType(QStringLiteral("\\bQ_ARG\\(([^,()]+),"));
    QStringList types;
    QRegularExpressionMatchIterator args = argType.globalMatch(call);
    while (args.hasNext()) {
        types << args.next().captured(1);
    }
    QVERIFY2(!types.isEmpty(), "no Q_ARG found in the createApplet invocation");
    const QString signature = QStringLiteral("createApplet(%1)").arg(types.join(QLatin1Char(',')));

    static const QRegularExpression returnType(QStringLiteral("\\bQ_RETURN_ARG\\(([^,()]+),"));
    const QRegularExpressionMatch returned = returnType.match(call);
    QVERIFY2(returned.hasMatch(), "no Q_RETURN_ARG found in the createApplet invocation");

    const QString pinned = stripped(withoutComments(readRepoFile(QStringLiteral("tests/alternativescreateapplettest.cpp"))));
    QVERIFY2(!pinned.isEmpty(), "alternativescreateapplettest.cpp is unreadable");

    //! anchored on the lookup itself: that test's failure message repeats the signature, and a
    //! bare search for it would let a stale message vouch for the helper
    QVERIFY2(pinned.contains(QStringLiteral("indexOfMethod(\"%1\")").arg(signature)),
             qPrintable(QStringLiteral("loadAlternative invokes %1, which is not the signature alternativescreateapplettest checks libplasma for").arg(signature)));
    QVERIFY2(pinned.contains(QStringLiteral("returnMetaType().name(),\"%1\")").arg(returned.captured(1))),
             qPrintable(QStringLiteral("loadAlternative expects %1 back, which is not the return type alternativescreateapplettest checks libplasma for").arg(returned.captured(1))));
}

// The uic struct is a plain struct of widget pointers, not a QObject, so the dialog's child
// tree never reaps it. Freeing it has no observable effect and plain ctest does not run
// LeakSanitizer, so this pins the ownership in the source instead of watching for a leak.
void SourceGuardTest::dialogs_ownTheirUiStructThroughUniquePtr()
{
    static const QRegularExpression rawNew(QStringLiteral("\\bnew\\s+Ui::"));
    static const QRegularExpression owned(QStringLiteral("std::make_unique<Ui::(\\w+)>"));

    QStringList classes;
    QStringList rawSites;
    QStringList missingOwner;
    for (const QString &abs : sourcesUnder(QStringList() << QStringLiteral("app"), QStringLiteral("*.cpp"))) {
        const QString src = withoutComments(readRepoFile(relativeToRepo(abs)));
        if (rawNew.match(src).hasMatch()) {
            rawSites << relativeToRepo(abs);
        }

        QRegularExpressionMatchIterator it = owned.globalMatch(src);
        if (!it.hasNext()) {
            continue;
        }
        QString headerPath = abs;
        headerPath.chop(3);
        headerPath += QStringLiteral("h");
        const QString header = withoutComments(readRepoFile(relativeToRepo(headerPath)));
        while (it.hasNext()) {
            const QString name = it.next().captured(1);
            classes << name;
            if (!header.contains(QStringLiteral("std::unique_ptr<Ui::%1> m_ui").arg(name))) {
                missingOwner << QStringLiteral("%1 (%2)").arg(relativeToRepo(headerPath), name);
            }
        }
    }

    QVERIFY2(rawSites.isEmpty(), qPrintable(QStringLiteral("raw new Ui:: in %1").arg(rawSites.join(QStringLiteral(", ")))));
    QVERIFY2(!classes.isEmpty(), "no std::make_unique<Ui::...> found under app/: the scan read nothing");
    QVERIFY2(missingOwner.isEmpty(), qPrintable(QStringLiteral("header does not hold the struct in a unique_ptr: %1").arg(missingOwner.join(QStringLiteral(", ")))));
    // None of these may disappear from the scan, or the guard stops covering that dialog.
    for (const QString &dialog : {QStringLiteral("SettingsDialog"), QStringLiteral("ViewsDialog"), QStringLiteral("DetailsDialog"),
                                  QStringLiteral("ActionsDialog"), QStringLiteral("ScreensDialog"), QStringLiteral("ExportTemplateDialog")}) {
        QVERIFY2(classes.contains(dialog), qPrintable(QStringLiteral("%1 is not built through make_unique").arg(dialog)));
    }
}

void SourceGuardTest::settingsDialog_fileMenuBuildsActionsThroughTheSharedBuilder()
{
    const QString menu = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/settingsdialog/settingsdialog.cpp")),
                                               QStringLiteral("void SettingsDialog::initFileMenu()")));
    QVERIFY2(!menu.isEmpty(), "SettingsDialog::initFileMenu() not found");
    QVERIFY2(menu.contains(QStringLiteral("newAction(")), "initFileMenu must build its actions through Generic::newAction");
    for (const QString &call : {QStringLiteral("->setIcon("), QStringLiteral("->setShortcut("), QStringLiteral("->setToolTip(")}) {
        QVERIFY2(!menu.contains(call), qPrintable(QStringLiteral("initFileMenu hand-builds an action again: %1").arg(call)));
    }

    const QString twin = stripped(functionBody(readRepoFile(QStringLiteral("app/settings/generic/generichandler.cpp")),
                                               QStringLiteral("QAction *Generic::addTwinAction(")));
    QVERIFY2(!twin.isEmpty(), "Generic::addTwinAction not found");
    QVERIFY2(twin.contains(QStringLiteral("newAction(")), "addTwinAction must build its action through newAction");
    QVERIFY2(!twin.contains(QStringLiteral("new QAction(")), "addTwinAction builds its action by hand again");
}

void SourceGuardTest::contextMenuPayload_positionsAreNamedOnlyInTheSharedHeader()
{
    const QStringList fields{QStringLiteral("MEMORYUSAGEFIELD"), QStringLiteral("ACTIVELAYOUTSFIELD"), QStringLiteral("CURRENTLAYOUTSFIELD"),
                             QStringLiteral("ACTIONSALWAYSSHOWNFIELD"), QStringLiteral("LAYOUTSMENUFIELD"), QStringLiteral("VIEWLAYOUTFIELD"),
                             QStringLiteral("VIEWTYPEFIELD")};

    const QString header = withoutComments(readRepoFile(QStringLiteral("app/data/contextmenudata.h")));
    QVERIFY2(!header.isEmpty(), "app/data/contextmenudata.h unreadable");
    QVERIFY2(header.contains(QStringLiteral("enum PayloadField")), "the payload positions are no longer named in the shared header");

    const QString reader = withoutComments(readRepoFile(QStringLiteral("containmentactions/contextmenu/menu.cpp")));
    QVERIFY2(!reader.isEmpty(), "containmentactions/contextmenu/menu.cpp unreadable");
    static const QRegularExpression localIndex(QStringLiteral("\\bconst\\s+int\\s+\\w*INDEX\\b|ACTIONSALWAYSSHOWN\\s*="));
    static const QRegularExpression literalPosition(QStringLiteral("m_data\\.value\\(\\s*\\d|m_data\\[|m_data\\.at\\("));
    QVERIFY2(!reader.contains(localIndex), "menu.cpp declares its own payload positions again");
    QVERIFY2(!reader.contains(literalPosition), "menu.cpp reads the payload by a literal position");
    for (const QString &field : fields) {
        QVERIFY2(reader.contains(field), qPrintable(QStringLiteral("menu.cpp never reads %1").arg(field)));
    }

    const QString writer = stripped(functionBody(withoutComments(readRepoFile(QStringLiteral("app/coronahelpers.cpp"))),
                                                 QStringLiteral("QStringList buildContextMenuData(const ContextMenuInputs &inputs)")));
    QVERIFY2(!writer.isEmpty(), "buildContextMenuData not found");
    QVERIFY2(writer.contains(QStringLiteral("PAYLOADFIELDSCOUNT")), "the payload is not sized by PAYLOADFIELDSCOUNT");
    QVERIFY2(!writer.contains(QStringLiteral("data<<")), "the payload is filled by append order again");
    QVERIFY2(!writer.contains(QStringLiteral("data.append(")) && !writer.contains(QStringLiteral("data+=")) && !writer.contains(QStringLiteral("data.push_back(")),
             "the payload is filled by append order again");
    for (const QString &field : fields) {
        QVERIFY2(writer.contains(QStringLiteral("[%1]=").arg(field)) || writer.contains(QStringLiteral("::%1]=").arg(field)),
                 qPrintable(QStringLiteral("buildContextMenuData never assigns %1").arg(field)));
    }
}

// Effects must feed the pure decision layer, not keep a second copy of the border switch or the
// corner translation; the unit test only covers the header.
void SourceGuardTest::effects_delegatesBorderDecisionToThePureLayer()
{
    const QString src = withoutComments(readRepoFile(QStringLiteral("app/view/effects.cpp")));
    QVERIFY2(!src.isEmpty(), "app/view/effects.cpp unreadable");

    const QString borders = stripped(functionBody(src, QStringLiteral("void Effects::updateEnabledBorders()")));
    QVERIFY2(!borders.isEmpty(), "Effects::updateEnabledBorders not found");
    QVERIFY2(borders.contains(QStringLiteral("EnabledBordersDecision::enabledBorders(")), "updateEnabledBorders no longer calls the pure border decision");
    QVERIFY2(!borders.contains(QStringLiteral("borders&=~")), "updateEnabledBorders strips borders inline again");

    const QString mask = stripped(functionBody(src, QStringLiteral("QRegion Effects::customMask(const QRect &rect)")));
    QVERIFY2(!mask.isEmpty(), "Effects::customMask not found");
    QVERIFY2(mask.contains(QStringLiteral("maskWithoutCorners(")), "customMask no longer calls the pure corner mask");
    QVERIFY2(!mask.contains(QStringLiteral(".translate(")), "customMask translates the corner regions inline again");
}

// The spec carries dependency arms for openSUSE, Mageia and EPEL. A package-level chroot denylist
// removes those chroots from every build that names none (every webhook build) and the COPR API
// never reports it, so the missing builds look like nothing happened.
void SourceGuardTest::coprRecipe_chrootDenylist_sparesDistrosTheSpecBuilds()
{
    const QString spec = readRepoFile(QStringLiteral("rpm/latte-dock-qt6.spec"));
    const QString readme = readRepoFile(QStringLiteral("rpm/README.md"));
    QVERIFY2(!spec.isEmpty(), "rpm/latte-dock-qt6.spec unreadable");
    QVERIFY2(!readme.isEmpty(), "rpm/README.md unreadable");
    QVERIFY2(readme.contains(QStringLiteral("copr-cli add-package-scm")),
             "the package-creation recipe is no longer in rpm/README.md; this guard must follow it to wherever it went");

    struct Row
    {
        QString macro;
        QString prefix;
    };
    const QList<Row> rows = {{QStringLiteral("%{?suse_version}"), QStringLiteral("opensuse-")},
                             {QStringLiteral("%{?mgaversion}"), QStringLiteral("mageia-")},
                             {QStringLiteral("%{?rhel}"), QStringLiteral("epel-")}};
    for (const Row &row : rows) {
        QVERIFY2(spec.contains(row.macro),
                 qPrintable(QStringLiteral("the spec no longer tests %1; remove the %2 row from this guard").arg(row.macro, row.prefix)));
    }

    static const QRegularExpression denylistArg(QStringLiteral("--chroot-denylist[\\s=\\\\]+(\\S+)"));
    QRegularExpressionMatchIterator it = denylistArg.globalMatch(readme);
    while (it.hasNext()) {
        const QString arg = it.next().captured(1);
        for (const Row &row : rows) {
            QVERIFY2(!arg.contains(row.prefix),
                     qPrintable(QStringLiteral("rpm/README.md gives the package a chroot denylist naming %1 (%2); a denylist removes that distro from every webhook build")
                                    .arg(row.prefix, arg)));
        }
    }
}

void SourceGuardTest::configWindows_shareTheirHideBordersAndBlurCode()
{
    const QString base = readRepoFile(QStringLiteral("app/view/settings/subconfigview.cpp"));
    const QString baseHeader = stripped(readRepoFile(QStringLiteral("app/view/settings/subconfigview.h")));
    const QString primary = readRepoFile(QStringLiteral("app/view/settings/primaryconfigview.cpp"));
    const QString secondary = readRepoFile(QStringLiteral("app/view/settings/secondaryconfigview.cpp"));
    const QString canvas = readRepoFile(QStringLiteral("app/view/settings/canvasconfigview.cpp"));
    const QString explorer = readRepoFile(QStringLiteral("app/view/settings/widgetexplorerview.cpp"));

    // The three helpers live once, in the base.
    for (const QString &sig : {QStringLiteral("void SubConfigView::hideConfigWindow()"),
                               QStringLiteral("void SubConfigView::setEnabledBorders(KSvg::FrameSvg::EnabledBorders borders)"),
                               QStringLiteral("void SubConfigView::applyDialogBackgroundEffects()")}) {
        QVERIFY2(!stripped(functionBody(base, sig)).isEmpty(), qPrintable(sig + QStringLiteral(" not found in subconfigview.cpp")));
    }

    // The slide edge comes from the tested pure mapping, and the cast it feeds is
    // only sound while the two enums stay in step, which the compiler must check.
    const QString slide = stripped(functionBody(base, QStringLiteral("void SubConfigView::syncSlideEffect()")));
    QVERIFY2(!slide.isEmpty(), "syncSlideEffect() not found");
    QVERIFY2(slide.contains(QStringLiteral("PositionerGeometry::slideEdge(")), "syncSlideEffect must use PositionerGeometry::slideEdge");
    QVERIFY2(!slide.contains(QStringLiteral("casePlasma::Types::")), "syncSlideEffect re-derives the edge mapping");
    QVERIFY2(base.contains(QStringLiteral("static_assert")), "the SlideEdge/Slide enumerator check is gone while the cast stays");

    QVERIFY2(!secondary.contains(QStringLiteral("::hideConfigWindow()")), "secondaryconfigview.cpp defines its own hideConfigWindow");
    QVERIFY2(!canvas.contains(QStringLiteral("::hideConfigWindow()")), "canvasconfigview.cpp defines its own hideConfigWindow");

    struct Borders
    {
        const char *name;
        const QString *src;
        const char *sig;
    };
    const Borders borders[] = {{"primary", &primary, "void PrimaryConfigView::updateEnabledBorders()"},
                               {"secondary", &secondary, "void SecondaryConfigView::updateEnabledBorders()"},
                               {"canvas", &canvas, "void CanvasConfigView::updateEnabledBorders()"}};
    for (const Borders &b : borders) {
        const QString body = stripped(functionBody(*b.src, QString::fromUtf8(b.sig)));
        QVERIFY2(!body.isEmpty(), b.sig);
        QVERIFY2(body.contains(QStringLiteral("setEnabledBorders(borders);")), qPrintable(QStringLiteral("%1 updateEnabledBorders does not call the shared setter").arg(QString::fromUtf8(b.name))));
        QVERIFY2(!body.contains(QStringLiteral("dialogShadows()")), qPrintable(QStringLiteral("%1 updateEnabledBorders still repeats the shadow tail").arg(QString::fromUtf8(b.name))));
    }

    struct Effects
    {
        const char *name;
        const QString *src;
        const char *sig;
    };
    const Effects effects[] = {{"primary", &primary, "void PrimaryConfigView::updateEffects()"},
                               {"secondary", &secondary, "void SecondaryConfigView::updateEffects()"},
                               {"explorer", &explorer, "void WidgetExplorerView::updateEffects()"}};
    for (const Effects &e : effects) {
        const QString file = stripped(*e.src);
        const QString body = stripped(functionBody(*e.src, QString::fromUtf8(e.sig)));
        QVERIFY2(!body.isEmpty(), e.sig);
        QVERIFY2(!file.contains(QStringLiteral("enableBlurBehind")), qPrintable(QStringLiteral("%1 still repeats the blur mask").arg(QString::fromUtf8(e.name))));
        QVERIFY2(!file.contains(QStringLiteral("newKSvg::FrameSvg")), qPrintable(QStringLiteral("%1 still builds its own background").arg(QString::fromUtf8(e.name))));
        QCOMPARE(body, QStringLiteral("{applyDialogBackgroundEffects();}"));
    }

    for (const char *h : {"primaryconfigview.h", "secondaryconfigview.h", "widgetexplorerview.h"}) {
        QVERIFY2(!readRepoFile(QStringLiteral("app/view/settings/") + QString::fromUtf8(h)).contains(QStringLiteral("m_background")),
                 qPrintable(QStringLiteral("%1 still has its own m_background").arg(QString::fromUtf8(h))));
    }

    // The canvas owns its mask through updateInputRegion(); a dialog-background mask would break click-through.
    QVERIFY2(!canvas.contains(QStringLiteral("applyDialogBackgroundEffects")), "canvas must keep its own input mask");
    QVERIFY2(!canvas.contains(QStringLiteral("trackSizeForDialogBackgroundEffects")), "canvas must keep its own input mask");

    // Only primary and the widget explorer are callable from QML; the base virtual must not widen that.
    QVERIFY2(baseHeader.contains(QStringLiteral("virtualvoidhideConfigWindow();")), "base hideConfigWindow must be a plain virtual");
    QVERIFY2(!baseHeader.contains(QStringLiteral("Q_INVOKABLEvirtualvoidhideConfigWindow")), "base hideConfigWindow is invokable");
    QVERIFY2(!baseHeader.contains(QStringLiteral("Q_INVOKABLEvoidhideConfigWindow")), "base hideConfigWindow is invokable");
    const int slots = baseHeader.indexOf(QStringLiteral("publicQ_SLOTS:"));
    const int signalsAt = baseHeader.indexOf(QStringLiteral("Q_SIGNALS:"));
    QVERIFY2(slots >= 0 && signalsAt > slots, "subconfigview.h slot section not found");
    QVERIFY2(!baseHeader.mid(slots, signalsAt - slots).contains(QStringLiteral("hideConfigWindow")), "base hideConfigWindow became a slot");

    // The widget explorer holds the new borders back until it is visible so that the change is
    // announced again once the surface exists, which is what re-runs its mask and blur.
    const QString explorerBorders = stripped(functionBody(explorer, QStringLiteral("void WidgetExplorerView::updateEnabledBorders()")));
    QVERIFY2(explorerBorders.contains(QStringLiteral("if(isVisible()){m_enabledBorders=borders;}")),
             "the widget explorer must keep assigning its borders only while visible");
}

void SourceGuardTest::configPageTests_walkTreesThroughTheSharedHelper()
{
    // A hand-rolled walker that follows contentChildren is the tell: each file ended up with its own
    // edge set and result order, so a control one walker could not reach was simply invisible to it.
    const QStringList tests = sourcesUnder({QStringLiteral("tests/qml/pkg")}, QStringLiteral("tst_*.qml"));
    QVERIFY2(tests.size() > 10, "no package tests found");

    const QString helper = readRepoFile(QStringLiteral("tests/qml/shared/TreeWalk.js"));
    QVERIFY2(helper.contains(QStringLiteral("contentChildren")), "tests/qml/shared/TreeWalk.js lost its contentChildren edge");

    QStringList own;
    for (const QString &abs : tests) {
        if (readFile(abs).contains(QStringLiteral("contentChildren"))) {
            own << relativeToRepo(abs);
        }
    }
    own.sort();
    QVERIFY2(own.isEmpty(),
             qPrintable(QStringLiteral("these tests walk the object tree themselves; tree walking belongs in tests/qml/shared/TreeWalk.js:\n  %1")
                            .arg(own.join(QStringLiteral("\n  ")))));
}

QTEST_GUILESS_MAIN(SourceGuardTest)

#include "sourceguardtest.moc"
