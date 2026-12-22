/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

namespace Latte {
namespace Layouts {

struct IdRemapInput {
    QStringList usedIds;        // ids already taken (corona containment+applet ids, or file-derived)
    QStringList containmentIds; // toInvestigateContainmentIds, in groupList() order
    QStringList appletIds;      // toInvestigateAppletIds, in order
    // Containments whose new id is already decided because the corona created them
    // first: old id -> id they own. Kept as given, and no other id is handed out twice.
    QHash<QString, QString> presetContainmentIds;
};

struct IdRemap {
    QHash<QString, QString> assigned; // old id -> new id

    // An id needed a fresh value and none below MAXID was free. `assigned` is then
    // empty and must not be used.
    bool exhausted = false;

    // Pass-through for unknown keys (unknown old id → returned as-is).
    QString mapped(const QString &oldId) const { return assigned.value(oldId, oldId); }
};

// Pure port of the id-assignment algorithm from Storage::newUniqueIdsFile.
// Lifts just the assignment math (no KConfig I/O, no Corona graph) so it
// can be unit-tested and reasoned about in isolation.
class StorageIdRemapper
{
public:
    static constexpr int CONTAINMENTIDBASE = 12;
    static constexpr int APPLETIDBASE = 40;
    //! fresh ids are handed out below this; an id of the file at or above it is kept when it is free
    static constexpr int MAXID = 32000;

    // Lowest i>=base (i<MAXID) whose QString::number(i) is in NEITHER `all` NOR
    // `assigned`; "" when there is none. The lists are taken by value so the
    // caller's state is never mutated.
    static QString availableId(QStringList all, QStringList assigned, int base);

    // The full assignment: walk containmentIds at CONTAINMENTIDBASE then
    // appletIds at APPLETIDBASE, keeping ONE running assigned-set across both
    // passes; then the "PROBLEM APPEARED" 2-cycle fix. Returns old->new map. It stops at the
    // first id it cannot place and returns with `exhausted` set.
    static IdRemap remap(const IdRemapInput &input);
};

} // namespace Layouts
} // namespace Latte
