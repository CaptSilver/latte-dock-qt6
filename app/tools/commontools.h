/*
    SPDX-FileCopyrightText: 2018 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef COMMONTOOLS_H
#define COMMONTOOLS_H

// Qt
#include <QColor>
#include <QRect>
#include <QString>
#include <QStringList>

namespace Latte {

float colorBrightness(QColor color);
float colorBrightness(QRgb rgb);
float colorBrightness(float r, float g, float b);

float colorLumina(QColor color);
float colorLumina(QRgb rgb);
float colorLumina(float r, float g, float b);

//! Fixed-width numeric key: callers concatenate variable-width text after it, so a
//! lexicographic compare only matches numeric order while the width stays constant.
QString sortKeyPrefix(int priority);

QString rectToString(const QRect &rect);
QRect stringToRect(const QString &str);

//! returns the first of dataDirs that contains the subPath, searching them in the
//! order given and /usr/share after them
QString standardPathIn(const QStringList &dataDirs, const QString &subPath);

//! returns the standard path found that contains the subPath,
//! searching the user's own data dirs ahead of the system ones
QString standardPath(QString subPath);

QString configPath();

//! Directory this process's QML disk cache lives in: QML_DISK_CACHE_PATH when it is
//! non-empty, otherwise <CacheLocation>/qmlcache. Mirrors how Qt chooses it, so it must
//! be called after the application name is set.
QString qmlDiskCachePath();

//! Removes Qt's compiled QML/JS cache files from directory and returns how many went.
//! Only files Qt names itself are touched: the override directory can be shared.
int clearQmlDiskCache(const QString &directory);
}

#endif
