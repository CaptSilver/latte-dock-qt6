/*
    SPDX-FileCopyrightText: 2018 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later

*/

#include "commontools.h"

// Qt
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>
#include <QtMath>

namespace Latte {

float colorBrightness(QColor color)
{
    return colorBrightness(color.red(), color.green(), color.blue());
}

float colorBrightness(QRgb rgb)
{
    return colorBrightness(qRed(rgb), qGreen(rgb), qBlue(rgb));
}

float colorBrightness(float r, float g, float b)
{
    float brightness = (r * 299 + g * 587 + b * 114) / 1000;

    return brightness;
}


float colorLumina(QRgb rgb)
{
    float r = (float)(qRed(rgb)) / 255;
    float g = (float)(qGreen(rgb)) / 255;
    float b = (float)(qBlue(rgb)) / 255;

    return colorLumina(r, g, b);
}

float colorLumina(QColor color)
{
    return colorLumina(color.redF(), color.greenF(), color.blueF());
}

float colorLumina(float r, float g, float b)
{
    // formula for luminance according to:
    // https://www.w3.org/TR/2008/REC-WCAG20-20081211/#relativeluminancedef

    float rS = (r <= 0.03928 ? r / 12.92 : qPow(((r + 0.055) / 1.055), 2.4));
    float gS = (g <= 0.03928 ? g / 12.92 : qPow(((g + 0.055) / 1.055), 2.4));
    float bS = (b <= 0.03928 ? b / 12.92 : qPow(((b + 0.055) / 1.055), 2.4));

    float luminosity = 0.2126 * rS + 0.7152 * gS + 0.0722 * bS;

    return luminosity;
}

QString sortKeyPrefix(int priority)
{
    //! QLatin1Char, not '0': the build defines QT_NO_CAST_FROM_ASCII, which drops
    //! QChar's char constructor.
    return QString::number(priority).rightJustified(6, QLatin1Char('0'));
}

QString rectToString(const QRect &rect)
{
    QString result;
    result += QString::number(rect.x()) + QLatin1Char(',') + QString::number(rect.y());
    result += QLatin1Char(' ');
    result += QString::number(rect.width()) + QLatin1Char('x') + QString::number(rect.height());

    return result;
}

QRect stringToRect(const QString &str)
{
    QStringList parts = str.split(QLatin1Char(' '));
    QStringList pos = parts[0].split(QLatin1Char(','));
    QStringList size = parts[1].split(QLatin1Char('x'));
    return QRect(pos[0].toInt(), pos[1].toInt(), size[0].toInt(), size[1].toInt());
}

QString standardPathIn(const QStringList &dataDirs, const QString &subPath)
{
    QString separator = subPath.startsWith(QLatin1Char('/')) ? QString() : QStringLiteral("/");

    for (const auto &pt : dataDirs) {
        QString ptF = pt + separator + subPath;
        if (QFileInfo(ptF).exists()) {
            return ptF;
        }
    }

    //! in any case that above fails
    if (QFileInfo(QStringLiteral("/usr/share") + separator + subPath).exists()) {
        return QStringLiteral("/usr/share") + separator + subPath;
    }

    return QString();
}

QString standardPath(QString subPath)
{
    return standardPathIn(QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation), subPath);
}

QString configPath()
{
    QStringList configPaths = QStandardPaths::standardLocations(QStandardPaths::ConfigLocation);

    if (configPaths.count() == 0) {
        return QDir::homePath() + QStringLiteral("/.config");
    }

    return configPaths[0];
}

QString qmlDiskCachePath()
{
    const QByteArray override = qgetenv("QML_DISK_CACHE_PATH");

    if (!override.isEmpty()) {
        return QDir::cleanPath(QString::fromLocal8Bit(override));
    }

    const QString cacheLocation = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);

    if (cacheLocation.isEmpty()) {
        return QString();
    }

    return cacheLocation + QStringLiteral("/qmlcache");
}

int clearQmlDiskCache(const QString &directory)
{
    if (directory.isEmpty()) {
        return 0;
    }

    //! Qt names its cache files <40 hex chars of sha1>.<suffix ending in "c"> (.qmlc, .jsc, .mjsc, .ui.qmlc)
    static const QRegularExpression cacheFileName(QRegularExpression::anchoredPattern(QStringLiteral("[0-9a-f]{40}\\..*c")));

    const QDir dir(directory);
    int removed = 0;

    for (const QString &name : dir.entryList(QDir::Files)) {
        if (cacheFileName.match(name).hasMatch() && QFile::remove(dir.filePath(name))) {
            removed++;
        }
    }

    return removed;
}

}
