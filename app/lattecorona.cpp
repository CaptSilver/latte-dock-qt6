/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmaibox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "lattecorona.h"

// local
#include <coretypes.h>
#include "alternativeshelper.h"
#include "apptypes.h"
#include "coronaengine.h"
#include "coronahelpers.h"
#include "lattedockadaptor.h"
#include "plasmascreenid.h"
#include "qmlobjectloader.h"
#include "screengeometrycalculator.h"
#include "screenpool.h"
#include "startuplayoutplanner.h"
#include "data/generictable.h"
#include "data/layouticondata.h"
#include "declarativeimports/interfaces.h"
#include "declarativeimports/contextmenulayerquickitem.h"
#include "indicator/factory.h"
#include "layout/abstractlayout.h"
#include "layout/centrallayout.h"
#include "layout/genericlayout.h"
#include "layouts/importer.h"
#include "layouts/manager.h"
#include "layouts/synchronizer.h"
#include "shortcuts/globalshortcuts.h"
#include "package/lattepackage.h"
#include "plasma/extended/backgroundcache.h"
#include "plasma/extended/backgroundtracker.h"
#include "plasma/extended/screengeometries.h"
#include "plasma/extended/screenpool.h"
#include "plasma/extended/theme.h"
#include "settings/universalsettings.h"
#include "templates/templatesmanager.h"
#include "view/originalview.h"
#include "view/positioner.h"
#include "view/view.h"
#include "view/settings/viewsettingsfactory.h"
#include "view/windowstracker/windowstracker.h"
#include "view/windowstracker/allscreenstracker.h"
#include "view/windowstracker/currentscreentracker.h"
#include "wm/abstractwindowinterface.h"
#include "wm/schemecolors.h"
#include "wm/waylandinterface.h"
#include "wm/tracker/lastactivewindow.h"
#include "wm/tracker/schemes.h"
#include "wm/tracker/windowstracker.h"

// Qt
#include <QAction>
#include <QApplication>
#include <QScreen>
#include <QWindow>
#include <QDBusConnection>
#include <QDebug>
#include <QFile>
#include <QFontDatabase>
#include <QPointer>
#include <QQmlContext>
#include <QProcess>

// Plasma
#include <Plasma/Plasma>
#include <Plasma/Applet>
#include <Plasma/Corona>
#include <Plasma/Containment>
#include <PlasmaQuick/ConfigView>

// KDE
#include <KActionCollection>
#include <KPluginMetaData>
#include <KGlobalAccel>
#include <KLocalizedString>
#include <KPackage/Package>
#include <KPackage/PackageLoader>
#include <PlasmaActivities/Consumer>
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/registry.h>
#include <KWayland/Client/plasmashell.h>
#include <KWayland/Client/plasmawindowmanagement.h>

