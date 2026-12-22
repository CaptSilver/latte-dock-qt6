/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTETESTS_OLDCONFIGFIXTURE_H
#define LATTETESTS_OLDCONFIGFIXTURE_H

// Builders for the pre-v2 configuration files the layout importer upgrades: an old
// lattedock-appletsrc and the .latterc archive that wraps one.

#include <KConfig>
#include <KConfigGroup>
#include <KTar>

#include <QFile>
#include <QString>
#include <QStringList>

// Build an old-style lattedock-appletsrc: one Latte containment for the given
// session (DefaultSession=0 / AlternativeSession=1) whose applet references a
// systray containment, the systray containment itself, and the per-session
// global launchers. No LayoutSettings/version, so it reads as pre-v2 and is
// eligible for old-format import.
inline QString writeOldAppletsrc(const QString &path, int session, int systrayId,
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

// Wrap an old appletsrc into a .latterc archive next to a (content-irrelevant)
// lattedockrc, the pair importOldConfiguration() expects.
inline QString buildOldLatterc(const QString &arcPath, const QString &appletsrcPath)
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

#endif
