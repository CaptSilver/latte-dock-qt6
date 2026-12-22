/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "storageidremapper.h"

namespace Latte {
namespace Layouts {

// Lowest free id at or above base and below MAXID, empty when there is none.
// Scans the snapshot lists by value so callers can pass evolving state
// without risk of the helper mutating it.
QString StorageIdRemapper::availableId(QStringList all, QStringList assigned, int base)
{
    for (int i = base; i < MAXID; ++i) {
        QString iStr = QString::number(i);

        if (!all.contains(iStr) && !assigned.contains(iStr)) {
            return iStr;
        }
    }

    return QStringLiteral("");
}

static IdRemap exhaustedRemap()
{
    IdRemap r;
    r.exhausted = true;
    return r;
}

// The assignment + 2-cycle-fix section of
// Storage::newUniqueIdsFile, lifted out so it can run without KConfig.
// qDebug() lines are omitted (diagnostic only, not behavioral).
IdRemap StorageIdRemapper::remap(const IdRemapInput &input)
{
    QStringList assignedIds;
    QHash<QString, QString> assigned;

    //! Ids the corona already gave out are taken before anything else is assigned,
    //! so a containment that is processed earlier cannot claim one of them.
    for (auto it = input.presetContainmentIds.constBegin(); it != input.presetContainmentIds.constEnd(); ++it) {
        assignedIds << it.value();
    }

    //! Reassign containment ids to unique ones
    for (const auto &contId : input.containmentIds) {
        QString newId;

        if (input.presetContainmentIds.contains(contId)) {
            assigned[contId] = input.presetContainmentIds.value(contId);
            continue;
        }

        if (contId.toInt() >= CONTAINMENTIDBASE && !input.usedIds.contains(contId) && !assignedIds.contains(contId)) {
            newId = contId;
        } else {
            newId = availableId(input.usedIds, assignedIds, CONTAINMENTIDBASE);

            //! a later id would rescan the whole range for the same answer
            if (newId.isEmpty()) {
                return exhaustedRemap();
            }
        }

        assignedIds << newId;
        assigned[contId] = newId;
    }

    //! Reassign applet ids to unique ones (shares the running assignedIds from above)
    for (const auto &appId : input.appletIds) {
        QString newId;

        if (appId.toInt() >= APPLETIDBASE && !input.usedIds.contains(appId) && !assignedIds.contains(appId)) {
            newId = appId;
        } else {
            newId = availableId(input.usedIds, assignedIds, APPLETIDBASE);

            if (newId.isEmpty()) {
                return exhaustedRemap();
            }
        }

        assignedIds << newId;
        assigned[appId] = newId;
    }

    //! "PROBLEM APPEARED" 2-cycle fix — lifted from Storage::newUniqueIdsFile.
    //! Collapses a strict 2-cycle (cId -> B -> cId) to identity on both sides.
    //! Preset ids are decisions, not collisions to untangle: a swap between two of
    //! them is legitimate and must survive.
    auto isPreset = [&input](const QString &id) {
        return input.presetContainmentIds.contains(id);
    };

    for (const auto &cId : input.containmentIds) {
        QString value = assigned[cId];

        if (isPreset(cId) || isPreset(value)) {
            continue;
        }

        if (assigned.contains(value)) {
            QString value2 = assigned[value];

            if (cId != assigned[cId] && !value2.isEmpty() && cId == value2) {
                assigned[cId] = cId;
                assigned[value] = value;
            }
        }
    }

    for (const auto &aId : input.appletIds) {
        QString value = assigned[aId];

        //! an applet pushed onto the file id of a preset containment looks like a swap with it
        if (isPreset(aId) || isPreset(value)) {
            continue;
        }

        if (assigned.contains(value)) {
            QString value2 = assigned[value];

            if (aId != assigned[aId] && !value2.isEmpty() && aId == value2) {
                assigned[aId] = aId;
                assigned[value] = value;
            }
        }
    }

    IdRemap r;
    r.assigned = assigned;
    return r;
}

} // namespace Layouts
} // namespace Latte
