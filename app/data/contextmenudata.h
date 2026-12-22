/*
    SPDX-FileCopyrightText: 2021 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef CONTEXTMENUDATA_H
#define CONTEXTMENUDATA_H

// Qt
#include <QLatin1String>
#include <QList>
#include <QString>
#include <QStringList>

namespace Latte {
namespace Data {
namespace ContextMenu {

inline constexpr char ADDVIEWACTION[] = "_add_view";
inline constexpr char ADDWIDGETSACTION[] = "_add_latte_widgets";
inline constexpr char DUPLICATEVIEWACTION[] = "_duplicate_view"; /*used inside add view submenu*/
inline constexpr char EDITVIEWACTION[] = "_edit_view";
inline constexpr char EXPORTVIEWTEMPLATEACTION[] = "_export_view";
inline constexpr char LAYOUTSACTION[] = "_layouts";
inline constexpr char MOVEVIEWACTION[] = "_move_view";
inline constexpr char PRINTACTION[] = "_print";
inline constexpr char PREFERENCESACTION[] = "_preferences";
inline constexpr char REMOVEVIEWACTION[] = "_remove_view";
inline constexpr char QUITLATTEACTION[] = "_quit_latte";
inline constexpr char SECTIONACTION[] = "_latte_section";
inline constexpr char SEPARATOR1ACTION[] = "_separator1";

//! The context-menu payload crosses D-Bus as a positional QStringList whose fields
//! are ";;"-joined lists, and whose layouts field holds "name**isBackgroundFile**icon"
//! triples. Both separators, both halves of that encoding and the position of each
//! field live here so the writer in the app and the reader in the containmentactions
//! plugin cannot drift apart -- the plugin gets a generated copy of this header, so it
//! may include Qt only.
inline const QString FIELDSEPARATOR = QStringLiteral(";;");
inline const QString ENTRYSEPARATOR = QStringLiteral("**");

//! Position of each field in the payload. The writer sizes its list by
//! PAYLOADFIELDSCOUNT and assigns each field by these names, and the reader looks
//! fields up by them, so adding or moving a field is one edit here. Unscoped so the
//! values convert straight to the index QStringList takes.
enum PayloadField
{
    MEMORYUSAGEFIELD = 0,
    ACTIVELAYOUTSFIELD,
    CURRENTLAYOUTSFIELD,
    ACTIONSALWAYSSHOWNFIELD,
    LAYOUTSMENUFIELD,
    VIEWLAYOUTFIELD,
    VIEWTYPEFIELD,
    PAYLOADFIELDSCOUNT
};

//! One entry of the layouts submenu: a layout name plus its icon descriptor.
struct ContextMenuLayoutEntry
{
    QString name;
    bool isBackgroundFile{false};
    QString iconName;
};

inline QString joinLayoutsMenuField(const QList<ContextMenuLayoutEntry> &entries)
{
    QStringList joined;

    for (const auto &entry : entries) {
        QStringList entrydata;
        entrydata << entry.name;
        entrydata << (entry.isBackgroundFile ? QStringLiteral("1") : QStringLiteral("0"));
        entrydata << entry.iconName;
        joined << entrydata.join(ENTRYSEPARATOR);
    }

    return joined.join(FIELDSEPARATOR);
}

inline QList<ContextMenuLayoutEntry> parseLayoutsMenuField(const QString &field)
{
    QList<ContextMenuLayoutEntry> entries;
    const QStringList layoutsdata = field.split(FIELDSEPARATOR);

    for (int i=0; i<layoutsdata.count(); ++i) {
        const QStringList cdata = layoutsdata[i].split(ENTRYSEPARATOR);

        //! A layout name may contain the field separator, which splits its entry in
        //! two and leaves a piece carrying no triple. Drop it rather than render a
        //! blank row -- an empty field also arrives here as one empty piece.
        if (cdata.count() < 3) {
            continue;
        }

        ContextMenuLayoutEntry entry;
        entry.name = cdata.at(0);
        entry.isBackgroundFile = cdata.at(1).toInt();
        entry.iconName = cdata.at(2);

        entries << entry;
    }

    return entries;
}

// Defaults nobody may edit. The header is compiled into every app translation unit that needs it
// and, as a generated copy, into the context-menu plugin, so these are inline const: one object
// per binary instead of one per translation unit.
inline const QStringList ACTIONSEDITORDER = {QLatin1String(LAYOUTSACTION),
                                             QLatin1String(PREFERENCESACTION),
                                             QLatin1String(QUITLATTEACTION),
                                             QLatin1String(SEPARATOR1ACTION),
                                             QLatin1String(ADDWIDGETSACTION),
                                             QLatin1String(ADDVIEWACTION),
                                             QLatin1String(MOVEVIEWACTION),
                                             QLatin1String(EXPORTVIEWTEMPLATEACTION),
                                             QLatin1String(REMOVEVIEWACTION)};

inline const QStringList ACTIONSALWAYSVISIBLE = {QLatin1String(LAYOUTSACTION),
                                                 QLatin1String(PREFERENCESACTION),
                                                 QLatin1String(QUITLATTEACTION),
                                                 QLatin1String(SEPARATOR1ACTION),
                                                 QLatin1String(ADDWIDGETSACTION),
                                                 QLatin1String(ADDVIEWACTION)};

inline const QStringList ACTIONSALWAYSHIDDEN = {QLatin1String(PRINTACTION)};

inline const QStringList ACTIONSSPECIAL = {QLatin1String(SECTIONACTION),
                                           QLatin1String(EDITVIEWACTION)};

}
}
}

#endif
