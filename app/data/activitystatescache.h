/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef ACTIVITYSTATESCACHE_H
#define ACTIVITYSTATESCACHE_H

// local
#include "activitiesinfo.h"

// Qt
#include <QStringList>
#include <QVector>

// C++
#include <functional>
#include <optional>
#include <utility>

namespace Latte {
namespace ActivitiesInfo {

//! Memoizes one activity-manager query so a single sync that needs the running
//! set more than once issues a single DBus round-trip. records() fetches on a cold
//! cache and returns the stored value afterwards; invalidate() marks it stale so
//! the next read refetches. A failed fetch (std::nullopt) is memoized like an
//! answer, so a hung manager costs one call per sync, but it keeps the records of
//! the last fetch that answered and known() turns false: "nothing is running" and
//! "the manager did not say" are different facts. The fetch callback is injected,
//! so this is unit-testable without a live activity manager.
class StatesCache
{
public:
    using Fetch = std::function<std::optional<QVector<Record>>()>;

    explicit StatesCache(Fetch fetch)
        : m_fetch(std::move(fetch))
    {
    }

    const QVector<Record> &records()
    {
        refresh();
        return m_records;
    }

    //! False when the last fetch got no answer from the activity manager.
    bool known()
    {
        refresh();
        return m_known;
    }

    QStringList runningActivities()
    {
        return runningActivitiesFrom(records());
    }

    void invalidate()
    {
        m_valid = false;
    }

private:
    void refresh()
    {
        if (m_valid) {
            return;
        }

        const std::optional<QVector<Record>> fetched = m_fetch ? m_fetch() : std::nullopt;

        m_known = fetched.has_value();
        if (m_known) {
            m_records = fetched.value_or(QVector<Record>());
        }

        m_valid = true;
    }

    Fetch m_fetch;
    QVector<Record> m_records;
    bool m_valid{false};
    bool m_known{false};
};

}
}

#endif