namespace Latte {

Corona::Corona(bool defaultLayoutOnStartup, QString layoutNameOnStartUp, QString addViewTemplateName, int userSetMemoryUsage, QObject *parent)
    : Plasma::Corona(parent),
      m_defaultLayoutOnStartup(defaultLayoutOnStartup),
      m_userSetMemoryUsage(userSetMemoryUsage),
      m_layoutNameOnStartUp(layoutNameOnStartUp),
      m_startupAddViewTemplateName(addViewTemplateName)
{
    //! The engine owns the collaborators; it hands this shell its m_engine pointer first thing
    //! so accessor forwarding already works while the collaborators construct.
    m_engine = new CoronaEngine(this);

    connect(qApp, &QApplication::aboutToQuit, this, &Corona::onAboutToQuit);

    KPackage::Package package(new Latte::Package(this));

    if (!package.isValid()) {
        qWarning() << staticMetaObject.className()
                   << "the package" << package.metadata().rawData() << "is invalid!";
        return;
    } else {
        qDebug() << staticMetaObject.className()
                 << "the package" << package.metadata().rawData() << "is valid!";
    }

    setKPackage(package);

    //! collaborators load after the package has been set
    m_engine->init();

    qmlRegisterTypes();

    if (m_engine->activitiesConsumer() && (m_engine->activitiesConsumer()->serviceStatus() == KActivities::Consumer::Running)) {
        load();
    }

    connect(m_engine->activitiesConsumer(), &KActivities::Consumer::serviceStatusChanged, this, &Corona::load);

    m_viewsScreenSyncTimer.setSingleShot(true);
    m_viewsScreenSyncTimer.setInterval(m_engine->universalSettings()->screenTrackerInterval());
    connect(&m_viewsScreenSyncTimer, &QTimer::timeout, this, &Corona::syncLatteViewsToScreens);
    connect(m_engine->universalSettings(), &UniversalSettings::screenTrackerIntervalChanged, this, [this]() {
        m_viewsScreenSyncTimer.setInterval(m_engine->universalSettings()->screenTrackerInterval());
    });

    //! Dbus adaptor initialization
    new LatteDockAdaptor(this);
    QDBusConnection dbus = QDBusConnection::sessionBus();
    dbus.registerObject(QStringLiteral("/Latte"), this);
}

Corona::~Corona()
{
    m_engine->deleteLater();

    qDebug() << "Latte Corona - deleted...";

    if (!m_importFullConfigurationFile.isEmpty()) {
        //!NOTE: Restart latte to import the new configuration
        qDebug() << "Executing Import Full Configuration command : latte-dock --import-full" << m_importFullConfigurationFile;

        QProcess::startDetached(QStringLiteral("latte-dock"), {QStringLiteral("--import-full"), m_importFullConfigurationFile});
    }
}

void Corona::onAboutToQuit()
{
    m_inQuit = true;

    //! BEGIN: Give the time to slide-out views when closing
    layoutsManager()->synchronizer()->hideAllViews();

    //! Must stay after hideAllViews(): that emits currentLayoutIsSwitching, which the settings
    //! window connected to hideConfigWindow() in its own constructor, so it closes itself first.
    //! Closing is what runs PrimaryConfigView::hideEvent -- clearing userConfiguring on the
    //! containment, and on a visibility-mode change asking the layout to recreate the view.
    //! Deleting first would skip that path rather than trigger it: a QWindow destructor cannot
    //! reach an override, since the derived object is already gone when ~QWindow hides it.
    //! It also has to be a real delete -- unload() below destroys the views synchronously, so a
    //! deleteLater() posted here is never delivered.
    viewSettingsFactory()->unloadSettingsWindow();

    m_viewsScreenSyncTimer.stop();

    if (layoutsManager()->memoryUsage() == MemoryUsage::SingleLayout) {
        cleanConfig();
    }

    if (layoutsManager()->memoryUsage() == Latte::MemoryUsage::MultipleLayouts) {
        layoutsManager()->importer()->setMultipleLayoutsStatus(Latte::MultipleLayouts::Paused);
    }

    qDebug() << "Latte Corona - unload: containments ...";
    layoutsManager()->unload();
}

void Corona::load()
{
    if (activitiesConsumer() && (activitiesConsumer()->serviceStatus() == KActivities::Consumer::Running) && m_activitiesStarting) {
        m_activitiesStarting = false;

        disconnect(activitiesConsumer(), &KActivities::Consumer::serviceStatusChanged, this, &Corona::load);

        templatesManager()->init();
        layoutsManager()->init();

        //! Plasma 6's base availableScreenRe{ct,gion}Changed take an int screen id; derive it from
        //! the origin view's positioner. Member-function slots (not lambdas) so Qt::UniqueConnection
        //! stays valid — UniqueConnection is illegal with functor/lambda connections and aborts.
        connect(this, &Corona::availableScreenRectChangedFrom, this, &Corona::onAvailableScreenRectChangedFrom, Qt::UniqueConnection);
        connect(this, &Corona::availableScreenRegionChangedFrom, this, &Corona::onAvailableScreenRegionChangedFrom, Qt::UniqueConnection);
        connect(screenPool(), &ScreenPool::primaryScreenChanged, this, &Corona::onScreenCountChanged, Qt::UniqueConnection);

        StartupInputs inputs;
        inputs.userSetMemoryUsage = m_userSetMemoryUsage;
        inputs.currentMemoryUsage = universalSettings()->layoutsMemoryUsage();
        inputs.singleModeLayoutName = universalSettings()->singleModeLayoutName();
        inputs.defaultLayoutOnStartup = m_defaultLayoutOnStartup;
        inputs.layoutNameOnStartUp = m_layoutNameOnStartUp;
        inputs.defaultLayoutTemplateName = i18n(Templates::DEFAULTLAYOUTTEMPLATENAME);

        //! the planner only needs to know whether the chosen single layout and the Default
        //! template already exist; layoutExists() is a side-effect-free query.
        if (layoutsManager()->synchronizer()->layoutExists(inputs.singleModeLayoutName)) {
            inputs.existingLayoutNames << inputs.singleModeLayoutName;
        }
        if (layoutsManager()->synchronizer()->layoutExists(inputs.defaultLayoutTemplateName)) {
            inputs.existingLayoutNames << inputs.defaultLayoutTemplateName;
        }

        const StartupPlan plan = StartupLayoutPlanner::plan(inputs);

        if (plan.memoryUsageToSet.has_value()) {
            universalSettings()->setLayoutsMemoryUsage(plan.memoryUsageToSet.value());
        }

        QString loadLayoutName = plan.loadLayoutName;

        if (plan.createFreshDefaultLayout) {
            //! force loading a NEW default layout even though a default layout may already exist
            const QString newDefaultLayoutPath = templatesManager()->newLayout(QString(), inputs.defaultLayoutTemplateName);
            loadLayoutName = Layout::AbstractLayout::layoutName(newDefaultLayoutPath);
        } else if (plan.ensureDefaultLayoutExists) {
            //! the chosen single layout is gone; create the Default template if it is missing too
            const QString path = templatesManager()->newLayout(QString(), inputs.defaultLayoutTemplateName);
            layoutsManager()->setOnAllActivities(Layout::AbstractLayout::layoutName(path));
        }

        layoutsManager()->loadLayoutOnStartup(loadLayoutName);

        //! load screens signals such screenGeometryChanged in order to support
        //! plasmoid.screenGeometry properly
        for (QScreen *screen : qGuiApp->screens()) {
            onScreenAdded(screen);
        }

        connect(layoutsManager()->synchronizer(), &Layouts::Synchronizer::initializationFinished, [this]() {
            if (!m_startupAddViewTemplateName.isEmpty()) {
                //! user requested through cmd startup to add view from specific view template and we can add it after the startup
                //! sequence has loaded all required layouts properly
                addView(0, m_startupAddViewTemplateName);
                m_startupAddViewTemplateName = QString();
            }
        });

        m_inStartup = false;

        connect(qGuiApp, &QGuiApplication::screenAdded, this, &Corona::onScreenAdded, Qt::UniqueConnection);
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, &Corona::onScreenRemoved, Qt::UniqueConnection);
    }
}

