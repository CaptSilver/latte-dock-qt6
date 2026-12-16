/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "factory.h"

// local
#include "../layouts/importer.h"

// Qt
#include <QDebug>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QMessageBox>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>
#include <QLatin1String>

// KDE
#include <KDirWatch>
#include <KLocalizedString>
#include <KMessageBox>
#include <KNotification>
#include <KPluginMetaData>
#include <KTar>
#include <KZip>
#include <KArchiveEntry>
#include <KArchiveDirectory>
#include <KNSWidgets/Dialog>

// C++
#include <memory>

namespace Latte {
namespace Indicator {

namespace {

//! The id becomes a directory name under the indicators tree and the argument
//! kpackagetool6 removes, so it has to stay a single harmless path component.
bool pluginIdIsSafe(const QString &id)
{
    static const QRegularExpression validId(QRegularExpression::anchoredPattern(QStringLiteral("[A-Za-z0-9._-]+")));

    return !id.isEmpty() && id != QLatin1String(".") && id != QLatin1String("..") && validId.match(id).hasMatch();
}

//! The indicators Latte ships. Their order is the order their config pages sort in,
//! ahead of every custom indicator.
const QStringList &builtinPluginIds()
{
    static const QStringList ids{QStringLiteral("org.kde.latte.default"),
                                 QStringLiteral("org.kde.latte.plasma"),
                                 QStringLiteral("org.kde.latte.plasmatabstyle")};
    return ids;
}

}

Factory::Factory(QObject *parent)
    : QObject(parent)
{
    m_parentWidget = new QWidget();

    m_mainPaths = Latte::Layouts::Importer::standardPaths();

    for(int i=0; i<m_mainPaths.count(); ++i) {
        m_mainPaths[i] = m_mainPaths[i] + QStringLiteral("/latte/indicators");
        discoverNewIndicators(m_mainPaths[i]);
    }

    //! track paths for changes
    for(const auto &dir : m_mainPaths) {
        KDirWatch::self()->addDir(dir);
    }

    connect(KDirWatch::self(), &KDirWatch::dirty, this, [ & ](const QString & path) {
        if (m_indicatorsPaths.contains(path)) {
            //! indicator updated
            reload(path);
        } else if (m_mainPaths.contains(path)){
            //! consider indicator addition
            discoverNewIndicators(path);
        }
    });

    connect(KDirWatch::self(), &KDirWatch::deleted, this, [ & ](const QString & path) {
        if (m_indicatorsPaths.contains(path)) {
            //! indicator removed
            removeIndicatorRecords(path);
        }
    });
}

Factory::~Factory()
{
    m_parentWidget->deleteLater();
}

bool Factory::pluginExists(QString id) const
{
    return m_plugins.contains(id);
}

int Factory::customPluginsCount()
{
    return m_customPluginIds.count();
}

QStringList Factory::customPluginIds()
{
    return m_customPluginIds;
}

QStringList Factory::customPluginNames()
{
    return m_customPluginNames;
}

QStringList Factory::customLocalPluginIds()
{
    return m_customLocalPluginIds;
}

KPluginMetaData Factory::metadata(QString pluginId)
{
    if (m_plugins.contains(pluginId)) {
        return m_plugins[pluginId];
    }

    return KPluginMetaData();
}

void Factory::reload(const QString &indicatorPath)
{
    QString pluginChangedId;

    if (!indicatorPath.isEmpty() && indicatorPath != QLatin1String(".") && indicatorPath != QLatin1String("..")) {
        QString metadataFile = metadataFileAbsolutePath(indicatorPath);

        if(QFileInfo(metadataFile).exists()) {
            KPluginMetaData metadata = KPluginMetaData::fromJsonFile(metadataFile);

            if (metadataAreValid(metadata)) {
                const QString id = metadata.pluginId();

                if (isShadowed(id, metadataFile)) {
                    qDebug() << " Indicator Package Shadowed ::: " << metadata.name() << " [" << id << "]" << " - [" << indicatorPath << "] by [" << m_plugins.value(id).fileName() << "]";
                } else {
                    pluginChangedId = id;
                    QString uiFile = indicatorPath + QStringLiteral("/package/") + metadata.value(QStringLiteral("X-Latte-MainScript"));

                    m_plugins[id] = metadata;

                    if (QFileInfo(uiFile).exists()) {
                        m_pluginUiPaths[id] = QFileInfo(uiFile).absolutePath();
                    }

                    if (isCustomType(id)) {
                        //! m_customPluginIds and m_customPluginNames are paired by index
                        //! and keyed by id. A known id's pair is dropped and inserted
                        //! again, so a renamed indicator lands at its new alphabetical
                        //! position and the two lists cannot drift apart; looking the
                        //! name up on its own would desync them when two custom
                        //! indicators share a display name but have distinct ids.
                        const int oldPos = m_customPluginIds.indexOf(id);

                        if (oldPos >= 0) {
                            m_customPluginIds.removeAt(oldPos);
                            m_customPluginNames.removeAt(oldPos);
                        }

                        //! find correct alphabetical position
                        int newPos = -1;

                        for (int i=0; i<m_customPluginNames.count(); ++i) {
                            if (QString::compare(metadata.name(), m_customPluginNames[i], Qt::CaseInsensitive)<=0) {
                                newPos = i;
                                break;
                            }
                        }

                        if (newPos == -1) {
                            m_customPluginIds << id;
                            m_customPluginNames << metadata.name();
                        } else {
                            m_customPluginIds.insert(newPos, id);
                            m_customPluginNames.insert(newPos, metadata.name());
                        }
                    }

                    if (indicatorPath.startsWith(QDir::homePath()) && !m_customLocalPluginIds.contains(id)) {
                        m_customLocalPluginIds << id;
                    }
                }
            }

            qDebug() << " Indicator Package Loaded ::: " << metadata.name() << " [" << metadata.pluginId() << "]" << " - [" << indicatorPath <<"]";

            /*qDebug() << " Indicator value ::: " << metadata.pluginId();
                            qDebug() << " Indicator value ::: " << metadata.fileName();
                            qDebug() << " Indicator value ::: " << metadata.value("X-Latte-MainScript");
                            qDebug() << " Indicator value ::: " << metadata.value("X-Latte-ConfigUi");
                            qDebug() << " Indicator value ::: " << metadata.value("X-Latte-ConfigXml");*/
        }
    }

    if (!pluginChangedId.isEmpty()) {
        Q_EMIT indicatorChanged(pluginChangedId);
    }
}

void Factory::discoverNewIndicators(const QString &main)
{
    if (!m_mainPaths.contains(main)) {
        return;
    }

    QDirIterator indicatorsDirs(main, QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDirIterator::NoIteratorFlags);

    while(indicatorsDirs.hasNext()){
        indicatorsDirs.next();
        QString iPath = indicatorsDirs.filePath();

        if (!m_indicatorsPaths.contains(iPath)) {
            m_indicatorsPaths << iPath;
            KDirWatch::self()->addDir(iPath);
            reload(iPath);
        }
    }
}

void Factory::removeIndicatorRecords(const QString &path)
{
    if (m_indicatorsPaths.contains(path)) {
        QString pluginId =  path.section(QLatin1Char('/'), -1);
        m_plugins.remove(pluginId);
        m_pluginUiPaths.remove(pluginId);

        int pos = m_customPluginIds.indexOf(pluginId);

        if (pos >= 0) {
            m_customPluginIds.removeAt(pos);
            m_customPluginNames.removeAt(pos);
        }
        m_customLocalPluginIds.removeAll(pluginId);

        m_indicatorsPaths.removeAll(path);

        KDirWatch::self()->removeDir(path);

        //! delay informing the removal in case it is just an update
        QTimer::singleShot(1000, [this, pluginId]() {
            Q_EMIT indicatorRemoved(pluginId);
        });
    }
}

bool Factory::isCustomType(const QString &id) const
{
    return !builtinPluginIds().contains(id);
}

int Factory::pluginIndex(const QString &id) const
{
    const int builtinPos = builtinPluginIds().indexOf(id);

    if (builtinPos >= 0) {
        return builtinPos;
    }

    const int customPos = m_customPluginIds.indexOf(id);

    return customPos >= 0 ? builtinPluginIds().count() + customPos : -1;
}

bool Factory::isShadowed(const QString &id, const QString &metadataFile) const
{
    //! Directories are discovered user-first, so the first copy of an id is the one
    //! that owns it and a later copy must not touch its records. The stored path is
    //! compared by canonical directory, not as a string: KPluginMetaData does not
    //! promise how it spells fileName(), and a data directory reached through a
    //! symlink (/home -> /var/home) would otherwise look foreign to its own owner.
    //! A stored file that no longer exists has no canonical path and owns nothing.
    const auto stored = m_plugins.constFind(id);

    if (stored == m_plugins.constEnd()) {
        return false;
    }

    const QString ownerDir = QFileInfo(stored->fileName()).canonicalPath();

    return !ownerDir.isEmpty() && ownerDir != QFileInfo(metadataFile).canonicalPath();
}

bool Factory::metadataAreValid(KPluginMetaData &metadata)
{
    return metadata.isValid()
            && pluginIdIsSafe(metadata.pluginId())
            && metadata.category() == QLatin1String("Latte Indicator")
            && !metadata.value(QStringLiteral("X-Latte-MainScript")).isEmpty();
}

bool Factory::metadataAreValid(QString &file)
{
    if (QFileInfo(file).exists()) {
        KPluginMetaData metadata = KPluginMetaData::fromJsonFile(file);
        return metadata.isValid();
    }

    return false;
}

QString Factory::uiPath(QString pluginName) const
{
    if (!m_pluginUiPaths.contains(pluginName)) {
        return QString();
    }

    return m_pluginUiPaths[pluginName];
}

QString Factory::metadataFileAbsolutePath(const QString &directoryPath)
{
    QString metadataFile = directoryPath + QStringLiteral("/metadata.json");

    if(QFileInfo(metadataFile).exists()) {
        return metadataFile;
    }

    metadataFile = directoryPath + QStringLiteral("/metadata.desktop");

    if(QFileInfo(metadataFile).exists()) {
        return metadataFile;
    }

    return QString();
}

bool Factory::commandSucceeded(const QString &program, const QStringList &arguments, int timeoutMsecs)
{
    QProcess process;
    process.start(program, arguments);

    if (!process.waitForFinished(timeoutMsecs)) {
        //! never started, or still running: exitCode() cannot be trusted in either
        //! case. A child left running is stopped here rather than by the destructor,
        //! which would do the same and warn about it
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished();
        }

        return false;
    }

    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

Latte::ImportExport::State Factory::importIndicatorFile(QString compressedFile)
{
    auto showNotificationError = []() {
        auto notification = new KNotification(QStringLiteral("import-fail"), KNotification::CloseOnTimeout);
        notification->setText(i18n("Failed to import indicator"));
        notification->sendEvent();
    };

    auto showNotificationSucceed = [](QString name, bool updated) {
        auto notification = new KNotification(QStringLiteral("import-done"), KNotification::CloseOnTimeout);
        notification->setText(updated ? i18nc("indicator_name, imported updated","%1 indicator updated successfully", name) :
                                        i18nc("indicator_name, imported success","%1 indicator installed successfully", name));
        notification->sendEvent();
    };

    std::unique_ptr<KArchive> archive;

    auto zipArchive = std::make_unique<KZip>(compressedFile);

    //! KArchive::isOpen() stays true after a failed open(), so only the return value
    //! tells a zip apart from anything else
    if (zipArchive->open(QIODevice::ReadOnly)) {
        archive = std::move(zipArchive);
    } else {
        zipArchive.reset();

        auto tarArchive = std::make_unique<KTar>(compressedFile, QStringLiteral("application/x-tar"));

        if (!tarArchive->open(QIODevice::ReadOnly)) {
            showNotificationError();
            return Latte::ImportExport::FailedState;
        }

        archive = std::move(tarArchive);
    }

    QTemporaryDir archiveTempDir;

    //! an invalid QTemporaryDir has an empty path(), and copyTo("") would unpack the
    //! archive into the working directory
    if (!archiveTempDir.isValid()) {
        qWarning() << "Indicator import failed, no usable temporary directory ::" << compressedFile;
        showNotificationError();
        return Latte::ImportExport::FailedState;
    }

    if (!archive->directory()->copyTo(archiveTempDir.path())) {
        qWarning() << "Indicator import failed, archive could not be extracted ::" << compressedFile;
        showNotificationError();
        return Latte::ImportExport::FailedState;
    }

    archive->close();

    //metadata file
    QString packagePath = archiveTempDir.path();
    QString metadataFile = metadataFileAbsolutePath(archiveTempDir.path());

    if (!QFileInfo(metadataFile).exists()){
        QDirIterator iter(archiveTempDir.path(), QDir::Dirs | QDir::NoDotAndDotDot);

        while(iter.hasNext() ) {
            QString currentPath = iter.next();

            QString tempMetadata = metadataFileAbsolutePath(currentPath);

            if (QFileInfo(tempMetadata).exists()) {
                metadataFile = tempMetadata;
                packagePath = currentPath;
            }
        }
    }

    KPluginMetaData metadata = KPluginMetaData::fromJsonFile(metadataFile);

    if (metadataAreValid(metadata)) {
        QStringList standardPaths = Latte::Layouts::Importer::standardPaths();

        if (standardPaths.isEmpty()) {
            showNotificationError();
            return Latte::ImportExport::FailedState;
        }

        const QString indicatorsPath = QDir::cleanPath(standardPaths.at(0) + QStringLiteral("/latte/indicators"));
        const QString installPath = QDir::cleanPath(indicatorsPath + QLatin1Char('/') + metadata.pluginId());

        //! the archive picks its own install directory through the metadata id, so an id
        //! such as "../../../.config/autostart" would have us wipe and replace a directory
        //! that has nothing to do with indicators
        if (!installPath.startsWith(indicatorsPath + QLatin1Char('/'))) {
            qWarning() << "Refusing to install indicator outside" << indicatorsPath << "::" << metadata.pluginId();
            showNotificationError();
            return Latte::ImportExport::FailedState;
        }

        bool updated{QDir(installPath).exists()};

        if (updated) {
            QDir(installPath).removeRecursively();
        }

        //! nothing else creates the indicators directory, so without this the first
        //! import on a profile that never downloaded one has nowhere to move to
        QDir().mkpath(indicatorsPath);

        if (!commandSucceeded(QStringLiteral("mv"), {packagePath, installPath})) {
            showNotificationError();
            return Latte::ImportExport::FailedState;
        }

        showNotificationSucceed(metadata.name(), updated);
        return Latte::ImportExport::InstalledState;
    }

    showNotificationError();
    return Latte::ImportExport::FailedState;
}

void Factory::removeIndicator(QString id)
{
    if (m_plugins.contains(id)) {
        QString pluginName = m_plugins[id].name();

        QDialog* dialog = new QDialog(nullptr);
        dialog->setWindowTitle(i18n("Remove Indicator Confirmation"));
        dialog->setObjectName(QStringLiteral("warning"));
        dialog->setAttribute(Qt::WA_DeleteOnClose);

        auto buttonbox = new QDialogButtonBox(QDialogButtonBox::Yes | QDialogButtonBox::No);

        KMessageBox::createKMessageBox(dialog,
                                       buttonbox,
                                       QMessageBox::Question,
                                       i18n("Do you want to remove completely <b>%1</b> indicator from your system?", pluginName),
                                       QStringList(),
                                       QString(),
                                       0,
                                       KMessageBox::NoExec,
                                       QString());

        connect(buttonbox, &QDialogButtonBox::accepted, [&, id, pluginName]() {
            auto showRemovedSucceed = [](QString name) {
                auto notification = new KNotification(QStringLiteral("remove-done"), KNotification::CloseOnTimeout);
                notification->setText(i18nc("indicator_name, removed success","<b>%1</b> indicator removed successfully", name));
                notification->sendEvent();
            };

            auto showRemovedFailed = [](QString name) {
                auto notification = new KNotification(QStringLiteral("remove-fail"), KNotification::CloseOnTimeout);
                notification->setText(i18nc("indicator_name, removed failed", "<b>%1</b> indicator removal failed", name));
                notification->sendEvent();
            };

            qDebug() << "Trying to remove indicator :: " << id;
            const bool removed = commandSucceeded(QStringLiteral("kpackagetool6"), {QStringLiteral("-r"), id, QStringLiteral("-t"), QStringLiteral("Latte/Indicator")});

            if (removed) {
                showRemovedSucceed(pluginName);
            } else {
                showRemovedFailed(pluginName);
            }
        });

        dialog->show();
    }
}

void Factory::downloadIndicator()
{
    KNSWidgets::Dialog dialog(QStringLiteral("latte-indicators.knsrc"), m_parentWidget);
    dialog.exec();
}

}
}
