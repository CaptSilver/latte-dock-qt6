/*
    SPDX-FileCopyrightText: 2017 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2017 Michail Vourlakos <mvourlakos@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "importer.h"

// local
#include <coretypes.h>
#include "manager.h"
#include "../coronahelpers.h"
#include "../lattecorona.h"
#include "../screenpool.h"
#include "../layout/abstractlayout.h"
#include "../settings/universalsettings.h"
#include "../templates/templatesmanager.h"
#include "../tools/commontools.h"

// C++
#include <algorithm>

// Qt
#include <QFile>
#include <QLatin1String>
#include <QRegularExpression>

// KDE
#include <KTar>
#include <KArchiveEntry>
#include <KArchiveDirectory>
#include <KConfigGroup>
#include <KLocalizedString>


enum SessionType
{
    DefaultSession = 0,
    AlternativeSession
};

namespace Latte {
namespace Layouts {

Importer::Importer(QObject *parent)
    : QObject(parent)
{
    m_manager = qobject_cast<Layouts::Manager *>(parent);

    qDebug() << " IMPORTER, STORAGE TEMP DIR ::: " << m_storageTmpDir.path();
}

Importer::~Importer()
{
}

bool Importer::updateOldConfiguration()
{
    QFile oldAppletsFile(Latte::configPath() + QStringLiteral("/lattedock-appletsrc"));

    if (!oldAppletsFile.exists()) {
        return false;
    }

    //! import standard old configuration and create the relevant layouts
    importOldLayout(Latte::configPath() + QStringLiteral("/lattedock-appletsrc"), i18n("My Layout"));
    importOldLayout(Latte::configPath() + QStringLiteral("/lattedock-appletsrc"), i18n("Alternative"), true);

    QFile extFile(Latte::configPath() + QStringLiteral("/lattedockextrc"));

    //! import also the old user layouts into the new architecture
    if (extFile.exists()) {
        KSharedConfigPtr extFileConfig = KSharedConfig::openConfig(extFile.fileName());
        KConfigGroup externalSettings = KConfigGroup(extFileConfig, QStringLiteral("External"));
        QStringList userLayouts = externalSettings.readEntry("userLayouts", QStringList());

        for(const auto &userConfig : userLayouts) {
            qDebug() << "user layout : " << userConfig;
            importOldConfiguration(userConfig);
        }
    }

    m_manager->corona()->universalSettings()->setVersion(2);
    m_manager->corona()->universalSettings()->setSingleModeLayoutName(i18n("My Layout"));

    return true;
}

bool Importer::importOldLayout(QString oldAppletsPath, QString newName, bool alternative, QString exportDirectory)
{
    QString newLayoutPath = layoutCanBeImported(oldAppletsPath, newName, exportDirectory);
    qDebug() << "New Layout Should be created: " << newLayoutPath;

    KSharedConfigPtr oldFile = KSharedConfig::openConfig(oldAppletsPath);
    KSharedConfigPtr newFile = KSharedConfig::openConfig(newLayoutPath);

    KConfigGroup containments = KConfigGroup(oldFile, QStringLiteral("Containments"));
    KConfigGroup copiedContainments = KConfigGroup(newFile, QStringLiteral("Containments"));

    QList<int> systrays;

    bool atLeastOneContainmentWasFound{false};

    //! first copy the latte containments that correspond to the correct session
    //! and find also the systrays that should be copied also
    for(const auto &containmentId : containments.groupList()) {
        KConfigGroup containmentGroup = containments.group(containmentId);

        QString plugin = containmentGroup.readEntry("plugin", QString());
        SessionType session = (SessionType)containmentGroup.readEntry("session", (int)DefaultSession);

        bool shouldImport = false;

        if (plugin == QLatin1String("org.kde.latte.containment") && session == DefaultSession && !alternative) {
            qDebug() << containmentId << " - " << plugin << " - " << session;
            shouldImport = true;
        } else if (plugin == QLatin1String("org.kde.latte.containment") && session == AlternativeSession && alternative) {
            qDebug() << containmentId << " - " << plugin << " - " << session;
            shouldImport = true;
        }

        // this latte containment should be imported
        if (shouldImport) {
            auto applets = containments.group(containmentId).group(QStringLiteral("Applets"));

            for(const auto &applet : applets.groupList()) {
                KConfigGroup appletSettings = applets.group(applet).group(QStringLiteral("Configuration"));

                int systrayId = appletSettings.readEntry("SystrayContainmentId", "-1").toInt();

                if (systrayId != -1) {
                    systrays.append(systrayId);
                    qDebug() << "systray was found in the containment...";
                    break;
                }
            }

            KConfigGroup newContainment = copiedContainments.group(containmentId);
            containmentGroup.copyTo(&newContainment);
            atLeastOneContainmentWasFound = true;
        }
    }

    //! not even one latte containment was found for that layout so we must break
    //! the code here
    if (!atLeastOneContainmentWasFound) {
        return false;
    }

    //! copy also the systrays that were discovered
    for(const auto &containmentId : containments.groupList()) {
        int cId = containmentId.toInt();

        if (systrays.contains(cId)) {
            KConfigGroup containmentGroup = containments.group(containmentId);
            KConfigGroup newContainment = copiedContainments.group(containmentId);
            containmentGroup.copyTo(&newContainment);
        }
    }

    copiedContainments.sync();

    KConfigGroup oldGeneralSettings = KConfigGroup(oldFile, QStringLiteral("General"));

    QStringList layoutLaunchers;

    if (!alternative) {
        layoutLaunchers = oldGeneralSettings.readEntry("globalLaunchers_default", QStringList());
    } else {
        layoutLaunchers = oldGeneralSettings.readEntry("globalLaunchers_alternative", QStringList());
    }

    //! update also the layout settings correctly
    Layout::AbstractLayout newLayout(this, newLayoutPath, newName);
    newLayout.setVersion(2);
    newLayout.setLaunchers(layoutLaunchers);

    //newLayout.setShowInMenu(true);

    if (alternative) {
        newLayout.setColor(QStringLiteral("purple"));
    } else {
        newLayout.setColor(QStringLiteral("blue"));
    }

    return true;
}

QStringList Importer::standardPaths(bool localfirst)
{
    QStringList paths = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);

    if (!localfirst) {
        std::reverse(paths.begin(), paths.end());
    }

    return paths;
}

QStringList Importer::standardPathsFor(QString subPath, bool localfirst)
{
    QStringList paths = standardPaths(localfirst);

    QString separator = subPath.startsWith(QLatin1String("/")) ? QString() : QStringLiteral("/");

    for (int i=0; i<paths.count(); ++i) {
        paths[i] = paths[i] + separator + subPath;
    }

    return paths;
}

QString Importer::storageTmpDir() const
{
    return m_storageTmpDir.path();
}

QString Importer::layoutCanBeImported(QString oldAppletsPath, QString newName, QString exportDirectory)
{
    QFile oldAppletsrc(oldAppletsPath);

    //! old file doesn't exist
    if (!oldAppletsrc.exists()) {
        return QString();
    }

    KSharedConfigPtr lConfig = KSharedConfig::openConfig(oldAppletsPath);
    KConfigGroup m_layoutGroup = KConfigGroup(lConfig, QStringLiteral("LayoutSettings"));
    int layoutVersion = m_layoutGroup.readEntry("version", 1);

    //! old file layout appears to not be old as its version is >=2
    if (layoutVersion >= 2) {
        return QString();
    }

    QDir layoutDir(exportDirectory.isNull() ? layoutUserDir() : exportDirectory);

    if (!layoutDir.exists() && exportDirectory.isNull()) {
        QDir(Latte::configPath()).mkdir(QStringLiteral("latte"));
    }

    //! set up the new layout name
    if (newName.isEmpty()) {
        int extension = oldAppletsrc.fileName().lastIndexOf(QLatin1String(".latterc"));

        if (extension > 0) {
            //! remove the last 8 characters that contain the extension
            newName = oldAppletsrc.fileName().remove(extension, 8);
        } else {
            newName = oldAppletsrc.fileName();
        }
    }

    QString newLayoutPath = layoutDir.absolutePath() + QStringLiteral("/") + newName + CoronaHelpers::LAYOUTEXTENSION;
    QFile newLayoutFile(newLayoutPath);

    QStringList filter;
    filter.append(newName + QStringLiteral("*") + CoronaHelpers::LAYOUTEXTENSION);
    QStringList files = layoutDir.entryList(filter, QDir::Files | QDir::NoSymLinks);

    //! if the newLayout already exists provide a newName that doesn't
    if (files.count() >= 1) {
        int newCounter = files.count() + 1;

        newLayoutPath = layoutDir.absolutePath() + QStringLiteral("/") + newName + QStringLiteral("-") + QString::number(newCounter) + CoronaHelpers::LAYOUTEXTENSION;
    }

    return newLayoutPath;
}

bool Importer::importOldConfiguration(QString oldConfigPath, QString newName)
{
    QFile oldConfigFile(oldConfigPath);

    if (!oldConfigFile.exists()) {
        return false;
    }

    KTar archive(oldConfigPath, QStringLiteral("application/x-tar"));

    if (!archive.open(QIODevice::ReadOnly)) {
        return false;
    }

    auto rootDir = archive.directory();
    QTemporaryDir uniqueTempDir;
    QDir tempDir{uniqueTempDir.path()};

    qDebug() << "temp layout directory : " << tempDir.absolutePath();

    if (rootDir) {
        if (!tempDir.exists())
            tempDir.mkpath(tempDir.absolutePath());

        for(const auto &name : rootDir->entries()) {
            auto fileEntry = rootDir->file(name);

            if (fileEntry && (fileEntry->name() == QLatin1String("lattedockrc")
                              || fileEntry->name() == QLatin1String("lattedock-appletsrc"))) {
                if (!fileEntry->copyTo(tempDir.absolutePath())) {
                    qInfo() << i18nc("import/export config", "The extracted file could not be copied!!!");
                    archive.close();
                    return false;
                }
            } else {
                qInfo() << i18nc("import/export config", "The file has a wrong format!!!");
                archive.close();
                return false;
            }
        }
    } else {
        qInfo() << i18nc("import/export config", "The temp directory could not be created!!!");
        archive.close();
        return false;
    }

    //! only if the above has passed we must process the files
    QString appletsPath(tempDir.absolutePath() + QStringLiteral("/lattedock-appletsrc"));
    QString screensPath(tempDir.absolutePath() + QStringLiteral("/lattedockrc"));

    if (!QFile(appletsPath).exists() || !QFile(screensPath).exists()) {
        return false;
    }


    if (newName.isEmpty()) {
        int lastSlash = oldConfigPath.lastIndexOf(QLatin1String("/"));
        newName = oldConfigPath.mid(lastSlash + 1);

        const QString extension(QStringLiteral(".latterc"));
        if (newName.endsWith(extension)) {
            newName.chop(extension.size());
        }
    }

    if (!importOldLayout(appletsPath, newName)) {
        return false;
    }

    //! the old configuration contains also screen values, these must be updated also
    /*
    * do not use any deprecated screen ids
    * KSharedConfigPtr oldScreensConfig = KSharedConfig::openConfig(screensPath);
    KConfigGroup m_screensGroup = KConfigGroup(oldScreensConfig, "ScreenConnectors");

    //restore the known ids to connector mappings
    for(const QString &key : m_screensGroup.keyList()) {
        QString connector = m_screensGroup.readEntry(key, QString());
        int id = key.toInt();

        if (id >= 10 && !m_manager->corona()->screenPool()->hasScreenId(id)) {
            m_manager->corona()->screenPool()->insertScreenMapping(id, connector);
        }
    }*/

    return true;
}

