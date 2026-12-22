/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LAYOUTSSYNCHRONIZER_H
#define LAYOUTSSYNCHRONIZER_H

// local
#include "../apptypes.h"
#include "../data/activitystatescache.h"
#include "../data/layoutdata.h"
#include "../data/layoutstable.h"
#include "../libplasmaapi.h"

// Qt
#include <QObject>
#include <QHash>
#include <QTimer>
#include <QStringList>


namespace Latte {
class CentralLayout;
class View;
namespace Layout{
class GenericLayout;
}
namespace Layouts {
class Manager;
}
}

namespace Plasma {
class Containment;
}

namespace KActivities {
class Controller;
}

namespace Latte {
namespace Layouts {

//! This is a Layouts map in the following structure:
//! ACTIVITY ID -> Layout Names for that activity
typedef QHash<QString, QStringList> AssignedLayoutsHash;

//! Layouts::Synchronizer is a very IMPORTANT class which is responsible
//! for all ACTIVE layouts, meaning layouts that have been loaded
//! in memory.
//!
//! The main task of Synchronizer is to load/unload layouts based
//! on "user preferences"/"activities settings"/"application current
//! phase" (e.g. startup/closing)
//!

class Synchronizer : public QObject {
    Q_OBJECT

public:
    Synchronizer(QObject *parent);
    ~Synchronizer() override;

    void unloadLayouts();

    void hideAllViews();
    void syncActiveLayoutsToOriginalFiles();
    void syncLatteViewsToScreens();
    void syncMultipleLayoutsToActivities(QStringList preloadedLayouts = QStringList());

    //! In that case single layout file must be removed after loading the new layout
    void setIsSingleLayoutInDeprecatedRenaming(const bool &enabled);

    bool latteViewExists(Latte::View *view) const;
    bool layoutExists(QString layoutName) const;
    //! switch to specified layout, default previousMemoryUsage means that it didn't change
    bool switchToLayout(QString layoutName,  MemoryUsage::LayoutsMemory newMemoryUsage = MemoryUsage::Current);

    int centralLayoutPos(QString id) const;

    QStringList centralLayoutsNames();
    QStringList currentLayoutsNames() const;
    QStringList layouts() const;
    QStringList menuLayouts() const;

    QStringList activities();
    QStringList freeActivities();
    QStringList runningActivities();
    QStringList freeRunningActivities(); //! These are activities that haven't been assigned to specific layout
    QStringList validActivities(const QStringList &layoutActivities);

#if !LATTE_LIBPLASMA_6_8_API
    //! the screen a containment is on, asked by Corona::screenForContainment
    int screenForContainment(Plasma::Containment *containment);
#endif
    Latte::View *viewForContainment(Plasma::Containment *containment);
    Latte::View *viewForContainment(uint id);

    QList<CentralLayout *> currentLayouts() const;
    QList<Latte::View *> currentViews() const;
    QList<Latte::View *> currentViewsWithPlasmaShortcuts() const;
    QList<Latte::View *> currentOriginalViews() const;
    QList<Latte::View *> sortedCurrentViews() const;
    QList<Latte::View *> sortedCurrentOriginalViews() const;
    QList<Latte::View *> viewsBasedOnActivityId(const QString &id) const;

    CentralLayout *centralLayout(QString layoutname) const;
    Layout::GenericLayout *layout(QString layoutname) const;

    //! Loads the layout into the shared corona and makes it a central layout. Returns nullptr,
    //! and leaves the layout inactive, when its containments could not be imported.
    CentralLayout *activateLayout(const QString &layoutName, bool importContainments);

    QList<CentralLayout *> centralLayoutsForActivity(const QString activityid) const;

    KActivities::Controller *activitiesController() const;

    Data::Layout data(const QString &storedLayoutName) const;
    Data::LayoutsTable layoutsTable() const;
    void setLayoutsTable(const Data::LayoutsTable &table);

public Q_SLOTS:
    void initLayouts();
    void updateKWinDisabledBorders();

    void updateLayoutsTable();

Q_SIGNALS:
    void centralLayoutsChanged();
    void layoutsChanged();
    void initializationFinished();

    void currentLayoutIsSwitching(QString layoutName);

    void newLayoutAdded(const Data::Layout &layout);
    void layoutActivitiesChanged(const Data::Layout &layout);

private Q_SLOTS:
    void onActivityRemoved(const QString &activityid);
    void onLayoutAdded(const QString &layoutpath);

    void unloadPreloadedLayouts();
    void reloadAssignedLayouts();
    void updateBorderlessMaximizedAfterTimer();

private:
    void addLayout(CentralLayout *layout);
    void unloadCentralLayout(CentralLayout *layout);
    void unloadLayouts(const QStringList &layoutNames, const QStringList &preloadedLayouts);

    bool initSingleMode(QString layoutName);
    bool initMultipleMode(QString layoutName);

    bool switchToLayoutInMultipleMode(QString layoutName);
    bool switchToLayoutInSingleMode(QString layoutName);
    bool switchToLayoutInMultipleModeBasedOnActivities(const QString &layoutName);

    bool memoryInitialized() const;

    QString layoutPath(QString layoutName);

private:
    bool m_multipleModeInitialized{false};
    bool m_isLoaded{false};
    bool m_isSingleLayoutInDeprecatedRenaming{false};

    QTimer m_updateBorderlessMaximized;

    Data::LayoutsTable m_layouts;
    QList<CentralLayout *> m_centralLayouts;
    AssignedLayoutsHash m_assignedLayouts;

    Layouts::Manager *m_manager{nullptr};
    KActivities::Controller *m_activitiesController{nullptr};

    //! one activity-manager query per sync, reused by the discovery passes.
    //! Only invalidated at the top of syncMultipleLayoutsToActivities(), so it is
    //! fresh only within a sync; today's other readers all run during a sync or
    //! ride centralLayoutsChanged (which a sync emits). A new reader off that path
    //! must invalidate first or read ActivitiesInfo::states() directly.
    //! A failed query leaves the last good records in place with known() false;
    //! the sync is the reader that must check it before unloading or creating anything.
    ActivitiesInfo::StatesCache m_activityStates{&ActivitiesInfo::list};

    //! Layouts preloaded from the linked file whose sync was skipped for want of an
    //! activity-manager answer. Kept so the sync that finally runs does not import
    //! their containments a second time.
    QStringList m_deferredPreloadedLayouts;

    //! A sync was skipped because the running activities were unknown and is
    //! re-run when the activity manager reports it is Running again.
    bool m_syncDeferred{false};
};

}
}


#endif