void Corona::unload()
{
    qDebug() << "unload: removing containments...";

    while (!containments().isEmpty()) {
        //deleting a containment will remove it from the list due to QObject::destroyed connect in Corona
        //this form doesn't crash, while qDeleteAll(containments()) does
        delete containments().first();
    }
}

KWayland::Client::PlasmaShell *Corona::waylandCoronaInterface() const
{
    return m_engine->waylandCoronaInterface();
}

void Corona::cleanConfig()
{
    QSet<uint> liveContainmentIds;
    QHash<uint, QSet<uint>> liveAppletIds;

    for (const auto containment : containments()) {
        liveContainmentIds.insert(containment->id());

        QSet<uint> appletIds;
        for (const auto applet : containment->applets()) {
            appletIds.insert(applet->id());
        }
        liveAppletIds.insert(containment->id(), appletIds);
    }

    auto containmentsEntries = config()->group(QStringLiteral("Containments"));

    if (CoronaHelpers::pruneObsoleteContainmentConfig(containmentsEntries, liveContainmentIds, liveAppletIds)) {
        config()->sync();
        qDebug() << "configuration file cleaned...";
    }
}

bool Corona::inQuit() const
{
    return m_inQuit;
}

KActivities::Consumer *Corona::activitiesConsumer() const
{
    return m_engine->activitiesConsumer();
}

