/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef INDICATORFACTORY_H
#define INDICATORFACTORY_H

// local
#include "../apptypes.h"

// Qt
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QWidget>

class KPluginMetaData;

namespace Latte {
namespace Indicator {

class Factory : public QObject
{
    Q_OBJECT

public:
    Factory(QObject *parent);
    ~Factory() override;

    int customPluginsCount();
    QStringList customPluginIds();
    QStringList customPluginNames();
    QStringList customLocalPluginIds();

    KPluginMetaData metadata(QString pluginId);

    void downloadIndicator();
    void removeIndicator(QString id);

    bool pluginExists(QString id) const;
    bool isCustomType(const QString &id) const;
    //! sort position of an indicator's config page, built-ins first, -1 for an unknown id
    int pluginIndex(const QString &id) const;

    QString uiPath(QString pluginName) const;

    static QString metadataFileAbsolutePath(const QString &directoryPath);

    //! metadata record
    static bool metadataAreValid(KPluginMetaData &metadata);
    //! metadata file
    static bool metadataAreValid(QString &file);

    //! imports an indicator compressed file
    static Latte::ImportExport::State importIndicatorFile(QString compressedFile);

    //! runs a command to its end; true only when it started, exited by itself
    //! inside the timeout and returned 0
    static bool commandSucceeded(const QString &program, const QStringList &arguments, int timeoutMsecs = 30000);
Q_SIGNALS:
    void indicatorChanged(const QString &indicatorId);
    void indicatorRemoved(const QString &indicatorId);

private:
    void reload(const QString &indicatorPath);

    void removeIndicatorRecords(const QString &path);
    void discoverNewIndicators(const QString &main);
    //! true when another directory already registered this id
    bool isShadowed(const QString &id, const QString &metadataFile) const;

private:
    QHash<QString, KPluginMetaData> m_plugins;
    QHash<QString, QString> m_pluginUiPaths;

    QStringList m_customPluginIds;
    QStringList m_customPluginNames;
    QStringList m_customLocalPluginIds;

    //! plugins paths
    QStringList m_mainPaths;
    QStringList m_indicatorsPaths;

    QWidget *m_parentWidget{nullptr};
};

}
}

#endif