bool Importer::exportFullConfiguration(QString file)
{
    if (QFile::exists(file) && !QFile::remove(file)) {
        return false;
    }

    KTar archive(file, QStringLiteral("application/x-tar"));

    if (!archive.open(QIODevice::WriteOnly)) {
        return false;
    }

    archive.addLocalFile(Latte::configPath() + QStringLiteral("/lattedockrc"), QStringLiteral("lattedockrc"));

    for(const auto &layoutName : availableLayouts()) {
        archive.addLocalFile(layoutUserFilePath(layoutName), QStringLiteral("latte/") + layoutName + CoronaHelpers::LAYOUTEXTENSION);
    }

    //! custom templates. The "latte/templates/" below names the entry INSIDE the archive,
    //! which importHelper() unpacks into a staging directory under configPath() -- an absolute
    //! host path there would bake /home/<user> into every backup.
    QDir templatesDir(layoutTemplatesUserDir());
    QStringList filters;
    filters.append(QStringLiteral("*") + CoronaHelpers::LAYOUTEXTENSION);
    QStringList templates = templatesDir.entryList(filters, QDir::Files | QDir::Hidden | QDir::NoSymLinks);

    for (int i=0; i<templates.count(); ++i) {
        QString templatePath = templatesDir.path() + QStringLiteral("/") + templates[i];
        archive.addLocalFile(templatePath, QStringLiteral("latte/templates/") + templates[i]);
    }

    filters.clear();
    filters.append(QStringLiteral("*") + CoronaHelpers::VIEWEXTENSION);
    templates = templatesDir.entryList(filters, QDir::Files | QDir::Hidden | QDir::NoSymLinks);

    for (int i=0; i<templates.count(); ++i) {
        QString templatePath = templatesDir.path() + QStringLiteral("/") + templates[i];
        archive.addLocalFile(templatePath, QStringLiteral("latte/templates/") + templates[i]);
    }

    archive.close();

    return true;
}

