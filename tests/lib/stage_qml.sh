#!/usr/bin/env bash
# Where a staged install put the org.kde.latte QML modules. Sourced; defines functions only.

# Print the stage-relative QML module directory (for example usr/lib64/qt6/qml).
#
#   stage_qml_rel <stage-dir>
#
# Take it from the stage itself rather than assuming lib64 or asking qtpaths: ECM decides it
# at configure time and only the stage knows the answer. Returns 1 when the stage has no
# Latte module, so a caller cannot go on with an empty path.
stage_qml_rel() {
    local stage="$1" rel
    rel="$(cd "$stage" && find usr -type d -path '*/org/kde/latte' -print -quit)"
    rel="${rel%/org/kde/latte}"
    if [ -z "$rel" ]; then
        echo "stage_qml_rel: no org/kde/latte QML module under $stage" >&2
        return 1
    fi
    printf '%s\n' "$rel"
}