PanelShadows *Corona::dialogShadows() const
{
    return m_engine->dialogShadows();
}

GlobalShortcuts *Corona::globalShortcuts() const
{
    return m_engine->globalShortcuts();
}

ScreenPool *Corona::screenPool() const
{
    return m_engine->screenPool();
}

UniversalSettings *Corona::universalSettings() const
{
    return m_engine->universalSettings();
}

ViewSettingsFactory *Corona::viewSettingsFactory() const
{
    return m_engine->viewSettingsFactory();
}

WindowSystem::AbstractWindowInterface *Corona::wm() const
{
    return m_engine->wm();
}

Indicator::Factory *Corona::indicatorFactory() const
{
    return m_engine->indicatorFactory();
}

Layouts::Manager *Corona::layoutsManager() const
{
    return m_engine->layoutsManager();
}

Templates::Manager *Corona::templatesManager() const
{
    return m_engine->templatesManager();
}

PlasmaExtended::ScreenPool *Corona::plasmaScreenPool() const
{
    return m_engine->plasmaScreenPool();
}

PlasmaExtended::Theme *Corona::themeExtended() const
{
    return m_engine->themeExtended();
}

PlasmaScreenId Corona::numScreens() const
{
    return static_cast<PlasmaScreenId>(m_engine->numScreens());
}

QRect Corona::screenGeometry(PlasmaScreenId id) const
{
    //! an id that is no screen (UINT_MAX, a containment that was never placed) gets the
    //! primary screen, the same as any other id the screen pool does not know
    return m_engine->screenGeometry(latteScreenId(id));
}

CentralLayout *Corona::centralLayout(QString name) const
{
    CentralLayout *result{nullptr};

    if (!name.isEmpty()) {
        result = layoutsManager()->synchronizer()->centralLayout(name);
    }

    return result;
}

Layout::GenericLayout *Corona::layout(QString name) const
{
    Layout::GenericLayout *result{nullptr};

    if (!name.isEmpty()) {
        result = layoutsManager()->synchronizer()->layout(name);
    }

    return result;
}

QRegion Corona::availableScreenRegion(PlasmaScreenId id) const
{
    const int screenId = latteScreenId(id);

    if (screenId == NOSCREEN) {
        return QRegion();
    }

    return m_engine->availableScreenRegion(screenId);
}

QRegion Corona::availableScreenRegionWithCriteria(int id,
                                                  QString activityid,
                                                  QList<Types::Visibility> ignoreModes,
                                                  QList<Plasma::Types::Location> ignoreEdges,
                                                  bool ignoreExternalPanels,
                                                  bool desktopUse) const
{
    return m_engine->availableScreenRegionWithCriteria(id, activityid, ignoreModes, ignoreEdges, ignoreExternalPanels, desktopUse);
}

QRect Corona::availableScreenRect(PlasmaScreenId id) const
{
    const int screenId = latteScreenId(id);

    if (screenId == NOSCREEN) {
        return QRect();
    }

    return m_engine->availableScreenRect(screenId);
}

QRect Corona::availableScreenRectWithCriteria(int id,
                                              QString activityid,
                                              QList<Types::Visibility> ignoreModes,
                                              QList<Plasma::Types::Location> ignoreEdges,
                                              bool ignoreExternalPanels,
                                              bool desktopUse) const
{
    return m_engine->availableScreenRectWithCriteria(id, activityid, ignoreModes, ignoreEdges, ignoreExternalPanels, desktopUse);
}

void Corona::emitAvailableScreenAreaChangedForAll()
{
    for (QScreen *screen : qGuiApp->screens()) {
        const std::optional<PlasmaScreenId> id = plasmaScreenId(screenPool()->id(screen->name()));

        if (id) {
            Q_EMIT availableScreenRectChanged(*id);
            Q_EMIT availableScreenRegionChanged(*id);
        }
    }
}