Importer::LatteFileVersion Importer::fileVersion(QString file)
{
    if (!QFile::exists(file))
        return UnknownFileType;

    if (file.endsWith(CoronaHelpers::LAYOUTEXTENSION)) {
        KSharedConfigPtr lConfig = KSharedConfig::openConfig(QFileInfo(file).absoluteFilePath());
        KConfigGroup layoutGroup = KConfigGroup(lConfig, QStringLiteral("LayoutSettings"));
        //! a missing version key is read as the current version, the same reading
        //! AbstractLayout::loadConfig() makes, but only for a file that looks like a layout;
        //! an explicit other version is refused
        int version = 2;

        if (layoutGroup.hasKey("version")) {
            version = layoutGroup.readEntry("version", 1);
        } else if (!lConfig->hasGroup(QStringLiteral("LayoutSettings")) && !lConfig->hasGroup(QStringLiteral("Containments"))) {
            return Importer::UnknownFileType;
        }

        if (version == 2)
            return Importer::LayoutVersion2;
        else
            return Importer::UnknownFileType;
    }

    if (!file.endsWith(QLatin1String(".latterc"))) {
        return Importer::UnknownFileType;
    }

    KTar archive(file, QStringLiteral("application/x-tar"));

    //! if the file isnt a tar archive
    if (!archive.open(QIODevice::ReadOnly)) {
        return Importer::UnknownFileType;
    }

    QTemporaryDir archiveTempDir;

    bool version1rc = false;
    bool version1applets = false;

    bool version2rc = false;
    bool version2LatteDir = false;
    bool version2layout = false;

    //! an invalid QTemporaryDir has an empty path(), and copyTo("") would unpack the
    //! archive into the working directory
    if (!archiveTempDir.isValid() || !archive.directory()->copyTo(archiveTempDir.path())) {
        qWarning() << "archive could not be unpacked:" << file;
        return Importer::UnknownFileType;
    }

    //rc file
    QString rcFile(archiveTempDir.path() + QStringLiteral("/lattedockrc"));

    if (QFile(rcFile).exists()) {
        KSharedConfigPtr lConfig = KSharedConfig::openConfig(rcFile);
        KConfigGroup universalGroup = KConfigGroup(lConfig, QStringLiteral("UniversalSettings"));
        int version = universalGroup.readEntry("version", 1);

        if (version == 1) {
            version1rc = true;
        } else if (version == 2) {
            version2rc = true;
        }
    }

    //applets file
    QString appletsFile(archiveTempDir.path() + QStringLiteral("/lattedock-appletsrc"));

    if (QFile(appletsFile).exists() && version1rc) {
        KSharedConfigPtr lConfig = KSharedConfig::openConfig(appletsFile);
        KConfigGroup generalGroup = KConfigGroup(lConfig, QStringLiteral("LayoutSettings"));
        int version = generalGroup.readEntry("version", 1);

        if (version == 1) {
            version1applets = true;
        } else if (version == 2) {
            version2layout = true;
        }
    }

    //latte directory
    QString latteDir(archiveTempDir.path() + QStringLiteral("/latte"));

    if (QDir(latteDir).exists()) {
        version2LatteDir = true;
    }

    if (version1applets) {
        return ConfigVersion1;
    } else if (version2rc && version2LatteDir) {
        return ConfigVersion2;
    }

    return Importer::UnknownFileType;
}

