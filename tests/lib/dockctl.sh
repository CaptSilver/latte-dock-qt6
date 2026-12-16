#!/usr/bin/env bash
# DBus plumbing for the harnesses that drive a live latte-dock. Sourced from inside the
# generated session scripts, so it runs under the nested compositor with the seeded HOME.

# Call a method on the running dock.
#
# Errors are not muted here. addApplet and triggerAppletAction print why they failed on
# stderr, and that line is the only clue when a harness stops at "add-failed (no new applet
# id)". The read-only queries during a removal poll expect misses and mute stderr, at the call
# site or in the read-only helpers below.
# Refuse to run anywhere but inside the nested compositor. `busctl --user` resolves to
# whatever session bus the caller happens to have, and outside the harness that is the
# developer's own desktop -- so an accidental source-and-call drives their LIVE dock:
# saves their layout, opens their settings window. launch_nested_kwin exports this marker.
require_nested_session() {
    if [ -z "${LATTE_NESTED_SESSION:-}" ]; then
        echo "dockctl: refusing to talk to the session bus without LATTE_NESTED_SESSION -- outside the nested compositor this drives the real dock" >&2
        return 1
    fi
}

dctl() {
    require_nested_session || return 1
    busctl --user call org.kde.lattedock /Latte org.kde.LatteDock "$@"
}

# Block until the dock owns its bus name, then give it time to build its views.
#
# This poll cannot tell one dock from another: on the developer's own bus a dock is always
# present, so it returns success immediately and every dctl call after it drives that dock
# instead of the harness's. Hence the same refusal here.
#
#   wait_for_dock <dock-pid> <tries> <settle-seconds>
#
# Returns 1 if it never appeared. A dead process short-circuits the wait: once the dock has
# crashed there is nothing left to appear, and burning the remaining tries only delays the
# log tail that says why.
wait_for_dock() {
    require_nested_session || return 1

    local pid="$1" tries="$2" settle="$3"
    local i

    for ((i = 0; i < tries; i++)); do
        if busctl --user list 2>/dev/null | grep -q org.kde.lattedock; then
            sleep "$settle"
            return 0
        fi
        kill -0 "$pid" 2>/dev/null || return 1
        sleep 1
    done

    return 1
}

# Ids from a busctl `au` reply ("au <count> <id>..."), one per line. The type and the count go
# by position: the count is a number too, and matching it as an id picks the wrong applet the
# day a new id equals the old count.
_au_ids() {
    awk '{ for (i = 3; i <= NF; i++) print $i }'
}

# Print the applet ids of a containment, one per line. Returns 1 if the dock did not answer,
# so "the list is empty" and "there is no dock to ask" stay distinguishable.
dock_applet_ids() {
    local reply
    reply=$(dctl appletIds u "$1" 2>/dev/null) || return 1
    _au_ids <<<"$reply"
}

# Print the id of the dock's first containment. Returns 1, printing nothing, if it has none.
dock_first_containment() {
    local reply cid
    reply=$(dctl containmentIds 2>/dev/null) || reply=""
    cid=$(_au_ids <<<"$reply" | head -n1)
    if [ -z "$cid" ]; then
        echo "dockctl: the dock reported no containment" >&2
        return 1
    fi
    echo "$cid"
}

# Add a widget and print the id the dock gave it. Nothing but that id goes to stdout.
#
#   dock_add_applet <containment-id> <plugin-id> [settle-seconds]
#
# Returns 1 if no new id shows up. addApplet's own stderr is left alone: it is the only clue why.
dock_add_applet() {
    local cid="$1" plugin="$2" settle="${3:-3}"
    local before after id new=""

    before=$(dock_applet_ids "$cid") || { echo "dockctl: cannot list the applets of containment $cid" >&2; return 1; }
    dctl addApplet us "$cid" "$plugin" >&2
    sleep "$settle"
    after=$(dock_applet_ids "$cid") || { echo "dockctl: cannot list the applets of containment $cid" >&2; return 1; }
    echo "applets before:[$(tr '\n' ' ' <<<"$before")] after:[$(tr '\n' ' ' <<<"$after")]" >&2

    for id in $after; do
        grep -qx "$id" <<<"$before" || new="$id"
    done
    if [ -z "$new" ]; then
        echo "dockctl: no new applet id after adding $plugin to containment $cid" >&2
        return 1
    fi
    echo "$new"
}

# Add a widget, then remove it through the real remove action. Prints one RESULT line saying
# how far it got and returns non-zero unless both calls went through. It never exits: the
# coverage capture still has to stop the dock cleanly after a failed drive.
#
#   dock_add_remove_applet <plugin-id> [settle-seconds]
dock_add_remove_applet() {
    local plugin="$1" settle="${2:-3}" cid new

    cid=$(dock_first_containment) || { echo "RESULT: no-containment-id"; return 1; }
    echo "containment=$cid"
    new=$(dock_add_applet "$cid" "$plugin" "$settle") || { echo "RESULT: add-failed (no new applet id)"; return 1; }
    echo "added applet=$new"
    dctl triggerAppletAction uus "$cid" "$new" "remove" || { echo "RESULT: remove-failed"; return 1; }
    sleep "$settle"
    echo "RESULT: drove add/remove"
}