void Corona::onScreenAdded(QScreen *screen)
{
    Q_ASSERT(screen);

    int id = screenPool()->id(screen->name());

    if (id == -1) {
        screenPool()->insertScreenMapping(screen->name());
    }

    connect(screen, &QScreen::geometryChanged, this, &Corona::onScreenGeometryChanged);

    const std::optional<PlasmaScreenId> addedId = plasmaScreenId(screenPool()->id(screen->name()));

    if (addedId) {
        Q_EMIT availableScreenRectChanged(*addedId);
        Q_EMIT screenAdded(*addedId);
    }

    onScreenCountChanged();
}

void Corona::onScreenRemoved(QScreen *screen)
{
    disconnect(screen, &QScreen::geometryChanged, this, &Corona::onScreenGeometryChanged);
    onScreenCountChanged();
}

void Corona::onScreenCountChanged()
{
    m_viewsScreenSyncTimer.start();
}

void Corona::onScreenGeometryChanged(const QRect &geometry)
{
    Q_UNUSED(geometry);

    QScreen *screen = qobject_cast<QScreen *>(sender());

    if (!screen) {
        return;
    }

    const std::optional<PlasmaScreenId> id = plasmaScreenId(screenPool()->id(screen->name()));

    if (id) {
        Q_EMIT screenGeometryChanged(*id);
        Q_EMIT availableScreenRegionChanged(*id);
        Q_EMIT availableScreenRectChanged(*id);
    }
}

void Corona::onAvailableScreenRectChangedFrom(Latte::View *origin)
{
    if (origin && origin->positioner()) {
        const std::optional<PlasmaScreenId> id = plasmaScreenId(origin->positioner()->currentScreenId());

        if (id) {
            Q_EMIT availableScreenRectChanged(*id);
        }
    }
}

void Corona::onAvailableScreenRegionChangedFrom(Latte::View *origin)
{
    if (origin && origin->positioner()) {
        const std::optional<PlasmaScreenId> id = plasmaScreenId(origin->positioner()->currentScreenId());

        if (id) {
            Q_EMIT availableScreenRegionChanged(*id);
        }
    }
}

//! the central functions that updates loading/unloading latteviews
//! concerning screen changed (for multi-screen setups mainly)
void Corona::syncLatteViewsToScreens()
{
    layoutsManager()->synchronizer()->syncLatteViewsToScreens();
}

int Corona::primaryScreenId() const
{
    return screenPool()->primaryScreenId();
}

void Corona::quitApplication()
{
    m_inQuit = true;

    //! this code must be called asynchronously because it is called
    //! also from qml (Settings window).
    QTimer::singleShot(300, [this]() {
        layoutsManager()->hideLatteSettingsDialog();
        layoutsManager()->synchronizer()->hideAllViews();
    });

    //! give the time for the views to hide themselves
    QTimer::singleShot(800, [this]() {
        qGuiApp->quit();
    });
}

void Corona::loadDefaultLayout()
{
  //disabled
}

#if !LATTE_LIBPLASMA_6_8_API
int Corona::screenForContainment(const Plasma::Containment *containment) const
{
    //! libplasma before 6.7.90 calls this on every Containment::screen(), so answer from the
    //! pending updates or the views and fall back to lastScreen()

    //case in which this containment is child of an applet, hello systray :)
    if (Plasma::Applet *parentApplet = qobject_cast<Plasma::Applet *>(containment->parent())) {
        if (Plasma::Containment *cont = parentApplet->containment()) {
            return screenForContainment(cont);
        } else {
            return -1;
        }
    }

    Plasma::Containment *c = const_cast<Plasma::Containment *>(containment);
    int scrId = layoutsManager()->synchronizer()->screenForContainment(c);

    if (scrId >= 0) {
        return scrId;
    }

    //! a view that has its containment but is not in a layout's view lists (yet) is still
    //! on a screen, and it is the same screen the view tells libplasma 6.8 about
    for (QWindow *window : qGuiApp->allWindows()) {
        auto *view = qobject_cast<Latte::View *>(window);

        if (view && view->containment() == containment && view->positioner()) {
            scrId = view->positioner()->screenIdForContainment();

            if (scrId >= 0) {
                return scrId;
            }
        }
    }

    return containment->lastScreen();
}
#endif