//! moves the unpacked configuration from the staging directory into the configuration
//! directory. Everything it replaces is moved aside into the staging directory first, so a
//! failure puts the old files back instead of leaving a mix of old and new.
static bool installStagedConfiguration(QTemporaryDir &stage)
{
    const QString configDir = Latte::configPath();
    const QString stagePath = stage.path();
    const QString previousPath = stagePath + QStringLiteral("/previous");

    QDir stageDir(stagePath);
    const QFileInfoList stagedFiles = stageDir.entryInfoList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);

    //! a directory (or anything else but a file) where an rc file belongs cannot be replaced
    for (const auto &staged : stagedFiles) {
        const QFileInfo target(configDir + QStringLiteral("/") + staged.fileName());

        if (target.exists() && !target.isFile()) {
            qWarning() << "configuration could not be imported, not a file:" << target.filePath();
            return false;
        }
    }

    if (!QDir().mkpath(previousPath)) {
        qWarning() << "configuration could not be imported, no room to keep the old files:" << previousPath;
        return false;
    }

    //! every move made so far, as {where it came from, where it went}, undone in reverse order
    QList<QPair<QString, QString>> moves;

    const auto move = [&](const QString &from, const QString &to) {
        if (!QDir().rename(from, to)) {
            return false;
        }

        moves << qMakePair(from, to);
        return true;
    };

    const auto rollBack = [&]() {
        bool restored = true;

        for (int i = moves.count() - 1; i >= 0; --i) {
            if (!QDir().rename(moves[i].second, moves[i].first)) {
                qWarning() << "configuration could not be restored:" << moves[i].second << "->" << moves[i].first;
                restored = false;
            }
        }

        if (!restored) {
            //! the moved-aside files are the only copy of the old configuration
            stage.setAutoRemove(false);
            qWarning() << "the previous configuration is kept in" << stagePath;
        }

        return false;
    };

    const QString layoutsDir = configDir + QStringLiteral("/latte");

    if (QFileInfo::exists(layoutsDir) && !move(layoutsDir, previousPath + QStringLiteral("/latte"))) {
        qWarning() << "configuration could not be imported, old layouts could not be moved away:" << layoutsDir;
        return rollBack();
    }

    if (QFileInfo::exists(stagePath + QStringLiteral("/latte")) && !move(stagePath + QStringLiteral("/latte"), layoutsDir)) {
        qWarning() << "configuration could not be imported, layouts could not be installed:" << layoutsDir;
        return rollBack();
    }

    for (const auto &staged : stagedFiles) {
        const QString target = configDir + QStringLiteral("/") + staged.fileName();

        if (QFileInfo::exists(target) && !move(target, previousPath + QStringLiteral("/") + staged.fileName())) {
            qWarning() << "configuration could not be imported, old file could not be moved away:" << target;
            return rollBack();
        }

        if (!move(staged.filePath(), target)) {
            qWarning() << "configuration could not be imported, file could not be installed:" << target;
            return rollBack();
        }
    }

    for (const auto &entry : stageDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (entry.fileName() != QLatin1String("latte") && entry.fileName() != QLatin1String("previous")) {
            qWarning() << "directory in the configuration archive is not imported:" << entry.fileName();
        }
    }

    return true;
}

