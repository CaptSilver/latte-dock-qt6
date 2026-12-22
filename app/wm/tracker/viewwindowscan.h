/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "../windowinfowrap.h"

#include <optional>

#include <QList>

namespace Latte {
namespace WindowSystem {
namespace Tracker {

//! What the tracker knows about one tracked window relative to one view
struct ViewWindowFacts {
    WindowId wid;
    bool active{false};                //! raw WindowInfoWrap::isActive(), valid or not
    bool activeInViewScreen{false};
    bool maximizedInViewScreen{false};
    bool touchingView{false};
    bool touchingViewEdge{false};
};

struct ViewWindowScan {
    bool activeInScreen{false};
    bool activeTouch{false};
    bool activeEdgeTouch{false};
    bool touch{false};
    bool edgeTouch{false};
    bool maximizedInScreen{false};

    WindowId activeWinId;
    WindowId maxWinId;
    WindowId touchWinId;
    WindowId touchEdgeWinId;
    WindowId activeTouchWinId;
    WindowId activeTouchEdgeWinId;
};

struct ViewWindowHints {
    bool existsWindowActive{false};
    bool activeWindowTouching{false};
    bool activeWindowTouchingEdge{false};
    bool activeWindowMaximized{false};
    bool existsWindowMaximized{false};
    bool existsWindowTouching{false};
    bool existsWindowTouchingEdge{false};
};

//! The tracker feeds this from an unordered hash, so when two windows compete for the same
//! slot the later entry wins and which one that is must not be relied on. The one fixed rule
//! is the maximized slot: an active maximized window always takes it, any other only while
//! it is empty.
inline ViewWindowScan scanWindowsForView(const QList<ViewWindowFacts> &windows)
{
    ViewWindowScan scan;

    for (const auto &w : windows) {
        if (w.activeInViewScreen) {
            scan.activeInScreen = true;
            scan.activeWinId = w.wid;
        }

        //! active maximized windows have higher priority than the rest maximized windows
        if ((w.active && w.maximizedInViewScreen)
                || (!scan.maximizedInScreen && w.maximizedInViewScreen)) {
            scan.maximizedInScreen = true;
            scan.maxWinId = w.wid;
        }

        if (w.touchingView) {
            if (w.active) {
                scan.activeTouch = true;
                scan.activeTouchWinId = w.wid;
            } else {
                scan.touch = true;
                scan.touchWinId = w.wid;
            }
        }

        if (w.touchingViewEdge) {
            if (w.active) {
                scan.activeEdgeTouch = true;
                scan.activeTouchEdgeWinId = w.wid;
            } else {
                scan.edgeTouch = true;
                scan.touchEdgeWinId = w.wid;
            }
        }
    }

    return scan;
}

inline ViewWindowHints hintsFor(const ViewWindowScan &scan, bool activeGroupTouching)
{
    ViewWindowHints hints;

    hints.existsWindowActive = scan.activeInScreen;
    hints.activeWindowTouching = scan.activeTouch || activeGroupTouching;
    hints.activeWindowTouchingEdge = scan.activeEdgeTouch;
    hints.activeWindowMaximized = !scan.maxWinId.toString().isEmpty()
            && (scan.maxWinId == scan.activeTouchWinId || scan.maxWinId == scan.activeTouchEdgeWinId);
    hints.existsWindowMaximized = scan.maximizedInScreen;
    hints.existsWindowTouching = scan.touch || scan.activeTouch || activeGroupTouching;
    hints.existsWindowTouchingEdge = scan.activeEdgeTouch || scan.edgeTouch;

    return hints;
}

//! The window whose colour scheme the view borrows, in priority order, or nothing
inline std::optional<WindowId> touchingSchemeWindow(const ViewWindowScan &scan)
{
    if (scan.activeTouch) {
        return scan.activeTouchWinId;
    } else if (scan.activeEdgeTouch) {
        return scan.activeTouchEdgeWinId;
    } else if (scan.maximizedInScreen) {
        return scan.maxWinId;
    } else if (scan.touch) {
        return scan.touchWinId;
    } else if (scan.edgeTouch) {
        return scan.touchEdgeWinId;
    }

    return std::nullopt;
}

}
}
}
