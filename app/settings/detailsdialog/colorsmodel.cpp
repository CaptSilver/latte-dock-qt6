/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "colorsmodel.h"

// local
#include "../../layout/abstractlayout.h"
#include "../../package/lattepackage.h"
#include "../../lattecorona.h"

// KDE
#include <KLocalizedString>
#include <KPackage/Package>

namespace Latte {
namespace Settings {
namespace Model {

Colors::Colors(QObject *parent, Latte::Corona *corona)
    : Colors(parent, Latte::Package::canvasImagesPath(corona->kPackage()))
{
    m_corona = corona;
}

Colors::Colors(QObject *parent, const QString &colorsPath)
    : QAbstractTableModel(parent),
      m_colorsPath(colorsPath)
{
    //!find the available colors
    init();
}

Colors::~Colors()
{
}

void Colors::init()
{
    QString id;
    id = QStringLiteral("blue"); add(id, i18n("Blue"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("brown"); add(id, i18n("Brown"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("darkgrey"); add(id, i18n("Dark Grey"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("gold"); add(id, i18n("Gold"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("green"); add(id, i18n("Green"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("lightskyblue"); add(id, i18n("Light Sky Blue"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("orange"); add(id, i18n("Orange"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("pink"); add(id, i18n("Pink"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("purple"); add(id, i18n("Purple"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("red"); add(id, i18n("Red"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
    id = QStringLiteral("wheat"); add(id, i18n("Wheat"), colorPath(id), Layout::AbstractLayout::defaultTextColor(id));
}

QString Colors::colorPath(const QString &color)
{
    return m_colorsPath + color + QStringLiteral("print.jpg");
}

void Colors::add(const QString &newid, const QString &newname, const QString &newpath, const QString &newtextcolor)
{
    Latte::Data::LayoutColor color;
    color.setData(newid, newname, newpath, newtextcolor);
    m_colorsTable << color;
}

int Colors::rowCount() const
{
    return m_colorsTable.count();
}

int Colors::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    return m_colorsTable.count();
}

int Colors::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    //! one column; the color's fields are roles, not columns
    return 1;
}

int Colors::row(const QString &id)
{
    for (int i=0; i<m_colorsTable.count(); ++i){
        if (m_colorsTable[i].id == id) {
            return i;
        }
    }

    return -1;
}

QVariant Colors::data(const QModelIndex &index, int role) const
{
    const int row = index.row();

    if (row < 0 || row >= rowCount()) {
        return QVariant{};
    }

    if (role == NAMEROLE || role == Qt::DisplayRole) {
        return m_colorsTable[row].name;
    } else if (role == IDROLE) {
        return m_colorsTable[row].id;
    } else if (role == PATHROLE) {
        return m_colorsTable[row].path;
    } else if (role == TEXTCOLORROLE) {
        return m_colorsTable[row].textColor;
    }

    return QVariant{};
}

}
}
}