void Corona::showAlternativesForApplet(Plasma::Applet *applet)
{
    const QString alternativesQML = kPackage().filePath("appletalternativesui");

    if (alternativesQML.isEmpty()) {
        return;
    }

    QPointer<Latte::View> latteView = layoutsManager()->synchronizer()->viewForContainment(applet->containment());

    auto *loader = new QmlObjectLoader(latteView ? static_cast<QObject *>(latteView.data()) : this);
    auto *helper = new AlternativesHelper(applet, loader);
    loader->rootContext()->setContextProperty(QStringLiteral("alternativesHelper"), helper);

    if (!loader->load(QUrl::fromLocalFile(alternativesQML))) {
        delete loader;
        return;
    }

    if (latteView) {
        latteView->setAlternativesIsShown(true);
    }

    //! the dialog goes away with its view, with the applet, or when it is closed
    loader->deleteLaterWhenHidden();

    //! Alternative dialog signals
    connect(helper, &QObject::destroyed, this, [latteView]() {
        if (latteView) {
            latteView->setAlternativesIsShown(false);
        }
    });

    connect(applet, &Plasma::Applet::destroyedChanged, loader, [loader](bool destroyed) {
        if (destroyed) {
            loader->deleteLater();
        }
    });
}

QStringList Corona::containmentsIds()
{
    QStringList ids;

    for(const auto containment : containments()) {
        ids << QString::number(containment->id());
    }

    return ids;
}

QStringList Corona::appletsIds()
{
    QStringList ids;

    for(const auto containment : containments()) {
        auto applets = containment->config().group(QStringLiteral("Applets"));
        ids << applets.groupList();
    }

    return ids;
}

//! Activate launcher menu through dbus interface
void Corona::activateLauncherMenu()
{
    globalShortcuts()->activateLauncherMenu();
}

void Corona::windowColorScheme(QString windowIdAndScheme)
{
    const QString scheme = CoronaHelpers::parseWindowIdAndScheme(windowIdAndScheme).scheme;
    auto *schemes = wm()->schemesTracker();

    //! The window id in the request is not used: the scheme goes to the active window. The delay
    //! gives the compositor time to report the activation that came with the request, otherwise
    //! the active window may not be the one that asked.
    QTimer::singleShot(200, schemes, [schemes, scheme]() {
        schemes->setColorSchemeForActiveWindow(scheme);
    });
}

//! update badge for specific view item
void Corona::updateDockItemBadge(QString identifier, QString value)
{
    globalShortcuts()->updateViewItemBadge(identifier, value);
}

void Corona::setAutostart(const bool &enabled)
{
    universalSettings()->setAutostart(enabled);
}

void Corona::switchToLayout(QString layout)
{
    if (CoronaHelpers::isLayoutFilePath(layout)) {
        importLayoutFile(layout);
    } else {
        layoutsManager()->switchToLayout(layout);
    }
}

void Corona::importLayoutFile(const QString &filepath, const QString &suggestedLayoutName)
{
    if (!CoronaHelpers::isLayoutFilePath(filepath)) {
        qDebug() << i18n("The layout cannot be imported from file :: ") << filepath;
        return;
    }

    //! Import and load runtime a layout through dbus interface
    //! It can be used from external programs that want to update runtime
    //! the Latte shown layout
    QString layoutPath = CoronaHelpers::cleanLayoutFilePath(filepath);

    //! check out layoutpath existence
    if (QFileInfo(layoutPath).exists()) {
        qDebug() << " Layout is going to be imported and loaded from file :: " << layoutPath << " with suggested name :: " << suggestedLayoutName;

        QString importedLayout = layoutsManager()->importer()->importLayout(layoutPath, suggestedLayoutName);

        if (importedLayout.isEmpty()) {
            qDebug() << i18n("The layout cannot be imported from file :: ") << layoutPath;
        } else {
            layoutsManager()->switchToLayout(importedLayout, MemoryUsage::SingleLayout);
        }
    } else {
        qDebug() << " Layout from missing file can not be imported and loaded :: " << layoutPath;
    }
}

