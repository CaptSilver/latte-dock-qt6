/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "storage.h"

// local
#include <coretypes.h>
#include "importer.h"
#include "storageidremapper.h"
#include "storagevalidator.h"
#include "manager.h"
#include "../plasmascreenid.h"
#include "../lattecorona.h"
#include "../screenpool.h"
#include "../data/errordata.h"
#include "../data/viewdata.h"
#include "../layout/abstractlayout.h"
#include "../view/view.h"

#include <algorithm>

// Qt
#include <QDebug>
#include <QHash>
#include <QPointer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLatin1String>

// KDE
#include <KConfigGroup>
#include <KPluginMetaData>
#include <KSharedConfig>
#include <KPackage/Package>
#include <KPackage/PackageLoader>

// Plasma
#include <Plasma/Plasma>
#include <Plasma/Applet>
#include <Plasma/Containment>

namespace Latte {
namespace Layouts {

const int Storage::IDBASE = 0;

//! "no id" is -1 here, in ScreenPool::NOSCREENID, in the NOSCREEN of plasmascreenid.h and in
//! StorageValidator::IDNULL. Callers compare one against another, so they must stay the same value.
static_assert(Storage::IDNULL == NOSCREEN, "IDNULL and NOSCREEN must agree");
static_assert(ScreenPool::NOSCREENID == NOSCREEN, "ScreenPool::NOSCREENID and NOSCREEN must agree");
static_assert(StorageValidator::IDNULL == Storage::IDNULL, "StorageValidator::IDNULL and Storage::IDNULL must agree");

Storage::Storage()
{
    qDebug() << " >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>> LAYOUTS::STORAGE, TEMP DIR ::: " << m_storageTmpDir.path();

    //! Known Errors / Warnings
    s_knownErrors << Data::Generic(QLatin1String(Data::Error::APPLETSWITHSAMEID), i18n("Different Applets With Same Id"));
    s_knownErrors << Data::Generic(QLatin1String(Data::Error::ORPHANEDPARENTAPPLETOFSUBCONTAINMENT), i18n("Orphaned Parent Applet Of Subcontainment"));
    s_knownErrors<< Data::Generic(QLatin1String(Data::Warning::APPLETANDCONTAINMENTWITHSAMEID), i18n("Different Applet And Containment With Same Id"));
    s_knownErrors << Data::Generic(QLatin1String(Data::Warning::ORPHANEDSUBCONTAINMENT), i18n("Orphaned Subcontainment"));


    //! Known SubContainment Families
    //! Systray Family
    m_subIdentities << SubContaimentIdentityData{QStringLiteral("Configuration"), QStringLiteral("SystrayContainmentId")};
    //! Group applet Family
    m_subIdentities << SubContaimentIdentityData{QStringLiteral("Configuration"), QStringLiteral("ContainmentId")};
}

Storage::~Storage()
{
}

Storage *Storage::self()
{
    static Storage store;
    return &store;
}

bool Storage::isWritable(const Layout::GenericLayout *layout) const
{
    QFileInfo layoutFileInfo(layout->file());

    if (layoutFileInfo.exists() && !layoutFileInfo.isWritable()) {
        return false;
    } else {
        return true;
    }
}

bool Storage::isLatteContainment(const Plasma::Containment *containment) const
{
    if (!containment) {
        return false;
    }

    if (containment->pluginMetaData().pluginId() == QLatin1String("org.kde.latte.containment")) {
        return true;
    }

    return false;
}

bool Storage::isLatteContainment(const KConfigGroup &group) const
{
    QString pluginId = group.readEntry(QStringLiteral("plugin"), QString());
    return pluginId == QLatin1String("org.kde.latte.containment");
}

bool Storage::isSubContainment(const Plasma::Corona *corona, const Plasma::Applet *applet) const
{
    if (!corona || !applet) {
        return false;
    }

    for (const auto containment : corona->containments()) {
        Plasma::Applet *parentApplet = qobject_cast<Plasma::Applet *>(containment->parent());
        if (parentApplet && parentApplet == applet) {
            return true;
        }
    }

    return false;
}

bool Storage::isSubContainment(const KConfigGroup &appletGroup) const
{
    return isValid(subContainmentId(appletGroup));
}

bool Storage::isValid(const int &id)
{
    return id >= IDBASE;
}

int Storage::subContainmentId(const KConfigGroup &appletGroup) const
{
    //! cycle through subcontainments identities
    for (auto subidentity : m_subIdentities) {
        KConfigGroup appletConfigGroup = appletGroup;

        if (!subidentity.cfgGroup.isEmpty()) {
            //! if identity provides specific configuration group
            if (appletConfigGroup.hasGroup(subidentity.cfgGroup)) {
                appletConfigGroup = appletGroup.group(subidentity.cfgGroup);
            }
        }

        if (!subidentity.cfgProperty.isEmpty()) {
            //! if identity provides specific property for configuration group
            if (appletConfigGroup.hasKey(subidentity.cfgProperty)) {
                return appletConfigGroup.readEntry(subidentity.cfgProperty, IDNULL);
            }
        }
    }

    return IDNULL;
}

int Storage::subIdentityIndex(const KConfigGroup &appletGroup) const
{
    if (!isSubContainment(appletGroup)) {
        return IDNULL;
    }

    //! cycle through subcontainments identities
    for (int i=0; i<m_subIdentities.count(); ++i) {
        KConfigGroup appletConfigGroup = appletGroup;

        if (!m_subIdentities[i].cfgGroup.isEmpty()) {
            //! if identity provides specific configuration group
            if (appletConfigGroup.hasGroup(m_subIdentities[i].cfgGroup)) {
                appletConfigGroup = appletGroup.group(m_subIdentities[i].cfgGroup);
            }
        }

        if (!m_subIdentities[i].cfgProperty.isEmpty()) {
            //! if identity provides specific property for configuration group
            if (appletConfigGroup.hasKey(m_subIdentities[i].cfgProperty)) {
                int subId = appletConfigGroup.readEntry(m_subIdentities[i].cfgProperty, IDNULL);
                return isValid(subId) ? i : IDNULL;
            }
        }
    }

    return IDNULL;
}

Plasma::Containment *Storage::subContainmentOf(const Plasma::Corona *corona, const Plasma::Applet *applet)
{
    if (!corona || !applet) {
        return nullptr;
    }

    if (isSubContainment(corona, applet)) {
        for (const auto containment : corona->containments()) {
            Plasma::Applet *parentApplet = qobject_cast<Plasma::Applet *>(containment->parent());
            if (parentApplet && parentApplet == applet) {
                return containment;
            }
        }
    }

    return nullptr;
}

void Storage::lock(const Layout::GenericLayout *layout)
{
    QFileInfo layoutFileInfo(layout->file());

    if (layoutFileInfo.exists() && layoutFileInfo.isWritable()) {
        QFile(layout->file()).setPermissions(QFileDevice::ReadUser | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }
}

void Storage::unlock(const Layout::GenericLayout *layout)
{
    QFileInfo layoutFileInfo(layout->file());

    if (layoutFileInfo.exists() && !layoutFileInfo.isWritable()) {
        QFile(layout->file()).setPermissions(QFileDevice::ReadUser | QFileDevice::WriteUser | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }
}


bool Storage::importToCorona(const Layout::GenericLayout *layout)
{
    if (!layout->corona()) {
        return false;
    }

    //! Setting mutable for create a containment
    layout->corona()->setImmutability(Plasma::Types::Mutable);

    removeAllClonedViews(layout->file());

    QString temp1FilePath = m_storageTmpDir.path() + QStringLiteral("/") + layout->name() + QStringLiteral(".multiple.views");
    //! we need to copy first the layout file because the kde cache
    //! may not have yet been updated (KSharedConfigPtr)
    //! this way we make sure at the latest changes stored in the layout file
    //! will be also available when changing to Multiple Layouts
    QString tempLayoutFilePath = m_storageTmpDir.path() + QStringLiteral("/") + layout->name() + QStringLiteral(".multiple.tmplayout");

    //! WE NEED A WAY TO COPY A CONTAINMENT!!!!
    QFile tempLayoutFile(tempLayoutFilePath);
    QFile copyFile(temp1FilePath);
    QFile layoutOriginalFile(layout->file());

    if (tempLayoutFile.exists()) {
        tempLayoutFile.remove();
    }

    if (copyFile.exists()) {
        copyFile.remove();
    }

    layoutOriginalFile.copy(tempLayoutFilePath);

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(tempLayoutFilePath);
    KSharedConfigPtr newFile = KSharedConfig::openConfig(temp1FilePath);
    KConfigGroup copyGroup = KConfigGroup(newFile, QStringLiteral("Containments"));
    KConfigGroup current_containments = KConfigGroup(filePtr, QStringLiteral("Containments"));

    current_containments.copyTo(&copyGroup);

    newFile->reparseConfiguration();

    //! Finally import the configuration; the ids are made unique on the way in
    return importLayoutFile(layout, temp1FilePath).has_value();
}


bool Storage::appletGroupIsValid(const KConfigGroup &appletGroup)
{
    return !( appletGroup.keyList().count() == 0
              && appletGroup.groupList().count() == 1
              && appletGroup.groupList().at(0) == QLatin1String("Configuration")
              && appletGroup.group(QStringLiteral("Configuration")).keyList().count() == 1
              && appletGroup.group(QStringLiteral("Configuration")).hasKey(QStringLiteral("PreloadWeight")) );
}

QStringList Storage::containmentsIds(const QString &filepath)
{
    QStringList ids;

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(filepath);
    KConfigGroup containments = KConfigGroup(filePtr, QStringLiteral("Containments"));

    for(const auto &cId : containments.groupList()) {
        ids << cId;
    }

    return ids;
}

QStringList Storage::appletsIds(const QString &filepath)
{
    QStringList ids;

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(filepath);
    KConfigGroup containments = KConfigGroup(filePtr, QStringLiteral("Containments"));

    for(const auto &cId : containments.groupList()) {
        for(const auto &aId : containments.group(cId).group(QStringLiteral("Applets")).groupList()) {
            ids << aId;
        }
    }

    return ids;
}

QString Storage::newUniqueIdsFile(QString originFile, const Layout::GenericLayout *destinationLayout, const QHash<QString, QString> &presetContainmentIds)
{
    if (!destinationLayout) {
        return QString();
    }

    QString currentdestinationname = destinationLayout->name();
    QString currentdestinationfile;

    if (!destinationLayout->hasCorona()) {
        currentdestinationfile = destinationLayout->file();
    }

    QString tempFile = m_storageTmpDir.path() + QStringLiteral("/") + currentdestinationname + QStringLiteral(".views.newids");

    QFile copyFile(tempFile);

    if (copyFile.exists()) {
        copyFile.remove();
    }

    //! BEGIN updating the ids in the temp file
    QStringList allIds;

    if (destinationLayout->hasCorona()) {
        allIds << destinationLayout->corona()->containmentsIds();
        allIds << destinationLayout->corona()->appletsIds();
    } else {
        allIds << containmentsIds(currentdestinationfile);
        allIds << appletsIds(currentdestinationfile);
    }

    QStringList toInvestigateContainmentIds;
    QStringList toInvestigateAppletIds;
    QStringList toInvestigateSubContIds;

    //! first is the subcontainment id
    QHash<QString, QString> subParentContainmentIds;
    QHash<QString, QString> subAppletIds;

    //qDebug() << "Ids:" << allIds;

    //qDebug() << "to copy containments: " << toCopyContainmentIds;
    //qDebug() << "to copy applets: " << toCopyAppletIds;

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(originFile);
    KConfigGroup investigate_conts = KConfigGroup(filePtr, QStringLiteral("Containments"));

    //! Record the containment and applet ids
    for (const auto &cId : investigate_conts.groupList()) {
        toInvestigateContainmentIds << cId;
        auto appletsEntries = investigate_conts.group(cId).group(QStringLiteral("Applets"));
        toInvestigateAppletIds << appletsEntries.groupList();

        //! investigate for subcontainments
        for (const auto &appletId : appletsEntries.groupList()) {
            int subId = subContainmentId(appletsEntries.group(appletId));

            //! It is a subcontainment !!!
            if (isValid(subId)) {
                QString tSubIdStr = QString::number(subId);
                toInvestigateSubContIds << tSubIdStr;
                subParentContainmentIds[tSubIdStr] = cId;
                subAppletIds[tSubIdStr] = appletId;
                qDebug() << "subcontainment was found in the containment...";
            }
        }
    }

    //! Reassign containment and applet ids to unique ones
    IdRemapInput remapInput;
    remapInput.usedIds = allIds;
    remapInput.containmentIds = toInvestigateContainmentIds;
    remapInput.appletIds = toInvestigateAppletIds;
    remapInput.presetContainmentIds = presetContainmentIds;
    IdRemap r = StorageIdRemapper::remap(remapInput);

    //! nothing has been written yet, so bailing here leaves originFile and the temp file as they were
    if (r.exhausted) {
        qWarning() << "no free id left to import" << originFile << "into layout" << currentdestinationname;
        return QString();
    }

    //! update applet ids in their containment order and in MultipleLayouts update also the layoutId
    for (const auto &cId : investigate_conts.groupList()) {
        //! Update the options that contain applet ids
        for (const auto &settingStr : ConfigKeys::appletIdListKeys()) {
            QString order1 = investigate_conts.group(cId).group(QStringLiteral("General")).readEntry(settingStr, QString());

            if (!order1.isEmpty()) {
                QStringList order1Ids = order1.split(QLatin1Char(';'));
                QStringList fixedOrder1Ids;

                for (int i = 0; i < order1Ids.count(); ++i) {
                    // Use value() not operator[] so unknown tokens produce "" (not a
                    // side-effecting insert) — matches the original operator[] behaviour
                    // since QHash::operator[] on a missing key also returns a
                    // default-constructed (empty) QString.
                    fixedOrder1Ids.append(r.assigned.value(order1Ids[i], QString()));
                }

                QString fixedOrder1 = fixedOrder1Ids.join(QLatin1Char(';'));
                investigate_conts.group(cId).group(QStringLiteral("General")).writeEntry(settingStr, fixedOrder1);
            }
        }

        if (destinationLayout->hasCorona() && destinationLayout->corona()->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts) {
            //! will be added in main corona multiple layouts file
            investigate_conts.group(cId).writeEntry(QStringLiteral("layoutId"), destinationLayout->name());
        } else {
            //! will be added in inactive layout
            investigate_conts.group(cId).writeEntry(QStringLiteral("layoutId"), QString());
        }
    }

    //! must update also the sub id in its applet
    for (const auto &subId : toInvestigateSubContIds) {
        KConfigGroup subParentContainment = investigate_conts.group(subParentContainmentIds[subId]);
        KConfigGroup subAppletConfig = subParentContainment.group(QStringLiteral("Applets")).group(subAppletIds[subId]);

        int entityIndex = subIdentityIndex(subAppletConfig);

        if (entityIndex >= 0) {
            if (!m_subIdentities[entityIndex].cfgGroup.isEmpty()) {
                subAppletConfig = subAppletConfig.group(m_subIdentities[entityIndex].cfgGroup);
            }

            if (!m_subIdentities[entityIndex].cfgProperty.isEmpty()) {
                subAppletConfig.writeEntry(m_subIdentities[entityIndex].cfgProperty, r.assigned[subId]);
                subParentContainment.sync();
            }
        }
    }

    investigate_conts.sync();

    //! Copy To Temp 2 File And Update Correctly The Ids
    KSharedConfigPtr file2Ptr = KSharedConfig::openConfig(tempFile);
    KConfigGroup fixedNewContainmets = KConfigGroup(file2Ptr, QStringLiteral("Containments"));

    for (const auto &contId : investigate_conts.groupList()) {
        QString pluginId = investigate_conts.group(contId).readEntry(QStringLiteral("plugin"), QString());

        if (pluginId != QLatin1String("org.kde.desktopcontainment")) { //!don't add ghost containments
            KConfigGroup newContainmentGroup = fixedNewContainmets.group(r.assigned[contId]);
            investigate_conts.group(contId).copyTo(&newContainmentGroup);

            newContainmentGroup.group(QStringLiteral("Applets")).deleteGroup();

            for (const auto &appId : investigate_conts.group(contId).group(QStringLiteral("Applets")).groupList()) {
                KConfigGroup appletGroup = investigate_conts.group(contId).group(QStringLiteral("Applets")).group(appId);
                KConfigGroup newAppletGroup = fixedNewContainmets.group(r.assigned[contId]).group(QStringLiteral("Applets")).group(r.assigned[appId]);
                appletGroup.copyTo(&newAppletGroup);
            }
        }
    }

    file2Ptr->reparseConfiguration();

    return tempFile;
}

void Storage::syncToLayoutFile(const Layout::GenericLayout *layout, bool removeLayoutId)
{
    if (!layout->corona() || !isWritable(layout)) {
        return;
    }

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(layout->file());

    KConfigGroup oldContainments = KConfigGroup(filePtr, QStringLiteral("Containments"));
    oldContainments.deleteGroup();

    qDebug() << " LAYOUT :: " << layout->name() << " is syncing its original file.";

    for (const auto containment : layout->containments()) {
        if (removeLayoutId) {
            containment->config().writeEntry(QStringLiteral("layoutId"), QString());
        }

        KConfigGroup newGroup = oldContainments.group(QString::number(containment->id()));
        containment->config().copyTo(&newGroup);

        if (!removeLayoutId) {
            newGroup.writeEntry(QStringLiteral("layoutId"), QString());
        }

        newGroup.sync();
    }

    filePtr->reparseConfiguration();
    removeAllClonedViews(layout->file());
}

void Storage::moveToLayoutFile(const QString &layoutName)
{
    if (layoutName.isEmpty()) {
        return;
    }

    QString linkedFilePath = Importer::layoutUserFilePath(QLatin1String(Layout::MULTIPLELAYOUTSHIDDENNAME));
    QString layoutFilePath = Importer::layoutUserFilePath(layoutName);

    if (linkedFilePath.isEmpty() || layoutFilePath.isEmpty() || !QFileInfo(linkedFilePath).exists() || !QFileInfo(layoutFilePath).exists()) {
        return;
    }

    KSharedConfigPtr layoutFilePtr = KSharedConfig::openConfig(layoutFilePath);
    KConfigGroup singleContainments = KConfigGroup(layoutFilePtr, QStringLiteral("Containments"));
    singleContainments.deleteGroup();

    KSharedConfigPtr multiFilePtr = KSharedConfig::openConfig(linkedFilePath);
    KConfigGroup multiContainments = KConfigGroup(multiFilePtr, QStringLiteral("Containments"));

    for(const auto &cId : multiContainments.groupList()) {
        QString cname = multiContainments.group(cId).readEntry(QStringLiteral("layoutId"), QString());

        if (!cname.isEmpty() && cname == layoutName) {
            multiContainments.group(cId).writeEntry(QStringLiteral("layoutId"), QString());
            KConfigGroup singleGroup = singleContainments.group(cId);
            multiContainments.group(cId).copyTo(&singleGroup);
            singleGroup.writeEntry(QStringLiteral("layoutId"), QString());
            singleGroup.sync();

            multiContainments.group(cId).deleteGroup();
        }
    }

    layoutFilePtr->reparseConfiguration();
    removeAllClonedViews(layoutFilePath);
}

std::optional<QList<Plasma::Containment *>> Storage::importLayoutFile(const Layout::GenericLayout *layout, QString file)
{
    Latte::Corona *corona = layout->corona();

    if (!corona) {
        return QList<Plasma::Containment *>();
    }

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(file);
    KConfigGroup fileContainments(filePtr, QStringLiteral("Containments"));

    //! libplasma has no call that creates a containment with a chosen id, so the corona
    //! creates them first and picks the ids; the file is rewritten to match afterwards.
    //! Created in numeric id order so the new ids follow the order of the file.
    QStringList groups = fileContainments.groupList();
    std::sort(groups.begin(), groups.end(), [](const QString &a, const QString &b) {
        const uint aid = a.toUInt();
        const uint bid = b.toUInt();
        return aid != bid ? aid < bid : a < b;
    });

    //! guarded: an applet can delete a containment of the file while another one starts (the
    //! systray folds its old standalone containment into itself and removes it)
    QList<QPointer<Plasma::Containment>> created;
    QHash<QString, QString> newContainmentIds;

    for (const QString &group : groups) {
        const KConfigGroup containmentGroup = fileContainments.group(group);
        const QString plugin = containmentGroup.readEntry(QStringLiteral("plugin"), QString());

        //! same groups newUniqueIdsFile leaves out, plus the ones libplasma never restores
        if (containmentGroup.entryMap().isEmpty()
                || containmentGroup.readEntry(QStringLiteral("transient"), false)
                || plugin == QLatin1String("org.kde.desktopcontainment")) {
            continue;
        }

        Plasma::Containment *containment = corona->createContainmentDelayed(plugin);

        if (!containment) {
            qWarning() << "Importing layout file: the corona created no containment for" << group << "from" << file
                       << "(it only creates them while it is mutable)";
            continue;
        }

        created << QPointer<Plasma::Containment>(containment);
        newContainmentIds[group] = QString::number(containment->id());
    }

    //! every other id in the file (applets, the containment an applet points at) is made
    //! unique against the corona, which by now includes the new containments
    const QString preparedFile = newUniqueIdsFile(file, layout, newContainmentIds);

    if (preparedFile.isEmpty()) {
        //! the containments were created before their ids were known to be enough, take them out again
        for (const QPointer<Plasma::Containment> &containment : created) {
            if (containment) {
                delete containment.data();
            }
        }

        return std::nullopt;
    }

    KConfigGroup preparedContainments(KSharedConfig::openConfig(preparedFile), QStringLiteral("Containments"));
    KConfigGroup coronaContainments(corona->config(), QStringLiteral("Containments"));

    //! all configurations are in place before any containment starts, so an applet that
    //! refers to another containment of the file finds it
    for (const QPointer<Plasma::Containment> &containment : created) {
        const QString id = QString::number(containment->id());
        KConfigGroup target = coronaContainments.group(id);
        target.deleteGroup();
        preparedContainments.group(id).copyTo(&target);
    }

    //! the same steps libplasma runs for a containment it restores itself
    for (const QPointer<Plasma::Containment> &containment : created) {
        if (!containment) {
            continue;
        }

        containment->init();
        KConfigGroup containmentConfig = containment->config();
        containment->restore(containmentConfig);

        containment->updateConstraints(Plasma::Applet::StartupCompletedConstraint);
        containment->save(containmentConfig);
        corona->requestConfigSync();
        containment->flushPendingConstraintsEvents();
        Q_EMIT corona->containmentAdded(containment);
    }

    QList<Plasma::Containment *> importedViews;

    for (const QPointer<Plasma::Containment> &containment : std::as_const(created)) {
        if (containment && isLatteContainment(containment)) {
            importedViews << containment;
        }
    }

    return importedViews;
}

void Storage::importContainments(const QString &originFile, const QString &destinationFile)
{
    if (originFile.isEmpty() || destinationFile.isEmpty()) {
        return;
    }

    KSharedConfigPtr originPtr = KSharedConfig::openConfig(originFile);
    KSharedConfigPtr destinationPtr = KSharedConfig::openConfig(destinationFile);

    KConfigGroup originContainments = KConfigGroup(originPtr, QStringLiteral("Containments"));
    KConfigGroup destinationContainments = KConfigGroup(destinationPtr, QStringLiteral("Containments"));

    for (const auto originContId : originContainments.groupList()) {
        KConfigGroup destinationContainment(&destinationContainments, originContId);
        originContainments.group(originContId).copyTo(&destinationContainment);
    }

    destinationContainments.sync();
}

Data::View Storage::newView(const Layout::GenericLayout *destinationLayout, const Data::View &nextViewData)
{
    if (!destinationLayout || nextViewData.originFile().isEmpty()) {
        return Data::View();
    }

    qDebug() << "new view for layout";

    if (destinationLayout->hasCorona()) {
        //! Setting mutable for create a containment
        destinationLayout->corona()->setImmutability(Plasma::Types::Mutable);
    }

    QString templateFile = nextViewData.originFile();
    //! copy view template path in temp file
    QString templateTmpAbsolutePath = m_storageTmpDir.path() + QStringLiteral("/") + QFileInfo(templateFile).fileName() + QStringLiteral(".newids");

    if (QFile(templateTmpAbsolutePath).exists()) {
        QFile(templateTmpAbsolutePath).remove();
    }

    QFile(templateFile).copy(templateTmpAbsolutePath);

    //! An active layout creates the containments first and rewrites the ids of the file to
    //! match them, so only an inactive layout gets its ids made unique here.
    QString viewsFile = templateTmpAbsolutePath;

    if (!destinationLayout->hasCorona()) {
        //! update ids to unique ones
        viewsFile = newUniqueIdsFile(templateTmpAbsolutePath, destinationLayout);

        if (viewsFile.isEmpty()) {
            return Data::View();
        }
    }

    //! update view containment data in case next data are provided
    if (nextViewData.state() != Data::View::IsInvalid) {

        KSharedConfigPtr lFile = KSharedConfig::openConfig(viewsFile);
        KConfigGroup containments = KConfigGroup(lFile, QStringLiteral("Containments"));

        for (const auto cId : containments.groupList()) {
            if (Layouts::Storage::self()->isLatteContainment(containments.group(cId))) {
                //! first view we will find, we update its value
                updateView(containments.group(cId), nextViewData);
                break;
            }
        }

        lFile->reparseConfiguration();
    }

    Data::ViewsTable updatedNextViews = views(viewsFile);

    if (updatedNextViews.rowCount() <= 0) {
        return Data::View();
    }

    if (destinationLayout->hasCorona()) {
        //! import views for active layout
        const std::optional<QList<Plasma::Containment *>> imported = importLayoutFile(destinationLayout, viewsFile);

        //! the failure was reported where the ids ran out
        if (!imported) {
            return Data::View();
        }

        const QList<Plasma::Containment *> &importedViews = *imported;

        Plasma::Containment *newContainment = (importedViews.size() == 1 ? importedViews[0] : nullptr);

        //! A template whose containment plugin is missing ends up here too: libplasma keeps a
        //! placeholder containment for it, which isn't a Latte containment, and importLayoutFile
        //! leaves that placeholder in the corona like loadLayout does.
        if (!newContainment || !newContainment->pluginMetaData().isValid()) {
            qWarning() << "the template does not hold exactly one loadable Latte containment:" << templateFile;
            return Data::View();
        }

        //! the file's ids are not the ones the corona gave the new containment
        return view(destinationLayout, newContainment);
    }

    //! import views for inactive layout
    importContainments(viewsFile, destinationLayout->file());

    return updatedNextViews[0];
}

void Storage::clearExportedLayoutSettings(KConfigGroup &layoutSettingsGroup)
{
    layoutSettingsGroup.writeEntry(QStringLiteral("preferredForShortcutsTouched"), false);
    layoutSettingsGroup.writeEntry(QStringLiteral("lastUsedActivity"), QString());
    layoutSettingsGroup.writeEntry(QStringLiteral("activities"), QStringList());
    layoutSettingsGroup.sync();
}

bool Storage::exportTemplate(const QString &originFile, const QString &destinationFile,const Data::AppletsTable &approvedApplets)
{
    if (originFile.isEmpty() || !QFile(originFile).exists() || destinationFile.isEmpty()) {
        return false;
    }

    if (QFile(destinationFile).exists() && !QFile::remove(destinationFile)) {
        qWarning() << "template could not be exported, old file could not be removed:" << destinationFile;
        return false;
    }

    //! KConfig creates a missing destination (and its directory) on its own,
    //! so a failed copy has to stop here
    if (!QFile::copy(originFile, destinationFile)) {
        qWarning() << "template could not be exported, file could not be copied:" << originFile << "->" << destinationFile;
        return false;
    }

    KSharedConfigPtr destFilePtr = KSharedConfig::openConfig(destinationFile);
    destFilePtr->reparseConfiguration();

    KConfigGroup containments = KConfigGroup(destFilePtr, QStringLiteral("Containments"));

    QStringList rejectedSubContainments;

    //! clear applets that are not approved
    for (const auto &cId : containments.groupList()) {
        //! clear properties
        containments.group(cId).writeEntry(QStringLiteral("layoutId"), QString());
        if (isLatteContainment(containments.group(cId))) {
            containments.group(cId).writeEntry(QStringLiteral("isPreferredForShortcuts"), false);
        }

        //! clear applets
        auto applets = containments.group(cId).group(QStringLiteral("Applets"));
        for (const auto &aId: applets.groupList()) {
            QString pluginId = applets.group(aId).readEntry(QStringLiteral("plugin"), QString());

            if (!approvedApplets.containsId(pluginId)) {
                if (!isSubContainment(applets.group(aId))) {
                    //!remove all configuration for that applet
                    for (const auto &configId: applets.group(aId).groupList()) {
                        applets.group(aId).group(configId).deleteGroup();
                    }
                } else {
                    //! register which subcontaiments should return to default properties
                    rejectedSubContainments << QString::number(subContainmentId(applets.group(aId)));
                }
            }
        }
    }

    //! clear rejected SubContainments
    for (const auto &cId : containments.groupList()) {
        if (rejectedSubContainments.contains(cId)) {
            containments.group(cId).group(QStringLiteral("General")).deleteGroup();
        }
    };

    KConfigGroup layoutSettingsGrp(destFilePtr, QStringLiteral("LayoutSettings"));
    clearExportedLayoutSettings(layoutSettingsGrp);
    destFilePtr->reparseConfiguration();
    removeAllClonedViews(destinationFile);

    return true;
}

bool Storage::exportTemplate(const Layout::GenericLayout *layout, Plasma::Containment *containment, const QString &destinationFile, const Data::AppletsTable &approvedApplets)
{
    if (!layout || !containment || destinationFile.isEmpty()) {
        return false;
    }

    if (QFile(destinationFile).exists()) {
        QFile::remove(destinationFile);
    }

    KSharedConfigPtr destFilePtr = KSharedConfig::openConfig(destinationFile);
    destFilePtr->reparseConfiguration();

    KConfigGroup copied_conts = KConfigGroup(destFilePtr, QStringLiteral("Containments"));
    KConfigGroup copied_c1 = KConfigGroup(&copied_conts, QString::number(containment->id()));

    containment->config().copyTo(&copied_c1);

    //!investigate if there are subcontainments in the containment to copy also

    //! subId, subAppletId
    QHash<uint, QString> subInfo;
    auto applets = containment->config().group(QStringLiteral("Applets"));

    for (const auto &applet : applets.groupList()) {
        int tSubId = subContainmentId(applets.group(applet));

        //! It is a subcontainment !!!
        if (isValid(tSubId)) {
            subInfo[tSubId] = applet;
            qDebug() << "subcontainment with id "<< tSubId << " was found in the containment... ::: " << containment->id();
        }
    }

    if (subInfo.count() > 0) {
        for(const auto subId : subInfo.keys()) {
            Plasma::Containment *subcontainment{nullptr};

            for (const auto containment : layout->corona()->containments()) {
                if (containment->id() == subId) {
                    subcontainment = containment;
                    break;
                }
            }

            if (subcontainment) {
                KConfigGroup copied_sub = KConfigGroup(&copied_conts, QString::number(subcontainment->id()));
                subcontainment->config().copyTo(&copied_sub);
            }
        }
    }
    //! end of subcontainments specific code

    QStringList rejectedSubContainments;

    //! clear applets that are not approved
    for (const auto &cId : copied_conts.groupList()) {
        //! clear properties
        copied_conts.group(cId).writeEntry(QStringLiteral("layoutId"), QString());
        if (isLatteContainment(copied_conts.group(cId))) {
            copied_conts.group(cId).writeEntry(QStringLiteral("isPreferredForShortcuts"), false);
        }

        //! clear applets
        auto applets = copied_conts.group(cId).group(QStringLiteral("Applets"));
        for (const auto &aId: applets.groupList()) {
            QString pluginId = applets.group(aId).readEntry(QStringLiteral("plugin"), QString());

            if (!approvedApplets.containsId(pluginId)) {
                if (!isSubContainment(applets.group(aId))) {
                    //!remove all configuration for that applet
                    for (const auto &configId: applets.group(aId).groupList()) {
                        applets.group(aId).group(configId).deleteGroup();
                    }
                } else {
                    //! register which subcontaiments should return to default properties
                    rejectedSubContainments << QString::number(subContainmentId(applets.group(aId)));
                }
            }
        }
    }

    //! clear rejected SubContainments
    for (const auto &cId : copied_conts.groupList()) {
        if (rejectedSubContainments.contains(cId)) {
            copied_conts.group(cId).group(QStringLiteral("General")).deleteGroup();
        }
    };

    KConfigGroup layoutSettingsGrp(destFilePtr, QStringLiteral("LayoutSettings"));
    clearExportedLayoutSettings(layoutSettingsGrp);
    destFilePtr->reparseConfiguration();
    removeAllClonedViews(destinationFile);

    return true;
}

StorageValidator::LayoutModel Storage::modelFromFile(const QString &file)
{
    KSharedConfigPtr lfile = KSharedConfig::openConfig(file);
    KConfigGroup containments = KConfigGroup(lfile, QStringLiteral("Containments"));
    return StorageValidator::buildFromConfig(containments, [this](const KConfigGroup &g) {
        return subContainmentId(g);
    });
}

StorageValidator::LayoutModel Storage::modelFromLive(const Layout::GenericLayout *layout)
{
    StorageValidator::LayoutModel model;

    for (const auto containment : layout->containments()) {
        StorageValidator::ContainmentModel cm;
        cm.id = QString::number(containment->id());
        cm.pluginId = containment->pluginMetaData().pluginId();
        cm.isLatte = isLatteContainment(containment);

        for (const auto applet : containment->applets()) {
            StorageValidator::AppletModel am;
            am.id = QString::number(applet->id());
            am.pluginId = applet->pluginMetaData().pluginId();
            am.subContainmentId = subContainmentId(applet->config());
            cm.applets << am;
        }

        model.containments << cm;
    }

    return model;
}

bool Storage::hasDifferentAppletsWithSameId(const Layout::GenericLayout *layout, Data::Error &error)
{
    if (!layout || layout->file().isEmpty() || !QFile(layout->file()).exists()) {
        return false;
    }

    error.id = s_knownErrors[QLatin1String(Data::Error::APPLETSWITHSAMEID)].id;
    error.name = s_knownErrors[QLatin1String(Data::Error::APPLETSWITHSAMEID)].name;

    auto resolve = [this](const QString &pluginId) { return metadata(pluginId); };
    StorageValidator::LayoutModel model = layout->isActive() ? modelFromLive(layout)
                                                             : modelFromFile(layout->file());

    return StorageValidator::differentAppletsWithSameId(model, resolve, error);
}

bool Storage::hasAppletsAndContainmentsWithSameId(const Layout::GenericLayout *layout, Data::Warning &warning)
{
    if (!layout  || layout->file().isEmpty() || !QFile(layout->file()).exists()) {
        return false;
    }

    warning.id = s_knownErrors[QLatin1String(Data::Error::APPLETANDCONTAINMENTWITHSAMEID)].id;
    warning.name = s_knownErrors[QLatin1String(Data::Error::APPLETANDCONTAINMENTWITHSAMEID)].name;

    auto resolve = [this](const QString &pluginId) { return metadata(pluginId); };
    StorageValidator::LayoutModel model = layout->isActive() ? modelFromLive(layout)
                                                             : modelFromFile(layout->file());

    return StorageValidator::appletsAndContainmentsWithSameId(model, resolve, warning);
}

bool Storage::hasOrphanedParentAppletOfSubContainment(const Layout::GenericLayout *layout, Data::Error &error)
{
    if (!layout  || layout->file().isEmpty() || !QFile(layout->file()).exists()) {
        return false;
    }

    error.id = s_knownErrors[QLatin1String(Data::Error::ORPHANEDPARENTAPPLETOFSUBCONTAINMENT)].id;
    error.name = s_knownErrors[QLatin1String(Data::Error::ORPHANEDPARENTAPPLETOFSUBCONTAINMENT)].name;

    auto resolve = [this](const QString &pluginId) { return metadata(pluginId); };
    StorageValidator::LayoutModel model = layout->isActive() ? modelFromLive(layout)
                                                             : modelFromFile(layout->file());

    StorageValidator::orphanedParentApplets(model, resolve, error);

    Data::Warning warning1;
    if (!error.information.isEmpty() && hasOrphanedSubContainments(layout, warning1)) {
        error.information << warning1.information;
    }

    return !error.information.isEmpty();
}

bool Storage::hasOrphanedSubContainments(const Layout::GenericLayout *layout, Data::Warning &warning)
{
    if (!layout  || layout->file().isEmpty() || !QFile(layout->file()).exists()) {
        return false;
    }

    warning.id = s_knownErrors[QLatin1String(Data::Error::ORPHANEDSUBCONTAINMENT)].id;
    warning.name = s_knownErrors[QLatin1String(Data::Error::ORPHANEDSUBCONTAINMENT)].name;

    Data::ViewsTable views = Layouts::Storage::self()->views(layout);

    if (layout->isActive()) { // active layout — live parent-walk, unchanged
        for (const auto containment : layout->containments()) {
            QString cid = QString::number(containment->id());

            Plasma::Applet *parentApplet = qobject_cast<Plasma::Applet *>(containment->parent());
            Plasma::Containment *parentContainment = parentApplet ? qobject_cast<Plasma::Containment *>(parentApplet->parent()) : nullptr;

            if (isLatteContainment(containment) || (parentApplet && parentContainment && layout->contains(parentContainment))) {
                //! is latte containment or is subcontainment that belongs to latte containment
                continue;
            }

            Data::WarningInformation warninginfo;
            warninginfo.id = QString::number(warning.information.rowCount());
            warninginfo.containment = metadata(containment->pluginMetaData().pluginId());
            warninginfo.containment.storageId = cid;
            warning.information << warninginfo;
        }
    } else { // inactive layout — shared config-based detector
        auto resolve = [this](const QString &pluginId) { return metadata(pluginId); };
        StorageValidator::LayoutModel model = modelFromFile(layout->file());
        StorageValidator::orphanedSubcontainments(model, views, resolve, warning);
    }

    return !warning.information.isEmpty();
}

Data::ErrorsList Storage::errors(const Layout::GenericLayout *layout)
{
    Data::ErrorsList errs;

    if (!layout  || layout->file().isEmpty() || !QFile(layout->file()).exists()) {
        return errs;
    }

    Data::Error error1;

    if (hasDifferentAppletsWithSameId(layout, error1)) {
        errs << error1;
    }

    Data::Error error2;

    if (hasOrphanedParentAppletOfSubContainment(layout, error2)) {
        errs << error2;
    }

    return errs;
}

Data::WarningsList Storage::warnings(const Layout::GenericLayout *layout)
{
    Data::WarningsList warns;

    if (!layout  || layout->file().isEmpty() || !QFile(layout->file()).exists()) {
        return warns;
    }

    Data::Warning warning1;

    if (hasAppletsAndContainmentsWithSameId(layout, warning1)) {
        warns << warning1;
    }

    Data::Error error1;
    Data::Warning warning2;

    if (!hasOrphanedParentAppletOfSubContainment(layout, error1) /*this is needed because this error has higher priority*/
            && hasOrphanedSubContainments(layout, warning2)) {
        warns << warning2;
    }

    return warns;
}

//! AppletsData Information
Data::Applet Storage::metadata(const QString &pluginId)
{
    Data::Applet data;
    data.id = pluginId;

    KPackage::Package pkg = KPackage::PackageLoader::self()->loadPackage(QStringLiteral("Plasma/Applet"));
    pkg.setDefaultPackageRoot(QStringLiteral("plasma/plasmoids"));
    pkg.setPath(pluginId);

    if (pkg.isValid()) {
        data.name = pkg.metadata().name();
        data.description = pkg.metadata().description();

        QString iconName = pkg.metadata().iconName();
        if (!iconName.startsWith(QLatin1Char('/')) && iconName.contains(QLatin1Char('/'))) {
            data.icon = QFileInfo(pkg.metadata().fileName()).absolutePath() + QStringLiteral("/") + iconName;
        } else {
            data.icon = iconName;
        }
    }

    if (data.name.isEmpty()) {
        //! this is also a way to identify if a package is installed or not in current system
        data.name = data.id;
    }

    return data;
}

Data::AppletsTable Storage::plugins(const Layout::GenericLayout *layout, const int containmentid)
{
    Data::AppletsTable knownapplets;
    Data::AppletsTable unknownapplets;

    if (!layout) {
        return knownapplets;
    }

    //! empty means all containments are valid
    QList<int> validcontainmentids;

    if (isValid(containmentid)) {
        validcontainmentids << containmentid;

        //! searching for specific containment and subcontainments and ignore all other containments
        for(auto containment : layout->containments()) {
            if (((int)containment->id()) != containmentid) {
                //! ignore irrelevant containments
                continue;
            }

            for (auto applet : containment->applets()) {
                if (isSubContainment(layout->corona(), applet)) {
                    validcontainmentids << subContainmentId(applet->config());
                }
            }
        }
    }

    //! cycle through valid contaiments in order to retrieve their metadata
    for(auto containment : layout->containments()) {
        if (validcontainmentids.count()>0 && !validcontainmentids.contains(containment->id())) {
            //! searching only for valid containments
            continue;
        }

        for (auto applet : containment->applets()) {
            QString pluginId = applet->pluginMetaData().pluginId();
            if (!knownapplets.containsId(pluginId) && !unknownapplets.containsId(pluginId)) {
                Data::Applet appletdata = metadata(pluginId);

                if (appletdata.isInstalled()) {
                    knownapplets.insertBasedOnName(appletdata);
                } else if (appletdata.isValid()) {
                    unknownapplets.insertBasedOnName(appletdata);
                }
            }
        }
    }

    knownapplets << unknownapplets;

    return knownapplets;
}

Data::AppletsTable Storage::plugins(const QString &layoutfile, const int containmentid)
{
    Data::AppletsTable knownapplets;
    Data::AppletsTable unknownapplets;

    if (layoutfile.isEmpty()) {
        return knownapplets;
    }

    KSharedConfigPtr lFile = KSharedConfig::openConfig(layoutfile);
    KConfigGroup containmentGroups = KConfigGroup(lFile, QStringLiteral("Containments"));

    //! empty means all containments are valid
    QList<int> validcontainmentids;

    if (isValid(containmentid)) {
        validcontainmentids << containmentid;

        //! searching for specific containment and subcontainments and ignore all other containments
        for (const auto &cId : containmentGroups.groupList()) {
            if (cId.toInt() != containmentid) {
                //! ignore irrelevant containments
                continue;
            }

            auto appletGroups = containmentGroups.group(cId).group(QStringLiteral("Applets"));

            for (const auto &appletId : appletGroups.groupList()) {
                KConfigGroup appletCfg = appletGroups.group(appletId);
                if (isSubContainment(appletCfg)) {
                    validcontainmentids << subContainmentId(appletCfg);
                }
            }
        }
    }

    //! cycle through valid contaiments in order to retrieve their metadata
    for (const auto &cId : containmentGroups.groupList()) {
        if (validcontainmentids.count()>0 && !validcontainmentids.contains(cId.toInt())) {
            //! searching only for valid containments
            continue;
        }

        auto appletGroups = containmentGroups.group(cId).group(QStringLiteral("Applets"));

        for (const auto &appletId : appletGroups.groupList()) {
            KConfigGroup appletCfg = appletGroups.group(appletId);
            QString pluginId = appletCfg.readEntry(QStringLiteral("plugin"), QString());

            if (!knownapplets.containsId(pluginId) && !unknownapplets.containsId(pluginId)) {
                Data::Applet appletdata = metadata(pluginId);

                if (appletdata.isInstalled()) {
                    knownapplets.insertBasedOnName(appletdata);
                } else if (appletdata.isValid()) {
                    unknownapplets.insertBasedOnName(appletdata);
                }
            }
        }
    }

    knownapplets << unknownapplets;

    return knownapplets;
}

//! Views Data

void Storage::syncContainmentConfig(Plasma::Containment *containment)
{
    if (!containment) {
        return;
    }

    for(auto applet: containment->applets()) {
        KConfigGroup appletGeneralConfig = applet->config().group(QStringLiteral("General"));

        if (appletGeneralConfig.exists()) {
            appletGeneralConfig.sync();
        }

        applet->config().sync();
    }

    containment->config().sync();
}

bool Storage::containsView(const QString &filepath, const int &viewId)
{
    KSharedConfigPtr lFile = KSharedConfig::openConfig(filepath);
    KConfigGroup containmentGroups = KConfigGroup(lFile, QStringLiteral("Containments"));
    KConfigGroup viewGroup = containmentGroups.group(QString::number(viewId));
    return viewGroup.exists() && isLatteContainment(viewGroup);
}

bool Storage::isClonedView(const Plasma::Containment *containment) const
{
    if (!containment) {
        return false;
    }

    return isClonedView(containment->config());
}

bool Storage::isClonedView(const KConfigGroup &containmentGroup) const
{
    if (!isLatteContainment(containmentGroup)) {
        return false;
    }

    int isClonedFrom = containmentGroup.readEntry(QStringLiteral("isClonedFrom"), Data::View::ISCLONEDNULL);
    return (isClonedFrom != IDNULL);
}

void Storage::removeAllClonedViews(const QString &filepath)
{
    KSharedConfigPtr lFile = KSharedConfig::openConfig(filepath);
    KConfigGroup containmentGroups = KConfigGroup(lFile, QStringLiteral("Containments"));

    QList<Data::View> clones;

    for (const auto &contId : containmentGroups.groupList()) {
        if (isClonedView(containmentGroups.group(contId))) {
            clones << view(containmentGroups.group(contId));
        }
    }

    if (clones.size() <= 0) {
        return;
    }

    if (clones.count()>0) {
        qDebug() << "org.kde.layout :: Removing clones from file: " << filepath;
    }

    for (const auto &clonedata : clones) {
        qDebug() << "org.kde.layout :: Removing clone:" << clonedata.id << " and its subcontainments:" << clonedata.subcontainments;
        removeView(filepath, clonedata);
    }
}

Data::GenericTable<Data::Generic> Storage::subcontainments(const Layout::GenericLayout *layout, const Plasma::Containment *lattecontainment) const
{
    Data::GenericTable<Data::Generic> subs;

    if (!layout || !Layouts::Storage::self()->isLatteContainment(lattecontainment)) {
        return subs;
    }

    for (const auto containment : layout->containments()) {
        if (containment == lattecontainment) {
            continue;
        }

        Plasma::Applet *parentApplet = qobject_cast<Plasma::Applet *>(containment->parent());

        //! add subcontainments for that lattecontainment
        if (parentApplet && parentApplet->containment() && parentApplet->containment() == lattecontainment) {
            Data::Generic subdata;
            subdata.id = QString::number(containment->id());
            subs << subdata;
        }
    }

    return subs;
}

Data::GenericTable<Data::Generic> Storage::subcontainments(const KConfigGroup &containmentGroup)
{
    Data::GenericTable<Data::Generic> subs;

    if (!Layouts::Storage::self()->isLatteContainment(containmentGroup)) {
        return subs;
    }

    auto applets = containmentGroup.group(QStringLiteral("Applets"));

    for (const auto &applet : applets.groupList()) {
        if (isSubContainment(applets.group(applet))) {
            Data::Generic subdata;
            subdata.id = QString::number(subContainmentId(applets.group(applet)));
            subs << subdata;
        }
    }

    return subs;
}

Data::View Storage::view(const Layout::GenericLayout *layout, const Plasma::Containment *lattecontainment)
{
    Data::View vdata;

    if (!layout || !Layouts::Storage::self()->isLatteContainment(lattecontainment)) {
        return vdata;
    }

    vdata = view(lattecontainment->config());

    //! a view's moves are pushed to the containment, and a containment without a view still
    //! has the screen it was last given
    vdata.screen = currentScreenIdOf(lattecontainment);

    vdata.subcontainments = subcontainments(layout, lattecontainment);

    return vdata;
}

Data::View Storage::view(const KConfigGroup &containmentGroup)
{
    Data::View vdata;

    if (!Layouts::Storage::self()->isLatteContainment(containmentGroup)) {
        return vdata;
    }

    vdata.id = containmentGroup.name();
    vdata.name = containmentGroup.readEntry(QStringLiteral("name"), QString());
    vdata.isActive = false;
    vdata.screensGroup = static_cast<Latte::Types::ScreensGroup>(containmentGroup.readEntry(QStringLiteral("screensGroup"), (int)Latte::Types::SingleScreenGroup));
    vdata.onPrimary = containmentGroup.readEntry(QStringLiteral("onPrimary"), true);
    //! read wide: libplasma 6.8 stores 4294967295 for a containment that was never placed
    vdata.screen = storedScreenId(containmentGroup.readEntry(QStringLiteral("lastScreen"), static_cast<qlonglong>(IDNULL)));
    vdata.isClonedFrom = containmentGroup.readEntry(QStringLiteral("isClonedFrom"), Data::View::ISCLONEDNULL);
    vdata.screenEdgeMargin = containmentGroup.group(QStringLiteral("General")).readEntry(QStringLiteral("screenEdgeMargin"), (int)-1);

    int location = containmentGroup.readEntry(QStringLiteral("location"), (int)Plasma::Types::BottomEdge);
    vdata.edge = (Plasma::Types::Location)location;

    vdata.maxLength = containmentGroup.group(QStringLiteral("General")).readEntry(QStringLiteral("maxLength"), (float)100.0);

    int alignment = containmentGroup.group(QStringLiteral("General")).readEntry(QStringLiteral("alignment"), (int)Latte::Types::Center) ;
    vdata.alignment = (Latte::Types::Alignment)alignment;

    vdata.subcontainments = subcontainments(containmentGroup);
    vdata.setState(Data::View::IsCreated);

    return vdata;
}

void Storage::updateView(KConfigGroup viewGroup, const Data::View &viewData)
{
    if (!Layouts::Storage::self()->isLatteContainment(viewGroup)) {
        return;
    }

    viewGroup.writeEntry(QStringLiteral("name"), viewData.name);
    viewGroup.writeEntry(QStringLiteral("screensGroup"), (int)viewData.screensGroup);
    viewGroup.writeEntry(QStringLiteral("onPrimary"), viewData.onPrimary);
    viewGroup.writeEntry(QStringLiteral("isClonedFrom"), viewData.isClonedFrom);
    viewGroup.writeEntry(QStringLiteral("lastScreen"), viewData.screen);
    viewGroup.group(QStringLiteral("General")).writeEntry(QStringLiteral("screenEdgeMargin"), viewData.screenEdgeMargin);
    viewGroup.writeEntry(QStringLiteral("location"), (int)viewData.edge);
    viewGroup.group(QStringLiteral("General")).writeEntry(QStringLiteral("maxLength"), viewData.maxLength);
    viewGroup.group(QStringLiteral("General")).writeEntry(QStringLiteral("alignment"), (int)viewData.alignment);
    viewGroup.sync();
}

void Storage::updateView(const Layout::GenericLayout *layout, const Data::View &viewData)
{
    if (!layout) {
        return;
    }

    auto view = layout->viewForContainment(viewData.id.toUInt());

    if (view) {
        qDebug() << "Storage::updateView should not be called because view is active and present...";
        return;
    }

    if (layout->isActive()) {
        //! active view but is not present in active screens;
        auto containment = layout->containmentForId(viewData.id.toUInt());
        if (containment) {
            //! update containment
            containment->setLocation(viewData.edge);
            updateView(containment->config(), viewData);
        }
    } else {
        //! inactive view and in layout storage
        KSharedConfigPtr lFile = KSharedConfig::openConfig(layout->file());
        KConfigGroup containmentGroups = KConfigGroup(lFile, QStringLiteral("Containments"));
        KConfigGroup viewContainment = containmentGroups.group(viewData.id);

        if (viewContainment.exists() && Layouts::Storage::self()->isLatteContainment(viewContainment)) {
            updateView(viewContainment, viewData);
        }
    }
}

void Storage::removeView(const QString &filepath, const Data::View &viewData)
{
    if (!viewData.isValid()) {
        return;
    }

    removeContainment(filepath, viewData.id);

    for (int i=0; i<viewData.subcontainments.rowCount(); ++i) {
        removeContainment(filepath, viewData.subcontainments[i].id);
    }
}

void Storage::removeContainment(const QString &filepath, const QString &containmentId)
{
    if (containmentId.isEmpty()) {
        return;
    }

    KSharedConfigPtr lFile = KSharedConfig::openConfig(filepath);
    KConfigGroup containmentGroups = KConfigGroup(lFile, QStringLiteral("Containments"));

    if (!containmentGroups.group(containmentId).exists()) {
        return;
    }

    containmentGroups.group(containmentId).deleteGroup();
    lFile->reparseConfiguration();
}

QStringList Storage::storedLayoutsInMultipleFile()
{
    QStringList layouts;
    QString linkedFilePath = Importer::layoutUserFilePath(QLatin1String(Layout::MULTIPLELAYOUTSHIDDENNAME));

    if (linkedFilePath.isEmpty() || !QFileInfo(linkedFilePath).exists()) {
        return layouts;
    }

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(linkedFilePath);
    KConfigGroup linkedContainments = KConfigGroup(filePtr, QStringLiteral("Containments"));

    for(const auto &cId : linkedContainments.groupList()) {
        QString layoutName = linkedContainments.group(cId).readEntry(QStringLiteral("layoutId"), QString());

        if (!layoutName.isEmpty() && !layouts.contains(layoutName)) {
            layouts << layoutName;
        }
    }

    return layouts;
}


QString Storage::storedView(const Layout::GenericLayout *layout, const int &containmentId)
{
    //! make sure that layout and containmentId are valid
    if (!layout) {
        return QString();
    }

    if (layout->isActive()) {
        auto containment = layout->containmentForId((uint)containmentId);
        if (!containment || !isLatteContainment(containment)) {
            return QString();
        }
    } else {
        if (!containsView(layout->file(), containmentId)) {
            return QString();
        }
    }

    //! at this point we are sure that both layout and containmentId are acceptable
    QString nextTmpStoredViewAbsolutePath = m_storageTmpDir.path() + QStringLiteral("/") + QFileInfo(layout->name()).fileName() + QStringLiteral(".") + QString::number(containmentId) + QStringLiteral(".stored.tmp");

    QFile tempStoredViewFile(nextTmpStoredViewAbsolutePath);

    if (tempStoredViewFile.exists()) {
        tempStoredViewFile.remove();
    }

    KSharedConfigPtr destinationPtr = KSharedConfig::openConfig(nextTmpStoredViewAbsolutePath);
    KConfigGroup destinationContainments = KConfigGroup(destinationPtr, QStringLiteral("Containments"));

    if (layout->isActive()) {
        //! update and copy containments
        auto containment = layout->containmentForId((uint)containmentId);
        syncContainmentConfig(containment);

        KConfigGroup destinationViewContainment(&destinationContainments, QString::number(containment->id()));
        containment->config().copyTo(&destinationViewContainment);

        QList<Plasma::Containment *> subconts = layout->subContainmentsOf(containment->id());

        for(const auto subcont : subconts) {
            syncContainmentConfig(subcont);
            KConfigGroup destinationsubcontainment(&destinationContainments, QString::number(subcont->id()));
            subcont->config().copyTo(&destinationsubcontainment);
        }

        //! update with latest view data if active view is present
        auto view = layout->viewForContainment(containment);

        if (view) {
            Data::View currentviewdata = view->data();
            updateView(destinationViewContainment, currentviewdata);
        }
    } else {
        QString containmentid = QString::number(containmentId);
        KConfigGroup destinationViewContainment(&destinationContainments, containmentid);

        KSharedConfigPtr originPtr = KSharedConfig::openConfig(layout->file());
        KConfigGroup originContainments = KConfigGroup(originPtr, QStringLiteral("Containments"));

        originContainments.group(containmentid).copyTo(&destinationViewContainment);

        Data::GenericTable<Data::Generic> subconts = subcontainments(originContainments.group(containmentid));

        for(int i=0; i<subconts.rowCount(); ++i) {
            QString subid = subconts[i].id;
            KConfigGroup destinationsubcontainment(&destinationContainments, subid);
            originContainments.group(subid).copyTo(&destinationsubcontainment);
        }
    }

    destinationPtr->reparseConfiguration();
    return nextTmpStoredViewAbsolutePath;
}

int Storage::expectedViewScreenId(const Latte::Corona *corona, const KConfigGroup &containmentGroup) const
{
    return expectedViewScreenId(corona, self()->view(containmentGroup));
}

int Storage::expectedViewScreenId(const Layout::GenericLayout *layout, const Plasma::Containment *lattecontainment) const
{
    if (!layout || !layout->corona()) {
        return Latte::ScreenPool::NOSCREENID;
    }

    return expectedViewScreenId(layout->corona(), self()->view(layout, lattecontainment));
}

int Storage::expectedViewScreenId(const Latte::Corona *corona, const Data::View &view) const
{
    if (!corona || !view.isValid()) {
        return Latte::ScreenPool::NOSCREENID;
    }

    if (view.screensGroup == Latte::Types::SingleScreenGroup || view.isCloned()) {
        return view.onPrimary ? corona->screenPool()->primaryScreenId() : view.screen;
    } else if (view.screensGroup == Latte::Types::AllScreensGroup) {
        return corona->screenPool()->primaryScreenId();
    } else if (view.screensGroup == Latte::Types::AllSecondaryScreensGroup) {
        QList<int> secondaryscreens = corona->screenPool()->secondaryScreenIds();
        return secondaryscreens.contains(view.screen) || secondaryscreens.isEmpty() ? view.screen : secondaryscreens[0];
    }

    return Latte::ScreenPool::NOSCREENID;
}

Data::ViewsTable Storage::views(const Layout::GenericLayout *layout)
{
    Data::ViewsTable vtable;

    if (!layout) {
        return vtable;
    } else if (!layout->isActive()) {
        return views(layout->file());
    }

    for (const auto containment : layout->containments()) {
        if (!isLatteContainment(containment)) {
            continue;
        }

        Latte::View *vw = layout->viewForContainment(containment);

        if (vw) {
            vtable << vw->data();
        } else {
            vtable << view(layout, containment);
        }
    }

    return vtable;
}

Data::ViewsTable Storage::views(const QString &file)
{
    Data::ViewsTable vtable;

    KSharedConfigPtr lFile = KSharedConfig::openConfig(file);
    KConfigGroup containmentGroups = KConfigGroup(lFile, QStringLiteral("Containments"));

    for (const auto &cId : containmentGroups.groupList()) {
        if (Layouts::Storage::self()->isLatteContainment(containmentGroups.group(cId))) {
            vtable << view(containmentGroups.group(cId));
        }
    }

    return vtable;
}

}
}
