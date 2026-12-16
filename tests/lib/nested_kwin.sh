#!/usr/bin/env bash
# Shared plumbing for the throwaway nested kwin_wayland sessions that the render gate, the
# widget e2e and the live coverage capture all need. Source it and call launch_nested_kwin;
# there is nothing to run here directly.
#
# Each of those harnesses used to carry its own copy of the launch line. Sizes and timeouts
# genuinely differ, so they are parameters -- but all three also carried the same broken ICD
# lookup, which is the kind of drift a single definition prevents.

# Absolute path of a Mesa Vulkan driver's ICD manifest, matched to this machine's architecture.
#
#   vulkan_icd lvp   ->  /usr/share/vulkan/icd.d/lvp_icd.x86_64.json
#
# The obvious `ls ${driver}_icd.*.json | head -1` is what this replaces, and it is worse than
# it looks: Mesa ships the i686 and x86_64 manifests side by side, i686 sorts first, and a
# 64-bit process handed the 32-bit manifest does not get a missing-file error. The loader reads
# the manifest, finds no driver it can load, and vkCreateInstance returns
# ERROR_INCOMPATIBLE_DRIVER -- which reached the caller as "QVulkanInstance::create failed
# (err -9)" with nothing naming the ICD.
vulkan_icd() {
    local driver="$1"
    local dir="${VULKAN_ICD_DIR:-/usr/share/vulkan/icd.d}"
    local arch candidate
    arch="$(uname -m)"

    # The unsuffixed name is the fallback for distros that ship one manifest per driver.
    for candidate in "$dir/${driver}_icd.${arch}.json" "$dir/${driver}_icd.json"; do
        if [ -r "$candidate" ]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done

    echo "no $driver Vulkan ICD manifest for $arch under $dir" >&2
    return 1
}

# Point HOME *and* every XDG base directory at a throwaway directory.
#
# Exporting HOME alone sandboxes nothing. Qt resolves config through QStandardPaths, which
# prefers XDG_CONFIG_HOME over $HOME/.config -- and the distrobox exports
# XDG_CONFIG_HOME=/home/<user>/.config. A harness that seeds only HOME therefore reads and
# writes the developer's REAL config while believing it is isolated; that is how a test widget
# ended up in a live Latte layout. Override the inherited values, never defer to them.
seed_sandbox_home() {
    local home="${1:-}"
    [ -n "$home" ] || { echo "seed_sandbox_home: no directory given" >&2; return 2; }

    mkdir -p "$home/.config" "$home/.local/share" "$home/.cache" "$home/.local/state" || return 2

    export HOME="$home"
    export XDG_CONFIG_HOME="$home/.config"
    export XDG_DATA_HOME="$home/.local/share"
    export XDG_CACHE_HOME="$home/.cache"
    export XDG_STATE_HOME="$home/.local/state"
}

# Remove a directory the launcher made -- unless something is still mounted in it.
#
# rm descends into a live mount, and what the document portal mounts under the runtime dir is
# the user's exported documents. So: read the mount table, and keep the directory (with a
# warning) if anything is mounted at or under it, or if the table cannot be read. awk exits 2
# on an unreadable file, which lands in the "cannot tell" branch on purpose. The table path is a
# parameter so a test can describe a standing mount without making one. mountinfo escapes
# spaces in field 5 as \040; the directories here come from fixed mktemp templates under /tmp,
# so there is nothing to unescape. --one-file-system is the second line of defence.
remove_nested_kwin_dir() {
    local dir="$1" mounts="${NESTED_KWIN_MOUNTINFO:-/proc/self/mountinfo}"
    if ! awk -v d="$dir" '$5 == d || index($5, d "/") == 1 { busy = 1 } END { exit busy ? 1 : 0 }' "$mounts"; then
        echo "launch_nested_kwin: $dir is still mounted (or $mounts could not be read); leaving it in place" >&2
        return 1
    fi
    rm -rf --one-file-system -- "$dir"
}