void Corona::showSettingsWindow(int page)
{
    if (m_inStartup) {
        qWarning() << "Latte: showSettingsWindow ignored, startup not finished (KActivities service not Running?)";
        return;
    }

    const int validPage = CoronaHelpers::validPageOrFirst(page, Settings::Dialog::LayoutPage, Settings::Dialog::PreferencesPage);

    layoutsManager()->showLatteSettingsDialog(static_cast<Settings::Dialog::ConfigurationPage>(validPage));
}

QStringList Corona::contextMenuData(const uint &containmentId)
{
    auto view = layoutsManager()->synchronizer()->viewForContainment(containmentId);

    CoronaHelpers::ContextMenuInputs inputs;
    inputs.memoryUsage = (int)layoutsManager()->memoryUsage();
    inputs.centralLayoutsNames = layoutsManager()->centralLayoutsNames();
    inputs.currentLayoutsNames = layoutsManager()->synchronizer()->currentLayoutsNames();
    inputs.alwaysShownActions = universalSettings()->contextMenuActionsAlwaysShown();

    for (const auto &layoutName : layoutsManager()->synchronizer()->menuLayouts()) {
        if (layoutsManager()->synchronizer()->centralLayout(layoutName) || layoutsManager()->memoryUsage() == Latte::MemoryUsage::SingleLayout) {
            Data::LayoutIcon layouticon = layoutsManager()->iconForLayout(layoutName);
            CoronaHelpers::ContextMenuLayoutEntry entry;
            entry.name = layoutName;
            entry.isBackgroundFile = layouticon.isBackgroundFile;
            entry.iconName = layouticon.name;
            inputs.menuLayouts << entry;
        }
    }

    inputs.selectedViewLayoutName = view ? view->layout()->name() : QString();
    inputs.viewType = (int)(view ? view->type() : Types::DockView);

    if (view && view->isOriginal()) {
        auto originalview = qobject_cast<Latte::OriginalView *>(view);
        inputs.viewIsOriginal = true;
        inputs.viewClonesCount = originalview->clonesCount();
    } else if (view && view->isCloned()) {
        inputs.viewIsCloned = true;
    }

    return CoronaHelpers::buildContextMenuData(inputs);
}

QStringList Corona::viewTemplatesData()
{
    QStringList data;

    Latte::Data::GenericTable<Data::Generic> viewtemplates = templatesManager()->viewTemplates();

    for(int i=0; i<viewtemplates.rowCount(); ++i) {
        data << viewtemplates[i].name;
        data << viewtemplates[i].id;
    }

    return data;
}

void Corona::addView(const uint &containmentId, const QString &templateId)
{
    //! callers send a template name or a template file, whichever they have
    const QString templateFile = templatesManager()->viewTemplateFileFor(templateId);
    bool added{false};

    if (containmentId <= 0) {
        auto currentlayouts = layoutsManager()->currentLayouts();
        if (currentlayouts.count() > 0 && currentlayouts[0]->isActive()) {
            added = currentlayouts[0]->newViewFromTemplateFile(templateFile, screenPool()->primaryScreenId());
        }
    } else {
        auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
        if (view) {
            added = view->newView(templateFile);
        }
    }

    if (!added) {
        qWarning() << "Latte: addView created no view for template" << templateId << "and containment" << containmentId;
    }
}

void Corona::duplicateView(const uint &containmentId)
{
    auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
    if (view) {
        view->duplicateView();
    }
}

void Corona::exportViewTemplate(const uint &containmentId)
{
    auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
    if (view) {
        view->exportTemplate();
    }
}

void Corona::moveViewToLayout(const uint &containmentId, const QString &layoutName)
{
    auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
    if (view && !layoutName.isEmpty() && view->layout()->name() != layoutName) {
        Latte::Types::ScreensGroup screensgroup{Latte::Types::SingleScreenGroup};

        if (view->isOriginal()) {
            auto originalview = qobject_cast<Latte::OriginalView *>(view);
            screensgroup = originalview->screensGroup();
        }

        view->positioner()->setNextLocation(layoutName, screensgroup, QString(), Plasma::Types::Floating, Latte::Types::NoneAlignment);
    }
}