bool Importer::importHelper(QString fileName)
{
    LatteFileVersion version = fileVersion(fileName);

    if ((version != ConfigVersion1) && (version != ConfigVersion2)) {
        return false;
    }

    KTar archive(fileName, QStringLiteral("application/x-tar"));

    if (!archive.open(QIODevice::ReadOnly)) {
        return false;
    }

    //! the staging directory lives in the configuration directory so that moving its
    //! content into place never crosses a filesystem
    if (!QDir().mkpath(Latte::configPath())) {
        qWarning() << "configuration could not be imported, no configuration directory:" << Latte::configPath();
        return false;
    }

    QTemporaryDir stage(Latte::configPath() + QStringLiteral("/latte-import-XXXXXX"));

    if (!stage.isValid()) {
        qWarning() << "configuration could not be imported, no staging directory:" << stage.errorString();
        return false;
    }

    //! nothing outside the staging directory has been touched yet
    if (!archive.directory()->copyTo(stage.path())) {
        qWarning() << "configuration could not be imported, archive could not be unpacked:" << fileName;
        return false;
    }

    return installStagedConfiguration(stage);
}

bool Importer::isAutostartEnabled()
{
    QFile autostartFile(Latte::configPath() + QStringLiteral("/autostart/org.kde.latte-dock.desktop"));
    return autostartFile.exists();
}