# Run a session script under a throwaway nested kwin_wayland, and return what the session
# returned.
#
#   launch_nested_kwin [--width N] [--height N] [--timeout SECS] [--home DIR] [--env K=V]...
#                      -- SESSION
#
# HOME and the XDG base dirs are pointed at a sandbox before the bus and the compositor start,
# not from inside the session script: by the time the session runs, kwin_wayland and the private
# dbus-daemon already have their environment, and every service the bus activates (portal,
# kactivitymanagerd, ksecretd) inherits the daemon's. --home DIR names the sandbox for a caller
# that pre-seeds a profile; without it the launcher makes a throwaway one and removes it after.
#
# --env puts a variable on kwin's OWN process environment. That distinction matters: the
# compositor reads its permission flags there (KWIN_SCREENSHOT_NO_PERMISSION_CHECKS is checked
# by kwin's ScreenShot2 effect, not by the client asking for a shot), while anything the
# session needs belongs in the session script. Getting it backwards fails silently -- the
# screenshot is simply denied and the harness blames the product.
#
# Output is deliberately not captured. Buffering it to a tempfile and dumping it at the end
# means a two-minute e2e run says nothing at all while it works, and loses most of the trail
# if the timeout fires mid-run.
launch_nested_kwin() {
    local width=1280 height=800 timeout=120 home="" own_home=""
    local -a outer_env=()

    while [ $# -gt 0 ]; do
        case "$1" in
            --width) width="$2"; shift 2;;
            --height) height="$2"; shift 2;;
            --timeout) timeout="$2"; shift 2;;
            --home) home="$2"; shift 2;;
            --env) outer_env+=("$2"); shift 2;;
            --) shift; break;;
            *) echo "launch_nested_kwin: unknown option $1" >&2; return 2;;
        esac
    done

    local session="${1:-}"
    [ -x "$session" ] || { echo "launch_nested_kwin: no executable session script at '$session'" >&2; return 2; }

    local rt rc
    rt="$(mktemp -d /tmp/nested-kwin-xdg.XXXXXX)" || return 2
    chmod 700 "$rt"

    if [ -z "$home" ]; then
        own_home="$(mktemp -d /tmp/nested-kwin-home.XXXXXX)" || { rmdir "$rt"; return 2; }
        home="$own_home"
    fi

    # --exit-with-session propagates the session's exit code verbatim, so this status is the
    # caller's answer. scriptguardtest pins that, because it is a compositor behaviour the
    # scripts depend on and cannot see.
    #
    # LATTE_NESTED_SESSION is what lets dockctl.sh tell this bus from the developer's own.
    # dbus-run-session gives the session its own bus, but nothing downstream could see that
    # it had, so a harness sourced outside here silently drove the real desktop.
    #
    # The sandbox is exported in a subshell so it does not leak into the calling harness.
    (
        seed_sandbox_home "$home" || exit 2
        exec env XDG_RUNTIME_DIR="$rt" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LATTE_NESTED_SESSION=1 "${outer_env[@]}" \
            timeout "$timeout" dbus-run-session -- \
            kwin_wayland --virtual --width "$width" --height "$height" \
            --no-lockscreen --exit-with-session "$session"
    )
    rc=$?

    # xdg-document-portal FUSE-mounts $XDG_RUNTIME_DIR/doc when the session activates it, and
    # rm cannot unlink a mountpoint. Without the unmount, every run leaked its runtime dir and
    # said so as "rm: cannot remove '.../doc': Is a directory" -- an EISDIR that reads like a bug
    # in the cleanup rather than a mount still standing. Which helper exists varies: the
    # distrobox has only fusermount3, the host has both. The unmount can still fail (EBUSY),
    # so remove_nested_kwin_dir checks the mount table before it deletes anything.
    local unmount
    for unmount in fusermount3 fusermount; do
        command -v "$unmount" >/dev/null 2>&1 || continue
        if "$unmount" -u "$rt/doc" 2>/dev/null; then
            break
        fi
    done
    # A kept directory is already reported on stderr; it must not change the session's status
    # or, under a caller's set -e, end the harness before it can report.
    remove_nested_kwin_dir "$rt" || :
    [ -z "$own_home" ] || remove_nested_kwin_dir "$own_home" || :

    return "$rc"
}