void Corona::removeView(const uint &containmentId)
{
    auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
    if (view) {
        view->removeView();
    }
}

void Corona::addApplet(const uint &containmentId, const QString &pluginId)
{
    auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
    if (view && view->extendedInterface()) {
        view->extendedInterface()->addApplet(pluginId);
    }
}

void Corona::removeApplet(const uint &containmentId, const uint &appletId)
{
    auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
    if (view && view->extendedInterface()) {
        view->extendedInterface()->removeApplet((int)appletId);
    }
}

void Corona::triggerAppletAction(const uint &containmentId, const uint &appletId, const QString &actionName)
{
    auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
    if (!view || !view->containment()) {
        return;
    }

    const auto applets = view->containment()->applets();
    for (auto *applet : applets) {
        if (applet->id() == appletId) {
            if (QAction *act = applet->internalAction(actionName)) {
                act->trigger();
            }
            return;
        }
    }
}

QList<uint> Corona::appletIds(const uint &containmentId)
{
    QList<uint> ids;
    auto view = layoutsManager()->synchronizer()->viewForContainment((int)containmentId);
    if (view && view->containment()) {
        const auto applets = view->containment()->applets();
        for (auto *applet : applets) {
            ids << applet->id();
        }
    }
    return ids;
}

QList<uint> Corona::containmentIds()
{
    QList<uint> ids;
    const auto views = layoutsManager()->synchronizer()->currentViews();
    for (auto *view : views) {
        if (view && view->containment()) {
            ids << view->containment()->id();
        }
    }
    return ids;
}

void Corona::setBackgroundFromBroadcast(QString activity, QString screenName, QString filename)
{
    if (filename.startsWith(QLatin1String("file://"))) {
        filename = filename.remove(0,7);
    }

    PlasmaExtended::BackgroundCache::self()->setBackgroundFromBroadcast(activity, screenName, filename);
}

void Corona::setBroadcastedBackgroundsEnabled(QString activity, QString screenName, bool enabled)
{
    PlasmaExtended::BackgroundCache::self()->setBroadcastedBackgroundsEnabled(activity, screenName, enabled);
}

void Corona::toggleHiddenState(QString layoutName, QString viewName, QString screenName, int screenEdge)
{
    if (layoutName.isEmpty()) {
        for(auto layout : layoutsManager()->currentLayouts()) {
            layout->toggleHiddenState(viewName, screenName, (Plasma::Types::Location)screenEdge);
        }
    } else {
        Layout::GenericLayout *gLayout = layout(layoutName);

        if (gLayout) {
            gLayout->toggleHiddenState(viewName, screenName, (Plasma::Types::Location)screenEdge);
        }
    }
}

void Corona::importFullConfiguration(const QString &file)
{
    m_importFullConfigurationFile = file;
    quitApplication();
}

inline void Corona::qmlRegisterTypes() const
{   
    qmlRegisterType<Latte::BackgroundTracker>("org.kde.latte.private.app", 0, 1, "BackgroundTracker");
    qmlRegisterType<Latte::Interfaces>("org.kde.latte.private.app", 0, 1, "Interfaces");
    qmlRegisterType<Latte::ContextMenuLayerQuickItem>("org.kde.latte.private.app", 0, 1, "ContextMenuLayer");
    qmlRegisterAnonymousType<QScreen>("latte-dock", 1);
    qmlRegisterAnonymousType<Latte::View>("latte-dock", 1);
    qmlRegisterAnonymousType<Latte::ViewPart::WindowsTracker>("latte-dock", 1);
    qmlRegisterAnonymousType<Latte::ViewPart::TrackerPart::CurrentScreenTracker>("latte-dock", 1);
    qmlRegisterAnonymousType<Latte::ViewPart::TrackerPart::AllScreensTracker>("latte-dock", 1);
    qmlRegisterAnonymousType<Latte::WindowSystem::SchemeColors>("latte-dock", 1);
    qmlRegisterAnonymousType<Latte::WindowSystem::Tracker::LastActiveWindow>("latte-dock", 1);
    qmlRegisterAnonymousType<Latte::Types>("latte-dock", 1);

}

}