bool Importer::enableAutostart()
{
    //! deprecated old file
    QFile oldAutostartFile(Latte::configPath() + QStringLiteral("/autostart/latte-dock.desktop"));

    if (oldAutostartFile.exists()) {
        //! remove deprecated file
        if (!oldAutostartFile.remove()) {
            qWarning() << "deprecated autostart file could not be removed:" << oldAutostartFile.fileName();
        }
    }

    QFile autostartFile(Latte::configPath() + QStringLiteral("/autostart/org.kde.latte-dock.desktop"));
    //! the packaged launcher wins over a user-local override of it, so system dirs go first
    QFile metaFile(Latte::standardPathIn(standardPaths(false), QStringLiteral("applications/org.kde.latte-dock.desktop")));

    if (autostartFile.exists()) {
        //! if autostart file already exists, do nothing
        return true;
    }

    if (!metaFile.exists()) {
        qWarning() << "autostart could not be enabled, the packaged org.kde.latte-dock.desktop was not found";
        return false;
    }

    //! check if autostart folder exists and create otherwise
    QDir autostartDir(Latte::configPath() + QStringLiteral("/autostart"));
    if (!autostartDir.exists()) {
        QDir configDir(Latte::configPath());

        if (!configDir.mkdir(QStringLiteral("autostart"))) {
            qWarning() << "autostart could not be enabled, directory could not be created:" << autostartDir.path();
            return false;
        }
    }

    if (!metaFile.copy(autostartFile.fileName())) {
        qWarning() << "autostart could not be enabled, file could not be copied:" << metaFile.fileName() << "->" << autostartFile.fileName();
        return false;
    }

    return true;
}

void Importer::disableAutostart()
{
    QFile oldAutostartFile(Latte::configPath() + QStringLiteral("/autostart/latte-dock.desktop"));

    if (oldAutostartFile.exists()) {
        //! remove deprecated file
        oldAutostartFile.remove();
    }

    QFile autostartFile(Latte::configPath() + QStringLiteral("/autostart/org.kde.latte-dock.desktop"));

    if (autostartFile.exists()) {
        autostartFile.remove();
    }
}

bool Importer::hasViewTemplate(const QString &name)
{
    return availableViewTemplates().contains(name);
}

QString Importer::importLayout(const QString &fileName, const QString &suggestedLayoutName)
{
    QString newLayoutName = importLayoutHelper(fileName, suggestedLayoutName);

    if (!newLayoutName.isEmpty()) {
        Q_EMIT newLayoutAdded(layoutUserFilePath(newLayoutName));
    }

    return newLayoutName;
}

QString Importer::importLayoutHelper(const QString &fileName, const QString &suggestedLayoutName)
{
    LatteFileVersion version = fileVersion(fileName);

    if (version != LayoutVersion2) {
        return QString();
    }

    QString newLayoutName = !suggestedLayoutName.isEmpty() ? suggestedLayoutName : Layout::AbstractLayout::layoutName(fileName);

    if (!CoronaHelpers::isValidLayoutName(newLayoutName)) {
        qWarning() << "refusing to import" << fileName << "as a layout named" << newLayoutName;
        return QString();
    }

    newLayoutName = uniqueLayoutName(newLayoutName);

    QString newPath = layoutUserFilePath(newLayoutName);

    QDir localLayoutsDir(layoutUserDir());

    if (!localLayoutsDir.exists() && !QDir(Latte::configPath()).mkdir(QStringLiteral("latte"))) {
        qWarning() << "layout could not be imported, directory could not be created:" << localLayoutsDir.path();
        return QString();
    }

    if (!copyLayoutFile(fileName, newPath)) {
        return QString();
    }

    return newLayoutName;
}

bool Importer::copyLayoutFile(const QString &from, const QString &to)
{
    if (!QFile::copy(from, to)) {
        qWarning() << "layout file could not be copied:" << from << "->" << to;
        return false;
    }

    QFileInfo newFileInfo(to);

    if (newFileInfo.exists() && !newFileInfo.isWritable()) {
        QFile(to).setPermissions(QFileDevice::ReadUser | QFileDevice::WriteUser | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }

    return true;
}

QStringList Importer::availableLayouts()
{
    QDir layoutDir(layoutUserDir());
    QStringList filter;
    filter.append(QStringLiteral("*") + CoronaHelpers::LAYOUTEXTENSION);
    QStringList files = layoutDir.entryList(filter, QDir::Files | QDir::NoSymLinks);

    QStringList layoutNames;

    for(const auto &file : files) {
        layoutNames.append(Layout::AbstractLayout::layoutName(file));
    }

    return layoutNames;
}

QStringList Importer::availableViewTemplates()
{
    QStringList templates;

    QDir localDir(layoutTemplatesUserDir());
    QStringList filter;
    filter.append(QStringLiteral("*") + CoronaHelpers::VIEWEXTENSION);
    QStringList files = localDir.entryList(filter, QDir::Files | QDir::NoSymLinks);

    for(const auto &file : files) {
        templates.append(Templates::Manager::templateName(file));
    }

    QDir systemDir(systemShellDataPath() + QStringLiteral("/contents/templates"));
    QStringList sfiles = systemDir.entryList(filter, QDir::Files | QDir::NoSymLinks);

    for(const auto &file : sfiles) {
        QString name = Templates::Manager::templateName(file);
        if (!templates.contains(name)) {
            templates.append(name);
        }
    }

    return templates;
}

QStringList Importer::availableLayoutTemplates()
{
    QStringList templates;

    QDir localDir(layoutTemplatesUserDir());
    QStringList filter;
    filter.append(QStringLiteral("*") + CoronaHelpers::LAYOUTEXTENSION);
    QStringList files = localDir.entryList(filter, QDir::Files | QDir::NoSymLinks);

    for(const auto &file : files) {
        templates.append(Templates::Manager::templateName(file));
    }

    QDir systemDir(systemShellDataPath() + QStringLiteral("/contents/templates"));
    QStringList sfiles = systemDir.entryList(filter, QDir::Files | QDir::NoSymLinks);

    for(const auto &file : sfiles) {
        QString name = Templates::Manager::templateName(file);
        if (!templates.contains(name)) {
            templates.append(name);
        }
    }

    return templates;
}

QString Importer::nameOfConfigFile(const QString &fileName)
{
    int lastSlash = fileName.lastIndexOf(QLatin1String("/"));
    QString layoutName = fileName.mid(lastSlash + 1);

    //! strip the extension only when present; a not-found -1 index passed to
    //! remove() would chop the last character of an unrelated name.
    const QString extension(QStringLiteral(".latterc"));
    if (layoutName.endsWith(extension)) {
        layoutName.chop(extension.size());
    }

    return layoutName;
}

bool Importer::layoutExists(QString layoutName)
{
    return !existingLayoutFilePath(layoutName).isEmpty();
}

QString Importer::existingLayoutFilePath(const QString &layoutName)
{
    if (layoutName.contains(QLatin1Char('/'))) {
        return QString();
    }

    const QString path = layoutUserFilePath(layoutName);

    return QFile::exists(path) ? path : QString();
}


QString Importer::layoutUserDir()
{
    return Latte::configPath() + QStringLiteral("/latte");
}

QString Importer::layoutTemplatesUserDir()
{
    return layoutUserDir() + QStringLiteral("/templates");
}

QString Importer::layoutUserFilePath(QString layoutName)
{
    return layoutUserDir() + QStringLiteral("/") + layoutName + CoronaHelpers::LAYOUTEXTENSION;
}

QString Importer::systemShellDataPath()
{
    QStringList paths = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    QString rootpath = paths.count() > 0 ? paths[paths.count()-1] : QStringLiteral("/usr/share");
    return  rootpath + QStringLiteral("/plasma/shells/org.kde.latte.shell");
}

QString Importer::layoutTemplateSystemFilePath(const QString &name)
{
    return systemShellDataPath() + QStringLiteral("/contents/templates/") + name + CoronaHelpers::LAYOUTEXTENSION;
}

QString Importer::uniqueLayoutName(QString name)
{
    int pos_ = name.lastIndexOf(QRegularExpression(QStringLiteral(" - [0-9]+")));

    if (layoutExists(name) && pos_ > 0) {
        name = name.left(pos_);
    }

    int i = 2;

    QString namePart = name;

    while (layoutExists(name)) {
        name = namePart + QStringLiteral(" - ") + QString::number(i);
        i++;
    }

    return name;
}

Latte::MultipleLayouts::Status Importer::multipleLayoutsStatus()
{
    QString linkedFilePath = layoutUserFilePath(QLatin1String(Layout::MULTIPLELAYOUTSHIDDENNAME));
    if (!QFileInfo(linkedFilePath).exists()) {
        return Latte::MultipleLayouts::Uninitialized;
    }

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(linkedFilePath);
    KConfigGroup multipleSettings = KConfigGroup(filePtr, QStringLiteral("MultipleLayoutsSettings"));
    return static_cast<Latte::MultipleLayouts::Status>(multipleSettings.readEntry("status", (int)Latte::MultipleLayouts::Uninitialized));
}

void Importer::setMultipleLayoutsStatus(const Latte::MultipleLayouts::Status &status)
{
    QString linkedFilePath = layoutUserFilePath(QLatin1String(Layout::MULTIPLELAYOUTSHIDDENNAME));

    if (!QFileInfo(linkedFilePath).exists()) {
        return;
    }

    if (multipleLayoutsStatus() == status) {
        return;
    }

    qDebug() << " MULTIPLE LAYOUTS changed status:" << status;

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(linkedFilePath);
    KConfigGroup multipleSettings = KConfigGroup(filePtr, QStringLiteral("MultipleLayoutsSettings"));
    multipleSettings.writeEntry("status", (int)(status));
    multipleSettings.sync();
}

QStringList Importer::checkRepairMultipleLayoutsLinkedFile()
{
    QString linkedFilePath = layoutUserFilePath(QLatin1String(Layout::MULTIPLELAYOUTSHIDDENNAME));
    KSharedConfigPtr filePtr = KSharedConfig::openConfig(linkedFilePath);
    KConfigGroup linkedContainments = KConfigGroup(filePtr, QStringLiteral("Containments"));

    //! layoutName and its Containments
    QHash<QString, QStringList> linkedLayoutContainmentGroups;

    for(const auto &cId : linkedContainments.groupList()) {
        QString layoutName = linkedContainments.group(cId).readEntry("layoutId", QString());

        if (!layoutName.isEmpty()) {
            qDebug() << layoutName;
            linkedLayoutContainmentGroups[layoutName].append(cId);
            linkedContainments.group(cId).writeEntry("layoutId", QString());
        }
    }

    QStringList updatedLayouts;

    for(const auto &layoutName : linkedLayoutContainmentGroups.keys()) {
        if (layoutName != QLatin1String(Layout::MULTIPLELAYOUTSHIDDENNAME) && layoutExists(layoutName)) {
            updatedLayouts << layoutName;
            KSharedConfigPtr layoutFilePtr = KSharedConfig::openConfig(layoutUserFilePath(layoutName));
            KConfigGroup origLayoutContainments = KConfigGroup(layoutFilePtr, QStringLiteral("Containments"));

            //Clear old containments
            origLayoutContainments.deleteGroup();

            //Update containments
            for(const auto &cId : linkedLayoutContainmentGroups[layoutName]) {
                KConfigGroup newContainment = origLayoutContainments.group(cId);
                linkedContainments.group(cId).copyTo(&newContainment);
                linkedContainments.group(cId).deleteGroup();
            }

            origLayoutContainments.sync();
        }
    }

    //! clear all remaining ghost containments
    for(const auto &cId : linkedContainments.groupList()) {
        linkedContainments.group(cId).deleteGroup();
    }

    linkedContainments.sync();

    return updatedLayouts;
}

}
}
